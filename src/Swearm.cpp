// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Swearm: a supersaw voice. Seven saws round one pitch, whose beating can be
// held to a clock, which a gate can gather into one saw, whose spread goes on
// into a chord, and which wander on a path that repeats; then grit, a drive,
// a filter, a sub and an ADSR, with three LFOs. The sound is made in
// src/swarm (no Rack code there); this file is the panel, the screen and the
// jacks.
#include "plugin.hpp"
#include "swarm/Swearm.hpp"

using namespace swearm;

struct Swearm : Module {
	enum ParamId {
		TUNE_PARAM, SPREAD_PARAM, WIDTH_PARAM, WANDER_PARAM, BLOOM_PARAM, MIX_PARAM, SUB_PARAM,
		DRIVE_PARAM, GRIT_PARAM, CUTOFF_PARAM, RES_PARAM, ENV_PARAM,
		ATTACK_PARAM, DECAY_PARAM, SUSTAIN_PARAM, RELEASE_PARAM,
		SCALE_PARAM, ROOT_PARAM, GATHER_PARAM, INTIME_PARAM, NEW_PARAM,
		LFO_SPREAD_PARAM, LFO_CUTOFF_PARAM, LFO_WIDTH_PARAM, SYNC_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT_INPUT, GATE_INPUT, CLOCK_INPUT,
		SPREAD_INPUT, WIDTH_INPUT, WANDER_INPUT, DRIVE_INPUT, CUTOFF_INPUT, RES_INPUT,
		INPUTS_LEN
	};
	enum OutputId { LEFT_OUTPUT, RIGHT_OUTPUT, ENV_OUTPUT, OUTPUTS_LEN };
	enum LightId { GATHER_LIGHT, LIGHTS_LEN };
	enum { VOICES = 16 };

	static std::string seconds(float s) {
		return s < 1.f ? string::f("%.*f ms", s < 0.01f ? 1 : 0, 1000.f * s) : string::f("%.*f s", s < 10.f ? 2 : 1, s);
	}
	static std::string note(float volts) {
		const int nearest = (int) std::floor(volts * 12.f + 0.5f);
		const int cents = (int) std::floor((volts * 12.f - nearest) * 100.f + 0.5f);
		const int name = ((nearest % 12) + 12) % 12;
		std::string s = string::f("%s%d", noteName(name), 4 + (nearest - name) / 12);
		return cents ? s + string::f(" %+d", cents) : s;
	}
	struct TuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return note(getValue()); }
	};
	struct SpreadQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			return v <= 0.5f ? string::f("%.0f cents", outerCents(v)) : string::f("%.0f%% of the way to a chord", 200.f * (v - 0.5f));
		}
	};
	struct WanderQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.0f cents", WANDER_CENTS * getValue()); }
	};
	struct BloomQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return getValue() <= 0.f ? "at once" : seconds(bloomSeconds(getValue())); }
	};
	struct DriveQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.1f dB", 30.f * getValue()); }
	};
	struct CutoffQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float hz = cutoffHz(getValue());
			return hz < 1000.f ? string::f("%.0f Hz", hz) : string::f("%.1f kHz", hz / 1000.f);
		}
	};
	struct AttackQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return seconds(attackSeconds(getValue())); }
	};
	struct DecayQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return seconds(decaySeconds(getValue())); }
	};

	Common common;
	Voice voice[VOICES];
	int channels = 1;
	bool gateHigh[VOICES] = {};
	float heardVolts[VOICES];
	float heardNote[VOICES] = {};
	int heardScale = -1, heardRoot = -1;
	int third[VOICES], fifth[VOICES];
	dsp::BooleanTrigger newButton;
	int lightDivider = 0;
	// for the panel and the screen
	int scaleShown = SCALE_OFF, rootShown = 0, inTimeShown = IN_FREE, lfoShown[NUM_LFOS] = {LFO_OFF, LFO_OFF, LFO_OFF};
	bool syncShown = false, gatherShown = false, lockedShown = false;
	float pitchShown = -1.f, subShown = 0.f;

	Swearm() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<TuneQuantity>(TUNE_PARAM, -3.f, 3.f, -1.f, "Tune: the note with nothing at V/OCT");
		configParam<SpreadQuantity>(SPREAD_PARAM, 0.f, 1.f, 0.3f, "Spread: the saws apart, in detune to half way and then into a chord");
		configParam(WIDTH_PARAM, 0.f, 1.f, 0.7f, "Width: how far left and right the pairs are placed", "%", 0.f, 100.f);
		configParam<WanderQuantity>(WANDER_PARAM, 0.f, 1.f, 0.f, "Wander: how far each saw is pushed about, on a pattern that repeats");
		configParam<BloomQuantity>(BLOOM_PARAM, 0.f, 1.f, 0.f, "Bloom: how long SPREAD takes to open after a gate, with GATHER on");
		configParam(MIX_PARAM, 0.f, 1.f, 0.5f, "Mix: from the middle saw alone to the six round it alone", "%", 0.f, 100.f);
		configParam(SUB_PARAM, 0.f, 1.f, 0.f, "Sub: a sine an octave down, in the middle, after the filter", "%", 0.f, 100.f);
		configParam<DriveQuantity>(DRIVE_PARAM, 0.f, 1.f, 0.f, "Drive: the swarm into a soft clipper");
		configParam(GRIT_PARAM, 0.f, 1.f, 0.f, "Grit: plain saws that fold back, then the swarm held as an old machine would hold it", "%", 0.f, 100.f);
		configParam<CutoffQuantity>(CUTOFF_PARAM, 0.f, 1.f, 1.f, "Cutoff");
		configParam(RES_PARAM, 0.f, 1.f, 0.f, "Resonance", "%", 0.f, 100.f);
		configParam(ENV_PARAM, 0.f, 1.f, 0.f, "Env: how far the envelope opens the filter", " octaves", 0.f, ENV_OCTAVES);
		configParam<AttackQuantity>(ATTACK_PARAM, 0.f, 1.f, 0.189f, "Attack");
		configParam<DecayQuantity>(DECAY_PARAM, 0.f, 1.f, 0.539f, "Decay");
		configParam(SUSTAIN_PARAM, 0.f, 1.f, 0.7f, "Sustain", "%", 0.f, 100.f);
		configParam<DecayQuantity>(RELEASE_PARAM, 0.f, 1.f, 0.5765f, "Release");
		configSwitch(SCALE_PARAM, 0.f, NUM_SCALES - 1, SCALE_OFF, "Scale: the notes V/OCT is held to",
			{"Off", "Chromatic", "Major", "Minor", "Harmonic minor", "Dorian", "Phrygian", "Major pentatonic", "Minor pentatonic"});
		configSwitch(ROOT_PARAM, 0.f, 11.f, 0.f, "Root", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"});
		configSwitch(GATHER_PARAM, 0.f, 1.f, 0.f, "Gather: a gate pulls the saws together, so every note begins the same way", {"Off", "On"});
		configSwitch(INTIME_PARAM, 0.f, NUM_IN_TIME - 1, IN_FREE, "In time: the beating repeats once in this long, by the clock",
			{"Free", "1 beat", "2 beats", "1 bar", "2 bars", "4 bars"});
		configButton(NEW_PARAM, "New pattern for WANDER");
		static const char* const to[NUM_LFOS] = {"SPREAD", "CUTOFF", "WIDTH"};
		for (int i = 0; i < NUM_LFOS; i++)
			configSwitch(LFO_SPREAD_PARAM + i, 0.f, 3.f, 0.f, string::f("LFO to %s", to[i]), {"Off", "Slow", "Medium", "Fast"});
		configSwitch(SYNC_PARAM, 0.f, 1.f, 0.f, "LFO sync", {"Free", "Clock"});
		for (int id : {SCALE_PARAM, ROOT_PARAM, GATHER_PARAM, INTIME_PARAM, NEW_PARAM, LFO_SPREAD_PARAM, LFO_CUTOFF_PARAM, LFO_WIDTH_PARAM, SYNC_PARAM})
			getParamQuantity(id)->randomizeEnabled = false;

		configInput(VOCT_INPUT, "1 V/oct (polyphonic: a swarm for each channel)");
		configInput(GATE_INPUT, "Gate (with nothing here the envelope stands open)");
		configInput(CLOCK_INPUT, "Clock, a pulse a beat: for IN TIME, WANDER's steps and the LFOs' SYNC");
		configInput(SPREAD_INPUT, "Spread CV (10 V = the whole knob)");
		configInput(WIDTH_INPUT, "Width CV (10 V = the whole knob)");
		configInput(WANDER_INPUT, "Wander CV (10 V = the whole knob)");
		configInput(DRIVE_INPUT, "Drive CV (10 V = the whole knob)");
		configInput(CUTOFF_INPUT, "Cutoff CV (1 V/oct)");
		configInput(RES_INPUT, "Resonance CV (10 V = the whole knob)");
		configOutput(LEFT_OUTPUT, "Left (both sides, with nothing in Right)");
		configOutput(RIGHT_OUTPUT, "Right (both sides, with nothing in Left)");
		configOutput(ENV_OUTPUT, "Envelope, 0 to 10 V");
		configLight(GATHER_LIGHT, "Gather");

		for (int c = 0; c < VOICES; c++) {
			heardVolts[c] = NAN;
			third[c] = 4;
			fifth[c] = 7;
		}
		common.pattern = random::u32() | 1u;
	}

	void onReset() override {
		for (Voice& v : voice)
			v.reset();
		common.reset();
		common.pattern = random::u32() | 1u;
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "pattern", json_integer(common.pattern));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* j = json_object_get(root, "pattern");
		if (json_is_integer(j))
			common.pattern = (uint32_t) json_integer_value(j);
	}

	void process(const ProcessArgs& args) override {
		const int now = std::max(1, std::min((int) VOICES, inputs[VOCT_INPUT].getChannels()));
		for (int c = now; c < channels; c++)
			voice[c].reset();
		channels = now;

		const int scale = clamp((int) std::round(params[SCALE_PARAM].getValue()), 0, NUM_SCALES - 1);
		const int root = clamp((int) std::round(params[ROOT_PARAM].getValue()), 0, 11);
		int speed[NUM_LFOS];
		for (int i = 0; i < NUM_LFOS; i++)
			speed[i] = clamp((int) std::round(params[LFO_SPREAD_PARAM + i].getValue()), 0, 3) - 1;
		const bool sync = params[SYNC_PARAM].getValue() > 0.5f;
		if (newButton.process(params[NEW_PARAM].getValue() > 0.5f))
			common.pattern = random::u32() | 1u;
		common.process(args.sampleTime, inputs[CLOCK_INPUT].isConnected(), inputs[CLOCK_INPUT].getVoltage(), speed, sync);

		VoiceInput in;
		const float tune = params[TUNE_PARAM].getValue();
		const float spread = params[SPREAD_PARAM].getValue() + LFO_SPREAD_DEPTH * common.lfo[0];
		const float width = params[WIDTH_PARAM].getValue() + LFO_WIDTH_DEPTH * common.lfo[2];
		const float cutoff = cutoffOctaves(params[CUTOFF_PARAM].getValue()) + LFO_CUTOFF_DEPTH * common.lfo[1];
		const float wander = params[WANDER_PARAM].getValue(), drive = params[DRIVE_PARAM].getValue(), res = params[RES_PARAM].getValue();
		in.bloom = params[BLOOM_PARAM].getValue();
		in.mix = params[MIX_PARAM].getValue();
		in.sub = params[SUB_PARAM].getValue();
		in.grit = params[GRIT_PARAM].getValue();
		in.env = params[ENV_PARAM].getValue();
		in.attack = params[ATTACK_PARAM].getValue();
		in.decay = params[DECAY_PARAM].getValue();
		in.sustain = params[SUSTAIN_PARAM].getValue();
		in.release = params[RELEASE_PARAM].getValue();
		in.gather = params[GATHER_PARAM].getValue() > 0.5f;
		in.inTime = clamp((int) std::round(params[INTIME_PARAM].getValue()), 0, NUM_IN_TIME - 1);
		in.gateConnected = inputs[GATE_INPUT].isConnected();

		// With one output patched it carries both sides.
		const bool leftOut = outputs[LEFT_OUTPUT].isConnected(), rightOut = outputs[RIGHT_OUTPUT].isConnected();
		const bool both = leftOut == rightOut;
		const bool scaleChanged = scale != heardScale || root != heardRoot;
		heardScale = scale;
		heardRoot = root;
		for (int c = 0; c < channels; c++) {
			const float volts = inputs[VOCT_INPUT].getVoltage(c);
			if (volts != heardVolts[c] || scaleChanged) {
				heardVolts[c] = volts;
				heardNote[c] = quantise(volts, scale, root);
				chordOver(heardNote[c], scale, root, third[c], fifth[c]);
			}
			in.pitch = heardNote[c] + tune;
			in.third = third[c];
			in.fifth = fifth[c];
			in.spread = clamp(spread + inputs[SPREAD_INPUT].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			in.width = clamp(width + inputs[WIDTH_INPUT].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			in.wander = clamp(wander + inputs[WANDER_INPUT].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			in.drive = clamp(drive + inputs[DRIVE_INPUT].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			in.cutoff = cutoff + inputs[CUTOFF_INPUT].getPolyVoltage(c);
			in.resonance = clamp(res + inputs[RES_INPUT].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			const float gate = inputs[GATE_INPUT].getPolyVoltage(c);
			if (gate >= 1.f)
				gateHigh[c] = true;
			else if (!(gate > 0.5f))
				gateHigh[c] = false;
			in.gate = gateHigh[c];
			float left = 0.f, right = 0.f;
			voice[c].process(in, common, args.sampleRate, left, right);
			if (!both)
				left = right = 0.5f * (left + right);
			outputs[LEFT_OUTPUT].setVoltage(left, c);
			outputs[RIGHT_OUTPUT].setVoltage(right, c);
			outputs[ENV_OUTPUT].setVoltage(10.f * voice[c].envelope(), c);
			if (c == 0)
				pitchShown = in.pitch;
		}
		outputs[LEFT_OUTPUT].setChannels(channels);
		outputs[RIGHT_OUTPUT].setChannels(channels);
		outputs[ENV_OUTPUT].setChannels(channels);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[GATHER_LIGHT].setBrightness(in.gather ? 1.f : 0.f);
			scaleShown = scale;
			rootShown = root;
			inTimeShown = in.inTime;
			for (int i = 0; i < NUM_LFOS; i++)
				lfoShown[i] = speed[i];
			syncShown = sync;
			gatherShown = in.gather;
			lockedShown = common.locked;
			subShown = in.sub;
		}
	}
};

// ---------------------------------------------------------------- widget

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TRBoneLight : TBase {
	TRBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};

// Where things sit, in pixels (the panel is 495 by 380): the screen across
// the top, then eleven columns with the same rows in each. Knobs in the
// first two rows, buttons under them, then a row of CV jacks, then what goes
// in and what comes out.
inline float col(int i) { return 27.f + 44.f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 35.f, SCREEN_W = 467.f, SCREEN_H = 64.f;
const float Y_HEAD = 111.f, Y_A = 145.f, Y_B = 196.f, Y_C = 238.f, Y_JACK = 283.f, ROW_IO = 346.f;
const float PRINT_STRENGTH = 0.10f; // how visible the picture behind the panel is, 0 to 1
const float PRINT_HEIGHT = 198.f, PRINT_FOOT = 301.f; // how tall it is drawn, and where its foot is
const int C_TUNE = 0, C_SPREAD = 1, C_WIDTH = 2, C_WANDER = 3, C_DRIVE = 4, C_CUTOFF = 5, C_RES = 6, C_ATTACK = 7, C_DECAY = 8, C_SUSTAIN = 9, C_RELEASE = 10;

// A button that steps through a few choices; the name under it says which.
struct StepButton : VCVButton {
	StepButton() { momentary = false; }
	void onChange(const ChangeEvent& e) override {}
};

// The screen: the seven saws as lines where they sit in pitch, either side of
// the note, brighter as they come into line; the sub under them; and what the
// swarm is being held to.
struct SwearmScreen : TransparentWidget {
	Swearm* module = NULL;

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

		// what the browser shows, with no module behind it
		float semis[SAWS], level[SAWS], together = 0.25f, sub = 0.4f, env = 1.f, pitch = -1.f;
		int inTime = IN_BAR;
		bool locked = true, gather = true;
		for (int i = 0; i < SAWS; i++) {
			semis[i] = sawSemis(i, 0.62f, 3, 7);
			level[i] = 1.f;
		}
		if (module) {
			const Voice& v = module->voice[0];
			for (int i = 0; i < SAWS; i++) {
				semis[i] = v.semis[i];
				level[i] = v.level[i];
			}
			together = v.coherence;
			env = v.envelope();
			sub = module->subShown;
			pitch = module->pitchShown;
			inTime = module->inTimeShown;
			locked = module->lockedShown;
			gather = module->gatherShown;
		}

		// Pitch runs left to right, the note in the middle, squeezed towards
		// the edges so that a few cents and an octave can both be seen.
		const float middle = w / 2.f, reach = w / 2.f - 14.f, foot = h - 13.f, tall = h - 30.f;
		auto across = [&](float s) { return middle + (s < 0.f ? -1.f : 1.f) * reach * std::sqrt(std::min(std::fabs(s), 13.f) / 13.f); };
		std::shared_ptr<window::Font> mono = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
		const bool lettered = mono && mono->handle >= 0;
		nvgBeginPath(vg);
		nvgRect(vg, 4.f, foot, w - 8.f, 1.f);
		nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 90));
		nvgFill(vg);
		static const struct { float s; const char* text; } marks[] = {{-12.f, "-8VE"}, {-7.f, "-5TH"}, {-1.f, "-1"}, {0.f, "0"}, {1.f, "+1"}, {7.f, "+5TH"}, {12.f, "+8VE"}};
		if (lettered) {
			nvgFontFaceId(vg, mono->handle);
			nvgFontSize(vg, 7.f);
			nvgTextLetterSpacing(vg, 0.4f);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		}
		for (const auto& m : marks) {
			nvgBeginPath(vg);
			nvgRect(vg, across(m.s) - 0.5f, foot, 1.f, 3.f);
			nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 150));
			nvgFill(vg);
			if (lettered) {
				nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 200));
				nvgText(vg, across(m.s), h - 3.5f, m.text, NULL);
			}
		}
		// the sub: a short wide mark an octave down
		if (sub > 0.f) {
			nvgBeginPath(vg);
			nvgRect(vg, across(-12.f) - 4.f, foot - 0.35f * tall * sub * env, 8.f, 0.35f * tall * sub * env);
			nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 170));
			nvgFill(vg);
		}
		// the saws
		const float glow = 0.45f + 0.55f * clamp(together, 0.f, 1.f);
		for (int i = 0; i < SAWS; i++) {
			const float x = across(semis[i]), up = tall * clamp(level[i], 0.f, 1.f) * (0.25f + 0.75f * clamp(env, 0.f, 1.f)) * (i == MIDDLE ? 1.f : 0.86f);
			if (up <= 0.f)
				continue;
			NVGcolor c = i == MIDDLE ? blood : bone;
			c.a = glow;
			nvgBeginPath(vg);
			nvgRect(vg, x - 0.9f, foot - up, 1.8f, up);
			nvgFillColor(vg, c);
			nvgFill(vg);
		}
		if (lettered) {
			nvgFontSize(vg, 9.f);
			nvgTextLetterSpacing(vg, 0.6f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
			nvgFillColor(vg, bone);
			nvgText(vg, 6.f, 5.f, Swearm::note(pitch).c_str(), NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
			std::string state = inTime == IN_FREE ? "FREE" : std::string("IN TIME ") + inTimeName(inTime) + (locked ? "" : " (NO CLOCK)");
			nvgFillColor(vg, inTime != IN_FREE && locked ? blood : ash);
			const float edge = w - 6.f;
			nvgText(vg, edge, 5.f, state.c_str(), NULL);
			if (gather) {
				float bounds[4] = {};
				nvgTextBounds(vg, edge, 5.f, state.c_str(), NULL, bounds);
				nvgFillColor(vg, bone);
				nvgText(vg, bounds[0] - 9.f, 5.f, "GATHER", NULL);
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

struct SwearmLabels : TransparentWidget {
	Swearm* module = NULL;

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

		// The picture behind everything, pale on the black and very faint: a
		// skep and seven bees, at its own shape (1440 by 800), in the middle
		// of the panel, from under the screen to just above the rule over
		// the row of ins and outs.
		std::shared_ptr<window::Image> print = APP->window->loadImage(asset::plugin(pluginInstance, "res/swearm-bees.png"));
		if (print && print->handle >= 0) {
			const float h = PRINT_HEIGHT, w = h * 1440.f / 800.f;
			const float x = (box.size.x - w) / 2.f, y = PRINT_FOOT - h;
			nvgBeginPath(vg);
			nvgRect(vg, x, y, w, h);
			nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, print->handle, PRINT_STRENGTH));
			nvgFill(vg);
		}

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 56.f, h = w * ih / iw;
				const float x = 0.5f * (col(C_CUTOFF) + col(C_RES)) - w / 2.f, y = Y_C + 3.f - h / 2.f;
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
		float end = nvgText(vg, 16.f, 21.f, "SWEARM", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 8.f, 21.f, "SUPERSAW VOICE", NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, box.size.x - 14.f, 21.f, "RASKELD MODULAR", NULL);

		// what each part of the panel is
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.6f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const struct { int from, to; float y; const char* text; } heads[] = {
			{C_TUNE, C_TUNE, Y_HEAD, "PITCH"}, {C_SPREAD, C_WANDER, Y_HEAD, "SWARM"}, {C_DRIVE, C_DRIVE, Y_HEAD, "DIRT"},
			{C_CUTOFF, C_RES, Y_HEAD, "FILTER"}, {C_ATTACK, C_RELEASE, Y_HEAD, "ENVELOPE"}, {C_ATTACK, C_RELEASE, Y_B - 5.f, "LFOS"},
		};
		for (const auto& h : heads)
			nvgText(vg, 0.5f * (col(h.from) + col(h.to)) + 0.8f, h.y, h.text, NULL);
		// a rule either side of LFOS, as the sections above have theirs
		nvgBeginPath(vg);
		nvgRect(vg, col(C_ATTACK) - 16.f, Y_B - 7.5f, 0.5f * (col(C_RELEASE) - col(C_ATTACK)) - 2.f, 1.f);
		nvgRect(vg, 0.5f * (col(C_ATTACK) + col(C_RELEASE)) + 18.f, Y_B - 7.5f, 0.5f * (col(C_RELEASE) - col(C_ATTACK)) - 2.f, 1.f);
		nvgFillColor(vg, nvgRGB(0x26, 0x26, 0x26));
		nvgFill(vg);

		// names, above each control
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		static const struct { int c; float y; const char* text; } names[] = {
			{C_TUNE, Y_A - 23.f, "TUNE"}, {C_SPREAD, Y_A - 23.f, "SPREAD"}, {C_WIDTH, Y_A - 23.f, "WIDTH"}, {C_WANDER, Y_A - 23.f, "WANDER"},
			{C_DRIVE, Y_A - 23.f, "DRIVE"}, {C_CUTOFF, Y_A - 23.f, "CUTOFF"}, {C_RES, Y_A - 23.f, "RES"},
			{C_ATTACK, Y_A - 23.f, "ATTACK"}, {C_DECAY, Y_A - 23.f, "DECAY"}, {C_SUSTAIN, Y_A - 23.f, "SUSTAIN"}, {C_RELEASE, Y_A - 23.f, "RELEASE"},
			{C_TUNE, Y_B - 21.f, "SCALE"}, {C_SPREAD, Y_B - 21.f, "BLOOM"}, {C_WIDTH, Y_B - 21.f, "MIX"}, {C_WANDER, Y_B - 21.f, "SUB"},
			{C_DRIVE, Y_B - 21.f, "GRIT"}, {C_CUTOFF, Y_B - 21.f, "ENV"},
			{C_TUNE, Y_C - 14.f, "ROOT"}, {C_SPREAD, Y_C - 14.f, "GATHER"}, {C_WIDTH, Y_C - 14.f, "IN TIME"}, {C_WANDER, Y_C - 14.f, "NEW"},
			{C_ATTACK, Y_C - 14.f, "SPREAD"}, {C_DECAY, Y_C - 14.f, "CUTOFF"}, {C_SUSTAIN, Y_C - 14.f, "WIDTH"}, {C_RELEASE, Y_C - 14.f, "SYNC"},
			{C_TUNE, Y_JACK - 16.f, "V/OCT"},
			{0, ROW_IO - 17.5f, "GATE"}, {1, ROW_IO - 17.5f, "CLOCK"},
		};
		for (const auto& n : names)
			nvgText(vg, col(n.c) + 0.75f, n.y, n.text, NULL);

		// The outputs, on their bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, col(8) + 0.5f, ROW_IO - 17.5f, "ENV", NULL);
		nvgText(vg, col(9) + 0.5f, ROW_IO - 17.5f, "OUT L", NULL);
		nvgText(vg, col(10) + 0.5f, ROW_IO - 17.5f, "OUT R", NULL);

		// Each of the other jacks is the CV for the knob at the top of its column.
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.2f);
		for (int c : {C_SPREAD, C_WIDTH, C_WANDER, C_DRIVE, C_CUTOFF, C_RES})
			nvgText(vg, col(c) + 0.6f, Y_JACK - 16.f, "CV", NULL);

		// What each stepping control is set to, in red under it.
		static const char* const scales[NUM_SCALES] = {"OFF", "CHROM", "MAJOR", "MINOR", "HARM", "DORIAN", "PHRYG", "MAJ P", "MIN P"};
		static const char* const speeds[4] = {"OFF", "SLOW", "MEDIUM", "FAST"};
		const Swearm* m = module;
		nvgFillColor(vg, blood);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgText(vg, col(C_TUNE) + 0.6f, Y_B + 17.f, scales[clamp(m ? m->scaleShown : (int) SCALE_MINOR, 0, NUM_SCALES - 1)], NULL);
		nvgText(vg, col(C_TUNE) + 0.6f, Y_C + 17.f, noteName(m ? m->rootShown : 0), NULL);
		nvgText(vg, col(C_WIDTH) + 0.6f, Y_C + 17.f, inTimeName(m ? m->inTimeShown : (int) IN_BAR), NULL);
		static const int lfoAt[NUM_LFOS] = {C_ATTACK, C_DECAY, C_SUSTAIN};
		for (int i = 0; i < NUM_LFOS; i++)
			nvgText(vg, col(lfoAt[i]) + 0.6f, Y_C + 17.f, speeds[clamp((m ? m->lfoShown[i] : i) + 1, 0, 3)], NULL);
		nvgText(vg, col(C_RELEASE) + 0.6f, Y_C + 17.f, (m ? m->syncShown : true) ? "CLOCK" : "FREE", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct SwearmWidget : ModuleWidget {
	SwearmWidget(Swearm* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Swearm.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		SwearmLabels* labels = new SwearmLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		SwearmScreen* screen = new SwearmScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		// pitch
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_TUNE), Y_A), module, Swearm::TUNE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_TUNE), Y_B), module, Swearm::SCALE_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_TUNE), Y_C), module, Swearm::ROOT_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_TUNE), Y_JACK), module, Swearm::VOCT_INPUT));

		// the swarm
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_SPREAD), Y_A), module, Swearm::SPREAD_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_WIDTH), Y_A), module, Swearm::WIDTH_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_WANDER), Y_A), module, Swearm::WANDER_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_SPREAD), Y_B), module, Swearm::BLOOM_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_WIDTH), Y_B), module, Swearm::MIX_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_WANDER), Y_B), module, Swearm::SUB_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(C_SPREAD), Y_C), module, Swearm::GATHER_PARAM, Swearm::GATHER_LIGHT));
		addParam(createParamCentered<StepButton>(Vec(col(C_WIDTH), Y_C), module, Swearm::INTIME_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(col(C_WANDER), Y_C), module, Swearm::NEW_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_SPREAD), Y_JACK), module, Swearm::SPREAD_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_WIDTH), Y_JACK), module, Swearm::WIDTH_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_WANDER), Y_JACK), module, Swearm::WANDER_INPUT));

		// dirt and the filter
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_DRIVE), Y_A), module, Swearm::DRIVE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_DRIVE), Y_B), module, Swearm::GRIT_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_CUTOFF), Y_A), module, Swearm::CUTOFF_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_RES), Y_A), module, Swearm::RES_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_CUTOFF), Y_B), module, Swearm::ENV_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_DRIVE), Y_JACK), module, Swearm::DRIVE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_CUTOFF), Y_JACK), module, Swearm::CUTOFF_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_RES), Y_JACK), module, Swearm::RES_INPUT));

		// the envelope, and the LFOs under it
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_ATTACK), Y_A), module, Swearm::ATTACK_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_DECAY), Y_A), module, Swearm::DECAY_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_SUSTAIN), Y_A), module, Swearm::SUSTAIN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_RELEASE), Y_A), module, Swearm::RELEASE_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_ATTACK), Y_C), module, Swearm::LFO_SPREAD_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_DECAY), Y_C), module, Swearm::LFO_CUTOFF_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_SUSTAIN), Y_C), module, Swearm::LFO_WIDTH_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_RELEASE), Y_C), module, Swearm::SYNC_PARAM));

		// what goes in, and what comes out
		addInput(createInputCentered<PJ301MPort>(Vec(col(0), ROW_IO), module, Swearm::GATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(1), ROW_IO), module, Swearm::CLOCK_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(8), ROW_IO), module, Swearm::ENV_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(9), ROW_IO), module, Swearm::LEFT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(10), ROW_IO), module, Swearm::RIGHT_OUTPUT));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: drive process() directly and log what came
	// out, to swearm-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Swearm* m = dynamic_cast<Swearm*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("swearm-selftest.log").c_str(), "w");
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
		const double PI = 3.14159265358979323846;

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
		std::vector<float> left, right;
		long clockEvery = 0, at = 0;
		auto play = [&](int samples, int channel = 0) {
			left.clear();
			right.clear();
			for (int i = 0; i < samples; i++) {
				if (clockEvery > 0)
					plug(Swearm::CLOCK_INPUT, at % clockEvery < 48 ? 10.f : 0.f);
				m->process(args);
				args.frame++;
				at++;
				left.push_back(m->outputs[Swearm::LEFT_OUTPUT].getVoltage(channel));
				right.push_back(m->outputs[Swearm::RIGHT_OUTPUT].getVoltage(channel));
			}
		};
		auto sizeAt = [&](const std::vector<float>& x, double hz, size_t from = 0) {
			double re = 0, im = 0, sum = 0;
			const size_t n = x.size() - from;
			for (size_t i = 0; i < n; i++) {
				const double w = 0.5 - 0.5 * std::cos(2.0 * PI * (i + 0.5) / n);
				re += w * x[from + i] * std::cos(2.0 * PI * hz * i / args.sampleRate);
				im += w * x[from + i] * std::sin(2.0 * PI * hz * i / args.sampleRate);
				sum += w;
			}
			return 2.0 * std::sqrt(re * re + im * im) / sum;
		};
		auto most = [](const std::vector<float>& x, size_t from = 0) {
			float top = 0.f;
			for (size_t i = from; i < x.size(); i++)
				top = std::max(top, std::fabs(x[i]));
			return top;
		};
		auto apart = [](const std::vector<float>& a, const std::vector<float>& b) {
			float top = 0.f;
			for (size_t i = 0; i < std::min(a.size(), b.size()); i++)
				top = std::max(top, std::fabs(a[i] - b[i]));
			return top;
		};
		auto fresh = [&]() {
			for (int i = 0; i < Swearm::PARAMS_LEN; i++)
				m->params[i].setValue(m->paramQuantities[i]->getDefaultValue());
			for (int i = 0; i < Swearm::INPUTS_LEN; i++)
				unplug(i);
			clockEvery = 0;
			m->outputs[Swearm::LEFT_OUTPUT].channels = m->outputs[Swearm::RIGHT_OUTPUT].channels = m->outputs[Swearm::ENV_OUTPUT].channels = 1;
			const uint32_t pattern = m->common.pattern;
			m->onReset();
			m->common.pattern = pattern;
			play(64);
		};
		const float a440 = std::log2(440.f / FREQ_C4);

		fresh();
		check(name(Swearm::TUNE_PARAM) == "C3" && name(Swearm::SPREAD_PARAM) == "25 cents" && name(Swearm::CUTOFF_PARAM) == "20.0 kHz" && name(Swearm::BLOOM_PARAM) == "at once",
			"a new one: C3, a quarter of a semitone of SPREAD, the filter open (" + name(Swearm::TUNE_PARAM) + ", " + name(Swearm::SPREAD_PARAM) + ", " + name(Swearm::CUTOFF_PARAM) + ")");
		check(name(Swearm::ATTACK_PARAM) == "5.0 ms" && name(Swearm::DECAY_PARAM) == "301 ms" && name(Swearm::RELEASE_PARAM) == "400 ms" && name(Swearm::DRIVE_PARAM) == "0.0 dB" && name(Swearm::WANDER_PARAM) == "0 cents",
			"the envelope's times read in time (" + name(Swearm::ATTACK_PARAM) + ", " + name(Swearm::DECAY_PARAM) + ", " + name(Swearm::RELEASE_PARAM) + ")");
		play(48000);
		check(most(left, 4800) > 2.f && most(right, 4800) > 2.f && apart(left, right) > 0.5f && m->outputs[Swearm::ENV_OUTPUT].getVoltage() > 9.99f, "with nothing patched it sounds, in stereo, the envelope open");

		// pitch
		fresh();
		set(Swearm::MIX_PARAM, 0.f);
		set(Swearm::TUNE_PARAM, 0.f);
		plug(Swearm::VOCT_INPUT, a440);
		play(4800);
		play(48000);
		check(sizeAt(left, 440.0, 4800) > 2.8 && left == right, string::f("V/OCT and TUNE: the middle saw alone at A, the same on both sides (%.2f V at 440 Hz)", sizeAt(left, 440.0, 4800)));
		set(Swearm::TUNE_PARAM, -1.f);
		play(48000);
		check(sizeAt(left, 220.0, 4800) > 2.8 && Swearm::note(m->pitchShown).substr(0, 2) == "A3", "TUNE an octave down: A3, and the screen says so");
		set(Swearm::SCALE_PARAM, SCALE_MAJOR);
		plug(Swearm::VOCT_INPUT, 1.2f / 12.f);
		play(4800);
		check(std::fabs(m->pitchShown - (-1.f + 2.f / 12.f)) < 1e-5f && m->third[0] == 3 && m->fifth[0] == 7 && m->scaleShown == SCALE_MAJOR, "SCALE: a note between C and D goes to D, whose chord in C major is minor");
		set(Swearm::ROOT_PARAM, 1.f);
		play(4800);
		check(std::fabs(m->pitchShown - (-1.f + 1.f / 12.f)) < 1e-5f && m->rootShown == 1, "ROOT: in C# major it goes to C#");

		// the swarm
		fresh();
		set(Swearm::TUNE_PARAM, 0.f);
		plug(Swearm::VOCT_INPUT, a440);
		set(Swearm::SPREAD_PARAM, 0.5f);
		play(4800);
		check(std::fabs(m->voice[0].semis[6] - 1.f) < 1e-3f && name(Swearm::SPREAD_PARAM) == "100 cents", "SPREAD at half: a semitone out");
		plug(Swearm::SPREAD_INPUT, -2.5f);
		play(4800);
		check(std::fabs(m->voice[0].semis[6] - 0.1719f) < 1e-3f, "its jack takes it back");
		plug(Swearm::SPREAD_INPUT, 5.f);
		play(4800);
		check(std::fabs(m->voice[0].semis[6] - 12.f) < 1e-3f && std::fabs(m->voice[0].semis[4] - 4.f) < 1e-3f, "or on to the chord");
		unplug(Swearm::SPREAD_INPUT);
		set(Swearm::WIDTH_PARAM, 0.f);
		play(4800);
		play(4800);
		check(left == right, "WIDTH at nothing: one side is the other");
		plug(Swearm::WIDTH_INPUT, 10.f);
		play(4800);
		check(apart(left, right) > 1.f, "its jack opens it");
		unplug(Swearm::WIDTH_INPUT);
		set(Swearm::WIDTH_PARAM, 0.7f);
		m->outputs[Swearm::RIGHT_OUTPUT].channels = 0;
		play(4800);
		check(left == right && most(left) > 2.f, "with only one output patched it carries both sides");
		m->outputs[Swearm::RIGHT_OUTPUT].channels = 1;
		set(Swearm::SUB_PARAM, 1.f);
		set(Swearm::CUTOFF_PARAM, 0.f);
		play(48000);
		check(std::fabs(sizeAt(left, 220.0, 4800) - 4.5) < 0.2, string::f("SUB: an octave down, under a shut filter (%.2f V)", sizeAt(left, 220.0, 4800)));

		// the gate and the envelope
		fresh();
		plug(Swearm::GATE_INPUT, 0.f);
		play(48000);
		play(4800);
		check(most(left) == 0.f && m->outputs[Swearm::ENV_OUTPUT].getVoltage() == 0.f, "a cable in GATE and no gate: silence, once it has let go");
		plug(Swearm::GATE_INPUT, 10.f);
		play(48000);
		check(most(left, 24000) > 1.f && std::fabs(m->outputs[Swearm::ENV_OUTPUT].getVoltage() - 7.f) < 0.05f, string::f("a gate: it sounds, and ENV settles at SUSTAIN (%.2f V)", m->outputs[Swearm::ENV_OUTPUT].getVoltage()));
		plug(Swearm::GATE_INPUT, 0.f);
		play(48000);
		check(most(left, 40000) == 0.f, "the gate gone: RELEASE, then nothing");
		set(Swearm::CUTOFF_PARAM, 0.2f);
		set(Swearm::SUSTAIN_PARAM, 1.f);
		plug(Swearm::GATE_INPUT, 10.f);
		play(48000);
		const double dull = sizeAt(left, 1308.1, 9600);
		set(Swearm::ENV_PARAM, 1.f);
		play(48000);
		check(sizeAt(left, 1308.1, 9600) > 10.0 * dull, "ENV: the envelope opens the filter");
		set(Swearm::ENV_PARAM, 0.f);
		plug(Swearm::CUTOFF_INPUT, 5.f);
		play(48000);
		check(sizeAt(left, 1308.1, 9600) > 10.0 * dull, "and so does 5 V at CUTOFF's jack");
		unplug(Swearm::CUTOFF_INPUT);
		set(Swearm::CUTOFF_PARAM, 0.5f);
		play(48000);
		const double flat = sizeAt(left, 654.06, 9600);
		plug(Swearm::RES_INPUT, 10.f);
		play(48000);
		check(sizeAt(left, 654.06, 9600) > 2.0 * flat, "RES's jack lifts the corner");
		unplug(Swearm::RES_INPUT);
		set(Swearm::CUTOFF_PARAM, 1.f);
		play(48000);
		const float plain = most(left, 24000);
		plug(Swearm::DRIVE_INPUT, 10.f);
		play(48000);
		check(most(left, 24000) < 1.3f * plain + 1.f && name(Swearm::DRIVE_PARAM) == "0.0 dB", "DRIVE's jack: driven, and no louder for it");
		unplug(Swearm::DRIVE_INPUT);

		// GATHER and BLOOM
		fresh();
		set(Swearm::ATTACK_PARAM, 0.f);
		set(Swearm::RELEASE_PARAM, 0.f);
		set(Swearm::GATHER_PARAM, 1.f);
		plug(Swearm::GATE_INPUT, 0.f);
		play(4800);
		plug(Swearm::GATE_INPUT, 10.f);
		play(9600);
		const std::vector<float> first = left;
		plug(Swearm::GATE_INPUT, 0.f);
		play(7001);
		plug(Swearm::GATE_INPUT, 10.f);
		play(9600);
		check(left == first && m->lights[Swearm::GATHER_LIGHT].getBrightness() == 1.f && m->gatherShown, "GATHER: two notes begin the same way, to the sample");
		set(Swearm::GATHER_PARAM, 0.f);
		plug(Swearm::GATE_INPUT, 0.f);
		play(7001);
		plug(Swearm::GATE_INPUT, 10.f);
		play(9600);
		check(apart(left, first) > 1.f, "and without it they do not");
		set(Swearm::GATHER_PARAM, 1.f);
		set(Swearm::BLOOM_PARAM, 0.5f);
		plug(Swearm::GATE_INPUT, 0.f);
		play(4800);
		plug(Swearm::GATE_INPUT, 10.f);
		play(480);
		const float early = m->voice[0].semis[6];
		play(24000);
		check(early < 0.01f && m->voice[0].semis[6] > 0.2f && name(Swearm::BLOOM_PARAM) == "283 ms", "BLOOM: the saws start as one and open to where SPREAD is");

		// the clock, IN TIME, WANDER and the LFOs
		fresh();
		set(Swearm::TUNE_PARAM, std::log2(220.f / FREQ_C4));
		set(Swearm::INTIME_PARAM, IN_BEAT);
		play(4800);
		check(m->inTimeShown == IN_BEAT && !m->lockedShown && m->voice[0].lockCycles[6] == 0.f, "IN TIME with no clock: it waits, and runs free");
		clockEvery = 24000;
		at = 0;
		play(24000 * 3);
		play(24000 * 2);
		std::vector<float> beat1(left.begin(), left.begin() + 24000), beat2(left.begin() + 24000, left.end());
		check(m->lockedShown && apart(beat1, beat2) < 0.02f && m->voice[0].lockCycles[6] >= 3.f, string::f("with a clock: each beat the same as the last (to %.4f V)", apart(beat1, beat2)));
		set(Swearm::INTIME_PARAM, IN_FREE);
		play(24000 * 2);
		beat1.assign(left.begin(), left.begin() + 24000);
		beat2.assign(left.begin() + 24000, left.end());
		check(apart(beat1, beat2) > 0.5f, "in FREE they are not");
		set(Swearm::WANDER_PARAM, 1.f);
		float far = 0.f;
		for (int i = 0; i < 2400; i++) {
			play(160);
			far = std::max(far, std::fabs(m->voice[0].semis[6] - sawSemis(6, 0.3f, 4, 7)));
		}
		check(far > 0.05f && far < 0.42f, string::f("WANDER pushes the saws about (as far as %.0f cents)", far * 100.f));
		set(Swearm::WANDER_PARAM, 0.f);
		plug(Swearm::WANDER_INPUT, 10.f);
		far = 0.f;
		for (int i = 0; i < 2400; i++) {
			play(160);
			far = std::max(far, std::fabs(m->voice[0].semis[6] - sawSemis(6, 0.3f, 4, 7)));
		}
		check(far > 0.05f, "and so does its jack");
		unplug(Swearm::WANDER_INPUT);
		const uint32_t pattern = m->common.pattern;
		set(Swearm::NEW_PARAM, 1.f);
		play(64);
		set(Swearm::NEW_PARAM, 0.f);
		play(64);
		check(m->common.pattern != pattern, "NEW makes another pattern");
		json_t* saved = m->dataToJson();
		const uint32_t kept = m->common.pattern;
		m->common.pattern = 5;
		m->dataFromJson(saved);
		json_decref(saved);
		check(m->common.pattern == kept, "and the patch keeps it");
		set(Swearm::LFO_SPREAD_PARAM, 3.f);
		float low = 99.f, high = 0.f;
		for (int i = 0; i < 300; i++) {
			play(160);
			low = std::min(low, m->voice[0].semis[6]);
			high = std::max(high, m->voice[0].semis[6]);
		}
		check(m->lfoShown[0] == LFO_FAST && std::fabs(low - sawSemis(6, 0.3f, 4, 7)) < 0.01f && std::fabs(high - sawSemis(6, 0.5f, 4, 7)) < 0.01f, string::f("the LFO to SPREAD adds as much as a fifth of the knob (%.3f to %.3f semitones)", low, high));
		set(Swearm::SYNC_PARAM, 1.f);
		play(24000 - (int) (at % 24000) + 1);
		const float onBeat = m->common.lfo[0];
		play(12000);
		check(onBeat < 0.001f && m->common.lfo[0] > 0.999f && m->syncShown, "with SYNC a cycle begins on a beat");
		set(Swearm::LFO_SPREAD_PARAM, 0.f);
		set(Swearm::LFO_CUTOFF_PARAM, 2.f);
		set(Swearm::LFO_WIDTH_PARAM, 1.f);
		play(4800);
		check(m->lfoShown[0] == LFO_OFF && m->lfoShown[1] == LFO_MEDIUM && m->lfoShown[2] == LFO_SLOW && m->common.lfo[0] == 0.f && m->common.lfo[1] > 0.f, "each LFO has its own speed, and off is off");

		// a chord at V/OCT
		fresh();
		set(Swearm::TUNE_PARAM, 0.f);
		set(Swearm::MIX_PARAM, 0.f);
		plug(Swearm::VOCT_INPUT, 0.f, 0);
		plug(Swearm::VOCT_INPUT, a440, 1);
		plug(Swearm::VOCT_INPUT, 1.f, 2);
		plug(Swearm::GATE_INPUT, 10.f, 0);
		plug(Swearm::GATE_INPUT, 0.f, 1);
		plug(Swearm::GATE_INPUT, 10.f, 2);
		play(48000, 2);
		const double top = sizeAt(left, 2.0 * FREQ_C4, 4800);
		check(m->outputs[Swearm::LEFT_OUTPUT].channels == 3 && m->outputs[Swearm::ENV_OUTPUT].channels == 3 && top > 1.8, "three notes at V/OCT: three swarms, each on its own channel");
		check(m->outputs[Swearm::ENV_OUTPUT].getVoltage(1) == 0.f && m->outputs[Swearm::ENV_OUTPUT].getVoltage(0) > 6.9f && m->outputs[Swearm::LEFT_OUTPUT].getVoltage(1) == 0.f, "and each with its own gate");

		// everything at once, at another sample rate
		fresh();
		args.sampleRate = 96000.f;
		args.sampleTime = 1.f / 96000.f;
		for (int i = 0; i < Swearm::PARAMS_LEN; i++)
			m->params[i].setValue(m->paramQuantities[i]->getMaxValue());
		set(Swearm::NEW_PARAM, 0.f);
		set(Swearm::TUNE_PARAM, 0.f);
		set(Swearm::CUTOFF_PARAM, 0.6f);
		for (int c = 0; c < 16; c++) {
			plug(Swearm::VOCT_INPUT, -2.f + 0.3f * c, c);
			plug(Swearm::GATE_INPUT, 10.f, c);
		}
		clockEvery = 20000;
		bool sound = true;
		float loudest = 0.f;
		for (int c = 0; c < 16; c += 5) {
			play(48000, c);
			for (size_t i = 0; i < left.size(); i++)
				sound = sound && std::isfinite(left[i]) && std::isfinite(right[i]) && std::fabs(left[i]) <= CEILING && std::fabs(right[i]) <= CEILING;
			loudest = std::max(loudest, most(left, 24000));
		}
		check(sound && loudest > 0.5f && m->outputs[Swearm::LEFT_OUTPUT].channels == 16, "everything at full, sixteen notes, at 96 kHz: what comes out is sound and inside the ceiling");
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;

		// Put everything back as it was found.
		fresh();
		m->outputs[Swearm::LEFT_OUTPUT].channels = m->outputs[Swearm::RIGHT_OUTPUT].channels = m->outputs[Swearm::ENV_OUTPUT].channels = 0;
		m->onReset();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelSwearm = createModel<Swearm, SwearmWidget>("Swearm");
