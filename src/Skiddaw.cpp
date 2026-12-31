// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Skiddaw: a frame of sixty-one musical stones. Each note is a stone of its
// own, struck by a mallet and left to ring; a hand can be laid on the frame
// and a note can be rolled. The stones themselves are in skiddaw/Stones.
#include "plugin.hpp"
#include "skiddaw/Stones.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

const char* const NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

// The name of a stone by its place on the frame: the lowest is C3.
std::string stoneName(int index) {
	return std::string(NOTE_NAMES[((index % 12) + 12) % 12]) + std::to_string(3 + index / 12);
}

// What the screen shows, copied from the module so that the screen never reads it while it moves.
struct Shown {
	float level[skiddaw::NUM_STONES] = {};
	float length[skiddaw::NUM_STONES] = {};
	bool dull[skiddaw::NUM_STONES] = {};
	int last = -1;
	int ringing = 0;
	int rock = 0;
	int set = 0;
	float lastHz = 0.f;
};

} // namespace

struct Skiddaw : Module {
	enum ParamId {
		TUNE_PARAM, FOUND_PARAM, ROCK_PARAM, CHIP_PARAM, RING_PARAM, REST_PARAM, WIDTH_PARAM, LEVEL_PARAM,
		HARD_PARAM, WHERE_PARAM, EDGE_PARAM, ROLL_PARAM, DAMP_PARAM,
		PARAMS_LEN
	};
	enum InputId { VOCT_INPUT, GATE_INPUT, VEL_INPUT, ROLL_INPUT, DAMP_INPUT, HARD_INPUT, WHERE_INPUT, CHIP_INPUT, RING_INPUT, INPUTS_LEN };
	enum OutputId { LEFT_OUTPUT, RIGHT_OUTPUT, ENV_OUTPUT, DULL_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	skiddaw::Frame frame;
	skiddaw::Roll roll;
	skiddaw::Heard heard;
	float rate = 0.f;
	int set = 0;       // which of the eight sets (menu)
	float fine = 0.f;  // semitones (menu)
	bool gateWas[16] = {};
	int held[16];      // the stone each mallet last struck
	bool gatePlugged = false;
	bool rollWas = false, handWas = false;
	int rolled = -1;
	uint32_t strokes = 0; // every stroke made, counted
	dsp::PulseGenerator dullPulse;
	int shownDivider = 0;
	Shown shown;

	Skiddaw() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(TUNE_PARAM, -2.f, 2.f, 0.f, "Tune: the size of the stones", " octaves");
		configParam(FOUND_PARAM, 0.f, 1.f, 1.f / 3.f, "Found: sawn and chosen, to as the fell left them", "%", 0.f, 100.f);
		configSwitch(ROCK_PARAM, 0.f, 3.f, 0.f, "Rock", {"Hornfels", "Limestone", "Granite", "Slate"});
		getParamQuantity(ROCK_PARAM)->snapEnabled = true;
		configParam(CHIP_PARAM, 0.f, 1.f, 0.5f, "Chip: tuned from the middle (sweet), to from the ends (clangorous)", "%", 0.f, 100.f);
		configParam(RING_PARAM, 0.f, 1.f, std::log(10.f) / std::log(30.f), "Ring", " times the rock's", 30.f, 0.1f);
		configParam(REST_PARAM, 0.f, 1.f, 0.f, "Rest: on ropes, to flat on a bench", "%", 0.f, 100.f);
		configParam(WIDTH_PARAM, 0.f, 1.f, 0.8f, "Width", "%", 0.f, 100.f);
		configParam(LEVEL_PARAM, 0.f, 1.f, 0.7f, "Level", "%", 0.f, 100.f);
		configParam(HARD_PARAM, 0.f, 1.f, 0.5f, "Hard: felt, to wood, to steel", "%", 0.f, 100.f);
		configParam(WHERE_PARAM, 0.f, 1.f, 0.2f, "Where: the middle of the stone, to its end", "%", 0.f, 100.f);
		configParam(EDGE_PARAM, 0.f, 1.f, 0.15f, "Edge: on the middle line, to the stone's edge", "%", 0.f, 100.f);
		configParam(ROLL_PARAM, 6.f, 24.f, 12.f, "Roll", " strokes a second");
		configSwitch(DAMP_PARAM, 0.f, 1.f, 0.f, "When a gate falls", {"The stone rings on", "The stone is damped"});
		configInput(VOCT_INPUT, "1 V/oct: which stone. 0 V is C4. Polyphonic");
		configInput(GATE_INPUT, "Gate: a stroke at each rise. Polyphonic");
		configInput(VEL_INPUT, "Velocity, 0 to 10 V. Polyphonic. Unplugged, 7 V");
		configInput(ROLL_INPUT, "Roll (gate): the stone at V/OCT is rolled while high");
		configInput(DAMP_INPUT, "Damp (gate): a hand on the whole frame while high");
		configInput(HARD_INPUT, "Hard CV: 10 V is the whole knob");
		configInput(WHERE_INPUT, "Where CV: 10 V is the whole knob");
		configInput(CHIP_INPUT, "Chip CV: 10 V is the whole knob");
		configInput(RING_INPUT, "Ring CV: 10 V is the whole knob");
		configOutput(LEFT_OUTPUT, "Left (both sides, with no cable at Right)");
		configOutput(RIGHT_OUTPUT, "Right");
		configOutput(ENV_OUTPUT, "How loud the frame is, 0 to 10 V");
		configOutput(DULL_OUTPUT, "Trigger when a dull stone is struck");
		for (int& h : held)
			h = -1;
	}

	void onReset() override {
		set = 0;
		fine = 0.f;
		stillAll();
	}

	// Everything stops, and the jacks are read afresh.
	void stillAll() {
		frame.reset();
		roll.reset();
		heard = skiddaw::Heard();
		for (int c = 0; c < 16; c++) {
			gateWas[c] = false;
			held[c] = -1;
		}
		gatePlugged = false;
		rollWas = handWas = false;
		rolled = -1;
		dullPulse.reset();
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		frame.setRate(rate);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "set", json_integer(set));
		json_object_set_new(rootJ, "fine", json_real(fine));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		json_t* j = json_object_get(rootJ, "set");
		set = j && json_is_integer(j) ? clamp((int) json_integer_value(j), 0, skiddaw::NUM_SETS - 1) : 0;
		j = json_object_get(rootJ, "fine");
		fine = j && json_is_number(j) ? clamp((float) json_number_value(j), -1.f, 1.f) : 0.f;
	}

	float knob(int param, int input) { return clamp(params[param].getValue() + inputs[input].getVoltage() * 0.1f, 0.f, 1.f); }

	skiddaw::Knobs knobsNow() {
		skiddaw::Knobs k;
		k.tune = params[TUNE_PARAM].getValue() + fine / 12.f;
		k.found = params[FOUND_PARAM].getValue();
		k.rock = clamp((int) std::floor(params[ROCK_PARAM].getValue() + 0.5f), 0, skiddaw::NUM_ROCKS - 1);
		k.set = set;
		k.chip = knob(CHIP_PARAM, CHIP_INPUT);
		k.ring = knob(RING_PARAM, RING_INPUT);
		k.rest = params[REST_PARAM].getValue();
		k.hard = knob(HARD_PARAM, HARD_INPUT);
		k.where = knob(WHERE_PARAM, WHERE_INPUT);
		k.edge = params[EDGE_PARAM].getValue();
		k.width = params[WIDTH_PARAM].getValue();
		k.level = params[LEVEL_PARAM].getValue();
		k.dampOnFall = params[DAMP_PARAM].getValue() > 0.5f;
		return k;
	}

	void strike(int stone, float vel) {
		frame.strike(stone, vel);
		strokes++;
	}

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			frame.setRate(rate);
		}
		const skiddaw::Knobs k = knobsNow();
		const bool velPlugged = inputs[VEL_INPUT].isConnected();

		// The mallets: one to each channel of V/OCT or GATE, whichever has more.
		if (inputs[GATE_INPUT].isConnected()) {
			const int mallets = clamp(std::max(inputs[GATE_INPUT].getChannels(), inputs[VOCT_INPUT].getChannels()), 1, 16);
			for (int c = 0; c < 16; c++) {
				if (c >= mallets) {
					gateWas[c] = false;
					continue;
				}
				const bool now = high(gateWas[c], inputs[GATE_INPUT].getPolyVoltage(c));
				// a gate that is already high when its cable goes in is not a stroke
				if (now && !gateWas[c] && gatePlugged) {
					held[c] = skiddaw::stoneOf(clamp(inputs[VOCT_INPUT].getPolyVoltage(c), -10.f, 10.f));
					strike(held[c], velPlugged ? clamp(inputs[VEL_INPUT].getPolyVoltage(c) * 0.1f, 0.f, 1.f) : 0.7f);
				}
				else if (!now && gateWas[c])
					frame.release(held[c]);
				gateWas[c] = now;
			}
			gatePlugged = true;
		}
		else if (gatePlugged) {
			gatePlugged = false;
			for (int c = 0; c < 16; c++) {
				if (gateWas[c])
					frame.release(held[c]);
				gateWas[c] = false;
			}
		}

		// The roll: two mallets on the stone at V/OCT while ROLL is high.
		const bool rolling = inputs[ROLL_INPUT].isConnected() && high(rollWas, inputs[ROLL_INPUT].getVoltage());
		float vel = 0.f;
		const float asked = velPlugged ? clamp(inputs[VEL_INPUT].getVoltage() * 0.1f, 0.f, 1.f) : 0.7f;
		if (roll.process(rolling, params[ROLL_PARAM].getValue(), asked, args.sampleTime, vel)) {
			const int stone = skiddaw::stoneOf(clamp(inputs[VOCT_INPUT].getVoltage(), -10.f, 10.f));
			if (stone != rolled && rolled >= 0)
				frame.release(rolled);
			rolled = stone;
			strike(stone, vel);
		}
		if (!rolling && rollWas && rolled >= 0) {
			frame.release(rolled);
			rolled = -1;
		}
		rollWas = rolling;

		handWas = inputs[DAMP_INPUT].isConnected() && high(handWas, inputs[DAMP_INPUT].getVoltage());
		frame.process(k, handWas, heard);
		if (frame.tookDull())
			dullPulse.trigger(1e-3f);

		if (outputs[RIGHT_OUTPUT].isConnected()) {
			outputs[LEFT_OUTPUT].setVoltage(heard.l);
			outputs[RIGHT_OUTPUT].setVoltage(heard.r);
		}
		else
			outputs[LEFT_OUTPUT].setVoltage(0.5f * (heard.l + heard.r));
		outputs[ENV_OUTPUT].setVoltage(heard.env);
		outputs[DULL_OUTPUT].setVoltage(dullPulse.process(args.sampleTime) ? 10.f : 0.f);

		if (++shownDivider >= 256) {
			shownDivider = 0;
			for (int i = 0; i < skiddaw::NUM_STONES; i++) {
				shown.level[i] = frame.level(i);
				shown.length[i] = frame.stone(i).length;
				shown.dull[i] = frame.stone(i).dull;
			}
			shown.last = frame.last;
			shown.ringing = frame.ringing();
			shown.rock = k.rock;
			shown.set = k.set;
			shown.lastHz = frame.last >= 0 ? frame.stone(frame.last).hz : 0.f;
		}
	}
};

namespace {

// Where things sit, in pixels (the panel is 420 by 380, 28 HP). The screen
// under the title; eight columns under it. A row of the frame's knobs, a row
// of the stroke's with CHIP's and RING's jacks under their knobs, a row of
// jacks, and the bottom row.
inline float cx(int i) { return 35.f + 50.f * (float) i; }
const float R1 = 162.f, R2 = 214.f, R3 = 266.f, R4 = 332.f;
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 392.f, SCREEN_H = 86.f;

struct SkiddawScreen : TransparentWidget {
	Skiddaw* module = NULL;

	// With no module: the first set as it comes, with a chord ringing.
	static const Shown& sample() {
		static Shown s;
		static bool made = false;
		if (!made) {
			made = true;
			skiddaw::Knobs k;
			k.found = 0.6f;
			for (int i = 0; i < skiddaw::NUM_STONES; i++) {
				const skiddaw::Stone st = skiddaw::makeStone(i, k);
				s.length[i] = st.length;
				s.dull[i] = st.dull;
			}
			s.level[9] = 0.12f;
			s.level[21] = 0.5f;
			s.level[24] = 0.3f;
			s.level[28] = 0.9f;
			s.last = 28;
			s.ringing = 4;
			s.lastHz = skiddaw::makeStone(28, k).hz;
		}
		return s;
	}

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const Shown s = module ? module->shown : sample();
		const float w = box.size.x, h = box.size.y;
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor rule = nvgRGB(0x3a, 0x38, 0x32);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);

		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.f, 0.f, w, h, 2.5f);
		nvgFillColor(vg, nvgRGB(0x05, 0x05, 0x05));
		nvgFill(vg);
		nvgScissor(vg, 0.f, 0.f, w, h);

		// The frame from the player's side: the naturals below, the sharps
		// above, each stone to its length, the long ones at the left.
		const float slot = (w - 16.f) / 36.f;
		const float longest = s.length[0] > 0.f ? s.length[0] : 1.f;
		int natural = 0;
		for (int i = 0; i < skiddaw::NUM_STONES; i++) {
			const bool sharp = skiddaw::isSharp(i);
			const float x = sharp ? 8.f + slot * (float) natural : 8.f + slot * ((float) natural + 0.5f);
			if (!sharp)
				natural++;
			const float tall = std::max(4.f, 28.f * s.length[i] / longest);
			const float mid = sharp ? 19.f : 50.f;
			const float lit = clamp(std::pow(clamp(s.level[i], 0.f, 1.f), 0.35f), 0.f, 1.f);
			nvgBeginPath(vg);
			nvgRect(vg, x - 3.f, mid - tall / 2.f, 6.f, tall);
			if (s.dull[i]) {
				// a dull stone is drawn hollow
				nvgStrokeColor(vg, nvgLerpRGBA(rule, bone, lit));
				nvgStrokeWidth(vg, 0.8f);
				nvgStroke(vg);
			}
			else {
				nvgFillColor(vg, nvgLerpRGBA(nvgRGB(0x24, 0x23, 0x20), bone, lit));
				nvgFill(vg);
			}
			if (i == s.last) {
				nvgBeginPath(vg);
				nvgRect(vg, x - 3.f, mid + tall / 2.f + 1.5f, 6.f, 1.f);
				nvgFillColor(vg, blood);
				nvgFill(vg);
			}
		}

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 4.8f);
			nvgTextLetterSpacing(vg, 0.6f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, ash);
			const float end = nvgText(vg, 8.f, 79.f, string::f("%s  SET %d", skiddaw::rockKind(s.rock).name, s.set + 1).c_str(), NULL);
			if (s.last >= 0) {
				nvgFillColor(vg, s.level[s.last] > 0.f ? bone : ash);
				nvgText(vg, end + 14.f, 79.f, string::f("%s  %.1f HZ  %.0f CM%s", stoneName(s.last).c_str(), s.lastHz, 100.f * s.length[s.last],
					s.dull[s.last] ? "  DULL" : "").c_str(), NULL);
			}
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, s.ringing > 0 ? bone : ash);
			nvgText(vg, w - 8.f, 79.f, s.ringing > 0 ? string::f("%d RINGING", s.ringing).c_str() : "STILL", NULL);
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

struct SkiddawLabels : TransparentWidget {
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
				const float w = 40.f, h = w * ih / iw;
				const float x = cx(3) - 2.f - w / 2.f, y = R4 - 4.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "SKIDDAW", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "MUSICAL STONES", NULL);

		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		struct Label { int col; float y; const char* text; };
		static const Label knobs[] = {
			{0, R1, "TUNE"}, {1, R1, "FOUND"}, {2, R1, "ROCK"}, {3, R1, "CHIP"}, {4, R1, "RING"}, {5, R1, "REST"}, {6, R1, "WIDTH"}, {7, R1, "LEVEL"},
			{0, R2, "HARD"}, {1, R2, "WHERE"}, {2, R2, "EDGE"}, {5, R2, "ROLL"}, {6, R2, "GATES"},
		};
		nvgFillColor(vg, bone);
		for (const Label& l : knobs)
			nvgText(vg, cx(l.col) + 0.75f, l.y - 18.f, l.text, NULL);
		static const Label jacks[] = {{5, R3, "ROLL"}, {6, R3, "DAMP"}, {0, R4, "V/OCT"}, {1, R4, "GATE"}, {2, R4, "VEL"}};
		for (const Label& l : jacks)
			nvgText(vg, cx(l.col) + 0.75f, l.y - 17.f, l.text, NULL);
		// the CV jacks, each under the knob it moves
		nvgFillColor(vg, ash);
		static const Label cvs[] = {{0, R3, "HARD"}, {1, R3, "WHERE"}, {3, R2, "CHIP"}, {4, R2, "RING"}};
		for (const Label& l : cvs)
			nvgText(vg, cx(l.col) + 0.75f, l.y - 17.f, l.text, NULL);

		// what the switch's places are
		nvgFontSize(vg, 4.8f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, cx(6) + 10.f, R2 - 5.f, "DAMP", NULL);
		nvgText(vg, cx(6) + 10.f, R2 + 5.f, "RING", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const outs[4] = {"LEFT", "RIGHT", "ENV", "DULL"};
		for (int i = 0; i < 4; i++)
			nvgText(vg, cx(4 + i) + 0.6f, R4 - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

// Fine tune, in the menu: a semitone either way.
struct FineQuantity : Quantity {
	Skiddaw* module;
	explicit FineQuantity(Skiddaw* m) : module(m) {}
	void setValue(float value) override { module->fine = clamp(value, -1.f, 1.f); }
	float getValue() override { return module->fine; }
	float getMinValue() override { return -1.f; }
	float getMaxValue() override { return 1.f; }
	float getDefaultValue() override { return 0.f; }
	float getDisplayValue() override { return getValue() * 100.f; }
	void setDisplayValue(float displayValue) override { setValue(displayValue / 100.f); }
	std::string getLabel() override { return "Fine tune"; }
	std::string getUnit() override { return " cents"; }
	int getDisplayPrecision() override { return 3; }
};
struct FineSlider : ui::Slider {
	explicit FineSlider(Skiddaw* m) {
		quantity = new FineQuantity(m);
		box.size.x = 180.f;
	}
	~FineSlider() { delete quantity; }
};

} // namespace

struct SkiddawWidget : ModuleWidget {
	SkiddawWidget(Skiddaw* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Skiddaw.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		SkiddawLabels* labels = new SkiddawLabels;
		labels->box.size = box.size;
		addChild(labels);

		SkiddawScreen* screen = new SkiddawScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		struct Knob { int col; float y; int id; };
		static const Knob knobs[] = {
			{0, R1, Skiddaw::TUNE_PARAM}, {1, R1, Skiddaw::FOUND_PARAM}, {2, R1, Skiddaw::ROCK_PARAM}, {3, R1, Skiddaw::CHIP_PARAM},
			{4, R1, Skiddaw::RING_PARAM}, {5, R1, Skiddaw::REST_PARAM}, {6, R1, Skiddaw::WIDTH_PARAM}, {7, R1, Skiddaw::LEVEL_PARAM},
			{0, R2, Skiddaw::HARD_PARAM}, {1, R2, Skiddaw::WHERE_PARAM}, {2, R2, Skiddaw::EDGE_PARAM}, {5, R2, Skiddaw::ROLL_PARAM},
		};
		for (const Knob& k : knobs)
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(cx(k.col), k.y), module, k.id));
		addParam(createParamCentered<CKSS>(Vec(cx(6) - 2.f, R2), module, Skiddaw::DAMP_PARAM));

		struct Jack { int col; float y; int id; };
		static const Jack ins[] = {
			{3, R2, Skiddaw::CHIP_INPUT}, {4, R2, Skiddaw::RING_INPUT},
			{0, R3, Skiddaw::HARD_INPUT}, {1, R3, Skiddaw::WHERE_INPUT}, {5, R3, Skiddaw::ROLL_INPUT}, {6, R3, Skiddaw::DAMP_INPUT},
			{0, R4, Skiddaw::VOCT_INPUT}, {1, R4, Skiddaw::GATE_INPUT}, {2, R4, Skiddaw::VEL_INPUT},
		};
		for (const Jack& j : ins)
			addInput(createInputCentered<PJ301MPort>(Vec(cx(j.col), j.y), module, j.id));
		for (int i = 0; i < 4; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(cx(4 + i), R4), module, Skiddaw::LEFT_OUTPUT + i));
	}

	void appendContextMenu(Menu* menu) override {
		Skiddaw* m = dynamic_cast<Skiddaw*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Which set of stones", {"1", "2", "3", "4", "5", "6", "7", "8"},
			[=]() { return m->set; },
			[=](int i) { m->set = clamp(i, 0, skiddaw::NUM_SETS - 1); }));
		menu->addChild(new FineSlider(m));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Skiddaw* m = dynamic_cast<Skiddaw*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Skiddaw* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to skiddaw-selftest.log in the Rack user folder.
void SkiddawWidget::selfTest(Skiddaw* m) {
	FILE* log = std::fopen(asset::user("skiddaw-selftest.log").c_str(), "w");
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
	float RATE = 48000.f;
	Module::ProcessArgs args;
	args.sampleRate = RATE;
	args.sampleTime = 1.f / RATE;
	args.frame = 0;
	auto plug = [&](int input, float volts) {
		m->inputs[input].channels = 1;
		m->inputs[input].setVoltage(volts);
	};
	auto plugMany = [&](int input, const std::vector<float>& volts) {
		m->inputs[input].channels = (uint8_t) volts.size();
		for (size_t c = 0; c < volts.size(); c++)
			m->inputs[input].setVoltage(volts[c], (int) c);
	};
	auto unplug = [&](int input) {
		for (int c = 0; c < 16; c++)
			m->inputs[input].setVoltage(0.f, c);
		m->inputs[input].channels = 0;
	};
	auto set = [&](int param, float value) { m->params[param].setValue(value); };
	auto volts = [&](int output) { return m->outputs[output].getVoltage(); };
	auto text = [&](int param) { return m->paramQuantities[param]->getDisplayValueString(); };
	bool finite = true;
	float most = 0.f;
	std::vector<float> heard[Skiddaw::OUTPUTS_LEN];
	auto step = [&]() {
		m->process(args);
		args.frame++;
		for (int o = 0; o < Skiddaw::OUTPUTS_LEN; o++) {
			const float v = volts(o);
			finite = finite && std::isfinite(v);
			most = std::max(most, std::fabs(v));
			heard[o].push_back(v);
		}
	};
	auto run = [&](float seconds) {
		const int n = (int) std::floor(seconds * RATE + 0.5f);
		for (int i = 0; i < n; i++)
			step();
	};
	auto listen = [&]() {
		for (int o = 0; o < Skiddaw::OUTPUTS_LEN; o++)
			heard[o].clear();
	};
	auto rms = [&](int o, float from, float to) {
		const size_t a = (size_t) (from * RATE), b = std::min(heard[o].size(), (size_t) (to * RATE));
		double sum = 0.;
		for (size_t i = a; i < b; i++)
			sum += (double) heard[o][i] * heard[o][i];
		return b > a ? (float) std::sqrt(sum / (double) (b - a)) : 0.f;
	};
	// How much of a pitch is in LEFT between two times.
	auto amp = [&](double hz, float from, float to) {
		const std::vector<float>& x = heard[Skiddaw::LEFT_OUTPUT];
		const size_t a = (size_t) (from * RATE), b = std::min(x.size(), (size_t) (to * RATE));
		double re = 0., im = 0., wsum = 0.;
		for (size_t i = a; i < b; i++) {
			const double w = 0.5 - 0.5 * std::cos(2. * M_PI * ((double) (i - a) + 0.5) / (double) (b - a));
			re += w * x[i] * std::cos(2. * M_PI * hz * (double) i / RATE);
			im += w * x[i] * std::sin(2. * M_PI * hz * (double) i / RATE);
			wsum += w;
		}
		return 2. * std::sqrt(re * re + im * im) / std::max(wsum, 1e-9);
	};
	auto pitch = [&](double guess, float from, float to) {
		double best = guess, top = 0.;
		for (double hz = guess * 0.96; hz <= guess * 1.04; hz += 0.25) {
			const double a = amp(hz, from, to);
			if (a > top) {
				top = a;
				best = hz;
			}
		}
		return best;
	};
	auto cents = [](double a, double b) { return 1200. * std::log2(a / b); };
	auto rises = [&](int o) {
		int n = 0;
		for (size_t i = 1; i < heard[o].size(); i++)
			if (heard[o][i] > 5.f && heard[o][i - 1] <= 5.f)
				n++;
		return n;
	};
	// As it comes, with nothing patched.
	auto fresh = [&]() {
		for (int p = 0; p < Skiddaw::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Skiddaw::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Skiddaw::OUTPUTS_LEN; o++)
			m->outputs[o].channels = o == Skiddaw::RIGHT_OUTPUT ? 0 : 1;
		m->onReset();
		m->strokes = 0;
		listen();
	};
	// A stroke: the gate up for a hundredth of a second.
	auto note = [&](float voct) {
		plug(Skiddaw::VOCT_INPUT, voct);
		plug(Skiddaw::GATE_INPUT, 0.f);
		step();
		plug(Skiddaw::GATE_INPUT, 10.f);
		run(0.01f);
		plug(Skiddaw::GATE_INPUT, 0.f);
	};

	fresh();
	run(0.5f);
	check(finite && most == 0.f, "as it comes, with nothing patched: silent");
	check(text(Skiddaw::RING_PARAM) == "1" && text(Skiddaw::ROCK_PARAM) == "Hornfels" && text(Skiddaw::ROLL_PARAM) == "12",
		"the knobs say what they are: RING " + text(Skiddaw::RING_PARAM) + " times the rock's, ROCK " + text(Skiddaw::ROCK_PARAM) + ", ROLL " + text(Skiddaw::ROLL_PARAM));

	// one stroke
	fresh();
	set(Skiddaw::FOUND_PARAM, 0.f);
	set(Skiddaw::WHERE_PARAM, 0.f);
	note(0.f);
	run(1.f);
	const double c4 = pitch(261.626, 0.1f, 0.9f);
	check(m->frame.last == 12 && m->strokes == 1 && std::fabs(cents(c4, 261.626)) < 3., string::f("a gate with 0 V at V/OCT strikes the stone at C4 (%.2f Hz)", c4));
	check(rms(Skiddaw::LEFT_OUTPUT, 0.9f, 1.f) > 0.1f * rms(Skiddaw::LEFT_OUTPUT, 0.05f, 0.15f) && m->frame.ringing() == 1, "it rings on after its gate has fallen");
	check(volts(Skiddaw::ENV_OUTPUT) > 0.1f && volts(Skiddaw::DULL_OUTPUT) == 0.f, string::f("ENV follows it (%.2f V a second on)", volts(Skiddaw::ENV_OUTPUT)));
	const std::vector<float> alone = heard[Skiddaw::LEFT_OUTPUT];
	fresh();
	set(Skiddaw::FOUND_PARAM, 0.f);
	set(Skiddaw::WHERE_PARAM, 0.f);
	m->outputs[Skiddaw::RIGHT_OUTPUT].channels = 1;
	note(0.f);
	run(1.f);
	bool mean = alone.size() == heard[Skiddaw::LEFT_OUTPUT].size();
	float apart = 0.f;
	for (size_t i = 0; mean && i < alone.size(); i++) {
		mean = std::fabs(alone[i] - 0.5f * (heard[Skiddaw::LEFT_OUTPUT][i] + heard[Skiddaw::RIGHT_OUTPUT][i])) < 1e-4f;
		apart = std::max(apart, std::fabs(heard[Skiddaw::LEFT_OUTPUT][i] - heard[Skiddaw::RIGHT_OUTPUT][i]));
	}
	check(mean && apart > 0.05f, "with a cable at RIGHT the two sides differ; with none, LEFT is the two together");

	// the gate's fall, and the switch
	fresh();
	set(Skiddaw::DAMP_PARAM, 1.f);
	note(0.f);
	run(0.5f);
	check(rms(Skiddaw::LEFT_OUTPUT, 0.4f, 0.5f) < 0.001f * rms(Skiddaw::LEFT_OUTPUT, 0.f, 0.01f) && m->frame.ringing() == 0, "GATES at DAMP: the stone is stopped when its gate falls");

	// mallets
	fresh();
	plugMany(Skiddaw::VOCT_INPUT, {-1.f, 0.f, 4.f / 12.f, 7.f / 12.f});
	plugMany(Skiddaw::GATE_INPUT, {0.f, 0.f, 0.f, 0.f});
	step();
	plugMany(Skiddaw::GATE_INPUT, {10.f, 10.f, 10.f, 10.f});
	run(0.05f);
	check(m->strokes == 4 && m->frame.ringing() == 4 && m->frame.level(0) > 0.f && m->frame.level(12) > 0.f && m->frame.level(16) > 0.f && m->frame.level(19) > 0.f,
		"four channels at V/OCT and GATE: four mallets, four stones");
	fresh();
	plugMany(Skiddaw::VOCT_INPUT, {0.f, 4.f / 12.f, 7.f / 12.f});
	plug(Skiddaw::GATE_INPUT, 0.f);
	step();
	plug(Skiddaw::GATE_INPUT, 10.f);
	run(0.05f);
	check(m->strokes == 3 && m->frame.ringing() == 3, "three channels at V/OCT and one gate: the one gate strikes all three");
	fresh();
	plug(Skiddaw::VOCT_INPUT, 0.f);
	plugMany(Skiddaw::GATE_INPUT, {0.f, 0.f});
	step();
	plugMany(Skiddaw::GATE_INPUT, {10.f, 0.f});
	run(0.01f);
	plugMany(Skiddaw::GATE_INPUT, {10.f, 10.f});
	run(0.01f);
	check(m->strokes == 2 && m->frame.ringing() == 1, "one channel at V/OCT and two gates: each gate strikes that stone");
	fresh();
	plug(Skiddaw::VOCT_INPUT, 0.f);
	plug(Skiddaw::GATE_INPUT, 10.f);
	run(0.05f);
	const uint32_t none = m->strokes;
	plug(Skiddaw::GATE_INPUT, 0.f);
	run(0.01f);
	plug(Skiddaw::GATE_INPUT, 10.f);
	run(0.01f);
	check(none == 0 && m->strokes == 1, "a gate already high when its cable goes in is not a stroke; its next rise is");
	fresh();
	note(-3.f);
	const int low = m->frame.last;
	note(6.f);
	check(low == 0 && m->frame.last == 60, "a note under the frame or over it is played on the nearest stone of its name");

	// velocity
	float loud[3];
	const float vels[3] = {2.f, 7.f, 10.f};
	for (int v = 0; v < 3; v++) {
		fresh();
		plug(Skiddaw::VEL_INPUT, vels[v]);
		note(0.f);
		run(0.3f);
		loud[v] = rms(Skiddaw::LEFT_OUTPUT, 0.02f, 0.3f);
	}
	fresh();
	note(0.f);
	run(0.3f);
	const float unplugged = rms(Skiddaw::LEFT_OUTPUT, 0.02f, 0.3f);
	check(loud[0] < 0.3f * loud[1] && loud[1] < loud[2] && std::fabs(unplugged - loud[1]) < 1e-4f,
		string::f("VEL: %.2f, %.2f and %.2f V rms at 2, 7 and 10 V; with no cable, as at 7 V", loud[0], loud[1], loud[2]));

	// the hand
	fresh();
	note(0.f);
	note(0.5f);
	run(0.1f);
	plug(Skiddaw::DAMP_INPUT, 10.f);
	run(0.4f);
	check(m->frame.ringing() == 0 && std::fabs(volts(Skiddaw::LEFT_OUTPUT)) < 1e-3f, "DAMP's jack high: a hand on the frame, and nothing rings");
	listen();
	note(0.f);
	run(0.3f);
	check(rms(Skiddaw::LEFT_OUTPUT, 0.f, 0.02f) > 0.02f && rms(Skiddaw::LEFT_OUTPUT, 0.25f, 0.3f) < 1e-3f, "a stroke under the hand is a dead knock");

	// the roll
	fresh();
	plug(Skiddaw::VOCT_INPUT, 0.f);
	plug(Skiddaw::ROLL_INPUT, 10.f);
	run(2.f);
	const uint32_t rolled = m->strokes;
	plug(Skiddaw::ROLL_INPUT, 0.f);
	run(0.5f);
	check(rolled >= 25 && rolled <= 27 && m->strokes == rolled && m->frame.last == 12, string::f("ROLL high for two seconds at 12 a second, VEL at 7 V: %u strokes on the stone at V/OCT, and none after", rolled));
	fresh();
	set(Skiddaw::ROLL_PARAM, 24.f);
	plug(Skiddaw::VEL_INPUT, 10.f);
	plug(Skiddaw::VOCT_INPUT, 0.f);
	plug(Skiddaw::ROLL_INPUT, 10.f);
	run(1.f);
	check(m->strokes >= 28 && m->strokes <= 30, string::f("at 24 a second and 10 V: %u strokes in a second", m->strokes));

	// the voltages
	fresh();
	plug(Skiddaw::HARD_INPUT, 5.f);
	plug(Skiddaw::WHERE_INPUT, -10.f);
	plug(Skiddaw::CHIP_INPUT, -5.f);
	plug(Skiddaw::RING_INPUT, 10.f);
	const skiddaw::Knobs k = m->knobsNow();
	check(k.hard == 1.f && k.where == 0.f && k.chip == 0.f && k.ring == 1.f, "HARD, WHERE, CHIP and RING each take a voltage: 10 V is the whole knob");
	fresh();
	set(Skiddaw::FOUND_PARAM, 0.f);
	set(Skiddaw::WHERE_PARAM, 1.f);
	set(Skiddaw::EDGE_PARAM, 0.f);
	plug(Skiddaw::CHIP_INPUT, -5.f);
	plug(Skiddaw::HARD_INPUT, 5.f);
	note(0.f);
	run(0.3f);
	const double second = pitch(4. * 261.626, 0.02f, 0.25f);
	check(std::fabs(cents(second, 4. * 261.626)) < 5., string::f("CHIP fully left by its jack: the second mode two octaves over the note (%.1f Hz)", second));

	// TUNE, the fine tune and the set
	fresh();
	set(Skiddaw::FOUND_PARAM, 0.f);
	set(Skiddaw::WHERE_PARAM, 0.f);
	set(Skiddaw::TUNE_PARAM, -1.f);
	m->fine = 1.f;
	note(0.f);
	run(1.f);
	const double tuned = pitch(130.813 * std::exp2(1. / 12.), 0.1f, 0.9f);
	check(std::fabs(cents(tuned, 130.813 * std::exp2(1. / 12.))) < 3., string::f("TUNE an octave down and the fine tune a semitone up: C4's stone at %.2f Hz", tuned));
	fresh();
	set(Skiddaw::FOUND_PARAM, 1.f);
	run(0.01f);
	const float first = m->frame.stone(5).cents;
	m->set = 3;
	run(0.01f);
	check(first != m->frame.stone(5).cents && m->shown.set == 3, "the menu's set changes the stones");

	// DULL
	fresh();
	set(Skiddaw::FOUND_PARAM, 1.f);
	set(Skiddaw::RING_PARAM, 0.f);
	listen();
	int dull = 0;
	for (int i = 0; i < skiddaw::NUM_STONES; i++) {
		note(-1.f + (float) i / 12.f);
		run(0.01f);
		dull += m->frame.stone(i).dull;
	}
	int longest = 0, len = 0;
	for (float v : heard[Skiddaw::DULL_OUTPUT]) {
		len = v > 5.f ? len + 1 : 0;
		longest = std::max(longest, len);
	}
	check(dull == 15 && rises(Skiddaw::DULL_OUTPUT) == 15 && longest == 48, string::f("FOUND at the top, every stone struck once: DULL fires %d times for %d dull stones, each trigger 1 ms", rises(Skiddaw::DULL_OUTPUT), dull));
	fresh();
	listen();
	for (int i = 0; i < skiddaw::NUM_STONES; i++) {
		note(-1.f + (float) i / 12.f);
		run(0.005f);
	}
	check(rises(Skiddaw::DULL_OUTPUT) == 0, "as it comes no stone is dull");

	// the patch keeps the menu's choices
	fresh();
	m->set = 5;
	m->fine = -0.5f;
	json_t* saved = m->dataToJson();
	m->onReset();
	const bool back = m->set == 0 && m->fine == 0.f;
	m->dataFromJson(saved);
	json_decref(saved);
	const bool kept = m->set == 5 && m->fine == -0.5f;
	json_t* old = json_object();
	m->dataFromJson(old);
	json_decref(old);
	check(back && kept && m->set == 0 && m->fine == 0.f, "the patch keeps the set and the fine tune; a reset, or a patch without them, is the first set in tune");

	// another rate
	RATE = 96000.f;
	args.sampleRate = RATE;
	args.sampleTime = 1.f / RATE;
	fresh();
	set(Skiddaw::FOUND_PARAM, 0.f);
	set(Skiddaw::WHERE_PARAM, 0.f);
	note(0.f);
	run(1.f);
	const double high96 = pitch(261.626, 0.1f, 0.9f);
	check(std::fabs(cents(high96, 261.626)) < 3., string::f("at 96 kHz the stone at C4 is still at C4 (%.2f Hz)", high96));
	RATE = 48000.f;
	args.sampleRate = RATE;
	args.sampleTime = 1.f / RATE;

	// everything at its ends
	finite = true;
	most = 0.f;
	for (int round = 0; round < 6; round++) {
		fresh();
		for (int p = 0; p < Skiddaw::PARAMS_LEN; p++)
			set(p, (round + p) % 2 ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		set(Skiddaw::LEVEL_PARAM, 1.f);
		m->set = round;
		for (int i = 0; i < Skiddaw::INPUTS_LEN; i++)
			plug(i, (round + i) % 3 == 0 ? 10.f : ((round + i) % 3 == 1 ? -10.f : 5.f));
		m->inputs[Skiddaw::GATE_INPUT].channels = 16;
		m->inputs[Skiddaw::VOCT_INPUT].channels = 16;
		for (long i = 0; i < 96000; i++) {
			for (int c = 0; c < 16; c++) {
				m->inputs[Skiddaw::GATE_INPUT].setVoltage(((i + 300 * c) / 2000) % 2 ? 10.f : 0.f, c);
				m->inputs[Skiddaw::VOCT_INPUT].setVoltage(-3.f + (float) (((i / 1500) + 5 * c) % 80) / 12.f, c);
			}
			m->inputs[Skiddaw::ROLL_INPUT].setVoltage((i / 9000) % 2 ? 10.f : 0.f);
			m->inputs[Skiddaw::DAMP_INPUT].setVoltage((i / 30000) % 3 == 2 ? 10.f : 0.f);
			step();
			if ((i & 1023) == 0)
				listen();
		}
	}
	check(finite && most <= 12.f, string::f("every knob and jack at its ends, sixteen mallets: every output a number, none over 12 V (%.1f V)", most));

	// leave it as it came
	fresh();
	for (int o = 0; o < Skiddaw::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelSkiddaw = createModel<Skiddaw, SkiddawWidget>("Skiddaw");
