// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Salm: a psalm precentor. It is taught a tune a line at a time, gives each
// line out, and has four parts sing it back slowly, each at its own pace and
// with its own ornaments. It makes pitches and gates for a choir, not sound.
// The engine is in salm/Lining.
#include "plugin.hpp"
#include "salm/Lining.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

// What the screen shows, copied from the module so that the screen never reads it while it moves.
struct Shown {
	salm::Line line;
	salm::Output out;
	int lines = 0;      // lines in the tune
	bool hearing = false;
	bool learn = false;
	int low = 2;
};

} // namespace

struct Salm : Module {
	enum ParamId {
		STRETCH_PARAM, DRIFT_PARAM, GRACE_PARAM, JOIN_PARAM, PRESS_PARAM, HOLD_PARAM, REST_PARAM,
		LOW_PARAM, LEARN_PARAM, SING_PARAM, NEW_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT_INPUT, GATE_INPUT, END_INPUT, SING_INPUT, RESET_INPUT,
		STRETCH_INPUT, DRIFT_INPUT, GRACE_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		PRE_VOCT_OUTPUT, PRE_GATE_OUTPUT,
		ENUMS(PART_VOCT_OUTPUT, salm::PARTS), ENUMS(PART_GATE_OUTPUT, salm::PARTS),
		VOWEL_OUTPUT, LINE_OUTPUT, DONE_OUTPUT, VERSE_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId { LEARN_LIGHT, SING_LIGHT, LIGHTS_LEN };

	struct StretchQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			return v <= 1.001f ? std::string("as taught") : string::f("%.1f times as slow as taught", v);
		}
	};
	struct JoinQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.49f)
				return string::f("%.2f s after he has finished", salm::AFTER * (1.f - 2.f * v));
			if (v <= 0.51f)
				return "as he finishes";
			return string::f("under his last notes: %.0f%% of the way back to his last three", (2.f * v - 1.f) * 100.f);
		}
	};
	struct PressQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v <= 0.f)
				return string::f("%.1f s after the line is over", salm::PAUSE);
			if (v >= 1.f)
				return "as soon as all are on the last note";
			return string::f("%.0f%% of the way to the moment all are on the last note", v * 100.f);
		}
	};
	struct RestQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.2f s", restOf(getValue())); }
	};
	static float restOf(float v) { return 0.2f * std::pow(20.f, v); }

	salm::Lining lining;
	salm::Controls controls;
	salm::Output out;
	Shown shown;
	float rate = 0.f;
	int controlDivider = 0, lightDivider = 0;
	bool gate = false, singJack = false;
	bool opening = true;
	// asked for from the menu, done where the engine runs
	int loadRequest = -1;
	bool clearRequest = false;
	dsp::SchmittTrigger endTrigger, resetTrigger;
	dsp::BooleanTrigger newButton;
	dsp::PulseGenerator donePulse, versePulse;

	Salm() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<StretchQuantity>(STRETCH_PARAM, 1.f, 8.f, 3.f, "Stretch")->description =
			"How much slower than it was taught the parts sing a line";
		configParam(DRIFT_PARAM, 0.f, 0.4f, 0.12f, "Drift", "%", 0.f, 100.f)->description =
			"How far apart in pace the four parts are. Each keeps its own: the slow one is always the slow one";
		configParam(GRACE_PARAM, 0.f, 1.f, 1.f / 3.f, "Grace", "%", 0.f, 100.f)->description =
			"How much each part adds of its own: passing notes, cuts, turns and leans, made from the tune's own notes";
		configParam<JoinQuantity>(JOIN_PARAM, 0.f, 1.f, 0.5f, "Join")->description =
			"Where the parts come in against the precentor: after he has finished, as he finishes, or under his last notes";
		configParam<PressQuantity>(PRESS_PARAM, 0.f, 1.f, 0.f, "Press")->description =
			"How soon the next line is given out";
		configParam(HOLD_PARAM, 0.25f, 6.f, 1.5f, "Hold", " s")->description =
			"How long a line's last note is held once every part is on it";
		configParam<RestQuantity>(REST_PARAM, 0.f, 1.f, 0.4628f, "Rest")->description =
			"How long a silence ends a line that is being played in";
		configSwitch(LOW_PARAM, 0.f, 2.f, 2.f, "Low", {"No part", "Part 1", "Parts 1 and 2"})->description =
			"Which parts sing an octave under the rest";
		configSwitch(LEARN_PARAM, 0.f, 1.f, 0.f, "Learn", {"Off", "On: what is played in is kept as the tune"})->description =
			"The first note played with this newly on forgets the tune that was there";
		configSwitch(SING_PARAM, 0.f, 1.f, 0.f, "Sing", {"Off", "On: it sings the tune, verse after verse"})->description =
			"Turned off, it sings the line in hand to its end and stops";
		configButton(NEW_PARAM, "New: draws the four parts' characters again");
		for (int p : {LEARN_PARAM, SING_PARAM, LOW_PARAM})
			getParamQuantity(p)->randomizeEnabled = false;

		configInput(VOCT_INPUT, "The tune's pitch, 1 V/oct");
		configInput(GATE_INPUT, "The tune's gate: a note for each rise");
		configInput(END_INPUT, "End: a trigger ends the line being played in");
		configInput(SING_INPUT, "Sing: it sings while this is high");
		configInput(RESET_INPUT, "Reset: back to the first line of the first verse");
		configInput(STRETCH_INPUT, "Stretch CV (10 V is the whole knob)");
		configInput(DRIFT_INPUT, "Drift CV (10 V is the whole knob)");
		configInput(GRACE_INPUT, "Grace CV (10 V is the whole knob)");
		configOutput(PRE_VOCT_OUTPUT, "Precentor's pitch");
		configOutput(PRE_GATE_OUTPUT, "Precentor's gate");
		for (int v = 0; v < salm::PARTS; v++) {
			configOutput(PART_VOCT_OUTPUT + v, string::f("Part %d pitch", v + 1));
			configOutput(PART_GATE_OUTPUT + v, string::f("Part %d gate, as high as it sings hard", v + 1));
		}
		configOutput(VOWEL_OUTPUT, "Vowel of the note being sung, in five steps from 2 V to 10 V");
		configOutput(LINE_OUTPUT, "Line: high while the parts are singing");
		configOutput(DONE_OUTPUT, "Done: a trigger when a line is over");
		configOutput(VERSE_OUTPUT, "Verse: a trigger when the tune begins");
		lining.rng.seed(random::u32());
		lining.drawCharacters();
		onReset();
	}

	void onReset() override {
		lining.reset();
		salm::builtIn(0, lining.tune);
		lining.tuneChanged();
		opening = true;
		gate = singJack = false;
		controlDivider = 0;
		loadRequest = -1;
		clearRequest = false;
		out = salm::Output();
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		lining.setRate(rate);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "opening", json_boolean(opening));
		// the tune: for each line, each note's pitch, length, how long it sounded and its vowel
		json_t* tuneJ = json_array();
		for (int l = 0; l < lining.tune.count; l++) {
			json_t* lineJ = json_array();
			const salm::Line& line = lining.tune.lines[l];
			for (int i = 0; i < line.count; i++) {
				json_t* noteJ = json_array();
				json_array_append_new(noteJ, json_real(line.notes[i].pitch));
				json_array_append_new(noteJ, json_real(line.notes[i].length));
				json_array_append_new(noteJ, json_real(line.notes[i].sounded));
				json_array_append_new(noteJ, json_real(line.notes[i].vowel));
				json_array_append_new(lineJ, noteJ);
			}
			json_array_append_new(tuneJ, lineJ);
		}
		json_object_set_new(rootJ, "tune", tuneJ);
		// the four characters: pace, entry, the four habits, level
		json_t* whoJ = json_array();
		for (int v = 0; v < salm::PARTS; v++) {
			json_t* oneJ = json_array();
			const salm::Character& w = lining.who[v];
			json_array_append_new(oneJ, json_real(w.pace));
			json_array_append_new(oneJ, json_real(w.entry));
			for (int k = 0; k < salm::ORNAMENTS; k++)
				json_array_append_new(oneJ, json_real(w.habit[k]));
			json_array_append_new(oneJ, json_real(w.level));
			json_array_append_new(whoJ, oneJ);
		}
		json_object_set_new(rootJ, "who", whoJ);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		json_t* j = json_object_get(rootJ, "opening");
		if (j)
			opening = json_boolean_value(j);
		json_t* tuneJ = json_object_get(rootJ, "tune");
		if (json_is_array(tuneJ)) {
			lining.reset();
			lining.tune.clear();
			for (size_t l = 0; l < json_array_size(tuneJ) && lining.tune.count < salm::MAX_LINES; l++) {
				json_t* lineJ = json_array_get(tuneJ, l);
				if (!json_is_array(lineJ) || json_array_size(lineJ) == 0)
					continue;
				salm::Line& line = lining.tune.lines[lining.tune.count++];
				line.count = 0;
				for (size_t i = 0; i < json_array_size(lineJ) && line.count < salm::MAX_NOTES; i++) {
					json_t* noteJ = json_array_get(lineJ, i);
					salm::Note& n = line.notes[line.count++];
					n.pitch = clamp((float) json_number_value(json_array_get(noteJ, 0)), -10.f, 10.f);
					n.length = clamp((float) json_number_value(json_array_get(noteJ, 1)), salm::LEAST_NOTE, salm::MOST_NOTE);
					n.sounded = clamp((float) json_number_value(json_array_get(noteJ, 2)), salm::LEAST_NOTE, n.length);
					n.vowel = clamp((float) json_number_value(json_array_get(noteJ, 3)), 1.f / salm::VOWELS, 1.f);
				}
			}
			lining.tuneChanged();
		}
		json_t* whoJ = json_object_get(rootJ, "who");
		for (int v = 0; v < salm::PARTS && json_is_array(whoJ); v++) {
			json_t* oneJ = json_array_get(whoJ, v);
			if (!json_is_array(oneJ) || json_array_size(oneJ) < 3 + salm::ORNAMENTS)
				continue;
			salm::Character& w = lining.who[v];
			w.pace = clamp((float) json_number_value(json_array_get(oneJ, 0)), -1.f, 1.f);
			w.entry = clamp((float) json_number_value(json_array_get(oneJ, 1)), 0.f, 1.f);
			for (int k = 0; k < salm::ORNAMENTS; k++)
				w.habit[k] = clamp((float) json_number_value(json_array_get(oneJ, 2 + k)), 0.f, 1.f);
			w.level = clamp((float) json_number_value(json_array_get(oneJ, 2 + salm::ORNAMENTS)), 0.5f, 1.f);
		}
	}

	void readControls() {
		salm::Controls& c = controls;
		c.stretch = clamp(params[STRETCH_PARAM].getValue() + inputs[STRETCH_INPUT].getVoltage() * 0.7f, 1.f, 8.f);
		c.drift = clamp(params[DRIFT_PARAM].getValue() + inputs[DRIFT_INPUT].getVoltage() * 0.04f, 0.f, 0.4f);
		c.grace = clamp(params[GRACE_PARAM].getValue() + inputs[GRACE_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		c.join = params[JOIN_PARAM].getValue();
		c.press = params[PRESS_PARAM].getValue();
		c.hold = params[HOLD_PARAM].getValue();
		c.rest = restOf(params[REST_PARAM].getValue());
		c.low = clamp((int) std::floor(params[LOW_PARAM].getValue() + 0.5f), 0, 2);
		c.opening = opening;
	}

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			lining.setRate(rate);
		}
		if (loadRequest >= 0) {
			lining.reset();
			salm::builtIn(loadRequest, lining.tune);
			lining.tuneChanged();
			loadRequest = -1;
		}
		if (clearRequest) {
			lining.reset();
			lining.tune.clear();
			lining.tuneChanged();
			clearRequest = false;
		}
		if (--controlDivider <= 0) {
			controlDivider = 8;
			readControls();
		}
		salm::Controls& c = controls;
		c.pitch = clamp(inputs[VOCT_INPUT].getVoltage(), -10.f, 10.f);
		gate = inputs[GATE_INPUT].isConnected() && high(gate, inputs[GATE_INPUT].getVoltage());
		c.gate = gate;
		c.end = endTrigger.process(inputs[END_INPUT].getVoltage(), 0.1f, 1.f);
		c.reset = resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f);
		c.fresh = newButton.process(params[NEW_PARAM].getValue() > 0.5f);
		singJack = inputs[SING_INPUT].isConnected() && high(singJack, inputs[SING_INPUT].getVoltage());
		c.sing = params[SING_PARAM].getValue() > 0.5f || singJack;
		c.learn = params[LEARN_PARAM].getValue() > 0.5f;

		lining.process(c, out);

		outputs[PRE_VOCT_OUTPUT].setVoltage(out.prePitch);
		outputs[PRE_GATE_OUTPUT].setVoltage(out.preGate ? 10.f : 0.f);
		for (int v = 0; v < salm::PARTS; v++) {
			outputs[PART_VOCT_OUTPUT + v].setVoltage(out.partPitch[v]);
			outputs[PART_GATE_OUTPUT + v].setVoltage(out.partGate[v]);
		}
		outputs[VOWEL_OUTPUT].setVoltage(out.vowel);
		outputs[LINE_OUTPUT].setVoltage(out.line ? 10.f : 0.f);
		if (out.done)
			donePulse.trigger(1e-3f);
		if (out.verse)
			versePulse.trigger(1e-3f);
		outputs[DONE_OUTPUT].setVoltage(donePulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[VERSE_OUTPUT].setVoltage(versePulse.process(args.sampleTime) ? 10.f : 0.f);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[LEARN_LIGHT].setBrightness(c.learn ? 1.f : 0.f);
			// SING is dim while it is asked to sing and has no tune, or is learning
			lights[SING_LIGHT].setBrightness(c.sing ? (lining.singing() ? 1.f : 0.25f) : 0.f);
			shown.hearing = lining.hearing();
			shown.line = shown.hearing ? lining.heardSoFar() : lining.shown;
			shown.out = out;
			shown.lines = lining.linesKept();
			shown.learn = c.learn;
			shown.low = c.low;
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TSalmBoneLight : TBase {
	TSalmBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TSalmBloodLight : TBase {
	TSalmBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 360 by 380, 24 HP). The screen
// under the title; seven columns under it. A row of knobs; under the first
// three their CV jacks, then LEARN, SING, NEW and LOW; a row of inputs; and
// the outputs on the bone plate, a pitch over a gate for the precentor and
// for each part.
inline float cx(int i) { return 30.f + 50.f * (float) i; }
const float R1 = 138.f, R2 = 184.f, R3 = 230.f, RA = 292.f, RB = 334.f;
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 332.f, SCREEN_H = 68.f;

struct SalmScreen : TransparentWidget {
	Salm* module = NULL;

	// With no module: French's first line, part way through being sung.
	static const Shown& sample() {
		static Shown s;
		static bool made = false;
		if (!made) {
			made = true;
			salm::Tune t;
			salm::builtIn(0, t);
			s.line = t.lines[0];
			s.lines = t.count;
			s.out.state = salm::SINGING;
			s.out.lineIndex = 0;
			s.out.verseCount = 1;
			const float where[salm::PARTS] = {0.47f, 0.58f, 0.39f, 0.52f};
			const int grace[salm::PARTS] = {0, 1, 0, -1};
			for (int v = 0; v < salm::PARTS; v++) {
				s.out.partOn[v] = true;
				s.out.partWhere[v] = where[v];
				s.out.partGrace[v] = grace[v];
			}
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
		const salm::Line& line = s.line;
		const salm::Output& o = s.out;
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));

		// The line as steps, each note as wide as the next, set by its pitch between the line's lowest and highest.
		const float left = 10.f, right = w - 10.f, top = 12.f, bottom = h - 20.f;
		const int n = line.count;
		float lowest = 1e9f, highest = -1e9f;
		for (int i = 0; i < n; i++) {
			lowest = std::min(lowest, line.notes[i].pitch);
			highest = std::max(highest, line.notes[i].pitch);
		}
		if (highest - lowest < 5.f / 12.f) { // never so close that a step is the whole screen
			const float middle = 0.5f * (lowest + highest);
			lowest = middle - 2.5f / 12.f;
			highest = middle + 2.5f / 12.f;
		}
		auto yOf = [&](float pitch) { return bottom - (bottom - top) * (pitch - lowest) / (highest - lowest); };
		auto xOf = [&](float where) { return left + (right - left) * where; };
		if (n > 0) {
			nvgBeginPath(vg);
			for (int i = 0; i < n; i++) {
				const float x0 = xOf((float) i / n), x1 = xOf((float) (i + 1) / n), y = yOf(line.notes[i].pitch);
				if (i == 0)
					nvgMoveTo(vg, x0, y);
				else
					nvgLineTo(vg, x0, y);
				nvgLineTo(vg, x1, y);
			}
			nvgStrokeColor(vg, s.hearing || s.learn ? ash : dim);
			nvgStrokeWidth(vg, 1.2f);
			nvgStroke(vg);
			// where each singer is: the parts in bone, a low part hollow, the precentor in red.
			// A singer on an ornament sits above or below the step.
			auto mark = [&](float where, int grace, bool hollow, NVGcolor colour, float size) {
				const int i = clamp((int) std::floor(where * n), 0, n - 1);
				const float x = xOf(clamp(where, 0.f, 1.f)), y = yOf(line.notes[i].pitch) - 5.f * (float) grace;
				nvgBeginPath(vg);
				nvgRect(vg, x - size, y - size, 2.f * size, 2.f * size);
				if (hollow) {
					nvgStrokeColor(vg, colour);
					nvgStrokeWidth(vg, 1.f);
					nvgStroke(vg);
				}
				else {
					nvgFillColor(vg, colour);
					nvgFill(vg);
				}
			};
			if (!s.hearing) {
				for (int v = 0; v < salm::PARTS; v++)
					if (o.partOn[v])
						mark(o.partWhere[v], o.partGrace[v], v < s.low, bone, 2.2f);
				if (o.preOn)
					mark(o.preWhere, 0, false, blood, 2.6f);
			}
		}

		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 6.2f);
			nvgTextLetterSpacing(vg, 1.4f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			const char* state = "WAITING";
			NVGcolor colour = ash;
			if (s.learn) {
				state = "LEARNING";
				colour = blood;
			}
			else if (o.state == salm::GIVING) {
				state = "GIVING OUT";
				colour = blood;
			}
			else if (o.state == salm::GATHERED) {
				state = "GATHERED";
				colour = bone;
			}
			else if (o.state == salm::SINGING) {
				state = "SINGING";
				colour = bone;
			}
			else if (s.hearing)
				state = "LISTENING";
			nvgFillColor(vg, colour);
			nvgText(vg, 8.f, h - 7.f, state, NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, ash);
			std::string where;
			if (s.lines == 0 && !s.hearing && n == 0)
				where = "NO TUNE: TURN LEARN ON AND PLAY ONE IN";
			else if (s.learn || s.hearing)
				where = s.learn ? string::f("%d OF 8 LINES KEPT", s.lines) : std::string("A LINE PLAYED IN");
			else if (o.lineIndex >= 0 && o.verseCount > 0)
				where = string::f("LINE %d OF %d   VERSE %d", o.lineIndex + 1, s.lines, o.verseCount);
			else if (o.lineIndex < 0 && n > 0)
				where = "A LINE PLAYED IN";
			else
				where = string::f("A TUNE OF %d LINES", s.lines);
			nvgText(vg, w - 8.f, h - 7.f, where.c_str(), NULL);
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

struct SalmLabels : TransparentWidget {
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
				const float x = 0.5f * (cx(5) + cx(6)) - w / 2.f, y = R3 - 4.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "SALM", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "PSALM PRECENTOR", NULL);

		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const knobs[7] = {"STRETCH", "DRIFT", "GRACE", "JOIN", "PRESS", "HOLD", "REST"};
		nvgFillColor(vg, bone);
		for (int i = 0; i < 7; i++)
			nvgText(vg, cx(i) + 0.75f, R1 - 18.f, knobs[i], NULL);
		static const char* const second[4] = {"LEARN", "SING", "NEW", "LOW"};
		for (int i = 0; i < 4; i++)
			nvgText(vg, cx(3 + i) + 0.75f, R2 - 17.f, second[i], NULL);
		static const char* const ins[5] = {"V/OCT", "GATE", "END", "SING", "RESET"};
		for (int i = 0; i < 5; i++)
			nvgText(vg, cx(i) + 0.75f, R3 - 17.f, ins[i], NULL);
		// the CV jacks, each under its knob
		nvgFillColor(vg, ash);
		for (int i = 0; i < 3; i++)
			nvgText(vg, cx(i) + 0.75f, R2 - 17.f, "CV", NULL);

		// how many parts LOW puts an octave under
		nvgFontSize(vg, 4.8f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		static const char* const lows[3] = {"2", "1", "0"};
		for (int i = 0; i < 3; i++)
			nvgText(vg, cx(6) + 10.f, R2 - 9.f + 9.f * (float) i, lows[i], NULL);

		// The outputs, on the bone plate: who, then a pitch over a gate.
		nvgFillColor(vg, ink);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 1.f);
		static const char* const who[5] = {"PRECENTOR", "PART 1", "PART 2", "PART 3", "PART 4"};
		for (int i = 0; i < 5; i++)
			nvgText(vg, cx(i) + 0.5f, RA - 26.f, who[i], NULL);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		for (int i = 0; i < 5; i++) {
			nvgText(vg, cx(i) + 0.6f, RA - 17.5f, "V/OCT", NULL);
			nvgText(vg, cx(i) + 0.6f, RB - 17.5f, "GATE", NULL);
		}
		nvgText(vg, cx(5) + 0.6f, RA - 17.5f, "VOWEL", NULL);
		nvgText(vg, cx(6) + 0.6f, RA - 17.5f, "LINE", NULL);
		nvgText(vg, cx(5) + 0.6f, RB - 17.5f, "DONE", NULL);
		nvgText(vg, cx(6) + 0.6f, RB - 17.5f, "VERSE", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct SalmWidget : ModuleWidget {
	SalmWidget(Salm* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Salm.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		SalmLabels* labels = new SalmLabels;
		labels->box.size = box.size;
		addChild(labels);

		SalmScreen* screen = new SalmScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		for (int i = 0; i < 7; i++)
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(cx(i), R1), module, Salm::STRETCH_PARAM + i));
		for (int i = 0; i < 3; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(cx(i), R2), module, Salm::STRETCH_INPUT + i));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TSalmBloodLight<>>>>(
			Vec(cx(3), R2), module, Salm::LEARN_PARAM, Salm::LEARN_LIGHT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TSalmBoneLight<>>>>(
			Vec(cx(4), R2), module, Salm::SING_PARAM, Salm::SING_LIGHT));
		addParam(createParamCentered<VCVButton>(Vec(cx(5), R2), module, Salm::NEW_PARAM));
		addParam(createParamCentered<CKSSThree>(Vec(cx(6) - 2.f, R2), module, Salm::LOW_PARAM));

		for (int i = 0; i < 5; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(cx(i), R3), module, Salm::VOCT_INPUT + i));

		addOutput(createOutputCentered<PJ301MPort>(Vec(cx(0), RA), module, Salm::PRE_VOCT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(cx(0), RB), module, Salm::PRE_GATE_OUTPUT));
		for (int v = 0; v < salm::PARTS; v++) {
			addOutput(createOutputCentered<PJ301MPort>(Vec(cx(1 + v), RA), module, Salm::PART_VOCT_OUTPUT + v));
			addOutput(createOutputCentered<PJ301MPort>(Vec(cx(1 + v), RB), module, Salm::PART_GATE_OUTPUT + v));
		}
		addOutput(createOutputCentered<PJ301MPort>(Vec(cx(5), RA), module, Salm::VOWEL_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(cx(6), RA), module, Salm::LINE_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(cx(5), RB), module, Salm::DONE_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(cx(6), RB), module, Salm::VERSE_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		Salm* m = dynamic_cast<Salm*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createCheckMenuItem("The opening: the first two lines joined, not given out", "",
			[=]() { return m->opening; },
			[=]() { m->opening = !m->opening; }));
		menu->addChild(createSubmenuItem("Tune", "", [=](Menu* sub) {
			for (int i = 0; i < salm::builtInCount(); i++)
				sub->addChild(createMenuItem(salm::builtInName(i), "", [=]() { m->loadRequest = i; }));
			sub->addChild(createMenuItem("Clear the tune", "", [=]() { m->clearRequest = true; }));
		}));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Salm* m = dynamic_cast<Salm*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Salm* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to salm-selftest.log in the Rack user folder.
void SalmWidget::selfTest(Salm* m) {
	FILE* log = std::fopen(asset::user("salm-selftest.log").c_str(), "w");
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
	float most = 0.f, least = 0.f;
	// how many times each output rose past 1 V, and how long it was up
	int rose[Salm::OUTPUTS_LEN] = {};
	long up[Salm::OUTPUTS_LEN] = {};
	bool was[Salm::OUTPUTS_LEN] = {};
	auto step = [&]() {
		m->process(args);
		args.frame++;
		for (int o = 0; o < Salm::OUTPUTS_LEN; o++) {
			const float v = volts(o);
			finite = finite && std::isfinite(v);
			most = std::max(most, v);
			least = std::min(least, v);
			const bool now = v >= 1.f;
			if (now && !was[o])
				rose[o]++;
			up[o] += now ? 1 : 0;
			was[o] = now;
		}
	};
	auto run = [&](float seconds) {
		const long n = (long) std::floor(seconds * RATE + 0.5f);
		for (long i = 0; i < n; i++)
			step();
	};
	auto count = [&]() {
		for (int o = 0; o < Salm::OUTPUTS_LEN; o++) {
			rose[o] = 0;
			up[o] = 0;
		}
	};
	auto fresh = [&]() {
		for (int p = 0; p < Salm::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Salm::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Salm::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		m->onReset();
		run(0.01f);
		count();
	};
	// one note played in at the jacks
	auto play = [&](float semitones, float on, float off) {
		plug(Salm::VOCT_INPUT, semitones / 12.f);
		plug(Salm::GATE_INPUT, 10.f);
		run(on);
		plug(Salm::GATE_INPUT, 0.f);
		run(off);
	};
	auto pulse = [&](int input) {
		plug(input, 10.f);
		run(0.002f);
		plug(input, 0.f);
		run(0.002f);
	};
	const int P = Salm::PART_VOCT_OUTPUT, G = Salm::PART_GATE_OUTPUT;

	// ---- as it comes
	fresh();
	check(m->lining.linesKept() == 4 && m->lining.tune.lines[0].count == 8, "as it comes it has French: four lines, the first of eight notes");
	run(2.f);
	bool quiet = true;
	for (int o = 0; o < Salm::OUTPUTS_LEN; o++)
		quiet = quiet && rose[o] == 0;
	check(quiet, "with SING off and nothing played in, every gate and trigger is down");
	check(text(Salm::STRETCH_PARAM) == "3.0 times as slow as taught" && text(Salm::JOIN_PARAM) == "as he finishes"
	      && text(Salm::PRESS_PARAM) == "0.8 s after the line is over" && text(Salm::REST_PARAM) == "0.80 s",
	      "the knobs say what they are set to: " + text(Salm::STRETCH_PARAM) + "; " + text(Salm::JOIN_PARAM) + "; " + text(Salm::PRESS_PARAM) + "; " + text(Salm::REST_PARAM));

	// ---- SING: the opening, then lines given out
	set(Salm::SING_PARAM, 1.f);
	run(0.01f);
	check(rose[Salm::VERSE_OUTPUT] == 1 && rose[Salm::PRE_GATE_OUTPUT] == 1, "the SING button starts the tune: a trigger at VERSE, and the precentor's gate up");
	run(11.f);
	int in = 0;
	for (int v = 0; v < salm::PARTS; v++)
		in += rose[G + v];
	check(in == salm::PARTS && rose[Salm::PRE_GATE_OUTPUT] == 1 && volts(Salm::LINE_OUTPUT) == 10.f,
	      "eleven seconds into the opening the four parts have each joined him, his one gate still up, LINE high");
	run(55.f); // through the second line and into the third, which is given out
	check(rose[Salm::DONE_OUTPUT] >= 2 && rose[Salm::PRE_GATE_OUTPUT] >= 2 + 8,
	      string::f("after the two opening lines the third is given out, note by note (%d lines done, %d gates from the precentor)",
	                rose[Salm::DONE_OUTPUT], rose[Salm::PRE_GATE_OUTPUT]));
	check(finite && most <= 10.f && least >= -10.f, string::f("every output a number, between %.1f V and %.1f V", least, most));
	const float vowel = volts(Salm::VOWEL_OUTPUT);
	check(vowel >= 2.f - 1e-3f && vowel <= 10.f + 1e-3f && std::fabs(vowel / 2.f - std::round(vowel / 2.f)) < 1e-3f, string::f("VOWEL is on one of its five steps (%.0f V)", vowel));

	// ---- LOW
	fresh();
	set(Salm::DRIFT_PARAM, 0.f);
	set(Salm::GRACE_PARAM, 0.f);
	m->opening = false;
	set(Salm::SING_PARAM, 1.f);
	run(9.5f); // French's first line is given out in 4.5 s and each note is then 1.5 s: the parts are a third into its fourth
	check(volts(P + 0) == volts(P + 2) - 1.f && volts(P + 1) == volts(P + 3) - 1.f && volts(G + 0) > 4.f && volts(G + 3) > 4.f,
	      "LOW as it comes: parts 1 and 2 are an octave under parts 3 and 4");
	set(Salm::LOW_PARAM, 0.f);
	run(0.01f);
	check(volts(P + 0) == volts(P + 3) && volts(P + 1) == volts(P + 2), "LOW at nothing: all four at one pitch");
	// RESET
	count();
	pulse(Salm::RESET_INPUT);
	check(volts(Salm::LINE_OUTPUT) == 0.f && volts(G + 0) == 0.f && volts(G + 3) == 0.f, "a trigger at RESET drops every gate");
	run(1.f);
	check(rose[Salm::VERSE_OUTPUT] == 1, "and the tune begins again");
	set(Salm::SING_PARAM, 0.f);
	unplug(Salm::RESET_INPUT);

	// ---- the SING jack
	fresh();
	plug(Salm::SING_INPUT, 10.f);
	run(0.5f);
	check(rose[Salm::VERSE_OUTPUT] == 1 && m->lining.singing(), "a gate at SING sings as the button does");
	plug(Salm::SING_INPUT, 0.f);
	run(40.f);
	check(!m->lining.singing() && rose[Salm::DONE_OUTPUT] == 1, "let go, it sings the line in hand to its end and stops");

	// ---- LEARN
	fresh();
	set(Salm::LEARN_PARAM, 1.f);
	run(0.01f);
	check(m->lining.linesKept() == 4, "LEARN on: the tune is still there");
	const float first[3] = {0.f, 3.f, 7.f}, second[2] = {10.f, 12.f};
	for (float s : first)
		play(s, 0.2f, 0.1f);
	pulse(Salm::END_INPUT);
	for (float s : second)
		play(s, 0.2f, 0.1f);
	run(1.f); // REST is 0.8 s
	const salm::Tune& t = m->lining.tune;
	check(t.count == 2 && t.lines[0].count == 3 && t.lines[1].count == 2 && std::fabs(t.lines[0].notes[1].pitch - 0.25f) < 1e-4f
	      && std::fabs(t.lines[1].notes[1].pitch - 1.f) < 1e-4f,
	      "two lines played in at the jacks, one ended by END and one by a rest, are the tune now");
	check(rose[Salm::PRE_GATE_OUTPUT] == 5 && rose[Salm::LINE_OUTPUT] == 0, "what was played in went on to PRECENTOR, and nothing was answered");
	set(Salm::LEARN_PARAM, 0.f);
	set(Salm::SING_PARAM, 1.f);
	count();
	run(30.f);
	check(rose[Salm::DONE_OUTPUT] >= 1 && rose[G + 0] >= 1, "and SING sings it");
	// saved and brought back
	m->opening = false;
	json_t* j = m->dataToJson();
	salm::Character who = m->lining.who[2];
	m->onReset();
	check(m->lining.linesKept() == 4 && m->opening, "a reset module has French again and the opening on");
	m->lining.drawCharacters();
	m->opening = true;
	m->dataFromJson(j);
	json_decref(j);
	check(m->lining.linesKept() == 2 && m->lining.tune.lines[0].count == 3 && std::fabs(m->lining.tune.lines[0].notes[2].pitch - 7.f / 12.f) < 1e-4f
	      && std::fabs(m->lining.tune.lines[0].notes[0].length - 0.3f) < 0.001f,
	      "the tune comes back with the patch, notes and lengths");
	check(std::fabs(m->lining.who[2].pace - who.pace) < 1e-5f && std::fabs(m->lining.who[2].habit[1] - who.habit[1]) < 1e-5f && !m->opening,
	      "and so do the four characters and the opening's setting");

	// ---- the menu's tune, and none
	m->loadRequest = 0;
	run(0.01f);
	check(m->lining.linesKept() == 4, "French from the menu puts French back");
	m->clearRequest = true;
	set(Salm::SING_PARAM, 1.f);
	count();
	run(2.f);
	check(m->lining.linesKept() == 0 && rose[Salm::VERSE_OUTPUT] == 0 && !m->lining.singing(), "Clear the tune leaves none, and SING then does nothing");

	// ---- a line played in is answered
	fresh();
	m->clearRequest = true;
	run(0.01f);
	for (float s : first)
		play(s, 0.2f, 0.1f);
	pulse(Salm::END_INPUT);
	run(20.f);
	check(rose[Salm::DONE_OUTPUT] == 1 && rose[G + 0] == 1 && rose[G + 3] == 1 && m->lining.linesKept() == 0,
	      "with LEARN and SING off a line played in is sung back once, and not kept");

	// ---- the CV jacks
	fresh();
	plug(Salm::STRETCH_INPUT, 10.f);
	plug(Salm::DRIFT_INPUT, 10.f);
	plug(Salm::GRACE_INPUT, 10.f);
	run(0.01f);
	check(m->controls.stretch == 8.f && m->controls.drift == 0.4f && m->controls.grace == 1.f, "10 V at each CV jack takes its knob to the top");
	plug(Salm::STRETCH_INPUT, -10.f);
	plug(Salm::DRIFT_INPUT, -10.f);
	plug(Salm::GRACE_INPUT, -10.f);
	run(0.01f);
	check(m->controls.stretch == 1.f && m->controls.drift == 0.f && m->controls.grace == 0.f, "and -10 V to the bottom");

	// ---- everything thrown about
	fresh();
	finite = true;
	most = least = 0.f;
	for (int n = 0; n < 400; n++) {
		for (int p = 0; p < Salm::PARAMS_LEN; p++) {
			ParamQuantity* q = m->paramQuantities[p];
			set(p, q->getMinValue() + (q->getMaxValue() - q->getMinValue()) * random::uniform());
		}
		for (int i = 0; i < Salm::INPUTS_LEN; i++)
			plug(i, -12.f + 24.f * random::uniform());
		m->opening = random::uniform() < 0.5f;
		run(0.05f);
	}
	check(finite && most <= 10.f && least >= -11.f, string::f("every knob and jack thrown about: every output a number, %.1f V to %.1f V", least, most));

	// leave it as it came
	fresh();
	for (int o = 0; o < Salm::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelSalm = createModel<Salm, SalmWidget>("Salm");
