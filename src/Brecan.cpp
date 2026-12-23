// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Brecan: a distortion in three bands, each with its own circuit, on a supply
// that can be starved, with a feedback loop that sounds a note and a follower
// that moves the drive. The sound is made in src/drive (no Rack code there);
// this file is the panel and the jacks.
#include "plugin.hpp"
#include "drive/Brecan.hpp"

using namespace brecan;

struct Brecan : Module {
	enum ParamId {
		INPUT_PARAM, SPLIT_LOW_PARAM, SPLIT_HIGH_PARAM,
		DRIVE_PARAM,
		ENUMS(BAND_DRIVE_PARAM, BANDS), ENUMS(CIRCUIT_PARAM, BANDS), ENUMS(LEVEL_PARAM, BANDS), ENUMS(SOLO_PARAM, BANDS),
		STARVE_PARAM, SAG_PARAM,
		FEEDBACK_PARAM, TUNE_PARAM, DAMP_PARAM, INVERT_PARAM,
		ENV_PARAM, SPEED_PARAM,
		MIX_PARAM, OUTPUT_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		LEFT_INPUT, RIGHT_INPUT,
		DRIVE_INPUT, ENUMS(BAND_DRIVE_INPUT, BANDS),
		STARVE_INPUT, FEEDBACK_INPUT, VOCT_INPUT, SIDECHAIN_INPUT, MIX_INPUT,
		INPUTS_LEN
	};
	enum OutputId { LEFT_OUTPUT, RIGHT_OUTPUT, ENV_OUTPUT, OUTPUTS_LEN };
	enum LightId { ENUMS(HEAT_LIGHT, BANDS), ENUMS(SOLO_LIGHT, BANDS), INVERT_LIGHT, ENV_LIGHT, LIGHTS_LEN };

	struct LevelQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float gain = levelGain(getValue());
			if (gain <= 0.f)
				return "-inf";
			return string::f("%.1f", 20.f * std::log10(gain));
		}
	};
	struct TuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float hz = tuneHz(getValue(), 0.f);
			return string::f("%s (%.1f Hz)", noteName(hz).c_str(), hz);
		}
	};
	struct SpeedQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float s = followerSeconds(getValue());
			return s < 1.f ? string::f("%.0f ms", s * 1000.f) : string::f("%.2f s", s);
		}
	};

	// A pitch as the nearest note, "C3", and how many cents it is from it.
	static std::string nearestNote(float hz, int& cents) {
		static const char* const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
		cents = 0;
		if (!(hz > 0.f))
			return "";
		float semis = 12.f * std::log2(hz / 261.6256f);
		int nearest = (int) std::round(semis);
		cents = (int) std::round(100.f * (semis - nearest));
		int note = ((nearest % 12) + 12) % 12;
		int octave = 4 + (nearest - note) / 12;
		return string::f("%s%d", names[note], octave);
	}
	// The two together: "C3 +12".
	static std::string noteName(float hz) {
		int cents = 0;
		std::string name = nearestNote(hz, cents);
		return cents == 0 ? name : name + string::f(" %+d", cents);
	}

	brecan::Engine engine; // Rack has an Engine of its own
	float rate = 0.f;
	int oversample = 4; // from the menu
	int lightDivider = 0;
	// for the panel
	int circuitShown[BANDS] = {};
	float supplyShown = 1.f;
	float loopHzShown = 130.8128f;
	bool loopShown = false;

	Brecan() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(INPUT_PARAM, 0.f, 1.f, 0.25f, "Input", " dB", 0.f, 48.f, -12.f);
		configParam(SPLIT_LOW_PARAM, 0.f, 1.f, 0.441215f, "Split between LOW and MID", " Hz", 20.f, 40.f);
		configParam(SPLIT_HIGH_PARAM, 0.f, 1.f, 0.362783f, "Split between MID and HIGH", " Hz", 12.5f, 800.f);
		configParam(DRIVE_PARAM, 0.f, 1.f, 0.3f, "Drive, for all three bands", "%", 0.f, 100.f);
		static const char* const bands[BANDS] = {"Low", "Mid", "High"};
		for (int b = 0; b < BANDS; b++) {
			std::string name = bands[b];
			configParam(BAND_DRIVE_PARAM + b, 0.f, 1.f, 0.f, name + " drive, on top of the drive for all", "%", 0.f, 100.f);
			configSwitch(CIRCUIT_PARAM + b, 0.f, CIRCUITS - 1, WARM, name + " circuit",
				{"Warm: soft, uneven, lows held back", "Hard: flat-topped and tight", "Fuzz: two stages, gated, spitting as it dies", "Fold: the wave turned back on itself"});
			configParam<LevelQuantity>(LEVEL_PARAM + b, 0.f, 1.f, 0.75f, name + " level", " dB");
			configSwitch(SOLO_PARAM + b, 0.f, 1.f, 0.f, name + " solo (the driven sound only)", {"Off", "On"});
			getParamQuantity(SOLO_PARAM + b)->randomizeEnabled = false;
			configInput(BAND_DRIVE_INPUT + b, name + " drive CV (10 V = the whole knob)");
			configLight(HEAT_LIGHT + b, name + " clipping");
		}
		configParam(STARVE_PARAM, 0.f, 1.f, 0.f, "Starve: the supply runs down; quiet sound is swallowed", "%", 0.f, 100.f);
		configParam(SAG_PARAM, 0.f, 1.f, 0.f, "Sag: loud playing pulls the supply down", "%", 0.f, 100.f);
		configParam(FEEDBACK_PARAM, 0.f, 1.f, 0.f, "Feedback: a loop round the circuits that sounds a note", "%", 0.f, 100.f);
		configParam<TuneQuantity>(TUNE_PARAM, -1.f, 1.f, -1.f / 3.f, "The loop's note");
		configParam(DAMP_PARAM, 0.f, 1.f, 0.5f, "Damp: how closely the loop is held to its note", "%", 0.f, 100.f);
		configSwitch(INVERT_PARAM, 0.f, 1.f, 0.f, "Invert the loop: an octave lower, and hollow", {"Off", "On"});
		configParam(ENV_PARAM, -1.f, 1.f, 0.f, "Envelope to drive: right, loud playing drives harder; left, it backs off", "%", 0.f, 100.f);
		configParam<SpeedQuantity>(SPEED_PARAM, 0.f, 1.f, 0.4f, "How slowly the envelope falls");
		configParam(MIX_PARAM, 0.f, 1.f, 1.f, "Mix", "%", 0.f, 100.f);
		configParam<LevelQuantity>(OUTPUT_PARAM, 0.f, 1.f, 0.75f, "Output level", " dB");

		configInput(LEFT_INPUT, "Left, or mono");
		configInput(RIGHT_INPUT, "Right");
		configInput(DRIVE_INPUT, "Drive CV, for all three bands (10 V = the whole knob)");
		configInput(STARVE_INPUT, "Starve CV (10 V = the whole knob)");
		configInput(FEEDBACK_INPUT, "Feedback CV (10 V = the whole knob)");
		configInput(VOCT_INPUT, "1 V/oct for the loop's note");
		configInput(SIDECHAIN_INPUT, "Sidechain: the envelope follows this and not the input");
		configInput(MIX_INPUT, "Mix CV (10 V = the whole knob)");
		configOutput(LEFT_OUTPUT, "Left, or mono");
		configOutput(RIGHT_OUTPUT, "Right");
		configOutput(ENV_OUTPUT, "Envelope (0 to 10 V)");
		configLight(ENV_LIGHT, "Envelope");
		configBypass(LEFT_INPUT, LEFT_OUTPUT);
		configBypass(RIGHT_INPUT, RIGHT_OUTPUT);

		engine.seed(random::u32());
	}

	void onReset() override {
		engine.reset();
		oversample = 4;
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "oversample", json_integer(oversample));
		return root;
	}
	void dataFromJson(json_t* root) override {
		json_t* by = json_object_get(root, "oversample");
		if (json_is_integer(by)) {
			int n = (int) json_integer_value(by);
			oversample = n == 2 || n == 8 ? n : 4;
		}
	}

	float knob(int param, int input) { return clamp(params[param].getValue() + inputs[input].getVoltage() * 0.1f, 0.f, 1.f); }

	void process(const ProcessArgs& args) override {
		if (args.sampleRate != rate) {
			rate = args.sampleRate;
			engine.setSampleRate(rate);
		}

		Controls c;
		c.input = params[INPUT_PARAM].getValue();
		c.splitLow = params[SPLIT_LOW_PARAM].getValue();
		c.splitHigh = params[SPLIT_HIGH_PARAM].getValue();
		c.drive = knob(DRIVE_PARAM, DRIVE_INPUT);
		for (int b = 0; b < BANDS; b++) {
			c.band[b].circuit = clamp((int) std::round(params[CIRCUIT_PARAM + b].getValue()), 0, CIRCUITS - 1);
			// A band's CV can take away from the drive for all as well as add to it.
			c.band[b].drive = clamp(params[BAND_DRIVE_PARAM + b].getValue() + inputs[BAND_DRIVE_INPUT + b].getVoltage() * 0.1f, -1.f, 1.f);
			c.band[b].level = params[LEVEL_PARAM + b].getValue();
			c.band[b].solo = params[SOLO_PARAM + b].getValue() > 0.5f;
		}
		c.starve = knob(STARVE_PARAM, STARVE_INPUT);
		c.sag = params[SAG_PARAM].getValue();
		c.feedback = knob(FEEDBACK_PARAM, FEEDBACK_INPUT);
		c.tune = params[TUNE_PARAM].getValue();
		c.voct = inputs[VOCT_INPUT].getVoltage();
		c.damp = params[DAMP_PARAM].getValue();
		c.inverted = params[INVERT_PARAM].getValue() > 0.5f;
		c.env = params[ENV_PARAM].getValue();
		c.speed = params[SPEED_PARAM].getValue();
		c.mix = knob(MIX_PARAM, MIX_INPUT);
		c.output = params[OUTPUT_PARAM].getValue();
		c.stereo = inputs[RIGHT_INPUT].isConnected();
		c.sidechained = inputs[SIDECHAIN_INPUT].isConnected();
		c.oversample = oversample;

		Frame frame;
		frame.in[0] = inputs[LEFT_INPUT].getVoltageSum();
		frame.in[1] = inputs[RIGHT_INPUT].getVoltageSum();
		frame.sidechain = inputs[SIDECHAIN_INPUT].getVoltageSum();
		engine.process(c, frame);
		outputs[LEFT_OUTPUT].setVoltage(frame.out[0]);
		outputs[RIGHT_OUTPUT].setVoltage(frame.out[1]);
		outputs[ENV_OUTPUT].setVoltage(frame.env);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			for (int b = 0; b < BANDS; b++) {
				circuitShown[b] = c.band[b].circuit;
				lights[HEAT_LIGHT + b].setBrightness(engine.heat(b));
				lights[SOLO_LIGHT + b].setBrightness(c.band[b].solo ? 1.f : 0.f);
			}
			lights[INVERT_LIGHT].setBrightness(c.inverted ? 1.f : 0.f);
			lights[ENV_LIGHT].setBrightness(frame.env * 0.1f);
			supplyShown = engine.supply();
			loopShown = c.feedback > 0.f;
			// what the loop will sound, running or not; turned over, that is an octave lower
			loopHzShown = (loopShown ? engine.loopHz() : clamp(tuneHz(c.tune, c.voct), 16.f, 4186.f)) * (c.inverted ? 0.5f : 1.f);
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

// Where things sit, in pixels (the panel is 450 by 380): ten columns, and the
// same rows in each. Knobs in the top two rows, the bands' buttons under
// them, then a row of CV jacks, then what goes in and what comes out.
inline float col(int i) { return 27.f + 44.f * i; }
const float Y_HEAD = 41.f, Y_A = 78.f, Y_B = 146.f, Y_C = 198.f, Y_D = 244.f, Y_JACK = 283.f, ROW_IO = 346.f;
const int C_IN = 0, C_DRIVE = 1, C_BAND = 2, C_SUPPLY = 5, C_LOOP = 6, C_TUNE = 7, C_ENV = 8, C_OUT = 9;
const float METER_TOP = 180.f, METER_BOTTOM = 258.f;
// The screen that shows the loop's note, under the feedback's knobs.
const float SCREEN_X = 275.f, SCREEN_Y = 182.f, SCREEN_W = 76.f, SCREEN_H = 36.f;
const float PRINT_STRENGTH = 0.10f; // how visible the background print is, 0 to 1

// A button that steps through the four circuits; the name under it says which.
struct CircuitButton : VCVButton {
	CircuitButton() { momentary = false; }
	void onChange(const ChangeEvent& e) override {}
};

struct BrecanLabels : TransparentWidget {
	Brecan* module = NULL;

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

		// The print behind everything, pale on the black and very faint: as
		// wide as the panel, at its own shape (1985 by 1037), the sky behind
		// the top row of knobs and the ground above the row of jacks.
		std::shared_ptr<window::Image> print = APP->window->loadImage(asset::plugin(pluginInstance, "res/brecan-farm.png"));
		if (print && print->handle >= 0) {
			const float w = box.size.x, h = w * 1037.f / 1985.f;
			const float y = 92.f;
			nvgBeginPath(vg);
			nvgRect(vg, 0.f, y, w, h);
			nvgFillPaint(vg, nvgImagePattern(vg, 0.f, y, w, h, 0.f, print->handle, PRINT_STRENGTH));
			nvgFill(vg);
		}

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 56.f, h = w * ih / iw;
				const float x = 0.5f * (col(C_IN) + col(C_DRIVE)) - w / 2.f, y = 0.5f * (Y_C + Y_D) - h / 2.f;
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
		float end = nvgText(vg, 16.f, 21.f, "BRECAN", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 8.f, 21.f, "THREE-BAND DISTORTION", NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, box.size.x - 14.f, 21.f, "RASKELD MODULAR", NULL);

		// what each part of the panel is
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.6f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const struct { float from, to; const char* text; } heads[] = {
			{C_IN, C_DRIVE, "IN"}, {C_BAND, C_BAND + 2, "BANDS"}, {C_SUPPLY, C_SUPPLY, "SUPPLY"},
			{C_LOOP, C_TUNE, "FEEDBACK"}, {C_ENV, C_ENV, "DYNAMICS"}, {C_OUT, C_OUT, "OUT"},
		};
		for (const auto& h : heads)
			nvgText(vg, 0.5f * (col((int) h.from) + col((int) h.to)) + 0.8f, Y_HEAD, h.text, NULL);
		nvgText(vg, 0.5f * (col(C_IN) + col(C_DRIVE)) + 0.8f, Y_B - 33.f, "SPLIT", NULL);

		// names, above each control
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		static const struct { int c; float y; const char* text; } names[] = {
			{C_IN, Y_A - 23.f, "INPUT"}, {C_DRIVE, Y_A - 23.f, "DRIVE"},
			{C_BAND, Y_A - 23.f, "LOW"}, {C_BAND + 1, Y_A - 23.f, "MID"}, {C_BAND + 2, Y_A - 23.f, "HIGH"},
			{C_SUPPLY, Y_A - 23.f, "STARVE"}, {C_LOOP, Y_A - 23.f, "AMOUNT"}, {C_TUNE, Y_A - 23.f, "TUNE"},
			{C_ENV, Y_A - 23.f, "ENV"}, {C_OUT, Y_A - 23.f, "MIX"},
			{C_IN, Y_B - 21.f, "LOW"}, {C_DRIVE, Y_B - 21.f, "HIGH"},
			{C_BAND, Y_B - 21.f, "LEVEL"}, {C_BAND + 1, Y_B - 21.f, "LEVEL"}, {C_BAND + 2, Y_B - 21.f, "LEVEL"},
			{C_SUPPLY, Y_B - 21.f, "SAG"}, {C_LOOP, Y_B - 21.f, "DAMP"}, {C_TUNE, Y_B - 21.f, "INVERT"},
			{C_ENV, Y_B - 21.f, "SPEED"}, {C_OUT, Y_B - 21.f, "OUTPUT"},
			{C_BAND, Y_D - 15.f, "SOLO"}, {C_BAND + 1, Y_D - 15.f, "SOLO"}, {C_BAND + 2, Y_D - 15.f, "SOLO"},
			{C_TUNE, Y_JACK - 16.f, "V/OCT"},
			{C_IN, ROW_IO - 17.5f, "IN L"}, {C_DRIVE, ROW_IO - 17.5f, "IN R"},
		};
		for (const auto& n : names)
			nvgText(vg, col(n.c) + 0.75f, n.y, n.text, NULL);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgText(vg, col(C_ENV) + 0.4f, Y_JACK - 16.f, "SIDECHAIN", NULL);

		// The outputs, on their bone plates.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, col(C_TUNE) + 0.5f, ROW_IO - 17.5f, "ENV", NULL);
		nvgText(vg, col(C_ENV) + 0.5f, ROW_IO - 17.5f, "OUT L", NULL);
		nvgText(vg, col(C_OUT) + 0.5f, ROW_IO - 17.5f, "OUT R", NULL);

		// Each of the other jacks is the CV for the knob at the top of its column.
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.2f);
		static const int cvs[] = {C_DRIVE, C_BAND, C_BAND + 1, C_BAND + 2, C_SUPPLY, C_LOOP, C_OUT};
		for (int c : cvs)
			nvgText(vg, col(c) + 0.6f, Y_JACK - 16.f, "CV", NULL);

		// Which circuit each band has, in red under its button.
		static const char* const circuits[CIRCUITS] = {"WARM", "HARD", "FUZZ", "FOLD"};
		nvgFillColor(vg, blood);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.2f);
		for (int b = 0; b < BANDS; b++) {
			int circuit = module ? module->circuitShown[b] : WARM;
			nvgText(vg, col(C_BAND + b) + 0.6f, Y_C + 17.f, circuits[clamp(circuit, 0, CIRCUITS - 1)], NULL);
		}

		// The note the loop sounds, on a small screen: lit while the loop is
		// running, a ghost of itself while it is not.
		bool looping = module ? module->loopShown : true;
		float hz = module ? module->loopHzShown : 130.8128f;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, SCREEN_X + 0.5f, SCREEN_Y + 0.5f, SCREEN_W - 1.f, SCREEN_H - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		// the glass is set back a little: darker along the top, and a faint red on it while it is lit
		nvgBeginPath(vg);
		nvgRoundedRect(vg, SCREEN_X + 1.f, SCREEN_Y + 1.f, SCREEN_W - 2.f, SCREEN_H - 2.f, 2.f);
		nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, SCREEN_Y, 0.f, SCREEN_Y + SCREEN_H, nvgRGBA(0, 0, 0, 0),
			looping ? nvgRGBA(0xe0, 0x1c, 0x26, 0x16) : nvgRGBA(0xff, 0xff, 0xff, 0x05)));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, SCREEN_X + 0.5f, SCREEN_Y + 0.5f, SCREEN_W - 1.f, SCREEN_H - 1.f, 2.5f);
		nvgStrokeColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);

		std::shared_ptr<window::Font> mono = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
		if (mono && mono->handle >= 0)
			nvgFontFaceId(vg, mono->handle);
		int cents = 0;
		std::string note = Brecan::nearestNote(hz, cents);
		std::string off = string::f("%+d ct", cents);
		std::string pitch = string::f(hz < 1000.f ? "%.1f Hz" : "%.0f Hz", hz);
		const NVGcolor lit = looping ? blood : nvgRGB(0x52, 0x12, 0x16);
		// twice while it is lit: once blurred, for the glow
		for (int pass = looping ? 0 : 1; pass < 2; pass++) {
			nvgFontBlur(vg, pass == 0 ? 2.5f : 0.f);
			nvgFillColor(vg, pass == 0 ? nvgRGBA(0xe0, 0x1c, 0x26, 0x90) : lit);
			nvgTextLetterSpacing(vg, 0.f);
			nvgFontSize(vg, 17.f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			nvgText(vg, SCREEN_X + 6.f, SCREEN_Y + SCREEN_H / 2.f + 0.5f, note.c_str(), NULL);
			nvgFontSize(vg, 7.5f);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgText(vg, SCREEN_X + SCREEN_W - 6.f, SCREEN_Y + 11.5f, off.c_str(), NULL);
			nvgText(vg, SCREEN_X + SCREEN_W - 6.f, SCREEN_Y + SCREEN_H - 10.5f, pitch.c_str(), NULL);
		}
		nvgFontBlur(vg, 0.f);
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);

		// How much of the supply is left: a bar that empties, red once it is under half.
		float supply = module ? module->supplyShown : 1.f;
		const float x = col(C_SUPPLY), tall = METER_BOTTOM - METER_TOP;
		nvgBeginPath(vg);
		nvgRect(vg, x - 3.5f, METER_TOP - 0.5f, 7.f, tall + 1.f);
		nvgStrokeColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		float left = clamp(supply, 0.f, 1.f) * tall;
		nvgBeginPath(vg);
		nvgRect(vg, x - 2.f, METER_BOTTOM - left, 4.f, left);
		nvgFillColor(vg, supply < 0.5f ? blood : bone);
		nvgFill(vg);
		nvgRestore(vg);
	}
};

} // namespace

struct BrecanWidget : ModuleWidget {
	BrecanWidget(Brecan* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Brecan.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		BrecanLabels* labels = new BrecanLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		// in
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_IN), Y_A), module, Brecan::INPUT_PARAM));
		addParam(createParamCentered<RoundLargeBlackKnob>(Vec(col(C_DRIVE), Y_A), module, Brecan::DRIVE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_IN), Y_B), module, Brecan::SPLIT_LOW_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_DRIVE), Y_B), module, Brecan::SPLIT_HIGH_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_DRIVE), Y_JACK), module, Brecan::DRIVE_INPUT));

		// the three bands
		for (int b = 0; b < BANDS; b++) {
			const float x = col(C_BAND + b);
			addParam(createParamCentered<RoundBlackKnob>(Vec(x, Y_A), module, Brecan::BAND_DRIVE_PARAM + b));
			addChild(createLightCentered<SmallLight<TRBloodLight<>>>(Vec(x + 17.f, Y_A - 17.f), module, Brecan::HEAT_LIGHT + b));
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(x, Y_B), module, Brecan::LEVEL_PARAM + b));
			addParam(createParamCentered<CircuitButton>(Vec(x, Y_C), module, Brecan::CIRCUIT_PARAM + b));
			addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(x, Y_D), module, Brecan::SOLO_PARAM + b,
				Brecan::SOLO_LIGHT + b));
			addInput(createInputCentered<PJ301MPort>(Vec(x, Y_JACK), module, Brecan::BAND_DRIVE_INPUT + b));
		}

		// the supply
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_SUPPLY), Y_A), module, Brecan::STARVE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_SUPPLY), Y_B), module, Brecan::SAG_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_SUPPLY), Y_JACK), module, Brecan::STARVE_INPUT));

		// the loop
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_LOOP), Y_A), module, Brecan::FEEDBACK_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_TUNE), Y_A), module, Brecan::TUNE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_LOOP), Y_B), module, Brecan::DAMP_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(C_TUNE), Y_B), module, Brecan::INVERT_PARAM,
			Brecan::INVERT_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_LOOP), Y_JACK), module, Brecan::FEEDBACK_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_TUNE), Y_JACK), module, Brecan::VOCT_INPUT));

		// the follower
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_ENV), Y_A), module, Brecan::ENV_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_ENV), Y_B), module, Brecan::SPEED_PARAM));
		addChild(createLightCentered<MediumLight<TRBoneLight<>>>(Vec(col(C_ENV), Y_C), module, Brecan::ENV_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_ENV), Y_JACK), module, Brecan::SIDECHAIN_INPUT));

		// out
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_OUT), Y_A), module, Brecan::MIX_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_OUT), Y_B), module, Brecan::OUTPUT_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_OUT), Y_JACK), module, Brecan::MIX_INPUT));

		addInput(createInputCentered<PJ301MPort>(Vec(col(C_IN), ROW_IO), module, Brecan::LEFT_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_DRIVE), ROW_IO), module, Brecan::RIGHT_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(C_TUNE), ROW_IO), module, Brecan::ENV_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(C_ENV), ROW_IO), module, Brecan::LEFT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(C_OUT), ROW_IO), module, Brecan::RIGHT_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		Brecan* m = dynamic_cast<Brecan*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Oversampling", {"2 times (lighter)", "4 times", "8 times (cleanest)"},
			[=]() { return m->oversample == 2 ? 0 : (m->oversample == 8 ? 2 : 1); },
			[=](int i) { m->oversample = i == 0 ? 2 : (i == 2 ? 8 : 4); }));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: drive process() directly and log what came
	// out, to brecan-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Brecan* m = dynamic_cast<Brecan*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("brecan-selftest.log").c_str(), "w");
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
		auto plug = [&](int input, float volts) {
			m->inputs[input].channels = 1;
			m->inputs[input].setVoltage(volts);
		};
		auto unplug = [&](int input) {
			m->inputs[input].setVoltage(0.f);
			m->inputs[input].channels = 0;
		};
		auto set = [&](int param, float v) { m->params[param].setValue(v); };
		// A sine into the left input for a while (0 V of it is silence); both
		// outputs are kept from `skip` samples in.
		std::vector<float> left, right;
		long at = 0;
		auto play = [&](double hz, double volts, int samples, int skip = 0) {
			left.clear();
			right.clear();
			m->inputs[Brecan::LEFT_INPUT].channels = 1;
			for (int i = 0; i < samples; i++) {
				m->inputs[Brecan::LEFT_INPUT].setVoltage((float) (volts * std::sin(2.0 * PI * hz * at / 48000.0)));
				at++;
				m->process(args);
				args.frame++;
				if (i >= skip) {
					left.push_back(m->outputs[Brecan::LEFT_OUTPUT].getVoltage());
					right.push_back(m->outputs[Brecan::RIGHT_OUTPUT].getVoltage());
				}
			}
		};
		auto sizeAt = [&](const std::vector<float>& x, double hz) {
			double re = 0, im = 0;
			for (size_t i = 0; i < x.size(); i++) {
				re += x[i] * std::cos(2.0 * PI * hz * i / 48000.0);
				im += x[i] * std::sin(2.0 * PI * hz * i / 48000.0);
			}
			return 2.0 * std::sqrt(re * re + im * im) / std::max<size_t>(1, x.size());
		};
		auto most = [](const std::vector<float>& x) {
			float top = 0.f;
			for (float v : x)
				top = std::max(top, std::fabs(v));
			return top;
		};
		auto finite = [](const std::vector<float>& x) {
			for (float v : x)
				if (!std::isfinite(v))
					return false;
			return true;
		};
		// The pitch of a recording, from where it crosses zero going up.
		auto pitch = [](const std::vector<float>& x) {
			double first = -1.0, latest = -1.0;
			int crossings = 0;
			for (size_t i = 1; i < x.size(); i++) {
				if (x[i - 1] < 0.f && x[i] >= 0.f) {
					double where = i - 1 + (double) (-x[i - 1]) / (double) (x[i] - x[i - 1]);
					if (first < 0.0)
						first = where;
					latest = where;
					crossings++;
				}
			}
			return crossings > 1 ? (crossings - 1) * 48000.0 / (latest - first) : 0.0;
		};
		auto cents = [](double hz, double want) { return hz > 0.0 ? 1200.0 * std::log2(hz / want) : 9999.0; };
		auto dB = [](double ratio) { return 20.0 * std::log10(std::max(ratio, 1e-12)); };
		auto fresh = [&]() {
			for (int i = 0; i < Brecan::PARAMS_LEN; i++)
				m->params[i].setValue(m->paramQuantities[i]->getDefaultValue());
			for (int i = 0; i < Brecan::INPUTS_LEN; i++)
				unplug(i);
			m->onReset();
			set(Brecan::DRIVE_PARAM, 0.f);
		};
		const double NOTE = 548.0; // the middle of the middle band
		auto third = [&]() { return dB(sizeAt(left, 3 * NOTE) / std::max(1e-9, sizeAt(left, NOTE))); };

		check(m->paramQuantities[Brecan::DRIVE_PARAM]->getDefaultValue() == 0.3f, "in Rack, a new one starts with some drive");
		check(m->paramQuantities[Brecan::INPUT_PARAM]->getDisplayValueString() == "0" && m->paramQuantities[Brecan::SPLIT_LOW_PARAM]->getDisplayValueString().substr(0, 3) == "150",
			"INPUT starts at 0 dB and the low split at 150 Hz (" + m->paramQuantities[Brecan::INPUT_PARAM]->getDisplayValueString() + ", "
				+ m->paramQuantities[Brecan::SPLIT_LOW_PARAM]->getDisplayValueString() + ")");
		check(m->paramQuantities[Brecan::TUNE_PARAM]->getDisplayValueString().substr(0, 2) == "C3", "TUNE starts at C3 (" + m->paramQuantities[Brecan::TUNE_PARAM]->getDisplayValueString() + ")");
		check(Brecan::noteName(440.f) == "A4" && Brecan::noteName(130.8128f * 1.0116f) == "C3 +20", "notes are named as they should be (" + Brecan::noteName(130.8128f * 1.0116f) + ")");
		check(m->paramQuantities[Brecan::CIRCUIT_PARAM]->getDisplayValueString().substr(0, 4) == "Warm", "and every band in WARM");

		fresh();
		play(NOTE, 0.0, 4800);
		check(most(left) == 0.f && most(right) == 0.f, "with nothing coming in, it is silent");

		// No drive: nothing is changed.
		play(NOTE, 5.0, 24000, 12000);
		check(std::fabs(dB(sizeAt(left, NOTE) / 5.0)) < 0.1 && third() < -70.0, string::f("with no drive a sine comes out as it went in (%.3f dB, third harmonic %.1f dB)", dB(sizeAt(left, NOTE) / 5.0), third()));
		bool same = true;
		for (size_t i = 0; i < left.size(); i++)
			same = same && left[i] == right[i];
		check(same, "one input: both outputs carry the same");

		// The drive for all, its CV, and a band's own.
		set(Brecan::DRIVE_PARAM, 0.6f);
		play(NOTE, 5.0, 24000, 12000);
		double driven = third();
		check(driven > -30.0, string::f("DRIVE up: it clips (third harmonic %.1f dB)", driven));
		check(m->lights[Brecan::HEAT_LIGHT + 1].getBrightness() > 0.3f && m->lights[Brecan::HEAT_LIGHT + 2].getBrightness() < 0.1f, "and the light of the band the note is in says so");
		set(Brecan::DRIVE_PARAM, 0.f);
		plug(Brecan::DRIVE_INPUT, 6.f);
		play(NOTE, 5.0, 24000, 12000);
		check(std::fabs(third() - driven) < 0.5, string::f("6 V at the DRIVE jack is the same (%.1f dB)", third()));
		unplug(Brecan::DRIVE_INPUT);
		set(Brecan::BAND_DRIVE_PARAM + 1, 0.6f);
		play(NOTE, 5.0, 24000, 12000);
		check(std::fabs(third() - driven) < 1.5, string::f("so is the MID band's own knob, for a note in it (%.1f dB)", third()));
		set(Brecan::BAND_DRIVE_PARAM + 1, 0.f);
		plug(Brecan::BAND_DRIVE_INPUT + 1, 6.f);
		play(NOTE, 5.0, 24000, 12000);
		check(std::fabs(third() - driven) < 1.5, string::f("and 6 V at its jack (%.1f dB)", third()));
		set(Brecan::DRIVE_PARAM, 0.6f);
		m->inputs[Brecan::BAND_DRIVE_INPUT + 1].setVoltage(-6.f);
		play(NOTE, 5.0, 24000, 12000);
		check(third() < -60.0, string::f("-6 V there takes the drive for all away from that band (%.1f dB)", third()));
		unplug(Brecan::BAND_DRIVE_INPUT + 1);

		// The circuits.
		set(Brecan::DRIVE_PARAM, 0.6f);
		double second[CIRCUITS];
		std::vector<float> kept[CIRCUITS];
		for (int k = 0; k < CIRCUITS; k++) {
			for (int b = 0; b < BANDS; b++)
				set(Brecan::CIRCUIT_PARAM + b, (float) k);
			m->onReset();
			play(NOTE, 5.0, 24000, 12000);
			second[k] = dB(sizeAt(left, 2 * NOTE) / sizeAt(left, NOTE));
			kept[k] = left;
			check(m->circuitShown[1] == k && finite(left) && most(left) > 2.f, string::f("circuit %d: the panel names it and it sounds (%.1f V)", k + 1, most(left)));
		}
		check(second[WARM] > -40.0 && second[HARD] < -55.0 && second[FUZZ] > -40.0 && second[FOLD] < -55.0,
			string::f("WARM and FUZZ clip unevenly, HARD and FOLD evenly (the octave at %.0f, %.0f, %.0f, %.0f dB)", second[WARM], second[HARD], second[FUZZ], second[FOLD]));
		for (int b = 0; b < BANDS; b++)
			set(Brecan::CIRCUIT_PARAM + b, 0.f);

		// A band's level and solo.
		fresh();
		set(Brecan::SOLO_PARAM + 0, 1.f);
		play(NOTE, 5.0, 24000, 12000);
		check(dB(sizeAt(left, NOTE) / 5.0) < -40.0 && m->lights[Brecan::SOLO_LIGHT + 0].getBrightness() == 1.f, string::f("LOW alone: a note in the middle band is gone (%.1f dB)", dB(sizeAt(left, NOTE) / 5.0)));
		set(Brecan::SOLO_PARAM + 0, 0.f);
		set(Brecan::LEVEL_PARAM + 1, 0.f);
		play(NOTE, 5.0, 24000, 12000);
		check(dB(sizeAt(left, NOTE) / 5.0) < -40.0, "the MID band's LEVEL at nothing takes it out as well");
		set(Brecan::LEVEL_PARAM + 1, 0.75f);
		set(Brecan::SPLIT_HIGH_PARAM, 0.f); // 800 Hz
		set(Brecan::SPLIT_LOW_PARAM, 1.f);  // and 800 Hz: the note is in the low band now
		set(Brecan::SOLO_PARAM + 0, 1.f);
		play(NOTE, 5.0, 24000, 12000);
		check(dB(sizeAt(left, NOTE) / 5.0) > -3.0, string::f("with SPLIT LOW at the top the note is in the low band (%.1f dB)", dB(sizeAt(left, NOTE) / 5.0)));

		// The supply.
		fresh();
		set(Brecan::DRIVE_PARAM, 0.5f);
		play(NOTE, 5.0, 24000, 12000);
		double whole = most(left);
		check(m->supplyShown == 1.f, "the supply is whole to begin with");
		set(Brecan::STARVE_PARAM, 1.f);
		play(NOTE, 5.0, 24000, 12000);
		check(m->supplyShown < 0.3f && most(left) < 0.6 * whole, string::f("STARVE at full: a quarter of it is left, and the sound is smaller (%.2f; %.2f V against %.2f V)", m->supplyShown, most(left), whole));
		set(Brecan::STARVE_PARAM, 0.f);
		plug(Brecan::STARVE_INPUT, 10.f);
		play(NOTE, 5.0, 24000, 12000);
		check(m->supplyShown < 0.3f, "10 V at the STARVE jack does the same");
		unplug(Brecan::STARVE_INPUT);
		set(Brecan::SAG_PARAM, 1.f);
		play(NOTE, 5.0, 24000, 12000);
		check(m->supplyShown < 0.85f && m->supplyShown > 0.3f, string::f("SAG: a loud note pulls the supply down (to %.2f)", m->supplyShown));
		play(NOTE, 0.0, 96000);
		check(m->supplyShown > 0.97f, "and it comes back in the quiet");

		// The loop.
		fresh();
		set(Brecan::DRIVE_PARAM, 0.5f);
		set(Brecan::FEEDBACK_PARAM, 0.8f);
		play(NOTE, 0.0, 96000, 48000);
		check(most(left) > 1.f && std::fabs(cents(pitch(left), 130.8128)) < 5.0, string::f("FEEDBACK up and nothing coming in: the loop sounds C3 (%.1f cents out, %.1f V)", cents(pitch(left), 130.8128), most(left)));
		check(m->loopShown && Brecan::noteName(m->loopHzShown) == "C3", "and the panel says so (" + Brecan::noteName(m->loopHzShown) + ")");
		plug(Brecan::VOCT_INPUT, 1.f);
		play(NOTE, 0.0, 96000, 48000);
		check(std::fabs(cents(pitch(left), 261.6256)) < 5.0, string::f("1 V at V/OCT: an octave up (%.1f cents out)", cents(pitch(left), 261.6256)));
		unplug(Brecan::VOCT_INPUT);
		set(Brecan::TUNE_PARAM, 0.f);
		play(NOTE, 0.0, 96000, 48000);
		check(std::fabs(cents(pitch(left), 261.6256)) < 5.0, string::f("TUNE in the middle is C4 (%.1f cents out)", cents(pitch(left), 261.6256)));
		set(Brecan::INVERT_PARAM, 1.f);
		play(NOTE, 0.0, 96000, 48000);
		check(std::fabs(cents(pitch(left), 130.8128)) < 10.0 && m->lights[Brecan::INVERT_LIGHT].getBrightness() == 1.f, string::f("INVERT: an octave lower (%.1f cents out)", cents(pitch(left), 130.8128)));
		check(Brecan::noteName(m->loopHzShown) == "C3", "and the panel names the lower note");
		set(Brecan::INVERT_PARAM, 0.f);
		set(Brecan::FEEDBACK_PARAM, 0.f);
		play(NOTE, 0.0, 48000, 43200);
		check(most(left) < 1e-3f && !m->loopShown, "FEEDBACK back at nothing: silence");
		plug(Brecan::FEEDBACK_INPUT, 8.f);
		play(NOTE, 0.0, 96000, 48000);
		check(most(left) > 1.f, "8 V at the FEEDBACK jack starts it again");
		unplug(Brecan::FEEDBACK_INPUT);

		// The follower.
		fresh();
		play(NOTE, 5.0, 9600);
		float env = m->outputs[Brecan::ENV_OUTPUT].getVoltage();
		check(env > 6.f && env <= 10.f && m->lights[Brecan::ENV_LIGHT].getBrightness() > 0.5f, string::f("ENV OUT rises with a note (%.2f V)", env));
		play(NOTE, 0.0, 96000);
		check(m->outputs[Brecan::ENV_OUTPUT].getVoltage() < 0.05f, "and falls after it");
		plug(Brecan::SIDECHAIN_INPUT, 0.f);
		play(NOTE, 5.0, 9600);
		check(m->outputs[Brecan::ENV_OUTPUT].getVoltage() < 0.05f, "with a cable at SIDECHAIN it does not hear the input");
		m->inputs[Brecan::SIDECHAIN_INPUT].setVoltage(5.f);
		set(Brecan::ENV_PARAM, 1.f);
		play(NOTE, 5.0, 24000, 12000);
		check(m->outputs[Brecan::ENV_OUTPUT].getVoltage() > 9.9f && third() > -30.0, string::f("5 V there, and ENV to the right: the sidechain drives it (third harmonic %.1f dB)", third()));
		unplug(Brecan::SIDECHAIN_INPUT);

		// Mix and output.
		fresh();
		set(Brecan::DRIVE_PARAM, 0.7f);
		set(Brecan::MIX_PARAM, 0.f);
		play(NOTE, 5.0, 24000, 12000);
		check(third() < -70.0, "MIX at nothing: the sound as it came in");
		plug(Brecan::MIX_INPUT, 10.f);
		play(NOTE, 5.0, 24000, 12000);
		check(third() > -30.0, "10 V at the MIX jack: all of the driven sound");
		unplug(Brecan::MIX_INPUT);
		set(Brecan::MIX_PARAM, 1.f);
		set(Brecan::DRIVE_PARAM, 0.f);
		set(Brecan::OUTPUT_PARAM, 0.f);
		play(NOTE, 5.0, 4800, 2400);
		check(most(left) == 0.f, "OUTPUT at nothing is silence");
		set(Brecan::OUTPUT_PARAM, 1.f);
		set(Brecan::INPUT_PARAM, 1.f);
		play(NOTE, 5.0, 4800);
		check(most(left) <= CEILING && most(left) > 11.f, string::f("INPUT and OUTPUT at the top: held at the ceiling (%.2f V)", most(left)));

		// Two inputs: each side its own.
		fresh();
		plug(Brecan::RIGHT_INPUT, 0.f);
		play(NOTE, 5.0, 12000, 6000);
		check(most(left) > 4.f && most(right) < 1e-4f, "with both inputs used the two sides are kept apart");
		unplug(Brecan::RIGHT_INPUT);

		// The menu's oversampling, and saving it.
		fresh();
		set(Brecan::DRIVE_PARAM, 0.8f);
		for (int by = 2; by <= 8; by *= 2) {
			m->oversample = by;
			play(NOTE, 5.0, 24000, 12000);
			check(finite(left) && std::fabs(dB(sizeAt(left, NOTE) / sizeAt(kept[WARM], NOTE))) < 6.0 && third() > -30.0, string::f("oversampling %d times: it sounds as it should", by));
		}
		json_t* saved = m->dataToJson();
		m->onReset();
		check(m->oversample == 4, "initialised, the oversampling is 4 times");
		m->dataFromJson(saved);
		json_decref(saved);
		check(m->oversample == 8, "saved and loaded, it is what it was");

		// Everything at once, at another sample rate.
		fresh();
		args.sampleRate = 96000.f;
		args.sampleTime = 1.f / 96000.f;
		for (int i = 0; i < Brecan::PARAMS_LEN; i++)
			m->params[i].setValue(m->paramQuantities[i]->getMaxValue());
		for (int b = 0; b < BANDS; b++) {
			set(Brecan::CIRCUIT_PARAM + b, (float) (b + 1));
			set(Brecan::SOLO_PARAM + b, 0.f);
		}
		plug(Brecan::RIGHT_INPUT, -3.f);
		plug(Brecan::SIDECHAIN_INPUT, 7.f);
		play(97.0, 10.0, 48000);
		check(finite(left) && finite(right) && most(left) <= CEILING && most(right) <= CEILING, "everything at full at 96 kHz: what comes out is sound and inside the ceiling");
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;

		// Put everything back as it was found.
		fresh();
		set(Brecan::DRIVE_PARAM, m->paramQuantities[Brecan::DRIVE_PARAM]->getDefaultValue());
		m->process(args);
		m->onReset();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelBrecan = createModel<Brecan, BrecanWidget>("Brecan");
