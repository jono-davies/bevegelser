// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Sife: a sieve for a sound's partials. It can afford only so many; the
// loudest get through and the rest do not, and the two come out apart. The
// sieve is in src/sife; this is its panel, screen and jacks.
#include "plugin.hpp"
#include "sife/Sieve.hpp"

namespace {

// A gate is high from 1 V and low again at 0.1 V.
inline bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }
// Straight to 9 V and bent from there, never past 12 V.
inline float bent(float v) {
	const float a = std::fabs(v);
	if (a <= 9.f)
		return v;
	return std::copysign(9.f + 3.f * std::tanh((a - 9.f) / 3.f), v);
}

} // namespace

struct Sife : Module {
	enum ParamId {
		BUDGET_PARAM,
		WEIGH_PARAM,
		EDGE_PARAM,
		GRAIN_PARAM,
		SIZE_PARAM,
		SIDE_PARAM,
		SPARE_PARAM,
		AGAIN_PARAM,
		FADE_PARAM,
		FILL_PARAM,
		DROP_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		IN_L_INPUT,
		IN_R_INPUT,
		SIDE_INPUT,
		BUDGET_INPUT,
		WEIGH_INPUT,
		EDGE_INPUT,
		GRAIN_INPUT,
		DROP_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		KEPT_L_OUTPUT,
		KEPT_R_OUTPUT,
		LOST_L_OUTPUT,
		LOST_R_OUTPUT,
		LOSS_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	// Knobs that say what they come to.
	struct BudgetQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Sife* m = dynamic_cast<Sife*>(module);
			const int all = (m ? m->machine.latency() : 1024) + 2;
			const int afford = clamp((int) std::lround(std::pow((float) all, clamp(getValue(), 0.f, 1.f))), 1, all);
			return string::f("%d of %d partials", afford, all);
		}
	};
	struct SizeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Sife* m = dynamic_cast<Sife*>(module);
			const float rate = m && m->rate > 1000.f ? m->rate : 48000.f;
			const int mult = rate >= 170000.f ? 4 : (rate >= 85000.f ? 2 : 1);
			const int n = (256 << clamp((int) std::round(getValue()), 0, sife::SIZES - 1)) * mult;
			return string::f("%.0f ms", 1000.f * (float) n / rate);
		}
	};
	struct FadeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v >= sife::NEVER)
				return "Never";
			const float t = sife::fadeTime(v);
			return t < 1.f ? string::f("%.0f ms", 1000.f * t) : string::f("%.1f s", t);
		}
	};

	sife::Sieve machine;
	float rate = 0.f;
	bool dropWas = false;
	// for the screen, copied every 256 samples
	float shownKept[sife::BANDS] = {}, shownLost[sife::BANDS] = {};
	float shownLoss = 0.f;
	int shownPartials = 1026, shownAfforded = 32, shownLate = 1024;
	bool shownDropped = false, shownHeld = false;
	int tick = 0;

	Sife() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<BudgetQuantity>(BUDGET_PARAM, 0.f, 1.f, 0.5f, "Budget: how many of the loudest partials get through");
		configParam(WEIGH_PARAM, 0.f, 1.f, 0.5f, "Weigh: which partials count for most, the low or the high", "%", 0.f, 100.f);
		configParam(EDGE_PARAM, 0.f, 1.f, 0.f, "Edge: hard, a partial gets through or it does not, to soft", "%", 0.f, 100.f);
		configParam(GRAIN_PARAM, 0.f, 1.f, 0.f, "Grain: how coarsely the loudness of each partial that gets through is written down", "%", 0.f, 100.f);
		configParam<SizeQuantity>(SIZE_PARAM, 0.f, sife::SIZES - 1.f, 2.f, "Size: how long a moment is, which is also how late the outputs are")->snapEnabled = true;
		configParam(SIDE_PARAM, 0.f, 2.f, 1.f, "Side: how loud the sound at SIDE is reckoned when it bids for the budget", "%", 0.f, 100.f);
		configParam(SPARE_PARAM, 0.f, 1.f, 0.f, "Spare: how much of what did not get through is let through after all", "%", 0.f, 100.f);
		configParam(AGAIN_PARAM, 0.f, 1.f, 0.f, "Again: how much of what got through goes round to be sieved again", "%", 0.f, 100.f);
		configParam<FadeQuantity>(FADE_PARAM, 0.f, 1.f, 1.f, "Fade: how long a held moment takes to die away");
		configSwitch(FILL_PARAM, 0.f, 1.f, 0.f, "A dropped moment is filled by", {"Nothing (a gap)", "The last moment, ringing on"});
		configButton(DROP_PARAM, "Drop: while held, nothing gets through");
		configInput(IN_L_INPUT, "Left");
		configInput(IN_R_INPUT, "Right");
		configInput(SIDE_INPUT, "Side: a sound that bids for the same budget and is not heard");
		configInput(BUDGET_INPUT, "Budget CV");
		configInput(WEIGH_INPUT, "Weigh CV");
		configInput(EDGE_INPUT, "Edge CV");
		configInput(GRAIN_INPUT, "Grain CV");
		configInput(DROP_INPUT, "Drop (gate): while high, nothing gets through");
		configOutput(KEPT_L_OUTPUT, "Kept, left: what got through");
		configOutput(KEPT_R_OUTPUT, "Kept, right");
		configOutput(LOST_L_OUTPUT, "Lost, left: what did not get through");
		configOutput(LOST_R_OUTPUT, "Lost, right");
		configOutput(LOSS_OUTPUT, "Loss: how much of the sound's power did not get through, 0 to 10 V");
		configBypass(IN_L_INPUT, KEPT_L_OUTPUT);
		configBypass(IN_R_INPUT, KEPT_R_OUTPUT);
	}

	void onReset() override { stillAll(); }

	// Everything stops and the sieve is emptied.
	void stillAll() {
		machine.reset();
		dropWas = false;
		for (int b = 0; b < sife::BANDS; b++)
			shownKept[b] = shownLost[b] = 0.f;
		shownLoss = 0.f;
		shownDropped = shownHeld = false;
	}

	void onSampleRateChange() override {
		rate = APP->engine->getSampleRate();
		machine.setRate(rate);
	}

	// A knob and the jack under it: 10 V is the whole knob.
	float knob(int param, int input) { return clamp(params[param].getValue() + inputs[input].getVoltage() * 0.1f, 0.f, 1.f); }

	void process(const ProcessArgs& args) override {
		if (args.sampleRate != rate) {
			rate = args.sampleRate;
			machine.setRate(rate);
		}
		sife::Knobs k;
		k.budget = knob(BUDGET_PARAM, BUDGET_INPUT);
		k.weigh = knob(WEIGH_PARAM, WEIGH_INPUT);
		k.edge = knob(EDGE_PARAM, EDGE_INPUT);
		k.grain = knob(GRAIN_PARAM, GRAIN_INPUT);
		k.size = clamp((int) std::round(params[SIZE_PARAM].getValue()), 0, sife::SIZES - 1);
		k.side = params[SIDE_PARAM].getValue();
		k.spare = params[SPARE_PARAM].getValue();
		k.again = params[AGAIN_PARAM].getValue();
		k.fade = params[FADE_PARAM].getValue();
		k.hold = params[FILL_PARAM].getValue() > 0.5f;

		dropWas = inputs[DROP_INPUT].isConnected() && high(dropWas, inputs[DROP_INPUT].getVoltage());
		const bool drop = dropWas || params[DROP_PARAM].getValue() > 0.5f;

		const float l = inputs[IN_L_INPUT].getVoltageSum();
		const float r = inputs[IN_R_INPUT].isConnected() ? inputs[IN_R_INPUT].getVoltageSum() : l;
		sife::Heard h;
		machine.process(l, r, inputs[SIDE_INPUT].getVoltageSum(), inputs[SIDE_INPUT].isConnected(), drop, k, h);

		// With no cable at a right output, the left is the two sides together.
		if (outputs[KEPT_R_OUTPUT].isConnected()) {
			outputs[KEPT_L_OUTPUT].setVoltage(bent(h.keptL));
			outputs[KEPT_R_OUTPUT].setVoltage(bent(h.keptR));
		}
		else
			outputs[KEPT_L_OUTPUT].setVoltage(bent(0.5f * (h.keptL + h.keptR)));
		if (outputs[LOST_R_OUTPUT].isConnected()) {
			outputs[LOST_L_OUTPUT].setVoltage(bent(h.lostL));
			outputs[LOST_R_OUTPUT].setVoltage(bent(h.lostR));
		}
		else
			outputs[LOST_L_OUTPUT].setVoltage(bent(0.5f * (h.lostL + h.lostR)));
		outputs[LOSS_OUTPUT].setVoltage(10.f * h.loss);

		if (++tick >= 256) {
			tick = 0;
			for (int b = 0; b < sife::BANDS; b++) {
				shownKept[b] = machine.shownKept[b];
				shownLost[b] = machine.shownLost[b];
			}
			shownLoss = h.loss;
			shownPartials = machine.partials;
			shownAfforded = machine.afforded;
			shownLate = machine.latency();
			shownDropped = drop;
			shownHeld = drop && k.hold;
		}
	}
};

namespace {

// Where things sit, in pixels (the panel is 420 by 380, 28 HP). The screen
// under the title; eight columns under it. A row of knobs, a row of CV jacks
// and what a drop does, and the jacks at the foot.
inline float cx(int i) { return 35.f + 50.f * (float) i; }
const float R1 = 162.f, R2 = 216.f, R3 = 274.f, R4 = 332.f;
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 392.f, SCREEN_H = 86.f;

struct SifeScreen : TransparentWidget {
	Sife* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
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

		// The sound from low (left) to high (right), a post for each band: what got through stands up
		// from the line in bone, and what did not hangs down from it in red. 60 dB from top to line.
		const float x0 = 10.f, width = w - 20.f, mid = 50.f, up = 40.f, down = 22.f;
		const float each = width / (float) sife::BANDS;
		auto tall = [](float volts) {
			const float db = 20.f * std::log10(std::max(volts, 1e-6f) / 10.f); // against 10 V
			return clamp(1.f + db / 60.f, 0.f, 1.f);
		};
		for (int pass = 0; pass < 2; pass++) {
			nvgBeginPath(vg);
			for (int b = 0; b < sife::BANDS; b++) {
				// in the browser, a made-up sound: a falling spectrum with the quiet bands lost
				float kept = 0.f, lost = 0.f;
				if (module) {
					kept = module->shownKept[b];
					lost = module->shownLost[b];
				}
				else {
					const float v = 6.f * std::pow(0.93f, (float) b) * (0.55f + 0.45f * std::sin(0.9f * (float) b) * std::sin(0.37f * (float) b));
					(b % 3 == 0 || b < 12 ? kept : lost) = std::fabs(v);
				}
				const float t = tall(pass ? lost : kept);
				if (t <= 0.f)
					continue;
				if (pass == 0)
					nvgRect(vg, x0 + each * (float) b, mid - up * t, each - 1.f, up * t);
				else
					nvgRect(vg, x0 + each * (float) b, mid + 1.f, each - 1.f, down * t);
			}
			nvgFillColor(vg, pass ? blood : bone);
			nvgFill(vg);
		}
		nvgBeginPath(vg);
		nvgRect(vg, x0, mid, width - 1.f, 1.f);
		nvgFillColor(vg, rule);
		nvgFill(vg);

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 5.4f);
			nvgTextLetterSpacing(vg, 0.7f);
			std::string left = "32 OF 1026 PARTIALS GET THROUGH", right = "21 MS LATE";
			if (module) {
				if (module->shownDropped)
					left = module->shownHeld ? "DROPPED: THE LAST MOMENT RINGS ON" : "DROPPED";
				else
					left = string::f("%d OF %d PARTIALS GET THROUGH: %d%% OF THE POWER LOST", module->shownAfforded, module->shownPartials, (int) std::round(100.f * module->shownLoss));
				right = string::f("%.0f MS LATE", 1000.f * (float) module->shownLate / std::max(1000.f, module->rate));
			}
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, module && module->shownDropped ? blood : bone);
			nvgText(vg, x0, h - 6.f, left.c_str(), NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, ash);
			nvgText(vg, w - 10.f, h - 6.f, right.c_str(), NULL);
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

struct SifeLabels : TransparentWidget {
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
				const float x = 0.5f * (cx(3) + cx(4)) - w / 2.f, y = R3 - 6.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "SIFE", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "PARTIAL SIEVE", NULL);

		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgFillColor(vg, bone);
		static const char* const top[8] = {"BUDGET", "WEIGH", "EDGE", "GRAIN", "SIZE", "SIDE", "SPARE", "AGAIN"};
		for (int i = 0; i < 8; i++)
			nvgText(vg, cx(i) + 0.75f, R1 - 18.f, top[i], NULL);
		nvgText(vg, cx(5) + 0.75f, R2 - 18.f, "FILL", NULL);
		nvgText(vg, cx(6) + 0.75f, R2 - 18.f, "FADE", NULL);
		nvgText(vg, cx(7) + 0.75f, R2 - 18.f, "DROP", NULL);
		nvgText(vg, cx(0) + 0.75f, R4 - 17.f, "IN L", NULL);
		nvgText(vg, cx(1) + 0.75f, R4 - 17.f, "IN R", NULL);
		nvgText(vg, cx(2) + 0.75f, R4 - 17.f, "SIDE", NULL);
		// the jacks under the knobs, and the gate under the button
		nvgFillColor(vg, ash);
		for (int i = 0; i < 4; i++)
			nvgText(vg, cx(i) + 0.75f, R2 - 18.f, top[i], NULL);
		nvgText(vg, cx(7) + 0.75f, R3 - 17.f, "DROP", NULL);
		nvgFontSize(vg, 4.8f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, cx(5) + 6.f, R2 - 5.f, "HOLD", NULL);
		nvgText(vg, cx(5) + 6.f, R2 + 5.f, "GAP", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const outs[5] = {"KEPT L", "KEPT R", "LOST L", "LOST R", "LOSS"};
		for (int i = 0; i < 5; i++)
			nvgText(vg, cx(3 + i) + 0.6f, R4 - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct SifeWidget : ModuleWidget {
	SifeWidget(Sife* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Sife.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		SifeLabels* labels = new SifeLabels;
		labels->box.size = box.size;
		addChild(labels);

		SifeScreen* screen = new SifeScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		for (int i = 0; i < 8; i++)
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(cx(i), R1), module, Sife::BUDGET_PARAM + i));
		for (int i = 0; i < 4; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(cx(i), R2), module, Sife::BUDGET_INPUT + i));
		addParam(createParamCentered<CKSS>(Vec(cx(5) - 6.f, R2), module, Sife::FILL_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(cx(6), R2), module, Sife::FADE_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(cx(7), R2), module, Sife::DROP_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(cx(7), R3), module, Sife::DROP_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(cx(0), R4), module, Sife::IN_L_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(cx(1), R4), module, Sife::IN_R_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(cx(2), R4), module, Sife::SIDE_INPUT));
		for (int i = 0; i < 5; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(cx(3 + i), R4), module, Sife::KEPT_L_OUTPUT + i));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Sife* m = dynamic_cast<Sife*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Sife* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to sife-selftest.log in the Rack user folder.
void SifeWidget::selfTest(Sife* m) {
	FILE* log = std::fopen(asset::user("sife-selftest.log").c_str(), "w");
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
	Module::ProcessArgs args;
	args.sampleRate = 48000.f;
	args.sampleTime = 1.f / 48000.f;
	args.frame = 0;
	unsigned int seed = 7;
	auto noise = [&]() {
		seed = seed * 1664525u + 1013904223u;
		return (float) (seed >> 8) / 8388608.f - 1.f;
	};
	auto set = [&](int param, float value) { m->params[param].setValue(value); };
	auto plug = [&](int input, float volts) {
		m->inputs[input].channels = 1;
		m->inputs[input].setVoltage(volts);
	};
	auto text = [&](int param) { return m->paramQuantities[param]->getDisplayValueString(); };
	auto fresh = [&]() {
		for (int i = 0; i < Sife::INPUTS_LEN; i++) {
			m->inputs[i].channels = 0;
			m->inputs[i].setVoltage(0.f);
		}
		for (int p = 0; p < Sife::PARAMS_LEN; p++)
			m->params[p].setValue(m->paramQuantities[p]->getDefaultValue());
		for (int o = 0; o < Sife::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		// let the sieve settle on the frame as it comes, then empty it
		m->rate = 48000.f;
		m->machine.setRate(48000.f);
		for (int i = 0; i < 3 * sife::MOST; i++)
			m->process(args);
		m->stillAll();
		seed = 7;
	};
	bool finite = true;
	// Runs a sound through for `len` samples. Gives the power of each output over the last half, how
	// far KEPT and LOST together are from the input `late` samples before, and the largest output.
	struct Got { double keptL, keptR, lostL, lostR, in, worst, top; float loss; };
	auto run = [&](int len, bool right, bool side, float volts = 3.f, int late = 1024, int stop = 1 << 30) {
		Got g = {0., 0., 0., 0., 0., 0., 0., 0.f};
		std::vector<float> was(len, 0.f);
		m->inputs[Sife::IN_L_INPUT].channels = 1;
		m->inputs[Sife::IN_R_INPUT].channels = right ? 1 : 0;
		m->inputs[Sife::SIDE_INPUT].channels = side ? 1 : 0;
		for (int i = 0; i < len; i++) {
			const float x = i < stop ? volts * noise() : 0.f;
			was[i] = x;
			m->inputs[Sife::IN_L_INPUT].setVoltage(x);
			m->inputs[Sife::IN_R_INPUT].setVoltage(right ? -x : 0.f);
			m->inputs[Sife::SIDE_INPUT].setVoltage(side ? 5.f * noise() : 0.f);
			m->process(args);
			args.frame++;
			const float kl = m->outputs[Sife::KEPT_L_OUTPUT].getVoltage(), ll = m->outputs[Sife::LOST_L_OUTPUT].getVoltage();
			for (int o = 0; o < Sife::OUTPUTS_LEN; o++) {
				finite = finite && std::isfinite(m->outputs[o].getVoltage());
				g.top = std::max(g.top, (double) std::fabs(m->outputs[o].getVoltage()));
			}
			if (i >= len / 2) {
				g.keptL += kl * kl;
				g.lostL += ll * ll;
				g.keptR += std::pow(m->outputs[Sife::KEPT_R_OUTPUT].getVoltage(), 2.f);
				g.lostR += std::pow(m->outputs[Sife::LOST_R_OUTPUT].getVoltage(), 2.f);
				g.in += x * x;
				g.worst = std::max(g.worst, (double) std::fabs(kl + ll - was[i - late]));
			}
		}
		g.loss = m->outputs[Sife::LOSS_OUTPUT].getVoltage();
		return g;
	};
	const int LEN = 24000;

	// what the knobs say
	fresh();
	check(text(Sife::BUDGET_PARAM) == "32 of 1026 partials" && text(Sife::SIZE_PARAM) == "21 ms" && text(Sife::FADE_PARAM) == "Never", "BUDGET, SIZE and FADE say what they come to (" + text(Sife::BUDGET_PARAM) + "; " + text(Sife::SIZE_PARAM) + "; " + text(Sife::FADE_PARAM) + ")");
	set(Sife::FADE_PARAM, 0.49f);
	set(Sife::SIZE_PARAM, 4.f);
	check(text(Sife::FADE_PARAM) == "1.0 s" && text(Sife::SIZE_PARAM) == "85 ms", "and so when turned (" + text(Sife::FADE_PARAM) + "; " + text(Sife::SIZE_PARAM) + ")");

	// the two outputs
	fresh();
	Got a = run(LEN, true, false);
	check(a.worst < 1e-4 && a.keptL > 0.01 * a.in && a.lostL > 0.01 * a.in, string::f("as it comes: KEPT L and LOST L both carry sound, and together are IN L of 1024 samples before (off by %.1e V at most)", a.worst));
	check(std::fabs(a.keptR - a.keptL) < 0.05 * a.keptL && std::fabs(a.lostR - a.lostL) < 0.05 * a.lostL && a.loss > 1.f && a.loss < 10.f, string::f("the right side carries as much, and LOSS is between its ends (%.2f V)", a.loss));
	fresh();
	set(Sife::BUDGET_PARAM, 1.f);
	Got full = run(LEN, true, false);
	check(full.lostL < 1e-8 * full.in && full.loss < 0.01f, "BUDGET at the top: nothing is lost and LOSS is 0 V");
	fresh();
	Got mono = run(LEN, false, false);
	check(std::fabs(mono.keptR - mono.keptL) < 1e-6 * mono.in, "with no cable at IN R, IN L goes to both sides");
	fresh();
	m->outputs[Sife::KEPT_R_OUTPUT].channels = 0;
	m->outputs[Sife::LOST_R_OUTPUT].channels = 0;
	Got summed = run(LEN, true, false);
	check(summed.keptL < 1e-8 * summed.in && summed.lostL < 1e-8 * summed.in, "with no cable at the right outputs, the left ones are the two sides together (which here cancel)");

	// the jacks under the knobs
	fresh();
	set(Sife::BUDGET_PARAM, 0.f);
	plug(Sife::BUDGET_INPUT, 10.f);
	Got cv = run(LEN, true, false);
	check(cv.lostL < 1e-8 * cv.in, "10 V at BUDGET's jack is the whole knob");
	static const int shaped[3] = {Sife::WEIGH_PARAM, Sife::EDGE_PARAM, Sife::GRAIN_PARAM};
	static const int jacks[3] = {Sife::WEIGH_INPUT, Sife::EDGE_INPUT, Sife::GRAIN_INPUT};
	static const char* const names[3] = {"WEIGH", "EDGE", "GRAIN"};
	for (int i = 0; i < 3; i++) {
		fresh();
		set(shaped[i], 0.f);
		Got low = run(LEN, true, false);
		fresh();
		set(shaped[i], 1.f);
		Got top = run(LEN, true, false);
		fresh();
		set(shaped[i], 0.f);
		plug(jacks[i], 10.f);
		Got byJack = run(LEN, true, false);
		check(std::fabs(byJack.keptL - top.keptL) < 1e-6 * top.in && std::fabs(top.keptL - low.keptL) > 0.01 * low.keptL, string::f("%s: the knob changes what gets through, and 10 V at its jack is the whole knob", names[i]));
	}

	// SIDE
	fresh();
	set(Sife::BUDGET_PARAM, 0.8f);
	Got alone = run(LEN, true, false);
	fresh();
	set(Sife::BUDGET_PARAM, 0.8f);
	Got rival = run(LEN, true, true);
	check(rival.lostL > 1.5 * alone.lostL, string::f("a sound at SIDE takes budget: more is lost (%.3f V against %.3f V)", std::sqrt(rival.lostL / 12000.), std::sqrt(alone.lostL / 12000.)));
	fresh();
	set(Sife::BUDGET_PARAM, 0.8f);
	set(Sife::SIDE_PARAM, 0.f);
	Got deaf = run(LEN, true, true);
	check(std::fabs(deaf.lostL - alone.lostL) < 0.02 * alone.lostL, "with the SIDE knob at nothing it takes none");

	// SIZE
	fresh();
	set(Sife::SIZE_PARAM, 0.f);
	run(4096, true, false);
	Got small = run(LEN, true, false, 3.f, 256);
	check(small.worst < 1e-4, "SIZE at the bottom: the outputs are 256 samples late, and the two still add back");

	// SPARE
	fresh();
	set(Sife::SPARE_PARAM, 1.f);
	Got spared = run(LEN, true, false);
	check(spared.lostL < 1e-8 * spared.in && spared.worst < 1e-4 && std::fabs(spared.keptL - spared.in) < 0.02 * spared.in && spared.loss < 0.01f, "SPARE at the top: KEPT is the whole sound, and nothing is at LOST");

	// AGAIN
	fresh();
	Got stopped = run(LEN, true, false, 3.f, 1024, 6000);
	fresh();
	set(Sife::AGAIN_PARAM, 0.9f);
	Got round = run(LEN, true, false, 3.f, 1024, 6000);
	check(stopped.keptL < 1e-10 && round.keptL > 1e-4, string::f("AGAIN: after the sound stops, what got through still goes round (%.4f V, and nothing without)", std::sqrt(round.keptL / 12000.)));

	// DROP, FILL and FADE
	fresh();
	plug(Sife::DROP_INPUT, 10.f);
	Got gap = run(LEN, true, false);
	check(gap.keptL < 1e-8 * gap.in && gap.loss > 9.99f && std::fabs(gap.lostL - gap.in) < 0.05 * gap.in, "a gate at DROP: nothing at KEPT, all of it at LOST, and LOSS at 10 V");
	fresh();
	set(Sife::DROP_PARAM, 1.f);
	Got button = run(LEN, true, false);
	check(button.keptL < 1e-8 * button.in, "and so with the button");
	fresh();
	set(Sife::FILL_PARAM, 1.f);
	run(12000, true, false);
	plug(Sife::DROP_INPUT, 10.f);
	Got held = run(LEN, true, false);
	check(held.keptL > 0.001 * held.in, string::f("FILL at HOLD: a dropped stretch has sound at KEPT (%.3f V)", std::sqrt(held.keptL / 12000.)));
	fresh();
	set(Sife::FILL_PARAM, 1.f);
	set(Sife::FADE_PARAM, 0.f);
	run(12000, true, false);
	plug(Sife::DROP_INPUT, 10.f);
	Got faded = run(LEN, true, false);
	check(faded.keptL < 1e-6 * held.keptL, "FADE at the bottom: the held moment is gone within a quarter of a second");

	// loud, and everything at its ends
	fresh();
	set(Sife::BUDGET_PARAM, 1.f);
	Got loud = run(LEN, true, false, 40.f);
	check(loud.top <= 12.f && loud.top > 11.f, string::f("a sound far too loud: the outputs are bent and do not pass 12 V (%.2f V)", loud.top));
	finite = true;
	double top = 0.;
	for (int pass = 0; pass < 2; pass++) {
		fresh();
		for (int p = 0; p < Sife::PARAMS_LEN; p++)
			set(p, pass ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		set(Sife::DROP_PARAM, 0.f);
		for (int i = Sife::BUDGET_INPUT; i <= Sife::GRAIN_INPUT; i++)
			plug(i, pass ? 12.f : -12.f);
		for (int part = 0; part < 6; part++) {
			plug(Sife::DROP_INPUT, part % 3 == 2 ? 10.f : 0.f);
			top = std::max(top, run(8000, true, true, 12.f).top);
		}
	}
	check(finite && top <= 12.f, string::f("every knob and jack at its ends: every output a number within 12 V (%.2f V)", top));

	// leave it as it came
	fresh();
	for (int i = 0; i < Sife::INPUTS_LEN; i++)
		m->inputs[i].channels = 0;
	for (int o = 0; o < Sife::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->rate = 0.f;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelSife = createModel<Sife, SifeWidget>("Sife");
