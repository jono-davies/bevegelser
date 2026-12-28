// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Wóh: a small stereo memory that goes wrong in time and in tune. Five of
// its address lines can be made to stick, each a note value of the span it
// holds; its clock falls by fifths and octaves; its bits thin; and loudness
// drains a supply that sets those off by itself. The machine itself is in
// woh/Machine.
#include "plugin.hpp"
#include "woh/Machine.hpp"
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

std::string timeText(float seconds) {
	if (seconds < 0.01f)
		return string::f("%.1f ms", 1000.f * seconds);
	if (seconds < 1.f)
		return string::f("%.0f ms", 1000.f * seconds);
	return string::f("%.1f s", seconds);
}

const char* const LINE_NAMES[woh::LINES] = {"1/2", "1/4", "1/8", "1/16", "1/32"};

} // namespace

struct Woh : Module {
	enum ParamId {
		SPAN_PARAM, RATE_PARAM, STARVE_PARAM, RECOVER_PARAM, DRIFT_PARAM, BITS_PARAM, LOOP_PARAM, LEAK_PARAM, MIX_PARAM,
		WINDOW_PARAM, TONE_PARAM, LAND_PARAM,
		LINE_PARAM, HOLD_PARAM = LINE_PARAM + woh::LINES,
		PARAMS_LEN
	};
	enum InputId {
		IN_L_INPUT, IN_R_INPUT, CLOCK_INPUT, RESET_INPUT, SIDE_INPUT, SUPPLY_INPUT,
		RATE_INPUT, STARVE_INPUT, BITS_INPUT, LOOP_INPUT, MIX_INPUT,
		LINE_INPUT, HOLD_INPUT = LINE_INPUT + woh::LINES,
		INPUTS_LEN
	};
	enum OutputId { OUT_L_OUTPUT, OUT_R_OUTPUT, SLICE_OUTPUT, FAULT_OUTPUT, CRASH_OUTPUT, SUPPLY_OUTPUT, PITCH_OUTPUT, OUTPUTS_LEN };
	enum LightId { LINE_LIGHT, HOLD_LIGHT = LINE_LIGHT + woh::LINES, CRASH_LIGHT, LIGHTS_LEN };

	struct SpanQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Woh* m = static_cast<Woh*>(module);
			const float v = getValue();
			const int pulses = woh::pulsesOf(v);
			if (m && m->inputs[CLOCK_INPUT].isConnected())
				return string::f("%d pulse%s of the clock", pulses, pulses == 1 ? "" : "s");
			return timeText(woh::spanOf(v)) + string::f(", or %d pulse%s of a clock", pulses, pulses == 1 ? "" : "s");
		}
	};
	struct RateQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Woh* m = static_cast<Woh*>(module);
			const float v = getValue();
			if (m && m->params[LAND_PARAM].getValue() > 0.5f)
				return v > -0.005f ? "full" : string::f("%.2f octaves down", -v);
			static const char* const NAMES[woh::STEPS] = {"full", "a fifth down", "an octave down", "an octave and a fifth down", "two octaves down"};
			return NAMES[woh::nearestStep(v)];
		}
	};
	struct StarveQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "none: the supply is never drained";
			return string::f("%.0f%%: a sound of %.1f V empties the supply", 100.f * v, woh::LOUD / (1.5f * v));
		}
	};
	struct RecoverQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return timeText(woh::recoverOf(getValue())); }
	};
	struct DriftQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "none";
			return string::f("%.0f cents either way", 100.f * v);
		}
	};
	struct BitsQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const int bits = (int) std::lround(getValue());
			if (bits >= 16)
				return "16 bits: whole";
			return string::f("%d bits", bits);
		}
	};
	struct LeakQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			int unlike = 0;
			for (int k = 0; k < woh::LINES; k++)
				unlike += v > woh::leakAt(k);
			if (unlike == 0)
				return "none: the two sides stick alike";
			if (unlike == 1)
				return "the 1/32 line sticks unlike on the two sides";
			if (unlike == woh::LINES)
				return "every line sticks unlike on the two sides";
			return string::f("the 1/32 to %s lines stick unlike on the two sides", LINE_NAMES[woh::LINES - unlike]);
		}
	};
	struct WindowQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Woh* m = static_cast<Woh*>(module);
			const float v = getValue();
			if (v < 0.005f)
				return "none: slices meet with a click";
			if (!m || m->rate <= 0.f)
				return string::f("%.0f%% of the shortest slice", 20.f * v);
			const float slice = (float) m->machine.length() / (float) woh::SLICES / m->rate / std::max(0.05f, m->machine.ratioNow());
			return string::f("%.0f%% of the shortest slice: ", 20.f * v) + timeText(0.2f * v * slice);
		}
	};
	struct ToneQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "filtered: what a low clock cannot carry is held back";
			if (v > 0.995f)
				return "raw: it is left in, and folds";
			return string::f("%.0f%% raw", 100.f * v);
		}
	};

	woh::Machine machine;
	woh::Controls controls;
	woh::Output out;

	bool stuck[woh::LINES] = {}; // by the buttons
	bool weak[woh::LINES] = {};
	bool hold = false;

	float rate = 0.f;
	bool buttonWas[woh::LINES + 1] = {};
	bool gate[woh::LINES + 1] = {};
	int clockGate = -1, resetGate = -1; // the trigger jacks as last seen: -1 before they have been
	dsp::PulseGenerator slicePulse, crashPulse;
	float crashShown = 0.f;
	int lightDivider = 0, controlDivider = 0;

	Woh() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<SpanQuantity>(SPAN_PARAM, 0.f, 1.f, 0.4872f, "Span: how much the memory holds, once round. Counted in pulses with a cable at CLOCK, a time with none");
		configParam<RateQuantity>(RATE_PARAM, -2.f, 0.f, 0.f, "Rate: the machine's clock. What is in the memory falls in pitch with it and takes as much longer to go round");
		configParam<StarveQuantity>(STARVE_PARAM, 0.f, 1.f, 0.f, "Starve: how hard loudness drains the supply");
		configParam<RecoverQuantity>(RECOVER_PARAM, 0.f, 1.f, 0.5f, "Recover: how long the supply takes to come back");
		configParam<DriftQuantity>(DRIFT_PARAM, 0.f, woh::DRIFT_MOST, 0.15f, "Drift: how far the pitch of a repeat wanders, not alike on the two sides");
		configParam<BitsQuantity>(BITS_PARAM, woh::BITS_LEAST, woh::BITS_MOST, woh::BITS_MOST, "Bits: how many the memory keeps of each sample");
		configParam(LOOP_PARAM, 0.f, 1.f, 0.f, "Loop: how much of what is read is written back", "%", 0.f, 100.f);
		configParam<LeakQuantity>(LEAK_PARAM, 0.f, 1.f, 0.25f, "Leak: how unlike the two sides stick");
		configParam(MIX_PARAM, 0.f, 1.f, 1.f, "Mix: what comes in against what the memory gives back", "% memory", 0.f, 100.f);
		configParam<WindowQuantity>(WINDOW_PARAM, 0.f, 1.f, 0.25f, "Window: the fade where two slices meet");
		configParam<ToneQuantity>(TONE_PARAM, 0.f, 1.f, 0.f, "Tone: whether a filter follows the clock down");
		configSwitch(LAND_PARAM, 0.f, 1.f, 0.f, "Land: where the clock can come to rest", {"Steps: a fifth, an octave, an octave and a fifth, two octaves", "Free: anywhere, and it slides there"});
		paramQuantities[LAND_PARAM]->randomizeEnabled = false;
		for (int k = 0; k < woh::LINES; k++) {
			configButton(LINE_PARAM + k, string::f("The %s line: press and it sticks, press again and it is free. Right-click to make it weak", LINE_NAMES[k]));
			paramQuantities[LINE_PARAM + k]->randomizeEnabled = false;
			configInput(LINE_INPUT + k, string::f("The %s line: a gate, and it is stuck while the gate is high", LINE_NAMES[k]));
		}
		configButton(HOLD_PARAM, "Hold: nothing more is written to the memory");
		paramQuantities[HOLD_PARAM]->randomizeEnabled = false;
		configInput(HOLD_INPUT, "Hold: a gate, and nothing is written while it is high");
		configInput(IN_L_INPUT, "Left (both sides when the right has no cable)");
		configInput(IN_R_INPUT, "Right");
		configInput(CLOCK_INPUT, "Clock: SPAN is so many of its pulses");
		configInput(RESET_INPUT, "Reset: a trigger, and the writer is at the start of the memory");
		configInput(SIDE_INPUT, "Side: with a cable here it is this the supply listens to, and not what comes in");
		configInput(SUPPLY_INPUT, "Supply: 0 to 10 V taken away from the supply, 10 V all of it");
		configInput(RATE_INPUT, "Rate CV: 1 V/oct, added to the knob");
		configInput(STARVE_INPUT, "Starve CV: 0 to 10 V across the knob, added to it");
		configInput(BITS_INPUT, "Bits CV: 0 to 10 V across the knob, added to it");
		configInput(LOOP_INPUT, "Loop CV: 0 to 10 V across the knob, added to it");
		configInput(MIX_INPUT, "Mix CV: 0 to 10 V across the knob, added to it");
		configOutput(OUT_L_OUTPUT, "Left (both sides when the right has no cable)");
		configOutput(OUT_R_OUTPUT, "Right");
		configOutput(SLICE_OUTPUT, "Slice: a trigger each time a repeat begins");
		configOutput(FAULT_OUTPUT, "Fault: a gate while any line is stuck");
		configOutput(CRASH_OUTPUT, "Crash: a trigger when the machine locks up");
		configOutput(SUPPLY_OUTPUT, "Supply: how much is left, 0 to 10 V");
		configOutput(PITCH_OUTPUT, "Pitch: how far the clock has fallen, 1 V/oct: 0 V full, -1 V an octave down");
		configBypass(IN_L_INPUT, OUT_L_OUTPUT);
		configBypass(IN_R_INPUT, OUT_R_OUTPUT);
		machine.reset(random::u32());
	}

	void onReset() override {
		for (int k = 0; k < woh::LINES; k++)
			stuck[k] = weak[k] = false;
		hold = false;
		clockGate = resetGate = -1;
		controlDivider = 0;
		machine.reset(random::u32());
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		machine.setRate(rate);
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		int s = 0, w = 0;
		for (int k = 0; k < woh::LINES; k++) {
			s |= stuck[k] ? 1 << k : 0;
			w |= weak[k] ? 1 << k : 0;
		}
		json_object_set_new(root, "stuck", json_integer(s));
		json_object_set_new(root, "weak", json_integer(w));
		json_object_set_new(root, "hold", json_boolean(hold));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* j = json_object_get(root, "stuck");
		if (j && json_is_integer(j))
			for (int k = 0; k < woh::LINES; k++)
				stuck[k] = (json_integer_value(j) >> k) & 1;
		j = json_object_get(root, "weak");
		if (j && json_is_integer(j))
			for (int k = 0; k < woh::LINES; k++)
				weak[k] = (json_integer_value(j) >> k) & 1;
		j = json_object_get(root, "hold");
		if (j)
			hold = json_is_true(j);
	}

	// a knob with the jack under it: 10 V covers the knob
	float knob(int param, int input) { return clamp(params[param].getValue() + inputs[input].getVoltage() * 0.1f, 0.f, 1.f); }

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			machine.setRate(rate);
		}

		// the buttons: each press turns its line, or HOLD, about
		for (int k = 0; k <= woh::LINES; k++) {
			const bool pressed = params[LINE_PARAM + k].getValue() > 0.5f;
			if (pressed && !buttonWas[k]) {
				if (k < woh::LINES)
					stuck[k] = !stuck[k];
				else
					hold = !hold;
			}
			buttonWas[k] = pressed;
		}

		if (--controlDivider <= 0) {
			controlDivider = 8;
			woh::Controls& c = controls;
			for (int k = 0; k <= woh::LINES; k++)
				gate[k] = inputs[LINE_INPUT + k].isConnected() && high(gate[k], inputs[LINE_INPUT + k].getVoltage());
			for (int k = 0; k < woh::LINES; k++) {
				c.stuck[k] = stuck[k] || gate[k];
				c.weak[k] = weak[k];
			}
			c.hold = hold || gate[woh::LINES];
			c.clocked = inputs[CLOCK_INPUT].isConnected();
			c.pulses = woh::pulsesOf(params[SPAN_PARAM].getValue());
			c.seconds = woh::spanOf(params[SPAN_PARAM].getValue());
			c.rate = clamp(params[RATE_PARAM].getValue() + inputs[RATE_INPUT].getVoltage(), -2.f, 0.f);
			c.free = params[LAND_PARAM].getValue() > 0.5f;
			c.starve = knob(STARVE_PARAM, STARVE_INPUT);
			c.recover = woh::recoverOf(params[RECOVER_PARAM].getValue());
			c.drift = params[DRIFT_PARAM].getValue();
			c.bits = clamp(params[BITS_PARAM].getValue() + inputs[BITS_INPUT].getVoltage() * 0.1f * (woh::BITS_MOST - woh::BITS_LEAST), woh::BITS_LEAST, woh::BITS_MOST);
			c.loop = knob(LOOP_PARAM, LOOP_INPUT);
			c.leak = params[LEAK_PARAM].getValue();
			c.window = params[WINDOW_PARAM].getValue();
			c.tone = params[TONE_PARAM].getValue();
			c.mix = knob(MIX_PARAM, MIX_INPUT);
			c.side = inputs[SIDE_INPUT].isConnected();
			c.supply = clamp(inputs[SUPPLY_INPUT].getVoltage(), 0.f, 10.f);
		}

		woh::Input in;
		in.left = inputs[IN_L_INPUT].getVoltageSum();
		in.right = inputs[IN_R_INPUT].isConnected() ? inputs[IN_R_INPUT].getVoltageSum() : in.left;
		in.side = inputs[SIDE_INPUT].getVoltageSum();
		// CLOCK and RESET: a jack found high when first seen is not a pulse
		{
			const bool there = inputs[CLOCK_INPUT].isConnected();
			const bool now = there && high(clockGate > 0, inputs[CLOCK_INPUT].getVoltage());
			in.clock = clockGate == 0 && now;
			clockGate = there ? (int) now : -1;
		}
		{
			const bool there = inputs[RESET_INPUT].isConnected();
			const bool now = there && high(resetGate > 0, inputs[RESET_INPUT].getVoltage());
			in.reset = resetGate == 0 && now;
			resetGate = there ? (int) now : -1;
		}

		machine.process(controls, in, out);

		if (out.slice)
			slicePulse.trigger(1e-3f);
		if (out.crash) {
			crashPulse.trigger(1e-3f);
			crashShown = 1.f;
		}
		if (outputs[OUT_R_OUTPUT].isConnected())
			outputs[OUT_L_OUTPUT].setVoltage(out.left);
		else
			outputs[OUT_L_OUTPUT].setVoltage(0.5f * (out.left + out.right));
		outputs[OUT_R_OUTPUT].setVoltage(out.right);
		outputs[SLICE_OUTPUT].setVoltage(slicePulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[FAULT_OUTPUT].setVoltage(out.fault ? 10.f : 0.f);
		outputs[CRASH_OUTPUT].setVoltage(crashPulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[SUPPLY_OUTPUT].setVoltage(out.supply);
		outputs[PITCH_OUTPUT].setVoltage(out.pitch);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			// a line's light: full when it is stuck, less while it waits for the edge of its slice, low when it is weak
			for (int k = 0; k < woh::LINES; k++)
				lights[LINE_LIGHT + k].setBrightness(machine.stuckNow(k) ? 1.f : (controls.stuck[k] ? 0.6f : (weak[k] ? 0.22f : 0.f)));
			lights[HOLD_LIGHT].setBrightness(controls.hold ? 1.f : 0.f);
			lights[CRASH_LIGHT].setBrightness(std::max(crashShown, machine.crashed() ? 0.5f : 0.f));
			crashShown = std::max(0.f, crashShown - 64.f * args.sampleTime / 0.12f);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TWohBoneLight : TBase {
	TWohBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TWohBloodLight : TBase {
	TWohBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// A line's button: its own menu has the line's third state.
struct WohLineButton : VCVLightButton<MediumSimpleLight<TWohBoneLight<>>> {
	int line = 0;
	void appendContextMenu(ui::Menu* menu) override {
		Woh* m = dynamic_cast<Woh*>(module);
		if (!m)
			return;
		const int k = line;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createCheckMenuItem("Weak: sticks by itself when the supply is low", "", [=]() { return m->weak[k]; }, [=]() { m->weak[k] = !m->weak[k]; }));
	}
};

// Where things sit, in pixels (the panel is 450 by 380, 30 HP). The screen
// under the title; nine large knobs, a jack under five of them; under them,
// on the left, the five lines and HOLD, each a button with its gate jack
// below it, and on the right WINDOW, TONE and LAND with the other jacks
// below; and on the plate the seven outputs.
inline float col(float i) { return 35.f + 47.5f * i; }
inline float jackCol(float i) { return 22.f + 37.f * i; }
inline float outCol(float i) { return 45.f + 60.f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 422.f, SCREEN_H = 74.f;
const float Y_A = 146.f, Y_CV = 182.f, Y_B = 233.f, Y_C = 284.f, ROW = 340.f;
const float X_WINDOW = 250.f, X_TONE = 297.f, X_LAND = 342.f, X_LOGO = 405.f;

struct WohScreen : TransparentWidget {
	Woh* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		// what there is to show: as the module has it, or as a machine with two lines stuck and its supply half gone
		float peaks[woh::PEAKS];
		float writer = 0.93f, reader = 0.f, supply = 0.55f, bits = 9.f, octaves = 0.f;
		int stuck = (1 << 1) | (1 << 3), step = 1;
		uint32_t reach = 0;
		bool crashed = false, held = false, free = false;
		if (module) {
			const float* p = module->machine.peaks();
			for (int i = 0; i < woh::PEAKS; i++)
				peaks[i] = p[i];
			writer = module->machine.writerAt();
			reader = module->machine.readerAt();
			supply = module->machine.supplyNow();
			bits = module->machine.bitsNow();
			stuck = module->machine.stuckMask();
			step = module->machine.stepNow();
			reach = module->machine.reach();
			crashed = module->machine.crashed();
			held = module->controls.hold;
			free = module->controls.free;
			octaves = std::log2(std::max(0.01f, module->machine.ratioNow()));
		}
		else {
			for (int i = 0; i < woh::PEAKS; i++) {
				const float u = (float) i / (float) woh::PEAKS;
				const float beat = std::fmod(u * 8.f, 1.f);
				peaks[i] = clamp((0.25f + 0.65f * std::exp(-5.f * beat)) * (0.75f + 0.25f * std::sin(41.f * u) * std::sin(13.f * u + 1.f)), 0.03f, 1.f);
			}
			for (int s = 0; s < woh::SLICES; s++)
				reach |= 1u << woh::mapSlice(s, stuck, 0);
			const int slice = (int) (writer * woh::SLICES);
			reader = writer + (float) (woh::mapSlice(slice, stuck, 0) - slice) / (float) woh::SLICES;
		}

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		const bool text = font && font->handle >= 0;
		if (text)
			nvgFontFaceId(vg, font->handle);

		// the memory: a bar, once round, ruled in halves down to thirty-seconds
		const float x0 = 10.f, x1 = w - 114.f, y0 = 15.f, y1 = h - 8.f, mid = 0.5f * (y0 + y1), half = 0.5f * (y1 - y0) - 2.f;
		const float wide = x1 - x0, sliceW = wide / (float) woh::SLICES;
		for (int s = 0; s < woh::SLICES; s++)
			if (reach & (1u << s)) {
				// a slice the reader can be in
				nvgBeginPath(vg);
				nvgRect(vg, x0 + sliceW * (float) s, y0, sliceW, y1 - y0);
				nvgFillColor(vg, nvgRGB(0x17, 0x16, 0x13));
				nvgFill(vg);
			}
		const float binW = wide / (float) woh::PEAKS;
		for (int pass = 0; pass < 2; pass++) {
			// what is in it: bright where the reader can be, dim where it cannot
			nvgBeginPath(vg);
			for (int i = 0; i < woh::PEAKS; i++) {
				const bool lit = reach & (1u << (i * woh::SLICES / woh::PEAKS));
				if (lit != (pass == 1))
					continue;
				const float tall = std::max(0.4f, half * clamp(peaks[i], 0.f, 1.f));
				nvgRect(vg, x0 + binW * (float) i + 0.3f, mid - tall, binW - 0.6f, 2.f * tall);
			}
			nvgFillColor(vg, pass ? bone : nvgRGB(0x3a, 0x38, 0x32));
			nvgFill(vg);
		}
		nvgBeginPath(vg);
		for (int s = 0; s <= woh::SLICES; s++) {
			const float tall = s % 16 == 0 ? 7.f : (s % 8 == 0 ? 5.5f : (s % 4 == 0 ? 4.f : (s % 2 == 0 ? 2.5f : 1.2f)));
			nvgRect(vg, x0 + sliceW * (float) s - 0.3f, y0 - 2.f - tall, 0.6f, tall);
		}
		nvgFillColor(vg, ash);
		nvgFill(vg);
		// where it is being written, and where it is being read
		nvgBeginPath(vg);
		nvgRect(vg, x0 + wide * clamp(writer, 0.f, 1.f) - 0.4f, y0 - 9.f, 0.8f, y1 - y0 + 9.f);
		nvgFillColor(vg, ash);
		nvgFill(vg);
		{
			const float x = x0 + wide * clamp(reader - std::floor(reader), 0.f, 1.f);
			nvgBeginPath(vg);
			nvgRect(vg, x - 0.7f, y0, 1.4f, y1 - y0);
			nvgMoveTo(vg, x - 3.f, y1 + 5.f);
			nvgLineTo(vg, x, y1 + 0.5f);
			nvgLineTo(vg, x + 3.f, y1 + 5.f);
			nvgClosePath(vg);
			nvgFillColor(vg, crashed ? blood : nvgRGB(0xf2, 0xee, 0xe2));
			nvgFill(vg);
		}

		// at the right: the supply, the clock, the bits, and what is wrong
		if (text) {
			const float infoX = w - 104.f, barW = 94.f;
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFontSize(vg, 5.6f);
			nvgTextLetterSpacing(vg, 1.2f);
			nvgFillColor(vg, ash);
			nvgText(vg, infoX, 13.f, "SUPPLY", NULL);
			nvgBeginPath(vg);
			nvgRect(vg, infoX, 17.f, barW, 3.f);
			nvgFillColor(vg, nvgRGB(0x1c, 0x1b, 0x18));
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgRect(vg, infoX, 17.f, barW * clamp(supply, 0.f, 1.f), 3.f);
			nvgFillColor(vg, supply < woh::MEND_AT ? blood : bone);
			nvgFill(vg);
			nvgFillColor(vg, ash);
			nvgText(vg, infoX, 33.f, "CLOCK", NULL);
			nvgText(vg, infoX + 60.f, 33.f, "BITS", NULL);
			nvgFontSize(vg, 11.f);
			nvgTextLetterSpacing(vg, 0.5f);
			nvgFillColor(vg, bone);
			nvgText(vg, infoX, 46.f, free ? (octaves > -0.005f ? "FULL" : string::f("%.2f", octaves).c_str()) : woh::stepName(step), NULL);
			nvgText(vg, infoX + 60.f, 46.f, string::f("%d", (int) std::lround(bits)).c_str(), NULL);
			nvgFontSize(vg, 5.6f);
			nvgTextLetterSpacing(vg, 0.8f);
			if (crashed) {
				nvgFillColor(vg, blood);
				nvgText(vg, infoX, 58.f, "CRASHED", NULL);
			}
			else if (stuck) {
				std::string names;
				for (int k = 0; k < woh::LINES; k++)
					if (stuck & (1 << k))
						names += std::string(names.empty() ? "" : " ") + LINE_NAMES[k];
				nvgFillColor(vg, bone);
				nvgText(vg, infoX, 58.f, names.c_str(), NULL);
			}
			else {
				nvgFillColor(vg, nvgRGB(0x4a, 0x47, 0x40));
				nvgText(vg, infoX, 58.f, "IN ORDER", NULL);
			}
			if (held) {
				nvgFillColor(vg, ash);
				nvgText(vg, infoX, 68.f, "HELD", NULL);
			}
			else if (stuck && !crashed) {
				nvgFillColor(vg, ash);
				nvgText(vg, infoX, 68.f, "STUCK", NULL);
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

struct WohLabels : TransparentWidget {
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
				const float x = X_LOGO - w / 2.f, y = Y_B - 4.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "W\xc3\x93H", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "BENT MEMORY", NULL);

		// each line's button is joined to its gate jack
		nvgBeginPath(vg);
		for (int i = 0; i <= woh::LINES; i++)
			nvgRect(vg, jackCol(i) - 0.3f, Y_B + 12.f, 0.6f, Y_C - Y_B - 26.f);
		nvgFillColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgFill(vg);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const tops[9] = {"SPAN", "RATE", "STARVE", "RECOVER", "DRIFT", "BITS", "LOOP", "LEAK", "MIX"};
		for (int i = 0; i < 9; i++)
			nvgText(vg, col(i) + 0.75f, Y_A - 21.f, tops[i], NULL);
		for (int i = 0; i < woh::LINES; i++)
			nvgText(vg, jackCol(i) + 0.75f, Y_B - 17.f, LINE_NAMES[i], NULL);
		nvgText(vg, jackCol(5) + 0.75f, Y_B - 17.f, "HOLD", NULL);
		nvgText(vg, X_WINDOW + 0.75f, Y_B - 18.f, "WINDOW", NULL);
		nvgText(vg, X_TONE + 0.75f, Y_B - 18.f, "TONE", NULL);
		nvgText(vg, X_LAND + 0.75f, Y_B - 18.f, "LAND", NULL);
		static const char* const ins[6] = {"CLOCK", "RESET", "SIDE", "SUPPLY", "IN L", "IN R"};
		for (int i = 0; i < 6; i++)
			nvgText(vg, jackCol(6 + i) + 0.75f, Y_C - 17.f, ins[i], NULL);

		// the switch's two ways
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, X_LAND + 10.f, Y_B - 5.5f, "FREE", NULL);
		nvgText(vg, X_LAND + 10.f, Y_B + 5.5f, "STEPS", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const outs[7] = {"OUT L", "OUT R", "SLICE", "FAULT", "CRASH", "SUPPLY", "PITCH"};
		for (int i = 0; i < 7; i++)
			nvgText(vg, outCol(i) + 0.6f, ROW - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct WohWidget : ModuleWidget {
	WohWidget(Woh* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Woh.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		WohLabels* labels = new WohLabels;
		labels->box.size = box.size;
		addChild(labels);

		WohScreen* screen = new WohScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		// the nine large knobs, a jack under five of them
		static const int big[9] = {Woh::SPAN_PARAM, Woh::RATE_PARAM, Woh::STARVE_PARAM, Woh::RECOVER_PARAM, Woh::DRIFT_PARAM, Woh::BITS_PARAM, Woh::LOOP_PARAM, Woh::LEAK_PARAM, Woh::MIX_PARAM};
		static const int jack[9] = {-1, Woh::RATE_INPUT, Woh::STARVE_INPUT, -1, -1, Woh::BITS_INPUT, Woh::LOOP_INPUT, -1, Woh::MIX_INPUT};
		for (int i = 0; i < 9; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(i), Y_A), module, big[i]));
			if (jack[i] >= 0)
				addInput(createInputCentered<PJ301MPort>(Vec(col(i), Y_CV), module, jack[i]));
		}

		// the five lines and HOLD: a button, and its gate jack below it
		for (int k = 0; k <= woh::LINES; k++) {
			if (k < woh::LINES) {
				WohLineButton* button = createLightParamCentered<WohLineButton>(Vec(jackCol(k), Y_B), module, Woh::LINE_PARAM + k, Woh::LINE_LIGHT + k);
				button->line = k;
				addParam(button);
			}
			else
				addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TWohBoneLight<>>>>(Vec(jackCol(k), Y_B), module, Woh::HOLD_PARAM, Woh::HOLD_LIGHT));
			addInput(createInputCentered<PJ301MPort>(Vec(jackCol(k), Y_C), module, Woh::LINE_INPUT + k));
		}

		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_WINDOW, Y_B), module, Woh::WINDOW_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_TONE, Y_B), module, Woh::TONE_PARAM));
		addParam(createParamCentered<CKSS>(Vec(X_LAND, Y_B), module, Woh::LAND_PARAM));

		static const int ins[6] = {Woh::CLOCK_INPUT, Woh::RESET_INPUT, Woh::SIDE_INPUT, Woh::SUPPLY_INPUT, Woh::IN_L_INPUT, Woh::IN_R_INPUT};
		for (int i = 0; i < 6; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(jackCol(6 + i), Y_C), module, ins[i]));

		static const int outs[7] = {Woh::OUT_L_OUTPUT, Woh::OUT_R_OUTPUT, Woh::SLICE_OUTPUT, Woh::FAULT_OUTPUT, Woh::CRASH_OUTPUT, Woh::SUPPLY_OUTPUT, Woh::PITCH_OUTPUT};
		for (int i = 0; i < 7; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(outCol(i), ROW), module, outs[i]));
		addChild(createLightCentered<SmallSimpleLight<TWohBloodLight<>>>(Vec(outCol(4) + 18.f, ROW - 12.f), module, Woh::CRASH_LIGHT));
	}

	void appendContextMenu(Menu* menu) override {
		Woh* m = dynamic_cast<Woh*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Weak lines: they stick when the supply is low"));
		for (int k = 0; k < woh::LINES; k++)
			menu->addChild(createCheckMenuItem(string::f("The %s line", LINE_NAMES[k]), "", [=]() { return m->weak[k]; }, [=]() { m->weak[k] = !m->weak[k]; }));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Woh* m = dynamic_cast<Woh*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Woh* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to woh-selftest.log in the Rack user folder.
void WohWidget::selfTest(Woh* m) {
	FILE* log = std::fopen(asset::user("woh-selftest.log").c_str(), "w");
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
	auto at = [&](double seconds) { return (long) (seconds * RATE + 0.5); };
	auto text = [&](int param) { return m->paramQuantities[param]->getDisplayValueString(); };
	auto tone = [&](long i) { return 5.f * (float) std::sin(2.0 * M_PI * 220.0 * (double) i / (double) RATE); };
	auto silence = [&](long) { return 0.f; };
	bool finite = true;
	float most = 0.f;
	long n = 0;       // samples since the machine was last made fresh
	long every = 0;   // a clock pulse every so many samples, or none
	std::function<float(long)> source = silence;
	std::vector<float> rec[Woh::OUTPUTS_LEN], fed;
	auto step = [&]() {
		const float x = source(n);
		m->inputs[Woh::IN_L_INPUT].setVoltage(x);
		if (every > 0)
			m->inputs[Woh::CLOCK_INPUT].setVoltage((n + every / 2) % every < 100 ? 10.f : 0.f);
		m->process(args);
		args.frame++;
		n++;
		fed.push_back(x);
		for (int o = 0; o < Woh::OUTPUTS_LEN; o++) {
			finite = finite && std::isfinite(volts(o));
			most = std::max(most, std::fabs(volts(o)));
			rec[o].push_back(volts(o));
		}
	};
	auto run = [&](double seconds) {
		for (long i = 0; i < at(seconds); i++)
			step();
	};
	auto forget = [&]() {
		for (int o = 0; o < Woh::OUTPUTS_LEN; o++)
			rec[o].clear();
		fed.clear();
	};
	auto fresh = [&]() {
		// everything as it comes, a tone at IN L and nothing else patched but the outputs, and the machine the same each time
		for (int p = 0; p < Woh::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Woh::INPUTS_LEN; i++)
			unplug(i);
		plug(Woh::IN_L_INPUT, 0.f);
		for (int o = 0; o < Woh::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		m->onReset();
		m->machine.reset(5);
		for (int k = 0; k <= woh::LINES; k++)
			m->buttonWas[k] = m->gate[k] = false;
		m->controlDivider = 0;
		source = tone;
		every = 0;
		n = 0;
		forget();
	};
	// a clock with a pulse every 6000 samples: SPAN's four pulses are then 24000 cells, and a thirty-second 750
	auto clocked = [&]() {
		plug(Woh::CLOCK_INPUT, 0.f);
		every = 6000;
		run(1.5);
		forget();
	};
	auto rms = [&](int output, double from, double to) {
		double sum = 0;
		long a = at(from), b = std::min((long) rec[output].size(), at(to));
		for (long i = a; i < b; i++)
			sum += (double) rec[output][(size_t) i] * rec[output][(size_t) i];
		return b > a ? (float) std::sqrt(sum / (b - a)) : 0.f;
	};
	auto peak = [&](int output) {
		float p = 0.f;
		for (float x : rec[output])
			p = std::max(p, std::fabs(x));
		return p;
	};
	auto least = [&](int output) {
		float p = 1e9f;
		for (float x : rec[output])
			p = std::min(p, x);
		return p;
	};
	auto press = [&](int param) {
		set(param, 1.f);
		step();
		set(param, 0.f);
		step();
	};
	auto triggers = [&](int output) {
		int count = 0;
		for (size_t i = 1; i < rec[output].size(); i++)
			count += rec[output][i] >= 5.f && rec[output][i - 1] < 5.f;
		return count;
	};
	// how much of what was recorded at an output is what was fed in, so many samples before
	auto same = [&](int output, int late, float within = 1e-4f) {
		long count = 0, total = 0;
		for (size_t i = (size_t) late; i < fed.size(); i++) {
			count += std::fabs(rec[output][i] - fed[i - (size_t) late]) < within;
			total++;
		}
		return total ? (float) count / (float) total : 0.f;
	};
	auto light = [&](int id) { return m->lights[id].getBrightness(); };

	// as it comes
	fresh();
	run(1.0);
	check(same(Woh::OUT_L_OUTPUT, 1) == 1.f && same(Woh::OUT_R_OUTPUT, 1) == 1.f, "as it comes: what goes in at IN L comes out of both sides a sample later, and nothing else is done to it");
	check(peak(Woh::SLICE_OUTPUT) == 0.f && peak(Woh::FAULT_OUTPUT) == 0.f && peak(Woh::CRASH_OUTPUT) == 0.f && least(Woh::SUPPLY_OUTPUT) == 10.f && peak(Woh::PITCH_OUTPUT) == 0.f, "no SLICE, FAULT or CRASH, SUPPLY at 10 V, PITCH at 0 V");
	check(text(Woh::SPAN_PARAM) == "2.0 s, or 4 pulses of a clock" && text(Woh::RATE_PARAM) == "full" && text(Woh::STARVE_PARAM) == "none: the supply is never drained" && text(Woh::RECOVER_PARAM) == "500 ms", "the knobs say: SPAN " + text(Woh::SPAN_PARAM) + ", RATE " + text(Woh::RATE_PARAM) + ", STARVE " + text(Woh::STARVE_PARAM) + ", RECOVER " + text(Woh::RECOVER_PARAM));
	check(text(Woh::DRIFT_PARAM) == "15 cents either way" && text(Woh::BITS_PARAM) == "16 bits: whole" && text(Woh::LEAK_PARAM) == "the 1/32 line sticks unlike on the two sides" && text(Woh::TONE_PARAM).find("filtered") == 0 && text(Woh::WINDOW_PARAM) == "5% of the shortest slice: 3.1 ms", "DRIFT " + text(Woh::DRIFT_PARAM) + ", BITS " + text(Woh::BITS_PARAM) + ", LEAK: " + text(Woh::LEAK_PARAM) + ", WINDOW " + text(Woh::WINDOW_PARAM));
	// both sides, and one
	plug(Woh::IN_R_INPUT, 2.f);
	forget();
	run(0.1);
	check(same(Woh::OUT_L_OUTPUT, 1) == 1.f && std::fabs(volts(Woh::OUT_R_OUTPUT) - 2.f) < 1e-5f, "with a cable at IN R the two sides are apart");
	m->outputs[Woh::OUT_R_OUTPUT].channels = 0;
	run(0.01);
	check(std::fabs(volts(Woh::OUT_L_OUTPUT) - 0.5f * (fed[fed.size() - 2] + 2.f)) < 1e-4f, "with no cable at OUT R, OUT L is the two together, halved");

	// a clock
	fresh();
	clocked();
	check(m->machine.length() == 24000 && text(Woh::SPAN_PARAM) == "4 pulses of the clock", string::f("a pulse every 6000 samples and SPAN at 4: once round is %d cells, and the knob says ", m->machine.length()) + text(Woh::SPAN_PARAM));
	run(1.0);
	check(same(Woh::OUT_L_OUTPUT, 1) == 1.f, "and with a clock too, a machine in order passes what comes in");
	set(Woh::SPAN_PARAM, 1.f);
	run(0.5);
	const bool sixteen = m->machine.length() == 96000;
	set(Woh::SPAN_PARAM, 0.f);
	run(0.5);
	check(sixteen && m->machine.length() == 6000, "SPAN at its ends is sixteen pulses and one");

	// a line's button
	fresh();
	clocked();
	press(Woh::LINE_PARAM + 2);
	run(1.0);
	forget();
	run(1.0);
	check(m->stuck[2] && m->machine.stuckNow(2) && least(Woh::FAULT_OUTPUT) == 10.f && light(Woh::LINE_LIGHT + 2) == 1.f, "the 1/8 button pressed: the line is stuck, its light full, FAULT high");
	check(triggers(Woh::SLICE_OUTPUT) >= 7 && triggers(Woh::SLICE_OUTPUT) <= 9, string::f("SLICE fires four times a span (%d in two spans)", triggers(Woh::SLICE_OUTPUT)));
	check(std::fabs(same(Woh::OUT_L_OUTPUT, 1, 0.1f) - 0.52f) < 0.06f && rms(Woh::OUT_L_OUTPUT, 0.0, 1.0) > 3.f, string::f("half of what comes out is what came in, and the other half repeats (%.0f%% within 0.1 V; %.2f V rms against the tone's 3.54)", 100.f * same(Woh::OUT_L_OUTPUT, 1, 0.1f), rms(Woh::OUT_L_OUTPUT, 0.0, 1.0)));
	press(Woh::LINE_PARAM + 2);
	run(1.0);
	forget();
	run(0.5);
	check(!m->stuck[2] && !m->machine.stuckNow(2) && peak(Woh::FAULT_OUTPUT) == 0.f && same(Woh::OUT_L_OUTPUT, 1) == 1.f && light(Woh::LINE_LIGHT + 2) == 0.f, "pressed again: the line is free, FAULT low, and what comes out is what came in");

	// a line's gate
	fresh();
	clocked();
	plug(Woh::LINE_INPUT + 0, 10.f);
	run(1.0);
	const bool by = m->machine.stuckNow(0) && volts(Woh::FAULT_OUTPUT) == 10.f && !m->stuck[0];
	plug(Woh::LINE_INPUT + 0, 0.f);
	run(1.0);
	check(by && !m->machine.stuckNow(0) && volts(Woh::FAULT_OUTPUT) == 0.f, "a gate at the 1/2 jack sticks the line while it is high");
	// every line at once: one thirty-second of the span
	for (int k = 0; k < woh::LINES; k++)
		plug(Woh::LINE_INPUT + k, 10.f);
	run(1.0);
	forget();
	run(0.5);
	check(m->machine.stuckMask() == 31 && triggers(Woh::SLICE_OUTPUT) >= 30 && triggers(Woh::SLICE_OUTPUT) <= 32, string::f("all five gates high: the reader is shut in one thirty-second, and SLICE fires for each of the 31 repeats in a span (%d)", triggers(Woh::SLICE_OUTPUT)));

	// weak lines, and the supply
	fresh();
	clocked();
	m->weak[4] = true;
	run(0.5);
	const bool holds = !m->machine.stuckNow(4) && std::fabs(light(Woh::LINE_LIGHT + 4) - 0.22f) < 0.01f;
	plug(Woh::SUPPLY_INPUT, 5.2f);
	run(1.0);
	const bool sticks = m->machine.stuckNow(4) && volts(Woh::FAULT_OUTPUT) == 10.f && std::fabs(volts(Woh::SUPPLY_OUTPUT) - 4.8f) < 0.05f && light(Woh::LINE_LIGHT + 4) == 1.f;
	const float fallen = volts(Woh::PITCH_OUTPUT);
	unplug(Woh::SUPPLY_INPUT);
	run(1.5);
	check(holds && sticks && !m->machine.stuckNow(4), "a weak line holds, its light low, while the supply is good; with 5.2 V at the SUPPLY jack it sticks; and it holds again when the supply is back");
	check(std::fabs(fallen - woh::stepOctaves(1)) < 1e-3f && volts(Woh::PITCH_OUTPUT) == 0.f, string::f("by then the clock had fallen a fifth (PITCH at %.3f V), and it is back at full", fallen));
	// a crash
	forget();
	plug(Woh::SUPPLY_INPUT, 10.f);
	run(1.5);
	check(m->machine.crashed() && triggers(Woh::CRASH_OUTPUT) == 1 && volts(Woh::FAULT_OUTPUT) == 10.f && light(Woh::CRASH_LIGHT) >= 0.5f && volts(Woh::SUPPLY_OUTPUT) < 0.1f, "10 V at the SUPPLY jack: it crashes, CRASH fires once, its light is on, FAULT is high");
	check(rms(Woh::OUT_L_OUTPUT, 1.0, 1.5) > 0.5f, string::f("and what it was playing goes round (%.2f V rms)", rms(Woh::OUT_L_OUTPUT, 1.0, 1.5)));
	unplug(Woh::SUPPLY_INPUT);
	run(3.0);
	forget();
	run(0.5);
	check(!m->machine.crashed() && same(Woh::OUT_L_OUTPUT, 1) == 1.f && volts(Woh::PITCH_OUTPUT) == 0.f && volts(Woh::FAULT_OUTPUT) == 0.f, "with the supply back it starts again and is whole");

	// loudness drains the supply
	fresh();
	set(Woh::STARVE_PARAM, 1.f);
	run(1.0);
	const float drained = volts(Woh::SUPPLY_OUTPUT);
	plug(Woh::SIDE_INPUT, 0.f);
	run(3.0);
	check(drained < 0.5f && volts(Woh::SUPPLY_OUTPUT) > 9.9f, string::f("STARVE at full and a 5 V tone: SUPPLY sinks to %.2f V; with a silent cable at SIDE it comes back (%.2f V)", drained, volts(Woh::SUPPLY_OUTPUT)));
	fresh();
	plug(Woh::STARVE_INPUT, 10.f);
	run(1.0);
	check(volts(Woh::SUPPLY_OUTPUT) < 0.5f, "10 V at the STARVE jack is the knob at full");

	// HOLD
	fresh();
	clocked();
	press(Woh::HOLD_PARAM);
	run(0.1);
	source = silence;
	run(1.0);
	forget();
	run(1.0);
	const float heldRms = rms(Woh::OUT_L_OUTPUT, 0.0, 1.0);
	const bool lit = light(Woh::HOLD_LIGHT) == 1.f;
	press(Woh::HOLD_PARAM);
	run(1.0);
	forget();
	run(0.5);
	check(m->hold == false && lit && heldRms > 3.f && peak(Woh::OUT_L_OUTPUT) < 1e-3f, string::f("HOLD pressed: with silence coming in the memory goes on round (%.2f V rms); pressed again, it is written over", heldRms));
	plug(Woh::HOLD_INPUT, 10.f);
	run(0.01);
	check(m->controls.hold && !m->hold, "a gate at the HOLD jack holds it while it is high");

	// the clock's fall
	fresh();
	clocked();
	set(Woh::RATE_PARAM, -1.f);
	run(0.5);
	const bool octave = std::fabs(volts(Woh::PITCH_OUTPUT) + 1.f) < 1e-4f && text(Woh::RATE_PARAM) == "an octave down";
	set(Woh::RATE_PARAM, -0.7f);
	run(0.5);
	const bool fifth = std::fabs(volts(Woh::PITCH_OUTPUT) - woh::stepOctaves(1)) < 1e-4f && text(Woh::RATE_PARAM) == "a fifth down";
	set(Woh::LAND_PARAM, 1.f);
	run(0.5);
	check(octave && fifth && std::fabs(volts(Woh::PITCH_OUTPUT) + 0.7f) < 1e-3f && text(Woh::RATE_PARAM) == "0.70 octaves down", string::f("RATE at -1 is an octave down, at -0.7 the nearest step, a fifth; with LAND at FREE it is 0.7 octaves down (PITCH %.3f V)", volts(Woh::PITCH_OUTPUT)));
	fresh();
	plug(Woh::RATE_INPUT, -2.f);
	run(0.5);
	check(std::fabs(volts(Woh::PITCH_OUTPUT) + 2.f) < 1e-4f, "-2 V at the RATE jack is two octaves down");
	forget();
	run(0.5);
	check(std::fabs(rms(Woh::OUT_L_OUTPUT, 0.0, 0.5) - 3.54f) < 0.15f, string::f("and what comes in still comes out as loud (%.2f V rms)", rms(Woh::OUT_L_OUTPUT, 0.0, 0.5)));

	// BITS
	fresh();
	set(Woh::BITS_PARAM, 2.f);
	run(0.5);
	forget();
	run(0.5);
	const float thin = rms(Woh::OUT_L_OUTPUT, 0.0, 0.5), thinSame = same(Woh::OUT_L_OUTPUT, 1);
	plug(Woh::BITS_INPUT, 10.f);
	run(0.5);
	forget();
	run(0.5);
	check(thinSame < 0.1f && thin < 3.54f * 1.04f && thin > 2.5f && same(Woh::OUT_L_OUTPUT, 1) == 1.f && text(Woh::BITS_PARAM) == "2 bits", string::f("BITS at 2: not what came in, and no louder (%.2f V rms against 3.54); with 10 V at its jack it is whole again", thin));

	// MIX
	fresh();
	set(Woh::MIX_PARAM, 0.f);
	run(0.1);
	const bool dry = same(Woh::OUT_L_OUTPUT, 0) == 1.f;
	plug(Woh::MIX_INPUT, 10.f);
	forget();
	run(0.1);
	check(dry && same(Woh::OUT_L_OUTPUT, 1) > 0.99f, "MIX at nothing is what comes in, now; with 10 V at its jack it is the memory");

	// LOOP
	fresh();
	clocked();
	source = silence;
	run(1.0);
	set(Woh::LOOP_PARAM, 0.5f);
	run(0.01);
	forget();
	{
		const long from = n;
		source = [&, from](long i) { return i - from < 2400 ? tone(i) : 0.f; };
		run(1.2);
		const float first = rms(Woh::OUT_L_OUTPUT, 0.0, 0.05), second = rms(Woh::OUT_L_OUTPUT, 0.5, 0.55), third = rms(Woh::OUT_L_OUTPUT, 1.0, 1.05);
		check(first > 3.f && std::fabs(second / first - 0.5f) < 0.03f && std::fabs(third / first - 0.25f) < 0.03f, string::f("LOOP at half: what came in comes round a span later at %.2f of its size, and again at %.2f", second / first, third / first));
	}

	// RESET
	fresh();
	clocked();
	plug(Woh::RESET_INPUT, 0.f);
	run(0.137);
	plug(Woh::RESET_INPUT, 10.f);
	step();
	check(m->machine.writerAt() < 0.001f, "a trigger at RESET puts the writer at the start of the memory");

	// what a patch keeps
	fresh();
	m->stuck[1] = true;
	m->weak[3] = true;
	m->hold = true;
	{
		json_t* saved = m->dataToJson();
		m->onReset();
		const bool cleared = !m->stuck[1] && !m->weak[3] && !m->hold;
		m->dataFromJson(saved);
		json_decref(saved);
		check(cleared && m->stuck[1] && m->weak[3] && m->hold && !m->stuck[0] && !m->weak[1], "a patch keeps which lines are stuck, which are weak, and HOLD; a new module has none of them");
	}

	// every knob and jack at its ends
	most = 0.f;
	for (int round = 0; round < 6; round++) {
		fresh();
		for (int p = 0; p < Woh::PARAMS_LEN; p++)
			set(p, (round + p) % 2 ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		for (int i = 0; i < Woh::INPUTS_LEN; i++)
			plug(i, (round + i) % 3 == 0 ? 10.f : ((round + i) % 3 == 1 ? -10.f : 5.f));
		for (int k = 0; k < woh::LINES; k++)
			m->weak[k] = (round + k) % 2;
		source = [&](long i) { return 12.f * (float) std::sin(0.031 * (double) i) * ((i / 7000) % 2 ? 1.f : 0.2f); };
		every = round % 2 ? 4000 : 0;
		forget();
		run(2.0);
	}
	check(finite && most <= 10.f, string::f("every knob and jack at its ends: every output a number, none over 10 V (%.1f V)", most));

	// leave it as it came
	fresh();
	unplug(Woh::IN_L_INPUT);
	for (int o = 0; o < Woh::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelWoh = createModel<Woh, WohWidget>("Woh");
