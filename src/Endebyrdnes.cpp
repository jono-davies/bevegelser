// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Endebyrdnes: a sixteen-step note sequencer drawn as a grid, one note per
// step, with a lane underneath for each step's velocity, gate length and
// probability. The sequencing itself is in src/seq (no Rack code there).
//
// It holds eight such patterns. Alone it plays one of them; the Endebyrdnes
// Expander, further down this file, is the buttons and jacks that choose
// among them and chain them.
#include "plugin.hpp"
#include "seq/Endebyrdnes.hpp"

using namespace endeb;

// What the expander sends Endebyrdnes, every sample.
struct EndebControls {
	uint32_t serial = 0;
	int press = -1;          // a pattern's button was pressed this sample
	bool prev = false, next = false; // a trigger came at PREV or NEXT this sample
	bool chain = false;      // CHAIN is on
	int last = MAX_PATTERNS; // LAST: how many patterns the chain has
	bool cv = false;         // a cable is in PATTERN
	int cvPattern = 0;       // and the pattern its voltage chooses
};

// And what Endebyrdnes sends back.
struct EndebStatus {
	uint32_t serial = 0;
	int shown = 0, playing = 0, waiting = -1;
	bool started = false;    // a step has played since the last reset
	bool chain = false;
	uint8_t filled = 0;      // a bit for each pattern that has notes in it
	bool end = false, chainEnd = false; // a pattern, or the chain, ended on this sample
};

struct Endebyrdnes : Module {
	enum ParamId { RUN_PARAM, STEPS_PARAM, GATE_PARAM, MODE_PARAM, ROOT_PARAM, SCALE_PARAM, RATE_PARAM, PARAMS_LEN };
	enum InputId { CLOCK_INPUT, RESET_INPUT, RUN_INPUT, RATE_INPUT, STEPS_INPUT, GATE_INPUT, INPUTS_LEN };
	enum OutputId { PITCH_OUTPUT, GATE_OUTPUT, TRIG_OUTPUT, VEL_OUTPUT, OUTPUTS_LEN };
	enum LightId { RUN_LIGHT, LIGHTS_LEN };
	enum Lane { LANE_VEL, LANE_GATE, LANE_PROB, LANE_RATCHET, LANE_RATCHET_PROB, NUM_LANES };

	Step patterns[MAX_PATTERNS][MAX_STEPS];
	int shown = 0;   // the pattern the grid shows and every edit goes into
	int chosen = 0;  // the pattern chosen to play: the one playing, or the one waiting for it to end
	bool takeNow = false; // a newly chosen pattern takes over at the next step, not at the end of the one playing
	bool follow = false;  // the pattern on show follows the one playing
	Step* view() { return patterns[shown]; }
	Player player;
	// the expander on the right, if there is one
	EndebControls controls[2];
	uint32_t seenControls = 0, statusSerial = 0;
	bool chainOn = false;    // as last heard from the expander
	int lastPlaying = 0;
	int fillDivider = 0;
	uint8_t filled = 0;
	int viewOctave = 4; // the octave the grid shows: its bottom row is this C
	int lane = LANE_VEL;
	ClockScaler scaler;
	// How the RUN input is read, as on Bevegelser. Automatic takes a clock
	// module's run output as it comes: a start pulse, start and stop pulses, or a gate.
	enum RunMode { RUN_AUTO, RUN_TRIGGER, RUN_GATE, RUN_START };
	int runMode = RUN_AUTO;
	float sinceStep = 1e9f;   // seconds since the clock last called for a step
	bool stepDropped = false; // that step was not played, because it was stopped
	dsp::SchmittTrigger clockTrigger, resetTrigger, runTrigger;
	bool wasRunning = true;
	int lastScale = -1, lastRoot = -1;

	Endebyrdnes() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(RUN_PARAM, 0.f, 1.f, 1.f, "Run", {"Stopped", "Running"});
		configParam(STEPS_PARAM, 1.f, MAX_STEPS, MAX_STEPS, "Sequence length", " steps");
		paramQuantities[STEPS_PARAM]->snapEnabled = true;
		configParam(GATE_PARAM, 0.f, 1.f, 0.5f, "Gate length", "% of a step", 0.f, 100.f);
		std::vector<std::string> modes, notes, scales;
		for (int i = 0; i < NUM_MODES; i++)
			modes.push_back(modeName(i));
		for (int i = 0; i < 12; i++)
			notes.push_back(noteName(i));
		for (int i = 0; i < NUM_SCALES; i++)
			scales.push_back(scaleName(i));
		configSwitch(MODE_PARAM, 0.f, NUM_MODES - 1, MODE_FORWARD, "Playback mode", modes);
		configSwitch(ROOT_PARAM, 0.f, 11.f, 0.f, "Root note", notes);
		configSwitch(SCALE_PARAM, 0.f, NUM_SCALES - 1, SCALE_CHROMATIC, "Scale", scales);
		std::vector<std::string> rates;
		for (int i = 0; i < NUM_RATES; i++)
			rates.push_back(rateName(i));
		configSwitch(RATE_PARAM, 0.f, NUM_RATES - 1, RATE_STRAIGHT, "Clock rate", rates);
		configInput(RUN_INPUT, "Run (a clock module's run output: pulse or gate; see the menu)");
		configInput(RATE_INPUT, "Clock rate CV (10 V is the knob's whole range)");
		configInput(STEPS_INPUT, "Sequence length CV (10 V is 15 steps)");
		configInput(GATE_INPUT, "Gate length CV (10 V is 100%)");
		configInput(CLOCK_INPUT, "Clock: each pulse plays the next step");
		configInput(RESET_INPUT, "Reset: the next clock plays the first step");
		configOutput(PITCH_OUTPUT, "Pitch (1 V/oct)");
		configOutput(GATE_OUTPUT, "Gate");
		configOutput(TRIG_OUTPUT, "Trigger");
		configOutput(VEL_OUTPUT, "Velocity (0 to 10 V)");
		player.rng.seed(random::u32());
		rightExpander.producerMessage = &controls[0];
		rightExpander.consumerMessage = &controls[1];
	}

	// An expander touching the right side, and not bypassed.
	Module* expander() {
		Module* e = rightExpander.module;
		return e && e->model == modelEndebyrdnesExpander && !e->isBypassed() ? e : NULL;
	}
	bool isEmpty(int p) const {
		for (const Step& s : patterns[p])
			if (s.active)
				return false;
		return true;
	}
	// The pattern to show and to play, as a press of its button.
	void choosePattern(int p) { shown = chosen = clamp(p, 0, MAX_PATTERNS - 1); }
	void copyPattern(int from, int to) {
		if (from == to)
			return;
		for (int i = 0; i < MAX_STEPS; i++)
			patterns[to][i] = patterns[from][i];
	}
	void clearPattern(int p) {
		for (Step& s : patterns[p]) {
			s.active = false;
			s.accCount = 0;
		}
	}

	int length() { return clamp((int) std::round(params[STEPS_PARAM].getValue() + inputs[STEPS_INPUT].getVoltage() * 1.5f), 1, MAX_STEPS); }
	float gateLength() { return clamp(params[GATE_PARAM].getValue() + inputs[GATE_INPUT].getVoltage() / 10.f, 0.f, 1.f); }
	int rate() { return clamp((int) std::round(params[RATE_PARAM].getValue() + inputs[RATE_INPUT].getVoltage() * (NUM_RATES - 1) / 10.f), 0, NUM_RATES - 1); }
	bool isRunning() { return params[RUN_PARAM].getValue() > 0.5f; }
	void setRunning(bool run) { params[RUN_PARAM].setValue(run ? 1.f : 0.f); }
	// Running, but the clock it follows has stopped.
	bool isWaiting() { return isRunning() && inputs[CLOCK_INPUT].isConnected() && scaler.stalled(); }
	int mode() { return clamp((int) std::round(params[MODE_PARAM].getValue()), 0, NUM_MODES - 1); }
	int root() { return clamp((int) std::round(params[ROOT_PARAM].getValue()), 0, 11); }
	int scale() { return clamp((int) std::round(params[SCALE_PARAM].getValue()), 0, NUM_SCALES - 1); }

	void clearSequence() { clearPattern(shown); }
	void resetStepProperties() {
		for (Step& s : patterns[shown]) {
			Step fresh;
			s.vel = fresh.vel;
			s.gate = fresh.gate;
			s.prob = fresh.prob;
			s.ratchet = fresh.ratchet;
			s.ratchetProb = fresh.ratchetProb;
			s.ratchetEvery = fresh.ratchetEvery;
		}
	}

	void onReset() override {
		for (auto& pattern : patterns)
			for (Step& s : pattern)
				s = Step();
		shown = chosen = 0;
		takeNow = follow = false;
		chainOn = false;
		lastPlaying = 0;
		viewOctave = 4;
		lane = LANE_VEL;
		player = Player();
		scaler = ClockScaler();
		runMode = RUN_AUTO;
		player.rng.seed(random::u32());
	}

	void onRandomize() override {
		// A pattern inside the octave on show, in the scale, most steps playing. It goes into the pattern on show.
		for (Step& s : patterns[shown]) {
			s.active = random::uniform() < 0.7f;
			s.note = scaleNoteAt((int) (random::uniform() * GRID_ROWS) % GRID_ROWS, viewOctave, scale(), root());
			s.vel = 0.4f + 0.6f * random::uniform();
			s.gate = 1.f;
			s.prob = 1.f;
			s.ratchet = 1;
			s.ratchetProb = 1.f;
			s.ratchetEvery = 1;
			s.accCount = 0;
		}
	}

	// Changing the scale or root moves every note onto it, for good.
	void snapAll() {
		for (auto& pattern : patterns)
			for (Step& s : pattern)
				snapStep(s, scale(), root());
	}

	void process(const ProcessArgs& args) override {
		if (scale() != lastScale || root() != lastRoot) {
			lastScale = scale();
			lastRoot = root();
			snapAll();
		}
		if (inputs[RUN_INPUT].isConnected()) {
			bool wasHigh = runTrigger.isHigh();
			bool rose = runTrigger.process(inputs[RUN_INPUT].getVoltage(), 0.1f, 1.f);
			bool high = runTrigger.isHigh();
			if (runMode == RUN_GATE) {
				if (high != wasHigh)
					setRunning(high);
			}
			else if (runMode == RUN_START) {
				if (rose)
					setRunning(true);
			}
			else if (runMode == RUN_TRIGGER) {
				if (rose)
					setRunning(!isRunning());
			}
			else if (rose) {
				// Automatic: stopped, start. Running with the clock ticking, stop.
				// "Running" but the clock had stopped: this edge is the clock
				// module starting again, so carry on.
				bool restarting = inputs[CLOCK_INPUT].isConnected() && scaler.justStarted();
				if (!isRunning())
					setRunning(true);
				else if (!restarting)
					setRunning(false);
			}
		}
		bool running = isRunning();
		// The expander's buttons, knob and jacks, a sample old. A message is acted on once.
		Module* exp = expander();
		bool chain = false, cv = false;
		int last = MAX_PATTERNS, cvPattern = 0;
		if (exp) {
			const EndebControls* c = (const EndebControls*) rightExpander.consumerMessage;
			chain = c->chain;
			last = clamp(c->last, 2, MAX_PATTERNS);
			cv = c->cv && !chain;
			cvPattern = clamp(c->cvPattern, 0, MAX_PATTERNS - 1);
			if (c->serial != seenControls) {
				seenControls = c->serial;
				if (c->press >= 0)
					choosePattern(c->press);
				// PREV and NEXT are a press of the button before or after; a cable at PATTERN, or the chain, decides instead
				if (!chain && !cv && c->next != c->prev)
					choosePattern((chosen + (c->next ? 1 : MAX_PATTERNS - 1)) % MAX_PATTERNS);
			}
		}
		chainOn = chain;
		// The clock, divided or multiplied, is what steps the sequence. It is
		// followed while stopped too, so a restart falls in with it.
		bool step = scaler.process(args.sampleTime);
		if (clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 1.f))
			step = scaler.clock(rate()) || step;
		if (sinceStep < 100.f)
			sinceStep += args.sampleTime;
		// A clock module starting sends its first clock, its reset and its run
		// together, in any order. Whichever way round, that first clock is step one.
		if (running && !wasRunning && stepDropped
		    && (sinceStep < 1e-3f || (!scaler.stalled() && scaler.stallEndAge < START_WINDOW && sinceStep <= scaler.stallEndAge + 1e-3f)))
			step = true; // the step that came just before the start
		if (resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f)) {
			bool recent = sinceStep < 1e-3f; // a step within the last millisecond belongs after the reset
			player.reset();
			scaler.reset();
			if (exp)
				chosen = 0; // with the expander, back to the first pattern
			if (recent)
				step = scaler.begin(rate()) || step;
		}
		if (step) {
			sinceStep = 0.f;
			stepDropped = !running;
		}
		// Out of a chain, the pattern chosen waits for the one playing to end,
		// unless the menu says otherwise or nothing is playing.
		if (!chain)
			player.choose(cv ? cvPattern : chosen, takeNow || !running || isWaiting());
		bool ended = false, chainEnded = false;
		if (running && step) {
			player.clockPatterns(patterns, length(), mode(), scale(), root(), gateLength(), chain, last);
			ended = player.ended;
			chainEnded = player.chainEnded;
		}
		if (!running && wasRunning)
			player.stop();
		wasRunning = running;
		player.process(args.sampleTime);
		if (player.pattern != lastPlaying) {
			lastPlaying = player.pattern;
			if (follow)
				shown = player.pattern;
		}
		if (++fillDivider >= 64) {
			fillDivider = 0;
			uint8_t f = 0;
			for (int p = 0; p < MAX_PATTERNS; p++)
				if (!isEmpty(p))
					f |= (uint8_t) (1 << p);
			filled = f;
		}
		if (exp) {
			if (EndebStatus* st = (EndebStatus*) exp->leftExpander.producerMessage) {
				st->serial = ++statusSerial;
				st->shown = shown;
				st->playing = player.pattern;
				st->waiting = chain ? -1 : player.waiting;
				st->started = player.current >= 0;
				st->chain = chain;
				st->filled = filled;
				st->end = ended;
				st->chainEnd = chainEnded;
				exp->leftExpander.requestMessageFlip();
			}
		}

		outputs[PITCH_OUTPUT].setVoltage(player.pitch);
		outputs[GATE_OUTPUT].setVoltage(player.gate ? 10.f : 0.f);
		outputs[TRIG_OUTPUT].setVoltage(player.trigger() ? 10.f : 0.f);
		outputs[VEL_OUTPUT].setVoltage(player.vel);
		lights[RUN_LIGHT].setBrightness(running ? (isWaiting() ? 0.25f : 1.f) : 0.f); // dim while its clock is stopped
	}

	static json_t* stepToJson(const Step& s) {
		json_t* j = json_object();
		json_object_set_new(j, "active", json_boolean(s.active));
		json_object_set_new(j, "note", json_integer(s.note));
		json_object_set_new(j, "vel", json_real(s.vel));
		json_object_set_new(j, "gate", json_real(s.gate));
		json_object_set_new(j, "prob", json_real(s.prob));
		json_object_set_new(j, "ratchet", json_integer(s.ratchet));
		json_object_set_new(j, "ratchetProb", json_real(s.ratchetProb));
		json_object_set_new(j, "ratchetEvery", json_integer(s.ratchetEvery));
		json_t* acc = json_array();
		for (int k = 0; k < s.accCount && k < MAX_ACC; k++)
			json_array_append_new(acc, json_integer(s.acc[k]));
		json_object_set_new(j, "acc", acc);
		return j;
	}
	static Step stepFromJson(json_t* j) {
		Step s;
		s.active = json_is_true(json_object_get(j, "active"));
		json_t* v = json_object_get(j, "note");
		if (json_is_integer(v))
			s.note = clamp((int) json_integer_value(v), 0, MAX_NOTE);
		if ((v = json_object_get(j, "vel")) && json_is_number(v))
			s.vel = clamp((float) json_number_value(v), 0.f, 1.f);
		if ((v = json_object_get(j, "gate")) && json_is_number(v))
			s.gate = clamp((float) json_number_value(v), 0.f, 1.f);
		if ((v = json_object_get(j, "prob")) && json_is_number(v))
			s.prob = clamp((float) json_number_value(v), 0.f, 1.f);
		if ((v = json_object_get(j, "ratchet")) && json_is_integer(v))
			s.ratchet = clamp((int) json_integer_value(v), 1, MAX_RATCHET);
		if ((v = json_object_get(j, "ratchetProb")) && json_is_number(v))
			s.ratchetProb = clamp((float) json_number_value(v), 0.f, 1.f);
		if ((v = json_object_get(j, "ratchetEvery")) && json_is_integer(v))
			s.ratchetEvery = clamp((int) json_integer_value(v), 1, MAX_EVERY);
		if ((v = json_object_get(j, "acc")) && json_is_array(v))
			for (size_t k = 0; k < json_array_size(v); k++) {
				json_t* n = json_array_get(v, k);
				if (json_is_integer(n))
					toggleAcc(s, clamp((int) json_integer_value(n), 0, MAX_NOTE));
			}
		return s;
	}
	static json_t* patternToJson(const Step* steps) {
		json_t* arr = json_array();
		for (int i = 0; i < MAX_STEPS; i++)
			json_array_append_new(arr, stepToJson(steps[i]));
		return arr;
	}
	static void patternFromJson(json_t* arr, Step* steps) {
		for (int i = 0; i < MAX_STEPS; i++)
			steps[i] = i < (int) json_array_size(arr) ? stepFromJson(json_array_get(arr, i)) : Step();
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_t* all = json_array();
		for (int p = 0; p < MAX_PATTERNS; p++)
			json_array_append_new(all, patternToJson(patterns[p]));
		json_object_set_new(root, "patterns", all);
		// the first pattern again, where a build from before there were eight looks for it
		json_object_set_new(root, "steps", patternToJson(patterns[0]));
		json_object_set_new(root, "shown", json_integer(shown));
		json_object_set_new(root, "chosen", json_integer(chosen));
		json_object_set_new(root, "playing", json_integer(player.pattern));
		json_object_set_new(root, "played", json_integer(player.played));
		json_object_set_new(root, "takeNow", json_boolean(takeNow));
		json_object_set_new(root, "follow", json_boolean(follow));
		json_object_set_new(root, "viewOctave", json_integer(viewOctave));
		json_object_set_new(root, "lane", json_integer(lane));
		json_object_set_new(root, "runMode", json_integer(runMode));
		json_object_set_new(root, "currentStep", json_integer(player.current));
		json_object_set_new(root, "pingDir", json_integer(player.pingDir));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* all = json_object_get(root, "patterns");
		json_t* arr = json_object_get(root, "steps");
		if (json_is_array(all)) {
			for (int p = 0; p < MAX_PATTERNS; p++) {
				json_t* one = json_array_get(all, p);
				if (json_is_array(one))
					patternFromJson(one, patterns[p]);
				else
					for (Step& s : patterns[p])
						s = Step();
			}
		}
		else if (json_is_array(arr)) {
			// from before there were eight: its sequence is the first pattern, and the rest are empty
			patternFromJson(arr, patterns[0]);
			for (int p = 1; p < MAX_PATTERNS; p++)
				for (Step& s : patterns[p])
					s = Step();
			shown = chosen = 0;
			player.pattern = 0;
			player.waiting = -1;
		}
		json_t* v = json_object_get(root, "viewOctave");
		if (json_is_integer(v))
			viewOctave = clamp((int) json_integer_value(v), MIN_OCTAVE, MAX_OCTAVE);
		if ((v = json_object_get(root, "shown")) && json_is_integer(v))
			shown = clamp((int) json_integer_value(v), 0, MAX_PATTERNS - 1);
		if ((v = json_object_get(root, "chosen")) && json_is_integer(v))
			chosen = clamp((int) json_integer_value(v), 0, MAX_PATTERNS - 1);
		if ((v = json_object_get(root, "playing")) && json_is_integer(v)) {
			player.pattern = clamp((int) json_integer_value(v), 0, MAX_PATTERNS - 1);
			lastPlaying = player.pattern;
		}
		if ((v = json_object_get(root, "played")) && json_is_integer(v))
			player.played = clamp((int) json_integer_value(v), 0, MAX_STEPS);
		if ((v = json_object_get(root, "takeNow")))
			takeNow = json_is_true(v);
		if ((v = json_object_get(root, "follow")))
			follow = json_is_true(v);
		if ((v = json_object_get(root, "runMode")) && json_is_integer(v))
			runMode = clamp((int) json_integer_value(v), 0, 3);
		if ((v = json_object_get(root, "lane")) && json_is_integer(v))
			lane = clamp((int) json_integer_value(v), 0, NUM_LANES - 1);
		if ((v = json_object_get(root, "currentStep")) && json_is_integer(v)) {
			player.current = clamp((int) json_integer_value(v), -1, MAX_STEPS - 1);
			player.restart = player.current < 0;
		}
		if ((v = json_object_get(root, "pingDir")) && json_is_integer(v))
			player.pingDir = json_integer_value(v) < 0 ? -1 : 1;
	}
};

// ---------------------------------------------------------------- widget

namespace {

const NVGcolor BONE = nvgRGB(0xd8, 0xd3, 0xc6);
const NVGcolor ASH = nvgRGB(0x7a, 0x76, 0x6c);
const NVGcolor BLOOD = nvgRGB(0xe0, 0x1c, 0x26);
const NVGcolor EDGE = nvgRGB(0x3a, 0x38, 0x32);
const NVGcolor INK = nvgRGB(0x0b, 0x0b, 0x0b);

template <typename TBase = GrayModuleLightWidget>
struct TEBloodLight : TBase {
	TEBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 420 by 380).
const float LEFT = 14.f, WIDTH = 392.f;
const float HEAD_Y = 36.f, HEAD_H = 16.f;
const float GRID_Y = 58.f, GRID_H = 162.f;
const float TAB_Y = 226.f, TAB_H = 14.f, TAB_W = 46.f;
const float LANE_Y = 244.f, LANE_H = 30.f;
const float ROW_KNOB = 310.f, ROW_IO = 349.f; // controls, and under them the jacks
const float X_CLOCK = 30.f, X_RESET = 66.f, X_RUN = 106.f, X_RATE = 146.f, X_STEPS = 186.f, X_GATE = 226.f;
const float COL_W = WIDTH / MAX_STEPS, ROW_H = GRID_H / 12.f;
const float LANDSCAPE_STRENGTH = 0.12f; // how visible the picture behind the grid is, 0 to 1

int fontHandle() {
	std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
	return font ? font->handle : -1;
}

// The pattern shown in the module browser, where there is no module.
const int DEMO_NOTES[MAX_STEPS] = {48, -1, 51, -1, 55, 53, -1, 58, 48, -1, 55, -1, 51, 58, 55, 53};
const int DEMO_RATCHETS[MAX_STEPS] = {1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 3, 1, 1, 1, 1, 4};

// Remembers the module's state before an edit, and files the change for undo after it.
struct EditScope {
	Endebyrdnes* module;
	json_t* before;
	std::string name;
	EditScope(Endebyrdnes* m, std::string n) : module(m), before(m ? m->toJson() : NULL), name(n) {}
	void finish() {
		if (!module || !before)
			return;
		history::ModuleChange* h = new history::ModuleChange;
		h->name = name;
		h->moduleId = module->id;
		h->oldModuleJ = before;
		h->newModuleJ = module->toJson();
		before = NULL;
		if (json_equal(h->oldModuleJ, h->newModuleJ))
			delete h;
		else
			APP->history->push(h);
	}
	~EditScope() {
		if (before)
			json_decref(before);
	}
};

// A widget you press and drag across, which is told each position.
struct DragSurface : OpaqueWidget {
	Endebyrdnes* module = NULL;
	Vec at;
	EditScope* edit = NULL;
	virtual void press(Vec pos, int button) {}
	virtual void drag(Vec pos) {}
	virtual const char* editName() { return "edit steps"; }

	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && (e.button == GLFW_MOUSE_BUTTON_LEFT || e.button == GLFW_MOUSE_BUTTON_RIGHT) && module) {
			at = e.pos;
			if (edit)
				delete edit;
			edit = new EditScope(module, editName());
			press(e.pos, e.button);
			e.consume(this);
			if (e.button == GLFW_MOUSE_BUTTON_RIGHT) {
				edit->finish();
				delete edit;
				edit = NULL;
			}
		}
	}
	void onDragMove(const DragMoveEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT || !module || !edit)
			return;
		at = at.plus(e.mouseDelta.div(getAbsoluteZoom()));
		drag(at);
	}
	void onDragEnd(const DragEndEvent& e) override {
		if (edit) {
			edit->finish();
			delete edit;
			edit = NULL;
		}
	}
	~DragSurface() {
		if (edit)
			delete edit;
	}
};

// The colour of ratchets that are only a chance: a muted red, darker the less likely.
NVGcolor maybeColour(float chance) {
	float t = clamp(chance, 0.f, 1.f);
	return nvgRGB((int) (0x6a + t * (0xc8 - 0x6a)), (int) (0x1c + t * (0x3a - 0x1c)), (int) (0x1e + t * (0x3c - 0x1e)));
}

// One of a step's 0-to-1 settings, for a slider in the step's menu.
struct StepQuantity : Quantity {
	Endebyrdnes* module = NULL;
	int step = 0;
	int field = 0; // 0 velocity, 1 gate, 2 probability, 3 ratchet probability
	float& ref() {
		Step& s = module->view()[step];
		return field == 1 ? s.gate : (field == 2 ? s.prob : (field == 3 ? s.ratchetProb : s.vel));
	}
	void setValue(float v) override { ref() = clamp(v, 0.f, 1.f); }
	float getValue() override { return ref(); }
	float getMinValue() override { return 0.f; }
	float getMaxValue() override { return 1.f; }
	float getDefaultValue() override { return field == 0 ? Step().vel : 1.f; }
	float getDisplayValue() override { return getValue() * 100.f; }
	void setDisplayValue(float v) override { setValue(v / 100.f); }
	int getDisplayPrecision() override { return 3; }
	std::string getLabel() override { return field == 1 ? "Gate" : (field == 2 ? "Probability" : (field == 3 ? "Ratchet probability" : "Velocity")); }
	std::string getUnit() override { return "%"; }
};

struct StepSlider : ui::Slider {
	StepSlider(Endebyrdnes* module, int step, int field) {
		StepQuantity* q = new StepQuantity;
		q->module = module;
		q->step = step;
		q->field = field;
		quantity = q;
		box.size.x = 190.f;
	}
	~StepSlider() { delete quantity; }
};

// Sits unseen in a step's menu: when the menu closes, whatever was changed
// through it is filed as one edit for undo.
struct MenuEdit : Widget {
	EditScope* edit = NULL;
	~MenuEdit() {
		if (edit) {
			if (APP->history)
				edit->finish();
			delete edit;
		}
	}
};

void openStepMenu(Endebyrdnes* module, int step) {
	ui::Menu* menu = createMenu();
	MenuEdit* holder = new MenuEdit;
	holder->edit = new EditScope(module, "edit step");
	holder->box.size = Vec(0.f, 0.f);
	menu->addChild(holder);
	menu->addChild(createMenuLabel(string::f("Step %d", step + 1)));
	std::vector<std::string> hits;
	hits.push_back("Off");
	for (int i = 2; i <= MAX_RATCHET; i++)
		hits.push_back(string::f("%d in the step", i));
	menu->addChild(createIndexSubmenuItem("Ratchet", hits,
		[=]() { return (size_t) (module->view()[step].ratchet - 1); },
		[=](size_t i) { module->view()[step].ratchet = clamp((int) i + 1, 1, MAX_RATCHET); }));
	static const int everies[] = {1, 2, 3, 4, 6, 8, 12, 16};
	menu->addChild(createSubmenuItem("Ratchet on", module->view()[step].ratchetEvery <= 1 ? "every pass" : string::f("every %d passes", module->view()[step].ratchetEvery), [=](ui::Menu* sub) {
		for (int n : everies)
			sub->addChild(createCheckMenuItem(n == 1 ? "Every pass" : string::f("Every %d passes (the last of each %d)", n, n), "",
				[=]() { return module->view()[step].ratchetEvery == n; },
				[=]() { module->view()[step].ratchetEvery = n; }));
	}));
	menu->addChild(new StepSlider(module, step, 3));
	for (int field = 0; field < 3; field++)
		menu->addChild(new StepSlider(module, step, field));
	menu->addChild(new MenuSeparator);
	menu->addChild(createMenuItem("Reset this step's settings", "", [=]() {
		Step fresh, &s = module->view()[step];
		s.vel = fresh.vel;
		s.gate = fresh.gate;
		s.prob = fresh.prob;
		s.ratchet = fresh.ratchet;
		s.ratchetProb = fresh.ratchetProb;
		s.ratchetEvery = fresh.ratchetEvery;
	}));
	menu->addChild(createMenuItem("Clear accumulator notes", string::f("%d", module->view()[step].accCount), [=]() { module->view()[step].accCount = 0; }, module->view()[step].accCount == 0));
	menu->addChild(createMenuItem("Remove note", "", [=]() {
		module->view()[step].active = false;
		module->view()[step].accCount = 0;
	}, !module->view()[step].active));
}

struct GridDisplay : DragSurface {
	bool erasing = false;
	const char* editName() override { return "edit notes"; }

	int column(Vec pos) { return clamp((int) (pos.x / COL_W), 0, MAX_STEPS - 1); }
	int noteAt(Vec pos) {
		int row = clamp((int) (pos.y / ROW_H), 0, 11);
		return scaleNoteAt(11 - row, module->viewOctave, module->scale(), module->root()); // rows are the scale's notes
	}
	void press(Vec pos, int button) override {
		Step& s = module->view()[column(pos)];
		// a square outside the scale stands for the nearest note in it
		int note = snapToScale(noteAt(pos), module->scale(), module->root());
		if (button == GLFW_MOUSE_BUTTON_RIGHT) {
			// On another square of a column that has a note: that square joins
			// (or leaves) the step's accumulator. On the note itself, or in an
			// empty column: the step's menu.
			if (s.active && note != s.note)
				toggleAcc(s, note);
			else
				openStepMenu(module, column(pos));
			return;
		}
		// Clicking a note removes it; clicking anywhere else puts the step's note there.
		erasing = s.active && s.note == note;
		if (erasing) {
			s.active = false;
			s.accCount = 0;
		}
		else {
			s.active = true;
			s.note = note;
			removeAcc(s, note);
		}
	}
	void drag(Vec pos) override {
		if (pos.x < 0.f || pos.x >= box.size.x)
			return;
		Step& s = module->view()[column(pos)];
		if (erasing) {
			s.active = false;
			s.accCount = 0;
		}
		else {
			s.active = true;
			s.note = snapToScale(noteAt(pos), module->scale(), module->root());
			removeAcc(s, s.note);
		}
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		int length = MAX_STEPS, scale = SCALE_MINOR_PENTATONIC, root = 0, octave = 4, playing = -1;
		bool running = true;
		if (module) {
			length = module->length();
			scale = module->scale();
			root = module->root();
			octave = module->viewOctave;
			playing = module->player.pattern == module->shown ? module->player.current : -1; // the playhead, when this pattern is the one playing
			running = module->isRunning();
		}
		nvgSave(vg);
		nvgScissor(vg, 0.f, 0.f, box.size.x, box.size.y);
		// rows: those in the scale a shade lighter, the root's lighter again
		for (int row = 0; row < 12; row++) {
			int note = scaleNoteAt(11 - row, octave, scale, root);
			bool in = inScale(note, scale, root);
			bool isRoot = ((note - root) % 12 + 12) % 12 == 0;
			nvgBeginPath(vg);
			nvgRect(vg, 0.f, row * ROW_H, box.size.x, ROW_H);
			(void) in; // every row is in the scale now
			nvgFillColor(vg, isRoot ? nvgRGB(0x1e, 0x1d, 0x1a) : nvgRGB(0x07, 0x07, 0x06));
			nvgFill(vg);
		}
		// the linoprint landscape, pale and very faint, behind the lines and notes
		std::shared_ptr<window::Image> land = APP->window->loadImage(asset::plugin(pluginInstance, "res/endebyrdnes-landscape.png"));
		if (land && land->handle >= 0) {
			nvgBeginPath(vg);
			nvgRect(vg, 0.f, 0.f, box.size.x, box.size.y);
			// the picture keeps its own shape (900 by 455) and sits on the bottom edge; the sky above is cut off
			float ph = box.size.x * 455.f / 900.f;
			nvgFillPaint(vg, nvgImagePattern(vg, 0.f, box.size.y - ph, box.size.x, ph, 0.f, land->handle, LANDSCAPE_STRENGTH));
			nvgFill(vg);
		}
		// the step being played
		if (playing >= 0 && playing < MAX_STEPS) {
			nvgBeginPath(vg);
			nvgRect(vg, playing * COL_W, 0.f, COL_W, box.size.y);
			nvgFillColor(vg, running ? nvgRGBA(0xe0, 0x1c, 0x26, 0x30) : nvgRGBA(0xd8, 0xd3, 0xc6, 0x14));
			nvgFill(vg);
		}
		// lines
		nvgStrokeWidth(vg, 1.f);
		for (int c = 1; c < MAX_STEPS; c++) {
			nvgBeginPath(vg);
			nvgMoveTo(vg, std::round(c * COL_W) + 0.5f, 0.f);
			nvgLineTo(vg, std::round(c * COL_W) + 0.5f, box.size.y);
			nvgStrokeColor(vg, c % 4 == 0 ? nvgRGB(0x3a, 0x38, 0x32) : nvgRGB(0x1f, 0x1e, 0x1b));
			nvgStroke(vg);
		}
		for (int r = 1; r < 12; r++) {
			nvgBeginPath(vg);
			nvgMoveTo(vg, 0.f, std::round(r * ROW_H) + 0.5f);
			nvgLineTo(vg, box.size.x, std::round(r * ROW_H) + 0.5f);
			nvgStrokeColor(vg, nvgRGB(0x1f, 0x1e, 0x1b));
			nvgStroke(vg);
		}
		// notes
		for (int c = 0; c < MAX_STEPS; c++) {
			bool active;
			int note;
			float prob = 1.f;
			int hits = 1;
			float chance = 1.f; // of the ratchet happening
			if (module) {
				active = module->view()[c].active;
				note = module->view()[c].note;
				prob = module->view()[c].prob;
				hits = clamp(module->view()[c].ratchet, 1, MAX_RATCHET);
				chance = module->view()[c].ratchetProb;
			}
			else {
				active = DEMO_NOTES[c] >= 0;
				note = DEMO_NOTES[c];
				hits = DEMO_RATCHETS[c];
				chance = c == 10 ? 0.5f : 1.f;
			}
			if (!active)
				continue;
			// Accumulator notes: smaller and dimmer than the step's own note. The one
			// due on the next pass is bright, and the one sounding is red.
			bool playedOwn = true;
			{
				Step demo;
				if (c == 8) {
					demo.note = DEMO_NOTES[c];
					toggleAcc(demo, 51);
					toggleAcc(demo, 55);
				}
				const Step& st = module ? module->view()[c] : demo;
				int n = 1 + clamp(st.accCount, 0, MAX_ACC);
				int passes = module ? module->player.passes[module->shown][c] : 0;
				int played = ((passes - 1) % n + n) % n, next = passes % n;
				bool sounding = c == playing && running;
				playedOwn = played == 0;
				for (int k = 1; k < n; k++) {
					int r = scaleRow(stepNote(st, k), octave, scale, root);
					if (r < 0 || r >= 12)
						continue;
					NVGcolor ac = (sounding && k == played) ? BLOOD : ((k == next && !sounding) ? BONE : nvgRGB(0x7a, 0x76, 0x6c));
					if (c >= length)
						ac = nvgRGB(0x3a, 0x38, 0x32);
					nvgBeginPath(vg);
					nvgRoundedRect(vg, c * COL_W + 6.5f, (11 - r) * ROW_H + 4.5f, COL_W - 12.f, ROW_H - 8.f, 1.5f);
					nvgFillColor(vg, ac);
					nvgFill(vg);
				}
			}
			bool now = c == playing && running && playedOwn;
			NVGcolor col = now ? BLOOD : BONE;
			if (c >= length)
				col = nvgRGB(0x4a, 0x48, 0x42); // past the end of the sequence
			int rel = scaleRow(note, octave, scale, root);
			float x = c * COL_W + 2.5f, w = COL_W - 4.f;
			if (rel >= 0 && rel < 12) {
				float y = (11 - rel) * ROW_H + 2.5f;
				// a ratcheted step is drawn cut into as many pieces as it sounds
				// The first piece is the note that always sounds; when the ratchet is
				// only a chance, the rest are drawn in red, deeper the less likely.
				float gap = hits > 4 ? 1.f : 1.5f, piece = (w - gap * (hits - 1)) / hits;
				for (int pass = 0; pass < 2; pass++) {
					if (pass == 1 && hits == 1)
						break;
					NVGcolor pc = col;
					if (pass == 1 && chance < 1.f && c < length)
						pc = maybeColour(chance);
					nvgBeginPath(vg);
					for (int k = pass; k < (pass == 0 ? 1 : hits); k++)
						nvgRoundedRect(vg, x + k * (piece + gap), y, piece, ROW_H - 4.f, hits > 1 ? 1.f : 2.f);
					if (prob < 1.f) {
						// a step that may not play is drawn hollow
						nvgStrokeColor(vg, pc);
						nvgStrokeWidth(vg, hits > 1 ? 1.f : 1.5f);
						nvgStroke(vg);
					}
					else {
						nvgFillColor(vg, pc);
						nvgFill(vg);
					}
				}
			}
			else {
				// the note is in another octave: a small arrow at the edge it lies beyond
				float cx = x + w / 2.f, y = rel >= 12 ? 3.f : box.size.y - 3.f, d = rel >= 12 ? 5.f : -5.f;
				nvgBeginPath(vg);
				nvgMoveTo(vg, cx, y);
				nvgLineTo(vg, cx - 4.f, y + d);
				nvgLineTo(vg, cx + 4.f, y + d);
				nvgClosePath(vg);
				nvgFillColor(vg, col);
				nvgFill(vg);
			}
		}
		// past the end of the sequence
		if (length < MAX_STEPS) {
			nvgBeginPath(vg);
			nvgRect(vg, length * COL_W, 0.f, box.size.x - length * COL_W, box.size.y);
			nvgFillColor(vg, nvgRGBA(0, 0, 0, 0x90));
			nvgFill(vg);
		}
		// Which pattern this is, in the top corner, and which is playing when that is
		// another. Not said while the first pattern is the only one in use.
		if (module && (module->expander() || module->shown != 0 || module->player.pattern != 0 || (module->filled & 0xfe))) {
			int font = fontHandle();
			if (font >= 0) {
				nvgFontFaceId(vg, font);
				nvgFontSize(vg, 6.4f);
				nvgTextLetterSpacing(vg, 1.5f);
				nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
				float x = box.size.x - 5.f;
				const int at = module->player.pattern;
				std::string text = string::f("PLAYING %d", at + 1), name = string::f("PATTERN %d", module->shown + 1);
				float bounds[4];
				// a dark backing, so that it reads over notes in the top row
				nvgTextBounds(vg, x, 5.f, (at != module->shown ? name + "  " + text : name).c_str(), NULL, bounds);
				nvgBeginPath(vg);
				nvgRect(vg, bounds[0] - 5.f, 0.f, box.size.x - bounds[0] + 5.f, ROW_H);
				nvgFillColor(vg, nvgRGBA(0, 0, 0, 0xb0));
				nvgFill(vg);
				if (at != module->shown) {
					nvgTextBounds(vg, x, 5.f, text.c_str(), NULL, bounds);
					nvgFillColor(vg, BLOOD);
					nvgText(vg, x, 5.f, text.c_str(), NULL);
					x = bounds[0] - 8.f;
				}
				nvgFillColor(vg, BONE);
				nvgText(vg, x, 5.f, name.c_str(), NULL);
			}
		}
		nvgResetScissor(vg);
		nvgRestore(vg);
	}
};

struct LaneDisplay : DragSurface {
	const char* editName() override { return "edit step lane"; }

	bool ratchets() { return module && module->lane == Endebyrdnes::LANE_RATCHET; }
	float& value(Step& s) {
		if (module->lane == Endebyrdnes::LANE_RATCHET_PROB)
			return s.ratchetProb;
		return module->lane == Endebyrdnes::LANE_GATE ? s.gate : (module->lane == Endebyrdnes::LANE_PROB ? s.prob : s.vel);
	}
	void set(Vec pos) {
		if (pos.x < 0.f || pos.x >= box.size.x)
			return;
		Step& s = module->view()[clamp((int) (pos.x / COL_W), 0, MAX_STEPS - 1)];
		float v = clamp(1.f - (pos.y - 2.f) / (box.size.y - 4.f), 0.f, 1.f);
		if (ratchets()) {
			s.ratchet = clamp((int) std::ceil(v * MAX_RATCHET), 1, MAX_RATCHET);
			return;
		}
		value(s) = v > 0.97f ? 1.f : (v < 0.03f ? 0.f : v);
	}
	void press(Vec pos, int button) override {
		if (button == GLFW_MOUSE_BUTTON_RIGHT) {
			// back to what a fresh step has
			Step& s = module->view()[clamp((int) (pos.x / COL_W), 0, MAX_STEPS - 1)];
			Step fresh;
			if (ratchets())
				s.ratchet = fresh.ratchet;
			else
				value(s) = module->lane == Endebyrdnes::LANE_VEL ? fresh.vel : 1.f;
			return;
		}
		set(pos);
	}
	void drag(Vec pos) override { set(pos); }

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		int length = module ? module->length() : MAX_STEPS;
		int playing = module && module->player.pattern == module->shown ? module->player.current : -1;
		bool running = !module || module->isRunning();
		for (int c = 0; c < MAX_STEPS; c++) {
			float v = 0.8f;
			bool active = true;
			int hits = 0; // above 0 on the ratchet lane: that many blocks
			if (module) {
				if (ratchets())
					hits = clamp(module->view()[c].ratchet, 1, MAX_RATCHET);
				else
					v = value(module->view()[c]);
				active = module->view()[c].active;
			}
			else {
				active = DEMO_NOTES[c] >= 0;
				v = 0.45f + 0.5f * ((c * 7) % 5) / 4.f;
			}
			float x = c * COL_W + 2.5f, w = COL_W - 4.f, full = box.size.y - 4.f;
			nvgBeginPath(vg);
			nvgRoundedRect(vg, x, 2.f, w, full, 1.5f);
			nvgFillColor(vg, nvgRGB(0x12, 0x12, 0x10));
			nvgFill(vg);
			float h = std::max(1.5f, full * v);
			NVGcolor col = (c == playing && running && active) ? BLOOD : (active ? BONE : nvgRGB(0x5a, 0x57, 0x50));
			if (c >= length)
				col = nvgRGB(0x33, 0x32, 0x2e);
			nvgBeginPath(vg);
			if (hits > 0) {
				float each = full / MAX_RATCHET;
				float chance = module->view()[c].ratchetProb;
				if (hits > 1 && chance < 1.f && c < length) {
					// the blocks that are only a chance, in the same red as on the grid
					for (int k = 1; k < hits; k++)
						nvgRect(vg, x, 2.f + full - (k + 1) * each + 0.5f, w, each - 1.f);
					nvgFillColor(vg, maybeColour(chance));
					nvgFill(vg);
					nvgBeginPath(vg);
					hits = 1;
				}
				for (int k = 0; k < hits; k++)
					nvgRect(vg, x, 2.f + full - (k + 1) * each + 0.5f, w, each - 1.f);
			}
			else
				nvgRoundedRect(vg, x, 2.f + full - h, w, h, 1.5f);
			nvgFillColor(vg, col);
			nvgFill(vg);
		}
	}
};

// A box in the header showing one setting; a click lists the choices.
struct SettingButton : OpaqueWidget {
	Endebyrdnes* module = NULL;
	int paramId = 0;
	std::string label;
	std::string fallback; // shown in the module browser
	std::string (*shortName)(int) = NULL;

	void drawBox(NVGcontext* vg) {
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0, 0, 0));
		nvgFill(vg);
		nvgStrokeColor(vg, EDGE);
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
	}
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		drawBox(vg);
		int font = fontHandle();
		if (font < 0)
			return;
		std::string value = fallback;
		if (module && shortName)
			value = shortName((int) std::round(module->params[paramId].getValue()));
		nvgFontFaceId(vg, font);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ASH);
		float end = nvgText(vg, 7.f, box.size.y / 2.f + 0.5f, label.c_str(), NULL);
		nvgFillColor(vg, BONE);
		nvgText(vg, end + 5.f, box.size.y / 2.f + 0.5f, value.c_str(), NULL);
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action != GLFW_PRESS || !module)
			return;
		e.consume(this);
		ParamQuantity* pq = module->paramQuantities[paramId];
		SwitchQuantity* sq = dynamic_cast<SwitchQuantity*>(pq);
		if (!sq)
			return;
		ui::Menu* menu = createMenu();
		menu->addChild(createMenuLabel(pq->name));
		for (int i = 0; i < (int) sq->labels.size(); i++) {
			menu->addChild(createCheckMenuItem(sq->labels[i], "",
				[=]() { return (int) std::round(pq->getValue()) == i; },
				[=]() {
					float old = pq->getValue();
					pq->setValue(i);
					history::ParamChange* h = new history::ParamChange;
					h->name = "change " + pq->name;
					h->moduleId = pq->module->id;
					h->paramId = pq->paramId;
					h->oldValue = old;
					h->newValue = i;
					APP->history->push(h);
				}));
		}
	}
};

// The octave on show: the left half goes down, the right half up.
struct OctaveButton : SettingButton {
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		drawBox(vg);
		int font = fontHandle();
		if (font < 0)
			return;
		int octave = module ? module->viewOctave : 4;
		float cy = box.size.y / 2.f;
		nvgFillColor(vg, octave > MIN_OCTAVE ? BONE : EDGE);
		nvgBeginPath(vg);
		nvgMoveTo(vg, 7.f, cy);
		nvgLineTo(vg, 12.f, cy - 3.5f);
		nvgLineTo(vg, 12.f, cy + 3.5f);
		nvgClosePath(vg);
		nvgFill(vg);
		nvgFillColor(vg, octave < MAX_OCTAVE ? BONE : EDGE);
		nvgBeginPath(vg);
		nvgMoveTo(vg, box.size.x - 7.f, cy);
		nvgLineTo(vg, box.size.x - 12.f, cy - 3.5f);
		nvgLineTo(vg, box.size.x - 12.f, cy + 3.5f);
		nvgClosePath(vg);
		nvgFill(vg);
		nvgFontFaceId(vg, font);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		std::string low = string::f("%s%d", module ? noteName(module->root()) : "C", octave); // the bottom row
		float bounds[4];
		std::string all = "OCTAVE " + low;
		nvgTextBounds(vg, 0.f, 0.f, all.c_str(), NULL, bounds);
		float x = box.size.x / 2.f - (bounds[2] - bounds[0]) / 2.f;
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ASH);
		float end = nvgText(vg, x, cy + 0.5f, "OCTAVE", NULL);
		nvgFillColor(vg, BONE);
		nvgText(vg, end + 5.f, cy + 0.5f, low.c_str(), NULL);
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action != GLFW_PRESS || e.button != GLFW_MOUSE_BUTTON_LEFT || !module)
			return;
		e.consume(this);
		module->viewOctave = clamp(module->viewOctave + (e.pos.x < box.size.x / 2.f ? -1 : 1), MIN_OCTAVE, MAX_OCTAVE);
	}
};

struct LaneTab : OpaqueWidget {
	Endebyrdnes* module = NULL;
	int lane = 0;
	const char* text = "";
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		bool on = module ? module->lane == lane : lane == 0;
		if (on) {
			nvgBeginPath(vg);
			nvgRoundedRect(vg, 0.f, 0.f, box.size.x, box.size.y, 2.5f);
			nvgFillColor(vg, BONE);
			nvgFill(vg);
		}
		int font = fontHandle();
		if (font < 0)
			return;
		nvgFontFaceId(vg, font);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, on ? INK : ASH);
		nvgText(vg, box.size.x / 2.f + 0.75f, box.size.y / 2.f + 0.5f, text, NULL);
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT && module) {
			module->lane = lane;
			e.consume(this);
		}
	}
};

struct EndebyrdnesLabels : TransparentWidget {
	Endebyrdnes* module = NULL;
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		int font = fontHandle();
		if (font < 0)
			return;
		nvgSave(vg);
		nvgFontFaceId(vg, font);

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 44.f, h = w * ih / iw;
				const float x = 342.f - w / 2.f, y = 302.f - h / 2.f;
				nvgBeginPath(vg);
				nvgRect(vg, x, y, w, h);
				nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, logo->handle, 0.92f));
				nvgFill(vg);
			}
		}

		nvgFillColor(vg, BONE);
		nvgFontSize(vg, 13.f);
		nvgTextLetterSpacing(vg, 6.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		float end = nvgText(vg, 16.f, 21.f, "ENDEBYRDNES", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ASH);
		nvgText(vg, end + 8.f, 21.f, "NOTE SEQUENCER", NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, 406.f, 21.f, "RASKELD MODULAR", NULL);

		nvgFillColor(vg, BONE);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		// the controls are named above them; each one's CV jack is straight below it
		static const struct { float x; const char* text; } names[] = {{X_RUN, "RUN"}, {X_RATE, "RATE"}, {X_STEPS, "STEPS"}, {X_GATE, "GATE"}};
		for (const auto& n : names)
			nvgText(vg, n.x + 0.75f, 293.f, n.text, NULL);
		nvgText(vg, X_CLOCK + 0.75f, ROW_IO - 17.5f, "CLOCK", NULL);
		nvgText(vg, X_RESET + 0.75f, ROW_IO - 17.5f, "RESET", NULL);
		// between each knob and its jack, what it comes to with the CV added
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgFillColor(vg, ASH);
		std::string rateText = rateName(RATE_STRAIGHT), stepsText = "16", gateText = "50%";
		if (module) {
			rateText = rateName(module->rate());
			stepsText = string::f("%d", module->length());
			gateText = string::f("%d%%", (int) std::round(module->gateLength() * 100.f));
		}
		nvgText(vg, X_RATE + 0.6f, ROW_IO - 17.5f, rateText.c_str(), NULL);
		nvgText(vg, X_STEPS + 0.6f, ROW_IO - 17.5f, stepsText.c_str(), NULL);
		nvgText(vg, X_GATE + 0.6f, ROW_IO - 17.5f, gateText.c_str(), NULL);
		nvgFontSize(vg, 6.4f);
		nvgFillColor(vg, INK);
		static const struct { float x; const char* text; } outs[] = {{293.f, "V/OCT"}, {326.f, "GATE"}, {359.f, "TRIG"}, {392.f, "VEL"}};
		nvgTextLetterSpacing(vg, 1.f);
		for (const auto& n : outs)
			nvgText(vg, n.x + 0.5f, ROW_IO - 17.5f, n.text, NULL);
		nvgRestore(vg);
	}
};

std::string modeText(int v) { return modeShort(v); }
std::string rootText(int v) { return noteName(v); }
std::string scaleText(int v) { return scaleShort(v); }

} // namespace

struct EndebyrdnesWidget : ModuleWidget {
	EndebyrdnesWidget(Endebyrdnes* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Endebyrdnes.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		EndebyrdnesLabels* labels = new EndebyrdnesLabels;
		labels->box.size = box.size;
		labels->module = module;
		addChild(labels);

		// header: how it plays, and which octave the grid shows
		struct Head { float x, w; int param; const char* label; const char* fallback; std::string (*name)(int); };
		static const Head heads[3] = {
			{LEFT, 86.f, Endebyrdnes::MODE_PARAM, "PLAY", "FWD", modeText},
			{LEFT + 92.f, 66.f, Endebyrdnes::ROOT_PARAM, "ROOT", "C", rootText},
			{LEFT + 164.f, 124.f, Endebyrdnes::SCALE_PARAM, "SCALE", "MIN PENT", scaleText},
		};
		for (const Head& h : heads) {
			SettingButton* b = new SettingButton;
			b->module = module;
			b->paramId = h.param;
			b->label = h.label;
			b->fallback = h.fallback;
			b->shortName = h.name;
			b->box.pos = Vec(h.x, HEAD_Y);
			b->box.size = Vec(h.w, HEAD_H);
			addChild(b);
		}
		OctaveButton* oct = new OctaveButton;
		oct->module = module;
		oct->box.pos = Vec(LEFT + 294.f, HEAD_Y);
		oct->box.size = Vec(98.f, HEAD_H);
		addChild(oct);

		GridDisplay* grid = new GridDisplay;
		grid->module = module;
		grid->box.pos = Vec(LEFT, GRID_Y);
		grid->box.size = Vec(WIDTH, GRID_H);
		addChild(grid);

		static const char* const tabNames[5] = {"VEL", "GATE", "PROB", "RATCHET", "RATCHET PROB"};
		static const float tabX[5] = {0.f, 50.f, 100.f, 150.f, 218.f}, tabW[5] = {TAB_W, TAB_W, TAB_W, 64.f, 98.f};
		for (int i = 0; i < 5; i++) {
			LaneTab* tab = new LaneTab;
			tab->module = module;
			tab->lane = i;
			tab->text = tabNames[i];
			tab->box.pos = Vec(LEFT + tabX[i], TAB_Y);
			tab->box.size = Vec(tabW[i], TAB_H);
			addChild(tab);
		}
		LaneDisplay* lane = new LaneDisplay;
		lane->module = module;
		lane->box.pos = Vec(LEFT, LANE_Y);
		lane->box.size = Vec(WIDTH, LANE_H);
		addChild(lane);

		addInput(createInputCentered<PJ301MPort>(Vec(X_CLOCK, ROW_IO), module, Endebyrdnes::CLOCK_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_RESET, ROW_IO), module, Endebyrdnes::RESET_INPUT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TEBloodLight<>>>>(Vec(X_RUN, ROW_KNOB), module, Endebyrdnes::RUN_PARAM, Endebyrdnes::RUN_LIGHT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_RATE, ROW_KNOB), module, Endebyrdnes::RATE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_STEPS, ROW_KNOB), module, Endebyrdnes::STEPS_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(X_GATE, ROW_KNOB), module, Endebyrdnes::GATE_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(X_RUN, ROW_IO), module, Endebyrdnes::RUN_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_RATE, ROW_IO), module, Endebyrdnes::RATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_STEPS, ROW_IO), module, Endebyrdnes::STEPS_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_GATE, ROW_IO), module, Endebyrdnes::GATE_INPUT));
		static const float outX[4] = {293.f, 326.f, 359.f, 392.f};
		for (int i = 0; i < 4; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(outX[i], ROW_IO), module, Endebyrdnes::PITCH_OUTPUT + i));
	}

#ifdef MOVEMENTS_SELFTEST
	// Rack does not run modules without an audio device, so in a self-test
	// build the first frame drives the module's own process() and writes what
	// happened to endebyrdnes-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Endebyrdnes* m = dynamic_cast<Endebyrdnes*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("endebyrdnes-selftest.log").c_str(), "w");
		if (!log)
			return;
		int checks = 0, failures = 0;
		auto check = [&](bool ok, const char* what) {
			checks++;
			if (!ok)
				failures++;
			std::fprintf(log, "%s  %s\n", ok ? "ok  " : "FAIL", what);
		};
		m->onReset();
		for (int i = 0; i < 4; i++) {
			m->view()[i].active = i != 2;
			m->view()[i].note = NOTE_C4 + 12 * i / 2 + (i == 1 ? 1 : 0); // C4, F#4+... step 2 is C#-ish
		}
		m->view()[1].note = NOTE_C4 + 1; // C#4: pulled to C in C major
		m->view()[3].note = NOTE_C4 + 12;
		m->params[Endebyrdnes::STEPS_PARAM].setValue(4.f);
		m->params[Endebyrdnes::SCALE_PARAM].setValue(SCALE_MAJOR);
		m->params[Endebyrdnes::GATE_PARAM].setValue(0.5f);
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		args.frame = 0;
		std::string order;
		std::vector<float> pitches;
		int gates = 0, triggers = 0, gateSamples = 0;
		bool lastGate = false, lastTrig = false;
		for (int clock = 0; clock < 9; clock++) {
			for (int i = 0; i < 4800; i++) { // a clock every tenth of a second
				m->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(i >= 100 && i < 580 ? 10.f : 0.f); // low first, as a real clock is
				m->process(args);
				args.frame++;
				bool gate = m->outputs[Endebyrdnes::GATE_OUTPUT].getVoltage() > 5.f;
				bool trig = m->outputs[Endebyrdnes::TRIG_OUTPUT].getVoltage() > 5.f;
				gates += gate && !lastGate;
				triggers += trig && !lastTrig;
				if (clock == 8)
					gateSamples += gate;
				lastGate = gate;
				lastTrig = trig;
				if (i == 110) {
					order += (char) ('1' + m->player.current);
					pitches.push_back(m->outputs[Endebyrdnes::PITCH_OUTPUT].getVoltage());
				}
			}
		}
		check(order == "123412341", ("clocked in Rack, it steps 1 2 3 4 and round again: " + order).c_str());
		check(pitches.size() == 9 && std::fabs(pitches[0]) < 1e-4f && std::fabs(pitches[1]) < 1e-4f && std::fabs(pitches[3] - 1.f) < 1e-4f,
		      "V/OCT: C4 is 0 V, C#4 is pulled to C in C major, C5 is 1 V");
		check(std::fabs(pitches[2] - pitches[1]) < 1e-4f, "a rest leaves the pitch where it was");
		check(gates == 7 && triggers == 7, string::f("three notes a round: 7 gates and 7 triggers in 9 clocks (got %d, %d)", gates, triggers).c_str());
		check(std::abs(gateSamples - 2400) < 30, string::f("GATE at 50%%: the gate is up for half a step (%d of 4800 samples)", gateSamples).c_str());
		check(std::fabs(m->outputs[Endebyrdnes::VEL_OUTPUT].getVoltage() - 8.f) < 1e-3f, "VEL: 80% is 8 V");
		m->inputs[Endebyrdnes::RESET_INPUT].setVoltage(10.f);
		m->process(args);
		m->inputs[Endebyrdnes::RESET_INPUT].setVoltage(0.f);
		m->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(10.f);
		m->process(args);
		check(m->player.current == 0, "RESET: the next clock plays the first step");
		m->params[Endebyrdnes::RUN_PARAM].setValue(0.f);
		for (int i = 0; i < 9600; i++) {
			m->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(i % 4800 < 480 && i > 100 ? 10.f : 0.f);
			m->process(args);
		}
		check(m->player.current == 0 && m->outputs[Endebyrdnes::GATE_OUTPUT].getVoltage() == 0.f, "RUN off: clocks are ignored and the gate is down");
		json_t* saved = m->toJson();
		m->onReset();
		m->fromJson(saved);
		json_decref(saved);
		check(m->view()[3].active && m->view()[3].note == NOTE_C4 + 12 && !m->view()[2].active && m->length() == 4, "saved and loaded, the pattern comes back");
		check(m->view()[1].note == NOTE_C4, "choosing a scale moved the C#4 on the grid to C4 for good");
		m->params[Endebyrdnes::SCALE_PARAM].setValue(SCALE_CHROMATIC);
		m->process(args);
		check(m->view()[1].note == NOTE_C4, "and going back to chromatic does not move it back");
		m->view()[1].note = NOTE_C4 + 2;
		toggleAcc(m->view()[1], NOTE_C4 + 6);
		m->params[Endebyrdnes::ROOT_PARAM].setValue(1.f);
		m->params[Endebyrdnes::SCALE_PARAM].setValue(SCALE_MAJOR);
		m->process(args);
		check(m->view()[1].note == NOTE_C4 + 1 && m->view()[1].acc[0] == NOTE_C4 + 6, "a change of root moves notes too: D to C# in C# major, and F# stays");
		m->view()[1].accCount = 0;
		m->params[Endebyrdnes::ROOT_PARAM].setValue(0.f);
		m->process(args);
		// ratchets: step 1 sounds three times
		m->params[Endebyrdnes::RUN_PARAM].setValue(1.f);
		m->view()[0].ratchet = 3;
		m->player.reset();
		int ratchetTrigs = 0;
		lastTrig = false;
		for (int clock = 0; clock < 5; clock++) {
			for (int i = 0; i < 4800; i++) {
				m->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(i < 480 ? 10.f : 0.f);
				m->process(args);
				bool trig = m->outputs[Endebyrdnes::TRIG_OUTPUT].getVoltage() > 5.f;
				if (clock == 4)
					ratchetTrigs += trig && !lastTrig;
				lastTrig = trig;
			}
		}
		check(m->player.current == 0 && ratchetTrigs == 3, string::f("a step with three ratchets fires TRIG three times (%d)", ratchetTrigs).c_str());
		saved = m->toJson();
		m->view()[0].ratchet = 1;
		m->fromJson(saved);
		json_decref(saved);
		check(m->view()[0].ratchet == 3, "ratchets are saved and loaded");
		// clock rate, and the CV inputs
		m->view()[0].ratchet = 1;
		m->player.reset();
		m->scaler.reset();
		auto pulses = [&](int n) {
			for (int clock = 0; clock < n; clock++)
				for (int i = 0; i < 4800; i++) {
					m->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(i >= 100 && i < 580 ? 10.f : 0.f);
					m->process(args);
				}
		};
		m->params[Endebyrdnes::RATE_PARAM].setValue(RATE_STRAIGHT - 1);
		pulses(6);
		check(m->player.current == 2, string::f("RATE at divide by 2: six clocks play three steps (at step %d)", m->player.current + 1).c_str());
		m->params[Endebyrdnes::RATE_PARAM].setValue(RATE_STRAIGHT);
		m->inputs[Endebyrdnes::RATE_INPUT].setVoltage(1.f);
		m->player.reset();
		m->scaler.reset();
		pulses(3);
		check(m->rate() == RATE_STRAIGHT + 1 && m->player.current == 1, string::f("RATE CV of 1 V moves it one place, to times 2: three clocks play six steps of four (at step %d)", m->player.current + 1).c_str());
		m->inputs[Endebyrdnes::RATE_INPUT].setVoltage(0.f);
		m->inputs[Endebyrdnes::STEPS_INPUT].setVoltage(2.f);
		check(m->length() == 7, "STEPS CV: 2 V adds three steps to four");
		m->inputs[Endebyrdnes::STEPS_INPUT].setVoltage(-10.f);
		check(m->length() == 1, "and it cannot go below one step");
		m->inputs[Endebyrdnes::STEPS_INPUT].setVoltage(0.f);
		m->inputs[Endebyrdnes::GATE_INPUT].setVoltage(2.5f);
		check(std::fabs(m->gateLength() - 0.75f) < 1e-4f, "GATE CV: 2.5 V adds 25% to 50%");
		m->inputs[Endebyrdnes::GATE_INPUT].setVoltage(0.f);
		m->inputs[Endebyrdnes::RATE_INPUT].setVoltage(5.f);
		bool top = m->rate() == NUM_RATES - 1;
		m->inputs[Endebyrdnes::RATE_INPUT].setVoltage(-5.f);
		check(top && m->rate() == 0, "RATE CV: 5 V either way from the middle reaches each end");
		m->inputs[Endebyrdnes::RATE_INPUT].setVoltage(0.f);
		m->inputs[Endebyrdnes::RUN_INPUT].channels = 1; // as if cables were plugged in
		m->inputs[Endebyrdnes::CLOCK_INPUT].channels = 1;
		auto runPulse = [&]() {
			for (int i = 0; i < 200; i++) {
				m->inputs[Endebyrdnes::RUN_INPUT].setVoltage(i >= 50 && i < 150 ? 10.f : 0.f); // low first, as a real pulse is
				m->process(args);
			}
		};
		auto silence = [&](int samples) {
			m->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(0.f);
			for (int i = 0; i < samples; i++)
				m->process(args);
		};
		m->runMode = Endebyrdnes::RUN_TRIGGER;
		runPulse();
		bool stopped = !m->isRunning();
		runPulse();
		check(stopped && m->isRunning(), "RUN input, trigger: one pulse stops it, the next starts it");
		m->runMode = Endebyrdnes::RUN_GATE;
		m->inputs[Endebyrdnes::RUN_INPUT].setVoltage(10.f);
		m->process(args);
		bool up = m->isRunning();
		m->inputs[Endebyrdnes::RUN_INPUT].setVoltage(0.f);
		m->process(args);
		check(up && !m->isRunning(), "RUN input, gate: it runs while the input is high");
		m->runMode = Endebyrdnes::RUN_START;
		runPulse();
		runPulse();
		check(m->isRunning(), "RUN input, start pulse: every pulse starts it");
		// automatic, as on Bevegelser
		m->runMode = Endebyrdnes::RUN_AUTO;
		pulses(4);
		runPulse();
		stopped = !m->isRunning();
		pulses(2);
		runPulse();
		check(stopped && m->isRunning(), "automatic, clock ticking: a pulse stops it and the next starts it");
		silence(48000);
		bool dim = m->isWaiting();
		runPulse();
		check(dim && m->isRunning(), "automatic, clock stopped: it waits (light dim), and a pulse then means the clock is starting, so it carries on");
		// A clock module starting: first clock, reset and run within a few samples, in each order.
		static const int orders[3][3] = {{0, 1, 2}, {1, 2, 0}, {2, 0, 1}}; // sample at which clock, reset, run go high
		bool allFirst = true, allOnce = true;
		for (int o = 0; o < 3; o++) {
			// from stopped, part-way through the pattern, with the clock stopped
			m->setRunning(true);
			pulses(3);
			m->setRunning(false);
			silence(48000);
			int trigs = 0;
			lastTrig = false;
			for (int i = 0; i < 4000; i++) {
				m->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(i >= orders[o][0] && i < 480 ? 10.f : 0.f);
				m->inputs[Endebyrdnes::RESET_INPUT].setVoltage(i >= orders[o][1] && i < 480 ? 10.f : 0.f);
				m->inputs[Endebyrdnes::RUN_INPUT].setVoltage(i >= orders[o][2] && i < 480 ? 10.f : 0.f);
				m->process(args);
				bool trig = m->outputs[Endebyrdnes::TRIG_OUTPUT].getVoltage() > 5.f;
				if (i >= 5)
					trigs += trig && !lastTrig;
				lastTrig = trig;
			}
			allFirst = allFirst && m->isRunning() && m->player.current == 0;
			allOnce = allOnce && trigs <= 1;
			pulses(1);
			allFirst = allFirst && m->player.current == 1;
		}
		check(allFirst, "a clock module starting (clock, reset and run together, in any order): it starts on step one and the next clock is step two");
		check(allOnce, "and step one is not played twice");
		m->inputs[Endebyrdnes::CLOCK_INPUT].channels = 0;
		m->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(0.f);
		m->runMode = Endebyrdnes::RUN_AUTO;
		m->inputs[Endebyrdnes::RUN_INPUT].channels = 0;
		m->onReset();
		m->params[Endebyrdnes::RUN_PARAM].setValue(1.f);
		m->params[Endebyrdnes::STEPS_PARAM].setValue(16.f);
		m->params[Endebyrdnes::SCALE_PARAM].setValue(SCALE_CHROMATIC);
		m->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(0.f);
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif

	void appendContextMenu(Menu* menu) override {
		Endebyrdnes* m = dynamic_cast<Endebyrdnes*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("RUN input", {"Automatic (start pulse, start/stop pulses or run gate)", "Trigger toggles run", "Gate: runs while high", "Start pulse: always starts"},
			[=]() { return (size_t) m->runMode; },
			[=](size_t i) { m->runMode = clamp((int) i, 0, 3); }));
		std::vector<std::string> names;
		for (int p = 0; p < MAX_PATTERNS; p++)
			names.push_back(string::f("%d%s", p + 1, m->isEmpty(p) ? " (empty)" : ""));
		menu->addChild(createIndexSubmenuItem("Pattern", names,
			[=]() { return (size_t) m->shown; },
			[=](size_t i) { m->choosePattern((int) i); }));
		menu->addChild(createBoolPtrMenuItem("A new pattern takes over at the next step", "", &m->takeNow));
		menu->addChild(createBoolPtrMenuItem("Follow the pattern playing", "", &m->follow));
		menu->addChild(createMenuItem("Clear sequence", "", [=]() {
			EditScope edit(m, "clear sequence");
			m->clearSequence();
			edit.finish();
		}));
		menu->addChild(createMenuItem("Clear every pattern", "", [=]() {
			EditScope edit(m, "clear every pattern");
			for (int p = 0; p < MAX_PATTERNS; p++)
				m->clearPattern(p);
			edit.finish();
		}));
		menu->addChild(createMenuItem("Reset every step's settings", "", [=]() {
			EditScope edit(m, "reset step properties");
			m->resetStepProperties();
			edit.finish();
		}));
	}
};

Model* modelEndebyrdnes = createModel<Endebyrdnes, EndebyrdnesWidget>("Endebyrdnes");

// ---------------------------------------------------------------- the expander
//
// The buttons and jacks for the eight patterns of an Endebyrdnes on its left.
// It holds nothing of its own: the patterns are Endebyrdnes's, and stay with
// it when this module is taken away.

struct EndebyrdnesExpander : Module {
	enum ParamId { ENUMS(PATTERN_PARAM, MAX_PATTERNS), CHAIN_PARAM, LAST_PARAM, PARAMS_LEN };
	enum InputId { PATTERN_INPUT, PREV_INPUT, NEXT_INPUT, CHAIN_INPUT, INPUTS_LEN };
	enum OutputId { PATTERN_OUTPUT, END_OUTPUT, CHAIN_END_OUTPUT, OUTPUTS_LEN };
	enum LightId { ENUMS(PATTERN_LIGHT, MAX_PATTERNS * 2), CHAIN_LIGHT, LINK_LIGHT, LIGHTS_LEN };

	EndebStatus messages[2];
	EndebStatus status;       // as last heard
	uint32_t seen = 0, serial = 0;
	dsp::BooleanTrigger button[MAX_PATTERNS];
	dsp::SchmittTrigger prevTrigger, nextTrigger, chainGate;
	dsp::PulseGenerator endPulse, chainEndPulse;
	int cvNow = 0;            // the pattern PATTERN's voltage chooses
	int lightDivider = 0;
	float blink = 0.f;

	EndebyrdnesExpander() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		leftExpander.producerMessage = &messages[0];
		leftExpander.consumerMessage = &messages[1];
		for (int p = 0; p < MAX_PATTERNS; p++) {
			configButton(PATTERN_PARAM + p, string::f("Pattern %d", p + 1));
			getParamQuantity(PATTERN_PARAM + p)->randomizeEnabled = false;
		}
		configSwitch(CHAIN_PARAM, 0.f, 1.f, 0.f, "Chain", {"Off: one pattern plays, the one chosen", "On: the patterns play one after another, up to LAST"});
		getParamQuantity(CHAIN_PARAM)->randomizeEnabled = false;
		configParam(LAST_PARAM, 2.f, MAX_PATTERNS, MAX_PATTERNS, "Last pattern of the chain");
		paramQuantities[LAST_PARAM]->snapEnabled = true;
		paramQuantities[LAST_PARAM]->randomizeEnabled = false;
		configInput(PATTERN_INPUT, "Pattern CV: 0 to 10 V in eight equal parts. While plugged in, it decides");
		configInput(PREV_INPUT, "Previous pattern (trigger)");
		configInput(NEXT_INPUT, "Next pattern (trigger)");
		configInput(CHAIN_INPUT, "Chain (gate): while plugged in, it decides and the button is not read");
		configOutput(PATTERN_OUTPUT, "Pattern playing: 0 V for the first, 1 V for each after it");
		configOutput(END_OUTPUT, "Trigger as a pattern ends");
		configOutput(CHAIN_END_OUTPUT, "Trigger as the chain ends (with CHAIN off, as each pattern ends)");
		configLight(LINK_LIGHT, "An Endebyrdnes is on the left");
	}

	void onReset() override {
		status = EndebStatus();
		endPulse.reset();
		chainEndPulse.reset();
		cvNow = 0;
	}

	Module* main() const {
		Module* m = leftExpander.module;
		return m && m->model == modelEndebyrdnes && !m->isBypassed() ? m : NULL;
	}
	bool chainOn() {
		if (inputs[CHAIN_INPUT].isConnected())
			return chainGate.isHigh();
		return params[CHAIN_PARAM].getValue() > 0.5f;
	}

	void process(const ProcessArgs& args) override {
		Module* left = main();
		const EndebStatus* heard = (const EndebStatus*) leftExpander.consumerMessage;
		// a message is acted on once: an Endebyrdnes that sends none has its last left alone
		if (left && heard && heard->serial != seen) {
			seen = heard->serial;
			status = *heard;
			if (heard->end)
				endPulse.trigger(TRIGGER_SECONDS);
			if (heard->chainEnd)
				chainEndPulse.trigger(TRIGGER_SECONDS);
		}

		int press = -1;
		for (int p = 0; p < MAX_PATTERNS; p++)
			if (button[p].process(params[PATTERN_PARAM + p].getValue() > 0.5f))
				press = p;
		const bool prev = prevTrigger.process(inputs[PREV_INPUT].getVoltage(), 0.1f, 1.f);
		const bool next = nextTrigger.process(inputs[NEXT_INPUT].getVoltage(), 0.1f, 1.f);
		chainGate.process(inputs[CHAIN_INPUT].getVoltage(), 0.1f, 1.f);
		const bool cv = inputs[PATTERN_INPUT].isConnected();
		if (cv) {
			// eight equal parts of 10 V; a voltage at the edge of two does not flicker between them
			const float asked = inputs[PATTERN_INPUT].getVoltage() * MAX_PATTERNS / 10.f;
			if (asked < cvNow - 0.06f || asked >= cvNow + 1.06f)
				cvNow = clamp((int) std::floor(asked), 0, MAX_PATTERNS - 1);
		}
		if (left) {
			if (EndebControls* c = (EndebControls*) left->rightExpander.producerMessage) {
				c->serial = ++serial;
				c->press = press;
				c->prev = prev;
				c->next = next;
				c->chain = chainOn();
				c->last = clamp((int) std::round(params[LAST_PARAM].getValue()), 2, MAX_PATTERNS);
				c->cv = cv;
				c->cvPattern = cvNow;
				left->rightExpander.requestMessageFlip();
			}
		}

		outputs[PATTERN_OUTPUT].setVoltage((float) status.playing);
		outputs[END_OUTPUT].setVoltage(endPulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[CHAIN_END_OUTPUT].setVoltage(chainEndPulse.process(args.sampleTime) ? 10.f : 0.f);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			blink += args.sampleTime * 64.f * 3.f; // three times a second
			if (blink >= 1.f)
				blink -= 1.f;
			// The pattern on show is bright, the others faint if they have notes and dark if empty.
			// Red is the pattern playing, where that is not plain from the one on show; blinking, one waiting its turn.
			for (int p = 0; p < MAX_PATTERNS; p++) {
				bool red = false;
				float bone = 0.f;
				if (left) {
					const bool playing = p == status.playing && (p != status.shown || (status.chain && status.started));
					const bool waiting = p == status.waiting;
					red = playing || (waiting && blink < 0.5f);
					bone = p == status.shown ? (red ? 0.45f : 0.85f) : ((status.filled >> p) & 1 ? 0.12f : 0.f);
				}
				lights[PATTERN_LIGHT + 2 * p].setBrightness(bone);
				lights[PATTERN_LIGHT + 2 * p + 1].setBrightness(red ? 0.8f : 0.f);
			}
			lights[CHAIN_LIGHT].setBrightness(chainOn() ? 1.f : 0.f);
			lights[LINK_LIGHT].setBrightness(left ? 1.f : 0.f);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TEBoneLight : TBase {
	TEBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TEPatternLight : TBase {
	TEPatternLight() {
		this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2));
		this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26));
	}
};

// Where things sit, in pixels (the panel is 120 by 380, 8 HP).
const float XP_KEY[2] = {42.f, 90.f};                 // the two columns of pattern buttons
inline float xpKeyY(int row) { return 62.f + 30.f * row; }
const float XP_COL[3] = {27.f, 60.f, 93.f};           // the three columns of everything under them
const float XP_Y_CHAIN = 199.f, XP_Y_IN = 247.f, XP_Y_OUT = 309.f;
const float XP_X_LINK = 108.f, XP_Y_LINK = 17.5f;

Endebyrdnes* mainOf(Module* expander) {
	return expander ? dynamic_cast<Endebyrdnes*>(expander->leftExpander.module) : NULL;
}

// A pattern's button. A right click offers to lay another pattern into it, or to clear it.
struct PatternKey : VCVLightBezel<TEPatternLight<>> {
	void appendContextMenu(Menu* menu) override {
		Endebyrdnes* m = mainOf(module);
		if (!m)
			return;
		const int to = paramId - EndebyrdnesExpander::PATTERN_PARAM;
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("Copy from", "", [=](ui::Menu* sub) {
			for (int from = 0; from < MAX_PATTERNS; from++) {
				if (from == to)
					continue;
				sub->addChild(createMenuItem(string::f("Pattern %d%s", from + 1, m->isEmpty(from) ? " (empty)" : ""), "", [=]() {
					EditScope edit(m, "copy pattern");
					m->copyPattern(from, to);
					edit.finish();
				}, m->isEmpty(from)));
			}
		}));
		menu->addChild(createMenuItem("Clear this pattern", "", [=]() {
			EditScope edit(m, "clear pattern");
			m->clearPattern(to);
			edit.finish();
		}, m->isEmpty(to)));
	}
};

struct EndebyrdnesExpanderLabels : TransparentWidget {
	Module* module = NULL;
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		int font = fontHandle();
		if (font < 0)
			return;
		nvgSave(vg);
		nvgFontFaceId(vg, font);

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 44.f, h = w * ih / iw;
				const float x = 0.5f * box.size.x - w / 2.f, y = 355.f - h / 2.f;
				nvgBeginPath(vg);
				nvgRect(vg, x, y, w, h);
				nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, logo->handle, 0.92f));
				nvgFill(vg);
			}
		}

		nvgFillColor(vg, BONE);
		nvgFontSize(vg, 9.f);
		nvgTextLetterSpacing(vg, 2.4f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		nvgText(vg, 14.f, 21.f, "ENDEBYRDNES", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ASH);
		nvgText(vg, 14.f, 31.f, "PATTERNS", NULL);

		// each pattern's number, to the left of its button
		nvgFillColor(vg, BONE);
		nvgFontSize(vg, 8.f);
		nvgTextLetterSpacing(vg, 0.f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		for (int p = 0; p < MAX_PATTERNS; p++)
			nvgText(vg, XP_KEY[p / 4] - 20.f, xpKeyY(p % 4) + 0.5f, string::f("%d", p + 1).c_str(), NULL);

		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgText(vg, 0.5f * (XP_COL[0] + XP_COL[1]) + 0.75f, XP_Y_CHAIN - 17.5f, "CHAIN", NULL);
		nvgText(vg, XP_COL[2] + 0.75f, XP_Y_CHAIN - 17.5f, "LAST", NULL);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, XP_COL[0] + 0.5f, XP_Y_IN - 17.5f, "PATTERN", NULL);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgText(vg, XP_COL[1] + 0.75f, XP_Y_IN - 17.5f, "PREV", NULL);
		nvgText(vg, XP_COL[2] + 0.75f, XP_Y_IN - 17.5f, "NEXT", NULL);
		// what LAST is set to, under its knob
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgFillColor(vg, ASH);
		int last = MAX_PATTERNS;
		if (module)
			last = clamp((int) std::round(module->params[EndebyrdnesExpander::LAST_PARAM].getValue()), 2, MAX_PATTERNS);
		nvgText(vg, XP_COL[2] + 0.6f, XP_Y_CHAIN + 21.f, string::f("%d", last).c_str(), NULL);

		// on the bone plate: the outputs
		nvgFontSize(vg, 6.4f);
		nvgFillColor(vg, INK);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, XP_COL[0] + 0.5f, XP_Y_OUT - 17.5f, "PATTERN", NULL);
		nvgText(vg, XP_COL[1] + 0.5f, XP_Y_OUT - 17.5f, "END", NULL);
		nvgText(vg, XP_COL[2] + 0.5f, XP_Y_OUT - 25.f, "CHAIN", NULL);
		nvgText(vg, XP_COL[2] + 0.5f, XP_Y_OUT - 17.5f, "END", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct EndebyrdnesExpanderWidget : ModuleWidget {
	EndebyrdnesExpanderWidget(EndebyrdnesExpander* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/EndebyrdnesExpander.svg")));

		addChild(createWidget<ScrewBlack>(Vec(0, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		EndebyrdnesExpanderLabels* labels = new EndebyrdnesExpanderLabels;
		labels->box.size = box.size;
		labels->module = module;
		addChild(labels);

		addChild(createLightCentered<SmallLight<TEBoneLight<>>>(Vec(XP_X_LINK, XP_Y_LINK), module, EndebyrdnesExpander::LINK_LIGHT));
		for (int p = 0; p < MAX_PATTERNS; p++)
			addParam(createLightParamCentered<PatternKey>(Vec(XP_KEY[p / 4], xpKeyY(p % 4)), module,
				EndebyrdnesExpander::PATTERN_PARAM + p, EndebyrdnesExpander::PATTERN_LIGHT + 2 * p));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TEBloodLight<>>>>(Vec(XP_COL[0], XP_Y_CHAIN), module,
			EndebyrdnesExpander::CHAIN_PARAM, EndebyrdnesExpander::CHAIN_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(XP_COL[1], XP_Y_CHAIN), module, EndebyrdnesExpander::CHAIN_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(XP_COL[2], XP_Y_CHAIN), module, EndebyrdnesExpander::LAST_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(XP_COL[0], XP_Y_IN), module, EndebyrdnesExpander::PATTERN_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(XP_COL[1], XP_Y_IN), module, EndebyrdnesExpander::PREV_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(XP_COL[2], XP_Y_IN), module, EndebyrdnesExpander::NEXT_INPUT));
		for (int i = 0; i < 3; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(XP_COL[i], XP_Y_OUT), module, EndebyrdnesExpander::PATTERN_OUTPUT + i));
	}

#ifdef MOVEMENTS_SELFTEST
	// Drives the Endebyrdnes on the left and this module a sample at a time,
	// passing the messages across both ways as the engine would, and logs what
	// happened to endebyrdnesexpander-selftest.log in the Rack user folder. A
	// last step, some frames later, presses a button through Rack's own routing.
	bool tested = false;
	int waited = 0, phase = 0;
	FILE* log = NULL;
	int checks = 0, failures = 0;
	void check(bool ok, const std::string& what) {
		checks++;
		if (!ok)
			failures++;
		std::fprintf(log, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
		std::fflush(log);
	}
	void step() override {
		ModuleWidget::step();
		EndebyrdnesExpander* m = dynamic_cast<EndebyrdnesExpander*>(module);
		if (!m || tested)
			return;
		// The engine joins neighbours up as it runs, and here it is not running: do as it would.
		if (!m->leftExpander.module && m->leftExpander.moduleId >= 0) {
			if (Module* left = APP->engine->getModule(m->leftExpander.moduleId)) {
				if (left->rightExpander.moduleId == m->id) {
					m->leftExpander.module = left;
					left->rightExpander.module = m;
				}
			}
		}
		Endebyrdnes* seq = m->main() ? dynamic_cast<Endebyrdnes*>(m->leftExpander.module) : NULL;
		++waited;
		if (!seq || seq->rightExpander.module != m) {
			if (waited == 300) {
				tested = true;
				if (FILE* f = std::fopen(asset::user("endebyrdnesexpander-selftest.log").c_str(), "w")) {
					std::fprintf(f, "FAIL  no Endebyrdnes on the left\nSELFTEST DONE: 1 checks, 1 failed\n");
					std::fclose(f);
				}
			}
			return;
		}
		if (waited < 10)
			return; // Endebyrdnes's own test goes first
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		args.frame = 0;
		typedef EndebyrdnesExpander X;
		int ends = 0, chainEnds = 0;
		bool wasEnd = false, wasChainEnd = false;
		auto tick = [&]() {
			seq->process(args);
			if (m->leftExpander.messageFlipRequested) {
				std::swap(m->leftExpander.producerMessage, m->leftExpander.consumerMessage);
				m->leftExpander.messageFlipRequested = false;
			}
			m->process(args);
			if (seq->rightExpander.messageFlipRequested) {
				std::swap(seq->rightExpander.producerMessage, seq->rightExpander.consumerMessage);
				seq->rightExpander.messageFlipRequested = false;
			}
			args.frame++;
			const bool e = m->outputs[X::END_OUTPUT].getVoltage() > 5.f, c = m->outputs[X::CHAIN_END_OUTPUT].getVoltage() > 5.f;
			ends += e && !wasEnd;
			chainEnds += c && !wasChainEnd;
			wasEnd = e;
			wasChainEnd = c;
		};
		auto ticks = [&](int n) { for (int i = 0; i < n; i++) tick(); };

		if (phase == 0)
			log = std::fopen(asset::user("endebyrdnesexpander-selftest.log").c_str(), "w");
		if (!log) {
			tested = true;
			return;
		}
		// a clock every hundredth of a second
		auto clocks = [&](int n) {
			for (int k = 0; k < n; k++)
				for (int i = 0; i < 480; i++) {
					seq->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(i >= 10 && i < 200 ? 10.f : 0.f);
					tick();
				}
		};
		auto press = [&](int p) {
			m->params[X::PATTERN_PARAM + p].setValue(1.f);
			ticks(3);
			m->params[X::PATTERN_PARAM + p].setValue(0.f);
			ticks(3);
		};
		auto pulse = [&](Input& in) {
			in.setVoltage(10.f);
			ticks(40);
			in.setVoltage(0.f);
			ticks(40);
		};
		auto bone = [&](int p) { return m->lights[X::PATTERN_LIGHT + 2 * p].getBrightness(); };
		auto red = [&](int p) { return m->lights[X::PATTERN_LIGHT + 2 * p + 1].getBrightness(); };
		auto fresh = [&]() {
			seq->onReset();
			m->onReset();
			seq->params[Endebyrdnes::RUN_PARAM].setValue(1.f);
			seq->params[Endebyrdnes::STEPS_PARAM].setValue(4.f);
			seq->params[Endebyrdnes::MODE_PARAM].setValue(MODE_FORWARD);
			seq->params[Endebyrdnes::SCALE_PARAM].setValue(SCALE_CHROMATIC);
			seq->params[Endebyrdnes::ROOT_PARAM].setValue(0.f);
			seq->params[Endebyrdnes::RATE_PARAM].setValue(RATE_STRAIGHT);
			m->params[X::CHAIN_PARAM].setValue(0.f);
			m->params[X::LAST_PARAM].setValue(8.f);
			for (int i = 0; i < X::INPUTS_LEN; i++) {
				m->inputs[i].channels = 0;
				m->inputs[i].setVoltage(0.f);
			}
			// every pattern but the seventh plays its own note on all four steps
			for (int p = 0; p < MAX_PATTERNS; p++)
				for (int i = 0; i < 4; i++) {
					seq->patterns[p][i].active = p != 6;
					seq->patterns[p][i].note = NOTE_C4 + p;
				}
			ticks(200);
			ends = chainEnds = 0;
		};
		auto semis = [&]() { return (int) std::lround(12.f * seq->outputs[Endebyrdnes::PITCH_OUTPUT].getVoltage()); };

		if (phase == 1) {
			// a real press of button 6, as the mouse would make it
			ParamWidget* key = getParam(X::PATTERN_PARAM + 5);
			const Vec at = key->getAbsoluteOffset(key->box.size.div(2.f));
			APP->event->handleHover(at, Vec(0.f, 0.f));
			APP->event->handleButton(at, GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0);
			const float held = m->params[X::PATTERN_PARAM + 5].getValue();
			ticks(4);
			APP->event->handleButton(at, GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 0);
			APP->event->handleHover(Vec(5.f, 60.f), Vec(0.f, 0.f));
			check(held > 0.5f && seq->shown == 5 && seq->chosen == 5,
			      string::f("a real click on button 6, by Rack's own routing, puts pattern 6 on show (button %.0f while held, on show %d)", held, seq->shown + 1));
			// for a picture: pattern 3 playing, pattern 5 on show and waiting, with a tune in it
			fresh();
			seq->params[Endebyrdnes::STEPS_PARAM].setValue(16.f);
			seq->params[Endebyrdnes::SCALE_PARAM].setValue(SCALE_MINOR_PENTATONIC);
			ticks(4);
			for (int i = 0; i < MAX_STEPS; i++) {
				seq->patterns[4][i].active = DEMO_NOTES[i] >= 0;
				if (DEMO_NOTES[i] >= 0)
					seq->patterns[4][i].note = DEMO_NOTES[i];
			}
			seq->params[Endebyrdnes::RUN_PARAM].setValue(0.f);
			press(2);
			seq->params[Endebyrdnes::RUN_PARAM].setValue(1.f);
			clocks(3);
			press(4);
			ticks(200);
			m->blink = 0.f;
			ticks(64);
			phase = 2;
			waited = 0;
			return;
		}
		if (phase == 2) {
			tested = true;
			APP->window->screenshot(asset::user("endebyrdnes-expander-live.png"));
			seq->onReset();
			m->onReset();
			seq->params[Endebyrdnes::RUN_PARAM].setValue(1.f);
			seq->params[Endebyrdnes::STEPS_PARAM].setValue(16.f);
			seq->params[Endebyrdnes::SCALE_PARAM].setValue(SCALE_CHROMATIC);
			m->params[X::LAST_PARAM].setValue(8.f);
			seq->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(0.f);
			std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
			std::fclose(log);
			log = NULL;
			return;
		}

		fresh();
		check(m->lights[X::LINK_LIGHT].getBrightness() == 1.f && seq->expander() == m, "side by side: each knows the other, and the light by the name is on");
		check(bone(0) > 0.8f && std::fabs(bone(3) - 0.12f) < 0.01f && bone(6) == 0.f && red(0) == 0.f,
		      "lights: the pattern on show is bright, others with notes are faint, an empty one is dark");

		// choosing a pattern
		seq->params[Endebyrdnes::RUN_PARAM].setValue(0.f);
		press(2);
		check(seq->shown == 2 && seq->player.pattern == 2, "stopped, a press of button 3 puts pattern 3 on show and makes it the one to play at once");
		seq->params[Endebyrdnes::RUN_PARAM].setValue(1.f);
		clocks(2);
		check(seq->player.pattern == 2 && seq->player.current == 1 && semis() == 2, "running, pattern 3 plays its own notes");
		press(4);
		check(seq->shown == 4 && seq->player.pattern == 2 && seq->player.waiting == 4, "a press of button 5 while it plays: pattern 5 is on show at once, and waits to play");
		bool lit = false, dark = false;
		for (int i = 0; i < 48; i++) {
			ticks(1000);
			lit = lit || red(4) > 0.5f;
			dark = dark || red(4) == 0.f;
		}
		check(lit && dark && red(2) > 0.5f && bone(4) > 0.4f, "the waiting pattern's button blinks red, and the one playing, not on show, is red");
		ends = chainEnds = 0;
		clocks(2);
		check(seq->player.pattern == 2 && seq->player.current == 3 && ends == 0, "it plays to its last step with no END");
		clocks(1);
		check(seq->player.pattern == 4 && seq->player.current == 0 && semis() == 4, "and on the next clock pattern 5 takes over, on its first step");
		check(ends == 1 && chainEnds == 1, string::f("END fired once as the pattern ended, and CHAIN END with it, there being no chain (%d, %d)", ends, chainEnds));
		check(std::fabs(m->outputs[X::PATTERN_OUTPUT].getVoltage() - 4.f) < 1e-4f, "PATTERN out: 4 V for the fifth");
		ticks(200);
		check(red(4) == 0.f && bone(4) > 0.8f, "playing and on show, its button is bright and not red");

		// PREV and NEXT
		m->inputs[X::NEXT_INPUT].channels = 1;
		m->inputs[X::PREV_INPUT].channels = 1;
		pulse(m->inputs[X::NEXT_INPUT]);
		check(seq->chosen == 5 && seq->shown == 5 && seq->player.waiting == 5, "NEXT: a trigger chooses the pattern after, as a press of its button would");
		pulse(m->inputs[X::PREV_INPUT]);
		pulse(m->inputs[X::PREV_INPUT]);
		check(seq->chosen == 3 && seq->player.waiting == 3, "PREV twice: the pattern before the one that was playing now waits in its place");
		clocks(4);
		check(seq->player.pattern == 3, "and plays when the one playing ends");
		press(7);
		pulse(m->inputs[X::NEXT_INPUT]);
		check(seq->chosen == 0, "NEXT from the eighth goes round to the first");
		clocks(4);

		// PATTERN's voltage
		m->inputs[X::PATTERN_INPUT].channels = 1;
		m->inputs[X::PATTERN_INPUT].setVoltage(9.f);
		ticks(4);
		press(1);
		pulse(m->inputs[X::NEXT_INPUT]);
		check(seq->player.waiting == 7 && seq->shown == 1 && seq->chosen == 1, "PATTERN at 9 V: the eighth waits; a button then only chooses what is on show, and NEXT is not read");
		clocks(4);
		check(seq->player.pattern == 7, "and the eighth plays");
		m->inputs[X::PATTERN_INPUT].setVoltage(1.3f);
		clocks(4);
		check(seq->player.pattern == 1, "1.3 V is the second pattern (each is 1.25 V)");
		m->inputs[X::PATTERN_INPUT].setVoltage(-3.f);
		clocks(4);
		const int low = seq->player.pattern;
		m->inputs[X::PATTERN_INPUT].setVoltage(14.f);
		clocks(4);
		check(low == 0 && seq->player.pattern == 7, "under 0 V is the first and over 10 V the eighth");
		m->inputs[X::PATTERN_INPUT].channels = 0;
		m->inputs[X::PATTERN_INPUT].setVoltage(0.f);
		clocks(4);
		check(seq->player.pattern == 1, "the cable out, the pattern last chosen by hand plays again");

		// the menu: at the next step
		seq->takeNow = true;
		clocks(1);
		const int stepWas = seq->player.current;
		press(5);
		const bool atOnce = seq->player.pattern == 5 && seq->player.current == stepWas;
		clocks(1);
		check(atOnce && seq->player.current == (stepWas + 1) % 4 && semis() == 5, "with the menu set to the next step, a change is at once and carries on from the same step number");
		seq->takeNow = false;

		// the chain
		fresh();
		m->params[X::LAST_PARAM].setValue(3.f);
		m->params[X::CHAIN_PARAM].setValue(1.f);
		ticks(4);
		std::string order;
		for (int i = 0; i < 13; i++) {
			clocks(1);
			order += (char) ('1' + seq->player.pattern);
		}
		check(order == "1111222233331", "CHAIN with LAST at 3: three patterns of four steps play as one of twelve: " + order);
		check(ends == 3 && chainEnds == 1, string::f("in those thirteen clocks END fired three times and CHAIN END once (%d, %d)", ends, chainEnds));
		ticks(200);
		check(m->lights[X::CHAIN_LIGHT].getBrightness() == 1.f && red(0) > 0.5f && red(1) == 0.f, "CHAIN's light is on, and the pattern playing is red");
		press(5);
		pulse(m->inputs[X::NEXT_INPUT]);
		check(seq->shown == 5 && seq->player.pattern == 0 && seq->chosen == 5, "in the chain a button chooses what is on show, and NEXT is not read");
		check(std::fabs(m->outputs[X::PATTERN_OUTPUT].getVoltage()) < 1e-4f, "PATTERN out follows the pattern playing, not the one on show");
		// CHAIN's jack
		m->inputs[X::CHAIN_INPUT].channels = 1;
		m->inputs[X::CHAIN_INPUT].setVoltage(0.f);
		ticks(4);
		const bool off = !seq->chainOn;
		m->inputs[X::CHAIN_INPUT].setVoltage(10.f);
		m->params[X::CHAIN_PARAM].setValue(0.f);
		ticks(4);
		check(off && seq->chainOn, "CHAIN's jack: with a cable in it the gate decides, whatever the button says");
		m->inputs[X::CHAIN_INPUT].channels = 0;
		m->inputs[X::CHAIN_INPUT].setVoltage(0.f);
		ticks(4);
		check(!seq->chainOn && seq->player.pattern == 0 && seq->player.waiting == 5, "out of the chain, the pattern playing plays on and the one on show waits");
		clocks(4);
		check(seq->player.pattern == 5, "and takes over when it ends");

		// RESET
		press(3);
		seq->inputs[Endebyrdnes::RESET_INPUT].setVoltage(10.f);
		ticks(40);
		seq->inputs[Endebyrdnes::RESET_INPUT].setVoltage(0.f);
		ticks(40);
		check(seq->chosen == 0 && seq->player.waiting == -1 && seq->shown == 3, "RESET: back to the first pattern, the one waiting forgotten; what is on show stays");
		clocks(1);
		check(seq->player.pattern == 0 && seq->player.current == 0, "and the next clock plays its first step");

		// following
		seq->follow = true;
		m->params[X::CHAIN_PARAM].setValue(1.f);
		clocks(4);
		check(seq->player.pattern == 1 && seq->shown == 1, "with Follow on, the pattern on show moves with the one playing");
		seq->follow = false;
		m->params[X::CHAIN_PARAM].setValue(0.f);

		// copying and clearing, and what the patch keeps
		seq->copyPattern(2, 6);
		const bool copied = !seq->isEmpty(6) && seq->patterns[6][0].note == NOTE_C4 + 2;
		seq->patterns[6][0].note = NOTE_C4 + 9;
		check(copied && seq->patterns[2][0].note == NOTE_C4 + 2, "a pattern copied into another is laid there, and the two are then separate");
		seq->clearPattern(2);
		check(seq->isEmpty(2) && !seq->isEmpty(6), "clearing a pattern empties that one only");
		press(4);
		json_t* saved = seq->toJson();
		seq->onReset();
		seq->fromJson(saved);
		check(seq->patterns[6][0].note == NOTE_C4 + 9 && seq->patterns[7][3].active && seq->isEmpty(2) && seq->shown == 4 && seq->chosen == 4,
		      "saved and loaded, all eight patterns come back, with the one on show");
		// a patch from before there were eight: only "steps"
		json_t* data = json_object_get(saved, "data");
		json_t* old = json_object();
		json_object_set(old, "steps", json_object_get(data, "steps"));
		json_object_set(old, "viewOctave", json_object_get(data, "viewOctave"));
		seq->dataFromJson(old);
		json_decref(old);
		json_decref(saved);
		bool rest = true;
		for (int p = 1; p < MAX_PATTERNS; p++)
			rest = rest && seq->isEmpty(p);
		check(seq->patterns[0][0].active && seq->patterns[0][0].note == NOTE_C4 && rest && seq->shown == 0 && seq->chosen == 0,
		      "a patch from before there were eight: its sequence is the first pattern, and the other seven are empty");

		// with the expander bypassed, Endebyrdnes is on its own
		fresh();
		m->params[X::CHAIN_PARAM].setValue(1.f);
		press(2);
		ticks(4);
		const bool chained = seq->chainOn;
		APP->engine->bypassModule(m, true);
		for (int i = 0; i < 4; i++)
			seq->process(args);
		const bool alone = seq->expander() == NULL && !seq->chainOn;
		order.clear();
		for (int k = 0; k < 9; k++) {
			for (int i = 0; i < 480; i++) {
				seq->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(i >= 10 && i < 200 ? 10.f : 0.f);
				seq->process(args);
			}
			order += (char) ('1' + seq->player.pattern);
		}
		APP->engine->bypassModule(m, false);
		check(chained && alone && order == "333333333", "the expander bypassed: no chain, and Endebyrdnes plays the pattern that was chosen: " + order);
		seq->inputs[Endebyrdnes::RESET_INPUT].setVoltage(10.f);
		APP->engine->bypassModule(m, true);
		for (int i = 0; i < 40; i++)
			seq->process(args);
		seq->inputs[Endebyrdnes::RESET_INPUT].setVoltage(0.f);
		for (int i = 0; i < 40; i++)
			seq->process(args);
		APP->engine->bypassModule(m, false);
		check(seq->chosen == 2, "and on its own a RESET leaves the pattern where it is");

		fresh();
		seq->inputs[Endebyrdnes::CLOCK_INPUT].setVoltage(0.f);
		// Rack's tips window, if it is up, lies over the middle of the rack: away with it
		for (Widget* w : APP->scene->children)
			if (std::string(typeid(*w).name()).find("TipOverlay") != std::string::npos)
				w->requestDelete();
		// bring this module into the window, for the real click a few frames on
		const Vec here = getAbsoluteOffset(Vec(0.f, 0.f));
		APP->scene->rackScroll->offset = APP->scene->rackScroll->offset.plus(here.minus(Vec(300.f, 200.f)));
		phase = 1;
		waited = 0;
	}
#endif
};

Model* modelEndebyrdnesExpander = createModel<EndebyrdnesExpander, EndebyrdnesExpanderWidget>("EndebyrdnesExpander");
