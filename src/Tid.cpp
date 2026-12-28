// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tíd: a clock that keeps time as a person does. There is always a steady
// click, its own or one patched in, and a player who hears it and plays along:
// ahead of it or behind, wandering and coming back, rushing when the mix is
// loud, easing at the end of a phrase. The click and the player both come out.
// The time itself is in tid/Player.
#include "plugin.hpp"
#include "tid/Player.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

const int PHRASES[5] = {1, 2, 4, 8, 16};
const int PULSES[6] = {1, 2, 4, 8, 12, 24};
const int SHOWN = 16;

// What the screen shows, copied from the player so that the screen never reads it while it moves.
struct Shown {
	float off[SHOWN] = {}, ratio[SHOWN] = {};
	bool bar[SHOWN] = {};
	int count = 0;
	float playerTempo = 120.f, clickTempo = 120.f, offMs = 0.f;
	int bars = 0, beat = 0, beats = 4, phraseBar = 0, phraseBars = 4, player = 0;
	bool playing = false, waiting = false, external = false, newTake = false;
};

void copyShown(const tid::Player& p, const tid::Controls& c, Shown& s) {
	s.count = std::min(p.marks(), SHOWN);
	for (int k = 0; k < s.count; k++) {
		const tid::Mark& m = p.mark(k);
		s.off[k] = m.off;
		s.ratio[k] = m.ratio;
		s.bar[k] = m.bar;
	}
	s.playerTempo = (float) p.playerTempo();
	s.clickTempo = (float) p.clickTempo();
	s.offMs = (float) (1000.0 * p.offSeconds());
	s.bars = p.bar();
	s.beat = p.beatInBar();
	s.beats = clamp(c.beats, 1, 16);
	s.phraseBars = clamp(c.phrase, 1, 64);
	s.phraseBar = p.beatInPhrase() / s.beats;
	s.player = c.player;
	s.newTake = c.newTake;
	s.playing = p.playing();
	s.waiting = p.waiting();
	s.external = p.external();
}

} // namespace

struct Tid : Module {
	enum ParamId {
		TEMPO_PARAM, FOLLOW_PARAM, FEEL_PARAM, WANDER_PARAM, LOOSE_PARAM, LEAN_PARAM,
		SHAPE_PARAM, PHRASE_PARAM, BEATS_PARAM, SWING_PARAM,
		RUN_PARAM, RESET_PARAM, TAP_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		CLOCK_INPUT, IN_L_INPUT, IN_R_INPUT, SWING_INPUT, RUN_INPUT, RESET_INPUT,
		TEMPO_INPUT, FOLLOW_INPUT, FEEL_INPUT, WANDER_INPUT, LOOSE_INPUT, LEAN_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		CLICK_OUTPUT, BAR_OUTPUT, BEAT_OUTPUT, EIGHTH_OUTPUT, TRIPLET_OUTPUT, SIXTEENTH_OUTPUT, RESET_OUTPUT, TEMPO_OUTPUT, OFF_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		RUN_LIGHT, RESET_LIGHT, TAP_LIGHT,
		CLICK_LIGHT, BAR_LIGHT, BEAT_LIGHT, EIGHTH_LIGHT, TRIPLET_LIGHT, SIXTEENTH_LIGHT,
		LIGHTS_LEN
	};

	struct TempoQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Tid* m = static_cast<Tid*>(module);
			std::string s = string::f("%.1f beats a minute", tid::tempoOf(getValue()));
			if (m && m->inputs[CLOCK_INPUT].isConnected())
				s += m->carryOn ? " (the clock sets it while its pulses come)" : " (the clock sets it while it is patched)";
			return s;
		}
	};
	struct FollowQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const double a = tid::Player::followGain(getValue());
			if (a <= 0.0)
				return "deaf: it takes the click's tempo as it sets out and does not hear it after";
			if (a > 1.004)
				return string::f("it takes %.0f%% of each error off the next beat, and overshoots", 100.0 * a);
			if (a > 0.996)
				return "on the click every beat";
			return string::f("it takes %.0f%% of each error off the next beat", 100.0 * a);
		}
	};
	struct FeelQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Tid* m = static_cast<Tid*>(module);
			const float v = getValue();
			if (std::fabs(v) < 0.005f)
				return "on the beat";
			const double tempo = m && m->player.clickTempo() > 0.0 ? m->player.clickTempo() : 120.0;
			return string::f("%.0f ms %s the beat at %.0f (an eighth of a beat at the end)", std::fabs(v) * 60000.0 / tempo / 8.0, v > 0.f ? "ahead of" : "behind", tempo);
		}
	};
	struct WanderQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v <= 0.f)
				return "none";
			return string::f("its tempo drifts up to %.0f%% faster or slower", 100.f * (std::pow(1.2f, v) - 1.f));
		}
	};
	struct LooseQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Tid* m = static_cast<Tid*>(module);
			const float v = getValue();
			if (v <= 0.f)
				return "none: every pulse where it was meant";
			const double tempo = m && m->player.playerTempo() > 0.0 ? m->player.playerTempo() : 120.0;
			return string::f("each pulse up to %.1f%% of a beat early or late (%.0f ms at %.0f)", 10.f * v, v * 6000.0 / tempo, tempo);
		}
	};
	struct LeanQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (std::fabs(v) < 0.005f)
				return "none";
			return string::f("5 V of sound makes it %.0f%% %s", 100.f * std::fabs(std::pow(1.25f, v) - 1.f), v > 0.f ? "faster: it rushes when loud" : "slower: it drags when loud");
		}
	};
	struct ShapeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v <= 0.f)
				return "none";
			return string::f("the last beat of a phrase %.0f%% longer", 100.f * (std::pow(1.3f, v) - 1.f));
		}
	};
	struct PhraseQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const int n = PHRASES[clamp((int) std::floor(getValue() + 0.5f), 0, 4)];
			return string::f("%d bar%s", n, n == 1 ? "" : "s");
		}
	};
	struct BeatsQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%d to the bar", (int) std::floor(getValue() + 0.5f)); }
	};
	struct SwingQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Tid* m = static_cast<Tid*>(module);
			const bool eases = m ? m->swingEases : true;
			const double tempo = m && m->player.playerTempo() > 0.0 ? m->player.playerTempo() : 120.0;
			const double s = tid::Player::swingAt(getValue(), eases ? tempo : 120.0, eases);
			if (getValue() <= 0.f)
				return "even";
			const double at = tid::Player::swingAt(getValue(), 120.0, false);
			std::string text = string::f("%.2f to 1", at / (1.0 - at));
			if (eases && std::fabs(tempo - 120.0) >= 0.5)
				text += string::f(" at 120; %.2f to 1 at %.0f", s / (1.0 - s), tempo);
			return text;
		}
	};

	tid::Player player;
	tid::Controls controls;
	tid::Output out;
	Shown shown;
	float rate = 0.f;
	int controlDivider = 0, lightDivider = 0;
	bool runOn = true, runGate = false;
	bool buttonWas[3] = {};
	int clockGate = -1, resetGate = -1;
	// the menu's
	int pulses = 1, playerNumber = 0, pulseLength = 0;
	bool swingEases = true, newTake = false, carryOn = false;
	// TAP
	double tapGaps[4] = {};
	int tapCount = 0;
	long tapAge = 1L << 30;
	float flash[LIGHTS_LEN] = {};

	Tid() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<TempoQuantity>(TEMPO_PARAM, 0.f, 1.f, tid::knobOfTempo(120.0), "Tempo: the click's, with no cable at CLOCK");
		configParam<FollowQuantity>(FOLLOW_PARAM, 0.f, 1.f, 0.5f, "Follow: how hard the player holds to the click");
		configParam<FeelQuantity>(FEEL_PARAM, -1.f, 1.f, 1.f / 3.f, "Feel: where the player likes to sit");
		configParam<WanderQuantity>(WANDER_PARAM, 0.f, 1.f, 0.2f, "Wander: how far the tempo in its head drifts");
		configParam<LooseQuantity>(LOOSE_PARAM, 0.f, 1.f, 0.2f, "Loose: the hand");
		configParam<LeanQuantity>(LEAN_PARAM, -1.f, 1.f, 0.f, "Lean: what the loudness at IN does to its tempo");
		configParam<ShapeQuantity>(SHAPE_PARAM, 0.f, 1.f, 0.f, "Shape: how much it eases toward the end of each phrase");
		configParam<PhraseQuantity>(PHRASE_PARAM, 0.f, 4.f, 2.f, "Phrase");
		paramQuantities[PHRASE_PARAM]->snapEnabled = true;
		configParam<BeatsQuantity>(BEATS_PARAM, 2.f, 8.f, 4.f, "Beats");
		paramQuantities[BEATS_PARAM]->snapEnabled = true;
		configParam<SwingQuantity>(SWING_PARAM, 0.f, 1.f, 0.f, "Swing: the off-beat eighths late, and the sixteenths with them");
		configButton(RUN_PARAM, "Run");
		configButton(RESET_PARAM, "Reset: the player is on the click at the head of a bar and a phrase");
		configButton(TAP_PARAM, "Tap: twice or more, and TEMPO is what was tapped");
		for (int p : {RUN_PARAM, RESET_PARAM, TAP_PARAM})
			paramQuantities[p]->randomizeEnabled = false;
		configInput(CLOCK_INPUT, "Clock: the click, in place of Tíd's own");
		configInput(IN_L_INPUT, "The sound LEAN listens to, left (or both sides)");
		configInput(IN_R_INPUT, "The sound LEAN listens to, right");
		configInput(SWING_INPUT, "Swing CV: 0 to 10 V across the knob, added to it");
		configInput(RUN_INPUT, "Run: a gate, and it runs while the gate is high");
		configInput(RESET_INPUT, "Reset: a trigger");
		configInput(TEMPO_INPUT, "Tempo CV: 1 V a doubling, added to the knob");
		configInput(FOLLOW_INPUT, "Follow CV: 0 to 10 V across the knob, added to it");
		configInput(FEEL_INPUT, "Feel CV: 5 V either way across the knob, added to it");
		configInput(WANDER_INPUT, "Wander CV: 0 to 10 V across the knob, added to it");
		configInput(LOOSE_INPUT, "Loose CV: 0 to 10 V across the knob, added to it");
		configInput(LEAN_INPUT, "Lean CV: 5 V either way across the knob, added to it");
		configOutput(CLICK_OUTPUT, "Click: the steady beat the player hears");
		configOutput(BAR_OUTPUT, "Bar: the player's, a pulse a bar");
		configOutput(BEAT_OUTPUT, "Beat: the player's, a pulse a beat");
		configOutput(EIGHTH_OUTPUT, "8th: two to the beat");
		configOutput(TRIPLET_OUTPUT, "Triplet: three to the beat");
		configOutput(SIXTEENTH_OUTPUT, "16th: four to the beat");
		configOutput(RESET_OUTPUT, "Reset: a trigger when it is reset or starts");
		configOutput(TEMPO_OUTPUT, "Tempo: how far the player's tempo is from the click's, 1 V a doubling");
		configOutput(OFF_OUTPUT, "Off: how far the last beat fell from the click, 5 V half a beat late and -5 V half a beat early");
	}

	void onReset() override {
		runOn = true;
		runGate = false;
		pulses = 1;
		playerNumber = 0;
		pulseLength = 0;
		swingEases = true;
		newTake = false;
		carryOn = false;
		clockGate = resetGate = -1;
		controlDivider = 0;
		tapCount = 0;
		tapAge = 1L << 30;
		player.restart();
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		player.setRate(rate);
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "run", json_boolean(runOn));
		json_object_set_new(root, "pulses", json_integer(pulses));
		json_object_set_new(root, "player", json_integer(playerNumber));
		json_object_set_new(root, "pulseLength", json_integer(pulseLength));
		json_object_set_new(root, "swingEases", json_boolean(swingEases));
		json_object_set_new(root, "newTake", json_boolean(newTake));
		json_object_set_new(root, "carryOn", json_boolean(carryOn));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* j = json_object_get(root, "run");
		if (j)
			runOn = json_is_true(j);
		j = json_object_get(root, "pulses");
		if (j)
			pulses = clamp((int) json_integer_value(j), 1, 24);
		j = json_object_get(root, "player");
		if (j)
			playerNumber = clamp((int) json_integer_value(j), 0, tid::PLAYERS - 1);
		j = json_object_get(root, "pulseLength");
		if (j)
			pulseLength = clamp((int) json_integer_value(j), 0, 2);
		j = json_object_get(root, "swingEases");
		if (j)
			swingEases = json_is_true(j);
		j = json_object_get(root, "newTake");
		if (j)
			newTake = json_is_true(j);
		j = json_object_get(root, "carryOn");
		if (j)
			carryOn = json_is_true(j);
	}

	void readControls() {
		tid::Controls& c = controls;
		c.tempo = std::fmax(10.0, std::fmin(600.0, (double) tid::tempoOf(params[TEMPO_PARAM].getValue()) * std::pow(2.0, (double) clamp(inputs[TEMPO_INPUT].getVoltage(), -6.f, 6.f))));
		c.clocked = inputs[CLOCK_INPUT].isConnected();
		c.pulses = pulses;
		c.follow = clamp(params[FOLLOW_PARAM].getValue() + inputs[FOLLOW_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		c.feel = clamp(params[FEEL_PARAM].getValue() + inputs[FEEL_INPUT].getVoltage() * 0.2f, -1.f, 1.f);
		c.wander = clamp(params[WANDER_PARAM].getValue() + inputs[WANDER_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		c.loose = clamp(params[LOOSE_PARAM].getValue() + inputs[LOOSE_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		c.lean = clamp(params[LEAN_PARAM].getValue() + inputs[LEAN_INPUT].getVoltage() * 0.2f, -1.f, 1.f);
		c.shape = params[SHAPE_PARAM].getValue();
		c.phrase = PHRASES[clamp((int) std::floor(params[PHRASE_PARAM].getValue() + 0.5f), 0, 4)];
		c.beats = clamp((int) std::floor(params[BEATS_PARAM].getValue() + 0.5f), 2, 8);
		c.swing = clamp(params[SWING_PARAM].getValue() + inputs[SWING_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		c.swingEases = swingEases;
		c.player = playerNumber;
		c.newTake = newTake;
		c.take = random::u32();
		c.carryOn = carryOn;
		c.pulseLength = pulseLength;
	}

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			player.setRate(rate);
		}

		tid::Input in;
		bool tapped = false;
		for (int k = 0; k < 3; k++) {
			const bool pressed = params[RUN_PARAM + k].getValue() > 0.5f;
			if (pressed && !buttonWas[k]) {
				if (k == 0)
					runOn = !runOn;
				else if (k == 1)
					in.reset = true;
				else
					tapped = true;
			}
			buttonWas[k] = pressed;
		}
		// a CLOCK or RESET found high when first seen is not a pulse
		{
			const bool there = inputs[CLOCK_INPUT].isConnected();
			const bool now = there && high(clockGate > 0, inputs[CLOCK_INPUT].getVoltage());
			in.clock = clockGate == 0 && now;
			clockGate = there ? (int) now : -1;
		}
		{
			const bool there = inputs[RESET_INPUT].isConnected();
			const bool now = there && high(resetGate > 0, inputs[RESET_INPUT].getVoltage());
			in.reset = in.reset || (resetGate == 0 && now);
			resetGate = there ? (int) now : -1;
		}
		runGate = inputs[RUN_INPUT].isConnected() && high(runGate, inputs[RUN_INPUT].getVoltage());

		// TAP: the mean of the last gaps, up to four, is the tempo
		if (tapAge < (1L << 30))
			tapAge++;
		if (tapped) {
			const double gap = (double) tapAge / (double) args.sampleRate;
			if (gap > 3.0)
				tapCount = 0;
			else if (gap >= 0.2) {
				tapGaps[tapCount % 4] = gap;
				tapCount++;
				double sum = 0.0;
				const int n = std::min(tapCount, 4);
				for (int i = 0; i < n; i++)
					sum += tapGaps[i];
				params[TEMPO_PARAM].setValue(tid::knobOfTempo(60.0 * (double) n / sum));
				controlDivider = 0;
			}
			if (gap >= 0.2) {
				tapAge = 0;
				flash[TAP_LIGHT] = 1.f;
			}
		}

		if (--controlDivider <= 0) {
			controlDivider = 8;
			readControls();
		}
		controls.run = inputs[RUN_INPUT].isConnected() ? runGate : runOn;
		{
			const float l = inputs[IN_L_INPUT].getVoltageSum();
			const float r = inputs[IN_R_INPUT].isConnected() ? inputs[IN_R_INPUT].getVoltageSum() : l;
			in.loud = 0.5f * (std::fabs(l) + std::fabs(r));
		}

		player.process(controls, in, out);

		outputs[CLICK_OUTPUT].setVoltage(out.click ? 10.f : 0.f);
		for (int o = 0; o < tid::OUTS; o++)
			outputs[BAR_OUTPUT + o].setVoltage(out.out[o] ? 10.f : 0.f);
		outputs[RESET_OUTPUT].setVoltage(out.reset ? 10.f : 0.f);
		outputs[TEMPO_OUTPUT].setVoltage(out.tempo);
		outputs[OFF_OUTPUT].setVoltage(out.off);

		if (out.click)
			flash[CLICK_LIGHT] = 1.f;
		for (int o = 0; o < tid::OUTS; o++)
			if (out.out[o])
				flash[BAR_LIGHT + o] = 1.f;
		if (out.reset)
			flash[RESET_LIGHT] = 1.f;

		if (++lightDivider >= 64) {
			lightDivider = 0;
			const float dt = 64.f * args.sampleTime;
			lights[RUN_LIGHT].setBrightness(controls.run ? 1.f : 0.f);
			for (int l = RESET_LIGHT; l < LIGHTS_LEN; l++) {
				lights[l].setBrightness(flash[l]);
				flash[l] = std::max(0.f, flash[l] - dt / 0.1f);
			}
			copyShown(player, controls, shown);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TTidBoneLight : TBase {
	TTidBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TTidBloodLight : TBase {
	TTidBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 390 by 380, 26 HP). The screen
// under the title; six large knobs, each with its CV jack below it; then the
// four small knobs and the three buttons, with the other jacks below them; and
// on the plate the nine outputs.
inline float col(float i) { return 34.f + 62.f * i; }
inline float outCol(float i) { return 32.f + 40.75f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 362.f, SCREEN_H = 74.f;
const float Y_A = 146.f, Y_CV = 190.f, Y_B = 238.f, Y_C = 282.f, ROW = 340.f;
const float X_SHAPE = 30.f, X_PHRASE = 77.f, X_BEATS = 124.f, X_SWING = 171.f, X_RUN = 232.f, X_RESET = 279.f, X_TAP = 326.f, X_LOGO = 350.f;

struct TidScreen : TransparentWidget {
	Tid* module = NULL;

	// With no module, a player a few bars in.
	static const Shown& sample() {
		static Shown s;
		static bool made = false;
		if (!made) {
			made = true;
			tid::Player p;
			tid::Controls c;
			tid::Input in;
			tid::Output o;
			p.setRate(2000.0);
			c.feel = 1.f / 3.f;
			c.wander = 0.5f;
			c.loose = 0.4f;
			c.player = 2;
			for (int i = 0; i < 2000 * 11; i++)
				p.process(c, in, o);
			copyShown(p, c, s);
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

		// The last eight beats. A ruled line is the click's beat; the mark by it is the player's,
		// to the left where it was early and to the right where it was late.
		const float x0 = 12.f, slot = 28.f, top = 9.f, bottom = 41.f;
		const int slots = 8;
		for (int i = 0; i < slots; i++) {
			const int back = slots - 1 - i;
			const float cx = x0 + slot * ((float) i + 0.5f);
			const bool there = back < s.count;
			nvgBeginPath(vg);
			nvgRect(vg, cx - 0.3f, top, 0.6f, bottom - top);
			nvgFillColor(vg, there && s.bar[back] ? ash : rule);
			nvgFill(vg);
			if (!there)
				continue;
			const float mx = cx + clamp(s.off[back], -0.5f, 0.5f) * slot;
			nvgBeginPath(vg);
			nvgRect(vg, std::min(cx, mx), (top + bottom) / 2.f - 0.4f, std::fabs(mx - cx), 0.8f);
			nvgFillColor(vg, dim);
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgRect(vg, mx - 0.9f, top + 6.f, 1.8f, bottom - top - 12.f);
			nvgFillColor(vg, back == 0 ? blood : bone);
			nvgFill(vg);
		}
		// Under them, the tempo in the player's head against the click's, over sixteen beats.
		const float mid = 56.f, reach = 9.f, wide = slot * (float) slots;
		nvgBeginPath(vg);
		nvgRect(vg, x0, mid - 0.3f, wide, 0.6f);
		nvgFillColor(vg, rule);
		nvgFill(vg);
		if (s.count > 1) {
			nvgBeginPath(vg);
			for (int k = s.count - 1; k >= 0; k--) {
				const float x = x0 + wide * ((float) (SHOWN - 1 - k) + 0.5f) / (float) SHOWN;
				const float y = mid - clamp(std::log2(std::max(s.ratio[k], 0.01f)) / 0.33f, -1.f, 1.f) * reach;
				if (k == s.count - 1)
					nvgMoveTo(vg, x, y);
				else
					nvgLineTo(vg, x, y);
			}
			nvgStrokeColor(vg, nvgRGBA(0xd8, 0xd3, 0xc6, 0xb0));
			nvgStrokeWidth(vg, 1.f);
			nvgLineJoin(vg, NVG_ROUND);
			nvgStroke(vg);
		}

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFontSize(vg, 4.6f);
			nvgTextLetterSpacing(vg, 0.8f);
			nvgFillColor(vg, dim);
			nvgText(vg, x0, 69.f, "EARLY  |  LATE", NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgText(vg, x0 + wide, 69.f, "FASTER ABOVE THE LINE", NULL);

			const float infoX = 250.f;
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFontSize(vg, 8.6f);
			nvgTextLetterSpacing(vg, 0.6f);
			nvgFillColor(vg, bone);
			const float end = nvgText(vg, infoX, 17.f, string::f("%.1f", s.playerTempo).c_str(), NULL);
			nvgFontSize(vg, 5.6f);
			nvgTextLetterSpacing(vg, 0.8f);
			nvgFillColor(vg, ash);
			nvgText(vg, end + 4.f, 17.f, "A MINUTE", NULL);
			nvgText(vg, infoX, 28.f, string::f("CLICK %.1f%s", s.clickTempo, s.external ? "  PATCHED" : "").c_str(), NULL);
			nvgFillColor(vg, bone);
			if (std::fabs(s.offMs) < 0.5f)
				nvgText(vg, infoX, 39.f, "ON THE CLICK", NULL);
			else
				nvgText(vg, infoX, 39.f, string::f("%.0f MS %s", std::fabs(s.offMs), s.offMs < 0.f ? "AHEAD" : "BEHIND").c_str(), NULL);
			nvgFillColor(vg, ash);
			nvgText(vg, infoX, 50.f, string::f("BAR %d   BEAT %d OF %d", std::max(1, s.bars), s.beat + 1, s.beats).c_str(), NULL);
			if (s.waiting) {
				nvgFillColor(vg, blood);
				nvgText(vg, infoX, 63.f, "WAITING FOR THE CLOCK", NULL);
			}
			else if (!s.playing) {
				nvgFillColor(vg, dim);
				nvgText(vg, infoX, 63.f, "STOPPED", NULL);
			}
			else {
				nvgFillColor(vg, dim);
				const std::string who = s.newTake ? std::string("A NEW TAKE") : string::f("PLAYER %d", s.player + 1);
				nvgText(vg, infoX, 63.f, (who + string::f("   PHRASE %d OF %d", s.phraseBar + 1, s.phraseBars)).c_str(), NULL);
			}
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

struct TidLabels : TransparentWidget {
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
				const float x = X_LOGO - w / 2.f, y = Y_C - 2.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "T\xc3\x8d" "D", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "HUMAN CLOCK", NULL);

		// each knob that has a CV jack is joined to it, and RUN and RESET to theirs
		nvgBeginPath(vg);
		for (int i = 0; i < 6; i++)
			nvgRect(vg, col(i) - 0.3f, Y_A + 20.f, 0.6f, Y_CV - Y_A - 33.f);
		for (float x : {X_SWING, X_RUN, X_RESET})
			nvgRect(vg, x - 0.3f, Y_B + 13.f, 0.6f, Y_C - Y_B - 27.f);
		nvgFillColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgFill(vg);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const tops[6] = {"TEMPO", "FOLLOW", "FEEL", "WANDER", "LOOSE", "LEAN"};
		for (int i = 0; i < 6; i++)
			nvgText(vg, col(i) + 0.75f, Y_A - 21.f, tops[i], NULL);
		nvgText(vg, X_SHAPE + 0.75f, Y_B - 18.f, "SHAPE", NULL);
		nvgText(vg, X_PHRASE + 0.75f, Y_B - 18.f, "PHRASE", NULL);
		nvgText(vg, X_BEATS + 0.75f, Y_B - 18.f, "BEATS", NULL);
		nvgText(vg, X_SWING + 0.75f, Y_B - 18.f, "SWING", NULL);
		nvgText(vg, X_RUN + 0.75f, Y_B - 17.f, "RUN", NULL);
		nvgText(vg, X_RESET + 0.75f, Y_B - 17.f, "RESET", NULL);
		nvgText(vg, X_TAP + 0.75f, Y_B - 17.f, "TAP", NULL);
		nvgText(vg, X_SHAPE + 0.75f, Y_C - 17.f, "CLOCK", NULL);
		nvgText(vg, X_PHRASE + 0.75f, Y_C - 17.f, "IN L", NULL);
		nvgText(vg, X_BEATS + 0.75f, Y_C - 17.f, "IN R", NULL);

		// what FEEL's and LEAN's two ways are
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 4.8f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, col(2) - 14.f, Y_A + 22.f, "BEHIND", NULL);
		nvgText(vg, col(5) - 14.f, Y_A + 22.f, "DRAGS", NULL);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		nvgText(vg, col(2) + 14.f, Y_A + 22.f, "AHEAD", NULL);
		nvgText(vg, col(5) + 14.f, Y_A + 22.f, "RUSHES", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const outs[9] = {"CLICK", "BAR", "BEAT", "8TH", "TRIPLET", "16TH", "RESET", "TEMPO", "OFF"};
		for (int i = 0; i < 9; i++)
			nvgText(vg, outCol(i) + 0.6f, ROW - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct TidWidget : ModuleWidget {
	TidWidget(Tid* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Tid.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		TidLabels* labels = new TidLabels;
		labels->box.size = box.size;
		addChild(labels);

		TidScreen* screen = new TidScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		for (int i = 0; i < 6; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(i), Y_A), module, Tid::TEMPO_PARAM + i));
			addInput(createInputCentered<PJ301MPort>(Vec(col(i), Y_CV), module, Tid::TEMPO_INPUT + i));
		}
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_SHAPE, Y_B), module, Tid::SHAPE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_PHRASE, Y_B), module, Tid::PHRASE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_BEATS, Y_B), module, Tid::BEATS_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_SWING, Y_B), module, Tid::SWING_PARAM));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TTidBoneLight<>>>>(Vec(X_RUN, Y_B), module, Tid::RUN_PARAM, Tid::RUN_LIGHT));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TTidBoneLight<>>>>(Vec(X_RESET, Y_B), module, Tid::RESET_PARAM, Tid::RESET_LIGHT));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TTidBoneLight<>>>>(Vec(X_TAP, Y_B), module, Tid::TAP_PARAM, Tid::TAP_LIGHT));

		addInput(createInputCentered<PJ301MPort>(Vec(X_SHAPE, Y_C), module, Tid::CLOCK_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_PHRASE, Y_C), module, Tid::IN_L_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_BEATS, Y_C), module, Tid::IN_R_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_SWING, Y_C), module, Tid::SWING_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_RUN, Y_C), module, Tid::RUN_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_RESET, Y_C), module, Tid::RESET_INPUT));

		for (int i = 0; i < 9; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(outCol(i), ROW), module, Tid::CLICK_OUTPUT + i));
		// a light for the click, and red ones for the player's
		addChild(createLightCentered<SmallSimpleLight<TTidBoneLight<>>>(Vec(outCol(0), ROW - 29.f), module, Tid::CLICK_LIGHT));
		for (int i = 1; i < 6; i++)
			addChild(createLightCentered<SmallSimpleLight<TTidBloodLight<>>>(Vec(outCol(i), ROW - 29.f), module, Tid::CLICK_LIGHT + i));
	}

	void appendContextMenu(Menu* menu) override {
		Tid* m = dynamic_cast<Tid*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Pulses to the beat at CLOCK", {"1", "2", "4", "8", "12", "24"},
			[=]() {
				for (int i = 0; i < 6; i++)
					if (PULSES[i] == m->pulses)
						return (size_t) i;
				return (size_t) 0;
			},
			[=](size_t i) { m->pulses = PULSES[std::min(i, (size_t) 5)]; }));
		menu->addChild(createCheckMenuItem("Carry on alone at TEMPO when the click is silent", "", [=]() { return m->carryOn; }, [=]() { m->carryOn = !m->carryOn; }));
		menu->addChild(createIndexSubmenuItem("Pulse length", {"1 ms", "5 ms", "Half the step"}, [=]() { return (size_t) m->pulseLength; }, [=](size_t i) { m->pulseLength = (int) std::min(i, (size_t) 2); }));

		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Player, the same from RESET every time", {"1", "2", "3", "4", "5", "6", "7", "8"}, [=]() { return (size_t) m->playerNumber; }, [=](size_t i) { m->playerNumber = (int) std::min(i, (size_t) (tid::PLAYERS - 1)); }));
		menu->addChild(createCheckMenuItem("A new take each time", "", [=]() { return m->newTake; }, [=]() { m->newTake = !m->newTake; }));
		menu->addChild(createCheckMenuItem("Swing straightens as the tempo climbs", "", [=]() { return m->swingEases; }, [=]() { m->swingEases = !m->swingEases; }));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Tid* m = dynamic_cast<Tid*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Tid* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to tid-selftest.log in the Rack user folder.
void TidWidget::selfTest(Tid* m) {
	FILE* log = std::fopen(asset::user("tid-selftest.log").c_str(), "w");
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
	long n = 0;     // samples since it was last made fresh
	long every = 0; // a clock pulse every so many samples, or none
	std::vector<long> rises[Tid::OUTPUTS_LEN];
	bool was[Tid::OUTPUTS_LEN] = {};
	auto step = [&]() {
		if (every > 0)
			m->inputs[Tid::CLOCK_INPUT].setVoltage(n % every < 40 ? 10.f : 0.f);
		m->process(args);
		args.frame++;
		for (int o = 0; o < Tid::OUTPUTS_LEN; o++) {
			const float v = volts(o);
			finite = finite && std::isfinite(v);
			most = std::max(most, std::fabs(v));
			const bool up = v > 5.f;
			if (up && !was[o] && o < Tid::TEMPO_OUTPUT)
				rises[o].push_back(n);
			was[o] = up;
		}
		n++;
	};
	auto run = [&](long samples) {
		for (long i = 0; i < samples; i++)
			step();
	};
	auto forget = [&]() {
		for (int o = 0; o < Tid::OUTPUTS_LEN; o++)
			rises[o].clear();
	};
	auto press = [&](int param) {
		set(param, 1.f);
		step();
		set(param, 0.f);
		step();
	};
	auto fresh = [&]() {
		// everything as it comes, nothing patched but the outputs
		for (int p = 0; p < Tid::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Tid::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Tid::OUTPUTS_LEN; o++) {
			m->outputs[o].channels = 1;
			was[o] = false;
		}
		m->onReset();
		for (int k = 0; k < 3; k++)
			m->buttonWas[k] = false;
		every = 0;
		n = 0;
		forget();
	};
	// with nothing asked of the player
	auto plain = [&]() {
		fresh();
		set(Tid::FEEL_PARAM, 0.f);
		set(Tid::WANDER_PARAM, 0.f);
		set(Tid::LOOSE_PARAM, 0.f);
	};
	auto count = [&](int o) { return (long) rises[o].size(); };
	// how far the last-but-one beat is from the click nearest it, in samples
	auto lead = [&](size_t k) {
		long best = 1L << 40;
		for (long t : rises[Tid::CLICK_OUTPUT])
			if (std::labs(rises[Tid::BEAT_OUTPUT][k] - t) < std::labs(best))
				best = rises[Tid::BEAT_OUTPUT][k] - t;
		return best;
	};

	// As it comes: running at 120, a player a little ahead of the click.
	fresh();
	run(48000 * 12);
	{
		double mean = 0.0;
		int counted = 0;
		for (size_t k = 8; k + 1 < rises[Tid::BEAT_OUTPUT].size(); k++) {
			mean += (double) lead(k);
			counted++;
		}
		mean /= std::max(1, counted);
		check(count(Tid::CLICK_OUTPUT) == 24 && rises[Tid::CLICK_OUTPUT][1] == 24000 && count(Tid::BEAT_OUTPUT) >= 24 && count(Tid::BEAT_OUTPUT) <= 25, string::f("as it comes it runs at 120: %ld clicks and %ld beats in twelve seconds", count(Tid::CLICK_OUTPUT), count(Tid::BEAT_OUTPUT)));
		check(mean < -300.0 && mean > -2200.0, string::f("and the player is a little ahead of the click: %.1f ms on average", -mean / 48.0));
		check(count(Tid::RESET_OUTPUT) == 1 && rises[Tid::RESET_OUTPUT][0] == 0 && rises[Tid::BAR_OUTPUT][0] == 0 && count(Tid::BAR_OUTPUT) >= 6 && count(Tid::BAR_OUTPUT) <= 7, "RESET given as it sets out, and a bar every four beats");
		check(text(Tid::TEMPO_PARAM) == "120.0 beats a minute" && text(Tid::PHRASE_PARAM) == "4 bars" && text(Tid::BEATS_PARAM) == "4 to the bar" && text(Tid::SWING_PARAM) == "even" && text(Tid::LEAN_PARAM) == "none" && text(Tid::SHAPE_PARAM) == "none", "the knobs say: " + text(Tid::TEMPO_PARAM) + "; " + text(Tid::PHRASE_PARAM) + "; " + text(Tid::BEATS_PARAM) + "; " + text(Tid::SWING_PARAM));
		check(text(Tid::FOLLOW_PARAM) == "it takes 60% of each error off the next beat" && text(Tid::FEEL_PARAM).find("21 ms ahead of the beat at 120") == 0 && text(Tid::WANDER_PARAM) == "its tempo drifts up to 4% faster or slower" && text(Tid::LOOSE_PARAM).find("each pulse up to 2.0% of a beat early or late (10 ms at") == 0, "and: " + text(Tid::FOLLOW_PARAM) + "; " + text(Tid::FEEL_PARAM) + "; " + text(Tid::WANDER_PARAM) + "; " + text(Tid::LOOSE_PARAM));
		check(m->lights[Tid::RUN_LIGHT].getBrightness() == 1.f && m->shown.playing && m->shown.count == 16 && m->shown.bars >= 6, "RUN's light is on, and the screen has its beats");
	}

	// The same every time.
	{
		fresh();
		run(48000 * 6);
		const std::vector<long> first = rises[Tid::SIXTEENTH_OUTPUT];
		fresh();
		run(48000 * 6);
		check(first == rises[Tid::SIXTEENTH_OUTPUT] && first.size() > 40, "set out again, it is the same take to the sample");
		fresh();
		m->playerNumber = 4;
		run(48000 * 6);
		check(first != rises[Tid::SIXTEENTH_OUTPUT], "and player 5 is another");
	}

	// With nothing asked of the player, it is on the click.
	plain();
	run(48000 * 8);
	check(rises[Tid::BEAT_OUTPUT] == rises[Tid::CLICK_OUTPUT] && count(Tid::BEAT_OUTPUT) == 16, "FEEL, WANDER and LOOSE at nothing: every beat on the click, to the sample");
	check(count(Tid::EIGHTH_OUTPUT) == 32 && count(Tid::TRIPLET_OUTPUT) == 48 && count(Tid::SIXTEENTH_OUTPUT) == 64 && count(Tid::BAR_OUTPUT) == 4 && rises[Tid::SIXTEENTH_OUTPUT][5] == 30000, "two, three and four to the beat, a bar every four");
	check(volts(Tid::TEMPO_OUTPUT) == 0.f && volts(Tid::OFF_OUTPUT) == 0.f, "TEMPO and OFF at 0 V");

	// RUN.
	plain();
	run(1000);
	press(Tid::RUN_PARAM);
	run(200);
	{
		bool quiet = true;
		for (int o = 0; o < Tid::OUTPUTS_LEN; o++)
			quiet = quiet && volts(o) == 0.f;
		forget();
		run(48000);
		for (int o = 0; o < Tid::TEMPO_OUTPUT; o++)
			quiet = quiet && rises[o].empty();
		check(quiet && m->lights[Tid::RUN_LIGHT].getBrightness() == 0.f && !m->shown.playing, "RUN pressed: it stops, every output at 0 V, the light off");
		press(Tid::RUN_PARAM);
		run(48000);
		check(count(Tid::RESET_OUTPUT) == 1 && count(Tid::BAR_OUTPUT) == 1 && rises[Tid::BAR_OUTPUT][0] == rises[Tid::RESET_OUTPUT][0] && count(Tid::BEAT_OUTPUT) == 3 && rises[Tid::BEAT_OUTPUT][0] == rises[Tid::BAR_OUTPUT][0] && rises[Tid::BEAT_OUTPUT][1] - rises[Tid::BEAT_OUTPUT][0] == 24000, "pressed again: RESET, and it sets out from the head of the bar");
	}
	plain();
	plug(Tid::RUN_INPUT, 0.f);
	run(24000);
	check(count(Tid::BEAT_OUTPUT) == 0, "a cable at RUN, low: it does not run");
	plug(Tid::RUN_INPUT, 10.f);
	run(48000);
	check(count(Tid::BEAT_OUTPUT) == 2 && rises[Tid::BEAT_OUTPUT][0] == 24000, "the gate goes high: it runs while it is");
	plug(Tid::RUN_INPUT, 0.f);
	run(100);
	check(volts(Tid::BEAT_OUTPUT) == 0.f && volts(Tid::CLICK_OUTPUT) == 0.f, "and stops when it falls");

	// RESET.
	plain();
	run(48000 * 3 + 5000);
	forget();
	{
		const long at = n;
		press(Tid::RESET_PARAM);
		run(48000);
		check(count(Tid::RESET_OUTPUT) == 1 && rises[Tid::RESET_OUTPUT][0] == at && rises[Tid::BAR_OUTPUT][0] == at && rises[Tid::BEAT_OUTPUT][1] == at + 24000, "RESET pressed: the head of a bar at once, and RESET given");
		plug(Tid::RESET_INPUT, 0.f);
		run(7000);
		forget();
		const long then = n;
		plug(Tid::RESET_INPUT, 10.f);
		run(50);
		plug(Tid::RESET_INPUT, 0.f);
		run(30000);
		check(count(Tid::RESET_OUTPUT) == 1 && rises[Tid::BAR_OUTPUT][0] == then && rises[Tid::BEAT_OUTPUT][1] == then + 24000, "and a trigger at its jack does the same");
	}

	// TAP.
	plain();
	run(3000);
	for (int k = 0; k < 4; k++) {
		press(Tid::TAP_PARAM);
		run(19200 - 2);
	}
	check(text(Tid::TEMPO_PARAM) == "150.0 beats a minute", "TAP four times, 0.4 s apart: " + text(Tid::TEMPO_PARAM));
	forget();
	run(19200 * 12);
	check(rises[Tid::CLICK_OUTPUT].size() >= 11 && rises[Tid::CLICK_OUTPUT][10] - rises[Tid::CLICK_OUTPUT][9] == 19200, "and the click is at 150");

	// TEMPO's CV.
	plain();
	plug(Tid::TEMPO_INPUT, 1.f);
	run(48000 * 2);
	check(rises[Tid::CLICK_OUTPUT].size() >= 4 && rises[Tid::CLICK_OUTPUT][3] - rises[Tid::CLICK_OUTPUT][2] == 12000, "1 V at TEMPO's jack doubles it: 240");

	// A clock patched in.
	plain();
	plug(Tid::CLOCK_INPUT, 10.f);
	run(24000);
	check(count(Tid::BEAT_OUTPUT) == 0 && m->shown.waiting && text(Tid::TEMPO_PARAM).find("the clock sets it") != std::string::npos, "a cable at CLOCK and no pulses (the jack found high): it waits, and the screen says so");
	every = 16000;
	n = 40; // the clock's next rise is 15,960 samples on
	forget();
	{
		const long base = 40;
		run(16000 * 12);
		bool on = count(Tid::BEAT_OUTPUT) >= 11;
		for (size_t k = 0; k < rises[Tid::BEAT_OUTPUT].size(); k++)
			on = on && std::labs(rises[Tid::BEAT_OUTPUT][k] - (16000 * (long) (k + 1))) <= 1;
		check(on && base == 40 && count(Tid::CLICK_OUTPUT) == count(Tid::BEAT_OUTPUT), string::f("pulses at 180 a minute: the first is beat one and every beat is on a pulse (%ld beats)", count(Tid::BEAT_OUTPUT)));
		check(std::fabs(m->shown.clickTempo - 180.f) < 0.01f && m->shown.external, string::f("and the screen has the click at %.1f, patched", m->shown.clickTempo));
		every = 0;
		plug(Tid::CLOCK_INPUT, 0.f);
		run(16000 * 4);
		check(m->shown.waiting && volts(Tid::BEAT_OUTPUT) == 0.f, "the pulses stop: it waits");
		m->carryOn = true;
		forget();
		run(24000 * 4);
		check(count(Tid::BEAT_OUTPUT) >= 3 && !m->shown.waiting, "\"Carry on alone\" ticked: it goes on at TEMPO");
	}
	plain();
	m->pulses = 4;
	plug(Tid::CLOCK_INPUT, 0.f);
	run(10);
	every = 6000;
	n = 0;
	forget();
	run(24000 * 8 + 10);
	check(count(Tid::BEAT_OUTPUT) == 9 && count(Tid::CLICK_OUTPUT) == 9 && rises[Tid::BEAT_OUTPUT][8] == 24000 * 8, string::f("four pulses to the beat, in the menu: a beat to every four (%ld)", count(Tid::BEAT_OUTPUT)));

	// FEEL by its jack.
	plain();
	plug(Tid::FEEL_INPUT, 5.f);
	run(48000 * 12);
	check(lead(rises[Tid::BEAT_OUTPUT].size() - 2) == -3000 && std::fabs(volts(Tid::OFF_OUTPUT) + 1.25f) < 0.01f, string::f("5 V at FEEL's jack: an eighth of a beat ahead (%ld samples), and OFF at %.2f V", lead(rises[Tid::BEAT_OUTPUT].size() - 2), volts(Tid::OFF_OUTPUT)));

	// LEAN, and the sound at IN.
	plain();
	set(Tid::FOLLOW_PARAM, 0.f);
	set(Tid::LEAN_PARAM, 1.f);
	plug(Tid::IN_L_INPUT, 5.f);
	run(48000 * 6);
	{
		const std::vector<long>& b = rises[Tid::BEAT_OUTPUT];
		const long gap = b[b.size() - 1] - b[b.size() - 2];
		check(std::labs(gap - 19200) <= 30 && std::fabs(volts(Tid::TEMPO_OUTPUT) - 0.322f) < 0.005f, string::f("deaf, LEAN full right, 5 V at IN L: a quarter faster (a beat of %ld samples), and TEMPO at %.3f V", gap, volts(Tid::TEMPO_OUTPUT)));
	}
	plain();
	set(Tid::FOLLOW_PARAM, 0.f);
	set(Tid::LEAN_PARAM, 1.f);
	plug(Tid::IN_L_INPUT, 5.f);
	plug(Tid::IN_R_INPUT, 0.f);
	run(48000 * 6);
	{
		const std::vector<long>& b = rises[Tid::BEAT_OUTPUT];
		const long gap = b[b.size() - 1] - b[b.size() - 2];
		check(gap > 21000 && gap < 21800, string::f("with a cable at IN R it is the two sides together: half as loud, an eighth faster (%ld samples)", gap));
	}

	// SWING, and BEATS.
	plain();
	set(Tid::SWING_PARAM, 1.f);
	set(Tid::BEATS_PARAM, 3.f);
	run(48000 * 4);
	check(rises[Tid::EIGHTH_OUTPUT][1] == 18000 && rises[Tid::SIXTEENTH_OUTPUT][1] == 9000 && rises[Tid::SIXTEENTH_OUTPUT][3] == 21000 && rises[Tid::TRIPLET_OUTPUT][1] == 8000 && rises[Tid::BAR_OUTPUT][1] == 72000, "SWING full at 120: the off-beat eighth three quarters through the beat; BEATS at 3: a bar every three");
	check(text(Tid::SWING_PARAM) == "3.00 to 1" && text(Tid::BEATS_PARAM) == "3 to the bar", "the knobs say: " + text(Tid::SWING_PARAM) + "; " + text(Tid::BEATS_PARAM));
	plain();
	m->pulseLength = 2;
	run(48000 * 2);
	{
		long highFor = 0;
		for (long i = 0; i < 24000; i++) {
			step();
			highFor += volts(Tid::BEAT_OUTPUT) > 5.f;
		}
		check(std::labs(highFor - 12000) <= 1, string::f("pulses half a step long, in the menu: BEAT is high for half of each beat (%ld of 24,000 samples)", highFor));
	}

	// A patch keeps it.
	fresh();
	m->runOn = false;
	m->pulses = 24;
	m->playerNumber = 6;
	m->pulseLength = 1;
	m->swingEases = false;
	m->newTake = true;
	m->carryOn = true;
	{
		json_t* saved = m->dataToJson();
		m->onReset();
		const bool cleared = m->runOn && m->pulses == 1 && m->playerNumber == 0 && m->pulseLength == 0 && m->swingEases && !m->newTake && !m->carryOn;
		m->dataFromJson(saved);
		json_decref(saved);
		check(cleared && !m->runOn && m->pulses == 24 && m->playerNumber == 6 && m->pulseLength == 1 && !m->swingEases && m->newTake && m->carryOn, "a patch keeps RUN and the menu's choices; Initialize puts them back");
	}

	// Every knob and jack at its ends.
	finite = true;
	most = 0.f;
	for (int round = 0; round < 6; round++) {
		fresh();
		for (int p = 0; p < Tid::PARAMS_LEN; p++)
			set(p, (round + p) % 2 ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		set(Tid::RUN_PARAM, 0.f);
		for (int i = 0; i < Tid::INPUTS_LEN; i++)
			plug(i, (round + i) % 3 == 0 ? 10.f : ((round + i) % 3 == 1 ? -10.f : 5.f));
		plug(Tid::RUN_INPUT, 10.f);
		m->pulses = PULSES[round];
		m->pulseLength = round % 3;
		m->carryOn = round % 2;
		m->newTake = round > 2;
		every = round % 3 ? 37 + 400 * round : 0;
		for (long i = 0; i < 96000; i++) {
			if (i % 4000 == 0)
				m->inputs[Tid::RESET_INPUT].setVoltage((i / 4000) % 5 == 0 ? 10.f : 0.f);
			step();
		}
	}
	check(finite && most <= 10.f, string::f("every knob and jack at its ends: every output a number, none over 10 V (%.1f V)", most));

	// leave it as it came
	fresh();
	for (int o = 0; o < Tid::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelTid = createModel<Tid, TidWidget>("Tid");
