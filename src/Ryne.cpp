// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Ryne: one shift-register loop and four voices that each listen to it every
// so many clocks and hold what they hear. At half the pace a voice has the
// same line at half speed; at a pace that divides the loop's length, a shorter
// loop that is kin to it. The loop and the voices are in ryne/Canon.
#include "plugin.hpp"
#include "ryne/Canon.hpp"
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

const char* const NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

// The name of the note nearest a pitch given in volts, 0 V at C4.
std::string noteName(float volts) {
	const int semis = (int) std::floor(volts * 12.f + 0.5f) + 48; // from C0
	const int octave = (int) std::floor((float) semis / 12.f);
	return std::string(NOTE_NAMES[((semis % 12) + 12) % 12]) + std::to_string(octave);
}

// What a voice is, in a few words.
std::string voiceText(const ryne::What& w, int length, int divide, int lag) {
	std::string s;
	switch (w.kind) {
		case ryne::SAME: s = divide > 1 ? string::f("THE LINE /%d", divide) : "THE LINE"; break;
		case ryne::KIN: s = string::f("A LOOP OF %d", w.period); break;
		case ryne::OTHER: s = string::f("ANOTHER %d", length); break;
		case ryne::BACKWARDS: s = "BACKWARDS"; break;
		default: s = "ONE NOTE"; break;
	}
	if (lag > 0 && w.kind != ryne::HELD)
		s += string::f(", %d LATE", lag);
	return s;
}

// What the screen shows, copied from the module so that the screen never reads it while it moves.
struct Shown {
	ryne::Controls k;
	long count = 0;
	bool begun = false, own = false;
	float root = -1.f;
	int scale = 3;
	ryne::What what[ryne::VOICES];
};

} // namespace

struct Ryne : Module {
	enum ParamId {
		LENGTH_PARAM, FORM_PARAM, START_PARAM, ROOT_PARAM, SCALE_PARAM,
		ENUMS(DIVIDE_PARAM, ryne::VOICES),
		ENUMS(LAG_PARAM, ryne::VOICES),
		ENUMS(DENSITY_PARAM, ryne::VOICES),
		ENUMS(OCT_PARAM, ryne::VOICES),
		RESET_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		LENGTH_INPUT, FORM_INPUT, START_INPUT, VOCT_INPUT, NOTES_INPUT,
		CLOCK_INPUT, RESET_INPUT, BACK_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		ENUMS(GATE_OUTPUT, ryne::VOICES),
		ENUMS(PITCH_OUTPUT, ryne::VOICES),
		END_OUTPUT, MEET_OUTPUT, DIFFER_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId { RESET_LIGHT, CLOCK_LIGHT, LIGHTS_LEN };

	struct LengthQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%d steps", ryne::lengthOf((int) std::floor(getValue() + 0.5f))); }
	};
	struct FormQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Ryne* m = static_cast<Ryne*>(module);
			const int which = m ? m->controls.length : 3, forms = ryne::formsOf(which);
			return string::f("%d of %d", clamp((int) (getValue() * (float) forms), 0, forms - 1) + 1, forms);
		}
	};
	struct StartQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Ryne* m = static_cast<Ryne*>(module);
			const int which = m ? m->controls.length : 3;
			return string::f("step %d of %d", ryne::placeOfStart(which, std::min(getValue(), 0.9999f)), ryne::lengthOf(which));
		}
	};
	struct RootQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return noteName(-3.f + std::floor(getValue() + 0.5f) / 12.f); }
	};
	struct ScaleQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Ryne* m = static_cast<Ryne*>(module);
			std::string s = ryne::scaleName((int) std::floor(getValue() + 0.5f));
			if (m && m->inputs[NOTES_INPUT].isConnected())
				s += " (the cable at NOTES gives the notes in its place)";
			return s;
		}
	};
	struct DivideQuantity : ParamQuantity {
		int voice = 0;
		std::string getDisplayValueString() override {
			Ryne* m = static_cast<Ryne*>(module);
			const int d = (int) std::floor(getValue() + 0.5f);
			std::string s = d == 1 ? "every clock" : string::f("%d clocks a step", d);
			if (m) {
				const int P = ryne::lengthOf(m->controls.length);
				const ryne::What w = ryne::whatIs(m->controls.length, m->controls.form, d, ryne::placeOfStart(m->controls.length, m->controls.start));
				switch (w.kind) {
					case ryne::SAME: s += d > 1 ? ": the same line, slower" : ": the line"; break;
					case ryne::KIN: s += string::f(": a loop of %d", w.period); break;
					case ryne::OTHER: s += string::f(": another loop of %d", P); break;
					case ryne::BACKWARDS: s += ": the loop backwards"; break;
					default: s += ": one note held"; break;
				}
			}
			return s;
		}
	};
	struct LagQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const int l = (int) std::floor(getValue() + 0.5f);
			return l == 0 ? std::string("none") : string::f("%d of its steps behind", l);
		}
	};
	struct DensityQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const int d = (int) std::floor(getValue() + 0.5f);
			if (d == 4)
				return "4 eighths: the loop itself";
			if (d == 8)
				return "8 eighths: every step";
			return string::f("%d eighth%s", d, d == 1 ? "" : "s");
		}
	};

	ryne::Canon canon;
	ryne::Controls controls;
	ryne::Output out;
	Shown shown;
	float rate = 0.f;
	int controlDivider = 0, lightDivider = 0;
	int clockState = -1, resetState = -1; // -1 until the jack has been seen low
	bool resetWas = false, backGate = false;
	float resetFlash = 0.f, clockFlash = 0.f;
	float root = -1.f, voct = 0.f;
	int scale = 3, octave[ryne::VOICES] = {1, 0, -1, 0};
	int own = 0;
	float ownVolts[ryne::LEVELS] = {};
	int gateLength = 1; // 0 a trigger, 1 half the step, 2 the whole step

	Ryne() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<LengthQuantity>(LENGTH_PARAM, 0.f, (float) (ryne::LENGTHS - 1), 3.f, "Length of the loop");
		paramQuantities[LENGTH_PARAM]->snapEnabled = true;
		configParam<FormQuantity>(FORM_PARAM, 0.f, 1.f, 0.f, "Form: which loop of that length");
		configParam<StartQuantity>(START_PARAM, 0.f, 1.f, 0.f, "Start: the place in the loop RESET goes to");
		configParam<RootQuantity>(ROOT_PARAM, 0.f, 60.f, 24.f, "Root: the lowest of the eight notes");
		paramQuantities[ROOT_PARAM]->snapEnabled = true;
		configParam<ScaleQuantity>(SCALE_PARAM, 0.f, (float) (ryne::SCALES - 1), 3.f, "Scale: the eight notes go up it from the root");
		paramQuantities[SCALE_PARAM]->snapEnabled = true;
		static const float divides[ryne::VOICES] = {1.f, 2.f, 4.f, 3.f};
		static const float octaves[ryne::VOICES] = {2.f, 1.f, 0.f, 1.f};
		for (int v = 0; v < ryne::VOICES; v++) {
			DivideQuantity* q = configParam<DivideQuantity>(DIVIDE_PARAM + v, 1.f, (float) ryne::DIVIDE_MOST, divides[v], string::f("Voice %d divide: how many clocks it holds each step", v + 1));
			q->voice = v;
			q->snapEnabled = true;
			configParam<LagQuantity>(LAG_PARAM + v, 0.f, (float) ryne::LAG_MOST, 0.f, string::f("Voice %d lag: how far behind it listens", v + 1));
			paramQuantities[LAG_PARAM + v]->snapEnabled = true;
			configParam<DensityQuantity>(DENSITY_PARAM + v, 1.f, 8.f, 4.f, string::f("Voice %d density: how many of its steps are hits", v + 1));
			paramQuantities[DENSITY_PARAM + v]->snapEnabled = true;
			configSwitch(OCT_PARAM + v, 0.f, 2.f, octaves[v], string::f("Voice %d octave", v + 1), {"An octave down", "As it is", "An octave up"});
			configOutput(GATE_OUTPUT + v, string::f("Voice %d gate", v + 1));
			configOutput(PITCH_OUTPUT + v, string::f("Voice %d pitch: the note of its last hit, 1 V/oct", v + 1));
		}
		configButton(RESET_PARAM, "Reset: back to START");
		paramQuantities[RESET_PARAM]->randomizeEnabled = false;
		configInput(LENGTH_INPUT, "Length CV: 0 to 10 V across the six lengths, added to the knob");
		configInput(FORM_INPUT, "Form CV: 0 to 10 V across the forms, added to the knob");
		configInput(START_INPUT, "Start CV: 0 to 10 V once round the loop, added to the knob as it plays");
		configInput(VOCT_INPUT, "V/oct: added to the root");
		configInput(NOTES_INPUT, "Notes: a polyphonic cable of up to eight notes at 1 V/oct, the lowest first, in place of ROOT and SCALE");
		configInput(CLOCK_INPUT, "Clock: each pulse is a step of the loop");
		configInput(RESET_INPUT, "Reset: a trigger, and the next clock plays the place START says");
		configInput(BACK_INPUT, "Back: a gate, and while it is high each clock is a step backwards");
		configOutput(END_OUTPUT, "End: a 1 ms trigger when the loop comes round");
		configOutput(MEET_OUTPUT, "Meet: high on a clock where all four voices are on a hit");
		configOutput(DIFFER_OUTPUT, "Differ: high on a clock where one of the first two voices is on a hit and the other is not");
	}

	void onReset() override {
		canon = ryne::Canon();
		canon.setRate(rate > 0.f ? rate : 48000.f);
		controlDivider = 0;
		clockState = resetState = -1;
		backGate = false;
		gateLength = 1;
		out = ryne::Output();
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		canon.setRate(rate);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "gateLength", json_integer(gateLength));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		json_t* j = json_object_get(rootJ, "gateLength");
		if (j)
			gateLength = clamp((int) json_integer_value(j), 0, 2);
	}

	void readControls() {
		ryne::Controls& c = controls;
		c.length = clamp((int) std::floor(params[LENGTH_PARAM].getValue() + inputs[LENGTH_INPUT].getVoltage() * 0.5f + 0.5f), 0, ryne::LENGTHS - 1);
		const int forms = ryne::formsOf(c.length);
		c.form = clamp((int) (clamp(params[FORM_PARAM].getValue() + inputs[FORM_INPUT].getVoltage() * 0.1f, 0.f, 1.f) * (float) forms), 0, forms - 1);
		c.start = std::min(params[START_PARAM].getValue(), 0.9999f) + inputs[START_INPUT].getVoltage() * 0.1f;
		for (int v = 0; v < ryne::VOICES; v++) {
			c.divide[v] = clamp((int) std::floor(params[DIVIDE_PARAM + v].getValue() + 0.5f), 1, ryne::DIVIDE_MOST);
			c.lag[v] = clamp((int) std::floor(params[LAG_PARAM + v].getValue() + 0.5f), 0, ryne::LAG_MOST);
			c.density[v] = clamp((int) std::floor(params[DENSITY_PARAM + v].getValue() + 0.5f), 1, 8);
			octave[v] = clamp((int) std::floor(params[OCT_PARAM + v].getValue() + 0.5f), 0, 2) - 1;
		}
		c.gateLength = gateLength;
		root = -3.f + std::floor(params[ROOT_PARAM].getValue() + 0.5f) / 12.f;
		voct = clamp(inputs[VOCT_INPUT].getVoltage(), -10.f, 10.f);
		scale = clamp((int) std::floor(params[SCALE_PARAM].getValue() + 0.5f), 0, ryne::SCALES - 1);
		own = inputs[NOTES_INPUT].isConnected() ? std::min(inputs[NOTES_INPUT].getChannels(), (int) ryne::LEVELS) : 0;
		for (int i = 0; i < own; i++)
			ownVolts[i] = clamp(inputs[NOTES_INPUT].getVoltage(i), -10.f, 10.f);
	}

	// A voice's pitch in volts for one of the eight notes.
	float pitchOf(int voice, int note) const {
		if (own > 0) // with fewer notes than eight they come round again an octave higher
			return clamp(ownVolts[note % own] + (float) (note / own) + voct + (float) octave[voice], -10.f, 10.f);
		if (scale == ryne::EVEN_STEPS)
			return ryne::noteVolts(scale, note);
		return clamp(root + voct + ryne::noteVolts(scale, note) + (float) octave[voice], -10.f, 10.f);
	}

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			canon.setRate(rate);
		}
		if (--controlDivider <= 0) {
			controlDivider = 8;
			readControls();
		}

		// RESET, by the button or a trigger. A jack that is high when first seen is not a pulse.
		bool reset = false;
		const bool pressed = params[RESET_PARAM].getValue() > 0.5f;
		if (pressed && !resetWas)
			reset = true;
		resetWas = pressed;
		if (inputs[RESET_INPUT].isConnected()) {
			const bool now = high(resetState > 0, inputs[RESET_INPUT].getVoltage());
			if (resetState == 0 && now)
				reset = true;
			resetState = (int) now;
		}
		else
			resetState = -1;
		if (reset) {
			canon.reset();
			resetFlash = 1.f;
		}

		backGate = inputs[BACK_INPUT].isConnected() && high(backGate, inputs[BACK_INPUT].getVoltage());
		controls.back = backGate;

		bool clock = false;
		if (inputs[CLOCK_INPUT].isConnected()) {
			const bool now = high(clockState > 0, inputs[CLOCK_INPUT].getVoltage());
			clock = clockState == 0 && now;
			clockState = (int) now;
		}
		else
			clockState = -1;
		if (clock)
			clockFlash = 1.f;

		canon.process(controls, clock, out);

		for (int v = 0; v < ryne::VOICES; v++) {
			outputs[GATE_OUTPUT + v].setVoltage(out.gate[v] ? 10.f : 0.f);
			outputs[PITCH_OUTPUT + v].setVoltage(out.sounded[v] ? pitchOf(v, out.note[v]) : 0.f);
		}
		outputs[END_OUTPUT].setVoltage(out.end ? 10.f : 0.f);
		outputs[MEET_OUTPUT].setVoltage(out.meet ? 10.f : 0.f);
		outputs[DIFFER_OUTPUT].setVoltage(out.differ ? 10.f : 0.f);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[RESET_LIGHT].setBrightness(resetFlash);
			lights[CLOCK_LIGHT].setBrightness(clockFlash);
			const float fall = 64.f * args.sampleTime / 0.1f;
			resetFlash = std::max(0.f, resetFlash - fall);
			clockFlash = std::max(0.f, clockFlash - fall);
			shown.k = controls;
			shown.count = canon.count();
			shown.begun = canon.begun();
			shown.own = own > 0;
			shown.root = root + voct;
			shown.scale = scale;
			const int from = ryne::placeOfStart(controls.length, controls.start);
			for (int v = 0; v < ryne::VOICES; v++)
				shown.what[v] = ryne::whatIs(controls.length, controls.form, controls.divide[v], from);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TRyneBoneLight : TBase {
	TRyneBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};

// Where things sit, in pixels (the panel is 450 by 380, 30 HP). The screen
// under the title. On the left the loop: its three knobs each with a jack,
// then ROOT and SCALE with theirs and RESET, then CLOCK and BACK. On the right
// a row for each voice: DIVIDE, LAG, DENSITY, OCT, and on the plate GATE and
// PITCH. END, MEET and DIFFER on a plate beneath.
inline float lx(int i) { return 38.f + 54.f * (float) i; }
inline float vy(int v) { return 152.f + 40.f * (float) v; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 422.f, SCREEN_H = 74.f;
const float Y_K1 = 148.f, Y_J1 = 192.f, Y_K2 = 244.f, Y_J2 = 288.f, ROW = 340.f;
const float X_NUM = 200.f, X_DIVIDE = 224.f, X_LAG = 264.f, X_DENSITY = 304.f, X_OCT = 340.f, X_GATE = 382.f, X_PITCH = 420.f;
const float X_END = 322.f, X_MEET = 371.f, X_DIFFER = 420.f, X_LOGO = 240.f, X_RULE = 182.f;

struct RyneScreen : TransparentWidget {
	Ryne* module = NULL;

	// With no module, the module as it comes, twenty clocks in.
	static const Shown& sample() {
		static Shown s;
		static bool made = false;
		if (!made) {
			made = true;
			s.count = 20;
			s.begun = true;
			for (int v = 0; v < ryne::VOICES; v++)
				s.what[v] = ryne::whatIs(s.k.length, s.k.form, s.k.divide[v], 0);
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

		// Four rows, one a voice; time runs left to right, 32 clocks of it, with a line at now. Each
		// step is a block as long as the voice holds it and as high as its note, lit where it is a hit.
		const float x0 = 10.f, per = 9.8f, rowH = 13.f, top = 5.f;
		const int before = 6, after = 26;
		const float now = x0 + (float) before * per;
		for (int v = 0; v < ryne::VOICES; v++) {
			const float base = top + rowH * (float) (v + 1) - 1.5f;
			nvgBeginPath(vg);
			nvgRect(vg, x0, base + 0.2f, (float) (before + after) * per, 0.5f);
			nvgFillColor(vg, rule);
			nvgFill(vg);
			long c = s.count - before;
			while (c < s.count + after) {
				const long begins = ryne::Canon::stepStart(s.k, v, c);
				const long ends = begins + std::max(1, std::min((int) ryne::DIVIDE_MOST, s.k.divide[v]));
				const int place = ryne::Canon::placeAt(s.k, v, c);
				const bool hit = ryne::hitAt(s.k.length, s.k.form, place, s.k.density[v]);
				const float tall = 2.f + (float) ryne::noteAt(s.k.length, s.k.form, place) * (8.5f / 7.f);
				const float xa = std::max(x0, x0 + (float) (begins - (s.count - before)) * per);
				const float xb = std::min(x0 + (float) (before + after) * per, x0 + (float) (ends - (s.count - before)) * per);
				const bool current = s.begun && begins <= s.count && s.count < ends;
				nvgBeginPath(vg);
				nvgRect(vg, xa + 0.6f, base - tall, std::max(0.6f, xb - xa - 1.2f), tall);
				nvgFillColor(vg, hit ? (current ? blood : bone) : nvgRGBA(0x4a, 0x47, 0x40, 0x90));
				nvgFill(vg);
				c = ends;
			}
		}
		nvgBeginPath(vg);
		nvgRect(vg, now - 0.3f, top - 1.f, 0.6f, rowH * 4.f + 2.f);
		nvgFillColor(vg, ash);
		nvgFill(vg);

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 4.8f);
			nvgTextLetterSpacing(vg, 0.6f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			const float tx = x0 + (float) (before + after) * per + 8.f;
			for (int v = 0; v < ryne::VOICES; v++) {
				nvgFillColor(vg, s.what[v].kind == ryne::SAME ? bone : ash);
				nvgText(vg, tx, top + rowH * (float) (v + 1) - 3.5f, voiceText(s.what[v], ryne::lengthOf(s.k.length), s.k.divide[v], s.k.lag[v]).c_str(), NULL);
			}
			const int P = ryne::lengthOf(s.k.length);
			std::string line = string::f("%d STEPS   FORM %d OF %d   ", P, s.k.form + 1, ryne::formsOf(s.k.length));
			if (s.begun) {
				long at = (s.count + ryne::placeOfStart(s.k.length, s.k.start)) % P;
				if (at < 0)
					at += P;
				line += string::f("AT %ld", at);
			}
			else
				line += "WAITING FOR A CLOCK";
			nvgFillColor(vg, s.begun ? ash : dim);
			nvgText(vg, x0, 68.f, line.c_str(), NULL);
			std::string notes = s.own ? "NOTES BY CABLE" : (s.scale == ryne::EVEN_STEPS ? "EIGHT EVEN STEPS" : noteName(s.root) + " " + ryne::scaleName(s.scale));
			for (char& ch : notes)
				ch = (char) std::toupper((unsigned char) ch);
			nvgFillColor(vg, ash);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgText(vg, w - 8.f, 68.f, notes.c_str(), NULL);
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

struct RyneLabels : TransparentWidget {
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
		const float end = nvgText(vg, 16.f, 21.f, "RYNE", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "CANON REGISTER", NULL);

		// each knob that has a jack is joined to it; and a rule stands between the loop and the voices
		nvgBeginPath(vg);
		for (int i = 0; i < 3; i++)
			nvgRect(vg, lx(i) - 0.3f, Y_K1 + 20.f, 0.6f, Y_J1 - Y_K1 - 33.f);
		for (int i = 0; i < 2; i++)
			nvgRect(vg, lx(i) - 0.3f, Y_K2 + 20.f, 0.6f, Y_J2 - Y_K2 - 33.f);
		nvgRect(vg, lx(2) - 0.3f, Y_K2 + 13.f, 0.6f, Y_J2 - Y_K2 - 26.f);
		nvgRect(vg, X_RULE, 122.f, 0.6f, 235.f);
		nvgFillColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgFill(vg);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const first[3] = {"LENGTH", "FORM", "START"};
		for (int i = 0; i < 3; i++)
			nvgText(vg, lx(i) + 0.75f, Y_K1 - 21.f, first[i], NULL);
		nvgText(vg, lx(0) + 0.75f, Y_K2 - 21.f, "ROOT", NULL);
		nvgText(vg, lx(1) + 0.75f, Y_K2 - 21.f, "SCALE", NULL);
		nvgText(vg, lx(2) + 0.75f, Y_K2 - 17.f, "RESET", NULL);
		nvgText(vg, lx(0) + 0.75f, ROW - 17.f, "CLOCK", NULL);
		nvgText(vg, lx(1) + 0.75f, ROW - 17.f, "BACK", NULL);
		nvgText(vg, X_DIVIDE + 0.75f, vy(0) - 19.f, "DIVIDE", NULL);
		nvgText(vg, X_LAG + 0.75f, vy(0) - 19.f, "LAG", NULL);
		nvgText(vg, X_DENSITY + 0.75f, vy(0) - 19.f, "DENSITY", NULL);
		nvgText(vg, X_OCT + 0.75f, vy(0) - 19.f, "OCT", NULL);

		// the voices' numbers, and what is under ROOT and SCALE
		nvgFillColor(vg, ash);
		for (int v = 0; v < ryne::VOICES; v++)
			nvgText(vg, X_NUM, vy(v) + 2.5f, std::to_string(v + 1).c_str(), NULL);
		nvgFontSize(vg, 4.8f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, lx(0) - 14.f, Y_J2 + 3.f, "V/OCT", NULL);
		nvgText(vg, lx(1) - 14.f, Y_J2 + 3.f, "NOTES", NULL);

		// The outputs, on the bone plates.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgText(vg, X_GATE + 0.6f, vy(0) - 17.5f, "GATE", NULL);
		nvgText(vg, X_PITCH + 0.6f, vy(0) - 17.5f, "PITCH", NULL);
		nvgText(vg, X_END + 0.6f, ROW - 17.5f, "END", NULL);
		nvgText(vg, X_MEET + 0.6f, ROW - 17.5f, "MEET", NULL);
		nvgText(vg, X_DIFFER + 0.6f, ROW - 17.5f, "DIFFER", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct RyneWidget : ModuleWidget {
	RyneWidget(Ryne* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Ryne.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		RyneLabels* labels = new RyneLabels;
		labels->box.size = box.size;
		addChild(labels);

		RyneScreen* screen = new RyneScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		for (int i = 0; i < 3; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(lx(i), Y_K1), module, Ryne::LENGTH_PARAM + i));
			addInput(createInputCentered<PJ301MPort>(Vec(lx(i), Y_J1), module, Ryne::LENGTH_INPUT + i));
		}
		addParam(createParamCentered<RoundBlackKnob>(Vec(lx(0), Y_K2), module, Ryne::ROOT_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(lx(1), Y_K2), module, Ryne::SCALE_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(lx(0), Y_J2), module, Ryne::VOCT_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(lx(1), Y_J2), module, Ryne::NOTES_INPUT));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TRyneBoneLight<>>>>(Vec(lx(2), Y_K2), module, Ryne::RESET_PARAM, Ryne::RESET_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(lx(2), Y_J2), module, Ryne::RESET_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(lx(0), ROW), module, Ryne::CLOCK_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(lx(1), ROW), module, Ryne::BACK_INPUT));
		addChild(createLightCentered<SmallSimpleLight<TRyneBoneLight<>>>(Vec(lx(0) + 21.f, ROW), module, Ryne::CLOCK_LIGHT));

		for (int v = 0; v < ryne::VOICES; v++) {
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_DIVIDE, vy(v)), module, Ryne::DIVIDE_PARAM + v));
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_LAG, vy(v)), module, Ryne::LAG_PARAM + v));
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_DENSITY, vy(v)), module, Ryne::DENSITY_PARAM + v));
			addParam(createParamCentered<CKSSThree>(Vec(X_OCT, vy(v)), module, Ryne::OCT_PARAM + v));
			addOutput(createOutputCentered<PJ301MPort>(Vec(X_GATE, vy(v)), module, Ryne::GATE_OUTPUT + v));
			addOutput(createOutputCentered<PJ301MPort>(Vec(X_PITCH, vy(v)), module, Ryne::PITCH_OUTPUT + v));
		}
		addOutput(createOutputCentered<PJ301MPort>(Vec(X_END, ROW), module, Ryne::END_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(X_MEET, ROW), module, Ryne::MEET_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(X_DIFFER, ROW), module, Ryne::DIFFER_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		Ryne* m = dynamic_cast<Ryne*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Gate length", {"A trigger of 1 ms", "Half the step", "The whole step: hits in a row run together"},
			[=]() { return m->gateLength; },
			[=](int i) { m->gateLength = i; }));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Ryne* m = dynamic_cast<Ryne*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Ryne* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to ryne-selftest.log in the Rack user folder.
void RyneWidget::selfTest(Ryne* m) {
	FILE* log = std::fopen(asset::user("ryne-selftest.log").c_str(), "w");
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
		for (int o = 0; o < Ryne::OUTPUTS_LEN; o++) {
			const float v = volts(o);
			finite = finite && std::isfinite(v);
			most = std::max(most, std::fabs(v));
		}
	};
	auto run = [&](int samples) {
		for (int i = 0; i < samples; i++)
			step();
	};
	auto fresh = [&]() {
		for (int p = 0; p < Ryne::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Ryne::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Ryne::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		m->onReset();
		m->resetWas = false;
		plug(Ryne::CLOCK_INPUT, 0.f);
		run(16);
	};
	// One clock of 480 samples, the pulse high for the first 48. Says which gates rose in it.
	bool rose[Ryne::OUTPUTS_LEN];
	auto clock = [&]() {
		bool was[Ryne::OUTPUTS_LEN];
		for (int o = 0; o < Ryne::OUTPUTS_LEN; o++) {
			was[o] = volts(o) >= 5.f;
			rose[o] = false;
		}
		for (int i = 0; i < 480; i++) {
			m->inputs[Ryne::CLOCK_INPUT].setVoltage(i < 48 ? 10.f : 0.f);
			step();
			for (int o = 0; o < Ryne::OUTPUTS_LEN; o++) {
				const bool now = volts(o) >= 5.f;
				rose[o] = rose[o] || (now && !was[o]);
				was[o] = now;
			}
		}
	};
	auto press = [&]() {
		set(Ryne::RESET_PARAM, 1.f);
		step();
		set(Ryne::RESET_PARAM, 0.f);
		run(16);
	};

	// As it comes.
	fresh();
	run(4800);
	{
		bool quiet = true;
		for (int o = 0; o < Ryne::OUTPUTS_LEN; o++)
			quiet = quiet && volts(o) == 0.f;
		check(quiet && !m->shown.begun, "as it comes, with no clock yet, every output is at 0 V and the screen says it is waiting");
		check(text(Ryne::LENGTH_PARAM) == "63 steps" && text(Ryne::FORM_PARAM) == "1 of 6" && text(Ryne::START_PARAM) == "step 0 of 63" && text(Ryne::ROOT_PARAM) == "C3" && text(Ryne::SCALE_PARAM) == "minor pentatonic",
			"the knobs say: " + text(Ryne::LENGTH_PARAM) + "; " + text(Ryne::FORM_PARAM) + "; " + text(Ryne::START_PARAM) + "; " + text(Ryne::ROOT_PARAM) + "; " + text(Ryne::SCALE_PARAM));
		check(text(Ryne::DIVIDE_PARAM) == "every clock: the line" && text(Ryne::DIVIDE_PARAM + 1) == "2 clocks a step: the same line, slower" && text(Ryne::DIVIDE_PARAM + 2) == "4 clocks a step: the same line, slower" && text(Ryne::DIVIDE_PARAM + 3) == "3 clocks a step: a loop of 21",
			"the voices: " + text(Ryne::DIVIDE_PARAM) + "; " + text(Ryne::DIVIDE_PARAM + 1) + "; " + text(Ryne::DIVIDE_PARAM + 2) + "; " + text(Ryne::DIVIDE_PARAM + 3));
		check(text(Ryne::LAG_PARAM) == "none" && text(Ryne::DENSITY_PARAM) == "4 eighths: the loop itself" && text(Ryne::OCT_PARAM) == "An octave up" && text(Ryne::OCT_PARAM + 1) == "As it is" && text(Ryne::OCT_PARAM + 2) == "An octave down",
			"and: LAG " + text(Ryne::LAG_PARAM) + "; DENSITY " + text(Ryne::DENSITY_PARAM) + "; OCT " + text(Ryne::OCT_PARAM) + ", " + text(Ryne::OCT_PARAM + 1) + ", " + text(Ryne::OCT_PARAM + 2));
	}

	// The canon: 252 clocks, the gates and pitches written down.
	{
		const int N = 252;
		std::vector<int> g[ryne::VOICES];
		std::vector<float> p[ryne::VOICES];
		int ends = 0, firstEnd = -1, meets = 0, differs = 0;
		bool differRight = true;
		for (int t = 0; t < N; t++) {
			clock();
			for (int v = 0; v < ryne::VOICES; v++) {
				g[v].push_back(rose[Ryne::GATE_OUTPUT + v]);
				p[v].push_back(volts(Ryne::PITCH_OUTPUT + v));
			}
			if (rose[Ryne::END_OUTPUT]) {
				ends++;
				if (firstEnd < 0)
					firstEnd = t;
			}
			meets += rose[Ryne::MEET_OUTPUT];
			differs += rose[Ryne::DIFFER_OUTPUT];
			const bool h0 = ryne::hitAt(3, 0, ryne::Canon::placeAt(m->controls, 0, t), 4), h1 = ryne::hitAt(3, 0, ryne::Canon::placeAt(m->controls, 1, t), 4);
			differRight = differRight && rose[Ryne::DIFFER_OUTPUT] == (h0 != h1);
		}
		int hits = 0;
		bool loops = true;
		for (int t = 0; t < 63; t++) {
			hits += g[0][t];
			loops = loops && g[0][t] == g[0][t + 63];
		}
		check(hits == 32 && loops, string::f("the first voice hits on %d of 63 clocks, and the same again the next time round", hits));
		// the second voice: the first's rhythm at half speed, somewhere in it
		int by = -1;
		for (int k = 0; k < 63 && by < 0; k++) {
			bool same = true;
			for (int u = 0; u < 63 && same; u++)
				same = g[1][2 * u] == g[0][(u + k) % 63];
			if (same)
				by = k;
		}
		bool locked = true, lower = true;
		for (int t = 0; t < N; t++) {
			if (t % 2 == 0)
				locked = locked && g[1][t] == g[0][t];
			else
				locked = locked && !g[1][t];
			if (t % 4 == 0)
				locked = locked && g[2][t] == g[0][t];
			if (t % 2 == 0 && g[1][t])
				lower = lower && std::fabs(p[0][t] - p[1][t] - 1.f) < 1e-4f;
			if (t % 4 == 0 && g[2][t])
				lower = lower && std::fabs(p[0][t] - p[2][t] - 2.f) < 1e-4f;
		}
		check(by >= 0 && locked, string::f("the second voice plays the first voice's rhythm at half speed (begun %d steps on), and hits only when the first does; the third at a quarter likewise", by));
		check(lower, "and when they hit, the second sounds the first voice's note an octave down, and the third two octaves down");
		// the fourth: a loop of 21 steps of three clocks
		bool kin = true;
		for (int t = 0; t + 63 < N; t++)
			kin = kin && g[3][t] == g[3][t + 63];
		int kinHits = 0;
		for (int t = 0; t < 63; t++)
			kinHits += g[3][t];
		check(kin && kinHits > 0 && kinHits < 21, string::f("the fourth voice comes round every 63 clocks: 21 steps of three, %d of them hits", kinHits));
		check(ends == 3 && firstEnd == 63, string::f("END came %d times in %d clocks, first on the clock that begins the second time round", ends, N));
		check(meets > 0 && differs > 0 && differRight, string::f("MEET came on %d clocks and DIFFER on %d, DIFFER wherever one of the first two is on a hit and the other is not", meets, differs));
		check(m->shown.begun && m->shown.count == N - 1 && m->shown.what[1].kind == ryne::SAME && m->shown.what[3].kind == ryne::KIN && m->shown.what[3].period == 21, "the screen has the count, and what each voice is");
	}

	// Pitches.
	fresh();
	set(Ryne::DENSITY_PARAM, 8.f);
	set(Ryne::OCT_PARAM, 1.f);
	run(16);
	{
		bool right = true;
		float low = 100.f, top = -100.f;
		for (int t = 0; t < 63; t++) {
			clock();
			const float want = -1.f + ryne::noteVolts(3, ryne::noteAt(3, 0, t));
			right = right && std::fabs(volts(Ryne::PITCH_OUTPUT) - want) < 1e-4f;
			low = std::min(low, volts(Ryne::PITCH_OUTPUT));
			top = std::max(top, volts(Ryne::PITCH_OUTPUT));
		}
		check(right && std::fabs(low + 1.f) < 1e-4f && std::fabs(top - (-1.f + 1.f + 5.f / 12.f)) < 1e-4f, string::f("DENSITY full on the first voice: every step a hit, its pitch the eight notes of the minor pentatonic from C3 (%.3f V to %.3f V)", low, top));
		plug(Ryne::VOCT_INPUT, 1.f);
		set(Ryne::SCALE_PARAM, 0.f);
		set(Ryne::ROOT_PARAM, 26.f);
		press();
		bool up = true;
		for (int t = 0; t < 20; t++) {
			clock();
			up = up && std::fabs(volts(Ryne::PITCH_OUTPUT) - (-3.f + 26.f / 12.f + 1.f + ryne::noteVolts(0, ryne::noteAt(3, 0, t)))) < 1e-4f;
		}
		check(up && text(Ryne::ROOT_PARAM) == "D3" && text(Ryne::SCALE_PARAM) == "major", "ROOT at D3, SCALE at major and 1 V at V/OCT: the notes of D major an octave up");
		unplug(Ryne::VOCT_INPUT);
		m->inputs[Ryne::NOTES_INPUT].channels = 3;
		m->inputs[Ryne::NOTES_INPUT].setVoltage(0.f, 0);
		m->inputs[Ryne::NOTES_INPUT].setVoltage(0.25f, 1);
		m->inputs[Ryne::NOTES_INPUT].setVoltage(0.5f, 2);
		press();
		bool cable = true;
		for (int t = 0; t < 30; t++) {
			clock();
			const int n = ryne::noteAt(3, 0, t);
			cable = cable && std::fabs(volts(Ryne::PITCH_OUTPUT) - (0.25f * (float) (n % 3) + (float) (n / 3))) < 1e-4f;
		}
		check(cable && text(Ryne::SCALE_PARAM).find("the cable at NOTES") != std::string::npos, "a cable of three notes at NOTES: the eight are those three, then the same an octave and two octaves higher");
		m->inputs[Ryne::NOTES_INPUT].channels = 0;
		set(Ryne::SCALE_PARAM, 7.f);
		press();
		bool even = true;
		for (int t = 0; t < 30; t++) {
			clock();
			even = even && std::fabs(volts(Ryne::PITCH_OUTPUT) - 1.25f * (float) ryne::noteAt(3, 0, t)) < 1e-4f;
		}
		check(even && text(Ryne::SCALE_PARAM) == "eight even steps", "SCALE at eight even steps: 0 to 8.75 V in steps of 1.25 V, whatever ROOT says");
	}

	// LENGTH, FORM, START and their jacks; RESET; BACK.
	fresh();
	set(Ryne::LENGTH_PARAM, 0.f);
	run(16);
	check(text(Ryne::LENGTH_PARAM) == "7 steps" && text(Ryne::FORM_PARAM) == "1 of 2" && text(Ryne::DIVIDE_PARAM + 3) == "3 clocks a step: the loop backwards", "LENGTH at 7: " + text(Ryne::FORM_PARAM) + ", and the fourth voice is " + text(Ryne::DIVIDE_PARAM + 3));
	plug(Ryne::LENGTH_INPUT, 10.f);
	plug(Ryne::FORM_INPUT, 10.f);
	run(16);
	check(m->controls.length == 5 && m->controls.form == 15, "10 V at LENGTH's jack takes it from 7 to 255, and 10 V at FORM's to the last of the 16 forms");
	unplug(Ryne::LENGTH_INPUT);
	unplug(Ryne::FORM_INPUT);
	set(Ryne::LENGTH_PARAM, 3.f);
	set(Ryne::START_PARAM, 0.5f);
	set(Ryne::DENSITY_PARAM, 8.f);
	set(Ryne::OCT_PARAM, 1.f);
	run(16);
	press();
	clock();
	{
		const float first = volts(Ryne::PITCH_OUTPUT);
		check(text(Ryne::START_PARAM) == "step 31 of 63" && std::fabs(first - (-1.f + ryne::noteVolts(3, ryne::noteAt(3, 0, 31)))) < 1e-4f, "START half way: after RESET the first clock plays step 31");
		std::vector<float> forward;
		forward.push_back(first);
		for (int t = 1; t <= 20; t++) {
			clock();
			forward.push_back(volts(Ryne::PITCH_OUTPUT));
		}
		plug(Ryne::BACK_INPUT, 10.f);
		bool retraced = true;
		for (int t = 19; t >= 0; t--) {
			clock();
			retraced = retraced && volts(Ryne::PITCH_OUTPUT) == forward[(size_t) t];
		}
		check(retraced, "a gate at BACK: twenty clocks forwards and twenty back, and the pitches come again in the other order");
		unplug(Ryne::BACK_INPUT);
		plug(Ryne::RESET_INPUT, 0.f);
		run(4);
		plug(Ryne::RESET_INPUT, 10.f);
		run(48);
		plug(Ryne::RESET_INPUT, 0.f);
		clock();
		check(volts(Ryne::PITCH_OUTPUT) == first && m->canon.count() == 0, "a trigger at RESET: the next clock plays START's place again");
		plug(Ryne::START_INPUT, 2.5f);
		run(16);
		clock();
		check(std::fabs(volts(Ryne::PITCH_OUTPUT) - (-1.f + ryne::noteVolts(3, ryne::noteAt(3, 0, ryne::placeOfStart(3, 0.75f) + 1)))) < 1e-4f, "2.5 V at START's jack moves the place a quarter of the way round as it plays");
	}

	// Gate lengths.
	fresh();
	set(Ryne::DENSITY_PARAM, 8.f);
	run(16);
	{
		clock();
		clock();
		int on = 0;
		for (int i = 0; i < 480; i++) {
			m->inputs[Ryne::CLOCK_INPUT].setVoltage(i < 48 ? 10.f : 0.f);
			step();
			on += volts(Ryne::GATE_OUTPUT) >= 5.f;
		}
		check(on == 240, string::f("as it comes a gate is half the step: high for %d of the 480 samples between clocks", on));
		m->gateLength = 0;
		run(16);
		on = 0;
		for (int i = 0; i < 480; i++) {
			m->inputs[Ryne::CLOCK_INPUT].setVoltage(i < 48 ? 10.f : 0.f);
			step();
			on += volts(Ryne::GATE_OUTPUT) >= 5.f;
		}
		check(on == 48, "\"A trigger of 1 ms\" in the menu: 1 ms");
		m->gateLength = 2;
		run(16);
		on = 0;
		for (int k = 0; k < 3; k++)
			for (int i = 0; i < 480; i++) {
				m->inputs[Ryne::CLOCK_INPUT].setVoltage(i < 48 ? 10.f : 0.f);
				step();
				on += volts(Ryne::GATE_OUTPUT) >= 5.f;
			}
		check(on == 1440, "\"The whole step\": hits in a row run together");
		json_t* j = m->dataToJson();
		m->gateLength = 1;
		m->dataFromJson(j);
		json_decref(j);
		check(m->gateLength == 2, "the gate length is kept with the patch");
	}
	fresh();
	unplug(Ryne::CLOCK_INPUT);
	run(16);
	plug(Ryne::CLOCK_INPUT, 10.f);
	run(480);
	check(!m->canon.begun(), "a CLOCK jack found high when its cable goes in is not a clock");

	// Every knob and jack at its ends.
	finite = true;
	most = 0.f;
	for (int round = 0; round < 6; round++) {
		fresh();
		for (int p = 0; p < Ryne::PARAMS_LEN; p++)
			set(p, (round + p) % 2 ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		set(Ryne::RESET_PARAM, 0.f);
		for (int i = 0; i < Ryne::INPUTS_LEN; i++)
			plug(i, (round + i) % 3 == 0 ? 10.f : ((round + i) % 3 == 1 ? -10.f : 5.f));
		m->inputs[Ryne::NOTES_INPUT].channels = round % 2 ? 16 : 0;
		m->gateLength = round % 3;
		for (long i = 0; i < 96000; i++) {
			m->inputs[Ryne::CLOCK_INPUT].setVoltage((i / 37) % 2 ? 10.f : 0.f);
			m->inputs[Ryne::BACK_INPUT].setVoltage((i / 9000) % 2 ? 10.f : 0.f);
			m->inputs[Ryne::RESET_INPUT].setVoltage((i / 20000) % 2 ? 10.f : 0.f);
			step();
		}
	}
	check(finite && most <= 10.f, string::f("every knob and jack at its ends: every output a number, none over 10 V (%.1f V)", most));

	// leave it as it came
	fresh();
	unplug(Ryne::CLOCK_INPUT);
	for (int o = 0; o < Ryne::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelRyne = createModel<Ryne, RyneWidget>("Ryne");
