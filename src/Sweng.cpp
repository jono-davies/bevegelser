// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Sweng: five filters whose cutoffs are weights on a line, each tied by a
// spring to the one before. The first is led by CUTOFF, by a voltage or by
// the loudness of a sound; the rest follow late and swing past, so one move
// becomes a ripple down the row. The row is in src/sweng.
#include "plugin.hpp"
#include "sweng/Chain.hpp"

namespace {

// A gate is high from 1 V and low again at 0.1 V.
inline bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

// What the screen shows, copied from the row now and then.
struct Shown {
	float pos[sweng::FILTERS] = {-1.f, -0.67f, -0.33f, 0.f, 0.33f};
	float rest[sweng::FILTERS] = {-1.f, -0.67f, -0.33f, 0.f, 0.33f};
	float level[sweng::FILTERS] = {};
	bool notes = true;
	int set = 3;
	float span = 0.7f;
	float swing = 2.24f;
	float beats = 0.f; // beats to a swing, with a clock; 0 without
};

} // namespace

struct Sweng : Module {
	enum ParamId {
		CUTOFF_PARAM,
		SPAN_PARAM,
		RES_PARAM,
		PACE_PARAM,
		DAMP_PARAM,
		STRIKE_PARAM,
		PUSH_PARAM,
		LEVEL_PARAM,
		CV_PARAM,
		KIND_PARAM,
		REST_PARAM,
		TRACK_PARAM,
		HIT_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		IN_INPUT,
		VOCT_INPUT,
		CV_INPUT,
		SPAN_INPUT,
		RES_INPUT,
		PACE_INPUT,
		DAMP_INPUT,
		STRIKE_INPUT,
		SIDE_INPUT,
		CLOCK_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		LEFT_OUTPUT,
		RIGHT_OUTPUT,
		OUT_OUTPUT,
		POS_OUTPUT = OUT_OUTPUT + sweng::FILTERS,
		OUTPUTS_LEN = POS_OUTPUT + sweng::FILTERS
	};
	enum LightId {
		LIGHTS_LEN
	};

	sweng::Chain chain;
	sweng::Heard heard;
	float rate = 0.f;
	bool fromRest = false; // POS gives how far from rest, not where; from the menu; saved
	bool clockWas = false, strikeWas = false, hitWas = false;
	float sinceClock = 0.f, beat = 0.f;
	bool counting = false;
	int shownDivider = 0;
	Shown shown;

	Sweng() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(CUTOFF_PARAM, -4.f, 5.f, -1.f, "Cutoff: where the first filter is led", " Hz", 2.f, sweng::C4);
		configParam(SPAN_PARAM, 0.f, 1.f, 0.35f, "Span: how far apart the filters rest", "%", 0.f, 100.f);
		configParam(RES_PARAM, 0.f, 1.f, 0.5f, "Resonance", "%", 0.f, 100.f);
		configParam(PACE_PARAM, 0.f, 1.f, 0.5f, "Pace: how fast the row swings. With a clock, in beats", "%", 0.f, 100.f);
		configParam(DAMP_PARAM, 0.f, 1.f, 0.5f, "Damp: swinging on and on, to no swing at all", "%", 0.f, 100.f);
		configParam(STRIKE_PARAM, -1.f, 1.f, 0.33f, "Strike: how far a blow throws the row, down or up", " octaves", 0.f, 3.f);
		configParam(PUSH_PARAM, -1.f, 1.f, 0.f, "Push: how far loudness moves the first filter, down or up", " octaves", 0.f, 4.f);
		configParam(LEVEL_PARAM, 0.f, 1.f, 0.5f, "Level", "%", 0.f, 100.f);
		configParam(CV_PARAM, -1.f, 1.f, 0.f, "How far Cutoff's jack moves the first filter", " octaves a volt");
		configSwitch(KIND_PARAM, 0.f, 2.f, 0.f, "The filters are", {"Peaks", "Low-pass", "High-pass"});
		configSwitch(REST_PARAM, 0.f, 1.f, 1.f, "The filters rest", {"Anywhere", "On notes"});
		configSwitch(TRACK_PARAM, 0.f, 1.f, 0.f, "A note at V/OCT", {"Leads the first filter, and ripples", "Moves the whole row at once"});
		configButton(HIT_PARAM, "Strike the row");
		configInput(IN_INPUT, "Sound");
		configInput(VOCT_INPUT, "1 V/oct: added to Cutoff");
		configInput(CV_INPUT, "Cutoff CV, by the knob beneath it");
		configInput(SPAN_INPUT, "Span CV: 10 V is the whole knob");
		configInput(RES_INPUT, "Resonance CV: 10 V is the whole knob");
		configInput(PACE_INPUT, "Pace CV: 10 V is the whole knob");
		configInput(DAMP_INPUT, "Damp CV: 10 V is the whole knob");
		configInput(STRIKE_INPUT, "Strike (trigger): a blow to the row");
		configInput(SIDE_INPUT, "Side: the sound whose loudness pushes, in place of the input");
		configInput(CLOCK_INPUT, "Clock: the row's swing is held to it");
		configOutput(LEFT_OUTPUT, "Left (all five, with no cable at Right)");
		configOutput(RIGHT_OUTPUT, "Right");
		for (int i = 0; i < sweng::FILTERS; i++) {
			configOutput(OUT_OUTPUT + i, string::f("Filter %d", i + 1));
			configOutput(POS_OUTPUT + i, string::f("Where filter %d is: 1 V/oct with 0 V at C4, or by the menu how far from rest", i + 1));
		}
		configBypass(IN_INPUT, LEFT_OUTPUT);
		configBypass(IN_INPUT, RIGHT_OUTPUT);
	}

	void onReset() override {
		fromRest = false;
		stillAll();
	}

	// Everything stops, and the jacks are read afresh.
	void stillAll() {
		chain.reset();
		heard = sweng::Heard();
		clockWas = strikeWas = hitWas = false;
		sinceClock = beat = 0.f;
		counting = false;
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		chain.setRate(rate);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "fromRest", json_boolean(fromRest));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		json_t* j = json_object_get(rootJ, "fromRest");
		fromRest = j && json_is_true(j);
	}

	float knob(int param, int input) { return clamp(params[param].getValue() + inputs[input].getVoltage() * 0.1f, 0.f, 1.f); }

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			chain.setRate(rate);
		}
		sweng::Knobs k;
		const float note = clamp(inputs[VOCT_INPUT].getVoltage(), -10.f, 10.f);
		const bool together = params[TRACK_PARAM].getValue() > 0.5f;
		k.lead = params[CUTOFF_PARAM].getValue() + params[CV_PARAM].getValue() * clamp(inputs[CV_INPUT].getVoltage(), -12.f, 12.f) + (together ? 0.f : note);
		k.shift = together ? note : 0.f;
		k.span = knob(SPAN_PARAM, SPAN_INPUT);
		k.res = knob(RES_PARAM, RES_INPUT);
		k.pace = knob(PACE_PARAM, PACE_INPUT);
		k.damp = knob(DAMP_PARAM, DAMP_INPUT);
		k.strike = params[STRIKE_PARAM].getValue();
		k.push = params[PUSH_PARAM].getValue();
		k.level = params[LEVEL_PARAM].getValue();
		k.kind = clamp((int) std::floor(params[KIND_PARAM].getValue() + 0.5f), 0, 2);
		k.notes = params[REST_PARAM].getValue() > 0.5f;

		// the clock: the time between its last two pulses; kept if it stops, dropped when its cable goes
		if (inputs[CLOCK_INPUT].isConnected()) {
			const bool now = high(clockWas, inputs[CLOCK_INPUT].getVoltage());
			sinceClock += args.sampleTime;
			if (now && !clockWas) {
				if (counting && sinceClock > 0.01f && sinceClock < 8.f)
					beat = sinceClock;
				counting = true;
				sinceClock = 0.f;
			}
			clockWas = now;
		}
		else {
			clockWas = counting = false;
			beat = 0.f;
		}
		k.beat = beat;

		const bool jack = inputs[STRIKE_INPUT].isConnected() && high(strikeWas, inputs[STRIKE_INPUT].getVoltage());
		const bool hit = params[HIT_PARAM].getValue() > 0.5f;
		const bool strike = (jack && !strikeWas) || (hit && !hitWas);
		strikeWas = jack;
		hitWas = hit;

		const float in = inputs[IN_INPUT].getVoltage();
		chain.process(in, inputs[SIDE_INPUT].isConnected() ? inputs[SIDE_INPUT].getVoltage() : in, k, strike, heard);

		if (outputs[RIGHT_OUTPUT].isConnected()) {
			outputs[LEFT_OUTPUT].setVoltage(heard.l);
			outputs[RIGHT_OUTPUT].setVoltage(heard.r);
		}
		else
			outputs[LEFT_OUTPUT].setVoltage(0.5f * (heard.l + heard.r));
		for (int i = 0; i < sweng::FILTERS; i++) {
			outputs[OUT_OUTPUT + i].setVoltage(heard.out[i]);
			outputs[POS_OUTPUT + i].setVoltage(fromRest ? heard.from[i] : heard.pos[i]);
		}

		if (++shownDivider >= 256) {
			shownDivider = 0;
			for (int i = 0; i < sweng::FILTERS; i++) {
				shown.pos[i] = heard.pos[i];
				shown.rest[i] = chain.rest[i] + k.shift;
				shown.level[i] = chain.level[i];
			}
			shown.notes = k.notes;
			shown.set = sweng::setFor(k.span);
			shown.span = 2.f * k.span;
			shown.swing = sweng::swingHz(k);
			shown.beats = beat > 0.f ? 1.f / (shown.swing * beat) : 0.f;
		}
	}
};

namespace {

// Where things sit, in pixels (the panel is 450 by 380, 30 HP). The screen
// under the title; eight columns under it. A row of knobs, a row of their
// jacks, a row of switches, and two rows of inputs and outputs.
inline float cx(int i) { return 36.f + 54.f * (float) i; }
const float R1 = 146.f, R2 = 196.f, R3 = 246.f, R4 = 294.f, R5 = 340.f;
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 422.f, SCREEN_H = 72.f;
const float LOW_OCT = -4.1f, HIGH_OCT = 6.2f; // 15 Hz to 19 kHz

struct SwengScreen : TransparentWidget {
	Sweng* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		static const Shown still;
		const Shown s = module ? module->shown : still;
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

		// Pitch runs from left to right, 15 Hz to 19 kHz, with a mark on the floor at each C.
		const float left = 8.f, right = w - 8.f, top = 12.f, floorY = 50.f;
		auto xOf = [&](float oct) { return left + (right - left) * (clamp(oct, LOW_OCT, HIGH_OCT) - LOW_OCT) / (HIGH_OCT - LOW_OCT); };
		for (int o = -4; o <= 6; o++) {
			nvgBeginPath(vg);
			nvgRect(vg, xOf((float) o) - 0.25f, floorY - 3.f, 0.5f, 3.f);
			nvgFillColor(vg, rule);
			nvgFill(vg);
		}
		nvgBeginPath(vg);
		nvgRect(vg, left, floorY, right - left, 0.5f);
		nvgFillColor(vg, rule);
		nvgFill(vg);
		// the springs, from each filter to the next
		nvgBeginPath(vg);
		for (int i = 0; i < sweng::FILTERS; i++) {
			if (i == 0)
				nvgMoveTo(vg, xOf(s.pos[i]), top);
			else
				nvgLineTo(vg, xOf(s.pos[i]), top);
		}
		nvgStrokeColor(vg, rule);
		nvgStrokeWidth(vg, 0.8f);
		nvgStroke(vg);
		for (int i = 0; i < sweng::FILTERS; i++) {
			// where it would rest: a tick under the floor
			nvgBeginPath(vg);
			nvgRect(vg, xOf(s.rest[i]) - 0.4f, floorY + 2.f, 0.8f, 4.f);
			nvgFillColor(vg, ash);
			nvgFill(vg);
			// where it is: a post, lit by how loud it is; the first, which is led, is red
			const float x = xOf(s.pos[i]);
			const float lit = clamp(std::pow(clamp(s.level[i] / 3.f, 0.f, 1.f), 0.4f), 0.f, 1.f);
			nvgBeginPath(vg);
			nvgRect(vg, x - 1.f, top, 2.f, floorY - top);
			nvgFillColor(vg, i == 0 ? blood : nvgLerpRGBA(nvgRGB(0x4a, 0x48, 0x42), bone, lit));
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgCircle(vg, x, top, 2.6f);
			nvgFillColor(vg, i == 0 ? blood : bone);
			nvgFill(vg);
		}

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 4.8f);
			nvgTextLetterSpacing(vg, 0.6f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, bone);
			const std::string rests = s.notes ? std::string(sweng::setName(s.set)) : string::f("%.2f OCTAVES APART", s.span);
			nvgText(vg, 8.f, 66.f, rests.c_str(), NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			std::string pace;
			if (s.beats > 0.f)
				pace = s.beats >= 0.99f ? string::f("A SWING EVERY %.0f BEAT%s", s.beats, s.beats > 1.5f ? "S" : "") : string::f("%.0f SWINGS A BEAT", 1.f / s.beats);
			else
				pace = s.swing < 1.f ? string::f("A SWING EVERY %.1f S", 1.f / s.swing) : string::f("%.1f SWINGS A SECOND", s.swing);
			nvgText(vg, w - 8.f, 66.f, pace.c_str(), NULL);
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

struct SwengLabels : TransparentWidget {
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
				const float x = cx(6) - w / 2.f, y = R3 - 4.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "SWENG", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "SPRUNG FILTERS", NULL);

		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		struct Label { int col; float y; const char* text; };
		static const Label knobs[] = {
			{0, R1, "CUTOFF"}, {1, R1, "SPAN"}, {2, R1, "RES"}, {3, R1, "PACE"}, {4, R1, "DAMP"}, {5, R1, "STRIKE"}, {6, R1, "PUSH"}, {7, R1, "LEVEL"},
			{1, R3, "KIND"}, {2, R3, "REST"}, {3, R3, "V/OCT"}, {4, R3, "CLOCK"},
		};
		nvgFillColor(vg, bone);
		for (const Label& l : knobs)
			nvgText(vg, cx(l.col) + 0.75f, l.y - 18.f, l.text, NULL);
		static const Label jacks[] = {{5, R2, "STRIKE"}, {6, R2, "SIDE"}, {7, R2, "HIT"}, {0, R4, "IN"}, {1, R4, "V/OCT"}};
		for (const Label& l : jacks)
			nvgText(vg, cx(l.col) + 0.75f, l.y - 17.f, l.text, NULL);
		// the CV jacks, each under the knob it moves, and the knob that says how far CUTOFF's moves it
		nvgFillColor(vg, ash);
		static const Label cvs[] = {{0, R2, "CUTOFF"}, {1, R2, "SPAN"}, {2, R2, "RES"}, {3, R2, "PACE"}, {4, R2, "DAMP"}};
		for (const Label& l : cvs)
			nvgText(vg, cx(l.col) + 0.75f, l.y - 17.f, l.text, NULL);
		nvgText(vg, cx(0) + 0.75f, R3 - 18.f, "BY", NULL);

		// what the switches' places are
		nvgFontSize(vg, 4.8f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, cx(1) + 8.f, R3 - 9.f, "HIGH", NULL);
		nvgText(vg, cx(1) + 8.f, R3, "LOW", NULL);
		nvgText(vg, cx(1) + 8.f, R3 + 9.f, "PEAKS", NULL);
		nvgText(vg, cx(2) + 8.f, R3 - 5.f, "NOTES", NULL);
		nvgText(vg, cx(2) + 8.f, R3 + 5.f, "FREE", NULL);
		nvgText(vg, cx(3) + 8.f, R3 - 5.f, "ALL", NULL);
		nvgText(vg, cx(3) + 8.f, R3 + 5.f, "LEADS", NULL);

		// The outputs, on the bone plates.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgText(vg, cx(0) + 0.6f, R5 - 17.5f, "LEFT", NULL);
		nvgText(vg, cx(1) + 0.6f, R5 - 17.5f, "RIGHT", NULL);
		for (int i = 0; i < sweng::FILTERS; i++) {
			nvgText(vg, cx(3 + i) + 0.6f, R4 - 17.5f, string::f("OUT %d", i + 1).c_str(), NULL);
			nvgText(vg, cx(3 + i) + 0.6f, R5 - 17.5f, string::f("POS %d", i + 1).c_str(), NULL);
		}
		nvgRestore(vg);
	}
};

} // namespace

struct SwengWidget : ModuleWidget {
	SwengWidget(Sweng* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Sweng.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		SwengLabels* labels = new SwengLabels;
		labels->box.size = box.size;
		addChild(labels);

		SwengScreen* screen = new SwengScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		for (int i = 0; i < 8; i++)
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(cx(i), R1), module, Sweng::CUTOFF_PARAM + i));
		static const int under[7] = {Sweng::CV_INPUT, Sweng::SPAN_INPUT, Sweng::RES_INPUT, Sweng::PACE_INPUT, Sweng::DAMP_INPUT, Sweng::STRIKE_INPUT, Sweng::SIDE_INPUT};
		for (int i = 0; i < 7; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(cx(i), R2), module, under[i]));
		addParam(createParamCentered<VCVButton>(Vec(cx(7), R2), module, Sweng::HIT_PARAM));

		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(cx(0), R3), module, Sweng::CV_PARAM));
		addParam(createParamCentered<CKSSThree>(Vec(cx(1) - 4.f, R3), module, Sweng::KIND_PARAM));
		addParam(createParamCentered<CKSS>(Vec(cx(2) - 4.f, R3), module, Sweng::REST_PARAM));
		addParam(createParamCentered<CKSS>(Vec(cx(3) - 4.f, R3), module, Sweng::TRACK_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(cx(4), R3), module, Sweng::CLOCK_INPUT));

		addInput(createInputCentered<PJ301MPort>(Vec(cx(0), R4), module, Sweng::IN_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(cx(1), R4), module, Sweng::VOCT_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(cx(0), R5), module, Sweng::LEFT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(cx(1), R5), module, Sweng::RIGHT_OUTPUT));
		for (int i = 0; i < sweng::FILTERS; i++) {
			addOutput(createOutputCentered<PJ301MPort>(Vec(cx(3 + i), R4), module, Sweng::OUT_OUTPUT + i));
			addOutput(createOutputCentered<PJ301MPort>(Vec(cx(3 + i), R5), module, Sweng::POS_OUTPUT + i));
		}
	}

	void appendContextMenu(Menu* menu) override {
		Sweng* m = dynamic_cast<Sweng*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("POS outputs give", {"Where each filter is, 1 V/oct", "How far each is from rest, 1 V an octave"},
			[=]() { return m->fromRest ? 1 : 0; },
			[=](int i) { m->fromRest = i == 1; }));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Sweng* m = dynamic_cast<Sweng*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Sweng* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to sweng-selftest.log in the Rack user folder.
void SwengWidget::selfTest(Sweng* m) {
	FILE* log = std::fopen(asset::user("sweng-selftest.log").c_str(), "w");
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
		for (int c = 0; c < 16; c++)
			m->inputs[input].setVoltage(0.f, c);
		m->inputs[input].channels = 0;
	};
	auto set = [&](int param, float value) { m->params[param].setValue(value); };
	auto volts = [&](int output) { return m->outputs[output].getVoltage(); };
	auto text = [&](int param) { return m->paramQuantities[param]->getDisplayValueString(); };
	bool finite = true;
	float most = 0.f;
	std::vector<float> heard[Sweng::OUTPUTS_LEN];
	float phase = 0.f, sawHz = 0.f, clockEvery = 0.f, sinceTick = 0.f;
	bool sine = false;
	auto step = [&]() {
		if (sawHz > 0.f) {
			phase += sawHz / RATE;
			if (phase >= 1.f)
				phase -= 1.f;
			m->inputs[Sweng::IN_INPUT].setVoltage(sine ? 5.f * std::sin(6.2831853f * phase) : 10.f * phase - 5.f);
		}
		if (clockEvery > 0.f) {
			sinceTick += 1.f / RATE;
			if (sinceTick >= clockEvery)
				sinceTick -= clockEvery;
			m->inputs[Sweng::CLOCK_INPUT].setVoltage(sinceTick < 0.01f ? 10.f : 0.f);
		}
		m->process(args);
		args.frame++;
		for (int o = 0; o < Sweng::OUTPUTS_LEN; o++) {
			const float v = volts(o);
			finite = finite && std::isfinite(v);
			if (o < Sweng::POS_OUTPUT)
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
		for (int o = 0; o < Sweng::OUTPUTS_LEN; o++)
			heard[o].clear();
	};
	auto peak = [&](int o, float from, float to) {
		const size_t a = (size_t) (from * RATE), b = std::min(heard[o].size(), (size_t) (to * RATE));
		float p = 0.f;
		for (size_t i = a; i < b; i++)
			p = std::max(p, std::fabs(heard[o][i]));
		return p;
	};
	// How often an output rises through a level between two times, a second.
	auto rises = [&](int o, float level, float from, float to) {
		const size_t a = (size_t) (from * RATE), b = std::min(heard[o].size(), (size_t) (to * RATE));
		int n = 0;
		for (size_t i = a + 1; i < b; i++)
			n += heard[o][i - 1] <= level && heard[o][i] > level;
		return (float) n / (to - from);
	};
	auto fresh = [&]() {
		for (int i = 0; i < Sweng::INPUTS_LEN; i++)
			unplug(i);
		for (int p = 0; p < Sweng::PARAMS_LEN; p++)
			m->params[p].setValue(m->paramQuantities[p]->getDefaultValue());
		m->fromRest = false;
		sawHz = clockEvery = 0.f;
		phase = sinceTick = 0.f;
		sine = false;
		m->stillAll();
		listen();
	};
	auto saw = [&](float hz) {
		m->inputs[Sweng::IN_INPUT].channels = 1;
		sawHz = hz;
	};
	const int far = Sweng::POS_OUTPUT + sweng::FILTERS - 1;
	for (int o = 0; o < Sweng::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 1;
	m->rate = RATE;
	m->chain.setRate(RATE);

	// what the knobs say
	fresh();
	set(Sweng::CUTOFF_PARAM, 0.f);
	check(text(Sweng::CUTOFF_PARAM).substr(0, 5) == "261.6", "CUTOFF in the middle of its notes reads C4 in hertz (" + text(Sweng::CUTOFF_PARAM) + ")");
	set(Sweng::STRIKE_PARAM, -1.f);
	check(text(Sweng::STRIKE_PARAM) == "-3", "STRIKE at the bottom reads -3 octaves (" + text(Sweng::STRIKE_PARAM) + ")");
	set(Sweng::PUSH_PARAM, 1.f);
	check(text(Sweng::PUSH_PARAM) == "4", "PUSH at the top reads 4 octaves (" + text(Sweng::PUSH_PARAM) + ")");

	// nothing in, nothing out; the filters at rest on their notes
	fresh();
	run(0.5f);
	check(peak(Sweng::LEFT_OUTPUT, 0.f, 0.5f) == 0.f, "with nothing at IN there is silence");
	check(std::fabs(volts(Sweng::POS_OUTPUT) + 1.f) < 1e-4f && std::fabs(volts(far) - (-1.f + 16.f / 12.f)) < 1e-3f, string::f("at rest the first filter is at C3 and the fifth sixteen semitones over it (%.3f V, %.3f V)", volts(Sweng::POS_OUTPUT), volts(far)));

	// sound through it
	fresh();
	saw(110.f);
	run(1.f);
	const float through = peak(Sweng::LEFT_OUTPUT, 0.5f, 1.f);
	check(through > 1.f && through < 11.f, string::f("a 5 V saw comes through (%.2f V)", through));
	bool each = true;
	for (int i = 0; i < sweng::FILTERS; i++)
		each = each && peak(Sweng::OUT_OUTPUT + i, 0.5f, 1.f) > 0.05f;
	check(each, "and out of each filter's own jack");

	// the HIT button and the STRIKE jack
	fresh();
	run(0.1f);
	set(Sweng::HIT_PARAM, 1.f);
	run(0.01f);
	set(Sweng::HIT_PARAM, 0.f);
	run(3.f);
	const float swings = rises(far, -1.f + 16.f / 12.f, 0.2f, 3.1f);
	check(peak(far, 0.1f, 1.f) > 0.5f && std::fabs(swings / 2.24f - 1.f) < 0.2f, string::f("HIT throws the row, and it swings at PACE's rate (%.2f a second)", swings));
	fresh();
	plug(Sweng::STRIKE_INPUT, 0.f);
	run(0.1f);
	plug(Sweng::STRIKE_INPUT, 10.f);
	run(0.5f);
	check(volts(far) != -1.f + 16.f / 12.f && peak(far, 0.1f, 0.6f) > 0.5f, "a trigger at STRIKE does the same");

	// the clock holds the swing
	fresh();
	m->inputs[Sweng::CLOCK_INPUT].channels = 1;
	clockEvery = 0.4f;
	run(1.5f);
	listen();
	set(Sweng::HIT_PARAM, 1.f);
	run(0.01f);
	set(Sweng::HIT_PARAM, 0.f);
	run(4.f);
	const float clocked = rises(far, -1.f + 16.f / 12.f, 0.2f, 4.f);
	check(std::fabs(clocked / 2.5f - 1.f) < 0.15f, string::f("with a clock every 0.4 s the row swings once a beat (%.2f a second)", clocked));

	// V/OCT: leads and ripples, or moves the whole row
	fresh();
	m->fromRest = true;
	plug(Sweng::VOCT_INPUT, 0.f);
	run(0.2f);
	plug(Sweng::VOCT_INPUT, 1.f);
	run(0.5f);
	check(peak(far, 0.2f, 0.7f) > 0.3f, string::f("a note at V/OCT leads the first filter and the rest ripple (the fifth %.2f octaves from rest)", peak(far, 0.2f, 0.7f)));
	fresh();
	m->fromRest = true;
	set(Sweng::TRACK_PARAM, 1.f);
	plug(Sweng::VOCT_INPUT, 0.f);
	run(0.2f);
	plug(Sweng::VOCT_INPUT, 1.f);
	run(0.5f);
	m->fromRest = false;
	run(0.001f);
	check(peak(far, 0.2f, 0.7f) < 1e-3f && std::fabs(volts(Sweng::POS_OUTPUT) - 0.f) < 1e-3f, string::f("with the switch at ALL the whole row moves at once, with no ripple (first filter at %.3f V)", volts(Sweng::POS_OUTPUT)));

	// PUSH and SIDE
	fresh();
	m->fromRest = false;
	set(Sweng::PUSH_PARAM, 0.5f);
	set(Sweng::DAMP_PARAM, 1.f);
	saw(110.f);
	run(1.f);
	check(volts(Sweng::POS_OUTPUT) > -0.6f, string::f("PUSH up: the sound's loudness lifts the first filter (%.2f V against -1 V)", volts(Sweng::POS_OUTPUT)));
	plug(Sweng::SIDE_INPUT, 0.f);
	run(1.f);
	check(std::fabs(volts(Sweng::POS_OUTPUT) + 1.f) < 0.02f, "a silent cable at SIDE takes over the pushing, and the filter falls back");

	// the kinds
	fresh();
	set(Sweng::CUTOFF_PARAM, 1.f);
	saw(55.f);
	sine = true;
	set(Sweng::KIND_PARAM, 1.f);
	run(0.5f);
	const float lowKind = peak(Sweng::LEFT_OUTPUT, 0.25f, 0.5f);
	listen();
	set(Sweng::KIND_PARAM, 2.f);
	run(0.5f);
	const float highKind = peak(Sweng::LEFT_OUTPUT, 0.25f, 0.5f);
	check(lowKind > 2.f * highKind && highKind > 0.01f, string::f("a low sine under the row: LOW passes it and HIGH holds most of it back (%.2f V, %.2f V)", lowKind, highKind));

	// the CV jacks
	fresh();
	plug(Sweng::CV_INPUT, 2.f);
	set(Sweng::CV_PARAM, 0.5f);
	run(0.01f);
	check(std::fabs(volts(Sweng::POS_OUTPUT) - 0.f) < 1e-3f, "2 V at CUTOFF's jack with its knob at a half lifts the first filter an octave");
	fresh();
	set(Sweng::REST_PARAM, 0.f);
	set(Sweng::DAMP_PARAM, 1.f);
	plug(Sweng::SPAN_INPUT, 5.f);
	run(3.f);
	check(std::fabs((volts(far) - volts(Sweng::POS_OUTPUT)) - 4.f * 2.f * 0.85f) < 0.05f, string::f("5 V at SPAN is half the knob more (the row %.2f octaves long)", volts(far) - volts(Sweng::POS_OUTPUT)));

	// saved and brought back
	fresh();
	m->fromRest = true;
	json_t* saved = m->dataToJson();
	m->fromRest = false;
	m->dataFromJson(saved);
	json_decref(saved);
	check(m->fromRest, "the menu's choice for POS is saved and comes back");

	// everything at its ends
	fresh();
	finite = true;
	most = 0.f;
	for (int pass = 0; pass < 2; pass++) {
		for (int p = 0; p < Sweng::PARAMS_LEN; p++)
			set(p, pass ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		set(Sweng::LEVEL_PARAM, 1.f);
		for (int i = 0; i < Sweng::INPUTS_LEN; i++)
			m->inputs[i].channels = 1;
		for (long i = 0; i < 96000; i++) {
			m->inputs[Sweng::IN_INPUT].setVoltage((i % 97) < 48 ? 12.f : -12.f);
			m->inputs[Sweng::VOCT_INPUT].setVoltage((i / 3000) % 2 ? 10.f : -10.f);
			m->inputs[Sweng::CV_INPUT].setVoltage((i / 5000) % 2 ? 12.f : -12.f);
			m->inputs[Sweng::SPAN_INPUT].setVoltage((i / 7000) % 2 ? 12.f : -12.f);
			m->inputs[Sweng::RES_INPUT].setVoltage((i / 9000) % 2 ? 12.f : -12.f);
			m->inputs[Sweng::PACE_INPUT].setVoltage((i / 11000) % 2 ? 12.f : -12.f);
			m->inputs[Sweng::DAMP_INPUT].setVoltage((i / 13000) % 2 ? 12.f : -12.f);
			m->inputs[Sweng::STRIKE_INPUT].setVoltage((i / 2000) % 2 ? 10.f : 0.f);
			m->inputs[Sweng::SIDE_INPUT].setVoltage((i % 61) < 30 ? 12.f : -12.f);
			m->inputs[Sweng::CLOCK_INPUT].setVoltage((i / 1000) % 2 ? 10.f : 0.f);
			step();
			if ((i & 1023) == 0)
				listen();
		}
	}
	check(finite && most <= 11.f, string::f("every knob and jack at its ends: every output a number, no sound over 11 V (%.1f V)", most));

	// leave it as it came
	fresh();
	for (int o = 0; o < Sweng::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelSweng = createModel<Sweng, SwengWidget>("Sweng");
