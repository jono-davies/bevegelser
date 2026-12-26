// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Wanian: triggers that are passed or dropped by a supply which the loudness
// of a mix draws down. The supply, the lanes' marks and the breaker are in
// src/wanian/ and have no Rack code in them; this file is the panel, the
// screen and the jacks.
#include "plugin.hpp"
#include "wanian/Wanian.hpp"
#include <cmath>
#include <cstdio>
#include <string>

using namespace wanian;

struct Wanian : Module {
	enum ParamId { SAG_PARAM, RECOVER_PARAM, CHANCE_PARAM, RANK_PARAM, TRIP_PARAM, QUIET_PARAM, REFILL_PARAM, PARAMS_LEN };
	enum InputId { ENUMS(CV_INPUT, 5), LEFT_INPUT, RIGHT_INPUT, REFILL_INPUT, KEEP_INPUT, ENUMS(TRIG_INPUT, LANES), INPUTS_LEN }; // the CV inputs in the order of the knobs
	enum OutputId { LEFT_OUTPUT, RIGHT_OUTPUT, ENUMS(PASS_OUTPUT, LANES), ENUMS(DROPPED_OUTPUT, LANES), SUPPLY_OUTPUT, TRIP_OUTPUT, BACK_OUTPUT, OUTPUTS_LEN };
	enum LightId { QUIET_LIGHT, ENUMS(FIRED_LIGHT, 2 * LANES + 2), LIGHTS_LEN }; // the four OUTs, the four DROPPEDs, TRIP, BACK

	struct SecondsQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.2f", recoverSeconds(getValue())); }
	};
	struct TripQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float s = tripSeconds(getValue());
			return s > 0.f ? string::f("%.2f s", s) : std::string("Off");
		}
	};

	Starver starver;
	wanian::Input in;
	wanian::Output out;
	bool high[LANES][MAX_CHANNELS] = {};
	bool keepHigh = false;
	dsp::SchmittTrigger refillTrigger, refillButton;
	dsp::PulseGenerator backPulse;
	int lightDivider = 0;
	bool fired[2 * LANES + 2] = {};

	// for the screen
	struct Shown {
		float supply = 0.62f, rank = 0.5f, chance = 0.5f, tripLeft = 0.f;
		bool tripped = false;
	};
	Shown shown;

	Wanian() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(SAG_PARAM, 0.f, 1.f, 0.f, "Sag: how much the mix's loudness draws on the supply", "%", 0.f, 100.f);
		configParam<SecondsQuantity>(RECOVER_PARAM, 0.f, 1.f, 0.5f, "Recover: how long the supply takes to fill again", " s");
		configParam(CHANCE_PARAM, 0.f, 1.f, 0.5f, "Chance: how much is left to dice. At nothing a lane passes everything until the supply reaches its mark, then nothing", "%", 0.f, 100.f);
		configParam(RANK_PARAM, 0.f, 1.f, 0.5f, "Rank: how far apart the lanes' marks are. Lane 4 goes first and lane 1 last", "%", 0.f, 100.f);
		configParam<TripQuantity>(TRIP_PARAM, 0.f, 1.f, 0.f, "Trip: how long everything stays out when the supply gives out");
		configSwitch(QUIET_PARAM, 0.f, 1.f, 0.f, "The supply is drawn by", {"A loud mix", "A quiet mix"});
		configButton(REFILL_PARAM, "Fill the supply");
		static const char* const knobs[5] = {"Sag", "Recover", "Chance", "Rank", "Trip"};
		for (int i = 0; i < 5; i++)
			configInput(CV_INPUT + i, string::f("%s CV (0 to 10 V covers the knob, added to it)", knobs[i]));
		configInput(LEFT_INPUT, "Mix, left: listened to, and passed to THRU L");
		configInput(RIGHT_INPUT, "Mix, right (the left, with nothing here)");
		configInput(REFILL_INPUT, "Trigger: fill the supply, and end a trip");
		configInput(KEEP_INPUT, "Keep: while high every trigger passes");
		configOutput(LEFT_OUTPUT, "The mix, left, unchanged");
		configOutput(RIGHT_OUTPUT, "The mix, right, unchanged");
		for (int l = 0; l < LANES; l++) {
			configInput(TRIG_INPUT + l, l == 0 ? std::string("Triggers or gates for lane 1, and for the lanes to its right with no cable of their own")
				: string::f("Triggers or gates for lane %d (lane %d's, with nothing here)", l + 1, l));
			configOutput(PASS_OUTPUT + l, string::f("Lane %d: what passed", l + 1));
			configOutput(DROPPED_OUTPUT + l, string::f("Lane %d: what was dropped", l + 1));
			configBypass(TRIG_INPUT + l, PASS_OUTPUT + l);
			configLight(FIRED_LIGHT + l, string::f("Lane %d passed", l + 1));
			configLight(FIRED_LIGHT + LANES + l, string::f("Lane %d dropped", l + 1));
		}
		configOutput(SUPPLY_OUTPUT, "The supply: 10 V full to 0 V empty");
		configOutput(TRIP_OUTPUT, "Tripped: high while everything is out");
		configOutput(BACK_OUTPUT, "A trigger when a trip ends");
		configLight(FIRED_LIGHT + 2 * LANES, "Tripped");
		configLight(FIRED_LIGHT + 2 * LANES + 1, "Back from a trip");
		configBypass(LEFT_INPUT, LEFT_OUTPUT);
		configBypass(RIGHT_INPUT, RIGHT_OUTPUT);
		starver.seed(random::u32());
	}

	void onReset() override {
		starver.reset();
		keepHigh = false;
		for (int l = 0; l < LANES; l++)
			for (int ch = 0; ch < MAX_CHANNELS; ch++)
				high[l][ch] = false;
	}

	float knob(int i) { return clamp(params[SAG_PARAM + i].getValue() + 0.1f * inputs[CV_INPUT + i].getVoltage(), 0.f, 1.f); }

	void process(const ProcessArgs& args) override {
		Controls c;
		c.sag = knob(0);
		c.recover = knob(1);
		c.chance = knob(2);
		c.rank = knob(3);
		c.trip = knob(4);
		c.quiet = params[QUIET_PARAM].getValue() > 0.5f;
		c.listening = inputs[LEFT_INPUT].isConnected() || inputs[RIGHT_INPUT].isConnected();

		// the mix, through and listened to
		rack::engine::Input& left = inputs[LEFT_INPUT];
		rack::engine::Input& right = inputs[RIGHT_INPUT].isConnected() ? inputs[RIGHT_INPUT] : inputs[LEFT_INPUT];
		outputs[LEFT_OUTPUT].setChannels(std::max(1, left.getChannels()));
		outputs[RIGHT_OUTPUT].setChannels(std::max(1, right.getChannels()));
		outputs[LEFT_OUTPUT].setVoltage(0.f);
		outputs[RIGHT_OUTPUT].setVoltage(0.f);
		for (int ch = 0; ch < left.getChannels(); ch++)
			outputs[LEFT_OUTPUT].setVoltage(left.getVoltage(ch), ch);
		for (int ch = 0; ch < right.getChannels(); ch++)
			outputs[RIGHT_OUTPUT].setVoltage(right.getVoltage(ch), ch);
		in.left = left.getVoltageSum();
		in.right = right.getVoltageSum();

		const bool pressed = refillButton.process(params[REFILL_PARAM].getValue());
		const bool pulsed = refillTrigger.process(inputs[REFILL_INPUT].getVoltage(), 0.1f, 1.f);
		in.refill = pressed || pulsed;
		const float keep = inputs[KEEP_INPUT].getVoltage();
		keepHigh = keepHigh ? keep > 0.1f : keep >= 1.f;
		in.keep = keepHigh;

		// the lanes, each fed by the one to its left when it has no cable
		int n = 0;
		for (int l = 0; l < LANES; l++) {
			if (inputs[TRIG_INPUT + l].isConnected()) {
				n = inputs[TRIG_INPUT + l].getChannels();
				for (int ch = 0; ch < n; ch++) {
					const float v = inputs[TRIG_INPUT + l].getVoltage(ch);
					high[l][ch] = high[l][ch] ? v > 0.1f : v >= 1.f;
				}
				for (int ch = n; ch < MAX_CHANNELS; ch++)
					high[l][ch] = false;
			}
			else {
				for (int ch = 0; ch < MAX_CHANNELS; ch++)
					high[l][ch] = l > 0 && high[l - 1][ch];
			}
			in.channels[l] = n;
			for (int ch = 0; ch < n; ch++)
				in.gate[l][ch] = high[l][ch];
		}

		starver.process(c, in, args.sampleRate, out);

		bool any[2 * LANES] = {};
		for (int l = 0; l < LANES; l++) {
			const int count = in.channels[l];
			outputs[PASS_OUTPUT + l].setChannels(std::max(1, count));
			outputs[DROPPED_OUTPUT + l].setChannels(std::max(1, count));
			if (count == 0) {
				outputs[PASS_OUTPUT + l].setVoltage(0.f);
				outputs[DROPPED_OUTPUT + l].setVoltage(0.f);
			}
			for (int ch = 0; ch < count; ch++) {
				outputs[PASS_OUTPUT + l].setVoltage(out.pass[l][ch] ? 10.f : 0.f, ch);
				outputs[DROPPED_OUTPUT + l].setVoltage(out.dropped[l][ch] ? 10.f : 0.f, ch);
				any[l] = any[l] || out.pass[l][ch];
				any[LANES + l] = any[LANES + l] || out.dropped[l][ch];
			}
		}
		outputs[SUPPLY_OUTPUT].setVoltage(10.f * out.supply);
		outputs[TRIP_OUTPUT].setVoltage(out.tripped ? 10.f : 0.f);
		if (out.back)
			backPulse.trigger(1e-3f);
		const bool back = backPulse.process(args.sampleTime);
		outputs[BACK_OUTPUT].setVoltage(back ? 10.f : 0.f);

		for (int i = 0; i < 2 * LANES; i++)
			fired[i] = fired[i] || any[i];
		fired[2 * LANES] = fired[2 * LANES] || out.tripped;
		fired[2 * LANES + 1] = fired[2 * LANES + 1] || back;
		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[QUIET_LIGHT].setBrightness(c.quiet ? 1.f : 0.f);
			// Each comes on at once and fades, so that a millisecond is seen.
			for (int i = 0; i < 2 * LANES + 2; i++) {
				lights[FIRED_LIGHT + i].setBrightnessSmooth(fired[i] ? 1.f : 0.f, 64.f * args.sampleTime, 20.f);
				fired[i] = false;
			}
			shown.supply = out.supply;
			shown.rank = c.rank;
			shown.chance = c.chance;
			shown.tripped = out.tripped;
			shown.tripLeft = starver.tripLeft();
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

// Where things sit, in pixels (the panel is 210 by 380, 14 HP). The screen
// under the title; the five knobs, each with its CV jack under it; the mix
// in, QUIET and REFILL; the four trigger inputs and KEEP; and the outputs
// on the plate.
inline float col(int i) { return 29.f + 38.f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 182.f, SCREEN_H = 42.f;
const float Y_KNOB = 106.f, Y_CV = 141.f, Y_MIX = 181.f, Y_TRIG = 221.f, ROW_A = 264.f, ROW_B = 301.f, ROW_C = 340.f;

struct WanianScreen : TransparentWidget {
	Wanian* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);
		const NVGcolor dark = nvgRGB(0x1c, 0x1b, 0x19);
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		Wanian::Shown s; // what the browser shows, with no module behind it
		if (module)
			s = module->shown;
		const float supply = clamp(s.supply, 0.f, 1.f), droop = s.tripped ? 1.f : 1.f - supply;
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		const bool lettered = font && font->handle >= 0;
		if (lettered)
			nvgFontFaceId(vg, font->handle);

		// The supply: a bar that empties from the right, its last sixth red.
		const float x0 = 13.f, x1 = w - 7.f, barY = 6.f, barH = 7.f;
		const int segments = 30;
		const float pitch = (x1 - x0) / segments;
		if (!s.tripped) {
			for (int i = 0; i < segments; i++) {
				const bool lit = (i + 0.5f) / segments < supply;
				nvgBeginPath(vg);
				nvgRect(vg, x0 + pitch * i, barY, pitch - 1.4f, barH);
				nvgFillColor(vg, lit ? (i < segments / 6 ? blood : bone) : dark);
				nvgFill(vg);
			}
		}
		else {
			// out: the word, and how much of the time is left
			float end = x0;
			if (lettered) {
				nvgFontSize(vg, 7.2f);
				nvgTextLetterSpacing(vg, 1.4f);
				nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
				nvgFillColor(vg, blood);
				end = nvgText(vg, x0, barY + barH - 0.6f, "TRIPPED", NULL);
			}
			const float from = end + 6.f;
			nvgBeginPath(vg);
			nvgRect(vg, from, barY + 2.5f, x1 - from, 2.f);
			nvgFillColor(vg, dark);
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgRect(vg, from, barY + 2.5f, (x1 - from) * clamp(s.tripLeft, 0.f, 1.f), 2.f);
			nvgFillColor(vg, blood);
			nvgFill(vg);
		}

		// A row for each lane: a line across the part of the bar where it is
		// left to chance, and a tick at its mark. As the bar draws back past
		// a lane's line, the lane goes.
		for (int l = 0; l < LANES; l++) {
			const float y = 20.5f + 5.3f * l;
			float lo, hi;
			span(l, s.rank, s.chance, lo, hi);
			const float share = dropShare(l, droop, s.rank, s.chance);
			const NVGcolor line = share >= 1.f ? blood : (share > 0.f ? bone : ash);
			const float xa = x0 + (1.f - hi) * (x1 - x0), xb = x0 + (1.f - lo) * (x1 - x0), xm = x0 + (1.f - mark(l, s.rank)) * (x1 - x0);
			nvgBeginPath(vg);
			nvgRect(vg, xa, y - 0.4f, std::max(xb - xa, 0.f), 0.8f);
			nvgFillColor(vg, nvgTransRGBA(line, share > 0.f ? 255 : 150));
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgRect(vg, xm - 0.6f, y - 2.f, 1.2f, 4.f);
			nvgFillColor(vg, line);
			nvgFill(vg);
			if (lettered) {
				nvgFontSize(vg, 5.4f);
				nvgTextLetterSpacing(vg, 0.f);
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, share >= 1.f ? blood : bone);
				nvgText(vg, 6.5f, y + 0.2f, string::f("%d", l + 1).c_str(), NULL);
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

struct WanianLabels : TransparentWidget {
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
				const float w = 56.f, h = w * ih / iw;
				const float x = 0.5f * (col(0) + col(1)) - w / 2.f, y = ROW_C - 1.f - h / 2.f;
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
		float end = nvgText(vg, 16.f, 21.f, "WANIAN", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "TRIGGER STARVER", NULL);

		// names, above each control
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const knobs[5] = {"SAG", "RECOVER", "CHANCE", "RANK", "TRIP"};
		for (int i = 0; i < 5; i++) {
			nvgTextLetterSpacing(vg, i == 1 ? 0.8f : 1.5f); // RECOVER is the long one
			nvgText(vg, col(i) + (i == 1 ? 0.4f : 0.75f), Y_KNOB - 21.f, knobs[i], NULL);
		}
		nvgTextLetterSpacing(vg, 1.5f);
		nvgText(vg, col(0) + 0.75f, Y_MIX - 17.f, "MIX L", NULL);
		nvgText(vg, col(1) + 0.75f, Y_MIX - 17.f, "MIX R", NULL);
		nvgText(vg, col(2) + 0.75f, Y_MIX - 17.f, "QUIET", NULL);
		nvgText(vg, 0.5f * (col(3) + col(4)) + 0.75f, Y_MIX - 17.f, "REFILL", NULL);
		nvgTextLetterSpacing(vg, 1.f);
		for (int l = 0; l < LANES; l++)
			nvgText(vg, col(l) + 0.5f, Y_TRIG - 17.f, string::f("TRIG %d", l + 1).c_str(), NULL);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgText(vg, col(4) + 0.75f, Y_TRIG - 17.f, "KEEP", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.f);
		for (int l = 0; l < LANES; l++)
			nvgText(vg, col(l) + 0.5f, ROW_A - 17.5f, string::f("OUT %d", l + 1).c_str(), NULL);
		for (int l = 0; l < LANES; l++)
			nvgText(vg, col(l) + 0.5f, ROW_B - 17.5f, string::f("DROP %d", l + 1).c_str(), NULL);
		nvgText(vg, col(4) + 0.5f, ROW_B - 17.5f, "TRIP", NULL);
		nvgText(vg, col(4) + 0.5f, ROW_C - 17.5f, "BACK", NULL);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 0.5f);
		nvgText(vg, col(4) + 0.25f, ROW_A - 17.5f, "SUPPLY", NULL);
		nvgText(vg, col(2) + 0.25f, ROW_C - 17.5f, "THRU L", NULL);
		nvgText(vg, col(3) + 0.25f, ROW_C - 17.5f, "THRU R", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct WanianWidget : ModuleWidget {
	WanianWidget(Wanian* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Wanian.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		WanianLabels* labels = new WanianLabels;
		labels->box.size = box.size;
		addChild(labels);

		WanianScreen* screen = new WanianScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		for (int i = 0; i < 5; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(i), Y_KNOB), module, Wanian::SAG_PARAM + i));
			addInput(createInputCentered<PJ301MPort>(Vec(col(i), Y_CV), module, Wanian::CV_INPUT + i));
		}
		addInput(createInputCentered<PJ301MPort>(Vec(col(0), Y_MIX), module, Wanian::LEFT_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(1), Y_MIX), module, Wanian::RIGHT_INPUT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(2), Y_MIX), module, Wanian::QUIET_PARAM, Wanian::QUIET_LIGHT));
		addParam(createParamCentered<VCVButton>(Vec(col(3), Y_MIX), module, Wanian::REFILL_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(4), Y_MIX), module, Wanian::REFILL_INPUT));
		for (int l = 0; l < LANES; l++) {
			addInput(createInputCentered<PJ301MPort>(Vec(col(l), Y_TRIG), module, Wanian::TRIG_INPUT + l));
			addOutput(createOutputCentered<PJ301MPort>(Vec(col(l), ROW_A), module, Wanian::PASS_OUTPUT + l));
			addOutput(createOutputCentered<PJ301MPort>(Vec(col(l), ROW_B), module, Wanian::DROPPED_OUTPUT + l));
			// a light at the shoulder of each output that fires
			addChild(createLightCentered<SmallLight<TRBloodLight<>>>(Vec(col(l) + 13.f, ROW_A - 11.5f), module, Wanian::FIRED_LIGHT + l));
			addChild(createLightCentered<SmallLight<TRBloodLight<>>>(Vec(col(l) + 13.f, ROW_B - 11.5f), module, Wanian::FIRED_LIGHT + LANES + l));
		}
		addInput(createInputCentered<PJ301MPort>(Vec(col(4), Y_TRIG), module, Wanian::KEEP_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(4), ROW_A), module, Wanian::SUPPLY_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(4), ROW_B), module, Wanian::TRIP_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(2), ROW_C), module, Wanian::LEFT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(3), ROW_C), module, Wanian::RIGHT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(4), ROW_C), module, Wanian::BACK_OUTPUT));
		addChild(createLightCentered<SmallLight<TRBloodLight<>>>(Vec(col(4) + 13.f, ROW_B - 11.5f), module, Wanian::FIRED_LIGHT + 2 * LANES));
		addChild(createLightCentered<SmallLight<TRBloodLight<>>>(Vec(col(4) + 13.f, ROW_C - 11.5f), module, Wanian::FIRED_LIGHT + 2 * LANES + 1));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: drive process() directly and log what came
	// out, to wanian-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Wanian* m = dynamic_cast<Wanian*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("wanian-selftest.log").c_str(), "w");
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
		auto plug = [&](int input, float volts, int channels = 1) {
			m->inputs[input].channels = channels;
			for (int ch = 0; ch < channels; ch++)
				m->inputs[input].setVoltage(volts, ch);
		};
		auto unplug = [&](int input) {
			for (int ch = 0; ch < 16; ch++)
				m->inputs[input].setVoltage(0.f, ch);
			m->inputs[input].channels = 0;
		};
		auto volts = [&](int output, int ch = 0) { return m->outputs[output].getVoltage(ch); };
		long passed[LANES] = {}, dropped[LANES] = {}, passSamples[LANES] = {}, backs = 0, backSamples = 0, tripSamples = 0, wrong = 0;
		bool wasPass[LANES] = {}, wasDropped[LANES] = {}, wasBack = false;
		auto run = [&](long count) {
			for (long i = 0; i < count; i++) {
				m->process(args);
				args.frame++;
				for (int l = 0; l < LANES; l++) {
					const bool p = volts(Wanian::PASS_OUTPUT + l) > 5.f, d = volts(Wanian::DROPPED_OUTPUT + l) > 5.f;
					passed[l] += p && !wasPass[l];
					dropped[l] += d && !wasDropped[l];
					passSamples[l] += p;
					wasPass[l] = p;
					wasDropped[l] = d;
					wrong += p && d;
				}
				const bool back = volts(Wanian::BACK_OUTPUT) > 5.f;
				backs += back && !wasBack;
				backSamples += back;
				wasBack = back;
				tripSamples += volts(Wanian::TRIP_OUTPUT) > 5.f;
			}
		};
		auto seconds = [&](double s) { run(std::lround(s * 48000.0)); };
		auto forget = [&]() {
			for (int l = 0; l < LANES; l++)
				passed[l] = dropped[l] = passSamples[l] = 0;
			backs = backSamples = tripSamples = wrong = 0;
		};
		// A trigger at one of the lanes' jacks.
		auto trig = [&](int lane = 0, long high = 48, long low = 48) {
			plug(Wanian::TRIG_INPUT + lane, 10.f);
			run(high);
			plug(Wanian::TRIG_INPUT + lane, 0.f);
			run(low);
		};
		auto set = [&](int param, float value) { m->params[param].setValue(value); };
		auto fresh = [&]() {
			for (int i = 0; i < Wanian::INPUTS_LEN; i++)
				unplug(i);
			// an output with no cable keeps no count of channels, so these are told they have one
			for (int o = 0; o < Wanian::OUTPUTS_LEN; o++)
				m->outputs[o].channels = 1;
			set(Wanian::SAG_PARAM, 0.f);
			set(Wanian::RECOVER_PARAM, 0.5f);
			set(Wanian::CHANCE_PARAM, 0.5f);
			set(Wanian::RANK_PARAM, 0.5f);
			set(Wanian::TRIP_PARAM, 0.f);
			set(Wanian::QUIET_PARAM, 0.f);
			set(Wanian::REFILL_PARAM, 0.f);
			m->onReset();
			m->starver.seed(2026);
			seconds(1.0); // long enough for the lights to have faded
			forget();
		};
		auto light = [&](int i) { return m->lights[Wanian::FIRED_LIGHT + i].getBrightness(); };

		// as it comes
		fresh();
		bool silent = true;
		for (int o = 0; o < Wanian::OUTPUTS_LEN; o++)
			silent = silent && (o == Wanian::SUPPLY_OUTPUT || volts(o) == 0.f);
		check(silent && volts(Wanian::SUPPLY_OUTPUT) == 10.f, "with nothing plugged in every output is at 0 V but SUPPLY, which is at 10 V");
		check(m->paramQuantities[Wanian::RECOVER_PARAM]->getDisplayValueString() == "2.00" && m->paramQuantities[Wanian::TRIP_PARAM]->getDisplayValueString() == "Off",
			"RECOVER reads 2.00 s in the middle and TRIP reads Off at nothing");
		set(Wanian::TRIP_PARAM, 1.f);
		check(m->paramQuantities[Wanian::TRIP_PARAM]->getDisplayValueString() == "16.00 s", "TRIP reads 16.00 s at full");
		set(Wanian::TRIP_PARAM, 0.f);

		// the mix goes through
		plug(Wanian::LEFT_INPUT, 3.f);
		run(8);
		const float l1 = volts(Wanian::LEFT_OUTPUT), r1 = volts(Wanian::RIGHT_OUTPUT);
		plug(Wanian::RIGHT_INPUT, -2.f);
		run(8);
		check(l1 == 3.f && r1 == 3.f && volts(Wanian::LEFT_OUTPUT) == 3.f && volts(Wanian::RIGHT_OUTPUT) == -2.f, "the mix comes out of THRU as it went in, and the right takes the left when it has no cable");
		plug(Wanian::LEFT_INPUT, 1.5f, 3);
		m->inputs[Wanian::LEFT_INPUT].setVoltage(-4.f, 2);
		run(8);
		check(m->outputs[Wanian::LEFT_OUTPUT].getChannels() == 3 && volts(Wanian::LEFT_OUTPUT, 2) == -4.f && volts(Wanian::LEFT_OUTPUT, 1) == 1.5f, "a polyphonic mix keeps its channels");

		// SAG at nothing: everything passes, and one cable feeds all four lanes
		fresh();
		plug(Wanian::LEFT_INPUT, 5.f);
		seconds(1.0);
		forget();
		for (int i = 0; i < 50; i++)
			trig(0);
		check(passed[0] == 50 && passed[1] == 50 && passed[2] == 50 && passed[3] == 50 && dropped[0] + dropped[1] + dropped[2] + dropped[3] == 0 && passSamples[0] == 50 * 48 && volts(Wanian::SUPPLY_OUTPUT) == 10.f,
			"with SAG at nothing and a loud mix, a trigger at lane 1's jack comes out of all four OUTs, 10 V and as long as it went in, and SUPPLY stays at 10 V");
		plug(Wanian::TRIG_INPUT + 2, 0.f);
		forget();
		for (int i = 0; i < 20; i++)
			trig(0);
		const bool split = passed[0] == 20 && passed[1] == 20 && passed[2] == 0 && passed[3] == 0;
		for (int i = 0; i < 20; i++)
			trig(2);
		check(split && passed[2] == 20 && passed[3] == 20 && passed[0] == 20, "a cable at lane 3's jack feeds lanes 3 and 4, and lane 1's then feeds only 1 and 2");

		// the supply, and which lanes go
		fresh();
		set(Wanian::SAG_PARAM, 0.5f);
		set(Wanian::CHANCE_PARAM, 0.f);
		set(Wanian::RANK_PARAM, 1.f);
		plug(Wanian::LEFT_INPUT, 2.5f);
		seconds(4.0);
		const float halfway = volts(Wanian::SUPPLY_OUTPUT);
		forget();
		for (int i = 0; i < 50; i++)
			trig(0);
		check(std::fabs(halfway - 5.f) < 0.02f && passed[0] == 50 && passed[1] == 50 && dropped[2] == 50 && dropped[3] == 50 && passed[2] + passed[3] + dropped[0] + dropped[1] == 0 && wrong == 0,
			string::f("SAG at the middle and a mix at 2.5 V: SUPPLY is at %.2f V; with CHANCE at nothing and RANK full, lanes 1 and 2 pass and lanes 3 and 4 come out of DROPPED", halfway));
		check(std::fabs(m->shown.supply - 0.5f) < 0.01f && m->shown.rank == 1.f && m->shown.chance == 0.f && !m->shown.tripped, "and the screen is given the same");
		plug(Wanian::LEFT_INPUT, 5.f);
		seconds(4.0);
		const float empty = volts(Wanian::SUPPLY_OUTPUT);
		forget();
		for (int i = 0; i < 50; i++)
			trig(0);
		check(empty < 0.01f && dropped[0] == 50 && dropped[3] == 50 && passed[0] + passed[1] + passed[2] + passed[3] == 0, string::f("a mix at 5 V empties it (SUPPLY %.3f V) and every lane is dropped", empty));

		// the CV inputs
		fresh();
		set(Wanian::CHANCE_PARAM, 1.f);
		set(Wanian::RANK_PARAM, 0.f);
		plug(Wanian::CV_INPUT + 0, 5.f);  // SAG to the middle
		plug(Wanian::CV_INPUT + 2, -10.f); // CHANCE to nothing
		plug(Wanian::CV_INPUT + 3, 10.f); // RANK to full
		plug(Wanian::LEFT_INPUT, 2.5f);
		seconds(4.0);
		forget();
		for (int i = 0; i < 50; i++)
			trig(0);
		check(std::fabs(volts(Wanian::SUPPLY_OUTPUT) - 5.f) < 0.02f && passed[0] == 50 && passed[1] == 50 && dropped[2] == 50 && dropped[3] == 50, "the same by voltages at the CV jacks: 5 V at SAG's, -10 V at CHANCE's, 10 V at RANK's");
		unplug(Wanian::CV_INPUT + 0);
		plug(Wanian::CV_INPUT + 1, -10.f); // RECOVER to its least
		plug(Wanian::LEFT_INPUT, 0.f);
		seconds(2.0);
		check(volts(Wanian::SUPPLY_OUTPUT) > 9.9f, string::f("with RECOVER taken to its least by its CV, the supply is back at %.2f V two seconds after SAG is taken away", volts(Wanian::SUPPLY_OUTPUT)));

		// chance
		fresh();
		set(Wanian::SAG_PARAM, 0.5f);
		set(Wanian::CHANCE_PARAM, 1.f);
		set(Wanian::RANK_PARAM, 0.f);
		plug(Wanian::LEFT_INPUT, 2.5f);
		seconds(4.0);
		forget();
		for (int i = 0; i < 2000; i++)
			trig(0, 8, 8);
		check(passed[0] > 900 && passed[0] < 1100 && passed[0] + dropped[0] == 2000 && passed[3] > 900 && passed[3] < 1100 && passed[0] != passed[3] && wrong == 0,
			string::f("with CHANCE full and the supply half down, about half of each lane's triggers pass, and the lanes are decided apart (%ld and %ld of 2000)", passed[0], passed[3]));

		// REFILL
		fresh();
		set(Wanian::SAG_PARAM, 0.5f);
		plug(Wanian::LEFT_INPUT, 2.5f);
		seconds(4.0);
		set(Wanian::REFILL_PARAM, 1.f);
		run(480);
		set(Wanian::REFILL_PARAM, 0.f);
		const float byButton = volts(Wanian::SUPPLY_OUTPUT);
		seconds(4.0);
		const float again = volts(Wanian::SUPPLY_OUTPUT);
		plug(Wanian::REFILL_INPUT, 10.f);
		run(480);
		plug(Wanian::REFILL_INPUT, 0.f);
		check(byButton > 9.f && std::fabs(again - 5.f) < 0.02f && volts(Wanian::SUPPLY_OUTPUT) > 9.f && backs == 0, string::f("REFILL fills the supply, by the button (%.2f V ten milliseconds on) and by its jack (%.2f V), and the mix draws it down again between", byButton, volts(Wanian::SUPPLY_OUTPUT)));

		// KEEP
		fresh();
		set(Wanian::SAG_PARAM, 0.5f);
		set(Wanian::CHANCE_PARAM, 0.f);
		plug(Wanian::LEFT_INPUT, 5.f);
		seconds(4.0);
		plug(Wanian::KEEP_INPUT, 10.f);
		forget();
		for (int i = 0; i < 50; i++)
			trig(0);
		const bool kept = passed[0] == 50 && passed[3] == 50 && dropped[0] + dropped[3] == 0;
		plug(Wanian::KEEP_INPUT, 0.f);
		forget();
		for (int i = 0; i < 50; i++)
			trig(0);
		check(kept && dropped[0] == 50 && passed[0] == 0, "with the supply empty, 10 V at KEEP lets every trigger through, and without it none");

		// the lights
		fresh();
		trig(0, 48, 16);
		const float lit = light(0), unlit = light(LANES);
		seconds(1.0);
		const float faded = light(0);
		set(Wanian::SAG_PARAM, 0.5f);
		set(Wanian::CHANCE_PARAM, 0.f);
		plug(Wanian::LEFT_INPUT, 5.f);
		seconds(4.0);
		trig(0, 48, 16);
		check(lit > 0.8f && unlit < 0.01f && faded < 0.01f && light(LANES) > 0.8f && light(0) < 0.01f,
			string::f("OUT 1's light comes on when a trigger passes (%.2f) and fades (%.2f a second on); DROPPED 1's comes on when one is dropped (%.2f)", lit, faded, light(LANES)));

		// TRIP and BACK
		fresh();
		set(Wanian::SAG_PARAM, 0.5f);
		set(Wanian::TRIP_PARAM, 0.5f); // 2 s
		plug(Wanian::LEFT_INPUT, 5.f);
		long until = 0;
		while (volts(Wanian::TRIP_OUTPUT) < 5.f && until < 96000) {
			run(1);
			until++;
		}
		forget();
		plug(Wanian::KEEP_INPUT, 0.f);
		long out = 0;
		bool allDropped = true;
		while (volts(Wanian::TRIP_OUTPUT) > 5.f && out < 200000) {
			if (out % 9600 == 4800) {
				const long before = dropped[0] + dropped[3];
				trig(0, 48, 48);
				allDropped = allDropped && dropped[0] + dropped[3] == before + 2 && passed[0] == 0;
				out += 96;
			}
			else {
				run(1);
				out++;
			}
		}
		const float tripLight = light(2 * LANES);
		run(64);
		const float backLight = light(2 * LANES + 1);
		run(480);
		check(until > 0.55 * 48000 && until < 0.7 * 48000 && std::labs(out - 96000) <= 100 && allDropped,
			string::f("with TRIP at 2 s, a mix that asks for everything trips it after %.2f s: TRIP is at 10 V for %.3f s and every trigger is dropped meanwhile", until / 48000.0, out / 48000.0));
		check(backs == 1 && (backSamples == 48 || backSamples == 49) && volts(Wanian::SUPPLY_OUTPUT) > 8.f, string::f("then BACK gives one trigger of a millisecond, and the supply is back (SUPPLY %.2f V ten milliseconds on)", volts(Wanian::SUPPLY_OUTPUT)));
		check(tripLight > 0.8f && backLight > 0.5f, string::f("TRIP's light is on while it is out (%.2f) and BACK's shows the return (%.2f)", tripLight, backLight));
		seconds(1.0);
		const bool outAgain = volts(Wanian::TRIP_OUTPUT) > 5.f && m->shown.tripped && m->shown.tripLeft > 0.f;
		forget();
		plug(Wanian::REFILL_INPUT, 10.f);
		run(48);
		plug(Wanian::REFILL_INPUT, 0.f);
		check(outAgain && volts(Wanian::TRIP_OUTPUT) == 0.f && backs == 1, "under the same mix it trips again, and a pulse at REFILL brings it back at once, with BACK");

		// QUIET
		fresh();
		set(Wanian::QUIET_PARAM, 1.f);
		set(Wanian::SAG_PARAM, 0.6f);
		set(Wanian::RECOVER_PARAM, 0.f);
		plug(Wanian::LEFT_INPUT, 0.f);
		seconds(3.0);
		const float inSilence = volts(Wanian::SUPPLY_OUTPUT);
		plug(Wanian::LEFT_INPUT, 2.5f);
		seconds(3.0);
		check(std::fabs(inSilence - 4.f) < 0.02f && volts(Wanian::SUPPLY_OUTPUT) > 9.99f && m->lights[Wanian::QUIET_LIGHT].getBrightness() == 1.f,
			string::f("with QUIET on its light is lit, silence draws the supply (SUPPLY %.2f V with SAG at 0.6) and a mix at 2.5 V fills it (%.2f V)", inSilence, volts(Wanian::SUPPLY_OUTPUT)));

		// no mix: the triggers draw
		fresh();
		set(Wanian::SAG_PARAM, 1.f);
		set(Wanian::CHANCE_PARAM, 1.f);
		set(Wanian::RANK_PARAM, 0.f);
		plug(Wanian::TRIG_INPUT + 1, 0.f); // lane 1 alone
		trig(0, 48, 2400);
		const float afterOne = volts(Wanian::SUPPLY_OUTPUT);
		forget();
		for (int i = 0; i < 400; i++)
			trig(0, 48, 2952);
		check(std::fabs(afterOne - 7.f) < 0.1f && dropped[0] > 40 && passed[0] > 40, string::f("with no mix a passed trigger takes 0.3 of what is left (SUPPLY %.2f V after one), and sixteen a second starve themselves (%ld of 400 dropped)", afterOne, dropped[0]));

		// polyphony
		fresh();
		set(Wanian::SAG_PARAM, 0.5f);
		set(Wanian::CHANCE_PARAM, 0.f);
		set(Wanian::RANK_PARAM, 1.f);
		plug(Wanian::LEFT_INPUT, 2.5f);
		seconds(4.0);
		plug(Wanian::TRIG_INPUT, 0.f, 3);
		run(8);
		m->inputs[Wanian::TRIG_INPUT].setVoltage(10.f, 1);
		run(8);
		const bool one = volts(Wanian::PASS_OUTPUT, 1) == 10.f && volts(Wanian::PASS_OUTPUT, 0) == 0.f && volts(Wanian::PASS_OUTPUT, 2) == 0.f && volts(Wanian::DROPPED_OUTPUT + 3, 1) == 10.f && volts(Wanian::DROPPED_OUTPUT + 3, 0) == 0.f;
		check(one && m->outputs[Wanian::PASS_OUTPUT].getChannels() == 3 && m->outputs[Wanian::DROPPED_OUTPUT + 3].getChannels() == 3 && m->outputs[Wanian::PASS_OUTPUT + 3].getChannels() == 3,
			"a lane with three channels gives three at OUT and at DROPPED, and a gate on the second channel alone comes out on the second alone");
		m->inputs[Wanian::TRIG_INPUT].setVoltage(0.f, 1);
		unplug(Wanian::TRIG_INPUT);
		run(8);
		check(m->outputs[Wanian::PASS_OUTPUT].getChannels() == 1 && volts(Wanian::PASS_OUTPUT) == 0.f, "and with the cable gone the outputs are one channel at 0 V");

		// a reset
		fresh();
		set(Wanian::SAG_PARAM, 0.5f);
		set(Wanian::TRIP_PARAM, 1.f);
		plug(Wanian::LEFT_INPUT, 5.f);
		seconds(1.0);
		const bool wasOut = volts(Wanian::TRIP_OUTPUT) > 5.f;
		unplug(Wanian::LEFT_INPUT);
		m->onReset();
		run(480);
		check(wasOut && volts(Wanian::TRIP_OUTPUT) == 0.f && volts(Wanian::SUPPLY_OUTPUT) > 9.f, "a reset leaves it full and not tripped");

		// everything at once
		fresh();
		bool sound = true;
		for (int k = 0; k < 4000; k++) {
			for (int i = 0; i < Wanian::INPUTS_LEN; i++)
				plug(i, k % 2 ? 10.f : (k % 7 ? 0.f : -10.f), 1 + k % 5);
			for (int i = 0; i < 5; i++)
				set(Wanian::SAG_PARAM + i, (k % 11) / 10.f);
			set(Wanian::QUIET_PARAM, (k / 500) % 2);
			run(7);
			for (int o = Wanian::PASS_OUTPUT; o < Wanian::OUTPUTS_LEN; o++)
				for (int ch = 0; ch < m->outputs[o].getChannels(); ch++)
					sound = sound && std::isfinite(volts(o, ch)) && volts(o, ch) >= 0.f && volts(o, ch) <= 10.f;
		}
		check(sound && wrong == 0, "10 V pulsing at every jack at once, on up to five channels, with the knobs moving: every output of its own stays between 0 and 10 V, and no trigger comes out of both OUT and DROPPED");

		// put back as it was found
		fresh();
		m->starver.seed(random::u32());
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelWanian = createModel<Wanian, WanianWidget>("Wanian");
