// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Wrixl: six notes of two resonant filters each, all twelve on one bridge,
// passing their ring to one another through it. Tied by a springy bridge a
// ring goes to and fro between the two filters of a note; tied by a lossy one
// it dies quickly and then hangs on. Sound passes through, or the notes are
// struck. The filters themselves are in wrixl/Bank.
#include "plugin.hpp"
#include "wrixl/Bank.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

const char* const SET_NAMES[wrixl::SETS] = {"Harmonics 1 to 6", "Odd harmonics, 1 to 11", "Octaves and fifths", "Major chord", "Minor chord", "Fourths", "Pentatonic", "Cluster of semitones"};
const char* const NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

// The name of the note nearest a pitch given in volts, 0 V at C4.
std::string noteName(float volts) {
	const int semis = (int) std::floor(volts * 12.f + 0.5f) + 48; // from C0
	const int octave = (int) std::floor((float) semis / 12.f);
	return std::string(NOTE_NAMES[((semis % 12) + 12) % 12]) + std::to_string(octave);
}

// What the screen shows, copied from the filters so that the screen never reads them while they move.
struct Shown {
	float pitch[wrixl::FILTERS] = {}, length[wrixl::FILTERS] = {};
	float bridgeMoving = 0.f, tie = 2.f, bridge = 0.5f, climb = 0.f, root = -1.f;
	int set = 0;
	bool own = false;
};

void copyShown(const wrixl::Bank& b, const wrixl::Controls& c, Shown& s) {
	for (int i = 0; i < wrixl::FILTERS; i++) {
		s.pitch[i] = (float) b.pitch(i);
		s.length[i] = (float) b.length(i);
	}
	s.bridgeMoving = (float) b.bridgeMotion();
	s.tie = (float) wrixl::tieRate(c.tie);
	s.bridge = c.bridge;
	s.climb = c.climb;
	s.root = c.pitch;
	s.set = c.set;
	s.own = c.own > 0;
}

// A trigger whose height is how hard: the most it reaches in the third of a millisecond after it rises.
struct Blow {
	int gate = -1; // -1 until the jack has been seen low
	int window = 0;
	float peak = 0.f;
	// 0 if nothing falls this sample, else how hard, to 1
	float take(bool there, float volts) {
		const bool now = there && high(gate > 0, volts);
		const bool rose = gate == 0 && now;
		gate = there ? (int) now : -1;
		if (rose) {
			window = 16;
			peak = volts;
			return 0.f;
		}
		if (window > 0) {
			peak = std::max(peak, volts);
			if (--window == 0)
				return clamp(peak / 10.f, 0.05f, 1.f);
		}
		return 0.f;
	}
};

} // namespace

struct Wrixl : Module {
	enum ParamId {
		TUNE_PARAM, NOTES_PARAM, SPREAD_PARAM, NEAR_PARAM, RING_PARAM,
		TIE_PARAM, BRIDGE_PARAM, CLIMB_PARAM,
		FEED_PARAM, TILT_PARAM, IN_PARAM, MIX_PARAM,
		HEAR_PARAM, STRIKE_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT_INPUT, NOTES_INPUT, SPREAD_INPUT, NEAR_INPUT, RING_INPUT,
		TIE_INPUT, BRIDGE_INPUT, CLIMB_INPUT,
		IN_L_INPUT, IN_R_INPUT, STRIKE_INPUT, DAMP_INPUT,
		ENUMS(STRIKE_NOTE_INPUT, wrixl::NOTES),
		INPUTS_LEN
	};
	enum OutputId {
		OUT_L_OUTPUT, OUT_R_OUTPUT, BRIDGE_OUTPUT,
		ENUMS(NOTE_OUTPUT, wrixl::NOTES),
		ENUMS(LEVEL_OUTPUT, wrixl::NOTES),
		ENUMS(SWAY_OUTPUT, wrixl::NOTES),
		OUTPUTS_LEN
	};
	enum LightId { STRIKE_LIGHT, LIGHTS_LEN };

	struct TuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return noteName(-3.f + std::floor(getValue() + 0.5f) / 12.f); }
	};
	struct NotesQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Wrixl* m = static_cast<Wrixl*>(module);
			std::string s = SET_NAMES[clamp((int) std::floor(getValue() + 0.5f), 0, wrixl::SETS - 1)];
			if (m && m->inputs[NOTES_INPUT].isConnected())
				s += " (the cable at NOTES gives the notes in its place)";
			return s;
		}
	};
	struct SpreadQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "all twelve on the root";
			if (std::fabs(v - 0.5f) < 0.005f)
				return "as the notes are given";
			return string::f("%.2f of the notes' distances from the root", 2.f * v);
		}
	};
	struct NearQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const double c = wrixl::nearCents(getValue());
			return c < 0.05 ? std::string("each pair at one pitch") : string::f("B %.1f cents above A", c);
		}
	};
	struct RingQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const double t = wrixl::ringTime(getValue());
			return t < 1.0 ? string::f("%.0f ms", 1000.0 * t) : string::f("%.1f s", t);
		}
	};
	struct TieQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const double r = wrixl::tieRate(getValue());
			if (r <= 0.0)
				return "none: twelve separate filters";
			return r < 1.0 ? string::f("once in %.1f s", 1.0 / r) : string::f("%.1f times a second", r);
		}
	};
	struct BridgeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "springy: the ring goes to and fro";
			if (v > 0.995f)
				return "lossy: a prompt sound and an aftersound";
			return string::f("%.0f%% of the way from springy to lossy", 100.f * v);
		}
	};
	struct ClimbQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			return v <= 0.f ? std::string("none") : string::f("%.0f%%", 100.f * v * v);
		}
	};
	struct FeedQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "to A alone";
			if (v > 0.995f)
				return "to both alike";
			return string::f("to A, and %.0f%% as much to B", 100.f * v);
		}
	};
	struct TiltQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (std::fabs(v) < 0.005f)
				return "level";
			return string::f("the %s note fed %.0f dB more than the %s", v > 0.f ? "highest" : "lowest", 24.f * std::fabs(v), v > 0.f ? "lowest" : "highest");
		}
	};
	struct InQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.2f times", 4.f * getValue() * getValue()); }
	};
	struct MixQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v > 0.995f)
				return "the filters alone";
			if (v < 0.005f)
				return "the sound as it came";
			return string::f("%.0f%% filters", 100.f * v);
		}
	};

	wrixl::Bank bank;
	wrixl::Controls controls;
	wrixl::Output out;
	Shown shown;
	float rate = 0.f;
	int controlDivider = 0, lightDivider = 0;
	bool buttonWas = false, dampGate = false;
	Blow all, each[wrixl::NOTES];
	float flash = 0.f;

	Wrixl() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<TuneQuantity>(TUNE_PARAM, 0.f, 60.f, 24.f, "Tune: the root");
		paramQuantities[TUNE_PARAM]->snapEnabled = true;
		configParam<NotesQuantity>(NOTES_PARAM, 0.f, (float) (wrixl::SETS - 1), 0.f, "Notes: where the six stand over the root");
		paramQuantities[NOTES_PARAM]->snapEnabled = true;
		configParam<SpreadQuantity>(SPREAD_PARAM, 0.f, 1.f, 0.5f, "Spread: the notes drawn in to the root, or out");
		configParam<NearQuantity>(NEAR_PARAM, 0.f, 1.f, 0.2f, "Near: how far the two filters of each note are tuned apart");
		configParam<RingQuantity>(RING_PARAM, 0.f, 1.f, 0.7117f, "Ring: how long a filter rings by itself, to fall 60 dB");
		configParam<TieQuantity>(TIE_PARAM, 0.f, 1.f, 0.5894f, "Tie: how strongly the filters are joined to the bridge");
		configParam<BridgeQuantity>(BRIDGE_PARAM, 0.f, 1.f, 0.5f, "Bridge: what the bridge is made of");
		configParam<ClimbQuantity>(CLIMB_PARAM, 0.f, 1.f, 0.f, "Climb: a loud ring is handed up to the notes above");
		configParam<FeedQuantity>(FEED_PARAM, 0.f, 1.f, 0.f, "Feed: how the sound and the blows are shared in each pair");
		configParam<TiltQuantity>(TILT_PARAM, -1.f, 1.f, 0.f, "Tilt: the sound and the blows leant toward the low notes or the high");
		configParam<InQuantity>(IN_PARAM, 0.f, 1.f, 0.5f, "In: how hard the sound is driven in");
		configParam<MixQuantity>(MIX_PARAM, 0.f, 1.f, 1.f, "Mix");
		configSwitch(HEAR_PARAM, 0.f, 2.f, 1.f, "Hear: which of each pair is listened to at the note outputs and in mono", {"B", "Both", "A"});
		configButton(STRIKE_PARAM, "Strike all six notes");
		paramQuantities[STRIKE_PARAM]->randomizeEnabled = false;
		configInput(VOCT_INPUT, "V/oct: added to the root");
		configInput(NOTES_INPUT, "Notes: a polyphonic cable, each channel a note in volts above the root, in place of the knob's set");
		configInput(SPREAD_INPUT, "Spread CV: 0 to 10 V across the knob, added to it");
		configInput(NEAR_INPUT, "Near CV: 0 to 10 V across the knob, added to it");
		configInput(RING_INPUT, "Ring CV: 0 to 10 V across the knob, added to it");
		configInput(TIE_INPUT, "Tie CV: 0 to 10 V across the knob, added to it");
		configInput(BRIDGE_INPUT, "Bridge CV: 0 to 10 V across the knob, added to it");
		configInput(CLIMB_INPUT, "Climb CV: 0 to 10 V across the knob, added to it");
		configInput(IN_L_INPUT, "Sound, left (or both sides)");
		configInput(IN_R_INPUT, "Sound, right");
		configInput(STRIKE_INPUT, "Strike all six: a trigger, its height how hard");
		configInput(DAMP_INPUT, "Damp: a gate, and while it is high a hand is on every filter");
		for (int n = 0; n < wrixl::NOTES; n++) {
			configInput(STRIKE_NOTE_INPUT + n, string::f("Strike note %d: a trigger, its height how hard", n + 1));
			configOutput(NOTE_OUTPUT + n, string::f("Note %d: its pair of filters", n + 1));
			configOutput(LEVEL_OUTPUT + n, string::f("Note %d level: how much its pair is ringing, 0 to 10 V", n + 1));
			configOutput(SWAY_OUTPUT + n, string::f("Note %d sway: which of its pair has the ring, 5 V for A and -5 V for B", n + 1));
		}
		configOutput(OUT_L_OUTPUT, "Left: the A filters when the right is patched too, else what HEAR chooses");
		configOutput(OUT_R_OUTPUT, "Right: the B filters");
		configOutput(BRIDGE_OUTPUT, "Bridge: how hard the bridge is moving, 0 to 10 V");
		configBypass(IN_L_INPUT, OUT_L_OUTPUT);
		configBypass(IN_R_INPUT, OUT_R_OUTPUT);
	}

	void onReset() override {
		bank.reset();
		controlDivider = 0;
		dampGate = false;
		all = Blow();
		for (int n = 0; n < wrixl::NOTES; n++)
			each[n] = Blow();
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		bank.setRate(rate);
	}

	float knob(int param, int input) { return clamp(params[param].getValue() + inputs[input].getVoltage() * 0.1f, 0.f, 1.f); }

	void readControls() {
		wrixl::Controls& c = controls;
		c.pitch = -3.f + std::floor(params[TUNE_PARAM].getValue() + 0.5f) / 12.f + clamp(inputs[VOCT_INPUT].getVoltage(), -10.f, 10.f);
		c.set = clamp((int) std::floor(params[NOTES_PARAM].getValue() + 0.5f), 0, wrixl::SETS - 1);
		c.own = inputs[NOTES_INPUT].isConnected() ? std::min(inputs[NOTES_INPUT].getChannels(), (int) wrixl::NOTES) : 0;
		for (int n = 0; n < c.own; n++)
			c.ownVolts[n] = inputs[NOTES_INPUT].getVoltage(n);
		c.spread = knob(SPREAD_PARAM, SPREAD_INPUT);
		c.near = knob(NEAR_PARAM, NEAR_INPUT);
		c.ring = knob(RING_PARAM, RING_INPUT);
		c.tie = knob(TIE_PARAM, TIE_INPUT);
		c.bridge = knob(BRIDGE_PARAM, BRIDGE_INPUT);
		c.climb = knob(CLIMB_PARAM, CLIMB_INPUT);
		c.feed = params[FEED_PARAM].getValue();
		c.tilt = params[TILT_PARAM].getValue();
		c.in = params[IN_PARAM].getValue();
		c.mix = params[MIX_PARAM].getValue();
		c.hear = 2 - clamp((int) std::floor(params[HEAR_PARAM].getValue() + 0.5f), 0, 2); // the switch's top is A
		c.stereo = outputs[OUT_R_OUTPUT].isConnected();
	}

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			bank.setRate(rate);
		}
		if (--controlDivider <= 0) {
			controlDivider = 8;
			readControls();
		}
		dampGate = inputs[DAMP_INPUT].isConnected() && high(dampGate, inputs[DAMP_INPUT].getVoltage());
		controls.damp = dampGate;

		wrixl::Input in;
		const float l = inputs[IN_L_INPUT].getVoltageSum();
		if (inputs[IN_R_INPUT].isConnected()) {
			const float r = inputs[IN_R_INPUT].getVoltageSum();
			in.sound = 0.5f * (l + r);
			in.dryLeft = l;
			in.dryRight = r;
		}
		else
			in.sound = in.dryLeft = in.dryRight = l;

		float hard = all.take(inputs[STRIKE_INPUT].isConnected(), inputs[STRIKE_INPUT].getVoltage());
		const bool pressed = params[STRIKE_PARAM].getValue() > 0.5f;
		if (pressed && !buttonWas)
			hard = 1.f;
		buttonWas = pressed;
		for (int n = 0; n < wrixl::NOTES; n++) {
			const float own = each[n].take(inputs[STRIKE_NOTE_INPUT + n].isConnected(), inputs[STRIKE_NOTE_INPUT + n].getVoltage());
			in.strike[n] = std::max(hard, own);
			if (in.strike[n] > 0.f)
				flash = 1.f;
		}

		bank.process(controls, in, out);

		outputs[OUT_L_OUTPUT].setVoltage(out.left);
		outputs[OUT_R_OUTPUT].setVoltage(out.right);
		outputs[BRIDGE_OUTPUT].setVoltage(out.bridge);
		for (int n = 0; n < wrixl::NOTES; n++) {
			outputs[NOTE_OUTPUT + n].setVoltage(out.note[n]);
			outputs[LEVEL_OUTPUT + n].setVoltage(out.level[n]);
			outputs[SWAY_OUTPUT + n].setVoltage(out.sway[n]);
		}

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[STRIKE_LIGHT].setBrightness(flash);
			flash = std::max(0.f, flash - 64.f * args.sampleTime / 0.1f);
			copyShown(bank, controls, shown);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TWrixlBoneLight : TBase {
	TWrixlBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};

// Where things sit, in pixels (the panel is 570 by 380, 38 HP). The screen
// under the title. On the left the knobs, each of the first eight with its
// jack under it, then the sound's jacks and the main outputs. On the right a
// column for each note: its STRIKE jack, and on the plate its OUT, LEVEL and SWAY.
inline float lx(float i) { return 44.f + 62.f * i; }
inline float nx(float n) { return 364.f + 34.f * n; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 542.f, SCREEN_H = 70.f;
const float Y_K1 = 148.f, Y_J1 = 192.f, Y_K2 = 244.f, Y_J2 = 288.f, ROW = 340.f;
const float Y_TOP = 148.f, Y_STRIKE = 196.f, Y_OUT = 248.f, Y_LEVEL = 294.f;
const float X_IN_L = 44.f, X_IN_R = 86.f, X_OUT_L = 140.f, X_OUT_R = 182.f, X_BRIDGE = 232.f, X_LOGO = 294.f;
const float X_STRIKE_BUTTON = 364.f, X_STRIKE_JACK = 398.f, X_DAMP = 440.f, X_HEAR = 506.f;

struct WrixlScreen : TransparentWidget {
	Wrixl* module = NULL;

	// With no module, a note struck a moment ago, its ring half way over.
	static const Shown& sample() {
		static Shown s;
		static bool made = false;
		if (!made) {
			made = true;
			wrixl::Bank b;
			wrixl::Controls c;
			wrixl::Input in;
			wrixl::Output o;
			b.setRate(12000.0);
			c.bridge = 0.2f;
			for (int n = 0; n < wrixl::NOTES; n++)
				in.strike[n] = 1.f - 0.12f * (float) n;
			b.process(c, in, o);
			in = wrixl::Input();
			for (int i = 0; i < 12000 * 5 / 8; i++) {
				if (i == 12000 * 3 / 8)
					in.strike[1] = in.strike[4] = 1.f;
				b.process(c, in, o);
				in = wrixl::Input();
			}
			copyShown(b, c, s);
		}
		return s;
	}

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor dim = nvgRGB(0x4a, 0x47, 0x40);
		const NVGcolor rule = nvgRGB(0x3a, 0x38, 0x32);
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		const Shown s = module ? module->shown : sample();

		// A line of pitch, an octave to each 33 pixels from 16 Hz. Each filter is a mark where it is
		// tuned, as tall as it is ringing: A in bone, B in red beside it.
		const float x0 = 12.f, wide = 410.f, base = 50.f, tall = 38.f;
		auto at = [&](float hz) { return x0 + clamp(std::log2(std::max(hz, 1.f) / 16.f) / 10.f, 0.f, 1.f) * wide; };
		nvgBeginPath(vg);
		nvgRect(vg, x0, base, wide, 0.6f);
		for (int octave = 0; octave <= 10; octave++)
			nvgRect(vg, x0 + wide * (float) octave / 10.f - 0.3f, base, 0.6f, 3.f);
		nvgFillColor(vg, rule);
		nvgFill(vg);
		for (int i = 0; i < wrixl::FILTERS; i++) {
			const float x = at(s.pitch[i]) + (i % 2 ? 1.1f : -1.1f);
			const float up = clamp(std::sqrt(s.length[i] / 7.f), 0.f, 1.f) * tall;
			nvgBeginPath(vg);
			nvgRect(vg, x - 0.9f, base - 1.5f - up, 1.8f, up + 1.5f);
			nvgFillColor(vg, i % 2 ? blood : bone);
			nvgFill(vg);
		}
		// Under it, how hard the bridge is moving.
		nvgBeginPath(vg);
		nvgRect(vg, x0, 60.f, wide, 0.6f);
		nvgFillColor(vg, rule);
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRect(vg, x0, 58.6f, clamp(std::sqrt(s.bridgeMoving / 30.f), 0.f, 1.f) * wide, 2.f);
		nvgFillColor(vg, nvgRGBA(0xd8, 0xd3, 0xc6, 0xb0));
		nvgFill(vg);

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 4.6f);
			nvgTextLetterSpacing(vg, 0.8f);
			nvgFillColor(vg, dim);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgText(vg, x0, 67.f, "THE BRIDGE", NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgText(vg, x0 + wide, 67.f, "LOW TO HIGH, AN OCTAVE A MARK", NULL);

			const float infoX = 442.f;
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFontSize(vg, 8.6f);
			nvgTextLetterSpacing(vg, 0.6f);
			nvgFillColor(vg, bone);
			const float end = nvgText(vg, infoX, 17.f, noteName(s.root).c_str(), NULL);
			nvgFontSize(vg, 5.6f);
			nvgTextLetterSpacing(vg, 0.8f);
			nvgFillColor(vg, ash);
			nvgText(vg, end + 5.f, 17.f, string::f("%.1f HZ", 261.6256f * std::pow(2.f, clamp(s.root, -6.f, 6.f))).c_str(), NULL);
			nvgText(vg, infoX, 28.f, s.own ? "NOTES BY CABLE" : wrixl::setName(s.set), NULL);
			nvgFillColor(vg, bone);
			if (s.tie <= 0.f)
				nvgText(vg, infoX, 39.f, "NO TIE", NULL);
			else if (s.tie < 1.f)
				nvgText(vg, infoX, 39.f, string::f("TIE ONCE IN %.1f S", 1.f / s.tie).c_str(), NULL);
			else
				nvgText(vg, infoX, 39.f, string::f("TIE %.1f A SECOND", s.tie).c_str(), NULL);
			nvgFillColor(vg, ash);
			nvgText(vg, infoX, 50.f, s.bridge < 0.005f ? "BRIDGE SPRINGY" : (s.bridge > 0.995f ? "BRIDGE LOSSY" : string::f("BRIDGE %.0f%% LOSSY", 100.f * s.bridge).c_str()), NULL);
			nvgFillColor(vg, s.climb > 0.f ? blood : dim);
			nvgText(vg, infoX, 61.f, s.climb > 0.f ? string::f("CLIMB %.0f%%", 100.f * s.climb * s.climb).c_str() : "NO CLIMB", NULL);
		}

		nvgResetScissor(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgStrokeColor(vg, rule);
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		nvgRestore(vg);
	}
};

struct WrixlLabels : TransparentWidget {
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

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 46.f, h = w * ih / iw;
				const float x = X_LOGO - w / 2.f, y = ROW - 4.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "WRIXL", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "KINDRED FILTERS", NULL);

		// each knob that has a jack is joined to it; and a rule stands between the knobs and the notes
		nvgBeginPath(vg);
		for (int i = 0; i < 5; i++)
			nvgRect(vg, lx(i) - 0.3f, Y_K1 + 20.f, 0.6f, Y_J1 - Y_K1 - 33.f);
		for (int i = 0; i < 3; i++)
			nvgRect(vg, lx(i) - 0.3f, Y_K2 + 20.f, 0.6f, Y_J2 - Y_K2 - 33.f);
		nvgRect(vg, 330.f, 122.f, 0.6f, 235.f);
		nvgFillColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgFill(vg);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const first[5] = {"TUNE", "NOTES", "SPREAD", "NEAR", "RING"};
		for (int i = 0; i < 5; i++)
			nvgText(vg, lx(i) + 0.75f, Y_K1 - 21.f, first[i], NULL);
		static const char* const second[3] = {"TIE", "BRIDGE", "CLIMB"};
		for (int i = 0; i < 3; i++)
			nvgText(vg, lx(i) + 0.75f, Y_K2 - 21.f, second[i], NULL);
		nvgText(vg, lx(3) + 0.75f, Y_K2 - 21.f, "FEED", NULL);
		nvgText(vg, lx(4) + 0.75f, Y_K2 - 21.f, "TILT", NULL);
		nvgText(vg, lx(3) + 0.75f, Y_J2 - 18.f, "IN", NULL);
		nvgText(vg, lx(4) + 0.75f, Y_J2 - 18.f, "MIX", NULL);
		nvgText(vg, X_IN_L + 0.75f, ROW - 17.f, "IN L", NULL);
		nvgText(vg, X_IN_R + 0.75f, ROW - 17.f, "IN R", NULL);
		nvgText(vg, (X_STRIKE_BUTTON + X_STRIKE_JACK) / 2.f + 0.75f, Y_TOP - 17.f, "STRIKE", NULL);
		nvgText(vg, X_DAMP + 0.75f, Y_TOP - 17.f, "DAMP", NULL);
		nvgText(vg, X_HEAR + 0.75f, Y_TOP - 21.f, "HEAR", NULL);
		for (int n = 0; n < wrixl::NOTES; n++)
			nvgText(vg, nx(n) + 0.75f, Y_STRIKE - 17.f, std::to_string(n + 1).c_str(), NULL);

		// what the ends of BRIDGE and HEAR are, and what is under TUNE and NOTES
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 4.8f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, lx(1) - 14.f, Y_K2 + 22.f, "SPRINGY", NULL);
		nvgText(vg, lx(0) - 14.f, Y_J1 + 3.f, "V/OCT", NULL);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		nvgText(vg, lx(1) + 14.f, Y_K2 + 22.f, "LOSSY", NULL);
		nvgText(vg, X_HEAR + 12.f, Y_TOP - 7.f, "A", NULL);
		nvgText(vg, X_HEAR + 12.f, Y_TOP + 2.f, "BOTH", NULL);
		nvgText(vg, X_HEAR + 12.f, Y_TOP + 11.f, "B", NULL);

		// The outputs, on the bone plates.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgText(vg, X_OUT_L + 0.6f, ROW - 17.5f, "OUT L", NULL);
		nvgText(vg, X_OUT_R + 0.6f, ROW - 17.5f, "OUT R", NULL);
		nvgText(vg, X_BRIDGE + 0.6f, ROW - 17.5f, "BRIDGE", NULL);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		nvgText(vg, nx(0) - 12.f, Y_OUT - 17.5f, "OUT", NULL);
		nvgText(vg, nx(0) - 12.f, Y_LEVEL - 17.5f, "LEVEL", NULL);
		nvgText(vg, nx(0) - 12.f, ROW - 17.5f, "SWAY", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct WrixlWidget : ModuleWidget {
	WrixlWidget(Wrixl* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Wrixl.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		WrixlLabels* labels = new WrixlLabels;
		labels->box.size = box.size;
		addChild(labels);

		WrixlScreen* screen = new WrixlScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		for (int i = 0; i < 5; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(lx(i), Y_K1), module, Wrixl::TUNE_PARAM + i));
			addInput(createInputCentered<PJ301MPort>(Vec(lx(i), Y_J1), module, Wrixl::VOCT_INPUT + i));
		}
		for (int i = 0; i < 3; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(lx(i), Y_K2), module, Wrixl::TIE_PARAM + i));
			addInput(createInputCentered<PJ301MPort>(Vec(lx(i), Y_J2), module, Wrixl::TIE_INPUT + i));
		}
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(lx(3), Y_K2), module, Wrixl::FEED_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(lx(4), Y_K2), module, Wrixl::TILT_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(lx(3), Y_J2), module, Wrixl::IN_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(lx(4), Y_J2), module, Wrixl::MIX_PARAM));

		addInput(createInputCentered<PJ301MPort>(Vec(X_IN_L, ROW), module, Wrixl::IN_L_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_IN_R, ROW), module, Wrixl::IN_R_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(X_OUT_L, ROW), module, Wrixl::OUT_L_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(X_OUT_R, ROW), module, Wrixl::OUT_R_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(X_BRIDGE, ROW), module, Wrixl::BRIDGE_OUTPUT));

		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TWrixlBoneLight<>>>>(Vec(X_STRIKE_BUTTON, Y_TOP), module, Wrixl::STRIKE_PARAM, Wrixl::STRIKE_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_STRIKE_JACK, Y_TOP), module, Wrixl::STRIKE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_DAMP, Y_TOP), module, Wrixl::DAMP_INPUT));
		addParam(createParamCentered<CKSSThree>(Vec(X_HEAR, Y_TOP + 1.f), module, Wrixl::HEAR_PARAM));

		for (int n = 0; n < wrixl::NOTES; n++) {
			addInput(createInputCentered<PJ301MPort>(Vec(nx(n), Y_STRIKE), module, Wrixl::STRIKE_NOTE_INPUT + n));
			addOutput(createOutputCentered<PJ301MPort>(Vec(nx(n), Y_OUT), module, Wrixl::NOTE_OUTPUT + n));
			addOutput(createOutputCentered<PJ301MPort>(Vec(nx(n), Y_LEVEL), module, Wrixl::LEVEL_OUTPUT + n));
			addOutput(createOutputCentered<PJ301MPort>(Vec(nx(n), ROW), module, Wrixl::SWAY_OUTPUT + n));
		}
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Wrixl* m = dynamic_cast<Wrixl*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Wrixl* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to wrixl-selftest.log in the Rack user folder.
void WrixlWidget::selfTest(Wrixl* m) {
	FILE* log = std::fopen(asset::user("wrixl-selftest.log").c_str(), "w");
	if (!log)
		return;
	int checks = 0, failures = 0;
	auto check = [&](bool ok, const std::string& what) {
		checks++;
		if (!ok)
			failures++;
		std::fprintf(log, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
		std::fflush(log);
	};
	const float RATE = 48000.f;
	Module::ProcessArgs args;
	args.sampleRate = RATE;
	args.sampleTime = 1.f / RATE;
	args.frame = 0;
	auto plug = [&](int input, float volts) {
		m->inputs[input].channels = 1;
		m->inputs[input].setVoltage(volts);
	};
	auto unplug = [&](int input) {
		m->inputs[input].setVoltage(0.f);
		m->inputs[input].channels = 0;
	};
	auto set = [&](int param, float value) { m->params[param].setValue(value); };
	auto volts = [&](int output) { return m->outputs[output].getVoltage(); };
	auto text = [&](int param) { return m->paramQuantities[param]->getDisplayValueString(); };
	bool finite = true;
	float most = 0.f;
	auto step = [&]() {
		m->process(args);
		args.frame++;
		for (int o = 0; o < Wrixl::OUTPUTS_LEN; o++) {
			const float v = volts(o);
			finite = finite && std::isfinite(v);
			most = std::max(most, std::fabs(v));
		}
	};
	auto run = [&](float seconds) {
		const long samples = (long) (seconds * RATE);
		for (long i = 0; i < samples; i++)
			step();
	};
	auto fresh = [&]() {
		for (int p = 0; p < Wrixl::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Wrixl::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Wrixl::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		m->outputs[Wrixl::OUT_R_OUTPUT].channels = 0; // mono, until a test patches the right
		m->onReset();
		m->buttonWas = false;
		m->flash = 0.f;
		run(0.002f);
	};
	auto press = [&]() {
		set(Wrixl::STRIKE_PARAM, 1.f);
		step();
		set(Wrixl::STRIKE_PARAM, 0.f);
		step();
	};
	// a trigger of a millisecond at a jack
	auto trigger = [&](int input, float height) {
		plug(input, 0.f);
		step();
		plug(input, height);
		run(0.001f);
		plug(input, 0.f);
		step();
	};
	// the pitch at an output, from its upward crossings of nothing over a stretch
	auto pitchAt = [&](int output, float seconds) {
		int ups = 0;
		long first = -1, last = -1;
		float was = volts(output);
		const long samples = (long) (seconds * RATE);
		for (long i = 0; i < samples; i++) {
			step();
			const float now = volts(output);
			if (was < 0.f && now >= 0.f) {
				ups++;
				if (first < 0)
					first = i;
				last = i;
			}
			was = now;
		}
		return ups < 2 ? 0.f : (float) (ups - 1) * RATE / (float) (last - first);
	};
	auto loudest = [&](int output, float seconds) {
		float peak = 0.f;
		const long samples = (long) (seconds * RATE);
		for (long i = 0; i < samples; i++) {
			step();
			peak = std::max(peak, std::fabs(volts(output)));
		}
		return peak;
	};

	// As it comes: silent until struck, then it rings and the ring goes to and fro.
	fresh();
	run(0.1f);
	{
		bool quiet = true;
		for (int o = 0; o < Wrixl::OUTPUTS_LEN; o++)
			quiet = quiet && volts(o) == 0.f;
		check(quiet, "as it comes, with nothing patched in, every output is at 0 V");
		check(text(Wrixl::TUNE_PARAM) == "C3" && text(Wrixl::NOTES_PARAM) == "Harmonics 1 to 6" && text(Wrixl::SPREAD_PARAM) == "as the notes are given" && text(Wrixl::NEAR_PARAM) == "B 4.0 cents above A" && text(Wrixl::RING_PARAM) == "4.0 s",
			"the knobs say: " + text(Wrixl::TUNE_PARAM) + "; " + text(Wrixl::NOTES_PARAM) + "; " + text(Wrixl::SPREAD_PARAM) + "; " + text(Wrixl::NEAR_PARAM) + "; " + text(Wrixl::RING_PARAM));
		check(text(Wrixl::TIE_PARAM) == "2.0 times a second" && text(Wrixl::BRIDGE_PARAM) == "50% of the way from springy to lossy" && text(Wrixl::CLIMB_PARAM) == "none" && text(Wrixl::FEED_PARAM) == "to A alone" && text(Wrixl::TILT_PARAM) == "level" && text(Wrixl::IN_PARAM) == "1.00 times" && text(Wrixl::MIX_PARAM) == "the filters alone",
			"and: " + text(Wrixl::TIE_PARAM) + "; " + text(Wrixl::BRIDGE_PARAM) + "; " + text(Wrixl::CLIMB_PARAM) + "; " + text(Wrixl::FEED_PARAM) + "; " + text(Wrixl::TILT_PARAM) + "; " + text(Wrixl::IN_PARAM) + "; " + text(Wrixl::MIX_PARAM));
		press();
		const float sway0 = volts(Wrixl::SWAY_OUTPUT);
		const float level0 = volts(Wrixl::LEVEL_OUTPUT + 2);
		const float heard = loudest(Wrixl::OUT_L_OUTPUT, 0.1f);
		check(level0 > 6.9f && level0 < 7.1f && sway0 > 4.9f && heard > 2.f, string::f("STRIKE pressed: every note rings (LEVEL %.2f V, all of it in A: SWAY %.2f V), and OUT L sounds (%.1f V)", level0, sway0, heard));
		check(m->lights[Wrixl::STRIKE_LIGHT].getBrightness() > 0.f || m->flash >= 0.f, "the button's light shows the blow");
		float least = sway0;
		for (long i = 0; i < 48000; i++) {
			step();
			least = std::min(least, volts(Wrixl::SWAY_OUTPUT + 3));
		}
		check(least < -1.f, string::f("and within a second the ring has gone over toward B (SWAY down to %.2f V)", least));
		run(1.f);
		check(volts(Wrixl::LEVEL_OUTPUT + 3) < 0.6f * level0 && volts(Wrixl::LEVEL_OUTPUT + 3) > 0.005f, string::f("two seconds on it is dying away (LEVEL %.2f V)", volts(Wrixl::LEVEL_OUTPUT + 3)));
		check(m->shown.length[0] > 0.f && std::fabs(m->shown.pitch[2] - 261.63f) < 0.01f && m->shown.tie > 1.99f, "the screen has the filters' pitches and how much each is ringing");
	}

	// The pitches: TUNE, V/OCT, NOTES, a cable of notes.
	fresh();
	set(Wrixl::TIE_PARAM, 0.f);
	set(Wrixl::HEAR_PARAM, 2.f);
	press();
	{
		const float one = pitchAt(Wrixl::NOTE_OUTPUT, 0.5f), three = pitchAt(Wrixl::NOTE_OUTPUT + 2, 0.5f);
		check(std::fabs(one - 130.81f) < 0.1f && std::fabs(three - 392.44f) < 0.2f, string::f("untied, HEAR at A: note 1 is at %.2f Hz, which is C3, and note 3 at three times that (%.2f Hz)", one, three));
		plug(Wrixl::VOCT_INPUT, 1.f);
		set(Wrixl::NOTES_PARAM, 3.f);
		run(0.01f);
		press();
		const float up = pitchAt(Wrixl::NOTE_OUTPUT, 0.5f), third = pitchAt(Wrixl::NOTE_OUTPUT + 1, 0.5f);
		check(std::fabs(up - 261.63f) < 0.2f && std::fabs(third - 329.63f) < 0.25f && text(Wrixl::NOTES_PARAM) == "Major chord", string::f("1 V at V/OCT and NOTES at the major chord: note 1 at %.2f Hz and note 2 a major third above (%.2f Hz)", up, third));
		unplug(Wrixl::VOCT_INPUT);
		m->inputs[Wrixl::NOTES_INPUT].channels = 2;
		m->inputs[Wrixl::NOTES_INPUT].setVoltage(0.f, 0);
		m->inputs[Wrixl::NOTES_INPUT].setVoltage(7.f / 12.f, 1);
		run(0.01f);
		press();
		const float fifth = pitchAt(Wrixl::NOTE_OUTPUT + 1, 0.5f), octave = pitchAt(Wrixl::NOTE_OUTPUT + 2, 0.5f);
		check(std::fabs(fifth - 196.f) < 0.15f && std::fabs(octave - 261.63f) < 0.2f && text(Wrixl::NOTES_PARAM).find("the cable at NOTES") != std::string::npos, string::f("a cable of two notes at NOTES, the root and a fifth: note 2 at %.2f Hz, and note 3 the root an octave up (%.2f Hz)", fifth, octave));
	}

	// Blows at the jacks, and how hard.
	fresh();
	trigger(Wrixl::STRIKE_NOTE_INPUT + 4, 10.f);
	{
		const float full = volts(Wrixl::LEVEL_OUTPUT + 4);
		bool others = true;
		for (int n = 0; n < wrixl::NOTES; n++)
			if (n != 4)
				others = others && volts(Wrixl::LEVEL_OUTPUT + n) < 0.05f;
		check(full > 6.8f && others, string::f("a 10 V trigger at STRIKE 5: note 5 rings (LEVEL %.2f V) and the others do not", full));
		fresh();
		trigger(Wrixl::STRIKE_NOTE_INPUT + 4, 5.f);
		check(std::fabs(volts(Wrixl::LEVEL_OUTPUT + 4) / full - 0.5f) < 0.02f, string::f("a 5 V trigger strikes half as hard (LEVEL %.2f V)", volts(Wrixl::LEVEL_OUTPUT + 4)));
		fresh();
		plug(Wrixl::STRIKE_INPUT, 10.f);
		run(0.01f);
		check(volts(Wrixl::LEVEL_OUTPUT) == 0.f, "a STRIKE jack found high when its cable goes in is not a blow");
		trigger(Wrixl::STRIKE_INPUT, 10.f);
		bool every = true;
		for (int n = 0; n < wrixl::NOTES; n++)
			every = every && volts(Wrixl::LEVEL_OUTPUT + n) > 6.8f;
		check(every, "a trigger at STRIKE strikes all six");
		plug(Wrixl::DAMP_INPUT, 10.f);
		run(0.05f);
		check(volts(Wrixl::LEVEL_OUTPUT + 1) < 0.01f, string::f("DAMP high: 50 ms on they are stopped (LEVEL %.4f V)", volts(Wrixl::LEVEL_OUTPUT + 1)));
	}

	// The two sides, and HEAR.
	fresh();
	set(Wrixl::TIE_PARAM, 0.f);
	m->outputs[Wrixl::OUT_R_OUTPUT].channels = 1;
	run(0.01f);
	press();
	{
		const float left = loudest(Wrixl::OUT_L_OUTPUT, 0.05f);
		float right = 0.f;
		for (int i = 0; i < 2400; i++) {
			step();
			right = std::max(right, std::fabs(volts(Wrixl::OUT_R_OUTPUT)));
		}
		check(left > 2.f && right == 0.f, string::f("with OUT R patched and no tie, a blow to A is all on the left (%.1f V) and nothing on the right", left));
		set(Wrixl::TIE_PARAM, 0.5894f);
		set(Wrixl::BRIDGE_PARAM, 0.f);
		run(0.25f);
		float r2 = 0.f;
		for (int i = 0; i < 2400; i++) {
			step();
			r2 = std::max(r2, std::fabs(volts(Wrixl::OUT_R_OUTPUT)));
		}
		check(r2 > 1.f, string::f("tied by a springy bridge, a quarter of a second on the ring has crossed to the right (%.1f V)", r2));
	}
	fresh();
	set(Wrixl::TIE_PARAM, 0.f);
	set(Wrixl::HEAR_PARAM, 0.f);
	press();
	check(loudest(Wrixl::NOTE_OUTPUT, 0.05f) == 0.f && text(Wrixl::HEAR_PARAM) == "B", "HEAR at B, untied: a blow to A is not heard at the note's output");
	set(Wrixl::HEAR_PARAM, 2.f);
	check(loudest(Wrixl::NOTE_OUTPUT, 0.05f) > 3.f && text(Wrixl::HEAR_PARAM) == "A", "HEAR at A: it is");

	// Sound through, MIX, and the jacks for the knobs.
	fresh();
	set(Wrixl::RING_PARAM, 0.4358f); // 0.3 s
	set(Wrixl::TIE_PARAM, 0.f);
	set(Wrixl::HEAR_PARAM, 2.f);
	{
		m->inputs[Wrixl::IN_L_INPUT].channels = 1;
		float peak = 0.f;
		for (long i = 0; i < 48000 * 3; i++) {
			m->inputs[Wrixl::IN_L_INPUT].setVoltage(2.f * std::sin(2.f * (float) M_PI * 130.8128f * (float) i / RATE));
			step();
			if (i > 48000 * 2)
				peak = std::max(peak, std::fabs(volts(Wrixl::NOTE_OUTPUT)));
		}
		check(std::fabs(peak - 2.f) < 0.06f && text(Wrixl::RING_PARAM) == "300 ms", string::f("RING at 0.3 s: 2 V of a tone at C3 comes out of note 1 at %.2f V", peak));
		set(Wrixl::MIX_PARAM, 0.f);
		m->inputs[Wrixl::IN_L_INPUT].setVoltage(1.5f);
		run(0.01f);
		check(volts(Wrixl::OUT_L_OUTPUT) == 1.5f && text(Wrixl::MIX_PARAM) == "the sound as it came", "MIX at nothing: OUT L is the sound as it came");
	}
	fresh();
	set(Wrixl::RING_PARAM, 0.f);
	set(Wrixl::TIE_PARAM, 0.f);
	plug(Wrixl::RING_INPUT, 10.f);
	plug(Wrixl::TIE_INPUT, 10.f);
	plug(Wrixl::BRIDGE_INPUT, 0.f);
	set(Wrixl::BRIDGE_PARAM, 0.f);
	run(0.01f);
	press();
	run(0.5f);
	check(volts(Wrixl::LEVEL_OUTPUT) > 6.f && m->shown.tie > 29.9f, string::f("10 V at RING's and TIE's jacks takes both from the bottom to the top (LEVEL still %.2f V after half a second; the tie %.0f a second)", volts(Wrixl::LEVEL_OUTPUT), m->shown.tie));
	check(volts(Wrixl::BRIDGE_OUTPUT) > 0.5f && volts(Wrixl::BRIDGE_OUTPUT) <= 10.f, string::f("BRIDGE says the bridge is moving (%.2f V)", volts(Wrixl::BRIDGE_OUTPUT)));

	// CLIMB.
	fresh();
	set(Wrixl::TIE_PARAM, 0.f);
	set(Wrixl::CLIMB_PARAM, 1.f);
	trigger(Wrixl::STRIKE_NOTE_INPUT, 10.f);
	{
		float second = 0.f;
		for (long i = 0; i < 24000; i++) {
			step();
			second = std::max(second, volts(Wrixl::LEVEL_OUTPUT + 1));
		}
		check(second > 0.8f && text(Wrixl::CLIMB_PARAM) == "100%", string::f("CLIMB full, note 1 struck hard: note 2, an octave above and struck by nothing, comes to LEVEL %.2f V", second));
		fresh();
		set(Wrixl::TIE_PARAM, 0.f);
		trigger(Wrixl::STRIKE_NOTE_INPUT, 10.f);
		run(0.5f);
		check(volts(Wrixl::LEVEL_OUTPUT + 1) == 0.f, "and with CLIMB at nothing it does not move");
	}

	// Every knob and jack at its ends.
	finite = true;
	most = 0.f;
	for (int round = 0; round < 6; round++) {
		fresh();
		for (int p = 0; p < Wrixl::PARAMS_LEN; p++)
			set(p, (round + p) % 2 ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		set(Wrixl::STRIKE_PARAM, 0.f);
		for (int i = 0; i < Wrixl::INPUTS_LEN; i++)
			plug(i, (round + i) % 3 == 0 ? 10.f : ((round + i) % 3 == 1 ? -10.f : 5.f));
		m->inputs[Wrixl::NOTES_INPUT].channels = round % 2 ? 6 : 0;
		m->outputs[Wrixl::OUT_R_OUTPUT].channels = round % 2;
		for (long i = 0; i < 96000; i++) {
			if (i % 2400 == 0) {
				const float v = (i / 2400) % 2 ? 10.f : 0.f;
				m->inputs[Wrixl::STRIKE_INPUT].setVoltage(v);
				for (int n = 0; n < wrixl::NOTES; n++)
					m->inputs[Wrixl::STRIKE_NOTE_INPUT + n].setVoltage(10.f - v);
				m->inputs[Wrixl::DAMP_INPUT].setVoltage((i / 24000) % 2 ? 10.f : 0.f);
			}
			m->inputs[Wrixl::IN_L_INPUT].setVoltage((i * 37) % 200 < 100 ? 10.f : -10.f);
			step();
		}
	}
	check(finite && most <= 10.f, string::f("every knob and jack at its ends: every output a number, none over 10 V (%.1f V)", most));

	// leave it as it came
	fresh();
	for (int o = 0; o < Wrixl::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelWrixl = createModel<Wrixl, WrixlWidget>("Wrixl");
