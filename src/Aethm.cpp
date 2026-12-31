// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Æðm: a choir of separate singers in four parts, who run out of breath,
// breathe in turn or together, and tire and sink flat. The engine is in
// src/aethm/, with no Rack code; this is the module around it, its screen
// and its panel.
#include "plugin.hpp"
#include "aethm/Choir.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

std::string timeText(float seconds) {
	if (seconds < 1.f)
		return string::f("%.0f ms", 1000.f * seconds);
	if (seconds < 100.f)
		return string::f("%.1f s", seconds);
	return string::f("%.0f min", seconds / 60.f);
}

// TIRE: how long an unbroken note takes to tire them wholly, and how far they have sunk by then.
float tireSeconds(float tire) { return 120.f * std::pow(1.f / 6.f, 2.f * tire - 1.f) / std::min(1.f, tire / 0.05f); }
float tireCents(float tire) { return tire >= 0.5f ? 200.f * tire : 100.f; }

// A pitch in volts (0 V middle C) as a note's name, with the cents it is off by.
std::string noteText(float volts) {
	static const char* const NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	const float semis = 12.f * volts;
	const int near = (int) std::lround(semis);
	const int cents = (int) std::lround(100.f * (semis - (float) near));
	const int name = ((near % 12) + 12) % 12, octave = 4 + (near - name) / 12;
	std::string s = string::f("%s%d", NAMES[name], octave);
	return cents ? s + string::f(" %+d cents", cents) : s;
}

} // namespace

struct Aethm : Module {
	enum ParamId {
		SINGERS_PARAM, VOWEL_PARAM, THROAT_PARAM, LOUD_PARAM, SCATTER_PARAM, VIBRATO_PARAM, TOGETHER_PARAM, LUNGS_PARAM,
		WIDTH_PARAM, ENTRY_PARAM, LISTEN_PARAM, BREATH_PARAM, TIRE_PARAM, BREATHE_PARAM, NOTE_PARAM, TUNE_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT_1_INPUT, VOCT_2_INPUT, VOCT_3_INPUT, VOCT_4_INPUT, GATE_1_INPUT, GATE_2_INPUT, GATE_3_INPUT, GATE_4_INPUT,
		BREATHE_INPUT, NOTE_INPUT, VOWEL_INPUT, THROAT_INPUT, LOUD_INPUT, SCATTER_INPUT, VIBRATO_INPUT, TOGETHER_INPUT,
		SINGERS_INPUT,
		INPUTS_LEN
	};
	enum OutputId { OUT_L_OUTPUT, OUT_R_OUTPUT, PART_1_OUTPUT, PART_2_OUTPUT, PART_3_OUTPUT, PART_4_OUTPUT, AIR_OUTPUT, GASP_OUTPUT, FLAT_OUTPUT, OUTPUTS_LEN };
	enum LightId { BREATHE_LIGHT, NOTE_LIGHT, GASP_LIGHT, LIGHTS_LEN };

	struct VowelQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			static const char* const NAMES[6] = {"HUM", "OO", "OH", "AH", "EH", "EE"};
			const float v = clamp(getValue(), 0.f, 5.f);
			const int near = (int) std::lround(v);
			if (std::fabs(v - (float) near) < 0.04f)
				return NAMES[near];
			const int under = std::min(4, (int) v);
			return string::f("%.0f%% of the way from %s to %s", 100.f * (v - (float) under), NAMES[under], NAMES[under + 1]);
		}
	};
	struct TuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return noteText(getValue()) + " with 0 V at V/OCT"; }
	};
	struct ThroatQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float f = aethm::throatOf(getValue());
			if (std::fabs(f - 1.f) < 0.01f)
				return "as they come";
			return string::f(f < 1.f ? "every resonance %.2f times: larger throats" : "every resonance %.2f times: smaller throats", f);
		}
	};
	struct ListenQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return timeText(aethm::listenOf(getValue())); }
	};
	struct LungsQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return timeText(aethm::lungsOf(getValue())) + " at full voice"; }
	};
	struct TogetherQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "in turn: no more than a quarter of a part at once";
			if (v > 0.995f)
				return "all at once";
			return string::f("%.0f%%: in clumps", 100.f * v);
		}
	};
	struct TireQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v <= 0.f)
				return "they do not tire";
			return string::f("%.0f cents flat after %s of singing without rest", tireCents(v), timeText(tireSeconds(v)).c_str());
		}
	};

	aethm::Choir choir;
	aethm::Controls controls;
	aethm::PartIn in[aethm::PARTS];
	aethm::Output out;

	float rate = 0.f, tune = 0.f;
	int breatheGate = -1, noteGate = -1; // the two trigger jacks as last seen: -1 before they have been
	bool breatheButton = false, noteButton = false;
	dsp::PulseGenerator gaspPulse;
	float breatheShown = 0.f, noteShown = 0.f, gaspShown = 0.f;
	int lightDivider = 0, controlDivider = 0;
	int singersNow = 8; // as last counted: a voltage must pass a number by a little before the number changes

	Aethm() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(SINGERS_PARAM, 1.f, 16.f, 8.f, "Singers to a part");
		paramQuantities[SINGERS_PARAM]->snapEnabled = true;
		configParam<VowelQuantity>(VOWEL_PARAM, 0.f, 5.f, 3.f, "Vowel: HUM, OO, OH, AH, EH, EE, and anywhere between");
		configParam<ThroatQuantity>(THROAT_PARAM, 0.f, 1.f, 0.5208f, "Throat: every singer's throat larger or smaller. Giants at one end, children at the other");
		configParam(LOUD_PARAM, 0.f, 1.f, 0.75f, "Loud: how hard they sing. Soft is quiet, dull and breathy; loud is bright and uses breath faster", "%", 0.f, 100.f);
		configParam(SCATTER_PARAM, 0.f, aethm::SCATTER_MOST, 15.f, "Scatter: how far apart in pitch the singers of a part are", " cents");
		configParam(VIBRATO_PARAM, 0.f, aethm::VIBRATO_MOST, 16.7f, "Vibrato: how wide, either way. Each singer has their own", " cents");
		configParam<TogetherQuantity>(TOGETHER_PARAM, 0.f, 1.f, 0.f, "Together: whether the singers of a part breathe in turn, in clumps, or all at once");
		configParam<LungsQuantity>(LUNGS_PARAM, 0.f, 1.f, 0.5352f, "Lungs: how long a breath lasts");
		configParam(WIDTH_PARAM, 0.f, 1.f, 0.75f, "Width: how wide the choir stands, from left to right", "%", 0.f, 100.f);
		configParam(ENTRY_PARAM, 0.f, aethm::ENTRY_MOST, 0.04f, "Entry: how ragged the starts and stops are", " ms", 0.f, 1000.f);
		configParam<ListenQuantity>(LISTEN_PARAM, 0.f, 1.f, 0.4128f, "Listen: how soon the singers close in on a new note");
		configParam(BREATH_PARAM, 0.f, 1.f, 0.2f, "Breath: how much breath is heard, in the tone and when they breathe in", "%", 0.f, 100.f);
		configParam<TireQuantity>(TIRE_PARAM, 0.f, 1.f, 0.f, "Tire: how fast the choir tires and sinks flat");
		configParam<TuneQuantity>(TUNE_PARAM, -3.f, 3.f, 0.f, "Tune: the whole choir up or down, three octaves either way");
		configButton(BREATHE_PARAM, "Breathe: every singer who is singing breathes now");
		configButton(NOTE_PARAM, "Note: give them the note again. The pitch comes back up; they are no less tired");
		static const char* const NTH[4] = {"first", "second", "third", "fourth"};
		for (int p = 0; p < aethm::PARTS; p++) {
			configInput(VOCT_1_INPUT + p, p == 0 ? std::string("The first part's note, 1 V/oct, added to TUNE: 0 V is middle C with TUNE in the middle") : string::f("The %s part's note, 1 V/oct (takes the %s part's when it has no cable)", NTH[p], NTH[p - 1]));
			configInput(GATE_1_INPUT + p, string::f("The %s part's gate: its singers sing while it is high, as hard as it is high (10 V is full). With no cable the part is silent", NTH[p]));
			configOutput(PART_1_OUTPUT + p, string::f("The %s part alone", NTH[p]));
		}
		configInput(BREATHE_INPUT, "Breathe: a trigger, and every singer who is singing breathes now");
		configInput(NOTE_INPUT, "Note: a trigger, and the pitch comes back up");
		configInput(SINGERS_INPUT, "Singers CV: 0 to 10 V across the knob, added to it. Two thirds of a volt is a singer");
		configInput(VOWEL_INPUT, "Vowel CV: 0 to 10 V across the knob, added to it");
		configInput(THROAT_INPUT, "Throat CV: 0 to 10 V across the knob, added to it");
		configInput(LOUD_INPUT, "Loud CV: 0 to 10 V across the knob, added to it");
		configInput(SCATTER_INPUT, "Scatter CV: 0 to 10 V across the knob, added to it");
		configInput(VIBRATO_INPUT, "Vibrato CV: 0 to 10 V across the knob, added to it");
		configInput(TOGETHER_INPUT, "Together CV: 0 to 10 V across the knob, added to it");
		configOutput(OUT_L_OUTPUT, "The choir, left (both sides when the right has no cable)");
		configOutput(OUT_R_OUTPUT, "The choir, right");
		configOutput(AIR_OUTPUT, "Air: how full the singers' lungs are, taken together, 0 to 10 V");
		configOutput(GASP_OUTPUT, "Gasp: a trigger when half or more of a part begin a breath together");
		configOutput(FLAT_OUTPUT, "Flat: how far the choir has sunk, at 1 V/oct. 0 V in tune, -83 mV a semitone flat");
		paramQuantities[BREATHE_PARAM]->randomizeEnabled = false;
		paramQuantities[NOTE_PARAM]->randomizeEnabled = false;
		choir.reset(random::u32());
	}

	void onReset() override {
		breatheGate = noteGate = -1;
		controlDivider = 0;
		choir.reset(random::u32());
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		choir.setRate(rate);
	}

	// a knob with the jack under it: 10 V covers the knob
	float knob(int param, int input, float least, float most) { return clamp(params[param].getValue() + inputs[input].getVoltage() * 0.1f * (most - least), least, most); }

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			choir.setRate(rate);
		}

		if (--controlDivider <= 0) {
			controlDivider = 8;
			aethm::Controls& c = controls;
			{
				// a voltage that sits between two numbers does not flicker a singer in and out
				const float asked = knob(SINGERS_PARAM, SINGERS_INPUT, 1.f, (float) aethm::SINGERS);
				if (std::fabs(asked - (float) singersNow) > 0.6f)
					singersNow = (int) std::lround(asked);
				c.singers = singersNow = clamp(singersNow, 1, aethm::SINGERS);
			}
			c.vowel = knob(VOWEL_PARAM, VOWEL_INPUT, 0.f, aethm::VOWEL_MOST);
			c.throat = aethm::throatOf(knob(THROAT_PARAM, THROAT_INPUT, 0.f, 1.f));
			c.loud = knob(LOUD_PARAM, LOUD_INPUT, 0.f, 1.f);
			c.scatter = knob(SCATTER_PARAM, SCATTER_INPUT, 0.f, aethm::SCATTER_MOST);
			c.vibrato = knob(VIBRATO_PARAM, VIBRATO_INPUT, 0.f, aethm::VIBRATO_MOST);
			c.together = knob(TOGETHER_PARAM, TOGETHER_INPUT, 0.f, 1.f);
			c.lungs = aethm::lungsOf(params[LUNGS_PARAM].getValue());
			c.width = params[WIDTH_PARAM].getValue();
			c.entry = params[ENTRY_PARAM].getValue();
			c.listen = aethm::listenOf(params[LISTEN_PARAM].getValue());
			c.breath = params[BREATH_PARAM].getValue();
			c.tire = params[TIRE_PARAM].getValue();
			tune = params[TUNE_PARAM].getValue();
		}

		// the parts: a part with no V/OCT cable takes the note of the part before
		float volts = 0.f;
		for (int p = 0; p < aethm::PARTS; p++) {
			if (inputs[VOCT_1_INPUT + p].isConnected())
				volts = inputs[VOCT_1_INPUT + p].getVoltage();
			in[p].volts = volts + tune;
			in[p].patched = inputs[GATE_1_INPUT + p].isConnected();
			in[p].gate = inputs[GATE_1_INPUT + p].getVoltage();
		}

		// BREATHE and NOTE: a button and a jack each. A jack found high when first seen is not a press.
		bool pressed = params[BREATHE_PARAM].getValue() > 0.5f;
		bool breathe = pressed && !breatheButton;
		breatheButton = pressed;
		{
			const bool there = inputs[BREATHE_INPUT].isConnected();
			const bool now = there && high(breatheGate > 0, inputs[BREATHE_INPUT].getVoltage());
			breathe = breathe || (breatheGate == 0 && now);
			breatheGate = there ? (int) now : -1;
		}
		pressed = params[NOTE_PARAM].getValue() > 0.5f;
		bool note = pressed && !noteButton;
		noteButton = pressed;
		{
			const bool there = inputs[NOTE_INPUT].isConnected();
			const bool now = there && high(noteGate > 0, inputs[NOTE_INPUT].getVoltage());
			note = note || (noteGate == 0 && now);
			noteGate = there ? (int) now : -1;
		}
		if (breathe) {
			choir.breathe();
			breatheShown = 1.f;
		}
		if (note) {
			choir.giveNote();
			noteShown = 1.f;
		}

		choir.process(controls, in, out);

		if (out.gasp) {
			gaspPulse.trigger(1e-3f);
			gaspShown = 1.f;
		}
		if (outputs[OUT_R_OUTPUT].isConnected())
			outputs[OUT_L_OUTPUT].setVoltage(out.left);
		else
			outputs[OUT_L_OUTPUT].setVoltage(aethm::soft(0.7071f * (out.left + out.right)));
		outputs[OUT_R_OUTPUT].setVoltage(out.right);
		for (int p = 0; p < aethm::PARTS; p++)
			outputs[PART_1_OUTPUT + p].setVoltage(out.part[p]);
		outputs[AIR_OUTPUT].setVoltage(out.air);
		outputs[GASP_OUTPUT].setVoltage(gaspPulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[FLAT_OUTPUT].setVoltage(out.flat);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			const float fall = 64.f * args.sampleTime / 0.12f;
			lights[BREATHE_LIGHT].setBrightness(breatheShown);
			lights[NOTE_LIGHT].setBrightness(noteShown);
			lights[GASP_LIGHT].setBrightness(gaspShown);
			breatheShown = std::max(0.f, breatheShown - fall);
			noteShown = std::max(0.f, noteShown - fall);
			gaspShown = std::max(0.f, gaspShown - fall);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TABoneLight : TBase {
	TABoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TABloodLight : TBase {
	TABloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 450 by 380, 30 HP). The screen
// under the title; eight columns: the eight large knobs, a jack under seven
// of them; under them the small knobs, with BREATHE and NOTE each a button
// and a jack, and TUNE; then each part's V/OCT and GATE; and on the plate the nine
// outputs.
inline float col(float i) { return 36.f + 54.f * i; }
inline float outCol(float i) { return 33.f + 48.f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 422.f, SCREEN_H = 74.f;
const float Y_A = 146.f, Y_CV = 182.f, Y_B = 233.f, Y_C = 284.f, ROW = 340.f;

struct AethmScreen : TransparentWidget {
	Aethm* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		// what there is to show: as the module has it, or as a new one's choir would stand, singing
		aethm::Seen seen[aethm::PARTS][aethm::SINGERS];
		float vowel = 3.f, flat = 0.f, tired = 0.f, air = 10.f;
		if (module) {
			for (int p = 0; p < aethm::PARTS; p++)
				for (int k = 0; k < aethm::SINGERS; k++)
					seen[p][k] = module->choir.seen(p, k);
			vowel = module->controls.vowel;
			flat = module->choir.flatCents();
			tired = module->choir.tiredness();
			air = module->out.air;
		}
		else {
			static const float OFF[8] = {-9.f, 14.f, 3.f, -17.f, 8.f, -4.f, 21.f, -12.f};
			float sum = 0.f;
			for (int p = 0; p < aethm::PARTS; p++)
				for (int k = 0; k < 8; k++) {
					aethm::Seen& s = seen[p][k];
					s.member = true;
					s.cents = OFF[(k * 3 + p * 5) % 8];
					s.lung = 0.25f + 0.75f * (float) ((k * 5 + p * 3) % 8) / 7.f;
					s.breathing = (k * 5 + p * 3) % 8 == 0;
					s.level = s.breathing ? 0.f : 1.f;
					if (s.breathing)
						s.lung = 0.5f;
					sum += s.lung;
				}
			air = 10.f * sum / 32.f;
		}

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		const bool text = font && font->handle >= 0;
		if (text)
			nvgFontFaceId(vg, font->handle);

		// the choir: four rows, a mouth for each singer
		static const float SHAPE[6][2] = {{4.2f, 0.7f}, {2.4f, 2.6f}, {3.3f, 3.6f}, {4.1f, 4.8f}, {5.f, 3.f}, {5.4f, 1.7f}}; // half as wide, half as tall
		const float v = clamp(vowel, 0.f, 5.f);
		const int under = std::min(4, (int) v);
		const float between = v - (float) under;
		const float wide = SHAPE[under][0] + (SHAPE[under + 1][0] - SHAPE[under][0]) * between;
		const float tall = SHAPE[under][1] + (SHAPE[under + 1][1] - SHAPE[under][1]) * between;
		const float infoX = w - 100.f;
		int members = 0;
		for (int p = 0; p < aethm::PARTS; p++) {
			const float rowY = 11.5f + 17.f * (float) p;
			if (text) {
				nvgFontSize(vg, 5.6f);
				nvgTextLetterSpacing(vg, 0.f);
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 0xb0));
				char number[2] = {(char) ('1' + p), 0};
				nvgText(vg, 9.f, rowY, number, NULL);
			}
			// the row itself: where a singer on the note sits
			nvgBeginPath(vg);
			nvgMoveTo(vg, 17.f, rowY);
			nvgLineTo(vg, infoX - 12.f, rowY);
			nvgStrokeColor(vg, nvgRGBA(0x3a, 0x38, 0x32, 0x70));
			nvgStrokeWidth(vg, 0.5f);
			nvgStroke(vg);
			for (int k = 0; k < aethm::SINGERS; k++) {
				const aethm::Seen& s = seen[p][k];
				if (!s.member)
					continue;
				members++;
				const float x = 26.f + 18.4f * (float) k;
				const float y = rowY - clamp(s.cents / 8.f, -6.f, 6.f);
				const float lung = clamp(s.lung, 0.f, 1.f);
				if (s.breathing || s.level < 0.03f) {
					// shut: dim while breathing, and brighter at rest the fuller the lungs
					nvgBeginPath(vg);
					nvgMoveTo(vg, x - 3.2f, rowY);
					nvgLineTo(vg, x + 3.2f, rowY);
					nvgStrokeColor(vg, s.breathing ? nvgRGBA(0x7a, 0x76, 0x6c, 0x90) : nvgRGBA(0xd8, 0xd3, 0xc6, (unsigned char) (60.f + 110.f * lung)));
					nvgStrokeWidth(vg, 1.1f);
					nvgStroke(vg);
					continue;
				}
				const float open = clamp(s.level, 0.f, 1.f);
				const unsigned char alpha = (unsigned char) (255.f * (0.3f + 0.7f * lung));
				const bool spent = lung < aethm::SPENT;
				nvgBeginPath(vg);
				nvgEllipse(vg, x, y, 3.2f + (wide - 3.2f) * open, std::max(0.6f, tall * open));
				nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
				nvgFill(vg);
				nvgStrokeColor(vg, spent ? nvgRGBA(0xe0, 0x1c, 0x26, 0xff) : nvgRGBA(0xd8, 0xd3, 0xc6, alpha));
				nvgStrokeWidth(vg, 1.2f);
				nvgStroke(vg);
			}
		}

		// at the right: the vowel, how many they are, how flat, how tired, and the air in them
		nvgBeginPath(vg);
		nvgRect(vg, infoX - 8.f, 6.f, 0.5f, h - 12.f);
		nvgFillColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgFill(vg);
		if (text) {
			nvgTextLetterSpacing(vg, 1.f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFontSize(vg, 12.f);
			nvgFillColor(vg, nvgRGB(0xd8, 0xd3, 0xc6));
			nvgText(vg, infoX, 20.f, aethm::vowelName(vowel), NULL);
			nvgFontSize(vg, 5.6f);
			nvgFillColor(vg, ash);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgText(vg, w - 8.f, 20.f, members == 1 ? "1 SINGER" : string::f("%d SINGERS", members).c_str(), NULL);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgText(vg, infoX, 37.f, "FLAT", NULL);
			nvgText(vg, infoX, 51.f, "TIRED", NULL);
			nvgText(vg, infoX, 65.f, "AIR", NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgFontSize(vg, 7.f);
			nvgFillColor(vg, flat >= 0.5f ? nvgRGB(0xe0, 0x1c, 0x26) : nvgRGB(0xd8, 0xd3, 0xc6));
			nvgText(vg, w - 8.f, 37.f, flat >= 0.5f ? string::f("%.0f CENTS", flat).c_str() : "IN TUNE", NULL);
		}
		const float barX = infoX + 32.f, barW = w - 8.f - barX;
		for (int i = 0; i < 2; i++) {
			const float y = i == 0 ? 46.f : 60.f, amount = clamp(i == 0 ? tired : air / 10.f, 0.f, 1.f);
			nvgBeginPath(vg);
			nvgRect(vg, barX, y, barW, 4.f);
			nvgFillColor(vg, nvgRGB(0x1c, 0x1b, 0x18));
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgRect(vg, barX, y, barW * amount, 4.f);
			nvgFillColor(vg, i == 0 ? nvgRGB(0xe0, 0x1c, 0x26) : nvgRGB(0xd8, 0xd3, 0xc6));
			nvgFill(vg);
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

struct AethmLabels : TransparentWidget {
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
				const float x = col(7) - 4.f - w / 2.f, y = Y_CV + 2.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "\xc3\x86\xc3\x90M", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "BREATHING CHOIR", NULL);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const tops[8] = {"SINGERS", "VOWEL", "THROAT", "LOUD", "SCATTER", "VIBRATO", "TOGETHER", "LUNGS"};
		for (int i = 0; i < 8; i++)
			nvgText(vg, col(i) + 0.75f, Y_A - 21.f, tops[i], NULL);
		static const char* const unders[8] = {"WIDTH", "ENTRY", "LISTEN", "BREATH", "BREATHE", "TIRE", "NOTE", "TUNE"};
		for (int i = 0; i < 8; i++)
			nvgText(vg, col(i) + 0.75f, Y_B - 18.f, unders[i], NULL);
		static const char* const ins[8] = {"V/OCT 1", "GATE 1", "V/OCT 2", "GATE 2", "V/OCT 3", "GATE 3", "V/OCT 4", "GATE 4"};
		for (int i = 0; i < 8; i++)
			nvgText(vg, col(i) + 0.75f, Y_C - 17.f, ins[i], NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		static const char* const outs[9] = {"OUT L", "OUT R", "PART 1", "PART 2", "PART 3", "PART 4", "AIR", "GASP", "FLAT"};
		for (int i = 0; i < 9; i++)
			nvgText(vg, outCol(i) + 0.6f, ROW - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct AethmWidget : ModuleWidget {
	AethmWidget(Aethm* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Aethm.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		AethmLabels* labels = new AethmLabels;
		labels->box.size = box.size;
		addChild(labels);

		AethmScreen* screen = new AethmScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		// the eight large knobs, a jack under seven of them
		static const int big[8] = {Aethm::SINGERS_PARAM, Aethm::VOWEL_PARAM, Aethm::THROAT_PARAM, Aethm::LOUD_PARAM, Aethm::SCATTER_PARAM, Aethm::VIBRATO_PARAM, Aethm::TOGETHER_PARAM, Aethm::LUNGS_PARAM};
		static const int jack[8] = {Aethm::SINGERS_INPUT, Aethm::VOWEL_INPUT, Aethm::THROAT_INPUT, Aethm::LOUD_INPUT, Aethm::SCATTER_INPUT, Aethm::VIBRATO_INPUT, Aethm::TOGETHER_INPUT, -1};
		for (int i = 0; i < 8; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(i), Y_A), module, big[i]));
			if (jack[i] >= 0)
				addInput(createInputCentered<PJ301MPort>(Vec(col(i), Y_CV), module, jack[i]));
		}

		// under them: the small knobs, and BREATHE and NOTE, each a button with its jack
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(0), Y_B), module, Aethm::WIDTH_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(1), Y_B), module, Aethm::ENTRY_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(2), Y_B), module, Aethm::LISTEN_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(3), Y_B), module, Aethm::BREATH_PARAM));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TABoneLight<>>>>(Vec(col(4) - 15.f, Y_B), module, Aethm::BREATHE_PARAM, Aethm::BREATHE_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(4) + 13.f, Y_B), module, Aethm::BREATHE_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(5), Y_B), module, Aethm::TIRE_PARAM));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TABoneLight<>>>>(Vec(col(6) - 15.f, Y_B), module, Aethm::NOTE_PARAM, Aethm::NOTE_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(6) + 13.f, Y_B), module, Aethm::NOTE_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(7), Y_B), module, Aethm::TUNE_PARAM));

		// each part's note and gate
		for (int p = 0; p < aethm::PARTS; p++) {
			addInput(createInputCentered<PJ301MPort>(Vec(col(2 * p), Y_C), module, Aethm::VOCT_1_INPUT + p));
			addInput(createInputCentered<PJ301MPort>(Vec(col(2 * p + 1), Y_C), module, Aethm::GATE_1_INPUT + p));
		}

		static const int outs[9] = {Aethm::OUT_L_OUTPUT, Aethm::OUT_R_OUTPUT, Aethm::PART_1_OUTPUT, Aethm::PART_2_OUTPUT, Aethm::PART_3_OUTPUT, Aethm::PART_4_OUTPUT, Aethm::AIR_OUTPUT, Aethm::GASP_OUTPUT, Aethm::FLAT_OUTPUT};
		for (int i = 0; i < 9; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(outCol(i), ROW), module, outs[i]));
		addChild(createLightCentered<SmallSimpleLight<TABloodLight<>>>(Vec(outCol(7) + 18.f, ROW - 12.f), module, Aethm::GASP_LIGHT));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Aethm* m = dynamic_cast<Aethm*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Aethm* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to aethm-selftest.log in the Rack user folder.
void AethmWidget::selfTest(Aethm* m) {
	FILE* log = std::fopen(asset::user("aethm-selftest.log").c_str(), "w");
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
	bool finite = true;
	float most = 0.f;
	std::vector<float> rec[Aethm::OUTPUTS_LEN];
	auto step = [&]() {
		m->process(args);
		args.frame++;
		for (int o = 0; o < Aethm::OUTPUTS_LEN; o++) {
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
		for (int o = 0; o < Aethm::OUTPUTS_LEN; o++)
			rec[o].clear();
	};
	auto fresh = [&]() {
		// everything as it comes, nothing patched but the outputs, and the choir rested, in tune and the same each time
		for (int p = 0; p < Aethm::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Aethm::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Aethm::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		m->onReset();
		m->choir.reset(5);
		m->breatheButton = m->noteButton = false;
		m->controlDivider = 0;
		run(0.01);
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
	auto press = [&](int param) {
		set(param, 1.f);
		step();
		set(param, 0.f);
		step();
	};
	auto trigger = [&](int input) {
		m->inputs[input].setVoltage(10.f);
		run(0.001);
		m->inputs[input].setVoltage(0.f);
		step();
	};
	auto breathing = [&]() {
		int n = 0;
		for (int p = 0; p < aethm::PARTS; p++)
			n += m->choir.breathingIn(p);
		return n;
	};

	// nothing patched
	fresh();
	run(0.5);
	bool silent = true;
	for (int o = Aethm::OUT_L_OUTPUT; o <= Aethm::PART_4_OUTPUT; o++)
		silent = silent && peak(o) == 0.f;
	check(silent && volts(Aethm::AIR_OUTPUT) == 10.f && volts(Aethm::FLAT_OUTPUT) == 0.f && peak(Aethm::GASP_OUTPUT) == 0.f, "with nothing patched: silence, AIR at 10 V, FLAT at 0 V, no gasp");

	// a V/OCT and no gate is still silence
	fresh();
	plug(Aethm::VOCT_1_INPUT, 0.f);
	run(0.3);
	check(peak(Aethm::OUT_L_OUTPUT) == 0.f, "a note with no gate cable is not sung");

	// one part
	fresh();
	plug(Aethm::VOCT_1_INPUT, 0.f);
	plug(Aethm::GATE_1_INPUT, 10.f);
	run(2.0);
	const float one = rms(Aethm::PART_1_OUTPUT, 0.5, 2.0);
	check(one > 0.6f && one < 2.5f, string::f("a gate at GATE 1: the first part sings, %.2f V rms at PART 1", one));
	check(rms(Aethm::OUT_L_OUTPUT, 0.5, 2.0) > 0.4f && rms(Aethm::OUT_R_OUTPUT, 0.5, 2.0) > 0.05f && rms(Aethm::OUT_L_OUTPUT, 0.5, 2.0) > 1.5f * rms(Aethm::OUT_R_OUTPUT, 0.5, 2.0), string::f("and is at OUT, more on the left (%.2f V and %.2f V)", rms(Aethm::OUT_L_OUTPUT, 0.5, 2.0), rms(Aethm::OUT_R_OUTPUT, 0.5, 2.0)));
	check(peak(Aethm::PART_2_OUTPUT) == 0.f && peak(Aethm::PART_3_OUTPUT) == 0.f && peak(Aethm::PART_4_OUTPUT) == 0.f, "the other parts are silent");
	{
		int members = 0;
		for (int k = 0; k < aethm::SINGERS; k++)
			members += m->choir.seen(0, k).member;
		check(members == 8 && std::fabs(1200.f * std::log2(m->choir.seen(0, 0).hz / aethm::C4)) < 60.f, string::f("eight singers, about middle C (the first at %.1f Hz)", m->choir.seen(0, 0).hz));
	}
	check(volts(Aethm::AIR_OUTPUT) < 9.5f && volts(Aethm::AIR_OUTPUT) > 5.f, string::f("AIR has fallen as they sing (%.2f V)", volts(Aethm::AIR_OUTPUT)));
	m->inputs[Aethm::GATE_1_INPUT].setVoltage(0.f);
	run(1.2);
	check(std::fabs(volts(Aethm::PART_1_OUTPUT)) < 1e-3f && volts(Aethm::AIR_OUTPUT) > 9.9f, "the gate low: they stop, and the rest fills them");

	// with the right not patched, the left is both sides
	fresh();
	plug(Aethm::VOCT_1_INPUT, 0.f);
	plug(Aethm::GATE_1_INPUT, 10.f);
	m->outputs[Aethm::OUT_R_OUTPUT].channels = 0;
	run(2.0);
	const float mono = rms(Aethm::OUT_L_OUTPUT, 0.5, 2.0);
	check(mono > 0.85f * one && mono < 1.15f * one, string::f("with no cable at OUT R, OUT L is the whole choir (%.2f V against PART 1's %.2f)", mono, one));

	// the parts take the note of the part before
	fresh();
	plug(Aethm::VOCT_1_INPUT, 0.f);
	plug(Aethm::VOCT_3_INPUT, 1.f);
	set(Aethm::SCATTER_PARAM, 0.f);
	set(Aethm::VIBRATO_PARAM, 0.f);
	for (int p = 0; p < 4; p++)
		plug(Aethm::GATE_1_INPUT + p, 10.f);
	run(1.0);
	{
		float hz[4];
		for (int p = 0; p < 4; p++)
			hz[p] = m->choir.seen(p, 0).hz;
		check(std::fabs(hz[0] - aethm::C4) < 0.5f && std::fabs(hz[1] - aethm::C4) < 0.5f && std::fabs(hz[2] - 2.f * aethm::C4) < 1.f && std::fabs(hz[3] - 2.f * aethm::C4) < 1.f, string::f("V/OCT 1 at 0 V and V/OCT 3 at 1 V: the parts sing %.1f, %.1f, %.1f and %.1f Hz", hz[0], hz[1], hz[2], hz[3]));
		bool all = true;
		for (int p = 0; p < 4; p++)
			all = all && rms(Aethm::PART_1_OUTPUT + p, 0.4, 1.0) > 0.4f;
		check(all, "and each part is at its own output");
	}

	// TUNE moves all of them
	fresh();
	plug(Aethm::VOCT_1_INPUT, 0.f);
	plug(Aethm::VOCT_3_INPUT, 1.f);
	set(Aethm::SCATTER_PARAM, 0.f);
	set(Aethm::VIBRATO_PARAM, 0.f);
	set(Aethm::TUNE_PARAM, -1.f);
	for (int p = 0; p < 4; p++)
		plug(Aethm::GATE_1_INPUT + p, 10.f);
	run(1.0);
	check(std::fabs(m->choir.seen(0, 0).hz - 0.5f * aethm::C4) < 0.3f && std::fabs(m->choir.seen(3, 0).hz - aethm::C4) < 0.5f, string::f("TUNE an octave down: the parts sing %.1f and %.1f Hz", m->choir.seen(0, 0).hz, m->choir.seen(3, 0).hz));
	check(m->paramQuantities[Aethm::TUNE_PARAM]->getDisplayValueString() == "C3 with 0 V at V/OCT", "and the knob says: " + m->paramQuantities[Aethm::TUNE_PARAM]->getDisplayValueString());
	set(Aethm::TUNE_PARAM, 7.5f / 12.f);
	check(m->paramQuantities[Aethm::TUNE_PARAM]->getDisplayValueString() == "G#4 -50 cents with 0 V at V/OCT" || m->paramQuantities[Aethm::TUNE_PARAM]->getDisplayValueString() == "G4 +50 cents with 0 V at V/OCT", "between two notes it says: " + m->paramQuantities[Aethm::TUNE_PARAM]->getDisplayValueString());
	fresh();
	check(m->paramQuantities[Aethm::TUNE_PARAM]->getDisplayValueString() == "C4 with 0 V at V/OCT", "as it comes: " + m->paramQuantities[Aethm::TUNE_PARAM]->getDisplayValueString());

	// the height of the gate
	fresh();
	plug(Aethm::GATE_1_INPUT, 5.f);
	run(2.0);
	const float half = rms(Aethm::PART_1_OUTPUT, 0.5, 2.0);
	check(half < 0.75f * one && half > 0.2f * one, string::f("a gate of 5 V is sung softer (%.2f V rms against %.2f)", half, one));

	// SINGERS
	fresh();
	plug(Aethm::GATE_1_INPUT, 10.f);
	set(Aethm::SINGERS_PARAM, 16.f);
	run(0.5);
	int members = 0;
	for (int k = 0; k < aethm::SINGERS; k++)
		members += m->choir.seen(0, k).member;
	set(Aethm::SINGERS_PARAM, 1.f);
	run(0.5);
	int alone = 0;
	for (int k = 0; k < aethm::SINGERS; k++)
		alone += m->choir.seen(0, k).member;
	check(members == 16 && alone == 1, "SINGERS at its ends: sixteen to a part, and one");

	// the jack under SINGERS
	{
		auto count = [&](bool sounding) {
			int n = 0;
			for (int k = 0; k < aethm::SINGERS; k++)
				n += m->choir.seen(0, k).member && (!sounding || m->choir.seen(0, k).level > 0.3f);
			return n;
		};
		fresh();
		plug(Aethm::GATE_1_INPUT, 10.f);
		set(Aethm::SINGERS_PARAM, 1.f);
		plug(Aethm::SINGERS_INPUT, 0.f);
		run(1.0);
		const int low = count(true);
		plug(Aethm::SINGERS_INPUT, 10.f);
		run(0.8);
		const int high = count(true);
		check(low == 1 && high >= 15, string::f("the SINGERS jack: with the knob at 1, 0 V is one singer and 10 V is sixteen, who come in while the gate is held (%d and %d singing)", low, high));
		set(Aethm::SINGERS_PARAM, 16.f);
		plug(Aethm::SINGERS_INPUT, -10.f);
		run(0.1);
		const int down = count(false);
		set(Aethm::SINGERS_PARAM, 8.f);
		plug(Aethm::SINGERS_INPUT, 2.f);
		run(0.1);
		const int added = count(false);
		check(down == 1 && added == 11, string::f("a voltage under nothing takes singers away, and 2 V on a knob at 8 is eleven (%d and %d)", down, added));
		// between two numbers it holds the one it has
		plug(Aethm::SINGERS_INPUT, 0.f);
		run(0.05);
		plug(Aethm::SINGERS_INPUT, 0.55f / 1.5f);
		run(0.05);
		const int held = count(false);
		plug(Aethm::SINGERS_INPUT, 0.7f / 1.5f);
		run(0.05);
		const int up = count(false);
		plug(Aethm::SINGERS_INPUT, 0.45f / 1.5f);
		run(0.05);
		const int stays = count(false);
		check(held == 8 && up == 9 && stays == 9, string::f("a voltage between two numbers does not flicker a singer in and out (%d, %d, %d)", held, up, stays));
		// swept
		forget();
		float sweptMost = 0.f;
		for (int i = 0; i < 2000; i++) {
			plug(Aethm::SINGERS_INPUT, 5.f * std::sin(0.05f * (float) i));
			run(0.002);
		}
		sweptMost = std::max(peak(Aethm::OUT_L_OUTPUT), peak(Aethm::PART_1_OUTPUT));
		check(finite && sweptMost < 10.f && rms(Aethm::PART_1_OUTPUT, 0.5, 4.0) > 0.4f, string::f("a voltage sweeping the number of singers for four seconds: the part goes on singing, %.2f V rms, peaks of %.1f V", rms(Aethm::PART_1_OUTPUT, 0.5, 4.0), sweptMost));
	}

	// the jacks under the knobs
	fresh();
	plug(Aethm::GATE_1_INPUT, 10.f);
	set(Aethm::VOWEL_PARAM, 0.f);
	set(Aethm::LOUD_PARAM, 0.f);
	set(Aethm::THROAT_PARAM, 0.f);
	plug(Aethm::VOWEL_INPUT, 10.f);
	plug(Aethm::THROAT_INPUT, 10.f);
	plug(Aethm::LOUD_INPUT, 5.f);
	plug(Aethm::SCATTER_INPUT, 10.f);
	plug(Aethm::VIBRATO_INPUT, 5.f);
	plug(Aethm::TOGETHER_INPUT, 10.f);
	run(0.01);
	{
		const aethm::Controls& c = m->controls;
		check(std::fabs(c.vowel - 5.f) < 1e-4f && std::fabs(c.throat - 1.6f) < 1e-3f && std::fabs(c.loud - 0.5f) < 1e-4f && std::fabs(c.scatter - 60.f) < 1e-3f && std::fabs(c.vibrato - 66.7f) < 0.01f && std::fabs(c.together - 1.f) < 1e-4f,
			string::f("10 V at a knob's jack covers the knob: vowel %.2f, throat %.2f, loud %.2f, scatter %.0f, vibrato %.1f, together %.2f", c.vowel, c.throat, c.loud, c.scatter, c.vibrato, c.together));
		plug(Aethm::VOWEL_INPUT, -10.f);
		plug(Aethm::LOUD_INPUT, -10.f);
		run(0.01);
		check(c.vowel == 0.f && c.loud == 0.f, "and a voltage past the end stops at the end");
	}

	// the knobs' own readings
	fresh();
	run(0.01);
	{
		const aethm::Controls& c = m->controls;
		check(c.singers == 8 && c.vowel == 3.f && std::fabs(c.throat - 1.f) < 0.002f && c.loud == 0.75f && c.scatter == 15.f && std::fabs(c.vibrato - 16.7f) < 1e-3f && c.together == 0.f && std::fabs(c.lungs - 12.f) < 0.05f && c.width == 0.75f && std::fabs(c.entry - 0.04f) < 1e-6f && std::fabs(c.listen - 0.33f) < 0.005f && c.breath == 0.2f && c.tire == 0.f,
			string::f("as it comes: 8 singers, AH, throat %.3f, lungs %.2f s, listen %.3f s, entry %.0f ms, TIRE at nothing", c.throat, c.lungs, c.listen, 1000.f * c.entry));
		check(m->paramQuantities[Aethm::VOWEL_PARAM]->getDisplayValueString() == "AH" && m->paramQuantities[Aethm::TIRE_PARAM]->getDisplayValueString() == "they do not tire" && m->paramQuantities[Aethm::THROAT_PARAM]->getDisplayValueString() == "as they come", "and the knobs say so: " + m->paramQuantities[Aethm::LUNGS_PARAM]->getDisplayValueString() + "; " + m->paramQuantities[Aethm::LISTEN_PARAM]->getDisplayValueString() + "; " + m->paramQuantities[Aethm::TOGETHER_PARAM]->getDisplayValueString());
		set(Aethm::TIRE_PARAM, 0.5f);
		set(Aethm::VOWEL_PARAM, 2.5f);
		check(m->paramQuantities[Aethm::TIRE_PARAM]->getDisplayValueString() == "100 cents flat after 2 min of singing without rest", "TIRE in the middle says: " + m->paramQuantities[Aethm::TIRE_PARAM]->getDisplayValueString());
		check(m->paramQuantities[Aethm::VOWEL_PARAM]->getDisplayValueString() == "50% of the way from OH to AH", "VOWEL between two says: " + m->paramQuantities[Aethm::VOWEL_PARAM]->getDisplayValueString());
	}

	// BREATHE: the button and the jack
	fresh();
	for (int p = 0; p < 4; p++)
		plug(Aethm::GATE_1_INPUT + p, 10.f);
	run(1.5);
	check(breathing() == 0, "a second and a half in, nobody is breathing");
	forget();
	press(Aethm::BREATHE_PARAM);
	run(0.02);
	{
		int high = 0, first = -1, last = -1;
		for (size_t i = 0; i < rec[Aethm::GASP_OUTPUT].size(); i++)
			if (rec[Aethm::GASP_OUTPUT][i] > 5.f) {
				high++;
				if (first < 0)
					first = (int) i;
				last = (int) i;
			}
		check(breathing() == 32, string::f("the BREATHE button: all thirty-two breathe (%d)", breathing()));
		check(high >= 47 && high <= 49 && last - first + 1 == high && peak(Aethm::GASP_OUTPUT) == 10.f, string::f("and GASP is one trigger of 10 V for 1 ms (%d samples)", high));
	}
	run(1.5);
	check(breathing() == 0 && rms(Aethm::OUT_L_OUTPUT, 1.0, 1.5) > 0.5f, "and then they sing again");
	plug(Aethm::BREATHE_INPUT, 0.f);
	run(0.01);
	trigger(Aethm::BREATHE_INPUT);
	run(0.02);
	check(breathing() == 32, "a trigger at BREATHE's jack does the same");
	// a jack found high when first seen is not a press
	fresh();
	plug(Aethm::GATE_1_INPUT, 10.f);
	run(1.0);
	plug(Aethm::BREATHE_INPUT, 10.f);
	plug(Aethm::NOTE_INPUT, 10.f);
	run(0.05);
	check(breathing() == 0, "a jack that is high when it is first seen is not a press");

	// tiring, FLAT and NOTE
	fresh();
	plug(Aethm::GATE_1_INPUT, 10.f);
	set(Aethm::TIRE_PARAM, 1.f);
	run(10.0);
	const float sunk = volts(Aethm::FLAT_OUTPUT);
	check(sunk < -0.03f && sunk > -0.17f && std::fabs(sunk + m->choir.flatCents() / 1200.f) < 1e-6f, string::f("TIRE at full for ten seconds: FLAT at %.3f V, the choir %.0f cents under", sunk, m->choir.flatCents()));
	press(Aethm::NOTE_PARAM);
	check(volts(Aethm::FLAT_OUTPUT) > -0.002f, string::f("the NOTE button brings the pitch back (FLAT at %.4f V)", volts(Aethm::FLAT_OUTPUT)));
	run(5.0);
	const float again = volts(Aethm::FLAT_OUTPUT);
	plug(Aethm::NOTE_INPUT, 0.f);
	run(0.01);
	trigger(Aethm::NOTE_INPUT);
	check(again < -0.02f && volts(Aethm::FLAT_OUTPUT) > -0.002f, string::f("they sink again (%.3f V after five seconds) and a trigger at NOTE's jack brings it back", again));

	// reset
	fresh();
	plug(Aethm::GATE_1_INPUT, 10.f);
	set(Aethm::TIRE_PARAM, 1.f);
	run(5.0);
	m->onReset();
	run(0.001);
	check(volts(Aethm::FLAT_OUTPUT) > -1e-4f && m->choir.tiredness() < 0.001f, string::f("Initialize rests the choir and puts it in tune (FLAT at %.6f V a millisecond on)", volts(Aethm::FLAT_OUTPUT)));

	// everything at its ends
	fresh();
	finite = true;
	most = 0.f;
	for (int round = 0; round < 6; round++) {
		for (int p = 0; p < Aethm::PARAMS_LEN; p++)
			if (p != Aethm::BREATHE_PARAM && p != Aethm::NOTE_PARAM)
				set(p, (round + p) % 2 ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		for (int i = 0; i < Aethm::INPUTS_LEN; i++)
			plug(i, (round + i) % 3 == 0 ? 10.f : ((round + i) % 3 == 1 ? -10.f : 5.f));
		for (int p = 0; p < 4; p++)
			plug(Aethm::GATE_1_INPUT + p, 10.f);
		forget();
		run(1.0);
	}
	check(finite && most <= 10.f, string::f("every knob and jack at its ends: every output a number, none over 10 V (%.1f V)", most));

	// leave it as it came
	fresh();
	for (int o = 0; o < Aethm::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelAethm = createModel<Aethm, AethmWidget>("Aethm");
