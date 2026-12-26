// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Folm: a playing hand. It takes a chord, or a line of single notes, and
// plays it as a hand would, rolled or strummed, for other modules to sound.
// It makes no sound of its own. All that it does is in src/folm/ and has no
// Rack code in it; this file is the panel, the screen and the jacks. The
// expander that sits on its right, with a trigger and a pitch for each note
// in the order played, is at the end of the file.
#include "plugin.hpp"
#include "folm/Folm.hpp"
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace folm;

// What Folm sends an expander on its right, every sample: the notes of the
// roll in the order they are played.
struct FolmTurns {
	uint32_t serial = 0;   // one more each sample, so that a message read twice is known
	bool trig[NOTES] = {}; // the note with this turn began on this sample
	float volts[NOTES] = {};
};

struct Folm : Module {
	enum ParamId {
		CHORD_PARAM, NOTES_PARAM, SCALE_PARAM, ROOT_PARAM, INKEY_PARAM,
		SPAN_PARAM, CURVE_PARAM, DIRECTION_PARAM, BASS_PARAM, BACK_PARAM, MODE_PARAM,
		FORCE_PARAM, SWELL_PARAM, VOICE_PARAM, TOUCH_PARAM,
		FINGERS_PARAM, LENGTH_PARAM, TIE_PARAM, LOOSE_PARAM, PEDAL_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT_INPUT, GATE_INPUT, BACK_INPUT, VEL_INPUT, PEDAL_INPUT,
		CHORD_INPUT, SPAN_INPUT, FORCE_INPUT, VOICE_INPUT, LOOSE_INPUT,
		INPUTS_LEN
	};
	enum OutputId { VOCT_OUTPUT, GATE_OUTPUT, VEL_OUTPUT, TRIG_OUTPUT, HAND_OUTPUT, OUTPUTS_LEN };
	enum LightId { INKEY_LIGHT, TIE_LIGHT, PEDAL_LIGHT, LIGHTS_LEN };

	static std::string seconds(float s) {
		return s < 1.f ? string::f("%.*f ms", s < 0.01f ? 1 : 0, 1000.f * s) : string::f("%.*f s", s < 10.f ? 2 : 1, s);
	}
	struct SpanQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return seconds(spanSeconds(getValue())); }
	};
	struct LengthQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return seconds(lengthSeconds(getValue())); }
	};
	struct BassQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float s = bassSeconds(getValue());
			if (std::fabs(s) < 0.0005f)
				return "with the rest";
			return seconds(std::fabs(s)) + (s > 0.f ? " before the rest" : " after the rest begin");
		}
	};

	Player player;
	int channels = NOTES;         // how many of the outputs' channels are used
	bool gateHigh[NOTES] = {};
	bool backHigh = false, pedalHigh = false;
	dsp::PulseGenerator trigPulse;
	int lightDivider = 0;
	uint32_t turnSerial = 0;
	// asked for from the menu, done between two samples
	bool playerWanted = false;
	uint32_t playerNext = 1;
	// for the panel and the screen
	int modeShown = HAND, directionShown = RISE, scaleShown = draen::SCALE_OFF, rootShown = 0, chordShown = -1;
	int notesShown = 5;
	bool builtShown = true;
	float handShown = 0.f;
	Played playedShown;

	// What the last chord is called ("Cmaj7"), or nothing if it is no chord.
	static std::string called(const Played& p) {
		float semis[NOTES];
		const int count = clamp(p.count, 0, (int) NOTES);
		for (int i = 0; i < count; i++)
			semis[i] = 12.f * p.volts[i];
		return draen::chordName(semis, count);
	}

	Folm() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		std::vector<std::string> chords = {"Off: a single line"};
		for (int p = 0; p < draen::NUM_PRESETS; p++)
			chords.push_back(draen::PRESETS[p].name);
		configSwitch(CHORD_PARAM, 0.f, (float) draen::NUM_PRESETS, 5.f, "Chord, over one note at V/OCT", chords);
		configSwitch(NOTES_PARAM, 2.f, (float) NOTES, 5.f, "Notes of the chord that are played", {"2", "3", "4", "5", "6", "7", "8"});
		configSwitch(SCALE_PARAM, 0.f, draen::NUM_SCALES - 1, draen::SCALE_OFF, "Scale: the notes V/OCT is held to, and the notes IN KEY makes a chord from",
			{"Off", "Chromatic", "Major", "Minor", "Harmonic minor", "Dorian", "Phrygian", "Major pentatonic", "Minor pentatonic"});
		configSwitch(ROOT_PARAM, 0.f, 11.f, 0.f, "Root of the scale", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"});
		configSwitch(INKEY_PARAM, 0.f, 1.f, 0.f, "In key: each note of the chord is the scale's own", {"Off", "On"});
		configParam<SpanQuantity>(SPAN_PARAM, 0.f, 1.f, 0.45f, "Span: the roll, from its first note to its last");
		configParam(CURVE_PARAM, -1.f, 1.f, 0.f, "Curve: to the left the roll gathers speed, to the right it settles", "%", 0.f, 100.f);
		configSwitch(DIRECTION_PARAM, 0.f, NUM_DIRECTIONS - 1, RISE, "Direction",
			{"Rise: lowest first", "Fall: highest first", "Alt: the other way each chord", "In: lowest, highest, and so inward", "Out: from the middle", "Played: in the order of the channels"});
		configParam<BassQuantity>(BASS_PARAM, -1.f, 1.f, 0.f, "Bass: the lowest note apart from the rest");
		configParam(BACK_PARAM, 0.f, 1.f, 0.5f, "Back: in STRUM, how much lighter the back stroke is and how much less it catches", "%", 0.f, 100.f);
		configSwitch(MODE_PARAM, 0.f, NUM_MODES - 1, HAND, "Mode", {"Hand: keys, each note late by its own loudness", "Strum: strings, the whole stroke quicker the harder it is"});
		configParam(FORCE_PARAM, 0.f, 1.f, 0.7f, "Force: how hard", "%", 0.f, 100.f);
		configParam(SWELL_PARAM, -1.f, 1.f, 0.f, "Swell: louder to the roll's last note, or softer from its first", "%", 0.f, 100.f);
		configParam(VOICE_PARAM, -1.f, 1.f, 0.5f, "Voice: the note brought out, the lowest to the left and the highest to the right", "%", 0.f, 100.f);
		configParam(TOUCH_PARAM, 0.f, 1.f, 0.5f, "Touch: how far loudness bends time", "%", 0.f, 100.f);
		configParam(FINGERS_PARAM, 0.f, 1.f, 0.5f, "Fingers: how much of each finger's own habits", "%", 0.f, 100.f);
		configParam<LengthQuantity>(LENGTH_PARAM, 0.f, 1.f, 0.4f, "Length: the least a note sounds");
		configSwitch(TIE_PARAM, 0.f, 1.f, 0.f, "Tie: a note still sounding from the last chord is not struck again", {"Off", "On"});
		configParam(LOOSE_PARAM, 0.f, 1.f, 0.3f, "Loose: how far the playing strays", "%", 0.f, 100.f);
		configSwitch(PEDAL_PARAM, 0.f, 1.f, 0.f, "Pedal: nothing is let go", {"Up", "Down"});
		for (int id : {CHORD_PARAM, NOTES_PARAM, SCALE_PARAM, ROOT_PARAM, INKEY_PARAM, DIRECTION_PARAM, MODE_PARAM, TIE_PARAM, PEDAL_PARAM})
			getParamQuantity(id)->randomizeEnabled = false;

		configInput(VOCT_INPUT, "1 V/oct: a chord, up to eight channels; or one note, for CHORD to build on or a single line");
		configInput(GATE_INPUT, "Gate or trigger: one channel plays every note, a channel for each note plays each on its own");
		configInput(BACK_INPUT, "Back: a gate or trigger that plays the notes the other way");
		configInput(VEL_INPUT, "Velocity, 0 to 10 V, for all or for each note");
		configInput(PEDAL_INPUT, "Pedal gate");
		configInput(CHORD_INPUT, "Chord CV (1 V a chord, added to the knob)");
		configInput(SPAN_INPUT, "Span CV");
		configInput(FORCE_INPUT, "Force CV");
		configInput(VOICE_INPUT, "Voice CV");
		configInput(LOOSE_INPUT, "Loose CV");
		configOutput(VOCT_OUTPUT, "1 V/oct, a channel for each note");
		configOutput(GATE_OUTPUT, "Gates, a channel for each note");
		configOutput(VEL_OUTPUT, "Velocity, 0 to 10 V, a channel for each note");
		configOutput(TRIG_OUTPUT, "Trigger for every note");
		configOutput(HAND_OUTPUT, "Hand: where the roll has got to, 0 to 10 V");

		player.setPlayer(random::u32() | 1u);
	}

	void onReset() override {
		player.reset();
		channels = NOTES;
		for (int i = 0; i < NOTES; i++)
			gateHigh[i] = false;
		backHigh = pedalHigh = false;
		playerWanted = false;
		trigPulse.reset();
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "player", json_integer((json_int_t) player.player));
		json_object_set_new(root, "channels", json_integer(channels));
		return root;
	}

	void dataFromJson(json_t* root) override {
		if (json_t* j = json_object_get(root, "player"))
			player.setPlayer((uint32_t) json_integer_value(j));
		if (json_t* j = json_object_get(root, "channels"))
			channels = clamp((int) json_integer_value(j), 1, (int) NOTES);
	}

	// A gate is up from 1 V and down again under 0.1 V.
	static bool up(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

	void process(const ProcessArgs& args) override {
		if (playerWanted) {
			player.setPlayer(playerNext);
			playerWanted = false;
		}

		folm::Input in;
		in.channels = std::min(inputs[VOCT_INPUT].getChannels(), (int) NOTES);
		in.gateChannels = std::min(inputs[GATE_INPUT].getChannels(), (int) NOTES);
		in.velChannels = std::min(inputs[VEL_INPUT].getChannels(), (int) NOTES);
		for (int i = 0; i < NOTES; i++) {
			in.volts[i] = inputs[VOCT_INPUT].getVoltage(i);
			gateHigh[i] = i < in.gateChannels && up(gateHigh[i], inputs[GATE_INPUT].getVoltage(i));
			in.gate[i] = gateHigh[i];
			in.vel[i] = clamp(inputs[VEL_INPUT].getVoltage(i) / 10.f, 0.f, 1.f);
		}
		backHigh = up(backHigh, inputs[BACK_INPUT].getVoltage());
		in.back = backHigh;
		pedalHigh = up(pedalHigh, inputs[PEDAL_INPUT].getVoltage());
		in.pedal = pedalHigh || params[PEDAL_PARAM].getValue() > 0.5f;

		in.mode = clamp((int) std::round(params[MODE_PARAM].getValue()), 0, NUM_MODES - 1);
		in.direction = clamp((int) std::round(params[DIRECTION_PARAM].getValue()), 0, NUM_DIRECTIONS - 1);
		// each CV is the whole of its knob over 10 V
		in.span = clamp(params[SPAN_PARAM].getValue() + inputs[SPAN_INPUT].getVoltage() / 10.f, 0.f, 1.f);
		in.curve = params[CURVE_PARAM].getValue();
		in.bass = params[BASS_PARAM].getValue();
		in.force = clamp(params[FORCE_PARAM].getValue() + inputs[FORCE_INPUT].getVoltage() / 10.f, 0.f, 1.f);
		in.voice = clamp(params[VOICE_PARAM].getValue() + inputs[VOICE_INPUT].getVoltage() / 5.f, -1.f, 1.f);
		in.swell = params[SWELL_PARAM].getValue();
		in.touch = params[TOUCH_PARAM].getValue();
		in.fingers = params[FINGERS_PARAM].getValue();
		in.loose = clamp(params[LOOSE_PARAM].getValue() + inputs[LOOSE_INPUT].getVoltage() / 10.f, 0.f, 1.f);
		in.backAmount = params[BACK_PARAM].getValue();
		in.length = params[LENGTH_PARAM].getValue();
		in.tie = params[TIE_PARAM].getValue() > 0.5f;
		in.outChannels = channels;
		const int chord = clamp((int) std::round(params[CHORD_PARAM].getValue() + inputs[CHORD_INPUT].getVoltage()), 0, draen::NUM_PRESETS);
		in.chord = chord - 1;
		in.notes = clamp((int) std::round(params[NOTES_PARAM].getValue()), 2, (int) NOTES);
		in.scale = clamp((int) std::round(params[SCALE_PARAM].getValue()), 0, draen::NUM_SCALES - 1);
		in.root = clamp((int) std::round(params[ROOT_PARAM].getValue()), 0, 11);
		in.inKey = params[INKEY_PARAM].getValue() > 0.5f;

		folm::Output out;
		player.process(in, args.sampleTime, out);

		outputs[VOCT_OUTPUT].setChannels(channels);
		outputs[GATE_OUTPUT].setChannels(channels);
		outputs[VEL_OUTPUT].setChannels(channels);
		for (int v = 0; v < channels; v++) {
			outputs[VOCT_OUTPUT].setVoltage(out.volts[v], v);
			outputs[GATE_OUTPUT].setVoltage(out.gate[v] ? 10.f : 0.f, v);
			outputs[VEL_OUTPUT].setVoltage(10.f * out.vel[v], v);
		}
		if (out.trig)
			trigPulse.trigger(1e-3f);
		outputs[TRIG_OUTPUT].setVoltage(trigPulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[HAND_OUTPUT].setVoltage(10.f * out.hand);

		// an expander on the right is given each note in its turn
		if (rightExpander.module && rightExpander.module->model == modelFolmExpander) {
			if (FolmTurns* turns = (FolmTurns*) rightExpander.module->leftExpander.producerMessage) {
				turns->serial = ++turnSerial;
				for (int k = 0; k < NOTES; k++) {
					turns->trig[k] = out.inTurn[k];
					turns->volts[k] = out.turnVolts[k];
				}
				rightExpander.module->leftExpander.requestMessageFlip();
			}
		}

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[INKEY_LIGHT].setBrightness(in.inKey ? 1.f : 0.f);
			lights[TIE_LIGHT].setBrightness(in.tie ? 1.f : 0.f);
			lights[PEDAL_LIGHT].setBrightness(in.pedal ? 1.f : 0.f);
			modeShown = in.mode;
			directionShown = in.direction;
			scaleShown = in.scale;
			rootShown = in.root;
			chordShown = in.chord;
			notesShown = in.channels < 2 ? in.notes : in.channels;
			builtShown = in.channels < 2;
			handShown = out.hand;
			playedShown = player.played;
		}
	}
};

// ---------------------------------------------------------------- widget

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TRBoneLight : TBase {
	TRBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};

// Where things sit, in pixels (the panel is 345 by 380, 23 HP). Across the
// top the screen. Under it eight columns with the same rows in each: the
// chord, the roll, the touch and the hand; then the jacks.
inline float col(int i) { return 32.5f + 40.f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 35.f, SCREEN_W = 317.f, SCREEN_H = 64.f;
const float Y_HEAD = 111.f, Y_A = 145.f, Y_B = 196.f, Y_C = 238.f, Y_JACK = 283.f, ROW_IO = 346.f;
enum Column { C_CHORD, C_NOTES, C_SPAN, C_BASS, C_FORCE, C_VOICE, C_FINGERS, C_LOOSE };

// A button that steps through its settings; what it is set to is written
// under it.
struct StepButton : VCVButton {
	StepButton() { momentary = false; }
	void onChange(const ChangeEvent& e) override {}
};

struct FolmScreen : TransparentWidget {
	Folm* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		// what the browser shows, with no module behind it: a seventh, rolled
		Played p;
		p.count = 5;
		p.serial = 1;
		static const float semis[5] = {-12.f, 0.f, 7.f, 11.f, 16.f}, at[5] = {0.004f, 0.031f, 0.046f, 0.068f, 0.079f}, loud[5] = {0.52f, 0.41f, 0.47f, 0.38f, 0.78f};
		for (int i = 0; i < 5; i++) {
			p.volts[i] = semis[i] / 12.f;
			p.at[i] = at[i];
			p.loud[i] = loud[i];
		}
		p.took = 0.079f;
		int chord = 5, notes = 5;
		bool built = true;
		float hand = 1.f;
		if (module) {
			p = module->playedShown;
			chord = module->chordShown;
			notes = module->notesShown;
			built = module->builtShown;
			hand = module->handShown;
		}
		const int count = clamp(p.count, 0, (int) NOTES);

		// Time runs left to right; the lowest note is at the bottom; each
		// mark is as tall as its note was loud.
		const float left = 10.f, right = w - 10.f, top = 19.f, foot = h - 6.f;
		const float window = std::max(0.05f, 1.15f * p.took);
		nvgBeginPath(vg);
		nvgRect(vg, 4.f, foot, w - 8.f, 1.f);
		nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 90));
		nvgFill(vg);
		// a tick every 50 ms, or every half second in a long roll
		const float every = window > 0.6f ? 0.5f : 0.05f;
		for (float t = 0.f; t <= window; t += every) {
			nvgBeginPath(vg);
			nvgRect(vg, left + (right - left) * t / window - 0.5f, foot, 1.f, t == 0.f ? 4.f : 2.5f);
			nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, t == 0.f ? 230 : 150));
			nvgFill(vg);
		}
		if (p.serial > 0 && count > 0) {
			const float row = (foot - top) / (float) count;
			int loudest = 0;
			for (int i = 1; i < count; i++)
				if (p.loud[i] > p.loud[loudest])
					loudest = i;
			for (int i = 0; i < count; i++) {
				const float x = left + (right - left) * clamp(p.at[i] / window, 0.f, 1.f);
				const float base = foot - row * i - 1.f;
				const float tall = std::max(1.5f, (row - 1.5f) * clamp(p.loud[i], 0.f, 1.f));
				NVGcolor c = i == loudest ? blood : bone;
				c.a = p.tied[i] ? 0.35f : 0.95f;
				// the note ringing on from where it was struck
				NVGcolor from = c, to = c;
				from.a = 0.30f * c.a;
				to.a = 0.f;
				nvgBeginPath(vg);
				nvgRect(vg, x, base - tall, w - 5.f - x, tall);
				nvgFillPaint(vg, nvgLinearGradient(vg, x, 0.f, w - 5.f, 0.f, from, to));
				nvgFill(vg);
				nvgBeginPath(vg);
				nvgRect(vg, x - 1.5f, base - tall, 3.f, tall);
				nvgFillColor(vg, c);
				nvgFill(vg);
			}
			// where the hand has got to, while it is on its way
			if (hand > 0.f && hand < 1.f) {
				nvgBeginPath(vg);
				nvgRect(vg, left + (right - left) * clamp(hand * p.took / window, 0.f, 1.f) - 0.5f, top - 2.f, 1.f, foot - top + 2.f);
				nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 200));
				nvgFill(vg);
			}
		}

		std::shared_ptr<window::Font> mono = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
		if (mono && mono->handle >= 0) {
			nvgFontFaceId(vg, mono->handle);
			nvgFontSize(vg, 9.f);
			nvgTextLetterSpacing(vg, 0.6f);
			// what was played, by its name; then what CHORD is set to
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
			float x = 6.f;
			std::string name = Folm::called(p);
			if (name.empty() && p.serial > 0 && count == 1) {
				const int nearest = (int) std::floor(12.f * p.volts[0] + 0.5f), pc = ((nearest % 12) + 12) % 12;
				name = string::f("%s%d", draen::noteName(pc), 4 + (nearest - pc) / 12);
			}
			if (!name.empty()) {
				nvgFillColor(vg, blood);
				x = nvgText(vg, x, 5.f, name.c_str(), NULL) + 9.f;
			}
			// what is asked for: a chord from the list and how many notes of it, a chord at V/OCT, or a line
			std::string kind = !built ? string::f("%d AT V/OCT", notes) : (chord < 0 ? "LINE" : string::f("%s OF %d", draen::PRESETS[clamp(chord, 0, draen::NUM_PRESETS - 1)].name, notes));
			for (char& ch : kind)
				ch = (char) std::toupper((unsigned char) ch);
			nvgFillColor(vg, ash);
			nvgText(vg, x, 5.f, kind.c_str(), NULL);
			// how many notes, and how long the roll took
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
			const std::string took = p.took < 0.9995f ? string::f("%d MS", (int) std::round(1000.f * p.took)) : string::f("%.2f S", p.took);
			nvgFillColor(vg, bone);
			nvgText(vg, w - 6.f, 5.f, took.c_str(), NULL);
			if (p.back) {
				float bounds[4] = {};
				nvgTextBounds(vg, w - 6.f, 5.f, took.c_str(), NULL, bounds);
				nvgFillColor(vg, ash);
				nvgText(vg, bounds[0] - 9.f, 5.f, "BACK", NULL);
			}
		}
		nvgResetScissor(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgStrokeColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		nvgRestore(vg);
	}
};

struct FolmLabels : TransparentWidget {
	Folm* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (!font || font->handle < 0)
			return;
		nvgSave(vg);
		nvgFontFaceId(vg, font->handle);
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor ink = nvgRGB(0x0b, 0x0b, 0x0b);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 56.f, h = w * ih / iw;
				const float x = 0.5f * (col(C_FORCE) + col(C_VOICE)) - w / 2.f, y = Y_C + 3.f - h / 2.f;
				nvgBeginPath(vg);
				nvgRect(vg, x, y, w, h);
				nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, logo->handle, 0.92f));
				nvgFill(vg);
			}
		}

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 13.f);
		nvgTextLetterSpacing(vg, 6.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		float end = nvgText(vg, 16.f, 21.f, "FOLM", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 8.f, 21.f, "PLAYING HAND", NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, box.size.x - 14.f, 21.f, "RASKELD MODULAR", NULL);

		// what each part of the panel is
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.6f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const struct { int from, to; const char* text; } heads[] = {
			{C_CHORD, C_NOTES, "CHORD"}, {C_SPAN, C_BASS, "ROLL"}, {C_FORCE, C_VOICE, "TOUCH"}, {C_FINGERS, C_LOOSE, "HAND"},
		};
		for (const auto& h : heads)
			nvgText(vg, 0.5f * (col(h.from) + col(h.to)) + 0.8f, Y_HEAD, h.text, NULL);

		// names, above each control
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		static const struct { int c; float y; const char* text; } names[] = {
			{C_CHORD, Y_A - 23.f, "CHORD"}, {C_NOTES, Y_A - 23.f, "NOTES"}, {C_SPAN, Y_A - 23.f, "SPAN"}, {C_BASS, Y_A - 23.f, "BASS"},
			{C_FORCE, Y_A - 23.f, "FORCE"}, {C_VOICE, Y_A - 23.f, "VOICE"}, {C_FINGERS, Y_A - 23.f, "FINGERS"}, {C_LOOSE, Y_A - 23.f, "LOOSE"},
			{C_CHORD, Y_B - 21.f, "SCALE"}, {C_SPAN, Y_B - 21.f, "CURVE"}, {C_BASS, Y_B - 21.f, "BACK"},
			{C_FORCE, Y_B - 21.f, "SWELL"}, {C_VOICE, Y_B - 21.f, "TOUCH"}, {C_FINGERS, Y_B - 21.f, "LENGTH"},
			{C_CHORD, Y_C - 14.f, "ROOT"}, {C_NOTES, Y_C - 14.f, "IN KEY"}, {C_SPAN, Y_C - 14.f, "DIR"}, {C_BASS, Y_C - 14.f, "MODE"},
			{C_FINGERS, Y_C - 14.f, "TIE"}, {C_LOOSE, Y_C - 14.f, "PEDAL"},
			{C_CHORD, Y_JACK - 16.f, "V/OCT"}, {C_BASS, Y_JACK - 16.f, "BACK"},
			{C_CHORD, ROW_IO - 17.5f, "GATE"}, {C_NOTES, ROW_IO - 17.5f, "VEL"}, {C_SPAN, ROW_IO - 17.5f, "PEDAL"},
		};
		for (const auto& n : names)
			nvgText(vg, col(n.c) + 0.75f, n.y, n.text, NULL);

		// The outputs, on their bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.f);
		static const char* const outs[5] = {"V/OCT", "GATE", "VEL", "TRIG", "HAND"};
		for (int j = 0; j < 5; j++)
			nvgText(vg, col(C_BASS + j) + 0.5f, ROW_IO - 17.5f, outs[j], NULL);

		// Each of the other jacks is the CV for the knob at the top of its column.
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.2f);
		for (int c : {C_NOTES, C_SPAN, C_FORCE, C_VOICE, C_LOOSE})
			nvgText(vg, col(c) + 0.6f, Y_JACK - 16.f, c == C_NOTES ? "CHORD" : "CV", NULL);

		// What each stepping control is set to, in red under it.
		static const char* const scales[draen::NUM_SCALES] = {"OFF", "CHROM", "MAJOR", "MINOR", "HARM", "DORIAN", "PHRYG", "MAJ P", "MIN P"};
		const Folm* m = module;
		nvgFillColor(vg, blood);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgText(vg, col(C_CHORD) + 0.6f, Y_B + 17.f, scales[clamp(m ? m->scaleShown : (int) draen::SCALE_MINOR, 0, draen::NUM_SCALES - 1)], NULL);
		nvgText(vg, col(C_CHORD) + 0.6f, Y_C + 17.f, draen::noteName(m ? m->rootShown : 0), NULL);
		nvgText(vg, col(C_SPAN) + 0.6f, Y_C + 17.f, directionName(m ? m->directionShown : (int) RISE), NULL);
		nvgText(vg, col(C_BASS) + 0.6f, Y_C + 17.f, modeName(m ? m->modeShown : (int) HAND), NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct FolmWidget : ModuleWidget {
	FolmWidget(Folm* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Folm.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		FolmLabels* labels = new FolmLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		FolmScreen* screen = new FolmScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		// the chord
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_CHORD), Y_A), module, Folm::CHORD_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_CHORD), Y_B), module, Folm::SCALE_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_CHORD), Y_C), module, Folm::ROOT_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_CHORD), Y_JACK), module, Folm::VOCT_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_NOTES), Y_A), module, Folm::NOTES_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(C_NOTES), Y_C), module, Folm::INKEY_PARAM, Folm::INKEY_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_NOTES), Y_JACK), module, Folm::CHORD_INPUT));

		// the roll
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_SPAN), Y_A), module, Folm::SPAN_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_SPAN), Y_B), module, Folm::CURVE_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_SPAN), Y_C), module, Folm::DIRECTION_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_SPAN), Y_JACK), module, Folm::SPAN_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_BASS), Y_A), module, Folm::BASS_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_BASS), Y_B), module, Folm::BACK_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_BASS), Y_C), module, Folm::MODE_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_BASS), Y_JACK), module, Folm::BACK_INPUT));

		// the touch
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_FORCE), Y_A), module, Folm::FORCE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_FORCE), Y_B), module, Folm::SWELL_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_FORCE), Y_JACK), module, Folm::FORCE_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_VOICE), Y_A), module, Folm::VOICE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_VOICE), Y_B), module, Folm::TOUCH_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_VOICE), Y_JACK), module, Folm::VOICE_INPUT));

		// the hand
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_FINGERS), Y_A), module, Folm::FINGERS_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_FINGERS), Y_B), module, Folm::LENGTH_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(C_FINGERS), Y_C), module, Folm::TIE_PARAM, Folm::TIE_LIGHT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_LOOSE), Y_A), module, Folm::LOOSE_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(C_LOOSE), Y_C), module, Folm::PEDAL_PARAM, Folm::PEDAL_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_LOOSE), Y_JACK), module, Folm::LOOSE_INPUT));

		// what goes in, and what comes out
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_CHORD), ROW_IO), module, Folm::GATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_NOTES), ROW_IO), module, Folm::VEL_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_SPAN), ROW_IO), module, Folm::PEDAL_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(C_BASS), ROW_IO), module, Folm::VOCT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(C_BASS + 1), ROW_IO), module, Folm::GATE_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(C_BASS + 2), ROW_IO), module, Folm::VEL_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(C_BASS + 3), ROW_IO), module, Folm::TRIG_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(C_BASS + 4), ROW_IO), module, Folm::HAND_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		Folm* m = dynamic_cast<Folm*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("Channels the notes are given", string::f("%d", m->channels), [=](Menu* sub) {
			for (int c = 1; c <= NOTES; c++)
				sub->addChild(createCheckMenuItem(c == 1 ? "1: every note on one channel" : string::f("%d", c), "", [=]() { return m->channels == c; }, [=]() { m->channels = c; }));
		}));
		menu->addChild(createMenuItem("A different player", "", [=]() {
			m->playerNext = random::u32() | 1u;
			m->playerWanted = true;
		}));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: drive process() directly and log what came
	// out, to folm-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Folm* m = dynamic_cast<Folm*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("folm-selftest.log").c_str(), "w");
		if (!log)
			return;
		int checks = 0, failures = 0;
		auto check = [&](bool ok, const std::string& what) {
			checks++;
			if (!ok)
				failures++;
			std::fprintf(log, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
		};
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		args.frame = 0;

		// Nothing is plugged in, so the jacks have to be told they are.
		auto plug = [&](int input, float volts, int channel = 0) {
			m->inputs[input].channels = std::max((int) m->inputs[input].channels, channel + 1);
			m->inputs[input].setVoltage(volts, channel);
		};
		auto unplug = [&](int input) {
			for (int c = 0; c < 16; c++)
				m->inputs[input].setVoltage(0.f, c);
			m->inputs[input].channels = 0;
		};
		auto set = [&](int param, float v) { m->params[param].setValue(v); };
		auto name = [&](int param) { return m->paramQuantities[param]->getDisplayValueString(); };
		struct Strike {
			long at;
			int channel;
			float volts, vel;
		};
		std::vector<Strike> strikes;
		long now = 0, falls = 0, trigs = 0;
		bool was[16] = {}, wasTrig = false, bad = false;
		float handTop = 0.f;
		auto play = [&](long samples) {
			for (long i = 0; i < samples; i++) {
				m->process(args);
				args.frame++;
				for (int c = 0; c < 16; c++) {
					const bool on = c < m->outputs[Folm::GATE_OUTPUT].getChannels() && m->outputs[Folm::GATE_OUTPUT].getVoltage(c) > 5.f;
					if (on && !was[c])
						strikes.push_back({now, c, m->outputs[Folm::VOCT_OUTPUT].getVoltage(c), m->outputs[Folm::VEL_OUTPUT].getVoltage(c)});
					if (!on && was[c])
						falls++;
					was[c] = on;
					bad = bad || !std::isfinite(m->outputs[Folm::VOCT_OUTPUT].getVoltage(c)) || !std::isfinite(m->outputs[Folm::VEL_OUTPUT].getVoltage(c));
				}
				const bool trig = m->outputs[Folm::TRIG_OUTPUT].getVoltage() > 5.f;
				if (trig && !wasTrig)
					trigs++;
				wasTrig = trig;
				handTop = std::max(handTop, m->outputs[Folm::HAND_OUTPUT].getVoltage());
				now++;
			}
		};
		auto sounding = [&]() {
			int n = 0;
			for (int c = 0; c < m->outputs[Folm::GATE_OUTPUT].getChannels(); c++)
				n += m->outputs[Folm::GATE_OUTPUT].getVoltage(c) > 5.f ? 1 : 0;
			return n;
		};
		auto forget = [&]() {
			strikes.clear();
			falls = trigs = 0;
			handTop = 0.f;
		};
		auto fresh = [&]() {
			for (int i = 0; i < Folm::PARAMS_LEN; i++)
				m->params[i].setValue(m->paramQuantities[i]->getDefaultValue());
			for (int i = 0; i < Folm::INPUTS_LEN; i++)
				unplug(i);
			for (int i = 0; i < Folm::OUTPUTS_LEN; i++)
				m->outputs[i].channels = 1;
			m->onReset();
			play(64);
			forget();
		};
		// a plain hand: nothing strays and loudness does not bend time, so that what is asked for can be measured
		auto plain = [&]() {
			fresh();
			set(Folm::FINGERS_PARAM, 0.f);
			set(Folm::LOOSE_PARAM, 0.f);
			set(Folm::TOUCH_PARAM, 0.f);
			set(Folm::VOICE_PARAM, 0.f);
			set(Folm::FORCE_PARAM, 1.f);
			set(Folm::SPAN_PARAM, 0.f);
			set(Folm::LENGTH_PARAM, 0.f);
			play(64);
		};
		auto chord = [&](std::initializer_list<float> semis) {
			unplug(Folm::VOCT_INPUT);
			int c = 0;
			for (float s : semis)
				plug(Folm::VOCT_INPUT, s / 12.f, c++);
		};
		auto gate = [&](long held, long after) {
			plug(Folm::GATE_INPUT, 10.f);
			play(held);
			plug(Folm::GATE_INPUT, 0.f);
			play(after);
		};

		fresh();
		check(name(Folm::SPAN_PARAM) == "91 ms" && name(Folm::LENGTH_PARAM) == "110 ms" && name(Folm::BASS_PARAM) == "with the rest" && name(Folm::CHORD_PARAM) == "Triad" && name(Folm::NOTES_PARAM) == "5",
			"a new one: " + name(Folm::SPAN_PARAM) + " of roll, notes of at least " + name(Folm::LENGTH_PARAM) + ", the bass " + name(Folm::BASS_PARAM) + ", a " + name(Folm::CHORD_PARAM) + " of " + name(Folm::NOTES_PARAM));
		set(Folm::BASS_PARAM, 0.5f);
		const std::string before = name(Folm::BASS_PARAM);
		set(Folm::BASS_PARAM, -1.f);
		check(before == "50 ms before the rest" && name(Folm::BASS_PARAM) == "200 ms after the rest begin", "BASS reads in its own words (" + before + "; " + name(Folm::BASS_PARAM) + ")");
		play(48000);
		check(strikes.empty() && sounding() == 0 && m->outputs[Folm::GATE_OUTPUT].getChannels() == 8 && m->outputs[Folm::HAND_OUTPUT].getVoltage() == 0.f, "with no gate nothing is played; the outputs have eight channels");

		// a chord on a polyphonic cable
		plain();
		chord({0, 4, 7, 12, 16});
		set(Folm::SPAN_PARAM, std::cbrt(0.2f));
		gate(24000, 24000);
		bool rolled = strikes.size() == 5;
		for (size_t k = 0; k < strikes.size() && rolled; k++)
			rolled = std::labs(strikes[k].at - strikes[0].at - 2400 * (long) k) <= 1 && strikes[k].channel == (int) k && std::fabs(strikes[k].volts - (k == 0 ? 0.f : k == 1 ? 4.f : k == 2 ? 7.f : k == 3 ? 12.f : 16.f) / 12.f) < 1e-5 && std::fabs(strikes[k].vel - 10.f) < 1e-4;
		check(rolled, "five notes at V/OCT and a gate: rolled over 200 ms, lowest first, each on its own channel with its pitch, its gate and 10 V of velocity");
		check(trigs == 5 && falls == 5 && sounding() == 0 && handTop == 10.f, string::f("TRIG fires for each note (%ld), every gate falls, and HAND reaches 10 V", trigs));
		check(m->playedShown.count == 5 && Folm::called(m->playedShown) == "C" && std::fabs(m->playedShown.took - 0.2f) < 1e-3, "the screen has the chord as it was played, and its name (" + Folm::called(m->playedShown) + ")");

		// a trigger is enough
		forget();
		set(Folm::LENGTH_PARAM, 0.4f);
		gate(10, 48000);
		check(strikes.size() == 5 && falls == 5 && sounding() == 0, "a trigger of ten samples plays the whole roll, and the notes are let go after LENGTH");

		// touch
		plain();
		chord({0, 4, 7, 12});
		set(Folm::TOUCH_PARAM, 1.f);
		set(Folm::VOICE_PARAM, 1.f);
		set(Folm::FORCE_PARAM, 0.6f);
		gate(12000, 12000);
		float lead = 0.f;
		bool led = strikes.size() == 4;
		if (led) {
			long top = 0, rest = 0;
			for (const auto& k : strikes)
				(k.volts > 0.9f ? top : rest) = k.at;
			lead = (rest - top) / 48.f;
			led = lead > 19.f && lead < 24.f;
			for (const auto& k : strikes)
				led = led && std::fabs(k.vel - (k.volts > 0.9f ? 6.f : 3.3f)) < 1e-3;
		}
		check(led, string::f("TOUCH and VOICE all the way: the top note is the loudest and sounds %.1f ms before the rest", lead));

		// CVs
		plain();
		chord({0, 4, 7});
		plug(Folm::SPAN_INPUT, 10.f * std::cbrt(0.1f));
		plug(Folm::FORCE_INPUT, -5.f);
		gate(12000, 12000);
		check(strikes.size() == 3 && std::labs(strikes[2].at - strikes[0].at - 4800) <= 1 && std::fabs(strikes[0].vel - 5.f) < 1e-3, "SPAN's jack opens the roll and FORCE's jack takes the force down");
		unplug(Folm::SPAN_INPUT);
		unplug(Folm::FORCE_INPUT);
		forget();
		plug(Folm::VEL_INPUT, 2.5f);
		gate(4800, 4800);
		check(strikes.size() == 3 && std::fabs(strikes[0].vel - 2.5f) < 1e-3, "VEL says how hard, under FORCE");
		unplug(Folm::VEL_INPUT);

		// a chord built inside, from one note
		plain();
		plug(Folm::VOCT_INPUT, 2.f / 12.f);
		gate(4800, 4800);
		bool triad = strikes.size() == 5;
		static const float dMajor[5] = {-10.f, 2.f, 9.f, 18.f, 21.f};
		for (size_t k = 0; k < strikes.size() && triad; k++)
			triad = std::fabs(strikes[k].volts * 12.f - dMajor[k]) < 1e-3;
		check(triad && Folm::called(m->playedShown) == "D", "one note at V/OCT: CHORD builds a triad over it (" + Folm::called(m->playedShown) + ")");
		forget();
		set(Folm::SCALE_PARAM, draen::SCALE_MAJOR);
		set(Folm::INKEY_PARAM, 1.f);
		gate(4800, 4800);
		check(strikes.size() == 5 && Folm::called(m->playedShown) == "Dm" && m->lights[Folm::INKEY_LIGHT].getBrightness() == 1.f, "IN KEY in C major makes it " + Folm::called(m->playedShown));
		forget();
		set(Folm::INKEY_PARAM, 0.f);
		set(Folm::SCALE_PARAM, draen::SCALE_OFF);
		plug(Folm::CHORD_INPUT, 1.f);
		set(Folm::NOTES_PARAM, 4.f);
		gate(4800, 4800);
		check(strikes.size() == 4 && Folm::called(m->playedShown) == "Dmaj7", "a volt at CHORD's jack is the next chord in the list, and NOTES at 4 plays four (" + Folm::called(m->playedShown) + ")");
		unplug(Folm::CHORD_INPUT);
		forget();
		set(Folm::CHORD_PARAM, 0.f);
		gate(4800, 4800);
		check(strikes.size() == 1 && std::fabs(strikes[0].volts - 2.f / 12.f) < 1e-5 && m->playedShown.count == 1, "with CHORD off it is a single line: one note");

		// BACK, and STRUM
		plain();
		chord({0, 4, 7, 12, 16, 19});
		set(Folm::SPAN_PARAM, std::cbrt(0.05f));
		plug(Folm::BACK_INPUT, 10.f);
		play(12000);
		plug(Folm::BACK_INPUT, 0.f);
		play(12000);
		check(strikes.size() == 6 && strikes[0].volts > strikes[5].volts && sounding() == 0, "a gate at BACK plays the notes the other way, and lets them go");
		forget();
		set(Folm::MODE_PARAM, STRUM);
		set(Folm::BACK_PARAM, 0.5f);
		set(Folm::FORCE_PARAM, 0.8f);
		plug(Folm::BACK_INPUT, 10.f);
		play(12000);
		plug(Folm::BACK_INPUT, 0.f);
		play(12000);
		check(strikes.size() == 4 && std::fabs(strikes[0].vel - 6.f) < 1e-3 && m->playedShown.back, "in STRUM the back stroke is lighter and catches only the upper four of six");
		unplug(Folm::BACK_INPUT);

		// TIE and PEDAL
		plain();
		chord({0, 4, 7});
		set(Folm::TIE_PARAM, 1.f);
		plug(Folm::GATE_INPUT, 10.f);
		play(9600);
		forget();
		chord({0, 5, 9});
		play(9600);
		check(strikes.size() == 2 && falls == 2 && sounding() == 3 && m->lights[Folm::TIE_LIGHT].getBrightness() == 1.f, "TIE: under a held gate the note in both chords is held and the other two change");
		plug(Folm::GATE_INPUT, 0.f);
		play(4800);
		set(Folm::TIE_PARAM, 0.f);
		forget();
		set(Folm::PEDAL_PARAM, 1.f);
		gate(4800, 48000);
		const int underPedal = sounding();
		set(Folm::PEDAL_PARAM, 0.f);
		play(4800);
		const int lifted = sounding();
		plug(Folm::PEDAL_INPUT, 10.f);
		gate(4800, 48000);
		const int underJack = sounding();
		const float lit = m->lights[Folm::PEDAL_LIGHT].getBrightness();
		plug(Folm::PEDAL_INPUT, 0.f);
		play(4800);
		check(underPedal == 3 && lifted == 0 && underJack == 3 && lit == 1.f && sounding() == 0, "PEDAL, by its button and by its jack: nothing is let go until it lifts");
		unplug(Folm::PEDAL_INPUT);

		// a gate for each note
		plain();
		chord({0, 4, 7});
		plug(Folm::GATE_INPUT, 0.f, 2);
		plug(Folm::GATE_INPUT, 10.f, 1);
		play(4800);
		check(strikes.size() == 1 && std::fabs(strikes[0].volts - 4.f / 12.f) < 1e-5 && sounding() == 1, "with a gate for each note, a gate plays its own note");
		unplug(Folm::GATE_INPUT);
		play(4800);

		// the menu: channels, and the player
		plain();
		chord({0, 4, 7});
		set(Folm::SPAN_PARAM, std::cbrt(0.1f));
		m->channels = 1;
		gate(12000, 12000);
		bool onOne = strikes.size() == 3 && m->outputs[Folm::GATE_OUTPUT].getChannels() == 1 && m->outputs[Folm::VOCT_OUTPUT].getChannels() == 1;
		for (const auto& k : strikes)
			onOne = onOne && k.channel == 0;
		check(onOne, "with one channel chosen in the menu the outputs have one channel and the chord is played on it a note at a time");
		m->channels = 8;
		plain();
		chord({0, 2, 4, 5, 7});
		set(Folm::FINGERS_PARAM, 1.f);
		m->playerNext = 12345u;
		m->playerWanted = true;
		gate(4800, 4800);
		std::vector<long> first;
		for (const auto& k : strikes)
			first.push_back(k.at - strikes[0].at);
		const uint32_t who = m->player.player;
		json_t* saved = m->dataToJson();
		m->channels = 3;
		forget();
		m->playerNext = 999u;
		m->playerWanted = true;
		gate(4800, 4800);
		std::vector<long> other;
		for (const auto& k : strikes)
			other.push_back(k.at - strikes[0].at);
		m->dataFromJson(saved);
		json_decref(saved);
		forget();
		gate(4800, 4800);
		std::vector<long> again;
		for (const auto& k : strikes)
			again.push_back(k.at - strikes[0].at);
		check(who == 12345u && first.size() == 5 && first != other && first == again && m->channels == 8 && m->player.player == 12345u,
			"another player plays the same chord otherwise; saved and loaded, the player and the count of channels are what they were");

		// everything at once
		fresh();
		for (int i = 0; i < Folm::PARAMS_LEN; i++)
			set(i, m->paramQuantities[i]->getMaxValue());
		set(Folm::PEDAL_PARAM, 0.f);
		for (int i = 0; i < Folm::INPUTS_LEN; i++)
			for (int c = 0; c < 8; c++)
				plug(i, 10.f, c);
		plug(Folm::PEDAL_INPUT, 0.f);
		bad = false;
		forget();
		for (int k = 0; k < 20; k++) {
			for (int c = 0; c < 8; c++)
				plug(Folm::GATE_INPUT, k % 2 ? 0.f : 10.f, c);
			plug(Folm::BACK_INPUT, k % 3 ? 0.f : 10.f);
			play(9600);
		}
		// (a roll of a second begun again every 400 ms never gets far: few notes are to be expected)
		check(!bad && !strikes.empty(), string::f("every knob all the way up and 10 V at every jack: every output still a number (%d notes)", (int) strikes.size()));

		fresh();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelFolm = createModel<Folm, FolmWidget>("Folm");

// ---------------------------------------------------------------- the expander
//
// Sixteen jacks for a Folm on its left: for each note of a roll, in the
// order it is played, a trigger and its pitch.

struct FolmExpander : Module {
	enum OutputId { ENUMS(TRIG_OUTPUT, NOTES), ENUMS(VOCT_OUTPUT, NOTES), OUTPUTS_LEN };
	enum LightId { ENUMS(TRIG_LIGHT, NOTES), LINK_LIGHT, LIGHTS_LEN };

	FolmTurns messages[2];
	uint32_t seen = 0;
	dsp::PulseGenerator pulse[NOTES], flash[NOTES];
	float volts[NOTES] = {};
	int lightDivider = 0;

	FolmExpander() {
		config(0, 0, OUTPUTS_LEN, LIGHTS_LEN);
		leftExpander.producerMessage = &messages[0];
		leftExpander.consumerMessage = &messages[1];
		static const char* const which[NOTES] = {"first", "second", "third", "fourth", "fifth", "sixth", "seventh", "eighth"};
		for (int k = 0; k < NOTES; k++) {
			configOutput(TRIG_OUTPUT + k, string::f("Trigger when the %s note of a roll is played", which[k]));
			configOutput(VOCT_OUTPUT + k, string::f("Pitch of the %s note played, 1 V/oct, held until the next roll has one", which[k]));
		}
		configLight(LINK_LIGHT, "A Folm is on the left");
	}

	void onReset() override {
		for (int k = 0; k < NOTES; k++) {
			volts[k] = 0.f;
			pulse[k].reset();
			flash[k].reset();
		}
	}

	bool linked() const { return leftExpander.module && leftExpander.module->model == modelFolm; }

	void process(const ProcessArgs& args) override {
		const FolmTurns* turns = (const FolmTurns*) leftExpander.consumerMessage;
		// a message is acted on once: a Folm that is bypassed sends none, and its last is not read again
		if (linked() && turns && turns->serial != seen) {
			seen = turns->serial;
			for (int k = 0; k < NOTES; k++) {
				if (turns->trig[k]) {
					pulse[k].trigger(1e-3f);
					flash[k].trigger(0.08f);
				}
				if (std::isfinite(turns->volts[k]))
					volts[k] = clamp(turns->volts[k], -12.f, 12.f);
			}
		}
		bool lit[NOTES];
		for (int k = 0; k < NOTES; k++) {
			outputs[TRIG_OUTPUT + k].setVoltage(pulse[k].process(args.sampleTime) ? 10.f : 0.f);
			outputs[VOCT_OUTPUT + k].setVoltage(volts[k]);
			lit[k] = flash[k].process(args.sampleTime);
		}
		if (++lightDivider >= 64) {
			lightDivider = 0;
			const float dt = args.sampleTime * 64.f;
			for (int k = 0; k < NOTES; k++)
				lights[TRIG_LIGHT + k].setBrightnessSmooth(lit[k] ? 1.f : 0.f, dt);
			lights[LINK_LIGHT].setBrightness(linked() ? 1.f : 0.f);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TRBloodLight : TBase {
	TRBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 90 by 380, 6 HP): on the plate
// a column of triggers and a column of pitches, a row for each turn.
const float X_TRIG = 25.f, X_VOCT = 65.f, X_LINK = 77.f, Y_LINK = 16.5f;
inline float turnY(int k) { return 77.f + 33.f * k; }

struct FolmExpanderLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (!font || font->handle < 0)
			return;
		nvgSave(vg);
		nvgFontFaceId(vg, font->handle);
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ink = nvgRGB(0x0b, 0x0b, 0x0b);

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 44.f, h = w * ih / iw;
				const float x = 0.5f * box.size.x - w / 2.f, y = 351.f - h / 2.f;
				nvgBeginPath(vg);
				nvgRect(vg, x, y, w, h);
				nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, logo->handle, 0.92f));
				nvgFill(vg);
			}
		}

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 13.f);
		nvgTextLetterSpacing(vg, 4.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		nvgText(vg, 13.f, 21.f, "FOLM", NULL);

		// on the bone plate: the columns' names, and each turn's number between its two jacks
		nvgFillColor(vg, ink);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgText(vg, X_TRIG + 0.75f, 54.f, "TRIG", NULL);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, X_VOCT + 0.5f, 54.f, "V/OCT", NULL);
		nvgFontSize(vg, 7.f);
		nvgTextLetterSpacing(vg, 0.f);
		for (int k = 0; k < NOTES; k++)
			nvgText(vg, 0.5f * (X_TRIG + X_VOCT), turnY(k) + 5.5f, string::f("%d", k + 1).c_str(), NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct FolmExpanderWidget : ModuleWidget {
	FolmExpanderWidget(FolmExpander* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/FolmExpander.svg")));

		addChild(createWidget<ScrewBlack>(Vec(0, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		FolmExpanderLabels* labels = new FolmExpanderLabels;
		labels->box.size = box.size;
		addChild(labels);

		addChild(createLightCentered<SmallLight<TRBoneLight<>>>(Vec(X_LINK, Y_LINK), module, FolmExpander::LINK_LIGHT));
		for (int k = 0; k < NOTES; k++) {
			addOutput(createOutputCentered<PJ301MPort>(Vec(X_TRIG, turnY(k)), module, FolmExpander::TRIG_OUTPUT + k));
			addOutput(createOutputCentered<PJ301MPort>(Vec(X_VOCT, turnY(k)), module, FolmExpander::VOCT_OUTPUT + k));
			addChild(createLightCentered<SmallLight<TRBloodLight<>>>(Vec(0.5f * (X_TRIG + X_VOCT), turnY(k) - 7.5f), module, FolmExpander::TRIG_LIGHT + k));
		}
	}

#ifdef MOVEMENTS_SELFTEST
	// Drives the Folm on the left and this module a sample at a time, passing
	// the message across as the engine would, and logs what came out to
	// folmexpander-selftest.log in the Rack user folder.
	bool tested = false;
	int waited = 0;
	void step() override {
		ModuleWidget::step();
		FolmExpander* m = dynamic_cast<FolmExpander*>(module);
		if (!m || tested)
			return;
		// The engine joins neighbours up as it runs, and here it is not running: do as it would.
		if (!m->leftExpander.module && m->leftExpander.moduleId >= 0) {
			if (Module* left = APP->engine->getModule(m->leftExpander.moduleId)) {
				if (left->rightExpander.moduleId == m->id) {
					m->leftExpander.module = left;
					left->rightExpander.module = m;
				}
			}
		}
		Folm* hand = m->linked() ? dynamic_cast<Folm*>(m->leftExpander.module) : NULL;
		if (!hand || hand->rightExpander.module != m) {
			// not yet beside a Folm; after a while, say so and give up
			if (++waited == 300) {
				tested = true;
				if (FILE* log = std::fopen(asset::user("folmexpander-selftest.log").c_str(), "w")) {
					std::fprintf(log, "FAIL  no Folm on the left (left module %p, id %lld; its right %p)\nSELFTEST DONE: 1 checks, 1 failed\n", (void*) m->leftExpander.module, (long long) m->leftExpander.moduleId, hand ? (void*) hand->rightExpander.module : NULL);
					std::fclose(log);
				}
			}
			return;
		}
		tested = true;
		FILE* log = std::fopen(asset::user("folmexpander-selftest.log").c_str(), "w");
		if (!log)
			return;
		int checks = 0, failures = 0;
		auto check = [&](bool ok, const std::string& what) {
			checks++;
			if (!ok)
				failures++;
			std::fprintf(log, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
		};
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		args.frame = 0;

		long rises[NOTES] = {}, high[NOTES] = {}, firstAt[NOTES], wrong = 0, now = 0;
		bool was[NOTES] = {};
		bool handRuns = true;
		auto run = [&](long count) {
			for (long i = 0; i < count; i++) {
				if (handRuns) {
					hand->process(args);
					if (m->leftExpander.messageFlipRequested) {
						std::swap(m->leftExpander.producerMessage, m->leftExpander.consumerMessage);
						m->leftExpander.messageFlipRequested = false;
					}
				}
				m->process(args);
				args.frame++;
				for (int k = 0; k < NOTES; k++) {
					const float t = m->outputs[FolmExpander::TRIG_OUTPUT + k].getVoltage(), v = m->outputs[FolmExpander::VOCT_OUTPUT + k].getVoltage();
					const bool up = t > 5.f;
					if (up && !was[k]) {
						if (rises[k] == 0)
							firstAt[k] = now;
						rises[k]++;
					}
					high[k] += up;
					was[k] = up;
					wrong += (t != 0.f && t != 10.f) || !std::isfinite(v) || std::fabs(v) > 12.f;
				}
				now++;
			}
		};
		auto forget = [&]() {
			for (int k = 0; k < NOTES; k++)
				rises[k] = high[k] = firstAt[k] = 0;
			wrong = 0;
		};
		auto semis = [&](int k) { return (int) std::lround(12.f * m->outputs[FolmExpander::VOCT_OUTPUT + k].getVoltage()); };
		auto chord = [&](std::initializer_list<float> notes) {
			hand->inputs[Folm::VOCT_INPUT].channels = (int) notes.size();
			int c = 0;
			for (float s : notes)
				hand->inputs[Folm::VOCT_INPUT].setVoltage(s / 12.f, c++);
		};
		auto play = [&]() {
			hand->inputs[Folm::GATE_INPUT].channels = 1;
			hand->inputs[Folm::GATE_INPUT].setVoltage(10.f);
			run(24000);
			hand->inputs[Folm::GATE_INPUT].setVoltage(0.f);
			run(24000);
		};
		auto set = [&](int param, float value) { hand->params[param].setValue(value); };
		// a plain hand, as the engine's own tests have it: nothing strays, and a roll is only a roll
		auto fresh = [&]() {
			for (int i = 0; i < Folm::INPUTS_LEN; i++) {
				for (int c = 0; c < 16; c++)
					hand->inputs[i].setVoltage(0.f, c);
				hand->inputs[i].channels = 0;
			}
			for (int o = 0; o < Folm::OUTPUTS_LEN; o++)
				hand->outputs[o].channels = 1;
			for (int o = 0; o < FolmExpander::OUTPUTS_LEN; o++)
				m->outputs[o].channels = 1;
			for (int i = 0; i < Folm::PARAMS_LEN; i++)
				set(i, hand->paramQuantities[i]->getDefaultValue());
			set(Folm::CHORD_PARAM, 0.f);
			set(Folm::FINGERS_PARAM, 0.f);
			set(Folm::LOOSE_PARAM, 0.f);
			set(Folm::TOUCH_PARAM, 0.f);
			set(Folm::VOICE_PARAM, 0.f);
			set(Folm::FORCE_PARAM, 1.f);
			set(Folm::LENGTH_PARAM, 0.f);
			set(Folm::SPAN_PARAM, std::cbrt(0.15f));
			set(Folm::DIRECTION_PARAM, (float) RISE);
			hand->onReset();
			m->onReset();
			run(4800);
			forget();
		};

		fresh();
		run(4800);
		bool quiet = wrong == 0;
		for (int k = 0; k < NOTES; k++)
			quiet = quiet && rises[k] == 0 && semis(k) == 0;
		check(quiet, "before anything is played every TRIG is 0 V and every V/OCT is 0 V");

		chord({0.f, 4.f, 7.f, 11.f});
		play();
		check(rises[0] == 1 && rises[1] == 1 && rises[2] == 1 && rises[3] == 1 && rises[4] == 0 && rises[7] == 0 && firstAt[0] < firstAt[1] && firstAt[1] < firstAt[2] && firstAt[2] < firstAt[3],
			string::f("a rising roll of four notes: TRIG 1 to 4 fire once each, one after another (%.0f, %.0f, %.0f ms after the first), and 5 to 8 do not", (firstAt[1] - firstAt[0]) / 48.0, (firstAt[2] - firstAt[0]) / 48.0, (firstAt[3] - firstAt[0]) / 48.0));
		check(high[0] == 48 && high[3] == 48 && wrong == 0, string::f("each trigger is 10 V for a millisecond (%ld samples)", high[0]));
		check(semis(0) == 0 && semis(1) == 4 && semis(2) == 7 && semis(3) == 11 && semis(4) == 0, string::f("V/OCT 1 to 4 hold the notes in the order played: %d, %d, %d, %d semitones", semis(0), semis(1), semis(2), semis(3)));
		check(std::fabs((firstAt[3] - firstAt[0]) / 48000.0 - 0.15) < 0.002, string::f("the last is SPAN after the first: %.1f ms", (firstAt[3] - firstAt[0]) / 48.0));
		const float lightAfter = m->lights[FolmExpander::TRIG_LIGHT + 0].getBrightness();
		forget();
		chord({0.f, 4.f, 7.f, 11.f});
		hand->inputs[Folm::GATE_INPUT].setVoltage(10.f);
		run(2400);
		check(m->lights[FolmExpander::TRIG_LIGHT + 0].getBrightness() > 0.3f && lightAfter < 0.05f && m->lights[FolmExpander::LINK_LIGHT].getBrightness() == 1.f, "a light comes on with each trigger and fades, and the light by the name is on while a Folm is on the left");
		hand->inputs[Folm::GATE_INPUT].setVoltage(0.f);
		run(48000);

		forget();
		set(Folm::DIRECTION_PARAM, (float) FALL);
		play();
		check(semis(0) == 11 && semis(1) == 7 && semis(2) == 4 && semis(3) == 0 && rises[0] == 1 && rises[3] == 1, string::f("a falling roll: jack 1 is the highest note, the first played: %d, %d, %d, %d", semis(0), semis(1), semis(2), semis(3)));
		forget();
		chord({2.f, 5.f});
		play();
		check(semis(0) == 5 && semis(1) == 2 && semis(2) == 4 && semis(3) == 0 && rises[2] == 0 && rises[3] == 0, "a chord of two notes: jacks 1 and 2 take them, and 3 and 4 hold what they had and do not fire");
		forget();
		set(Folm::DIRECTION_PARAM, (float) RISE);
		chord({0.f, 2.f, 4.f, 5.f, 7.f, 9.f, 11.f, 12.f});
		play();
		bool all = true;
		static const int scale[NOTES] = {0, 2, 4, 5, 7, 9, 11, 12};
		for (int k = 0; k < NOTES; k++)
			all = all && rises[k] == 1 && semis(k) == scale[k];
		check(all, "eight notes: all eight pairs of jacks, in order");

		// a Folm that sends nothing (as when it is bypassed): its last message is not read again
		forget();
		handRuns = false;
		run(48000);
		handRuns = true;
		bool still = true;
		for (int k = 0; k < NOTES; k++)
			still = still && rises[k] == 0 && semis(k) == scale[k];
		check(still, "while the Folm sends nothing no trigger fires and the pitches are held");
		hand->onReset();
		m->onReset();
		run(10);
		check(semis(0) == 0 && semis(7) == 0, "with both reset every V/OCT is 0 V again");

		fresh();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelFolmExpander = createModel<FolmExpander, FolmExpanderWidget>("FolmExpander");
