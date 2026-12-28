// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Belhring: a sequencer that rings changes. Four to eight bells are rung in
// rows by the ringers' methods, a blow to each pulse of a clock; a bob or a
// single can be called at a button or a jack; with the method stopped the
// row can be changed by hand; and it says whether what it has rung is true.
// The ringing itself is in belhring/Ring.
#include "plugin.hpp"
#include "MenuHelpers.hpp"
#include "belhring/Ring.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

const char* const STAGE_NAMES[9] = {"", "", "", "Singles", "Minimus", "Doubles", "Minor", "Triples", "Major"};

std::string noteName(float volts) {
	static const char* const NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	const int n = (int) std::floor(12.f * volts + 0.5f);
	return string::f("%s%d", NAMES[((n % 12) + 12) % 12], 4 + (int) std::floor((float) n / 12.f));
}

// What the screen shows, copied from the ringing so that the screen never reads it while it moves.
struct Shown {
	uint8_t rows[belhring::HISTORY][belhring::MOST] = {};
	bool hand[belhring::HISTORY] = {};
	int count = 0, bells = 6, stage = 6, blows = 0;
	int leadPlace = 0, leadLength = 0, leads = 0;
	int armed = 0, calling = 0, place = 0, watch = 0;
	long rung = 0, last = 0, extent = 720;
	bool isTrue = true, standing = true, go = false, swapArmed = false, cover = false, handNow = false;
	char name[48] = "", next[48] = "";
};

void copyShown(const belhring::Ringer& r, Shown& s) {
	s.count = r.historyCount();
	for (int k = 0; k < s.count; k++) {
		const uint8_t* row = r.historyRow(k);
		for (int i = 0; i < belhring::MOST; i++)
			s.rows[k][i] = row[i];
		s.hand[k] = r.historyHand(k);
	}
	s.bells = r.bells();
	s.stage = r.stage();
	s.cover = r.stage() != r.bells();
	s.blows = r.blowsStruck();
	s.leadPlace = r.leadPlace();
	s.leadLength = r.leadLength();
	s.leads = r.leadNumber();
	s.armed = r.armed();
	s.calling = r.calling();
	s.swapArmed = r.swapArmed();
	s.rung = r.rung();
	s.last = r.lastTouch();
	s.extent = r.extent();
	s.isTrue = r.isTrue();
	s.standing = r.standing();
	s.handNow = r.handstroke();
	std::snprintf(s.name, sizeof s.name, "%s", r.methodName().c_str());
	std::snprintf(s.next, sizeof s.next, "%s", r.nextName().c_str());
}

} // namespace

struct Belhring : Module {
	enum ParamId {
		BELLS_PARAM, METHOD_PARAM, PACE_PARAM, TUNE_PARAM, SCALE_PARAM, GATE_PARAM, STRIKE_PARAM, WATCH_PARAM,
		PLACE_PARAM, COVER_PARAM, GAP_PARAM,
		GO_PARAM, BOB_PARAM, SINGLE_PARAM, SWAP_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		CLOCK_INPUT, RESET_INPUT, GO_INPUT, BOB_INPUT, SINGLE_INPUT, SWAP_INPUT, PLACE_INPUT, METHOD_INPUT, VOCT_INPUT, RING_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		VOCT_OUTPUT, GATE_OUTPUT, ROW_OUTPUT, LEAD_OUTPUT, ROUNDS_OUTPUT, HAND_OUTPUT, TRUE_OUTPUT, PATH_OUTPUT,
		BELL_OUTPUT, OUTPUTS_LEN = BELL_OUTPUT + belhring::MOST
	};
	enum LightId { GO_LIGHT, BOB_LIGHT, SINGLE_LIGHT, SWAP_LIGHT, FALSE_LIGHT, BELL_LIGHT, LIGHTS_LEN = BELL_LIGHT + belhring::MOST };

	struct BellsQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const int n = (int) std::floor(getValue() + 0.5f);
			return string::f("%d, %s", n, STAGE_NAMES[clamp(n, 3, 8)]);
		}
	};
	struct MethodQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Belhring* m = static_cast<Belhring*>(module);
			if (!m)
				return "Plain Hunt";
			const int stage = m->stageShown;
			const int index = m->methodIndex(getValue(), stage, m->typedOffered);
			if (index >= belhring::builtinCount(stage))
				return (m->typedName.empty() ? std::string("your own") : m->typedName) + " (typed in)";
			return belhring::builtinName(stage, index);
		}
	};
	struct PaceQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Belhring* m = static_cast<Belhring*>(module);
			const float pace = belhring::paceOf(getValue());
			std::string s = string::f("%.0f blows a minute", pace);
			if (m)
				s += string::f(": a row in %.1f s", 60.f * (float) m->controls.bells / pace);
			if (m && m->inputs[CLOCK_INPUT].isConnected())
				s += " (the clock sets it while it is patched)";
			return s;
		}
	};
	struct TuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return noteName(-1.f + std::floor(getValue() + 0.5f) / 12.f); }
	};
	struct ScaleQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return belhring::scaleName((int) std::floor(getValue() + 0.5f)); }
	};
	struct GateQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v >= 0.995f)
				return "all of it: the gate does not fall between blows";
			if (v <= 0.f)
				return "a millisecond";
			return string::f("%.0f%% of a blow", 100.f * v);
		}
	};
	struct StrikeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v <= 0.f)
				return "none: every blow on its pulse";
			return string::f("each blow up to %.0f%% of a blow late", 50.f * v);
		}
	};
	struct WatchQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Belhring* m = static_cast<Belhring*>(module);
			const int bells = m ? m->controls.bells : 6;
			const int n = clamp((int) std::floor(getValue() + 0.5f), 1, bells);
			return string::f("bell %d%s", n, n == 1 ? ", the treble" : (n == bells ? ", the tenor" : ""));
		}
	};
	struct PlaceQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Belhring* m = static_cast<Belhring*>(module);
			const int bells = m ? m->controls.bells : 6;
			const int n = clamp((int) std::floor(getValue() + 0.5f), 1, bells - 1);
			return string::f("places %d and %d", n, n + 1);
		}
	};

	belhring::Band band;
	belhring::Controls controls;
	belhring::Output out;
	Shown shown;
	float rate = 0.f;
	int controlDivider = 0, lightDivider = 0;
	bool goOn = false, standAtRounds = false;
	bool buttonWas[4] = {};
	int trigWas[3] = {-1, -1, -1}; // BOB, SINGLE and SWAP jacks: not yet seen
	int clockGate = -1, resetGate = -1;
	bool goGate = false;
	int place = 0;
	int stageShown = 6, methodNow = -1, stageNow = -1;
	float bellShown[belhring::MOST] = {};
	float blink = 0.f;

	// A method typed in, and a calling. The words are the screen's side's; the ringing takes them when it can.
	std::string typedName, typedNotation, typedBob, typedSingle, callingText;
	std::mutex typedMutex;
	std::atomic<int> typedSerial{0};
	int typedSeen = -1, typedStage = -1;
	belhring::Method typedMethod;
	bool typedOffered = false;

	Belhring() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<BellsQuantity>(BELLS_PARAM, belhring::LEAST, belhring::MOST, 6.f, "Bells: how many are rung. Turning it puts them back in rounds");
		paramQuantities[BELLS_PARAM]->snapEnabled = true;
		configParam<MethodQuantity>(METHOD_PARAM, 0.f, 1.f, 0.f, "Method: taken up at the next lead end");
		configParam<PaceQuantity>(PACE_PARAM, 0.f, 1.f, 0.5637f, "Pace: with no cable at CLOCK");
		configParam<TuneQuantity>(TUNE_PARAM, -24.f, 24.f, 0.f, "Tune: the tenor's note");
		paramQuantities[TUNE_PARAM]->snapEnabled = true;
		configParam<ScaleQuantity>(SCALE_PARAM, 0.f, (float) (belhring::SCALES - 1), 0.f, "Scale: the bells go up it from the tenor");
		paramQuantities[SCALE_PARAM]->snapEnabled = true;
		configParam<GateQuantity>(GATE_PARAM, 0.f, 1.f, 0.5f, "Gate length");
		configParam<StrikeQuantity>(STRIKE_PARAM, 0.f, 1.f, 0.f, "Strike: how unevenly the band strikes");
		configParam<WatchQuantity>(WATCH_PARAM, 1.f, (float) belhring::MOST, 1.f, "Watch: the bell whose place is at PATH, and whose line the screen draws in red");
		paramQuantities[WATCH_PARAM]->snapEnabled = true;
		configParam<PlaceQuantity>(PLACE_PARAM, 1.f, (float) (belhring::MOST - 1), 1.f, "Place: the pair SWAP changes over");
		paramQuantities[PLACE_PARAM]->snapEnabled = true;
		configSwitch(COVER_PARAM, 0.f, 1.f, 0.f, "Cover", {"Off: every bell rings the method", "On: the tenor stays last and the rest ring the method"});
		configSwitch(GAP_PARAM, 0.f, 1.f, 0.f, "Gap", {"Closed: row follows row", "Open: one blow's rest after every two rows"});
		paramQuantities[COVER_PARAM]->randomizeEnabled = false;
		paramQuantities[GAP_PARAM]->randomizeEnabled = false;
		configButton(GO_PARAM, "Go: the method is rung. Off, the band stands and rings the row it is in over and over");
		configButton(BOB_PARAM, "Bob: called, and made where the method next takes a call");
		configButton(SINGLE_PARAM, "Single: called, and made where the method next takes a call");
		configButton(SWAP_PARAM, "Swap: with GO off, the two bells PLACE picks change over at the next handstroke");
		for (int p : {GO_PARAM, BOB_PARAM, SINGLE_PARAM, SWAP_PARAM})
			paramQuantities[p]->randomizeEnabled = false;
		configInput(CLOCK_INPUT, "Clock: each pulse is a blow");
		configInput(RESET_INPUT, "Reset: a trigger, and the bells are in rounds");
		configInput(GO_INPUT, "Go: a gate, and the method is rung while it is high");
		configInput(BOB_INPUT, "Bob: a trigger calls one");
		configInput(SINGLE_INPUT, "Single: a trigger calls one");
		configInput(SWAP_INPUT, "Swap: a trigger, and with GO off the pair PLACE picks change over");
		configInput(PLACE_INPUT, "Place CV: 0 to 10 V across the pairs, added to the knob");
		configInput(METHOD_INPUT, "Method CV: 0 to 10 V across the knob, added to it");
		configInput(VOCT_INPUT, "1 V/oct, added to every bell");
		configInput(RING_INPUT, "Ring: a polyphonic cable of the bells' own notes at 1 V/oct, the first channel the treble's, in place of TUNE and SCALE");
		configOutput(VOCT_OUTPUT, "The note of the bell being struck, 1 V/oct");
		configOutput(GATE_OUTPUT, "Gate: a blow");
		configOutput(ROW_OUTPUT, "Row: a trigger as each row begins");
		configOutput(LEAD_OUTPUT, "Lead: a trigger at each lead head");
		configOutput(ROUNDS_OUTPUT, "Rounds: a trigger when the bells come back to where they set out from");
		configOutput(HAND_OUTPUT, "Hand: a gate, high through handstroke rows");
		configOutput(TRUE_OUTPUT, "True: a gate, high until a row is rung a second time");
		configOutput(PATH_OUTPUT, "Path: the place of the bell WATCH picks, 0 V at the front to 10 V at the back");
		for (int i = 0; i < belhring::MOST; i++)
			configOutput(BELL_OUTPUT + i, string::f("Bell %d: a trigger when it is struck", i + 1) + (i == 0 ? " (the treble)" : ""));
		band.reset(random::u32());
	}

	void onReset() override {
		goOn = false;
		standAtRounds = false;
		setTyped("", "", "", "");
		setCalling("");
		for (int& t : trigWas)
			t = -1;
		clockGate = resetGate = -1;
		controlDivider = 0;
		methodNow = stageNow = -1;
		band.reset(random::u32());
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		band.setRate(rate);
	}

	// From the menu.
	void setTyped(const std::string& name, const std::string& notation, const std::string& bob, const std::string& single) {
		std::lock_guard<std::mutex> lock(typedMutex);
		typedName = name;
		typedNotation = notation;
		typedBob = bob;
		typedSingle = single;
		typedSerial++;
	}
	void setCalling(const std::string& calling) {
		std::lock_guard<std::mutex> lock(typedMutex);
		callingText = calling;
		typedSerial++;
	}
	// Whether what is typed reads as a method for so many bells, and how long its lead is.
	int typedReads(int stage) {
		belhring::Method made;
		if (typedNotation.empty() || !belhring::makeTyped(typedName, stage, typedNotation, typedBob, typedSingle, made))
			return 0;
		return (int) made.lead.size();
	}

	// Which method the knob is at: each has an equal share of it, the typed one last.
	static int methodIndex(float knob, int stage, bool typed) {
		const int count = belhring::builtinCount(stage) + (typed ? 1 : 0);
		return clamp((int) std::floor(clamp(knob, 0.f, 1.f) * (float) count), 0, std::max(0, count - 1));
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "go", json_boolean(goOn));
		json_object_set_new(root, "stand", json_boolean(standAtRounds));
		json_object_set_new(root, "typedName", json_string(typedName.c_str()));
		json_object_set_new(root, "typedNotation", json_string(typedNotation.c_str()));
		json_object_set_new(root, "typedBob", json_string(typedBob.c_str()));
		json_object_set_new(root, "typedSingle", json_string(typedSingle.c_str()));
		json_object_set_new(root, "calling", json_string(callingText.c_str()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* j = json_object_get(root, "go");
		if (j)
			goOn = json_is_true(j);
		j = json_object_get(root, "stand");
		if (j)
			standAtRounds = json_is_true(j);
		auto text = [&](const char* key) {
			json_t* t = json_object_get(root, key);
			return std::string(t && json_is_string(t) ? json_string_value(t) : "");
		};
		setTyped(text("typedName"), text("typedNotation"), text("typedBob"), text("typedSingle"));
		setCalling(text("calling"));
	}

	void readControls() {
		belhring::Controls& c = controls;
		c.bells = clamp((int) std::floor(params[BELLS_PARAM].getValue() + 0.5f), belhring::LEAST, belhring::MOST);
		c.cover = params[COVER_PARAM].getValue() > 0.5f;
		c.gapOpen = params[GAP_PARAM].getValue() > 0.5f;
		c.clocked = inputs[CLOCK_INPUT].isConnected();
		c.pace = belhring::paceOf(params[PACE_PARAM].getValue());
		c.gate = params[GATE_PARAM].getValue();
		c.strike = params[STRIKE_PARAM].getValue();
		c.watch = clamp((int) std::floor(params[WATCH_PARAM].getValue() + 0.5f), 1, c.bells) - 1;
		c.tune = -1.f + std::floor(params[TUNE_PARAM].getValue() + 0.5f) / 12.f;
		c.scale = (int) std::floor(params[SCALE_PARAM].getValue() + 0.5f);
		c.voct = inputs[VOCT_INPUT].getVoltage();
		c.ringChannels = inputs[RING_INPUT].isConnected() ? inputs[RING_INPUT].getChannels() : 0;
		for (int i = 0; i < c.ringChannels && i < 16; i++)
			c.ring[i] = inputs[RING_INPUT].getVoltage(i);
		place = clamp((int) std::floor(params[PLACE_PARAM].getValue() - 1.f + inputs[PLACE_INPUT].getVoltage() * 0.1f * (float) (c.bells - 2) + 0.5f), 0, c.bells - 2);

		// what is typed, when it has changed or the number of bells has: read for the bells there are
		const int stage = c.bells - (c.cover ? 1 : 0);
		const int serial = typedSerial.load();
		if ((serial != typedSeen || stage != typedStage) && typedMutex.try_lock()) {
			belhring::Method made;
			typedOffered = !typedNotation.empty() && belhring::makeTyped(typedName.empty() ? "your own" : typedName, stage, typedNotation, typedBob, typedSingle, made);
			if (typedOffered)
				typedMethod = made;
			band.setCalling(callingText);
			typedMutex.unlock();
			typedSeen = serial;
			typedStage = stage;
			methodNow = -1; // and give the band its method again, in case it was this one
		}

		const int index = methodIndex(params[METHOD_PARAM].getValue() + inputs[METHOD_INPUT].getVoltage() * 0.1f, stage, typedOffered);
		if (index != methodNow || stage != stageNow) {
			belhring::Method made;
			if (index >= belhring::builtinCount(stage)) {
				if (typedOffered)
					band.setMethod(typedMethod);
			}
			else if (belhring::builtin(stage, index, made))
				band.setMethod(made);
			methodNow = index;
			stageNow = stage;
		}
		stageShown = stage;
	}

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			band.setRate(rate);
		}

		belhring::Input in;
		// the buttons: GO turns about at each press; the others call
		for (int k = 0; k < 4; k++) {
			const bool pressed = params[GO_PARAM + k].getValue() > 0.5f;
			if (pressed && !buttonWas[k]) {
				if (k == 0)
					goOn = !goOn;
				else if (k == 1)
					in.bob = true;
				else if (k == 2)
					in.single = true;
				else
					in.swap = true;
			}
			buttonWas[k] = pressed;
		}
		// their jacks: a jack found high when first seen is not a pulse
		for (int k = 0; k < 3; k++) {
			Input& jack = inputs[BOB_INPUT + k];
			const bool there = jack.isConnected();
			const bool now = there && high(trigWas[k] > 0, jack.getVoltage());
			if (trigWas[k] == 0 && now) {
				if (k == 0)
					in.bob = true;
				else if (k == 1)
					in.single = true;
				else
					in.swap = true;
			}
			trigWas[k] = there ? (int) now : -1;
		}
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
		goGate = inputs[GO_INPUT].isConnected() && high(goGate, inputs[GO_INPUT].getVoltage());

		if (--controlDivider <= 0) {
			controlDivider = 8;
			readControls();
		}
		controls.go = goOn || goGate;
		in.place = place;

		band.process(controls, in, out);

		if (out.cameRound && standAtRounds)
			goOn = false;
		if (out.struck >= 0)
			bellShown[out.struck] = 1.f;

		outputs[VOCT_OUTPUT].setVoltage(clamp(out.voct, -10.f, 10.f));
		outputs[GATE_OUTPUT].setVoltage(out.gate ? 10.f : 0.f);
		outputs[ROW_OUTPUT].setVoltage(out.row ? 10.f : 0.f);
		outputs[LEAD_OUTPUT].setVoltage(out.lead ? 10.f : 0.f);
		outputs[ROUNDS_OUTPUT].setVoltage(out.rounds ? 10.f : 0.f);
		outputs[HAND_OUTPUT].setVoltage(out.hand ? 10.f : 0.f);
		outputs[TRUE_OUTPUT].setVoltage(out.isTrue ? 10.f : 0.f);
		outputs[PATH_OUTPUT].setVoltage(out.path);
		for (int i = 0; i < belhring::MOST; i++)
			outputs[BELL_OUTPUT + i].setVoltage(out.bell[i] ? 10.f : 0.f);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			const float dt = 64.f * args.sampleTime;
			const belhring::Ringer& r = band.ring();
			blink += 4.f * dt;
			blink -= std::floor(blink);
			const float waiting = blink < 0.5f ? 0.9f : 0.12f;
			lights[GO_LIGHT].setBrightness(controls.go ? 1.f : 0.f);
			// a call's light blinks while it waits and is steady while it is made
			lights[BOB_LIGHT].setBrightness(r.calling() == 1 ? 1.f : (r.armed() == 1 ? waiting : 0.f));
			lights[SINGLE_LIGHT].setBrightness(r.calling() == 2 ? 1.f : (r.armed() == 2 ? waiting : 0.f));
			lights[SWAP_LIGHT].setBrightness(r.swapArmed() ? waiting : 0.f);
			lights[FALSE_LIGHT].setBrightness(r.isTrue() ? 0.f : 1.f);
			for (int i = 0; i < belhring::MOST; i++) {
				lights[BELL_LIGHT + i].setBrightness(bellShown[i]);
				bellShown[i] = std::max(0.f, bellShown[i] - dt / 0.12f);
			}
			copyShown(r, shown);
			shown.go = controls.go;
			shown.place = place;
			shown.watch = controls.watch;
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TBelBoneLight : TBase {
	TBelBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TBelBloodLight : TBase {
	TBelBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 450 by 380, 30 HP). The screen
// under the title; eight large knobs; under them the conductor, each of GO,
// BOB, SINGLE and SWAP a button with its jack below it and PLACE a knob with
// its jack, then the two switches with the other jacks below; and on the
// plate a jack for each bell over the eight other outputs.
inline float col(float i) { return 35.f + 54.3f * i; }
inline float jackCol(float i) { return 22.f + 37.f * i; }
inline float outCol(float i) { return 45.f + 51.4f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 422.f, SCREEN_H = 74.f;
const float Y_A = 146.f, Y_B = 196.f, Y_C = 240.f, Y_BELL = 290.f, ROW = 340.f;
const float X_COVER = 215.f, X_GAP = 270.f, X_LOGO = 405.f;

struct BelhringScreen : TransparentWidget {
	Belhring* module = NULL;

	// With no module, a band some way into Plain Bob Minor with a bob called.
	static const Shown& sample() {
		static Shown s;
		static bool made = false;
		if (!made) {
			made = true;
			belhring::Ringer r;
			r.reset(6, false);
			belhring::Method m;
			if (belhring::builtin(6, 1, m))
				r.setMethod(m);
			for (int i = 0; i < 6 * 9 + 4; i++)
				r.next(true, false);
			r.call(1);
			copyShown(r, s);
			s.go = true;
			s.watch = 1;
		}
		return s;
	}

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor dim = nvgRGB(0x4a, 0x47, 0x40);
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		const Shown s = module ? module->shown : sample();
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			// the rows, the one being rung at the bottom
			const int n = clamp(s.bells, belhring::LEAST, belhring::MOST);
			const int rows = std::min(s.count, 7);
			const float pitch = 10.5f, fall = 9.4f, left = 13.f, bottom = 67.f;
			auto x = [&](int place) { return left + pitch * (float) place; };
			auto y = [&](int back) { return bottom - fall * (float) back; };
			auto placeOf = [&](int back, int bell) {
				for (int i = 0; i < n; i++)
					if (s.rows[back][i] == bell)
						return i;
				return 0;
			};
			// the two lines a ringer draws: the treble's, and in red the watched bell's
			const int watch = clamp(s.watch, 0, n - 1);
			for (int pass = 0; pass < 2; pass++) {
				const int bell = pass ? watch : 0;
				if (!pass && watch == 0)
					continue;
				nvgBeginPath(vg);
				for (int k = 0; k < rows; k++) {
					const float px = x(placeOf(k, bell)), py = y(k) - 2.6f;
					if (k == 0)
						nvgMoveTo(vg, px, py);
					else
						nvgLineTo(vg, px, py);
				}
				nvgStrokeColor(vg, pass ? nvgRGBA(0xe0, 0x1c, 0x26, 0x90) : nvgRGBA(0xd8, 0xd3, 0xc6, 0x50));
				nvgStrokeWidth(vg, pass ? 1.2f : 0.9f);
				nvgLineJoin(vg, NVG_ROUND);
				nvgStroke(vg);
			}
			nvgFontSize(vg, 7.6f);
			nvgTextLetterSpacing(vg, 0.f);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
			for (int k = 0; k < rows; k++)
				for (int i = 0; i < n; i++) {
					const int bell = s.rows[k][i];
					char figure[2] = {(char) ('1' + bell), 0};
					NVGcolor colour = bell == watch ? blood : (bell == 0 ? bone : ash);
					if (k == 0) {
						// the row being rung: what has been struck is lit, the blow just struck most
						if (i >= s.blows)
							colour = nvgRGB(0x3a, 0x38, 0x32);
						else if (i == s.blows - 1)
							colour = bell == watch ? blood : nvgRGB(0xf8, 0xf5, 0xec);
						else if (bell != watch)
							colour = bone;
					}
					else if (bell != watch && bell != 0)
						colour = dim;
					nvgFillColor(vg, colour);
					nvgText(vg, x(i), y(k), figure, NULL);
				}

			// what is being rung, and how it stands
			const float infoX = 112.f;
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFontSize(vg, 8.6f);
			nvgTextLetterSpacing(vg, 0.6f);
			nvgFillColor(vg, bone);
			nvgText(vg, infoX, 17.f, s.name[0] ? s.name : "No method", NULL);
			nvgFontSize(vg, 5.6f);
			nvgTextLetterSpacing(vg, 0.8f);
			nvgFillColor(vg, ash);
			if (s.next[0])
				nvgText(vg, infoX, 28.f, (std::string("THEN ") + string::uppercase(s.next)).c_str(), NULL);
			else if (s.leadLength > 0)
				nvgText(vg, infoX, 28.f, string::f("LEAD %d   CHANGE %d OF %d", s.leads + 1, s.leadPlace, s.leadLength).c_str(), NULL);
			if (s.rung == 0 && s.last > 0)
				nvgText(vg, infoX, 39.f, string::f("CAME ROUND IN %ld ROWS", s.last).c_str(), NULL);
			else
				nvgText(vg, infoX, 39.f, string::f("%ld ROW%s RUNG OF %ld", s.rung, s.rung == 1 ? "" : "S", s.extent).c_str(), NULL);
			nvgFillColor(vg, s.isTrue ? bone : blood);
			nvgText(vg, infoX, 50.f, s.isTrue ? "TRUE" : "FALSE: A ROW HAS BEEN RUNG TWICE", NULL);
			if (s.calling) {
				nvgFillColor(vg, blood);
				nvgText(vg, infoX, 63.f, s.calling == 1 ? "BOB" : "SINGLE", NULL);
			}
			else if (s.armed) {
				nvgFillColor(vg, bone);
				nvgText(vg, infoX, 63.f, s.armed == 1 ? "BOB CALLED" : "SINGLE CALLED", NULL);
			}
			else if (!s.go) {
				nvgFillColor(vg, s.swapArmed ? bone : ash);
				if (s.swapArmed)
					nvgText(vg, infoX, 63.f, string::f("STANDING   %d AND %d TO CHANGE OVER", s.place + 1, s.place + 2).c_str(), NULL);
				else
					nvgText(vg, infoX, 63.f, "STANDING", NULL);
			}

			// on the right: how many bells, and which stroke
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, ash);
			nvgText(vg, w - 10.f, 15.f, s.cover ? string::f("%d BELLS AND A COVER", s.stage).c_str() : string::f("%d BELLS", s.bells).c_str(), NULL);
			nvgFillColor(vg, dim);
			nvgText(vg, w - 10.f, 63.f, s.handNow ? "HANDSTROKE" : "BACKSTROKE", NULL);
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

struct BelhringLabels : TransparentWidget {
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
				const float x = X_LOGO - w / 2.f, y = (Y_B + Y_C) / 2.f - 3.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "BELHRING", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "CHANGE RINGER", NULL);

		// each of the conductor's buttons, and PLACE, is joined to its jack
		nvgBeginPath(vg);
		for (int i = 0; i < 5; i++)
			nvgRect(vg, jackCol(i) - 0.3f, Y_B + 12.f, 0.6f, Y_C - Y_B - 26.f);
		nvgFillColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgFill(vg);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const tops[8] = {"BELLS", "METHOD", "PACE", "TUNE", "SCALE", "GATE", "STRIKE", "WATCH"};
		for (int i = 0; i < 8; i++)
			nvgText(vg, col(i) + 0.75f, Y_A - 21.f, tops[i], NULL);
		static const char* const calls[5] = {"GO", "BOB", "SINGLE", "SWAP", "PLACE"};
		for (int i = 0; i < 5; i++)
			nvgText(vg, jackCol(i) + 0.75f, Y_B - (i == 4 ? 18.f : 17.f), calls[i], NULL);
		nvgText(vg, X_COVER + 0.75f, Y_B - 18.f, "COVER", NULL);
		nvgText(vg, X_GAP + 0.75f, Y_B - 18.f, "GAP", NULL);
		static const char* const ins[5] = {"CLOCK", "RESET", "METHOD", "V/OCT", "RING"};
		for (int i = 0; i < 5; i++)
			nvgText(vg, jackCol(5 + i) + 0.75f, Y_C - 17.f, ins[i], NULL);

		// the switches' two ways
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, X_COVER + 10.f, Y_B - 5.5f, "ON", NULL);
		nvgText(vg, X_COVER + 10.f, Y_B + 5.5f, "OFF", NULL);
		nvgText(vg, X_GAP + 10.f, Y_B - 5.5f, "OPEN", NULL);
		nvgText(vg, X_GAP + 10.f, Y_B + 5.5f, "CLOSED", NULL);

		// The outputs, on the bone plate: a jack for each bell, and under them the rest.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		for (int i = 0; i < belhring::MOST; i++) {
			char figure[2] = {(char) ('1' + i), 0};
			nvgText(vg, outCol(i), Y_BELL - 17.5f, figure, NULL);
		}
		static const char* const outs[8] = {"V/OCT", "GATE", "ROW", "LEAD", "ROUNDS", "HAND", "TRUE", "PATH"};
		for (int i = 0; i < 8; i++)
			nvgText(vg, outCol(i) + 0.6f, ROW - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct BelhringWidget : ModuleWidget {
	BelhringWidget(Belhring* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Belhring.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		BelhringLabels* labels = new BelhringLabels;
		labels->box.size = box.size;
		addChild(labels);

		BelhringScreen* screen = new BelhringScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		static const int big[8] = {Belhring::BELLS_PARAM, Belhring::METHOD_PARAM, Belhring::PACE_PARAM, Belhring::TUNE_PARAM, Belhring::SCALE_PARAM, Belhring::GATE_PARAM, Belhring::STRIKE_PARAM, Belhring::WATCH_PARAM};
		for (int i = 0; i < 8; i++)
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(i), Y_A), module, big[i]));

		// the conductor: a button, and its jack below it
		for (int k = 0; k < 4; k++) {
			addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TBelBoneLight<>>>>(Vec(jackCol(k), Y_B), module, Belhring::GO_PARAM + k, Belhring::GO_LIGHT + k));
			addInput(createInputCentered<PJ301MPort>(Vec(jackCol(k), Y_C), module, Belhring::GO_INPUT + k));
		}
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(jackCol(4), Y_B), module, Belhring::PLACE_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(jackCol(4), Y_C), module, Belhring::PLACE_INPUT));
		addParam(createParamCentered<CKSS>(Vec(X_COVER, Y_B), module, Belhring::COVER_PARAM));
		addParam(createParamCentered<CKSS>(Vec(X_GAP, Y_B), module, Belhring::GAP_PARAM));

		static const int ins[5] = {Belhring::CLOCK_INPUT, Belhring::RESET_INPUT, Belhring::METHOD_INPUT, Belhring::VOCT_INPUT, Belhring::RING_INPUT};
		for (int i = 0; i < 5; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(jackCol(5 + i), Y_C), module, ins[i]));

		for (int i = 0; i < belhring::MOST; i++) {
			addOutput(createOutputCentered<PJ301MPort>(Vec(outCol(i), Y_BELL), module, Belhring::BELL_OUTPUT + i));
			addChild(createLightCentered<SmallSimpleLight<TBelBloodLight<>>>(Vec(outCol(i) + 11.f, Y_BELL - 19.5f), module, Belhring::BELL_LIGHT + i));
		}
		static const int outs[8] = {Belhring::VOCT_OUTPUT, Belhring::GATE_OUTPUT, Belhring::ROW_OUTPUT, Belhring::LEAD_OUTPUT, Belhring::ROUNDS_OUTPUT, Belhring::HAND_OUTPUT, Belhring::TRUE_OUTPUT, Belhring::PATH_OUTPUT};
		for (int i = 0; i < 8; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(outCol(i), ROW), module, outs[i]));
		addChild(createLightCentered<SmallSimpleLight<TBelBloodLight<>>>(Vec(outCol(6) + 18.f, ROW - 12.f), module, Belhring::FALSE_LIGHT));
	}

	void appendContextMenu(Menu* menu) override {
		Belhring* m = dynamic_cast<Belhring*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createCheckMenuItem("Stand when it comes round", "", [=]() { return m->standAtRounds; }, [=]() { m->standAtRounds = !m->standAtRounds; }));

		menu->addChild(new MenuSeparator);
		const int stage = m->stageShown;
		menu->addChild(createMenuLabel("A method of your own"));
		menu->addChild(createTextSubmenu("Name", m->typedName, "What the screen calls it", [=]() { return m->typedName; },
			[=](std::string text) { m->setTyped(text, m->typedNotation, m->typedBob, m->typedSingle); }));
		menu->addChild(createTextSubmenu("Place notation", m->typedNotation, "One lead: x for a cross, figures for the places made, a dot between changes, a comma where each side is read forwards and then back. Plain Bob Minor is x16x16x16,12",
			[=]() { return m->typedNotation; }, [=](std::string text) { m->setTyped(m->typedName, text, m->typedBob, m->typedSingle); }));
		menu->addChild(createTextSubmenu("Bob", m->typedBob, "The change, or changes, a bob puts at the end of the lead. For Plain Bob Minor, 14. Empty for none",
			[=]() { return m->typedBob; }, [=](std::string text) { m->setTyped(m->typedName, m->typedNotation, text, m->typedSingle); }));
		menu->addChild(createTextSubmenu("Single", m->typedSingle, "The change, or changes, a single puts at the end of the lead. For Plain Bob Minor, 1234. Empty for none",
			[=]() { return m->typedSingle; }, [=](std::string text) { m->setTyped(m->typedName, m->typedNotation, m->typedBob, text); }));
		if (m->typedNotation.empty())
			menu->addChild(createMenuLabel("Nothing typed"));
		else {
			const int lead = m->typedReads(stage);
			if (lead > 0)
				menu->addChild(createMenuLabel(string::f("Read for %d bells: a lead of %d changes, at the top of METHOD", stage, lead)));
			else
				menu->addChild(createMenuLabel(string::f("Not a method for %d bells: not offered", stage)));
		}

		menu->addChild(new MenuSeparator);
		menu->addChild(createTextSubmenu("Calling", m->callingText, "p plain, b bob, s single: one letter for each place a call can be made, rung round and round. Grandsire Doubles pbpbps is all 120. Empty for none",
			[=]() { return m->callingText; }, [=](std::string text) { m->setCalling(text); }));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Belhring* m = dynamic_cast<Belhring*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Belhring* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to belhring-selftest.log in the Rack user folder.
void BelhringWidget::selfTest(Belhring* m) {
	FILE* log = std::fopen(asset::user("belhring-selftest.log").c_str(), "w");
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
	const belhring::Ringer& ring = m->band.ring();
	auto rowNow = [&]() {
		std::string s;
		for (int i = 0; i < ring.bells(); i++)
			s += (char) ('1' + ring.row()[i]);
		return s;
	};
	bool finite = true;
	float most = 0.f;
	long n = 0;      // samples since it was last made fresh
	long every = 0;  // a clock pulse every so many samples, or none
	int rises[Belhring::OUTPUTS_LEN] = {};
	bool was[Belhring::OUTPUTS_LEN] = {};
	std::string order;        // the bells in the order their jacks fired
	std::vector<float> notes; // V/OCT as each was struck
	float leastTrue = 10.f;
	auto step = [&]() {
		if (every > 0)
			m->inputs[Belhring::CLOCK_INPUT].setVoltage(n % every < 40 ? 10.f : 0.f);
		m->process(args);
		args.frame++;
		n++;
		for (int o = 0; o < Belhring::OUTPUTS_LEN; o++) {
			const float v = volts(o);
			finite = finite && std::isfinite(v);
			most = std::max(most, std::fabs(v));
			const bool up = v > 5.f;
			if (up && !was[o]) {
				rises[o]++;
				if (o >= Belhring::BELL_OUTPUT) {
					order += (char) ('1' + o - Belhring::BELL_OUTPUT);
					notes.push_back(volts(Belhring::VOCT_OUTPUT));
				}
			}
			was[o] = up;
		}
		leastTrue = std::min(leastTrue, volts(Belhring::TRUE_OUTPUT));
	};
	auto run = [&](long samples) {
		for (long i = 0; i < samples; i++)
			step();
	};
	auto forget = [&]() {
		for (int o = 0; o < Belhring::OUTPUTS_LEN; o++)
			rises[o] = 0;
		order.clear();
		notes.clear();
		leastTrue = 10.f;
	};
	auto press = [&](int param) {
		set(param, 1.f);
		step();
		set(param, 0.f);
		step();
	};
	auto fresh = [&]() {
		// everything as it comes, nothing patched but the outputs, the band the same each time
		for (int p = 0; p < Belhring::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Belhring::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Belhring::OUTPUTS_LEN; o++) {
			m->outputs[o].channels = 1;
			was[o] = false;
		}
		m->onReset();
		m->band.reset(5);
		for (int k = 0; k < 4; k++)
			m->buttonWas[k] = false;
		m->goGate = false;
		m->controlDivider = 0;
		every = 0;
		n = 0;
		forget();
	};
	// a clock with a pulse every hundred samples, first seen low
	auto clocked = [&]() {
		plug(Belhring::CLOCK_INPUT, 0.f);
		step();
		every = 100;
		n = 0;
	};
	auto method = [&](int index, int count) { set(Belhring::METHOD_PARAM, ((float) index + 0.5f) / (float) count); };
	// rows of so many blows, by the clock
	auto rows = [&](int count) { run(100L * count * ring.bells()); };

	// As it comes: six bells standing in rounds at its own pace, in C major from C3.
	fresh();
	run(144000);
	check(order == "123456123456" && rises[Belhring::GATE_OUTPUT] == 12, "as it comes it stands in rounds on six at four blows a second (" + order + ")");
	check(notes.size() == 12 && std::fabs(notes[0] + 0.25f) < 1e-4f && std::fabs(notes[5] + 1.f) < 1e-4f, string::f("the treble is A3 and the tenor C3: six bells up C major from TUNE (%.3f V and %.3f V)", notes.empty() ? 0.f : notes[0], notes.size() > 5 ? notes[5] : 0.f));
	check(rises[Belhring::ROW_OUTPUT] == 2 && rises[Belhring::BELL_OUTPUT + 6] == 0 && rises[Belhring::BELL_OUTPUT + 7] == 0 && leastTrue == 10.f, "ROW at each row, bells 7 and 8 quiet, TRUE high");
	check(text(Belhring::BELLS_PARAM) == "6, Minor" && text(Belhring::METHOD_PARAM) == "Plain Hunt" && text(Belhring::TUNE_PARAM) == "C3" && text(Belhring::SCALE_PARAM) == "major", "the knobs say: " + text(Belhring::BELLS_PARAM) + "; " + text(Belhring::METHOD_PARAM) + "; " + text(Belhring::TUNE_PARAM) + "; " + text(Belhring::SCALE_PARAM));
	check(text(Belhring::PACE_PARAM).find("240 blows a minute") == 0 && text(Belhring::WATCH_PARAM) == "bell 1, the treble" && text(Belhring::PLACE_PARAM) == "places 1 and 2", "and: " + text(Belhring::PACE_PARAM) + "; " + text(Belhring::WATCH_PARAM) + "; " + text(Belhring::PLACE_PARAM));

	// GO, with a clock: plain hunt.
	fresh();
	clocked();
	press(Belhring::GO_PARAM);
	rows(8);
	check(order.find("214365241635426153462513645231654321") != std::string::npos, "GO pressed: plain hunt on six, a blow to a pulse (" + order.substr(0, 48) + ")");
	check(m->lights[Belhring::GO_LIGHT].getBrightness() == 1.f && !ring.standing(), "and its light is on");
	press(Belhring::GO_PARAM);
	rows(2);
	{
		const std::string held = rowNow();
		forget();
		rows(3);
		// (the blows counted need not begin at the head of a row)
		check(order.size() == 18 && (held + held).find(order.substr(order.size() - 6)) != std::string::npos && (held + held + held + held).find(order) != std::string::npos && ring.standing(), "pressed again, the band stands and rings the row it is in (" + held + ")");
	}

	// A method through its plain course: ROUNDS, and true.
	fresh();
	method(1, 7);
	clocked();
	press(Belhring::GO_PARAM);
	{
		long guard = 0;
		while (rises[Belhring::ROUNDS_OUTPUT] == 0 && guard++ < 100L * 6 * 80)
			step();
		check(text(Belhring::METHOD_PARAM) == "Plain Bob Minor" && ring.lastTouch() == 60 && leastTrue == 10.f, string::f("%s: it comes round in %ld rows, ROUNDS fires, and TRUE never fell", text(Belhring::METHOD_PARAM).c_str(), ring.lastTouch()));
		check(rises[Belhring::LEAD_OUTPUT] >= 6 && rises[Belhring::LEAD_OUTPUT] <= 7, string::f("LEAD fired at each lead head (%d)", rises[Belhring::LEAD_OUTPUT]));
	}

	// A bob, called at the jack and at the button.
	for (int by = 0; by < 2; by++) {
		fresh();
		method(1, 7);
		clocked();
		plug(Belhring::BOB_INPUT, 0.f);
		press(Belhring::GO_PARAM);
		rows(4);
		if (by == 0) {
			plug(Belhring::BOB_INPUT, 10.f);
			run(50);
			plug(Belhring::BOB_INPUT, 0.f);
		}
		else
			press(Belhring::BOB_PARAM);
		run(1000);
		const bool waiting = ring.armed() == 1;
		// (at this pace the lead end comes sooner than the light can blink twice: that it is lit while it waits)
		bool blinked = true, found = false;
		for (int i = 0; i < 100 * 6 * 14 / 64 && !found; i++) {
			run(64);
			if (ring.armed() == 1)
				blinked = blinked && m->lights[Belhring::BOB_LIGHT].getBrightness() > 0.1f;
			found = rowNow() == "123564";
		}
		check(waiting && blinked && found && ring.armed() == 0, string::f("a bob called at the %s waits, its light lit, and is made at the lead end: 123564", by ? "button" : "jack"));
	}
	{
		fresh();
		method(1, 7);
		clocked();
		press(Belhring::GO_PARAM);
		rows(3);
		press(Belhring::SINGLE_PARAM);
		bool found = false;
		for (int r = 0; r < 14 && !found; r++) {
			rows(1);
			found = rowNow() == "132564";
		}
		check(found, "a single there: 132564");
	}

	// GO as a gate.
	fresh();
	clocked();
	plug(Belhring::GO_INPUT, 10.f);
	rows(4);
	check(!ring.standing() && rowNow() != "123456", "a gate at GO: the method is rung while it is high");
	plug(Belhring::GO_INPUT, 0.f);
	rows(3);
	check(ring.standing(), "and the band stands when it falls");

	// Call changes.
	fresh();
	clocked();
	set(Belhring::PLACE_PARAM, 3.f);
	rows(1);
	press(Belhring::SWAP_PARAM);
	rows(3);
	check(rowNow() == "124356", "GO off, PLACE at 3 and 4, SWAP: " + rowNow());
	plug(Belhring::PLACE_INPUT, 10.f);
	plug(Belhring::SWAP_INPUT, 0.f);
	run(20);
	plug(Belhring::SWAP_INPUT, 10.f);
	run(20);
	plug(Belhring::SWAP_INPUT, 0.f);
	rows(3);
	check(rowNow() == "124365", "10 V at PLACE reaches the last pair, and a trigger at SWAP changes them over: " + rowNow());
	unplug(Belhring::PLACE_INPUT);
	press(Belhring::GO_PARAM);
	rows(2);
	press(Belhring::SWAP_PARAM);
	run(200);
	check(!ring.swapArmed(), "with GO on, SWAP does nothing");

	// Eight bells and a cover.
	fresh();
	set(Belhring::BELLS_PARAM, 8.f);
	set(Belhring::COVER_PARAM, 1.f);
	clocked();
	press(Belhring::GO_PARAM);
	{
		bool last = true;
		for (int r = 0; r < 30; r++) {
			rows(1);
			last = last && ring.row()[7] == 7;
		}
		check(ring.stage() == 7 && last && rowNow() != "12345678" && text(Belhring::BELLS_PARAM) == "8, Major", "BELLS at 8 with COVER: seven ring the method and the tenor is last in every row");
		check(rises[Belhring::BELL_OUTPUT + 7] >= 29, "and bell 8's jack fires");
	}

	// The gap.
	fresh();
	set(Belhring::GAP_PARAM, 1.f);
	clocked();
	run(100L * 130);
	check(rises[Belhring::GATE_OUTPUT] == 120, string::f("GAP open: 130 pulses, 120 blows, a rest after every two rows of six (%d)", rises[Belhring::GATE_OUTPUT]));

	// HAND and PATH.
	fresh();
	set(Belhring::WATCH_PARAM, 2.f);
	clocked();
	press(Belhring::GO_PARAM);
	{
		bool path = true;
		int high = 0;
		for (int r = 0; r < 24; r++) {
			rows(1);
			path = path && std::fabs(volts(Belhring::PATH_OUTPUT) - 2.f * (float) ring.placeOf(1)) < 1e-4f;
			high += volts(Belhring::HAND_OUTPUT) > 5.f;
		}
		check(path, "PATH is the watched bell's place, 2 V a place on six");
		check(high == 12, string::f("HAND is high for every other row (%d of 24)", high));
	}

	// A method typed in.
	fresh();
	m->setTyped("Mine", "x16x16x16,12", "14", "1234");
	set(Belhring::METHOD_PARAM, 1.f);
	clocked();
	press(Belhring::GO_PARAM);
	rows(3);
	check(ring.methodName() == "Mine" && text(Belhring::METHOD_PARAM) == "Mine (typed in)" && m->typedReads(6) == 12, "a method typed in is at the top of METHOD (" + ring.methodName() + "; " + text(Belhring::METHOD_PARAM) + ")");
	m->setTyped("Mine", "x19", "", "");
	run(200);
	check(text(Belhring::METHOD_PARAM) == "Cambridge Surprise Minor" && m->typedReads(6) == 0, "one that is not a method is not offered: the top of METHOD is " + text(Belhring::METHOD_PARAM));

	// A calling: Grandsire Doubles to all 120.
	fresh();
	set(Belhring::BELLS_PARAM, 5.f);
	method(2, 4);
	m->setCalling("pbpbps");
	clocked();
	press(Belhring::GO_PARAM);
	{
		long guard = 0;
		while (rises[Belhring::ROUNDS_OUTPUT] == 0 && guard++ < 100L * 5 * 140)
			step();
		check(ring.methodName() == "Grandsire Doubles" && ring.lastTouch() == 120 && leastTrue == 10.f, string::f("%s with the calling pbpbps: all 120, and true (%ld rows)", ring.methodName().c_str(), ring.lastTouch()));
	}
	// And one that is false.
	fresh();
	method(1, 7);
	m->setCalling("bs");
	clocked();
	press(Belhring::GO_PARAM);
	rows(60);
	check(leastTrue == 0.f && m->lights[Belhring::FALSE_LIGHT].getBrightness() == 1.f, "Plain Bob Minor called bob, single: TRUE falls and the light by it comes on");

	// Stand when it comes round.
	fresh();
	m->standAtRounds = true;
	clocked();
	press(Belhring::GO_PARAM);
	rows(20);
	check(!m->goOn && ring.standing() && rowNow() == "123456", "\"Stand when it comes round\": after the twelve rows of plain hunt, GO is off and it is in rounds");

	// The ring's own notes.
	fresh();
	m->inputs[Belhring::RING_INPUT].channels = 6;
	for (int i = 0; i < 6; i++)
		m->inputs[Belhring::RING_INPUT].setVoltage(0.3f * (float) i - 0.5f, i);
	plug(Belhring::VOCT_INPUT, 1.f);
	run(12000 * 6);
	{
		bool own = notes.size() == 6;
		for (size_t i = 0; i < notes.size() && own; i++)
			own = std::fabs(notes[i] - (0.3f * (float) i - 0.5f + 1.f)) < 1e-4f;
		check(own, "a polyphonic cable at RING gives the bells their notes, the first channel the treble's, with V/OCT added");
	}

	// A patch keeps it.
	fresh();
	m->setTyped("Mine", "x16x14,12", "14", "");
	m->setCalling("ppb");
	m->goOn = true;
	m->standAtRounds = true;
	{
		json_t* saved = m->dataToJson();
		m->onReset();
		const bool cleared = m->typedNotation.empty() && m->callingText.empty() && !m->goOn && !m->standAtRounds;
		m->dataFromJson(saved);
		json_decref(saved);
		check(cleared && m->typedName == "Mine" && m->typedNotation == "x16x14,12" && m->typedBob == "14" && m->callingText == "ppb" && m->goOn && m->standAtRounds, "a patch keeps GO, the typed method, the calling and the menu's choice; Initialize clears them");
	}

	// Every knob and jack at its ends.
	finite = true;
	most = 0.f;
	for (int round = 0; round < 6; round++) {
		fresh();
		for (int p = 0; p < Belhring::PARAMS_LEN; p++)
			set(p, (round + p) % 2 ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		for (int i = 0; i < Belhring::INPUTS_LEN; i++)
			plug(i, (round + i) % 3 == 0 ? 10.f : ((round + i) % 3 == 1 ? -10.f : 5.f));
		m->inputs[Belhring::RING_INPUT].channels = round % 2 ? 16 : 1;
		for (int c = 0; c < 16; c++)
			m->inputs[Belhring::RING_INPUT].setVoltage(c % 2 ? 12.f : -12.f, c);
		m->setCalling(round % 2 ? "bsbbs" : "");
		every = round % 3 ? 37 : 0;
		for (long i = 0; i < 96000; i++) {
			if (i % 4000 == 0)
				m->inputs[Belhring::SWAP_INPUT].setVoltage((i / 4000) % 2 ? 10.f : 0.f);
			step();
		}
	}
	check(finite && most <= 10.f, string::f("every knob and jack at its ends: every output a number, none over 10 V (%.1f V)", most));

	// leave it as it came
	fresh();
	for (int o = 0; o < Belhring::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelBelhring = createModel<Belhring, BelhringWidget>("Belhring");
