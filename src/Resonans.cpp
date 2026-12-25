// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Resonans: a bank of tuned resonators that follows 1 V/oct. The sound is made
// in src/resonator (no Rack code there); this file is the panel and the jacks.
#include "plugin.hpp"
#include "resonator/Resonans.hpp"

using namespace resonans;

struct Resonans : Module {
	enum ParamId {
		TUNE_PARAM, CHORD_PARAM, DETUNE_PARAM, DECAY_PARAM,
		DAMP_PARAM, DRIVE_PARAM, RUST_PARAM, MIX_PARAM,
		STRIKE_PARAM, SPREAD_PARAM, HOLD_PARAM, BOW_PARAM, PREPARE_PARAM,
		NOTES_PARAM, PLACE_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		LEFT_INPUT, RIGHT_INPUT, VOCT_INPUT, STRIKE_INPUT, HOLD_INPUT,
		CHORD_INPUT, DETUNE_INPUT, DECAY_INPUT, DAMP_INPUT, DRIVE_INPUT, RUST_INPUT, MIX_INPUT,
		BOW_INPUT, PREPARE_INPUT, VEL_INPUT,
		INPUTS_LEN
	};
	enum OutputId { LEFT_OUTPUT, RIGHT_OUTPUT, OUTPUTS_LEN }; // LEFT_OUTPUT is mono when R is not used
	enum LightId { ENUMS(RING_LIGHT, MAX_RESONATORS), HOLD_LIGHT, NOTES_LIGHT, LIGHTS_LEN };

	struct DecayQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float v = getValue();
			if (decayForever(v))
				return "for ever";
			float seconds = decaySeconds(v);
			return seconds < 1.f ? string::f("%.0f ms", seconds * 1000.f) : string::f("%.1f s", seconds);
		}
	};
	struct DampQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float v = getValue();
			if (std::fabs(v) < 0.005f)
				return "even";
			return v < 0.f ? string::f("the top dies first, %.0f%%", -100.f * v) : string::f("the note dies first, %.0f%%", 100.f * v);
		}
	};
	struct PrepareQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float v = getValue();
			if (std::fabs(v) < 0.005f)
				return "nothing";
			return v < 0.f ? string::f("a bridge the strings buzz against, %.0f%%", -100.f * v)
				: string::f("something loose lying on the strings, %.0f%%", 100.f * v);
		}
	};
	struct RustQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			int steps = rustSteps(getValue());
			if (steps <= 0)
				return "off";
			return string::f("%d steps to a period, %.0f bits", steps, rustBits(getValue()));
		}
	};
	struct StrikeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float v = getValue();
			if (v < 0.17f)
				return "thump";
			if (v < 0.4f)
				return "knock";
			if (v <= 0.6f)
				return "click";
			if (v < 0.85f)
				return "click and noise";
			return "pluck";
		}
	};

	struct PlaceQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float v = getValue();
			if (v <= 0.f)
				return "nowhere in particular";
			std::string where = string::f("%.0f%% of the way along the string", 100.f * placeShare(v));
			return placeDepth(v) < 1.f ? where + string::f(", %.0f%% heard", 100.f * placeDepth(v)) : where;
		}
	};

	Bank bank;
	dsp::SchmittTrigger strikes[MAX_RESONATORS];
	// NOTES: how long each trigger has been up, to tell a gate from a trigger.
	int heldFor[MAX_RESONATORS] = {};
	bool wasHigh[MAX_RESONATORS] = {};
	bool notesShown = false; // one note at V/OCT in NOTES: a string for each strike
	float rate = 0.f;
	int lightDivider = 0;
	int count = CHORD_RESONATORS; // how many resonators are in use, for the panel
	int chordShown = 2;
	bool chordUsed = true;
	int prepareShown = 0; // -1 the bridge, 1 what lies on the strings

	Resonans() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(TUNE_PARAM, -3.f, 3.f, -1.f, "Tune", " Hz", 2.f, dsp::FREQ_C4);
		std::vector<std::string> chords;
		for (int i = 0; i < NUM_CHORDS; i++)
			chords.push_back(chordName(i));
		configSwitch(CHORD_PARAM, 0.f, NUM_CHORDS - 1, 2.f, "Chord (with one note or none at V/OCT)", chords);
		paramQuantities[CHORD_PARAM]->snapEnabled = true;
		configParam(DETUNE_PARAM, 0.f, 1.f, 0.f, "Detune", " cents", 0.f, 50.f);
		configParam<DecayQuantity>(DECAY_PARAM, 0.f, 1.f, 0.5766f, "Decay: the time to fall by 60 dB");
		configParam<DampQuantity>(DAMP_PARAM, -1.f, 1.f, -0.4f, "Damp");
		configParam(DRIVE_PARAM, 0.f, 1.f, 0.f, "Drive, in the loop", "%", 0.f, 100.f);
		configParam<RustQuantity>(RUST_PARAM, 0.f, 1.f, 0.f, "Rust");
		configParam(MIX_PARAM, 0.f, 1.f, 0.5f, "Mix: dry to wet", "%", 0.f, 100.f);
		configParam<StrikeQuantity>(STRIKE_PARAM, 0.f, 1.f, 0.5f, "Strike, and the bow's sound");
		configParam(BOW_PARAM, 0.f, 1.f, 0.f, "Bow: the strings are kept sounding, this loud", "%", 0.f, 100.f);
		configParam<PrepareQuantity>(PREPARE_PARAM, -1.f, 1.f, 0.f, "Prepare");
		configParam(SPREAD_PARAM, 0.f, 1.f, 0.5f, "Stereo spread (when both outputs are used)", "%", 0.f, 100.f);
		configSwitch(HOLD_PARAM, 0.f, 1.f, 0.f, "Hold: keep the ring and shut the way in", {"Off", "On"});
		getParamQuantity(HOLD_PARAM)->randomizeEnabled = false;

		configInput(LEFT_INPUT, "Left, or mono");
		configInput(RIGHT_INPUT, "Right");
		configInput(VOCT_INPUT, "1 V/oct pitch. With several channels, one resonator for each (up to 8)");
		configInput(STRIKE_INPUT, "Strike trigger: its height is how hard (10 V is full), unless VEL says. Polyphonic: one for each resonator. In NOTES, a gate held for more than 20 ms damps its string when it ends");
		configSwitch(NOTES_PARAM, 0.f, 1.f, 0.f, "Notes",
			{"Off: with one note at V/OCT, three strings in the chord, all moved to each new note", "On: each strike takes a string of its own, which keeps its note, and a gate at TRIG damps its string when it ends"});
		configParam<PlaceQuantity>(PLACE_PARAM, 0.f, 1.f, 0.f, "Place: where on the string it is struck");
		configInput(VEL_INPUT, "Velocity, 0 to 10 V: how hard a strike is, read as the trigger rises, in place of its height. Polyphonic: one for each resonator");
		configInput(HOLD_INPUT, "Hold gate");
		configInput(CHORD_INPUT, "Chord CV (10 V steps through the whole list)");
		configInput(DETUNE_INPUT, "Detune CV (10 V = the whole knob)");
		configInput(DECAY_INPUT, "Decay CV (10 V = the whole knob)");
		configInput(DAMP_INPUT, "Damp CV (10 V = the whole knob, left to right)");
		configInput(DRIVE_INPUT, "Drive CV (10 V = the whole knob)");
		configInput(RUST_INPUT, "Rust CV (10 V = the whole knob)");
		configInput(MIX_INPUT, "Mix CV (10 V = the whole knob)");
		configInput(BOW_INPUT, "Bow CV (10 V = the whole knob)");
		configInput(PREPARE_INPUT, "Prepare CV (10 V = the whole knob, left to right)");
		for (int k = 0; k < MAX_RESONATORS; k++)
			configLight(RING_LIGHT + k, string::f("String %d", k + 1));
		configOutput(LEFT_OUTPUT, "Left, or mono when R is not used");
		configOutput(RIGHT_OUTPUT, "Right");
		configBypass(LEFT_INPUT, LEFT_OUTPUT);
		configBypass(RIGHT_INPUT, RIGHT_OUTPUT);

		bank.seed(random::u32());
	}

	void onReset() override { bank.reset(); }

	float knob(int param, int input) {
		return clamp(params[param].getValue() + inputs[input].getVoltage() * 0.1f, 0.f, 1.f);
	}

	void process(const ProcessArgs& args) override {
		if (args.sampleRate != rate) {
			rate = args.sampleRate;
			bank.setSampleRate(rate);
		}

		Controls c;
		c.channels = inputs[VOCT_INPUT].getChannels();
		float tune = params[TUNE_PARAM].getValue();
		c.pitch[0] = tune + inputs[VOCT_INPUT].getVoltage(0);
		for (int k = 1; k < MAX_RESONATORS && k < c.channels; k++)
			c.pitch[k] = tune + inputs[VOCT_INPUT].getVoltage(k);
		c.chord = clamp((int) std::round(params[CHORD_PARAM].getValue() + inputs[CHORD_INPUT].getVoltage() * 0.1f * (NUM_CHORDS - 1)), 0,
			NUM_CHORDS - 1);
		c.detune = knob(DETUNE_PARAM, DETUNE_INPUT);
		c.decay = knob(DECAY_PARAM, DECAY_INPUT);
		// DAMP goes both ways from the middle: left, the top dies first;
		// right, the note does.
		float damp = clamp(params[DAMP_PARAM].getValue() + inputs[DAMP_INPUT].getVoltage() * 0.2f, -1.f, 1.f);
		c.damp = damp < 0.f ? -damp : 0.f;
		c.over = damp > 0.f ? damp : 0.f;
		c.bow = knob(BOW_PARAM, BOW_INPUT);
		c.shape = params[STRIKE_PARAM].getValue();
		// So does PREPARE: left, a bridge; right, something loose.
		float prepare = clamp(params[PREPARE_PARAM].getValue() + inputs[PREPARE_INPUT].getVoltage() * 0.2f, -1.f, 1.f);
		c.buzz = prepare < 0.f ? -prepare : 0.f;
		c.rattle = prepare > 0.f ? prepare : 0.f;
		c.drive = knob(DRIVE_PARAM, DRIVE_INPUT);
		c.rust = knob(RUST_PARAM, RUST_INPUT);
		c.mix = knob(MIX_PARAM, MIX_INPUT);
		c.hold = params[HOLD_PARAM].getValue() > 0.5f || inputs[HOLD_INPUT].getVoltage() >= 1.f;
		c.notes = params[NOTES_PARAM].getValue() > 0.5f;
		c.tune = tune;
		c.trig = inputs[STRIKE_INPUT].isConnected();
		c.place = params[PLACE_PARAM].getValue();
		// Stereo only when both outputs are used; either one alone carries everything.
		bool stereo = outputs[LEFT_OUTPUT].isConnected() && outputs[RIGHT_OUTPUT].isConnected();
		c.spread = stereo ? params[SPREAD_PARAM].getValue() : 0.f;

		int n = Bank::count(c);
		if (inputs[STRIKE_INPUT].isConnected()) {
			float shape = params[STRIKE_PARAM].getValue();
			int cables = inputs[STRIKE_INPUT].getChannels();
			// How hard: the trigger's own height, or what VEL says, for all
			// the resonators or for each by its own channel.
			int vels = inputs[VEL_INPUT].getChannels();
			auto hard = [&](int k, float trigger) {
				float v = vels == 0 ? trigger : (vels == 1 ? inputs[VEL_INPUT].getVoltage() : (k < vels ? inputs[VEL_INPUT].getVoltage(k) : 0.f));
				return std::isfinite(v) ? clamp(v * 0.1f, 0.f, 1.f) : 0.f;
			};
			// NOTES: whether trigger k was a gate (up for 20 ms or more)
			// and has just ended, which damps what it struck. A trigger
			// shorter than that leaves the string to ring.
			const int gate = (int) (0.02f * args.sampleRate);
			auto ended = [&](int k) {
				bool high = strikes[k].isHigh();
				bool fell = wasHigh[k] && !high && heldFor[k] >= gate;
				heldFor[k] = high ? std::min(heldFor[k] + 1, 1 << 30) : 0;
				wasHigh[k] = high;
				return fell && c.notes;
			};
			if (c.notes && c.channels < 2) {
				// One note at V/OCT: each strike takes a string of its own.
				float v = inputs[STRIKE_INPUT].getVoltage();
				if (strikes[0].process(v, 0.1f, 1.f))
					bank.strikeNote(c, hard(0, v), shape);
				if (ended(0))
					bank.damp(bank.current());
			}
			else if (cables >= 2) {
				// One trigger for each resonator.
				for (int k = 0; k < MAX_RESONATORS; k++) {
					float v = k < cables ? inputs[STRIKE_INPUT].getVoltage(k) : 0.f;
					if (strikes[k].process(v, 0.1f, 1.f) && k < n)
						bank.strike(k, hard(k, v), shape, c.place);
					if (ended(k))
						bank.damp(k);
				}
			}
			else {
				float v = inputs[STRIKE_INPUT].getVoltage();
				if (strikes[0].process(v, 0.1f, 1.f))
					for (int k = 0; k < n; k++)
						bank.strike(k, hard(k, v), shape, c.place);
				if (ended(0))
					for (int k = 0; k < n; k++)
						bank.damp(k);
			}
		}

		float inLeft = inputs[LEFT_INPUT].getVoltageSum() * 0.2f;
		float inRight = inputs[RIGHT_INPUT].isConnected() ? inputs[RIGHT_INPUT].getVoltageSum() * 0.2f : inLeft;
		if (!stereo)
			inLeft = inRight = 0.5f * (inLeft + inRight);
		float left = 0.f, right = 0.f;
		bank.process(inLeft, inRight, c, left, right);
		outputs[LEFT_OUTPUT].setVoltage(5.f * left);
		outputs[RIGHT_OUTPUT].setVoltage(5.f * right);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			count = n;
			chordShown = c.chord;
			chordUsed = c.channels < 2 && !c.notes;
			notesShown = c.channels < 2 && c.notes;
			lights[NOTES_LIGHT].setBrightness(c.notes ? 1.f : 0.f);
			prepareShown = prepare < 0.f ? -1 : (prepare > 0.f ? 1 : 0);
			for (int k = 0; k < MAX_RESONATORS; k++)
				lights[RING_LIGHT + k].setBrightness(clamp(bank.resonators[k].level * 1.5f, 0.f, 1.f));
			lights[HOLD_LIGHT].setBrightness(c.hold ? 1.f : 0.f);
		}
	}
};

// ---------------------------------------------------------------- widget

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TRBoneLight : TBase {
	TRBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TRBloodLight : TBase {
	TRBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 270 by 380). Three bands, each a
// row of controls with its jacks directly underneath.
const float COL[4] = {39.f, 103.f, 167.f, 231.f};
const float KNOB_Y[3] = {66.f, 154.f, 246.f};
const float JACK_Y[3] = {105.f, 193.f, 283.f};
const float ROW_IO = 346.f;
const float VEL_X = 71.f; // beside TRIG, in the third band, with PLACE over it
const float NOTES_X = 71.f; // between TUNE and CHORD
const float IN_L_X = 27.f, IN_R_X = 63.f, SPREAD_X = 101.f, LOGO_X = 146.f, OUT_L_X = 203.f, OUT_R_X = 243.f;
// A light for each string, in a row over the logo.
const float RING_Y = 314.f, RING_PITCH = 7.f;
const float PRINT_STRENGTH = 0.10f; // how visible the background print is, 0 to 1

std::string upper(std::string s) {
	for (char& c : s)
		c = (char) std::toupper((unsigned char) c);
	return s;
}

struct ResonansLabels : TransparentWidget {
	Resonans* module = NULL;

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

		// The linoprint behind everything, pale on the black and very faint.
		std::shared_ptr<window::Image> print = APP->window->loadImage(asset::plugin(pluginInstance, "res/resonans-owl.png"));
		if (print && print->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, print->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float h = 332.f, w = h * iw / ih;
				const float x = (box.size.x - w) / 2.f, y = 34.f;
				nvgBeginPath(vg);
				nvgRect(vg, x, y, w, h);
				nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, print->handle, PRINT_STRENGTH));
				nvgFill(vg);
			}
		}

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 44.f, h = w * ih / iw;
				const float x = LOGO_X - w / 2.f, y = ROW_IO - 4.f - h / 2.f;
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
		nvgText(vg, 16.f, 21.f, "RESONANS", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, 256.f, 21.f, "RASKELD MODULAR", NULL);

		// names, above each control
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const struct { float x, y; const char* text; } names[] = {
			{COL[0], KNOB_Y[0] - 23.f, "TUNE"}, {NOTES_X, KNOB_Y[0] - 23.f, "NOTES"}, {COL[1], KNOB_Y[0] - 23.f, "CHORD"}, {COL[2], KNOB_Y[0] - 23.f, "DETUNE"}, {COL[3], KNOB_Y[0] - 23.f, "DECAY"},
			{COL[0], KNOB_Y[1] - 23.f, "DAMP"}, {COL[1], KNOB_Y[1] - 23.f, "DRIVE"}, {COL[2], KNOB_Y[1] - 23.f, "RUST"}, {COL[3], KNOB_Y[1] - 23.f, "MIX"},
			{COL[0], KNOB_Y[2] - 21.f, "STRIKE"}, {VEL_X, KNOB_Y[2] - 21.f, "PLACE"}, {COL[1], KNOB_Y[2] - 21.f, "BOW"}, {COL[2], KNOB_Y[2] - 21.f, "PREPARE"}, {COL[3], KNOB_Y[2] - 21.f, "HOLD"},
			{COL[0], JACK_Y[0] - 16.f, "V/OCT"},
			{COL[0], JACK_Y[2] - 16.f, "TRIG"}, {VEL_X, JACK_Y[2] - 16.f, "VEL"}, {COL[3], JACK_Y[2] - 16.f, "GATE"},
			{IN_L_X, ROW_IO - 17.5f, "IN L"}, {IN_R_X, ROW_IO - 17.5f, "IN R"}, {SPREAD_X, ROW_IO - 17.5f, "SPREAD"},
		};
		for (const auto& n : names)
			nvgText(vg, n.x + 0.75f, n.y, n.text, NULL);

		// The outputs, on their bone plate.
		nvgFillColor(vg, ink);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, OUT_L_X + 0.5f, ROW_IO - 17.5f, "L / MONO", NULL);
		nvgText(vg, OUT_R_X + 0.5f, ROW_IO - 17.5f, "R", NULL);

		// Each jack under a knob is that knob's CV.
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.2f);
		for (int band = 0; band < 2; band++)
			for (int col = 0; col < 4; col++)
				if (!(band == 0 && col < 2))
					nvgText(vg, COL[col] + 0.6f, JACK_Y[band] - 16.f, "CV", NULL);
		nvgText(vg, COL[1] + 0.6f, JACK_Y[2] - 16.f, "CV", NULL);
		int prepared = module ? module->prepareShown : 0;
		if (prepared == 0)
			nvgText(vg, COL[2] + 0.6f, JACK_Y[2] - 16.f, "CV", NULL);

		// The chord, in red where the other jacks say CV. With several notes
		// at V/OCT it is not used: then how many resonators there are.
		int chord = 2;
		bool used = true, strings = false;
		int count = CHORD_RESONATORS;
		if (module) {
			chord = module->chordShown;
			used = module->chordUsed;
			strings = module->notesShown;
			count = module->count;
		}
		nvgFillColor(vg, blood);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.2f);
		// (In NOTES, with one note at V/OCT: how many strings a line is shared among.)
		std::string shown = used ? upper(chordName(chord)) : (strings ? string::f("%d STRINGS", count) : string::f("%d NOTES", count));
		nvgText(vg, COL[1] + 0.6f, JACK_Y[0] - 16.f, shown.c_str(), NULL);
		// And what PREPARE has put on the strings.
		if (prepared != 0)
			nvgText(vg, COL[2] + 0.6f, JACK_Y[2] - 16.f, prepared < 0 ? "BUZZ" : "RATTLE", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct ResonansWidget : ModuleWidget {
	ResonansWidget(Resonans* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Resonans.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		ResonansLabels* labels = new ResonansLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		// Two bands of knobs, each with its CV jack underneath.
		static const int knobs[2][4] = {
			{Resonans::TUNE_PARAM, Resonans::CHORD_PARAM, Resonans::DETUNE_PARAM, Resonans::DECAY_PARAM},
			{Resonans::DAMP_PARAM, Resonans::DRIVE_PARAM, Resonans::RUST_PARAM, Resonans::MIX_PARAM},
		};
		static const int jacks[2][4] = {
			{Resonans::VOCT_INPUT, Resonans::CHORD_INPUT, Resonans::DETUNE_INPUT, Resonans::DECAY_INPUT},
			{Resonans::DAMP_INPUT, Resonans::DRIVE_INPUT, Resonans::RUST_INPUT, Resonans::MIX_INPUT},
		};
		for (int band = 0; band < 2; band++) {
			for (int col = 0; col < 4; col++) {
				addParam(createParamCentered<RoundBlackKnob>(Vec(COL[col], KNOB_Y[band]), module, knobs[band][col]));
				addInput(createInputCentered<PJ301MPort>(Vec(COL[col], JACK_Y[band]), module, jacks[band][col]));
			}
		}

		// The third band: the ways of setting the strings going and keeping
		// them going. The exciter, the bow, what is put on the strings, HOLD.
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(COL[0], KNOB_Y[2]), module, Resonans::STRIKE_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(COL[0], JACK_Y[2]), module, Resonans::STRIKE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(VEL_X, JACK_Y[2]), module, Resonans::VEL_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(VEL_X, KNOB_Y[2]), module, Resonans::PLACE_PARAM));
		// NOTES, beside CHORD, which it takes the place of.
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(NOTES_X, KNOB_Y[0]), module,
			Resonans::NOTES_PARAM, Resonans::NOTES_LIGHT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(COL[1], KNOB_Y[2]), module, Resonans::BOW_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(COL[1], JACK_Y[2]), module, Resonans::BOW_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(COL[2], KNOB_Y[2]), module, Resonans::PREPARE_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(COL[2], JACK_Y[2]), module, Resonans::PREPARE_INPUT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(COL[3], KNOB_Y[2]), module,
			Resonans::HOLD_PARAM, Resonans::HOLD_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(COL[3], JACK_Y[2]), module, Resonans::HOLD_INPUT));
		// A light for each string, the first on the left.
		for (int k = 0; k < MAX_RESONATORS; k++)
			addChild(createLightCentered<SmallLight<TRBloodLight<>>>(Vec(LOGO_X + RING_PITCH * ((float) k - 3.5f), RING_Y), module,
				Resonans::RING_LIGHT + k));

		addInput(createInputCentered<PJ301MPort>(Vec(IN_L_X, ROW_IO), module, Resonans::LEFT_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(IN_R_X, ROW_IO), module, Resonans::RIGHT_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(SPREAD_X, ROW_IO), module, Resonans::SPREAD_PARAM));
		addOutput(createOutputCentered<PJ301MPort>(Vec(OUT_L_X, ROW_IO), module, Resonans::LEFT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(OUT_R_X, ROW_IO), module, Resonans::RIGHT_OUTPUT));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: drive process() directly and log what came
	// out, to resonans-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Resonans* m = dynamic_cast<Resonans*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("resonans-selftest.log").c_str(), "w");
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
		auto plug = [&](int input, float volts) {
			m->inputs[input].channels = 1;
			m->inputs[input].setVoltage(volts);
		};
		auto unplug = [&](int input) {
			m->inputs[input].setVoltage(0.f);
			m->inputs[input].channels = 0;
		};
		struct Heard {
			float peak = 0.f, last = 0.f;
			double hz = 0.0;
			bool finite = true, same = true;
		};
		// Runs for a while, and measures the pitch of the left output from
		// where it crosses zero going up.
		auto run = [&](int samples, int from = 0) {
			Heard h;
			double first = -1.0, latest = -1.0;
			int crossings = 0;
			float before = 0.f;
			for (int i = 0; i < samples; i++) {
				m->process(args);
				args.frame++;
				float v = m->outputs[Resonans::LEFT_OUTPUT].getVoltage();
				float r = m->outputs[Resonans::RIGHT_OUTPUT].getVoltage();
				h.finite = h.finite && std::isfinite(v) && std::isfinite(r);
				h.same = h.same && v == r;
				if (i >= from) {
					h.peak = std::max(h.peak, std::fabs(v));
					if (before < 0.f && v >= 0.f) {
						double at = i - 1 + (double) (-before) / (double) (v - before);
						if (first < 0.0)
							first = at;
						latest = at;
						crossings++;
					}
				}
				before = v;
				h.last = v;
			}
			if (crossings > 1)
				h.hz = (crossings - 1) * 48000.0 / (latest - first);
			return h;
		};
		auto strike = [&](float volts) {
			m->inputs[Resonans::STRIKE_INPUT].channels = 1;
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f);
			run(4);
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(volts);
			run(48);
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f);
		};
		auto set = [&](int param, float v) { m->params[param].setValue(v); };
		auto cents = [](double hz, double want) { return 1200.0 * std::log2(hz / want); };

		m->onReset();
		m->outputs[Resonans::LEFT_OUTPUT].channels = 1; // mono: only L is used
		set(Resonans::MIX_PARAM, 1.f);

		Heard h = run(4800);
		check(h.peak == 0.f, "in Rack, with nothing struck and nothing coming in, it is silent");

		// One string, dull, so that what is measured is the note.
		set(Resonans::CHORD_PARAM, 0.f);
		set(Resonans::DAMP_PARAM, -0.9f);
		set(Resonans::DECAY_PARAM, 1.f);
		set(Resonans::STRIKE_PARAM, 0.f);
		set(Resonans::TUNE_PARAM, 0.f);
		plug(Resonans::VOCT_INPUT, 0.f);
		strike(10.f);
		h = run(48000, 4800);
		check(h.finite && h.peak > 1.f && h.peak < 9.f, string::f("a strike rings (peak %.2f V)", h.peak));
		check(std::fabs(cents(h.hz, 261.6256)) < 3.0, string::f("0 V at V/OCT is C4: %.3f Hz, %.2f cents off", h.hz, cents(h.hz, 261.6256)));
		check(m->lights[Resonans::RING_LIGHT].getBrightness() > 0.1f, "the first resonator's light is lit");

		// The whole point: a volt is an octave, all the way up and down. Each
		// note is struck afresh.
		double worst = 0.0;
		for (int volts = -3; volts <= 3; volts++) {
			m->onReset();
			plug(Resonans::VOCT_INPUT, (float) volts);
			strike(10.f);
			run(volts < -1 ? 24000 : 4800);
			h = run(24000 + (volts < -1 ? 72000 : 0));
			double want = 261.6256 * std::pow(2.0, volts);
			double off = cents(h.hz, want);
			worst = std::max(worst, std::fabs(off));
			check(std::fabs(off) < 3.0, string::f("%+d V at V/OCT: %.3f Hz, %.2f cents from %.3f", volts, h.hz, off, want));
		}
		std::fprintf(log, "      worst over seven octaves: %.3f cents\n", worst);
		m->onReset();
		plug(Resonans::VOCT_INPUT, 1.f);
		set(Resonans::TUNE_PARAM, -1.f);
		strike(10.f);
		run(4800);
		h = run(24000);
		check(std::fabs(cents(h.hz, 261.6256)) < 3.0, string::f("TUNE down an octave and V/OCT up one is C4 again (%.2f cents off)", cents(h.hz, 261.6256)));
		set(Resonans::TUNE_PARAM, 0.f);
		plug(Resonans::VOCT_INPUT, 0.f);

		// It was struck once, some seconds ago, and DECAY is at full.
		h = run(48000);
		check(h.peak > 1.f, string::f("at full DECAY it is still ringing (peak %.2f V)", h.peak));
		set(Resonans::DECAY_PARAM, 0.3f);
		run(96000);
		h = run(4800);
		check(h.peak < 0.01f, string::f("DECAY turned down, it dies away (peak %.4f V)", h.peak));
		check(m->lights[Resonans::RING_LIGHT].getBrightness() < 0.01f, "and its light goes out");

		// The DECAY jack does the knob's work.
		plug(Resonans::DECAY_INPUT, 10.f);
		strike(10.f);
		run(96000);
		h = run(4800);
		check(h.peak > 1.f, string::f("10 V at the DECAY jack keeps it ringing (peak %.2f V)", h.peak));
		unplug(Resonans::DECAY_INPUT);
		run(96000);

		// HOLD, by the gate and by the button.
		strike(10.f);
		plug(Resonans::HOLD_INPUT, 10.f);
		run(96000);
		h = run(4800);
		check(h.peak > 0.5f, string::f("a gate at HOLD keeps the ring (peak %.2f V)", h.peak));
		check(m->lights[Resonans::HOLD_LIGHT].getBrightness() > 0.5f, "and lights HOLD");
		unplug(Resonans::HOLD_INPUT);
		run(96000);
		h = run(4800);
		check(h.peak < 0.01f, string::f("let go, it dies away (peak %.4f V)", h.peak));
		strike(10.f);
		set(Resonans::HOLD_PARAM, 1.f);
		run(96000);
		h = run(4800);
		check(h.peak > 0.5f, string::f("the HOLD button keeps the ring (peak %.2f V)", h.peak));
		float held = h.peak;
		strike(10.f);
		h = run(4800);
		check(h.peak < held * 1.05f, "while held, a strike is shut out");
		set(Resonans::HOLD_PARAM, 0.f);
		run(96000);

		// How hard: the trigger's height.
		set(Resonans::DECAY_PARAM, 0.5f);
		strike(10.f);
		float full = run(9600).peak;
		run(96000);
		strike(5.f);
		float half = run(9600).peak;
		run(96000);
		check(half > 0.4f * full && half < 0.6f * full, string::f("a 5 V strike is half a 10 V one (%.2f against %.2f V)", half, full));

		// CHORD: Octaves puts the third resonator an octave under the root.
		// Listen for it by counting how many are ringing.
		set(Resonans::CHORD_PARAM, 4.f);
		strike(10.f);
		run(2400);
		int lit = 0;
		for (int k = 0; k < MAX_RESONATORS; k++)
			if (m->lights[Resonans::RING_LIGHT + k].getBrightness() > 0.05f)
				lit++;
		check(lit == 3, string::f("with one note at V/OCT, three resonators ring (%d)", lit));
		check(m->chordUsed && m->chordShown == 4, "and the panel names the chord");
		run(96000);
		plug(Resonans::CHORD_INPUT, 10.f);
		run(128);
		check(m->chordShown == NUM_CHORDS - 1, "10 V at the CHORD jack is the last chord on the list");
		unplug(Resonans::CHORD_INPUT);

		// Several notes at V/OCT: one resonator each, at its own pitch.
		m->inputs[Resonans::VOCT_INPUT].channels = 5;
		for (int k = 0; k < 5; k++)
			m->inputs[Resonans::VOCT_INPUT].setVoltage(0.25f * k, k);
		strike(10.f);
		run(2400);
		lit = 0;
		for (int k = 0; k < MAX_RESONATORS; k++)
			if (m->lights[Resonans::RING_LIGHT + k].getBrightness() > 0.05f)
				lit++;
		check(lit == 5 && m->count == 5 && !m->chordUsed, string::f("five notes at V/OCT, five resonators (%d lit)", lit));
		bool pitches = true;
		for (int k = 0; k < 5; k++)
			if (std::fabs(m->bank.resonators[k].pitchNow - 0.25f * k) > 1e-4f)
				pitches = false;
		check(pitches, "each at its own note");
		run(96000);
		// A polyphonic STRIKE strikes only its own.
		m->inputs[Resonans::STRIKE_INPUT].channels = 5;
		for (int k = 0; k < 5; k++)
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f, k);
		run(4);
		m->inputs[Resonans::STRIKE_INPUT].setVoltage(10.f, 3);
		run(48);
		m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f, 3);
		run(2400);
		lit = 0;
		for (int k = 0; k < MAX_RESONATORS; k++)
			if (m->lights[Resonans::RING_LIGHT + k].getBrightness() > 0.05f)
				lit++;
		check(lit == 1 && m->lights[Resonans::RING_LIGHT + 3].getBrightness() > 0.05f, string::f("a strike on the fourth channel rings only the fourth (%d lit)", lit));
		run(96000);
		m->inputs[Resonans::STRIKE_INPUT].channels = 1;
		for (int k = 1; k < 5; k++)
			m->inputs[Resonans::VOCT_INPUT].setVoltage(0.f, k);
		plug(Resonans::VOCT_INPUT, 0.f);
		set(Resonans::CHORD_PARAM, 0.f);

		// Sound in: dry at MIX 0, and resonating at MIX 1.
		set(Resonans::MIX_PARAM, 0.f);
		m->inputs[Resonans::LEFT_INPUT].channels = 1;
		bool dry = true;
		uint32_t seed = 12345u;
		auto noise = [&]() {
			seed = seed * 1664525u + 1013904223u;
			return 5.f * ((float) (seed >> 8) / 8388608.f - 1.f);
		};
		for (int i = 0; i < 4800; i++) {
			float v = noise();
			m->inputs[Resonans::LEFT_INPUT].setVoltage(v);
			m->process(args);
			if (std::fabs(m->outputs[Resonans::LEFT_OUTPUT].getVoltage() - v) > 1e-5f)
				dry = false;
		}
		check(dry, "MIX at nothing: what comes in goes out untouched");
		set(Resonans::MIX_PARAM, 1.f);
		plug(Resonans::MIX_INPUT, 0.f);
		double on = 0.0, off = 0.0, re[2] = {0, 0}, im[2] = {0, 0};
		for (int i = 0; i < 96000; i++) {
			m->inputs[Resonans::LEFT_INPUT].setVoltage(noise());
			m->process(args);
			float v = m->outputs[Resonans::LEFT_OUTPUT].getVoltage();
			if (i >= 48000) {
				for (int which = 0; which < 2; which++) {
					double w = 2.0 * M_PI * 261.6256 * (which ? 1.5 : 1.0) * i / 48000.0;
					re[which] += v * std::cos(w);
					im[which] += v * std::sin(w);
				}
			}
		}
		on = std::sqrt(re[0] * re[0] + im[0] * im[0]);
		off = std::sqrt(re[1] * re[1] + im[1] * im[1]);
		check(on > 5.0 * off, string::f("noise played through it rings at the note (%.0f times what is beside it)", on / std::max(off, 1e-9)));
		unplug(Resonans::MIX_INPUT);
		m->inputs[Resonans::LEFT_INPUT].setVoltage(0.f);
		m->inputs[Resonans::LEFT_INPUT].channels = 0;
		run(96000);

		// DRIVE and RUST by their jacks.
		set(Resonans::STRIKE_PARAM, 0.5f);
		strike(10.f);
		Heard clean = run(24000);
		run(96000);
		plug(Resonans::DRIVE_INPUT, 8.f);
		strike(10.f);
		double sum = 0.0;
		for (int i = 0; i < 24000; i++) {
			m->process(args);
			float v = m->outputs[Resonans::LEFT_OUTPUT].getVoltage();
			sum += (double) v * v;
		}
		unplug(Resonans::DRIVE_INPUT);
		run(96000);
		strike(10.f);
		double plain = 0.0;
		for (int i = 0; i < 24000; i++) {
			m->process(args);
			float v = m->outputs[Resonans::LEFT_OUTPUT].getVoltage();
			plain += (double) v * v;
		}
		check(sum > 1.5 * plain && clean.finite, string::f("8 V at the DRIVE jack thickens a strike (%.1f times the energy)", sum / std::max(plain, 1e-9)));
		run(96000);
		plug(Resonans::RUST_INPUT, 10.f);
		strike(10.f);
		int changes = 0;
		float before = 0.f;
		for (int i = 0; i < 4800; i++) {
			m->process(args);
			float v = m->outputs[Resonans::LEFT_OUTPUT].getVoltage();
			if (std::fabs(v - before) > 0.02f)
				changes++;
			before = v;
		}
		// 4800 samples is a little over 26 periods of C4: three steps in each.
		check(changes > 20 && changes <= 3 * 28, string::f("10 V at the RUST jack: three steps to a period (%d changes in 26 periods)", changes));
		unplug(Resonans::RUST_INPUT);
		run(96000);

		// BOW: no strike and nothing coming in, and it sounds, in tune.
		set(Resonans::STRIKE_PARAM, 0.f);
		m->onReset();
		plug(Resonans::BOW_INPUT, 6.f);
		run(96000);
		h = run(48000);
		check(h.finite && h.peak > 0.8f && h.peak < 4.f, string::f("6 V at the BOW jack and nothing else: it sounds (peak %.2f V)", h.peak));
		check(std::fabs(cents(h.hz, 261.6256)) < 1.0, string::f("bowed, 0 V at V/OCT is C4 (%.3f cents off)", cents(h.hz, 261.6256)));
		unplug(Resonans::BOW_INPUT);
		run(96000);
		h = run(4800);
		check(h.peak < 0.01f, string::f("the bow lifted, it dies away (peak %.4f V)", h.peak));

		// DAMP the other way: the note dies and leaves its fourth harmonic.
		set(Resonans::DAMP_PARAM, 0.8f);
		set(Resonans::STRIKE_PARAM, 0.5f);
		set(Resonans::DECAY_PARAM, 0.8f);
		m->onReset();
		strike(10.f);
		run(48000);
		h = run(24000);
		check(std::fabs(cents(h.hz, 4.0 * 261.6256)) < 1.0,
			string::f("DAMP to the right: what is left is two octaves up (%.3f Hz, %.3f cents off)", h.hz, cents(h.hz, 4.0 * 261.6256)));
		set(Resonans::DAMP_PARAM, -0.9f);
		set(Resonans::DECAY_PARAM, 0.5f);

		// PREPARE by its jack, both ways.
		auto record = [&](int samples) {
			std::vector<float> heard(samples);
			for (int i = 0; i < samples; i++) {
				m->process(args);
				heard[i] = m->outputs[Resonans::LEFT_OUTPUT].getVoltage();
			}
			return heard;
		};
		auto turns = [](const std::vector<float>& x) {
			int count = 0;
			for (size_t i = 2; i < x.size(); i++)
				if ((x[i] - x[i - 1]) * (x[i - 1] - x[i - 2]) < 0.f)
					count++;
			return count;
		};
		auto apart = [](const std::vector<float>& a, const std::vector<float>& b) {
			double differ = 0.0, size = 0.0;
			for (size_t i = 0; i < a.size(); i++) {
				differ += std::fabs(a[i] - b[i]);
				size += std::fabs(a[i]);
			}
			return differ / std::max(size, 1e-9);
		};
		m->onReset();
		strike(10.f);
		std::vector<float> bare = record(9600);
		m->onReset();
		plug(Resonans::PREPARE_INPUT, -4.f);
		strike(10.f);
		std::vector<float> buzzing = record(9600);
		check(turns(buzzing) > 2 * turns(bare) && apart(bare, buzzing) > 0.05,
			string::f("-4 V at the PREPARE jack: the strings buzz (%d turns in the sound against %d)", turns(buzzing), turns(bare)));
		check(m->prepareShown == -1, "and the panel says so");
		m->onReset();
		plug(Resonans::PREPARE_INPUT, 4.f);
		strike(10.f);
		std::vector<float> rattling = record(9600);
		check(apart(bare, rattling) > 0.05 && apart(buzzing, rattling) > 0.05,
			string::f("+4 V at the PREPARE jack: something rattles (%.0f%% apart from the bare strings)", 100.0 * apart(bare, rattling)));
		check(m->prepareShown == 1, "and the panel says so");
		unplug(Resonans::PREPARE_INPUT);
		m->onReset();

		// Mono and stereo.
		set(Resonans::CHORD_PARAM, 4.f);
		strike(10.f);
		h = run(4800);
		check(h.same, "with one output used, the other carries the same");
		run(96000);
		m->outputs[Resonans::RIGHT_OUTPUT].channels = 1;
		set(Resonans::SPREAD_PARAM, 1.f);
		strike(10.f);
		h = run(4800);
		check(!h.same && h.finite, "with both used and SPREAD up, the two sides differ");
		m->onReset(); // nothing left over from the two sides having differed
		set(Resonans::SPREAD_PARAM, 0.f);
		strike(10.f);
		h = run(4800);
		check(h.same, "SPREAD at nothing: the two sides are the same");
		run(96000);

		// VEL: how hard, in place of the trigger's height.
		{
			for (int i = 0; i < Resonans::PARAMS_LEN; i++)
				m->params[i].setValue(m->paramQuantities[i]->getDefaultValue());
			set(Resonans::MIX_PARAM, 1.f);
			set(Resonans::CHORD_PARAM, 0.f);
			m->outputs[Resonans::RIGHT_OUTPUT].channels = 0;
			plug(Resonans::VOCT_INPUT, 0.f);
			auto struck = [&](float trigger) {
				m->onReset();
				run(64);
				strike(trigger);
				return run(4800).peak;
			};
			unplug(Resonans::VEL_INPUT);
			const float full = struck(10.f), half = struck(5.f);
			plug(Resonans::VEL_INPUT, 5.f);
			const float velHalf = struck(10.f);
			plug(Resonans::VEL_INPUT, 10.f);
			const float velFull = struck(5.f);
			plug(Resonans::VEL_INPUT, 0.f);
			const float velNone = struck(10.f);
			plug(Resonans::VEL_INPUT, 25.f);
			const float velOver = struck(10.f);
			// (a softer strike is duller too, so its peak is not simply half)
			check(full > 0.1f && half < 0.6f * full && half > 0.2f * full, string::f("with nothing at VEL the trigger's height is how hard, as before (5 V peaks at %.2f of 10 V)", half / full));
			check(std::fabs(velHalf - half) < 1e-4f * full && std::fabs(velFull - full) < 1e-4f * full,
				string::f("with VEL patched it is VEL: 5 V under a 10 V trigger is the strike a 5 V trigger makes (%.4f, %.4f), and 10 V under a 5 V trigger the full one (%.4f, %.4f)", velHalf, half, velFull, full));
			check(velNone == 0.f && std::fabs(velOver - full) < 1e-4f * full, string::f("0 V at VEL is no strike at all, and more than 10 V is no more than full (%.2f)", velOver / full));

			// a channel of VEL for each string
			m->onReset();
			m->inputs[Resonans::VOCT_INPUT].channels = 3;
			m->inputs[Resonans::STRIKE_INPUT].channels = 3;
			m->inputs[Resonans::VEL_INPUT].channels = 3;
			static const float vel[3] = {2.5f, 10.f, 5.f};
			for (int k = 0; k < 3; k++) {
				m->inputs[Resonans::VOCT_INPUT].setVoltage(0.25f * k, k);
				m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f, k);
				m->inputs[Resonans::VEL_INPUT].setVoltage(vel[k], k);
			}
			run(64);
			for (int k = 0; k < 3; k++)
				m->inputs[Resonans::STRIKE_INPUT].setVoltage(10.f, k);
			run(480);
			const float l0 = m->bank.resonators[0].level, l1 = m->bank.resonators[1].level, l2 = m->bank.resonators[2].level;
			check(l0 > 0.f && l0 < l2 && l2 < l1 && l0 < 0.5f * l1, string::f("a channel of VEL for each string: struck together at 2.5, 10 and 5 V they ring %.3f, %.3f and %.3f", l0, l1, l2));
			// one trigger for all, each string still by its own VEL
			m->onReset();
			for (int k = 0; k < 3; k++)
				m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f, k);
			m->inputs[Resonans::STRIKE_INPUT].channels = 1;
			run(64);
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(10.f);
			run(480);
			const float o0 = m->bank.resonators[0].level, o1 = m->bank.resonators[1].level, o2 = m->bank.resonators[2].level;
			check(o0 > 0.f && o0 < o2 && o2 < o1, string::f("and with one trigger for all, each is still as hard as its own channel says (%.3f, %.3f, %.3f)", o0, o1, o2));
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f);
			for (int k = 0; k < 3; k++) {
				m->inputs[Resonans::VOCT_INPUT].setVoltage(0.f, k);
				m->inputs[Resonans::VEL_INPUT].setVoltage(0.f, k);
			}
			unplug(Resonans::VEL_INPUT);
			m->onReset();
		}

		// NOTES: a line of notes rings over itself, a gate damps its string,
		// and PLACE is where the string is struck.
		{
			auto fresh = [&]() {
				for (int i = 0; i < Resonans::INPUTS_LEN; i++)
					unplug(i);
				for (int i = 0; i < Resonans::PARAMS_LEN; i++)
					m->params[i].setValue(m->paramQuantities[i]->getDefaultValue());
				set(Resonans::MIX_PARAM, 1.f);
				set(Resonans::TUNE_PARAM, 0.f);
				set(Resonans::CHORD_PARAM, 0.f);
				set(Resonans::DECAY_PARAM, 0.8f);
				m->onReset();
				plug(Resonans::VOCT_INPUT, 0.f);
				plug(Resonans::STRIKE_INPUT, 0.f);
				run(256);
			};
			auto awake = [&]() {
				int n = 0;
				for (int k = 0; k < MAX_RESONATORS; k++)
					n += !m->bank.resonators[k].asleep();
				return n;
			};
			static const float line[3] = {0.f, 4.f / 12.f, 7.f / 12.f};
			// with NOTES off, as it was
			fresh();
			for (float note : line) {
				plug(Resonans::VOCT_INPUT, note);
				strike(10.f);
				run(4800);
			}
			bool dragged = awake() == 3;
			for (int k = 0; k < 3; k++)
				dragged = dragged && std::fabs(m->bank.resonators[k].pitchNow - line[2]) < 1e-4f;
			check(dragged && m->lights[Resonans::NOTES_LIGHT].getBrightness() == 0.f && m->chordUsed && !m->notesShown, "with NOTES off three notes one after another leave three strings, all at the last note, as before");
			// and on
			fresh();
			set(Resonans::NOTES_PARAM, 1.f);
			for (float note : line) {
				plug(Resonans::VOCT_INPUT, note);
				strike(10.f);
				run(4800);
			}
			int found = 0;
			for (float note : line)
				for (int k = 0; k < MAX_RESONATORS; k++)
					found += !m->bank.resonators[k].asleep() && std::fabs(m->bank.resonators[k].pitchNow - note) < 1e-4f;
			check(awake() == 3 && found == 3 && m->count == 8 && m->notesShown && !m->chordUsed && m->lights[Resonans::NOTES_LIGHT].getBrightness() == 1.f,
				string::f("with NOTES on each takes a string of its own and keeps its note: %d strings ringing, at the three notes; the panel says 8 STRINGS", awake()));
			plug(Resonans::VOCT_INPUT, line[0]);
			strike(10.f);
			run(4800);
			check(awake() == 3, "the first note again is struck on its own string");
			// the pitch a few samples after its trigger
			fresh();
			set(Resonans::NOTES_PARAM, 1.f);
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(10.f);
			run(5);
			plug(Resonans::VOCT_INPUT, 1.f);
			run(43);
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f);
			run(4800);
			h = run(24000);
			check(awake() == 1 && std::fabs(cents(h.hz, 523.2511)) < 3.0, string::f("a pitch that comes five samples after its trigger is that note's (%.2f cents from C5)", cents(h.hz, 523.2511)));
			plug(Resonans::VOCT_INPUT, 0.f);
			run(4800);
			h = run(24000);
			check(std::fabs(cents(h.hz, 523.2511)) < 3.0, "and V/OCT moving afterwards does not move the string");

			// a gate damps; a trigger does not
			fresh();
			set(Resonans::NOTES_PARAM, 1.f);
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(10.f);
			run(9600);
			const float held = run(2400).peak;
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f);
			run(9600);
			const float let = run(2400).peak;
			fresh();
			set(Resonans::NOTES_PARAM, 1.f);
			strike(10.f);
			run(9600 - 48);
			const float trigHeld = run(2400).peak;
			run(9600);
			const float trigLet = run(2400).peak;
			check(held > 0.3f && let < 0.01f * held, string::f("a gate at TRIG: the string rings while it is up (%.2f V) and is damped when it ends (%.4f V a fifth of a second on)", held, let));
			check(trigLet > 0.5f * trigHeld, string::f("a trigger leaves it ringing (%.2f V, then %.2f V)", trigHeld, trigLet));
			// with NOTES off a gate damps nothing
			fresh();
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(10.f);
			run(12000);
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f);
			const float offHeld = run(2400).peak;
			run(9600);
			const float offLet = run(2400).peak;
			check(offLet > 0.5f * offHeld, string::f("with NOTES off a gate's end damps nothing (%.2f V, then %.2f V)", offHeld, offLet));

			// a chord at V/OCT, a gate for each: each damps its own
			fresh();
			set(Resonans::NOTES_PARAM, 1.f);
			m->inputs[Resonans::VOCT_INPUT].channels = 3;
			m->inputs[Resonans::STRIKE_INPUT].channels = 3;
			for (int k = 0; k < 3; k++) {
				m->inputs[Resonans::VOCT_INPUT].setVoltage(line[k], k);
				m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f, k);
			}
			run(64);
			for (int k = 0; k < 3; k++)
				m->inputs[Resonans::STRIKE_INPUT].setVoltage(10.f, k);
			run(4800);
			m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f, 1);
			run(48000);
			const float s0 = m->bank.resonators[0].level, s1 = m->bank.resonators[1].level, s2 = m->bank.resonators[2].level;
			check(m->count == 3 && !m->notesShown && s1 < 0.002f && s0 > 0.03f && s2 > 0.03f, string::f("with a chord at V/OCT and a gate for each string, the gate that ends damps its own (%.4f) and the others ring on (%.3f, %.3f)", s1, s0, s2));
			for (int k = 0; k < 3; k++) {
				m->inputs[Resonans::VOCT_INPUT].setVoltage(0.f, k);
				m->inputs[Resonans::STRIKE_INPUT].setVoltage(0.f, k);
			}

			// PLACE: struck in the middle, the octave above the note is gone
			auto octave = [&](float place) {
				fresh();
				set(Resonans::NOTES_PARAM, 1.f);
				set(Resonans::DAMP_PARAM, 0.f);
				set(Resonans::PLACE_PARAM, place);
				strike(2.5f);
				run(2400);
				// how much of the left output is at 523.25 Hz, over a tenth of a second
				double re = 0.0, im = 0.0;
				for (int i = 0; i < 4800; i++) {
					m->process(args);
					args.frame++;
					double v = m->outputs[Resonans::LEFT_OUTPUT].getVoltage() * (0.5 - 0.5 * std::cos(2.0 * M_PI * (i + 0.5) / 4800.0));
					re += v * std::cos(2.0 * M_PI * 523.2511 * i / 48000.0);
					im += v * std::sin(2.0 * M_PI * 523.2511 * i / 48000.0);
				}
				return std::sqrt(re * re + im * im) / 1200.0;
			};
			const double plain = octave(0.f), middle = octave(1.f);
			check(plain > 0.01 && middle < 0.05 * plain, string::f("PLACE: struck in the middle of the string the octave above the note is gone (%.4f V of it, against %.4f V struck nowhere in particular)", middle, plain));
			fresh();
		}

		// Put everything back as it was found.
		m->outputs[Resonans::LEFT_OUTPUT].channels = 0;
		m->outputs[Resonans::RIGHT_OUTPUT].channels = 0;
		unplug(Resonans::VOCT_INPUT);
		unplug(Resonans::STRIKE_INPUT);
		for (int i = 0; i < Resonans::PARAMS_LEN; i++)
			m->params[i].setValue(m->paramQuantities[i]->getDefaultValue());
		m->onReset();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelResonans = createModel<Resonans, ResonansWidget>("Resonans");
