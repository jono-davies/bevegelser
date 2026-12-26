// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Eft: a delay whose echoes are a row of four, each made from the one
// before and each a step further on a ladder of pitch, each with a jack for
// its sound, its gate and its note. Told the note that is played, the ladder
// stays in key. The engine is in src/eft/, with no Rack code; this is the
// module around it, its screen and its panel.
#include "plugin.hpp"
#include "eft/Echoes.hpp"
#include "wanian/Wanian.hpp"
#include "drone/Draen.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

// What the STEP knob (-12 to 12) is in each of the four ways of stepping.
float stepOf(int by, float knob, bool free) {
	knob = clamp(knob, -12.f, 12.f);
	if (by == eft::SEMITONES)
		return free ? knob : std::round(knob);
	if (by == eft::HZ)
		return eft::stepHz(knob / 12.f);
	return std::round(knob * 7.f / 12.f);
}

std::string noteText(float volts) {
	const int semis = (int) std::lround(volts * 12.f);
	const int octave = 4 + (int) std::floor((float) semis / 12.f);
	return std::string(draen::noteName(semis)) + std::to_string(octave);
}

std::string timeText(float seconds) { return seconds < 1.f ? string::f("%.0f ms", 1000.f * seconds) : string::f("%.2f s", seconds); }

} // namespace

struct Eft : Module {
	enum ParamId {
		TIME_PARAM, REPEATS_PARAM, STEP_PARAM, LEAN_PARAM, SAG_PARAM, CHIRP_PARAM,
		BY_PARAM, ROOT_PARAM, SCALE_PARAM, RECOVER_PARAM, TONE_PARAM, GAP_PARAM, WALK_PARAM, MIX_PARAM,
		TIED_PARAM, ROUND_PARAM, FLIP_PARAM, WAIT_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		IN_L_INPUT, IN_R_INPUT, VOCT_INPUT, CLOCK_INPUT, MIX_INPUT, RETURN_INPUT,
		TIME_INPUT, REPEATS_INPUT, STEP_INPUT, LEAN_INPUT, SAG_INPUT, CHIRP_INPUT,
		ROUND_INPUT, FLIP_INPUT, WAIT_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		OUT_L_OUTPUT, OUT_R_OUTPUT, SEND_OUTPUT, SUPPLY_OUTPUT,
		ECHO_OUTPUT, GATE_OUTPUT = ECHO_OUTPUT + eft::ECHOES, PITCH_OUTPUT = GATE_OUTPUT + eft::ECHOES,
		OUTPUTS_LEN = PITCH_OUTPUT + eft::ECHOES
	};
	enum LightId { ROUND_LIGHT, FLIP_LIGHT, WAIT_LIGHT, LIGHTS_LEN };

	struct TimeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Eft* m = dynamic_cast<Eft*>(module);
			if (m && m->inputs[CLOCK_INPUT].isConnected())
				return std::string(eft::ratioName(eft::ratioAt(getValue()))) + (eft::RATIOS[eft::ratioAt(getValue())] == 1.f ? " beat" : " of a beat");
			return timeText(eft::timeSeconds(getValue()));
		}
	};
	struct StepQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Eft* m = dynamic_cast<Eft*>(module);
			const int by = m ? clamp((int) std::lround(m->params[BY_PARAM].getValue()), 0, eft::NUM_BY - 1) : eft::SEMITONES;
			const float step = stepOf(by, getValue(), m && m->free.load());
			if (by == eft::HZ)
				return string::f(std::fabs(step) < 10.f ? "%+.2f Hz" : "%+.0f Hz", step);
			if (by == eft::SEMITONES)
				return string::f(m && m->free.load() ? "%+.2f semitones" : "%+.0f semitones", step);
			return string::f("%+.0f %s", step, by == eft::SCALE ? "notes of the scale" : "notes of the chord");
		}
	};
	struct ScaleQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Eft* m = dynamic_cast<Eft*>(module);
			const int by = m ? clamp((int) std::lround(m->params[BY_PARAM].getValue()), 0, eft::NUM_BY - 1) : eft::SCALE;
			if (by == eft::CHORD)
				return eft::chordName(clamp((int) (getValue() * eft::numChords()), 0, eft::numChords() - 1));
			if (by == eft::SCALE)
				return eft::scaleName(clamp((int) (getValue() * eft::NUM_SCALES), 0, eft::NUM_SCALES - 1));
			return "not used: STEPS BY is neither SCALE nor CHORD";
		}
	};
	struct GapQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return timeText(eft::waitSeconds(getValue())); }
	};
	struct RecoverQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return timeText(wanian::recoverSeconds(getValue())); }
	};
	struct LeanQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (std::fabs(v) < 0.005f)
				return "every gap the same";
			return string::f("each gap %.2f of the one before, when FREE", std::pow(2.f, -v));
		}
	};
	struct ChirpQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (std::fabs(v) <= 0.02f)
				return "none";
			return string::f(v > 0.f ? "%.0f%%, falling: the highs first" : "%.0f%%, rising: the lows first", 100.f * (std::fabs(v) - 0.02f) / 0.98f);
		}
	};
	struct ToneQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (std::fabs(v) <= 0.02f)
				return "as it is";
			return string::f(v < 0.f ? "%.0f%% darker each echo" : "%.0f%% thinner each echo", 100.f * (std::fabs(v) - 0.02f) / 0.98f);
		}
	};
	struct WalkQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (std::fabs(v) < 0.005f)
				return "all in the middle";
			return string::f(v > 0.f ? "%.0f%%, across from left to right" : "%.0f%%, from side to side", 100.f * std::fabs(v));
		}
	};

	eft::Echoes echoes;
	eft::Controls controls;
	eft::Input in;
	eft::Output out;

	// from the menu, kept with the patch
	std::atomic<int> past{eft::PAST_ON};
	std::atomic<int> window{1};
	std::atomic<bool> free{false};  // STEP moves between semitones
	std::atomic<bool> lifts{false}; // a cable in an ECHO jack takes that echo out of OUT

	bool roundGate = false, flipGate = false, waitGate = false;
	int clockGate = -1; // as last seen: -1 before it has been
	int lightDivider = 0;
	int ratioShown = -1; // which ratio of the beat TIME is, or -1 with no clock

	Eft() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<TimeQuantity>(TIME_PARAM, 0.f, 1.f, 0.5532f, "Time: the gap before the first echo");
		configParam(REPEATS_PARAM, 0.f, eft::REPEATS_MOST, 0.7f, "Repeats: each echo beside the one before", "%", 0.f, 100.f);
		configParam<StepQuantity>(STEP_PARAM, -12.f, 12.f, 7.f, "Step: how far each echo is from the one before");
		configParam<LeanQuantity>(LEAN_PARAM, -1.f, 1.f, 0.f, "Lean: to the right the echoes close up, to the left they spread out");
		configParam(SAG_PARAM, 0.f, 1.f, 0.f, "Sag: how much the loudness of the mix draws the supply. As it empties each echo goes flat, dull and quiet", "%", 0.f, 100.f);
		configParam<ChirpQuantity>(CHIRP_PARAM, -1.f, 1.f, 0.f, "Chirp: each echo smeared");
		configSwitch(BY_PARAM, 0.f, 3.f, 0.f, "Steps by", {"Semitones", "Notes of a scale", "Notes of a chord", "Hz"});
		configSwitch(ROOT_PARAM, 0.f, 11.f, 0.f, "Root", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"});
		configParam<ScaleQuantity>(SCALE_PARAM, 0.f, 1.f, 0.22f, "Scale, or chord");
		configParam<RecoverQuantity>(RECOVER_PARAM, 0.f, 1.f, 0.5f, "Recover: how long the supply takes to fill again");
		configParam<ToneQuantity>(TONE_PARAM, -1.f, 1.f, 0.f, "Tone");
		configParam<GapQuantity>(GAP_PARAM, 0.f, 1.f, 0.4363f, "Gap: how long a quiet has to be before WAIT lets the echoes go");
		configParam<WalkQuantity>(WALK_PARAM, -1.f, 1.f, 0.f, "Walk: where the echoes sit at OUT");
		configParam(MIX_PARAM, 0.f, 1.f, 0.5f, "Mix: from the sound alone, through both whole at the middle, to the echoes alone", "%", 0.f, 100.f);
		configSwitch(TIED_PARAM, 0.f, 1.f, 0.f, "Lean", {"Free: each gap a set share of the one before", "Tied: the gaps follow the pitch, so an echo an octave up comes in half the time"});
		configSwitch(ROUND_PARAM, 0.f, 1.f, 1.f, "Round: the fourth echo goes back in at the first", {"Off: four echoes and no more", "On"});
		configSwitch(FLIP_PARAM, 0.f, 1.f, 0.f, "Flip: each echo is the one before, backwards", {"Off", "On"});
		configSwitch(WAIT_PARAM, 0.f, 1.f, 0.f, "Wait: the echoes are held while sound comes in, and let go when it stops", {"Off", "On"});
		paramQuantities[BY_PARAM]->snapEnabled = true;
		paramQuantities[ROOT_PARAM]->snapEnabled = true;
		configInput(IN_L_INPUT, "Left");
		configInput(IN_R_INPUT, "Right (takes the left when it has no cable)");
		configInput(VOCT_INPUT, "V/oct: the note being played, for steps of a scale or a chord. With no cable the sound is taken to be the root");
		configInput(CLOCK_INPUT, "Clock: with a cable here TIME is a share of the beat, and WAIT lets go on a beat");
		configInput(MIX_INPUT, "Mix: what the supply listens to. With no cable it listens to this module's own sound");
		configInput(RETURN_INPUT, "Return: what comes back from SEND, on its way round to the first echo");
		configInput(TIME_INPUT, "Time, 1 V/oct: a volt up halves it. With a clock, 0 to 10 V across the knob, added to it");
		configInput(REPEATS_INPUT, "Repeats CV: 0 to 10 V across the knob, added to it");
		configInput(STEP_INPUT, "Step CV: 10 V across the knob, added to it");
		configInput(LEAN_INPUT, "Lean CV: 10 V across the knob, added to it");
		configInput(SAG_INPUT, "Sag CV: 0 to 10 V across the knob, added to it");
		configInput(CHIRP_INPUT, "Chirp CV: 10 V across the knob, added to it");
		configInput(ROUND_INPUT, "Round gate: while high, the other way round from the button");
		configInput(FLIP_INPUT, "Flip gate: while high, the other way round from the button");
		configInput(WAIT_INPUT, "Wait gate: while high the echoes are held, whatever is coming in");
		configOutput(OUT_L_OUTPUT, "The sound and the echoes, left");
		configOutput(OUT_R_OUTPUT, "The sound and the echoes, right");
		configOutput(SEND_OUTPUT, "Send: the fourth echo, on its way round");
		configOutput(SUPPLY_OUTPUT, "The supply, 10 V full to 0 V empty");
		for (int k = 0; k < eft::ECHOES; k++) {
			configOutput(ECHO_OUTPUT + k, string::f("Echo %d alone", k + 1));
			configOutput(GATE_OUTPUT + k, string::f("Gate: echo %d is sounding", k + 1));
			configOutput(PITCH_OUTPUT + k, string::f("Echo %d's note, 1 V/oct, held until its next", k + 1));
		}
		configBypass(IN_L_INPUT, OUT_L_OUTPUT);
		configBypass(IN_R_INPUT, OUT_R_OUTPUT);
		// the switches and the three buttons are not thrown about by Randomize
		for (int p = TIED_PARAM; p <= WAIT_PARAM; p++)
			paramQuantities[p]->randomizeEnabled = false;
		paramQuantities[BY_PARAM]->randomizeEnabled = false;
	}

	void onReset() override {
		past.store(eft::PAST_ON);
		window.store(1);
		free.store(false);
		lifts.store(false);
		clockGate = -1;
		echoes.reset();
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "past", json_integer(past.load()));
		json_object_set_new(root, "window", json_integer(window.load()));
		json_object_set_new(root, "free", json_boolean(free.load()));
		json_object_set_new(root, "lifts", json_boolean(lifts.load()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		if (json_t* j = json_object_get(root, "past"))
			past.store(clamp((int) json_integer_value(j), 0, eft::NUM_PAST - 1));
		if (json_t* j = json_object_get(root, "window"))
			window.store(clamp((int) json_integer_value(j), 0, eft::NUM_WINDOWS - 1));
		if (json_t* j = json_object_get(root, "free"))
			free.store(json_boolean_value(j));
		if (json_t* j = json_object_get(root, "lifts"))
			lifts.store(json_boolean_value(j));
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override { echoes.setRate(e.sampleRate); }

	void process(const ProcessArgs& args) override {
		if (!echoes.ready || echoes.rate != args.sampleRate)
			echoes.setRate(args.sampleRate); // where the engine has not said the rate changed

		eft::Controls& c = controls;
		// the ladder
		const int by = clamp((int) std::lround(params[BY_PARAM].getValue()), 0, eft::NUM_BY - 1);
		c.key.by = by;
		c.key.root = clamp((int) std::lround(params[ROOT_PARAM].getValue()), 0, 11);
		const float which = params[SCALE_PARAM].getValue();
		c.key.scale = clamp((int) (which * eft::NUM_SCALES), 0, eft::NUM_SCALES - 1);
		c.key.chord = clamp((int) (which * eft::numChords()), 0, eft::numChords() - 1);
		c.key.step = stepOf(by, params[STEP_PARAM].getValue() + 2.4f * inputs[STEP_INPUT].getVoltage(), free.load(std::memory_order_relaxed));
		c.key.past = past.load(std::memory_order_relaxed);

		// the clock, and TIME
		const bool clocked = inputs[CLOCK_INPUT].isConnected();
		const bool clockHigh = clocked && high(clockGate > 0, inputs[CLOCK_INPUT].getVoltage());
		in.beat = clockGate == 0 && clockHigh; // a jack found high when first seen is not a pulse
		clockGate = clocked ? (int) clockHigh : -1;
		c.clocked = clocked;
		const float timeCv = inputs[TIME_INPUT].getVoltage();
		if (clocked) {
			const float knob = clamp(params[TIME_PARAM].getValue() + timeCv / 10.f, 0.f, 1.f);
			const float beat = echoes.beatSeconds();
			ratioShown = eft::ratioAt(knob);
			c.time = beat > 0.f ? beat * eft::RATIOS[ratioShown] : eft::timeSeconds(knob);
		}
		else {
			ratioShown = -1;
			c.time = eft::timeSeconds(params[TIME_PARAM].getValue()) * std::pow(2.f, -clamp(timeCv, -10.f, 10.f));
		}

		c.repeats = clamp(params[REPEATS_PARAM].getValue() + eft::REPEATS_MOST * inputs[REPEATS_INPUT].getVoltage() / 10.f, 0.f, eft::REPEATS_MOST);
		c.lean = clamp(params[LEAN_PARAM].getValue() + inputs[LEAN_INPUT].getVoltage() / 5.f, -1.f, 1.f);
		c.tied = params[TIED_PARAM].getValue() > 0.5f;
		c.sag = clamp(params[SAG_PARAM].getValue() + inputs[SAG_INPUT].getVoltage() / 10.f, 0.f, 1.f);
		c.recover = params[RECOVER_PARAM].getValue();
		c.chirp = clamp(params[CHIRP_PARAM].getValue() + inputs[CHIRP_INPUT].getVoltage() / 5.f, -1.f, 1.f);
		c.tone = params[TONE_PARAM].getValue();
		c.gap = eft::waitSeconds(params[GAP_PARAM].getValue());
		c.walk = params[WALK_PARAM].getValue();
		c.mix = params[MIX_PARAM].getValue();
		c.window = window.load(std::memory_order_relaxed);

		roundGate = high(roundGate, inputs[ROUND_INPUT].getVoltage());
		flipGate = high(flipGate, inputs[FLIP_INPUT].getVoltage());
		waitGate = high(waitGate, inputs[WAIT_INPUT].getVoltage());
		c.round = (params[ROUND_PARAM].getValue() > 0.5f) != roundGate;
		c.flip = (params[FLIP_PARAM].getValue() > 0.5f) != flipGate;
		c.wait = params[WAIT_PARAM].getValue() > 0.5f;
		c.holdPatched = inputs[WAIT_INPUT].isConnected();
		in.hold = c.holdPatched && waitGate;

		c.listening = inputs[MIX_INPUT].isConnected();
		c.returned = inputs[RETURN_INPUT].isConnected();
		const bool lift = lifts.load(std::memory_order_relaxed);
		for (int k = 0; k < eft::ECHOES; k++)
			c.lift[k] = lift && outputs[ECHO_OUTPUT + k].isConnected();

		in.left = inputs[IN_L_INPUT].getVoltageSum();
		in.right = inputs[IN_R_INPUT].isConnected() ? inputs[IN_R_INPUT].getVoltageSum() : in.left;
		// with nothing at V/OCT the sound is taken to be the root
		in.voct = inputs[VOCT_INPUT].isConnected() ? inputs[VOCT_INPUT].getVoltage() : (float) c.key.root / 12.f;
		in.mixLeft = in.mixRight = inputs[MIX_INPUT].getVoltageSum();
		in.back = inputs[RETURN_INPUT].getVoltageSum();

		echoes.process(c, in, out);

		outputs[OUT_L_OUTPUT].setVoltage(out.left);
		outputs[OUT_R_OUTPUT].setVoltage(out.right);
		outputs[SEND_OUTPUT].setVoltage(out.send);
		outputs[SUPPLY_OUTPUT].setVoltage(10.f * out.supply);
		for (int k = 0; k < eft::ECHOES; k++) {
			outputs[ECHO_OUTPUT + k].setVoltage(out.echo[k]);
			outputs[GATE_OUTPUT + k].setVoltage(out.gate[k] ? 10.f : 0.f);
			outputs[PITCH_OUTPUT + k].setVoltage(out.pitch[k]);
		}

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[ROUND_LIGHT].setBrightness(c.round ? 1.f : 0.f);
			lights[FLIP_LIGHT].setBrightness(c.flip ? 1.f : 0.f);
			// WAIT's light is on while it is set, and blinks while the echoes are held
			const bool blink = std::fmod(args.frame * args.sampleTime, 0.25) < 0.125;
			lights[WAIT_LIGHT].setBrightness(out.waiting ? (blink ? 1.f : 0.25f) : (c.wait ? 1.f : 0.f));
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TEBoneLight : TBase {
	TEBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};

// Where things sit, in pixels (the panel is 600 by 380, 40 HP). The screen
// under the title; ten columns: the six large knobs with a jack under each
// and the thing that goes with each below that, and the small knobs between
// and after them; the six inputs; and on the plate the four outputs for the
// whole, and for each echo a column of its sound, its gate and its note.
inline float col(float i) { return 36.f + 58.7f * i; }
inline float echoX(int k) { return 449.f + 38.f * k; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 572.f, SCREEN_H = 66.f;
const float Y_A = 140.f, Y_CV = 176.f, Y_B = 229.f, Y_C = 281.f, ROW = 340.f;
const float ECHO_Y = 272.f, GATE_Y = 306.f, PITCH_Y = 340.f;
const float LOGO_X = 535.f, LOGO_Y = 207.f;
enum { C_STEP, C_ROOT, C_REPEATS, C_TIME, C_LEAN, C_SAG, C_CHIRP, C_GAP, C_WALK, C_MIX };

struct EftScreen : TransparentWidget {
	Eft* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		// what there is to show: as the module has it, or as a new one would
		eft::Key key;
		float gaps[eft::ECHOES] = {0.375f, 0.375f, 0.375f, 0.375f}, level[eft::ECHOES] = {};
		bool sounding[eft::ECHOES] = {};
		float note = 0.f, supply = 1.f, behind = 0.f, repeats = 0.7f;
		bool waiting = false, round = true, flip = false, noted = false;
		int ratio = -1;
		if (module) {
			key = module->controls.key;
			for (int k = 0; k < eft::ECHOES; k++) {
				gaps[k] = std::max(0.001f, module->echoes.gapSeconds(k));
				level[k] = module->echoes.levelOf(k);
				sounding[k] = module->out.gate[k];
			}
			note = module->echoes.note;
			supply = module->out.supply;
			behind = module->echoes.behindSeconds();
			waiting = module->out.waiting;
			repeats = module->controls.repeats;
			round = module->controls.round;
			flip = module->controls.flip;
			ratio = module->ratioShown;
			noted = module->inputs[Eft::VOCT_INPUT].isConnected();
			if (!noted)
				note = (float) key.root / 12.f;
		}
		// where each echo is on the ladder: in semitones from the sound, or in Hz
		eft::Ladder ladder;
		ladder.set(key);
		float notes[eft::ECHOES], far[eft::ECHOES], low = 0.f, high = 0.f;
		float at = note;
		for (int k = 0; k < eft::ECHOES; k++) {
			at = ladder.next(at, note, key);
			notes[k] = at;
			far[k] = key.by == eft::HZ ? key.step * (float) (k + 1) : (at - note) * 12.f;
			low = std::min(low, far[k]);
			high = std::max(high, far[k]);
		}
		// the staff is as tall as the ladder is: at least an octave (or 50 Hz), about its middle
		const float least = key.by == eft::HZ ? 50.f : 12.f;
		if (high - low < least) {
			const float centre = 0.5f * (high + low);
			low = centre - 0.5f * least;
			high = centre + 0.5f * least;
		}

		// the staff: time from left to right, pitch up and down
		const float left = 30.f, right = w - 14.f, top = 22.f, bottom = h - 10.f;
		auto height = [&](float f) { return bottom - 5.f - (bottom - top - 10.f) * (f - low) / (high - low); };
		const float mid = height(0.f);
		float whole = 0.f;
		for (int k = 0; k < eft::ECHOES; k++)
			whole += gaps[k];
		nvgBeginPath(vg);
		nvgMoveTo(vg, left - 16.f, mid);
		nvgLineTo(vg, right, mid);
		nvgStrokeColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 0x50));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		// the sound
		nvgBeginPath(vg);
		nvgRect(vg, left - 16.f, mid - 4.f, 3.f, 8.f);
		nvgFillColor(vg, bone);
		nvgFill(vg);

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		const bool text = font && font->handle >= 0;
		if (text) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 7.f);
			nvgTextLetterSpacing(vg, 0.8f);
		}
		float t = 0.f, lastX = left - 16.f, lastY = mid;
		for (int k = 0; k < eft::ECHOES; k++) {
			t += gaps[k];
			const float x = left + (right - left - 24.f) * t / whole;
			const float y = height(far[k]);
			// the way from the one before
			nvgBeginPath(vg);
			nvgMoveTo(vg, lastX + 3.f, lastY);
			nvgLineTo(vg, x, y);
			nvgStrokeColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 0x70));
			nvgStroke(vg);
			// the echo: as bright as REPEATS leaves it, lit while it sounds
			const float share = clamp(std::pow(std::min(repeats, 1.f), (float) (k + 1)), 0.f, 1.f);
			const float lit = clamp(level[k] / 5.f, 0.f, 1.f);
			nvgBeginPath(vg);
			nvgRect(vg, x, y - 4.f, 3.f, 8.f);
			nvgFillColor(vg, sounding[k] ? nvgRGB(0xf2, 0xee, 0xe2) : nvgRGBA(0xd8, 0xd3, 0xc6, (unsigned char) (60.f + 150.f * share)));
			nvgFill(vg);
			if (lit > 0.01f) {
				nvgBeginPath(vg);
				nvgRect(vg, x + 4.f, y - 4.f * lit, 1.5f, 8.f * lit);
				nvgFillColor(vg, blood);
				nvgFill(vg);
			}
			if (text) {
				std::string name;
				if (key.by == eft::SCALE || key.by == eft::CHORD)
					name = noteText(notes[k]);
				else if (key.by == eft::HZ)
					name = string::f(std::fabs(far[k]) < 10.f ? "%+.1f" : "%+.0f", far[k]);
				else
					name = string::f(std::fabs(far[k] - std::round(far[k])) < 0.005f ? "%+.0f" : "%+.2f", far[k]);
				nvgFillColor(vg, key.by == eft::SCALE || key.by == eft::CHORD ? bone : ash);
				nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
				nvgText(vg, x + 8.f, y, name.c_str(), NULL);
			}
			lastX = x;
			lastY = y;
		}
		// round again
		if (round && text) {
			nvgFillColor(vg, ash);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgText(vg, w - 6.f, mid, "\xe2\x86\xbb", NULL);
		}

		// the supply, under the staff: red as it empties
		const float full = w - 16.f;
		nvgBeginPath(vg);
		nvgRect(vg, 8.f, h - 6.f, full, 1.5f);
		nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 0x40));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRect(vg, 8.f, h - 6.f, full * clamp(supply, 0.f, 1.f), 1.5f);
		nvgFillColor(vg, supply < 0.999f ? blood : ash);
		nvgFill(vg);

		// the line of words: what a step is and the first gap; in red what is not as it is at rest
		if (text) {
			nvgFontSize(vg, 7.5f);
			nvgTextLetterSpacing(vg, 1.2f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			std::string what;
			if (key.by == eft::SCALE)
				what = std::string(draen::noteName(key.root)) + " " + string::uppercase(eft::scaleName(key.scale));
			else if (key.by == eft::CHORD)
				what = std::string(draen::noteName(key.root)) + " " + string::uppercase(eft::chordName(key.chord));
			else if (key.by == eft::HZ)
				what = string::f(std::fabs(key.step) < 10.f ? "%+.2f HZ" : "%+.0f HZ", key.step);
			else
				what = string::f(std::fabs(key.step - std::round(key.step)) < 0.005f ? "%+.0f SEMITONES" : "%+.2f SEMITONES", key.step);
			if ((key.by == eft::SCALE || key.by == eft::CHORD))
				what += string::f("  %+.0f", key.step);
			nvgFillColor(vg, bone);
			float after = nvgText(vg, 8.f, 13.5f, what.c_str(), NULL);
			nvgFillColor(vg, ratio >= 0 ? blood : ash);
			const std::string time = ratio >= 0 ? std::string(eft::ratioName(ratio)) + (ratio == 5 ? " BEAT" : " OF A BEAT") : string::uppercase(timeText(gaps[0]));
			after = nvgText(vg, after + 12.f, 13.5f, time.c_str(), NULL);
			nvgFillColor(vg, blood);
			if (flip)
				after = nvgText(vg, after + 12.f, 13.5f, "BACKWARDS", NULL);
			if (key.past != eft::PAST_ON)
				after = nvgText(vg, after + 12.f, 13.5f, key.past == eft::PAST_STOP ? "STOPS AT 2 OCT" : "BACK AN OCTAVE AT 2", NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			if (waiting)
				nvgText(vg, w - 8.f, 13.5f, behind >= 0.05f ? string::f("WAITING  %.1f S KEPT", behind).c_str() : "WAITING", NULL);
			else if (behind >= 0.05f)
				nvgText(vg, w - 8.f, 13.5f, string::f("%.1f S BEHIND", behind).c_str(), NULL);
			else if (supply < 0.995f)
				nvgText(vg, w - 8.f, 13.5f, string::f("SUPPLY %.0f%%", 100.f * supply).c_str(), NULL);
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

struct EftLabels : TransparentWidget {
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
				const float x = LOGO_X - w / 2.f, y = LOGO_Y - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "EFT", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "ECHO LADDER", NULL);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const tops[10] = {"STEP", "ROOT", "REPEATS", "TIME", "LEAN", "SAG", "CHIRP", "GAP", "WALK", "MIX"};
		for (int i = 0; i < 10; i++)
			nvgText(vg, col(i) + 0.75f, Y_A - 21.f, tops[i], NULL);
		static const char* const unders[8] = {"STEPS BY", "SCALE", "ROUND", "FLIP", "", "RECOVER", "TONE", "WAIT"};
		for (int i = 0; i < 8; i++)
			nvgText(vg, col(i) + 0.75f, Y_B - 18.f, unders[i], NULL);
		static const char* const ins[6] = {"IN L", "IN R", "V/OCT", "CLOCK", "MIX IN", "RETURN"};
		for (int i = 0; i < 6; i++)
			nvgText(vg, col(i) + 0.75f, Y_C - 17.f, ins[i], NULL);
		// what TIME's jack is, and the switch's ends
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, col(C_TIME) + 0.5f, Y_CV + 20.f, "V/OCT", NULL);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, col(C_LEAN) + 2.f, Y_B - 5.f, "TIED", NULL);
		nvgText(vg, col(C_LEAN) + 2.f, Y_B + 5.5f, "FREE", NULL);

		// The outputs, on the bone plate: the whole, and a column for each echo.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgText(vg, col(0) + 0.6f, ROW - 17.5f, "OUT L", NULL);
		nvgText(vg, col(1) + 0.6f, ROW - 17.5f, "OUT R", NULL);
		nvgText(vg, col(4) + 0.6f, ROW - 17.5f, "SUPPLY", NULL);
		nvgText(vg, col(5) + 0.6f, ROW - 17.5f, "SEND", NULL);
		static const char* const numbers[4] = {"1", "2", "3", "4"};
		for (int k = 0; k < eft::ECHOES; k++)
			nvgText(vg, echoX(k) + 0.6f, ECHO_Y - 15.5f, numbers[k], NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		nvgText(vg, echoX(0) - 15.f, ECHO_Y, "ECHO", NULL);
		nvgText(vg, echoX(0) - 15.f, GATE_Y, "GATE", NULL);
		nvgText(vg, echoX(0) - 15.f, PITCH_Y, "PITCH", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct EftWidget : ModuleWidget {
	EftWidget(Eft* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Eft.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		EftLabels* labels = new EftLabels;
		labels->box.size = box.size;
		addChild(labels);

		EftScreen* screen = new EftScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		// the six large knobs, a jack under each
		static const int bigCol[6] = {C_STEP, C_REPEATS, C_TIME, C_LEAN, C_SAG, C_CHIRP};
		static const int bigKnob[6] = {Eft::STEP_PARAM, Eft::REPEATS_PARAM, Eft::TIME_PARAM, Eft::LEAN_PARAM, Eft::SAG_PARAM, Eft::CHIRP_PARAM};
		static const int bigJack[6] = {Eft::STEP_INPUT, Eft::REPEATS_INPUT, Eft::TIME_INPUT, Eft::LEAN_INPUT, Eft::SAG_INPUT, Eft::CHIRP_INPUT};
		for (int i = 0; i < 6; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(bigCol[i]), Y_A), module, bigKnob[i]));
			addInput(createInputCentered<PJ301MPort>(Vec(col(bigCol[i]), Y_CV), module, bigJack[i]));
		}
		// the small knobs in the top row
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_ROOT), Y_A), module, Eft::ROOT_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_GAP), Y_A), module, Eft::GAP_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_WALK), Y_A), module, Eft::WALK_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_MIX), Y_A), module, Eft::MIX_PARAM));
		// and what goes with each column, below
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_STEP), Y_B), module, Eft::BY_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_ROOT), Y_B), module, Eft::SCALE_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TEBoneLight<>>>>(Vec(col(C_REPEATS) - 15.f, Y_B), module, Eft::ROUND_PARAM, Eft::ROUND_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_REPEATS) + 13.f, Y_B), module, Eft::ROUND_INPUT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TEBoneLight<>>>>(Vec(col(C_TIME) - 15.f, Y_B), module, Eft::FLIP_PARAM, Eft::FLIP_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_TIME) + 13.f, Y_B), module, Eft::FLIP_INPUT));
		addParam(createParamCentered<CKSS>(Vec(col(C_LEAN) - 10.f, Y_B), module, Eft::TIED_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_SAG), Y_B), module, Eft::RECOVER_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_CHIRP), Y_B), module, Eft::TONE_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TEBoneLight<>>>>(Vec(col(C_GAP) - 15.f, Y_B), module, Eft::WAIT_PARAM, Eft::WAIT_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_GAP) + 13.f, Y_B), module, Eft::WAIT_INPUT));

		for (int i = 0; i < 6; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(col(i), Y_C), module, Eft::IN_L_INPUT + i));

		addOutput(createOutputCentered<PJ301MPort>(Vec(col(0), ROW), module, Eft::OUT_L_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(1), ROW), module, Eft::OUT_R_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(4), ROW), module, Eft::SUPPLY_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(5), ROW), module, Eft::SEND_OUTPUT));
		for (int k = 0; k < eft::ECHOES; k++) {
			addOutput(createOutputCentered<PJ301MPort>(Vec(echoX(k), ECHO_Y), module, Eft::ECHO_OUTPUT + k));
			addOutput(createOutputCentered<PJ301MPort>(Vec(echoX(k), GATE_Y), module, Eft::GATE_OUTPUT + k));
			addOutput(createOutputCentered<PJ301MPort>(Vec(echoX(k), PITCH_Y), module, Eft::PITCH_OUTPUT + k));
		}
	}

	void appendContextMenu(Menu* menu) override {
		Eft* m = dynamic_cast<Eft*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Past two octaves, an echo", {"Goes on", "Stops there", "Comes back an octave"},
			[=]() { return (size_t) m->past.load(); },
			[=](size_t i) { m->past.store((int) i); }));
		menu->addChild(createBoolMenuItem("STEP moves between semitones", "",
			[=]() { return m->free.load(); },
			[=](bool on) { m->free.store(on); }));
		menu->addChild(createIndexSubmenuItem("Window: how long the heads read before they cross", {"Short (20 ms): quick, more flutter", "Middling (40 ms)", "Long (80 ms): smoother, more smear"},
			[=]() { return (size_t) m->window.load(); },
			[=](size_t i) { m->window.store((int) i); }));
		menu->addChild(createBoolMenuItem("A cable in an ECHO jack takes that echo out of OUT", "",
			[=]() { return m->lifts.load(); },
			[=](bool on) { m->lifts.store(on); }));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Eft* m = dynamic_cast<Eft*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Eft* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to eft-selftest.log in the Rack user folder.
void EftWidget::selfTest(Eft* m) {
	FILE* log = std::fopen(asset::user("eft-selftest.log").c_str(), "w");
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
	float hz = 0.f, size = 5.f; // a tone at IN L while hz is over 0
	double turns = 0.0;
	long clockEvery = 0, clockAt = 0; // a pulse at CLOCK every so many samples
	std::vector<float> rec[Eft::OUTPUTS_LEN];
	bool keep = false;
	auto step = [&]() {
		if (m->inputs[Eft::IN_L_INPUT].channels > 0 && hz >= 0.f) {
			m->inputs[Eft::IN_L_INPUT].setVoltage(hz > 0.f ? size * (float) std::sin(2.0 * M_PI * turns) : 0.f);
			turns += hz / RATE;
		}
		if (clockEvery > 0)
			m->inputs[Eft::CLOCK_INPUT].setVoltage(clockAt++ % clockEvery < 48 ? 10.f : 0.f);
		m->process(args);
		args.frame++;
		for (int o = 0; o < Eft::OUTPUTS_LEN; o++) {
			finite = finite && std::isfinite(volts(o));
			if (keep)
				rec[o].push_back(volts(o));
		}
	};
	auto run = [&](long n) {
		for (long i = 0; i < n; i++)
			step();
	};
	auto fresh = [&]() {
		// everything as it comes, nothing patched but IN L and the outputs, and no sound in the lines
		for (int p = 0; p < Eft::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Eft::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Eft::OUTPUTS_LEN; o++) {
			m->outputs[o].channels = 1;
			rec[o].clear();
		}
		m->onReset();
		plug(Eft::IN_L_INPUT, 0.f);
		hz = 0.f;
		size = 5.f;
		turns = 0.0;
		clockEvery = clockAt = 0;
		keep = true;
		run(4);
		for (int o = 0; o < Eft::OUTPUTS_LEN; o++)
			rec[o].clear();
	};
	auto settle = [&]() {
		// let the gaps slide to where the knobs now have them, and begin the record again
		run(at(1.5));
		for (int o = 0; o < Eft::OUTPUTS_LEN; o++)
			rec[o].clear();
	};
	auto tone = [&](double seconds, float f) {
		hz = f;
		run(at(seconds));
		hz = 0.f;
	};
	auto peak = [&](int output, double from, double to) {
		float p = 0.f;
		for (long i = at(from); i < at(to) && i < (long) rec[output].size(); i++)
			p = std::max(p, std::fabs(rec[output][(size_t) i]));
		return p;
	};
	auto onset = [&](int output, float over, double from = 0.0) {
		for (long i = at(from); i < (long) rec[output].size(); i++)
			if (std::fabs(rec[output][(size_t) i]) > over)
				return (double) i / RATE;
		return -1.0;
	};
	auto was = [&](int output, double when) { return rec[output][(size_t) std::min((long) rec[output].size() - 1, at(when))]; };
	auto amount = [&](int output, double from, double to, double f) {
		double re = 0, im = 0, sum = 0;
		const long a = at(from), n = at(to) - a;
		for (long i = 0; i < n; i++) {
			const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * (i + 0.5) / n), ang = 2.0 * M_PI * f * i / RATE;
			re += w * rec[output][(size_t) (a + i)] * std::cos(ang);
			im += w * rec[output][(size_t) (a + i)] * std::sin(ang);
			sum += w;
		}
		return 2.0 * std::sqrt(re * re + im * im) / sum;
	};
	const int E = Eft::ECHO_OUTPUT, G = Eft::GATE_OUTPUT, P = Eft::PITCH_OUTPUT;

	// --- as it comes: rising fifths, 375 ms apart, each at its own jack with its gate and its note
	fresh();
	check(m->paramQuantities[Eft::TIME_PARAM]->getDisplayValueString() == "375 ms", "TIME as it comes reads 375 ms: " + m->paramQuantities[Eft::TIME_PARAM]->getDisplayValueString());
	check(m->paramQuantities[Eft::STEP_PARAM]->getDisplayValueString() == "+7 semitones", "STEP as it comes reads +7 semitones: " + m->paramQuantities[Eft::STEP_PARAM]->getDisplayValueString());
	check(m->paramQuantities[Eft::GAP_PARAM]->getDisplayValueString() == "250 ms", "GAP as it comes reads 250 ms: " + m->paramQuantities[Eft::GAP_PARAM]->getDisplayValueString());
	check(m->paramQuantities[Eft::RECOVER_PARAM]->getDisplayValueString() == "2.00 s", "RECOVER as it comes reads 2.00 s: " + m->paramQuantities[Eft::RECOVER_PARAM]->getDisplayValueString());
	tone(0.1, 261.6256f);
	run(at(1.9));
	check(peak(Eft::OUT_L_OUTPUT, 0.0, 0.1) > 4.9f && peak(Eft::OUT_R_OUTPUT, 0.0, 0.1) > 4.9f, string::f("the sound is at OUT, both sides, as it comes in (%.2f V and %.2f V; IN R takes IN L)", peak(Eft::OUT_L_OUTPUT, 0.0, 0.1), peak(Eft::OUT_R_OUTPUT, 0.0, 0.1)));
	for (int k = 0; k < eft::ECHOES; k++) {
		const double due = 0.375 * (k + 1), came = onset(E + k, 0.2f);
		// a shifted echo is read by heads that sweep a window, so it can begin up to half a window early at each step
		check(came > due - 0.02 * (k + 1) - 0.005 && came < due + 0.01, string::f("ECHO %d began at %.3f s (due at %.3f s)", k + 1, came, due));
		const double want = 261.6256 * std::pow(2.0, 7.0 * (k + 1) / 12.0);
		const double there = amount(E + k, due + 0.01, due + 0.09, want), level = 5.0 * std::pow(0.7, k + 1);
		check(there > 0.5 * level && there < 1.3 * level, string::f("ECHO %d is a tone at %.0f Hz, %.2f V of it (REPEATS 70%% makes it %.2f V)", k + 1, want, there, level));
		check(was(G + k, due + 0.05) > 5.f && was(G + k, due - 0.05) < 1.f && was(G + k, due + 0.2) < 1.f, string::f("GATE %d is high while it sounds and low before and after", k + 1));
		check(std::fabs(was(P + k, due + 0.05) - 7.f * (k + 1) / 12.f) < 1e-3f, string::f("PITCH %d is %.4f V (C4 with no cable at V/OCT, and %d fifths)", k + 1, was(P + k, due + 0.05), k + 1));
		check(std::fabs(was(P + k, due + 0.3) - 7.f * (k + 1) / 12.f) < 1e-3f, string::f("PITCH %d holds its note after the echo", k + 1));
	}
	check(peak(E, 1.9, 2.0) > 0.2f, string::f("ROUND is on as it comes: the fifth echo is at ECHO 1 (%.2f V)", peak(E, 1.9, 2.0)));
	check(peak(Eft::OUT_L_OUTPUT, 0.38, 0.47) > 2.f, "and the echoes are at OUT too");
	check(std::fabs(was(Eft::SUPPLY_OUTPUT, 1.0) - 10.f) < 1e-3f, "SUPPLY is 10 V with SAG at nothing");
	{
		float apart = 0.f;
		for (size_t i = 0; i < rec[Eft::SEND_OUTPUT].size(); i++)
			apart = std::max(apart, std::fabs(rec[Eft::SEND_OUTPUT][i] - rec[E + 3][i]));
		check(apart == 0.f, "SEND is the fourth echo");
	}
	check(m->lights[Eft::ROUND_LIGHT].getBrightness() > 0.9f && m->lights[Eft::FLIP_LIGHT].getBrightness() < 0.1f && m->lights[Eft::WAIT_LIGHT].getBrightness() < 0.1f, "ROUND's light is on, FLIP's and WAIT's are off");

	// --- a click, no step, ROUND off: where the echoes come is the gap, to the sample
	auto click = [&]() {
		hz = -1.f; // the tone's hand off IN L
		m->inputs[Eft::IN_L_INPUT].setVoltage(5.f);
		step();
		m->inputs[Eft::IN_L_INPUT].setVoltage(0.f);
	};
	auto plain = [&]() {
		fresh();
		set(Eft::STEP_PARAM, 0.f);
		set(Eft::ROUND_PARAM, 0.f);
		set(Eft::REPEATS_PARAM, 1.f);
		run(64);
		for (int o = 0; o < Eft::OUTPUTS_LEN; o++)
			rec[o].clear();
	};
	plain();
	click();
	run(at(1.7));
	const double gap = eft::timeSeconds(0.5532f);
	check(std::fabs(onset(E, 0.5f) - gap) < 2.0 / RATE && std::fabs(onset(E + 3, 0.5f) - 4.0 * gap) < 4.0 / RATE, string::f("a click comes back at %.5f s and, the fourth time, at %.5f s (TIME is %.5f s)", onset(E, 0.5f), onset(E + 3, 0.5f), gap));
	check(peak(E, 0.0, gap - 0.001) == 0.f && peak(E, gap + 0.001, 1.7) == 0.f, "ROUND off: ECHO 1 has the one echo and no more");
	check(m->lights[Eft::ROUND_LIGHT].getBrightness() < 0.1f, "and ROUND's light is off");
	// ROUND's gate turns it the other way
	plain();
	plug(Eft::ROUND_INPUT, 5.f);
	click();
	run(at(2.0));
	check(peak(E, 5.0 * gap - 0.002, 5.0 * gap + 0.002) > 0.5f, "ROUND off and its gate high: it goes round");
	check(m->lights[Eft::ROUND_LIGHT].getBrightness() > 0.9f, "and the light says so");

	// --- TIME: by its jack, 1 V/oct; with a clock, a share of the beat
	plain();
	plug(Eft::TIME_INPUT, 1.f);
	run(at(1.0)); // the gap slides to its new length
	for (int o = 0; o < Eft::OUTPUTS_LEN; o++)
		rec[o].clear();
	click();
	run(at(0.5));
	check(std::fabs(onset(E, 0.5f) - 0.5 * gap) < 0.001, string::f("1 V at TIME's jack halves it: the click came back at %.4f s", onset(E, 0.5f)));
	plain();
	m->inputs[Eft::CLOCK_INPUT].channels = 1;
	clockEvery = 12000; // four beats a second
	run(at(2.0));
	check(std::fabs(m->controls.time - 0.25f) < 1e-4f && m->ratioShown == 5, string::f("with a clock at 4 beats a second TIME is %.4f s, one beat", m->controls.time));
	check(m->paramQuantities[Eft::TIME_PARAM]->getDisplayValueString() == "1 beat", "and the knob reads so: " + m->paramQuantities[Eft::TIME_PARAM]->getDisplayValueString());
	set(Eft::TIME_PARAM, 0.f);
	run(64);
	check(std::fabs(m->controls.time - 0.0625f) < 1e-4f, string::f("turned right down it is a quarter of a beat (%.4f s)", m->controls.time));
	set(Eft::TIME_PARAM, 1.f);
	run(64);
	check(std::fabs(m->controls.time - 1.f) < 1e-3f, string::f("and right up, four beats (%.4f s)", m->controls.time));
	plug(Eft::TIME_INPUT, -5.f);
	run(64);
	check(std::fabs(m->controls.time - 0.25f) < 1e-3f, string::f("with a clock TIME's jack is added to the knob: -5 V from the top is one beat (%.4f s)", m->controls.time));

	// --- STEP: its jack, and the four ways of stepping
	fresh();
	set(Eft::STEP_PARAM, 0.f);
	plug(Eft::STEP_INPUT, 5.f);
	run(64);
	check(std::fabs(m->controls.key.step - 12.f) < 1e-4f, string::f("5 V at STEP's jack from the middle is +12 semitones (%.2f)", m->controls.key.step));
	unplug(Eft::STEP_INPUT);
	set(Eft::STEP_PARAM, 7.4f);
	run(64);
	check(m->controls.key.step == 7.f, "STEP moves in whole semitones");
	m->free.store(true);
	run(64);
	check(std::fabs(m->controls.key.step - 7.4f) < 1e-5f, "and between them when the menu says so");
	m->free.store(false);
	// a scale: C major from C and from D
	fresh();
	set(Eft::BY_PARAM, 1.f);
	check(m->paramQuantities[Eft::SCALE_PARAM]->getDisplayValueString() == "Major" && m->paramQuantities[Eft::STEP_PARAM]->getDisplayValueString() == "+4 notes of the scale", "by SCALE, as it comes: " + m->paramQuantities[Eft::SCALE_PARAM]->getDisplayValueString() + ", " + m->paramQuantities[Eft::STEP_PARAM]->getDisplayValueString());
	set(Eft::STEP_PARAM, 3.4f); // two notes of the scale
	set(Eft::TIME_PARAM, 0.3f);
	plug(Eft::VOCT_INPUT, 0.f);
	settle();
	tone(0.05, 261.6256f);
	run(at(0.1));
	plug(Eft::VOCT_INPUT, 2.f / 12.f);
	tone(0.05, 293.665f);
	run(at(1.0));
	{
		const double g = eft::timeSeconds(0.3f);
		check(std::fabs(was(P, g + 0.03) - 4.f / 12.f) < 1e-3f && std::fabs(was(P + 1, 2 * g + 0.03) - 7.f / 12.f) < 1e-3f, string::f("thirds of C major from C: PITCH 1 is E (%.4f V), PITCH 2 is G (%.4f V)", was(P, g + 0.03), was(P + 1, 2 * g + 0.03)));
		check(std::fabs(was(P, g + 0.18) - 5.f / 12.f) < 1e-3f && std::fabs(was(P + 1, 2 * g + 0.18) - 9.f / 12.f) < 1e-3f, string::f("and from D: PITCH 1 is F (%.4f V), PITCH 2 is A (%.4f V)", was(P, g + 0.18), was(P + 1, 2 * g + 0.18)));
	}
	set(Eft::ROOT_PARAM, 2.f);
	set(Eft::SCALE_PARAM, 0.3f);
	run(64);
	check(m->controls.key.root == 2 && m->controls.key.scale == 2 && m->paramQuantities[Eft::SCALE_PARAM]->getDisplayValueString() == "Minor", "ROOT and SCALE choose the key: D " + m->paramQuantities[Eft::SCALE_PARAM]->getDisplayValueString());
	// a chord
	fresh();
	set(Eft::BY_PARAM, 2.f);
	set(Eft::STEP_PARAM, 1.7f); // one note of the chord
	set(Eft::TIME_PARAM, 0.3f);
	settle();
	check(m->paramQuantities[Eft::SCALE_PARAM]->getDisplayValueString() == "Triad", "by CHORD, as it comes, the chord is the " + m->paramQuantities[Eft::SCALE_PARAM]->getDisplayValueString());
	plug(Eft::VOCT_INPUT, 5.f / 12.f); // an F, which is not in it
	tone(0.05, 349.23f);
	run(at(1.0));
	{
		const double g = eft::timeSeconds(0.3f);
		check(std::fabs(was(P, g + 0.03) - 7.f / 12.f) < 1e-3f && std::fabs(was(P + 1, 2 * g + 0.03) - 1.f) < 1e-3f && std::fabs(was(P + 2, 3 * g + 0.03) - 16.f / 12.f) < 1e-3f, string::f("an F into the triad on C: G, C, E (%.4f, %.4f, %.4f V)", was(P, g + 0.03), was(P + 1, 2 * g + 0.03), was(P + 2, 3 * g + 0.03)));
	}
	// with no cable at V/OCT the sound is taken to be the root
	fresh();
	set(Eft::BY_PARAM, 1.f);
	set(Eft::ROOT_PARAM, 9.f);
	set(Eft::STEP_PARAM, 1.7f);
	set(Eft::TIME_PARAM, 0.3f);
	tone(0.05, 440.f);
	run(at(0.3));
	check(std::fabs(volts(P) - 11.f / 12.f) < 1e-3f, string::f("no cable at V/OCT, ROOT at A: one note up A major is B (PITCH 1 %.4f V)", volts(P)));
	// by Hz
	fresh();
	set(Eft::BY_PARAM, 3.f);
	set(Eft::STEP_PARAM, 12.f);
	set(Eft::TIME_PARAM, 0.3f);
	check(m->paramQuantities[Eft::STEP_PARAM]->getDisplayValueString() == "+500 Hz", "by HZ, STEP right up reads " + m->paramQuantities[Eft::STEP_PARAM]->getDisplayValueString());
	plug(Eft::VOCT_INPUT, 0.4f);
	settle();
	tone(1.0, 1000.f);
	{
		const double up = amount(E, 0.5, 0.9, 1500.0), stay = amount(E, 0.5, 0.9, 1000.0), down = amount(E, 0.5, 0.9, 500.0);
		check(up > 3.f * 0.7f && stay < 0.1 && down < 0.1, string::f("a 1 kHz tone comes back at 1.5 kHz (%.2f V there, %.3f V where it was, %.3f V at 500 Hz)", up, stay, down));
		check(std::fabs(volts(P) - 0.4f) < 1e-4f, "and PITCH passes the note that came in");
	}

	// --- past two octaves
	fresh();
	set(Eft::STEP_PARAM, 12.f);
	set(Eft::TIME_PARAM, 0.3f);
	m->past.store(eft::PAST_STOP);
	tone(0.05, 130.8f);
	run(at(1.0));
	check(std::fabs(volts(P + 2) - 2.f) < 1e-3f && std::fabs(volts(P + 3) - 2.f) < 1e-3f, string::f("octaves, with the menu at 'stops there': PITCH 3 and 4 are both 2 V (%.3f, %.3f)", volts(P + 2), volts(P + 3)));
	m->past.store(eft::PAST_ON);

	// --- FLIP and its gate
	fresh();
	set(Eft::FLIP_PARAM, 1.f);
	run(64);
	check(m->controls.flip && m->lights[Eft::FLIP_LIGHT].getBrightness() > 0.9f, "FLIP on: the light is on");
	plug(Eft::FLIP_INPUT, 5.f);
	run(64);
	check(!m->controls.flip && m->lights[Eft::FLIP_LIGHT].getBrightness() < 0.1f, "and its gate turns it the other way");

	// --- WAIT: nothing while the sound comes in, the echo once it has stopped
	plain();
	set(Eft::TIME_PARAM, 0.3f);
	settle();
	set(Eft::WAIT_PARAM, 1.f);
	run(64);
	for (int o = 0; o < Eft::OUTPUTS_LEN; o++)
		rec[o].clear();
	tone(0.6, 300.f);
	const bool held = m->out.waiting;
	const float lightHeld = m->lights[Eft::WAIT_LIGHT].getBrightness();
	run(at(1.4));
	{
		const double g = eft::timeSeconds(0.3f), came = onset(E, 0.5f, 0.02);
		check(held && peak(E, 0.02, 0.6) == 0.f && lightHeld > 0.2f, "WAIT on: while the tone sounds the echoes are held, and the light is lit");
		check(std::fabs(came - (0.6 + 0.015 + 0.25 + g - 0.01)) < 0.01, string::f("it came back at %.3f s: when the tone stopped (0.6 s), GAP (0.25 s) and TIME (%.3f s)", came, g));
		check(!m->out.waiting && m->echoes.behindSeconds() == 0.f, "and afterwards it is not behind");
	}
	// the gate
	plain();
	plug(Eft::WAIT_INPUT, 5.f);
	tone(0.3, 300.f);
	run(at(0.5));
	check(m->out.waiting && peak(E, 0.02, 0.8) == 0.f, "WAIT off and its gate high: held all the same");
	unplug(Eft::WAIT_INPUT);
	plug(Eft::WAIT_INPUT, 0.f);
	run(at(1.0));
	check(peak(E, 0.8, 1.8) > 4.f, "the gate low again: the echo comes");

	// --- SAG: a loud mix empties the supply, and the echoes go flat
	fresh();
	set(Eft::STEP_PARAM, 0.f);
	set(Eft::SAG_PARAM, 1.f);
	set(Eft::TIME_PARAM, 0.3f);
	plug(Eft::MIX_INPUT, 10.f);
	run(at(1.5));
	check(volts(Eft::SUPPLY_OUTPUT) < 0.05f, string::f("SAG full and 10 V at MIX IN: SUPPLY falls to %.3f V", volts(Eft::SUPPLY_OUTPUT)));
	tone(0.5, 440.f);
	check(std::fabs(volts(P) + 2.f / 12.f) < 2e-3f, string::f("and the first echo is two semitones flat (PITCH 1 %.4f V)", volts(P)));
	{
		const double flat = amount(E, 1.5 + 0.3, 1.5 + 0.5, 392.0), true_ = amount(E, 1.5 + 0.3, 1.5 + 0.5, 440.0);
		check(flat > 5.0 * true_ && flat > 1.f, string::f("a 440 Hz tone comes back at 392 Hz (%.2f V there, %.2f V at 440)", flat, true_));
	}
	plug(Eft::MIX_INPUT, 0.f);
	set(Eft::RECOVER_PARAM, 0.f);
	run(at(3.0));
	check(volts(Eft::SUPPLY_OUTPUT) > 9.99f, string::f("the mix quiet again: SUPPLY comes back (%.3f V)", volts(Eft::SUPPLY_OUTPUT)));
	// by its jack, and listening to itself
	fresh();
	plug(Eft::SAG_INPUT, 8.f);
	size = 9.f;
	tone(2.0, 200.f);
	check(m->controls.sag > 0.79f && volts(Eft::SUPPLY_OUTPUT) < 5.f, string::f("8 V at SAG's jack and nothing at MIX IN: its own loud sound draws the supply (%.2f V)", volts(Eft::SUPPLY_OUTPUT)));

	// --- RETURN: with a cable there, what goes round is what comes back
	plain();
	set(Eft::ROUND_PARAM, 1.f);
	plug(Eft::RETURN_INPUT, 0.f);
	click();
	run(at(2.2));
	check(peak(E, gap + 0.01, 2.2) == 0.f && peak(E + 3, 4 * gap - 0.001, 4 * gap + 0.001) > 0.5f, "a cable at RETURN with nothing coming back: four echoes, though ROUND is on");

	// --- the other jacks and knobs
	fresh();
	plug(Eft::REPEATS_INPUT, 2.f);
	plug(Eft::LEAN_INPUT, 2.5f);
	plug(Eft::CHIRP_INPUT, -5.f);
	run(64);
	check(std::fabs(m->controls.repeats - 0.92f) < 1e-4f && std::fabs(m->controls.lean - 0.5f) < 1e-5f && std::fabs(m->controls.chirp + 1.f) < 1e-5f, string::f("REPEATS, LEAN and CHIRP by their jacks: %.3f, %.2f, %.2f", m->controls.repeats, m->controls.lean, m->controls.chirp));
	set(Eft::TIED_PARAM, 1.f);
	set(Eft::TONE_PARAM, -0.5f);
	set(Eft::WALK_PARAM, 1.f);
	set(Eft::MIX_PARAM, 1.f);
	set(Eft::GAP_PARAM, 1.f);
	run(64);
	check(m->controls.tied && m->controls.tone == -0.5f && m->controls.walk == 1.f && m->controls.mix == 1.f && std::fabs(m->controls.gap - 2.f) < 1e-4f, "TIED, TONE, WALK, MIX and GAP reach the engine");
	// MIX right up: no dry sound; WALK right up: the first echo on the left only
	plain();
	set(Eft::MIX_PARAM, 1.f);
	set(Eft::WALK_PARAM, 1.f);
	set(Eft::TIME_PARAM, 0.3f);
	settle();
	tone(0.05, 500.f);
	run(at(0.5));
	{
		const double g = eft::timeSeconds(0.3f);
		check(peak(Eft::OUT_L_OUTPUT, 0.0, 0.05) == 0.f, "MIX right up: none of the sound itself at OUT");
		check(peak(Eft::OUT_L_OUTPUT, g, g + 0.05) > 4.9f && peak(Eft::OUT_R_OUTPUT, g, g + 0.05) == 0.f, "WALK right up: the first echo is on the left only");
	}
	// IN R with a cable of its own
	plain();
	set(Eft::MIX_PARAM, 0.f);
	plug(Eft::IN_R_INPUT, -3.f);
	tone(0.05, 500.f);
	check(std::fabs(volts(Eft::OUT_R_OUTPUT) + 3.f) < 1e-4f, "IN R with its own cable is the right side of the sound");
	// an echo taken out of OUT by a cable in its jack, when the menu says so
	plain();
	set(Eft::MIX_PARAM, 1.f);
	m->lifts.store(true);
	run(64);
	for (int o = 0; o < Eft::OUTPUTS_LEN; o++)
		rec[o].clear();
	click();
	run(at(0.5));
	check(peak(E, 0.0, 0.5) > 0.5f && peak(Eft::OUT_L_OUTPUT, 0.0, 0.5) == 0.f, "with the menu's choice, an echo whose jack has a cable is not at OUT");
	m->lifts.store(false);

	// --- what the menu sets is kept with the patch
	m->past.store(eft::PAST_BACK);
	m->window.store(2);
	m->free.store(true);
	m->lifts.store(true);
	json_t* saved = m->dataToJson();
	m->onReset();
	check(m->past.load() == eft::PAST_ON && m->window.load() == 1 && !m->free.load() && !m->lifts.load(), "a reset puts the menu back as it comes");
	m->dataFromJson(saved);
	json_decref(saved);
	check(m->past.load() == eft::PAST_BACK && m->window.load() == 2 && m->free.load() && m->lifts.load(), "and the patch brings it back as it was saved");
	run(64);
	check(m->controls.window == 2 && m->controls.key.past == eft::PAST_BACK, "and it reaches the engine");

	// --- everything at once
	fresh();
	keep = false;
	finite = true;
	float most = 0.f;
	for (long i = 0; i < 48000 * 4; i++) {
		if (i % 3001 == 0) {
			for (int p = 0; p < Eft::PARAMS_LEN; p++) {
				ParamQuantity* q = m->paramQuantities[p];
				set(p, (i / 3001 + p) % 2 ? q->getMaxValue() : q->getMinValue());
			}
			for (int in = Eft::VOCT_INPUT; in < Eft::INPUTS_LEN; in++)
				plug(in, (i / 3001 + in) % 3 ? 10.f : -10.f);
			m->past.store((int) (i / 3001) % eft::NUM_PAST);
			m->window.store((int) (i / 3001) % eft::NUM_WINDOWS);
		}
		hz = -1.f;
		m->inputs[Eft::IN_L_INPUT].setVoltage(i % 5 ? 10.f : -10.f);
		step();
		for (int o = 0; o < Eft::OUTPUTS_LEN; o++)
			most = std::max(most, std::fabs(volts(o)));
	}
	check(finite && most < 60.f, string::f("every knob and jack at its ends, 10 V coming in: every output a number all through (largest %.1f V)", most));

	// leave it as it came
	fresh();
	unplug(Eft::IN_L_INPUT);
	for (int o = 0; o < Eft::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelEft = createModel<Eft, EftWidget>("Eft");
