// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Hearm: four industrial drum voices and a step sequencer to play them. The
// sound and the patterns are made in src/drum (no Rack code there); this file
// is the panel and the jacks.
#include "plugin.hpp"
#include "drum/Hearm.hpp"
#include "seq/Endebyrdnes.hpp" // for the clock divider and multiplier it shares with Endebyrdnes

using namespace hearm;

struct Hearm : Module {
	enum ParamId {
		ENUMS(TUNE_PARAM, NUM_VOICES), ENUMS(DECAY_PARAM, NUM_VOICES),
		ENUMS(A_PARAM, NUM_VOICES), ENUMS(B_PARAM, NUM_VOICES), ENUMS(C_PARAM, NUM_VOICES),
		ENUMS(DRIVE_PARAM, NUM_VOICES), ENUMS(RUST_PARAM, NUM_VOICES), ENUMS(LEVEL_PARAM, NUM_VOICES),
		ENUMS(HIT_PARAM, NUM_VOICES),
		OVERLOAD_PARAM,
		ENUMS(PAN_PARAM, NUM_VOICES), ENUMS(SOLO_PARAM, NUM_VOICES),
		// the random loop: how far it pushes, what it pushes, how long it is, how often it skips, and a new pattern
		ENUMS(RANDOM_PARAM, NUM_VOICES), ENUMS(TARGET_PARAM, NUM_VOICES), ENUMS(LOOP_PARAM, NUM_VOICES),
		ENUMS(SKIP_PARAM, NUM_VOICES), ENUMS(NEW_PARAM, NUM_VOICES),
		DUCK_PARAM, RECOVER_PARAM,
		// the sequencer
		RUN_PARAM, RATE_PARAM, ENUMS(PATTERN_PARAM, NUM_PATTERNS), ENUMS(STEP_PARAM, NUM_VOICES * NUM_STEPS),
		CHAIN_PARAM,
		FILTER_PARAM, WIDTH_PARAM, // the mix's band-pass
		SWING_PARAM,
		SAG_PARAM, MISFIRE_PARAM, DROPOUT_PARAM, // the faults
		REFILL_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		ENUMS(TRIG_INPUT, NUM_VOICES), ENUMS(ACCENT_INPUT, NUM_VOICES),
		ENUMS(TUNE_INPUT, NUM_VOICES), ENUMS(DECAY_INPUT, NUM_VOICES), ENUMS(A_INPUT, NUM_VOICES),
		RESET_INPUT,
		CLOCK_INPUT, RUN_INPUT, RATE_INPUT, PREV_INPUT, NEXT_INPUT, PATTERN_INPUT, ENUMS(MUTE_INPUT, NUM_VOICES),
		FILTER_INPUT,
		FAULT_INPUT,
		OVERLOAD_INPUT,
		WIDTH_INPUT,
		INPUTS_LEN
	};
	// MIX_OUTPUT is left, or mono. TRIG_OUTPUT: a pulse each time the voice is hit.
	enum OutputId { ENUMS(VOICE_OUTPUT, NUM_VOICES), MIX_OUTPUT, RIGHT_OUTPUT, ENUMS(TRIG_OUTPUT, NUM_VOICES), OUTPUTS_LEN };
	enum LightId {
		ENUMS(HIT_LIGHT, NUM_VOICES), ENUMS(SOLO_LIGHT, NUM_VOICES),
		RUN_LIGHT,
		// two each: bone for "set" or "chosen", red for the step playing or the pattern waiting
		ENUMS(PATTERN_LIGHT, NUM_PATTERNS * 2), ENUMS(STEP_LIGHT, NUM_VOICES * NUM_STEPS * 2),
		CHAIN_LIGHT,
		FAULT_LIGHT,
		REFILL_LIGHT,
		LIGHTS_LEN
	};

	struct DecayQuantity : ParamQuantity {
		int kind() { return paramId - DECAY_PARAM; }
		std::string getDisplayValueString() override {
			float s = decaySeconds(kind(), getValue());
			return s < 1.f ? string::f("%.0f", s * 1000.f) : string::f("%.2f", s);
		}
		std::string getUnit() override { return decaySeconds(kind(), getValue()) < 1.f ? " ms" : " s"; }
	};

	struct WidthQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return getValue() >= 1.f ? "Off" : string::f("%.1f", bandOctaves(getValue())); }
		std::string getUnit() override { return getValue() >= 1.f ? "" : " octaves"; }
	};

	// Spread a little, as a kit is seen from the front: the hat to the right, the metal opposite it.
	static constexpr float PAN_REST[NUM_VOICES] = {0.f, 0.1f, 0.35f, -0.35f};

	static const int LOOP_REST = 7; // eight steps

	Voice voices[NUM_VOICES];
	Loop loops[NUM_VOICES];
	Duck duck;
	// The faults: one supply for all four voices, and a trigger and a contact for each.
	Sag sag;
	Misfire misfires[NUM_VOICES];
	Dropout dropouts[NUM_VOICES];
	float faultShow = 0.f; // the most any fault has done since the light was last set
	float sagShown = 0.f;  // the droop as it stands, for the meter
	dsp::PulseGenerator trigPulses[NUM_VOICES]; // the voices' trigger outputs
	BandPass bandLeft, bandRight; // the mix's filter; in mono the left one is used
	dsp::SchmittTrigger triggers[NUM_VOICES], resetTrigger;
	dsp::BooleanTrigger buttons[NUM_VOICES], newButtons[NUM_VOICES];

	// The sequencer. Its clock, run and reset are read as Endebyrdnes reads them.
	Sequencer seq;
	Swing swing;
	endeb::ClockScaler scaler;
	enum RunMode { RUN_AUTO, RUN_TRIGGER, RUN_GATE, RUN_START };
	int runMode = RUN_AUTO;
	float sinceStep = 1e9f;   // seconds since the clock last called for a step
	bool stepDropped = false; // that step was not played, because it was stopped
	bool wasRunning = true;
	dsp::SchmittTrigger clockTrigger, runTrigger, prevTrigger, nextTrigger;
	dsp::BooleanTrigger patternButtons[NUM_PATTERNS], stepButtons[NUM_VOICES * NUM_STEPS];
	int lightDivider = 0;

	Hearm() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		// What a new module sounds like: tune, decay, the three character controls, drive, rust.
		static const float rest[NUM_VOICES][7] = {
			{0.f, 0.45f, 0.50f, 0.35f, 0.15f, 0.25f, 0.00f},
			{0.f, 0.40f, 0.60f, 0.55f, 0.00f, 0.20f, 0.25f},
			{0.f, 0.25f, 0.60f, 0.75f, 0.30f, 0.00f, 0.20f},
			{0.f, 0.50f, 0.62f, 0.55f, 0.30f, 0.30f, 0.00f},
		};
		static const char* const what[NUM_VOICES][3] = {
			{"how far the pitch drops", "how long the drop takes", "sine to square"},
			{"drum body to noise", "where the noise sits", "splits the attack into bursts"},
			{"noise to a cluster of squares", "high-pass cutoff", "the filter's resonance"},
			{"the second oscillator's multiple", "how hard it bends the first", "ring modulation"},
		};
		for (int k = 0; k < NUM_VOICES; k++) {
			std::string name = voiceName(k);
			configParam(TUNE_PARAM + k, -2.f, 2.f, rest[k][0], name + " tune", " Hz", 2.f, baseHz(k));
			configParam<DecayQuantity>(DECAY_PARAM + k, 0.f, 1.f, rest[k][1], name + " decay");
			for (int c = 0; c < 3; c++) {
				ParamQuantity* q = configParam(A_PARAM + NUM_VOICES * c + k, 0.f, 1.f, rest[k][2 + c],
				                               name + " " + string::lowercase(controlName(k, c)), "%", 0.f, 100.f);
				q->description = what[k][c];
			}
			configParam(DRIVE_PARAM + k, 0.f, 1.f, rest[k][5], name + " drive", "%", 0.f, 100.f)->description = "A lopsided overdrive";
			configParam(RUST_PARAM + k, 0.f, 1.f, rest[k][6], name + " rust", "%", 0.f, 100.f)->description =
				"Holds the sound to a low sample rate and a few bits";
			configParam(LEVEL_PARAM + k, 0.f, 1.f, 0.8f, name + " level", "%", 0.f, 100.f);
			configButton(HIT_PARAM + k, "Hit the " + string::lowercase(name));
			configParam(PAN_PARAM + k, -1.f, 1.f, PAN_REST[k], name + " pan", "%", 0.f, 100.f)->description =
				"Where it sits in the mix when both mix outputs are used (-100% left, 100% right)";
			configSwitch(SOLO_PARAM + k, 0.f, 1.f, 0.f, "Solo the " + string::lowercase(name), {"Off", "On"})->description =
				"With any solo on, only the soloed voices are heard, at the mix and at their own outputs";
			configInput(TRIG_INPUT + k, name + " trigger");
			configInput(ACCENT_INPUT + k, name + " accent (0 to 10 V, read at each hit; full with nothing plugged in)");
			configInput(TUNE_INPUT + k, name + " tune CV (1 V/oct)");
			configInput(DECAY_INPUT + k, name + " decay CV (10 V = the whole knob)");
			configInput(A_INPUT + k, name + " " + string::lowercase(controlName(k, 0)) + " CV (10 V = the whole knob)");
			configOutput(VOICE_OUTPUT + k, name + " alone, mono (plugging in takes it out of the mix)");
			configOutput(TRIG_OUTPUT + k, name + " trigger: a 10 V pulse each time it is hit, by its TRIG jack, the sequencer or its button, "
			             "once SKIP, the mutes and MISFIRE have had their say");
			voices[k].kind = k;
			voices[k].rng.seed(random::u32());

			configParam(RANDOM_PARAM + k, 0.f, 1.f, 0.f, name + " random", "%", 0.f, 100.f)->description =
				"How far each hit's step of the random loop pushes the setting chosen below it, up or down";
			std::vector<std::string> targets;
			for (int t = 0; t < NUM_TARGETS; t++)
				targets.push_back(targetName(k, t));
			configSwitch(TARGET_PARAM + k, 0.f, NUM_TARGETS - 1, TO_TUNE, name + " random pushes", targets);
			std::vector<std::string> lengths;
			for (int i = 0; i < NUM_LOOP_LENGTHS; i++)
				lengths.push_back(i == 0 ? "Free: every hit is new" : string::f("%d steps", loopLength(i)));
			configSwitch(LOOP_PARAM + k, 0.f, NUM_LOOP_LENGTHS - 1, LOOP_REST, name + " loop", lengths)->description =
				"How many hits before the random pushes and skips come round again. Shortening it throws away the steps "
				"beyond the new end, so lengthening it again brings new ones";
			configParam(SKIP_PARAM + k, 0.f, 1.f, 0.f, name + " skip", "%", 0.f, 100.f)->description =
				"The share of triggers left out. In a loop the same steps are left out each time round. The HIT button always sounds";
			configButton(NEW_PARAM + k, "A new random pattern for the " + string::lowercase(name));
			loops[k].seed(random::u32());
			misfires[k].rng.seed(random::u32());
			dropouts[k].rng.seed(random::u32());
		}
		configParam(OVERLOAD_PARAM, 0.f, 1.f, 0.f, "Overload", "%", 0.f, 100.f)->description = "Overdrives the whole mix";
		configParam(DUCK_PARAM, 0.f, 1.f, 0.f, "Duck", "%", 0.f, 100.f)->description =
			"How far each kick pushes the other three voices down, in the mix and at their own outputs";
		configParam(RECOVER_PARAM, 0.f, 1.f, 0.5f, "Duck recovery", " ms", 100.f, 20.f)->description =
			"How long the others take to come back up after a kick";
		configParam(FILTER_PARAM, 0.f, 1.f, 0.5f, "Mix filter centre", " Hz", 1024.f, 20.f)->description =
			"Where the band-pass filter on the mix sits. It does nothing while WIDTH is at full";
		configParam<WidthQuantity>(WIDTH_PARAM, 0.f, 1.f, 1.f, "Mix filter width")->description =
			"How wide a band the filter lets through, growing resonant as it narrows. At full the filter is off";
		configInput(FILTER_INPUT, "Mix filter centre CV (1 V/oct; 10 V is the whole knob)");
		configInput(OVERLOAD_INPUT, "Overload CV (10 V is the whole knob)");
		configInput(WIDTH_INPUT, "Mix filter width CV (10 V is the whole knob; negative voltages narrow the band from where the knob is)");
		configParam(SAG_PARAM, 0.f, 1.f, 0.f, "Sag", "%", 0.f, 100.f)->description =
			"Every hit draws on a supply the four voices share, which fills again in about a second. While it is low "
			"they play lower, shorter and quieter, so a busy pattern starves itself";
		configParam(MISFIRE_PARAM, 0.f, 1.f, 0.f, "Misfire", "%", 0.f, 100.f)->description =
			"The share of triggers that go wrong: late, twice in quick succession, or weak. The HIT buttons always play true";
		configParam(DROPOUT_PARAM, 0.f, 1.f, 0.f, "Dropout", "%", 0.f, 100.f)->description =
			"A bad contact on each voice: it cuts out for a moment, crackling as it goes and as it comes back. "
			"Further round is more often, and for longer";
		configSwitch(REFILL_PARAM, 0.f, 1.f, 0.f, "Refill the sag's supply",
		             {"Off: it fills only with time", "On: it is full again at the start of every bar"})->description =
			"A bar is the sequencer's eight steps, so with this on every bar starts the same. In a chain, each of the four patterns is a bar";
		getParamQuantity(REFILL_PARAM)->randomizeEnabled = false;
		configInput(FAULT_INPUT, "Fault amount: while plugged in, 0 to 10 V scales the three FAULT knobs together, so a gate turns the faults on and off");
		configLight(FAULT_LIGHT, "A fault is at work");
		configSwitch(RUN_PARAM, 0.f, 1.f, 1.f, "Run", {"Stopped", "Running"});
		std::vector<std::string> rates;
		for (int i = 0; i < endeb::NUM_RATES; i++)
			rates.push_back(endeb::rateName(i));
		configSwitch(RATE_PARAM, 0.f, endeb::NUM_RATES - 1, endeb::RATE_STRAIGHT, "Clock rate", rates);
		getParamQuantity(RUN_PARAM)->randomizeEnabled = false;
		getParamQuantity(RATE_PARAM)->randomizeEnabled = false;
		configSwitch(CHAIN_PARAM, 0.f, 1.f, 0.f, "Chain", {"Off: one pattern plays, chosen by hand", "On: the four play in turn, as one of 32 steps"})->description =
			"In a chain the pattern buttons choose which eight steps are on show";
		getParamQuantity(CHAIN_PARAM)->randomizeEnabled = false;
		configParam(SWING_PARAM, 0.f, 1.f, 0.f, "Swing", "%", 0.f, 25.f, 50.f)->description =
			"Holds back every second step of the sequencer. 50% is even, about 66% is a triplet feel, 75% is half a step late";
		getParamQuantity(SWING_PARAM)->randomizeEnabled = false;
		for (int p = 0; p < NUM_PATTERNS; p++)
			configButton(PATTERN_PARAM + p, string::f("Pattern %d", p + 1));
		for (int k = 0; k < NUM_VOICES; k++) {
			std::string name = voiceName(k);
			for (int i = 0; i < NUM_STEPS; i++)
				configButton(STEP_PARAM + NUM_STEPS * k + i, string::f("%s, step %d", name.c_str(), i + 1));
			configInput(MUTE_INPUT + k, name + " mute: while high, the sequencer's steps for it are left out (its TRIG jack and HIT button still play)");
		}
		configInput(CLOCK_INPUT, "Clock: each pulse plays the next step of the pattern");
		configInput(RESET_INPUT, "Reset: the next clock plays the first step of the first pattern, and every voice's random loop starts again from its first");
		configInput(RUN_INPUT, "Run (a clock module's run output: pulse or gate; see the menu)");
		configInput(RATE_INPUT, "Clock rate CV (10 V is the knob's whole range)");
		configInput(PREV_INPUT, "Previous pattern (trigger; not used in a chain)");
		configInput(NEXT_INPUT, "Next pattern (trigger; not used in a chain)");
		configInput(PATTERN_INPUT, "Pattern by voltage: 0 to 10 V in four equal parts (under 2.5 V is the first). While plugged in, it decides. Not used in a chain");
		configOutput(MIX_OUTPUT, "Mix, left; or the mix in mono when R is not used");
		configOutput(RIGHT_OUTPUT, "Mix, right; or the mix in mono when L is not used");
	}

	void onReset() override {
		for (int k = 0; k < NUM_VOICES; k++) {
			voices[k].reset();
			loops[k].restart();
			loops[k].held = 0.f;
		}
		duck.reset();
		sag.reset();
		for (int k = 0; k < NUM_VOICES; k++) {
			misfires[k].reset();
			dropouts[k].reset();
		}
		bandLeft.reset();
		bandRight.reset();
		seq = Sequencer();
		swing.reset();
		scaler = endeb::ClockScaler();
		runMode = RUN_AUTO;
	}

	void onRandomize(const RandomizeEvent& e) override {
		Module::onRandomize(e);
		// The pattern on show: a few kicks and snares, plenty of hats, the odd metal hit.
		static const float share[NUM_VOICES] = {0.3f, 0.2f, 0.6f, 0.15f};
		for (int k = 0; k < NUM_VOICES; k++) {
			loops[k].scramble();
			for (int i = 0; i < NUM_STEPS; i++)
				seq.on[seq.shown()][k][i] = random::uniform() < share[k];
		}
	}

	int rate() {
		return clamp((int) std::round(params[RATE_PARAM].getValue() + inputs[RATE_INPUT].getVoltage() * (endeb::NUM_RATES - 1) / 10.f),
		             0, endeb::NUM_RATES - 1);
	}
	bool isRunning() { return params[RUN_PARAM].getValue() > 0.5f; }
	void setRunning(bool run) { params[RUN_PARAM].setValue(run ? 1.f : 0.f); }
	// Running, but the clock it follows has stopped.
	bool isWaiting() { return isRunning() && inputs[CLOCK_INPUT].isConnected() && scaler.stalled(); }
	bool isMuted(int k) { return inputs[MUTE_INPUT + k].getVoltage() >= 1.f; }

	// The random patterns are kept with the patch, so a loop that was liked comes back as it was.
	json_t* dataToJson() override {
		json_t* root = json_object();
		json_t* all = json_array();
		for (int k = 0; k < NUM_VOICES; k++) {
			json_t* values = json_array();
			json_t* chances = json_array();
			for (int i = 0; i < Loop::MAX_STEPS; i++) {
				json_array_append_new(values, json_real(loops[k].value[i]));
				json_array_append_new(chances, json_real(loops[k].chance[i]));
			}
			json_t* one = json_object();
			json_object_set_new(one, "value", values);
			json_object_set_new(one, "chance", chances);
			json_array_append_new(all, one);
		}
		json_object_set_new(root, "loops", all);

		// each lane of each pattern as a number, its lowest bit the first step
		json_t* patterns = json_array();
		for (int p = 0; p < NUM_PATTERNS; p++) {
			json_t* lanes = json_array();
			for (int k = 0; k < NUM_VOICES; k++) {
				int bits = 0;
				for (int i = 0; i < NUM_STEPS; i++)
					bits |= seq.on[p][k][i] ? 1 << i : 0;
				json_array_append_new(lanes, json_integer(bits));
			}
			json_array_append_new(patterns, lanes);
		}
		json_object_set_new(root, "patterns", patterns);
		json_object_set_new(root, "pattern", json_integer(seq.pattern));
		json_object_set_new(root, "waitForEnd", json_boolean(seq.waitForEnd));
		json_object_set_new(root, "runMode", json_integer(runMode));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* patterns = json_object_get(root, "patterns");
		for (int p = 0; p < NUM_PATTERNS && json_is_array(patterns); p++) {
			json_t* lanes = json_array_get(patterns, p);
			for (int k = 0; k < NUM_VOICES; k++) {
				json_t* v = json_array_get(lanes, k);
				if (!json_is_integer(v))
					continue;
				int bits = (int) json_integer_value(v);
				for (int i = 0; i < NUM_STEPS; i++)
					seq.on[p][k][i] = (bits >> i) & 1;
			}
		}
		json_t* v;
		if ((v = json_object_get(root, "pattern")) && json_is_integer(v))
			seq.pattern = clamp((int) json_integer_value(v), 0, NUM_PATTERNS - 1);
		if ((v = json_object_get(root, "waitForEnd")))
			seq.waitForEnd = json_is_true(v);
		if ((v = json_object_get(root, "runMode")) && json_is_integer(v))
			runMode = clamp((int) json_integer_value(v), 0, 3);
		seq.queued = -1;
		seq.restart();

		json_t* all = json_object_get(root, "loops");
		if (!json_is_array(all))
			return;
		for (int k = 0; k < NUM_VOICES; k++) {
			json_t* one = json_array_get(all, k);
			json_t* values = json_object_get(one, "value");
			json_t* chances = json_object_get(one, "chance");
			for (int i = 0; i < Loop::MAX_STEPS; i++) {
				json_t* v = json_array_get(values, i);
				json_t* c = json_array_get(chances, i);
				if (json_is_number(v))
					loops[k].value[i] = clamp((float) json_number_value(v), -1.f, 1.f);
				if (json_is_number(c))
					loops[k].chance[i] = clamp((float) json_number_value(c), 0.f, 1.f);
			}
			loops[k].restart();
		}
	}

	Settings settings(int k) {
		Settings s;
		s.tune = params[TUNE_PARAM + k].getValue() + inputs[TUNE_INPUT + k].getVoltage();
		s.decay = clamp(params[DECAY_PARAM + k].getValue() + inputs[DECAY_INPUT + k].getVoltage() * 0.1f, 0.f, 1.f);
		s.a = clamp(params[A_PARAM + k].getValue() + inputs[A_INPUT + k].getVoltage() * 0.1f, 0.f, 1.f);
		s.b = params[B_PARAM + k].getValue();
		s.c = params[C_PARAM + k].getValue();
		s.drive = params[DRIVE_PARAM + k].getValue();
		s.rust = params[RUST_PARAM + k].getValue();
		s.level = params[LEVEL_PARAM + k].getValue();
		return s;
	}

	void process(const ProcessArgs& args) override {
		bool solo[NUM_VOICES], anySolo = false;
		for (int k = 0; k < NUM_VOICES; k++) {
			solo[k] = params[SOLO_PARAM + k].getValue() > 0.5f;
			anySolo = anySolo || solo[k];
		}
		// Stereo only when both mix outputs are used; either one alone carries the mix in mono.
		bool stereo = outputs[MIX_OUTPUT].isConnected() && outputs[RIGHT_OUTPUT].isConnected();
		// ---- the sequencer: which pattern, then the transport, then the step
		seq.setChain(params[CHAIN_PARAM].getValue() > 0.5f);
		for (int p = 0; p < NUM_PATTERNS; p++)
			if (patternButtons[p].process(params[PATTERN_PARAM + p].getValue() > 0.5f))
				seq.choose(p);
		// In a chain the patterns follow one another by themselves, and the jacks that choose one are not read.
		bool previous = prevTrigger.process(inputs[PREV_INPUT].getVoltage(), 0.1f, 1.f);
		bool next = nextTrigger.process(inputs[NEXT_INPUT].getVoltage(), 0.1f, 1.f);
		if (previous && !seq.chain)
			seq.previous();
		if (next && !seq.chain)
			seq.next();
		if (inputs[PATTERN_INPUT].isConnected() && !seq.chain) {
			int p = patternFromVolts(inputs[PATTERN_INPUT].getVoltage());
			if (p != seq.wanted())
				seq.choose(p);
		}
		for (int b = 0; b < NUM_VOICES * NUM_STEPS; b++)
			if (stepButtons[b].process(params[STEP_PARAM + b].getValue() > 0.5f))
				seq.toggle(b / NUM_STEPS, b % NUM_STEPS);

		// The RUN input, as on Endebyrdnes and Bevegelser.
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
		// The clock, divided or multiplied, is what steps the pattern. It is
		// followed while stopped too, so a restart falls in with it.
		bool step = scaler.process(args.sampleTime);
		if (clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 1.f))
			step = scaler.clock(rate()) || step;
		if (sinceStep < 100.f)
			sinceStep += args.sampleTime;
		// A clock module starting sends its first clock, its reset and its run
		// together, in any order. Whichever way round, that first clock is step one.
		if (running && !wasRunning && stepDropped
		    && (sinceStep < 1e-3f || (!scaler.stalled() && scaler.stallEndAge < endeb::START_WINDOW && sinceStep <= scaler.stallEndAge + 1e-3f)))
			step = true; // the step that came just before the start
		if (resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f)) {
			bool recent = sinceStep < 1e-3f; // a step within the last millisecond belongs after the reset
			seq.restart();
			scaler.reset();
			swing.drop();
			for (int k = 0; k < NUM_VOICES; k++)
				loops[k].restart();
			if (recent)
				step = scaler.begin(rate()) || step;
		}
		// Swing: the second step of each pair is held back a share of the time between
		// the clock's steps, and played when that time has passed.
		const int stepBefore = seq.step;
		unsigned plays = 0u;
		bool due = swing.process(args.sampleTime);
		if (!running)
			swing.drop();
		else if (due)
			plays |= seq.clock();
		if (step) {
			sinceStep = 0.f;
			stepDropped = !running;
			if (running && swing.flush())
				plays |= seq.clock(); // the clock has caught up with a step still held
			swing.mark();
			if (running && !swing.hold((seq.step + 1) % 2 == 1, params[SWING_PARAM].getValue()))
				plays |= seq.clock();
		}
		wasRunning = running;
		// REFILL: the first step of a bar finds the supply full, before its own hits draw on it.
		if (seq.step == 0 && stepBefore != 0 && params[REFILL_PARAM].getValue() > 0.5f)
			sag.refill();

		// ---- the faults. With the FAULT jack in use, its voltage scales all three.
		float fault = inputs[FAULT_INPUT].isConnected() ? clamp(inputs[FAULT_INPUT].getVoltage() * 0.1f, 0.f, 1.f) : 1.f;
		float droop = sag.process(params[SAG_PARAM].getValue() * fault, args.sampleRate);
		float sagging = sagGain(droop);
		float misfire = params[MISFIRE_PARAM].getValue() * fault;
		float dropout = params[DROPOUT_PARAM].getValue() * fault;
		faultShow = std::max(faultShow, droop);
		sagShown = droop;

		// ---- the voices
		float mono = 0.f, left = 0.f, right = 0.f, ducked = 1.f;
		for (int k = 0; k < NUM_VOICES; k++) {
			if (newButtons[k].process(params[NEW_PARAM + k].getValue() > 0.5f))
				loops[k].scramble();
			bool hit = triggers[k].process(inputs[TRIG_INPUT + k].getVoltage(), 0.1f, 1.f);
			// the sequencer's step for this voice, unless its lane is muted
			if (((plays >> k) & 1u) && !isMuted(k))
				hit = true;
			bool pressed = buttons[k].process(params[HIT_PARAM + k].getValue() > 0.5f);
			// Every hit takes the next step of the voice's loop, which may leave it out. The button always sounds.
			bool sounds = false;
			if (hit || pressed) {
				int steps = loopLength((int) std::round(params[LOOP_PARAM + k].getValue()));
				sounds = loops[k].hit(steps, pressed ? 0.f : params[SKIP_PARAM + k].getValue());
			}
			// The loop's push stays as the last hit left it until the next hit that sounds.
			// A low supply pulls the voice down with it.
			Settings s = sagged(pushed(settings(k), (int) std::round(params[TARGET_PARAM + k].getValue()),
			                           params[RANDOM_PARAM + k].getValue(), loops[k].held), droop);
			// A misfire may weaken the hit, keep it for later, or send a second after it. The button plays true.
			float strength = 1.f;
			bool fires = sounds && (pressed || misfires[k].hit(misfire, strength));
			if (sounds && !pressed && (!fires || strength < 1.f || misfires[k].pending))
				faultShow = 1.f;
			if (misfires[k].process(args.sampleTime, strength))
				fires = true;
			if (fires) {
				float accent = 1.f;
				if (inputs[ACCENT_INPUT + k].isConnected())
					accent = clamp(inputs[ACCENT_INPUT + k].getVoltage() * 0.1f, 0.f, 1.f);
				accent *= strength;
				voices[k].trigger(accent, s);
				sag.hit(k, accent);
				if (k == KICK)
					duck.hit(accent);
				trigPulses[k].trigger(1e-3f);
			}
			outputs[TRIG_OUTPUT + k].setVoltage(trigPulses[k].process(args.sampleTime) ? 10.f : 0.f);
			float v = voices[k].process(s, args.sampleRate) * sagging;
			// a bad contact on the way out
			float contact = dropouts[k].process(dropout, args.sampleRate);
			if (contact == 0.f && voices[k].sounding())
				faultShow = 1.f;
			v *= contact;
			// Each kick pushes the other three down. The kick comes first, so they follow it in the same sample.
			if (k == KICK)
				ducked = duck.process(params[DUCK_PARAM].getValue(), duckSeconds(params[RECOVER_PARAM].getValue()), args.sampleRate);
			else
				v *= ducked;
			// A voice silenced by another's solo still plays on underneath, so it comes back mid-hit.
			if (anySolo && !solo[k])
				v = 0.f;
			outputs[VOICE_OUTPUT + k].setVoltage(v);
			if (outputs[VOICE_OUTPUT + k].isConnected())
				continue;
			mono += v;
			if (stereo) {
				float gl = 1.f, gr = 1.f;
				panGains(params[PAN_PARAM + k].getValue(), gl, gr);
				left += gl * v;
				right += gr * v;
			}
		}
		// The mix: the band-pass, then the overload and its ceiling.
		float amount = clamp(params[OVERLOAD_PARAM].getValue() + inputs[OVERLOAD_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		float centre = params[FILTER_PARAM].getValue() + inputs[FILTER_INPUT].getVoltage() * 0.1f;
		float width = clamp(params[WIDTH_PARAM].getValue() + inputs[WIDTH_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		if (stereo) {
			outputs[MIX_OUTPUT].setVoltage(overload(bandLeft.process(left, centre, width, args.sampleRate), amount));
			outputs[RIGHT_OUTPUT].setVoltage(overload(bandRight.process(right, centre, width, args.sampleRate), amount));
		}
		else {
			float v = overload(bandLeft.process(mono, centre, width, args.sampleRate), amount);
			outputs[MIX_OUTPUT].setVoltage(v);
			outputs[RIGHT_OUTPUT].setVoltage(v);
		}

		if (++lightDivider >= 64) {
			lightDivider = 0;
			for (int k = 0; k < NUM_VOICES; k++) {
				lights[HIT_LIGHT + k].setBrightnessSmooth(voices[k].env * voices[k].accent, 64.f * args.sampleTime);
				lights[SOLO_LIGHT + k].setBrightness(solo[k] ? 1.f : 0.f);
				// The steps of the pattern on show: bone where set (dimmer on a muted lane), red where it is playing.
				bool muted = isMuted(k);
				for (int i = 0; i < NUM_STEPS; i++) {
					bool on = seq.on[seq.shown()][k][i], here = seq.step == i && seq.pattern == seq.shown();
					int id = STEP_LIGHT + 2 * (NUM_STEPS * k + i);
					lights[id].setBrightness(on && !here ? (muted ? 0.3f : 0.85f) : 0.f);
					lights[id + 1].setBrightness(here ? (on && !muted ? 1.f : 0.3f) : 0.f);
				}
			}
			// The pattern on show is bright, the others faint if they have steps and dark if empty.
			// Red is the pattern waiting its turn or, in a chain, the one playing.
			for (int p = 0; p < NUM_PATTERNS; p++) {
				bool red = seq.chain ? (p == seq.pattern && seq.step >= 0) : p == seq.queued;
				lights[PATTERN_LIGHT + 2 * p].setBrightness(p == seq.shown() ? (red ? 0.45f : 0.85f) : (seq.isEmpty(p) ? 0.f : 0.12f));
				lights[PATTERN_LIGHT + 2 * p + 1].setBrightness(red ? 0.8f : 0.f);
			}
			lights[CHAIN_LIGHT].setBrightness(seq.chain ? 1.f : 0.f);
			lights[RUN_LIGHT].setBrightness(running ? (isWaiting() ? 0.25f : 1.f) : 0.f); // dim while its clock is stopped
			lights[REFILL_LIGHT].setBrightness(params[REFILL_PARAM].getValue() > 0.5f ? 1.f : 0.f);
			lights[FAULT_LIGHT].setBrightnessSmooth(faultShow, 64.f * args.sampleTime);
			faultShow = 0.f;
		}
	}
};

constexpr float Hearm::PAN_REST[NUM_VOICES];
const int Hearm::LOOP_REST;

// ---------------------------------------------------------------- widget

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TABloodLight : TBase {
	TABloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

template <typename TBase = GrayModuleLightWidget>
struct TABoneLight : TBase {
	TABoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};

// Two lights in one, for the sequencer's buttons: bone, then red.
template <typename TBase = GrayModuleLightWidget>
struct TAStepLight : TBase {
	TAStepLight() {
		this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2));
		this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26));
	}
};

// A pattern's button. Right-clicking it offers to copy the pattern into the next empty one.
struct PatternButton : VCVLightBezel<TAStepLight<>> {
	void appendContextMenu(Menu* menu) override {
		Hearm* m = dynamic_cast<Hearm*>(module);
		if (!m)
			return;
		const int from = paramId - Hearm::PATTERN_PARAM;
		const int to = m->seq.nextEmpty(from);
		std::string text = "Copy to the next empty pattern";
		if (m->seq.isEmpty(from))
			text += " (this one is empty)";
		else if (to < 0)
			text += " (none is empty)";
		else
			text += string::f(" (%d)", to + 1);
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem(text, "", [=]() { m->seq.copy(from, m->seq.nextEmpty(from)); }, to < 0 || m->seq.isEmpty(from)));
	}
};

// Where things sit, in pixels (the panel is 825 by 380). The sequencer is on
// the left, 255 wide. Then each voice is a column 114 wide, three controls
// across: the first two columns of knobs are its sound, the third is its
// random loop. The mix has the column at the right, 100 wide, two knobs across.
const float PANEL_W = 885.f;
const float SEQ_W = 255.f;
const float STEP_X = 61.f, STEP_DX = 26.f;             // the eight step buttons of a lane
const float SEQ_SLOT[4] = {74.f, 126.f, 178.f, 230.f}; // the sequencer's jacks, under each pair of steps
const float LANE_NAME_X = 44.f;                        // lane names end here, left of their buttons
const float SEQ_TOP[3] = {165.f, 203.f, 243.f};        // RUN and SWING over the fifth and eighth steps, RATE midway
const float COLUMN_X = 14.f + SEQ_W, COLUMN_W = 114.f;
const float SLOT_DX[3] = {21.f, 57.f, 93.f};
const float OUT_DX[2] = {39.f, 75.f}; // a voice's two outputs, side by side on its plate
const float NAME_Y = 42.5f;
const float KNOB_Y[5] = {70.f, 106.f, 142.f, 178.f, 214.f};
const float ROW_TRIG = 258.f, ROW_CV = 295.f, ROW_IO = 348.f;
const float FAULT_W = 60.f, FAULT_X = COLUMN_X + 4.f * COLUMN_W + FAULT_W / 2.f; // the faults: one narrow column
const float MIX_X = COLUMN_X + 4.f * COLUMN_W + FAULT_W + 50.f, ROW_LEFT = 300.f; // the mix's two outputs are one above the other
const float MIX_DX = 23.f;                                             // its knobs sit this far either side of its middle
const float LOGO_Y = 232.f;                                            // between the mix's controls and its outputs
// The faults' column, a row each like the voices': SAG, its supply's meter, REFILL, MISFIRE, DROPOUT.
const float METER_W = 16.f, METER_SEGMENT = 3.f, METER_PITCH = 4.f; // the meter is the size of a knob
const int METER_SEGMENTS = 6;
const float PRINT_STRENGTH = 0.11f;          // how visible the background print is, 0 to 1
const float PRINT_TOP = 35.f, PRINT_BOTTOM = 310.f; // it stands whole between these, behind the voices' controls

float columnX(int k) { return COLUMN_X + COLUMN_W * k; }

std::string upper(std::string s) {
	for (char& c : s)
		c = (char) std::toupper((unsigned char) c);
	return s;
}

// The sag meter: the supply as the voices feel it. Full is every segment lit; it empties from the top as
// the supply is drawn down, and the last two segments are red.
struct SagMeter : TransparentWidget {
	Hearm* module = nullptr;

	void segments(NVGcontext* vg, bool lit) {
		const float left = module ? clamp(1.f - module->sagShown, 0.f, 1.f) * METER_SEGMENTS : (float) METER_SEGMENTS;
		for (int i = 0; i < METER_SEGMENTS; i++) {
			// segment 0 is the lowest
			const float y = box.size.y - METER_SEGMENT - METER_PITCH * i;
			const float share = clamp(left - i, 0.f, 1.f);
			nvgBeginPath(vg);
			nvgRect(vg, 0.f, y, box.size.x, METER_SEGMENT);
			if (!lit)
				nvgFillColor(vg, nvgRGB(0x24, 0x23, 0x20));
			else if (i < 2)
				nvgFillColor(vg, nvgRGBAf(0xe0 / 255.f, 0x1c / 255.f, 0x26 / 255.f, share));
			else
				nvgFillColor(vg, nvgRGBAf(0xf2 / 255.f, 0xee / 255.f, 0xe2 / 255.f, share));
			nvgFill(vg);
		}
	}
	void draw(const DrawArgs& args) override { segments(args.vg, false); }
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1)
			segments(args.vg, true);
		Widget::drawLayer(args, layer);
	}
};

struct HearmLabels : TransparentWidget {
	Hearm* module = nullptr;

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
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);

		// The linoprint, whole, behind the four voices' controls: pale on the black and very faint.
		std::shared_ptr<window::Image> print = APP->window->loadImage(asset::plugin(pluginInstance, "res/hearm-bird.png"));
		if (print && print->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, print->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float h = PRINT_BOTTOM - PRINT_TOP, w = h * iw / ih;
				const float x = COLUMN_X + 2.f * COLUMN_W - w / 2.f, y = PRINT_TOP;
				nvgBeginPath(vg);
				nvgRect(vg, x, y, w, h);
				nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, print->handle, PRINT_STRENGTH));
				nvgFill(vg);
			}
		}

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 42.f, h = w * ih / iw;
				const float x = MIX_X - w / 2.f, y = LOGO_Y - h / 2.f;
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
		float end = nvgText(vg, 16.f, 21.f, "HEARM", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 8.f, 21.f, "DRUM ENGINE", NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, PANEL_W - 14.f, 21.f, "RASKELD MODULAR", NULL);

		// ---- the sequencer
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 8.5f);
		nvgTextLetterSpacing(vg, 4.f);
		nvgText(vg, 14.f + SEQ_W / 2.f + 2.f, NAME_Y, "SEQUENCE", NULL);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgText(vg, STEP_X + 1.5f * STEP_DX + 0.75f, KNOB_Y[0] - 16.5f, "PATTERN", NULL);
		nvgText(vg, SEQ_TOP[0] + 0.75f, KNOB_Y[0] - 16.5f, "RUN", NULL);
		nvgText(vg, SEQ_TOP[2] + 0.75f, KNOB_Y[0] - 16.5f, "SWING", NULL);
		// the clock rate as it stands with its CV added, in red like the loops' settings
		std::string rateText = std::string("RATE ") + endeb::rateName(module ? module->rate() : endeb::RATE_STRAIGHT);
		nvgFillColor(vg, blood);
		nvgText(vg, SEQ_TOP[1] + 0.75f, KNOB_Y[0] - 16.5f, rateText.c_str(), NULL);
		nvgFillColor(vg, bone);
		static const char* const transport[4] = {"CLOCK", "RESET", "RUN", "RATE"};
		static const char* const choosing[3] = {"PREV", "NEXT", "PATTERN"};
		for (int i = 0; i < 4; i++) {
			nvgText(vg, SEQ_SLOT[i] + 0.75f, ROW_TRIG - 17.5f, transport[i], NULL);
			nvgText(vg, SEQ_SLOT[i] + 0.75f, ROW_CV - 17.5f, i < 3 ? choosing[i] : "CHAIN", NULL);
			nvgText(vg, SEQ_SLOT[i] + 0.75f, ROW_IO - 17.5f, upper(voiceName(i)).c_str(), NULL);
		}
		// each lane's name to the left of its buttons, and MUTE to the left of the mute jacks
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
		for (int k = 0; k < NUM_VOICES; k++)
			nvgText(vg, LANE_NAME_X, KNOB_Y[k + 1] + 0.5f, upper(voiceName(k)).c_str(), NULL);
		nvgText(vg, LANE_NAME_X, ROW_IO + 0.5f, "MUTE", NULL);

		// ---- the voices
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		for (int k = 0; k < NUM_VOICES; k++) {
			const float x = columnX(k);
			// the voice's name, over its column
			nvgFillColor(vg, bone);
			nvgFontSize(vg, 8.5f);
			nvgTextLetterSpacing(vg, 4.f);
			nvgText(vg, x + COLUMN_W / 2.f + 2.f, NAME_Y, upper(voiceName(k)).c_str(), NULL);

			nvgFontSize(vg, 6.4f);
			nvgTextLetterSpacing(vg, 1.5f);
			// What the loop pushes and how long it is are written under RANDOM as they stand, in red.
			int target = TO_TUNE, steps = loopLength(Hearm::LOOP_REST);
			if (module) {
				target = (int) std::round(module->params[Hearm::TARGET_PARAM + k].getValue());
				steps = loopLength((int) std::round(module->params[Hearm::LOOP_PARAM + k].getValue()));
			}
			const std::string knobs[15] = {"TUNE", "DECAY", "RANDOM",
			                               upper(controlName(k, 0)), upper(controlName(k, 1)), upper(targetName(k, target)),
			                               upper(controlName(k, 2)), "DRIVE", steps > 0 ? string::f("LOOP %d", steps) : std::string("FREE"),
			                               "RUST", "LEVEL", "SKIP",
			                               "PAN", "SOLO", "NEW"};
			for (int i = 0; i < 15; i++) {
				nvgFillColor(vg, i == 5 || i == 8 ? blood : bone);
				nvgText(vg, x + SLOT_DX[i % 3] + 0.75f, KNOB_Y[i / 3] - 16.5f, knobs[i].c_str(), NULL);
			}

			const std::string top[3] = {"TRIG", "HIT", "ACC"};
			const std::string cv[3] = {"TUNE", "DECAY", upper(controlName(k, 0))};
			for (int i = 0; i < 3; i++) {
				nvgFillColor(vg, i == 1 ? ash : bone);
				nvgText(vg, x + SLOT_DX[i] + 0.75f, ROW_TRIG - 17.5f, top[i].c_str(), NULL);
				nvgFillColor(vg, bone);
				nvgText(vg, x + SLOT_DX[i] + 0.75f, ROW_CV - 17.5f, cv[i].c_str(), NULL);
			}
			// the voice's own two outputs, on its bone plate: its sound and its triggers
			nvgFillColor(vg, ink);
			nvgText(vg, x + OUT_DX[0] + 0.75f, ROW_IO - 17.5f, "OUT", NULL);
			nvgText(vg, x + OUT_DX[1] + 0.75f, ROW_IO - 17.5f, "TRIG", NULL);
		}

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 8.5f);
		nvgTextLetterSpacing(vg, 4.f);
		nvgText(vg, FAULT_X + 2.f, NAME_Y, "FAULT", NULL);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		static const char* const faults[5] = {"SAG", "SUPPLY", "REFILL", "MISFIRE", "DROPOUT"};
		for (int i = 0; i < 5; i++)
			nvgText(vg, FAULT_X + 0.75f, KNOB_Y[i] - 16.5f, faults[i], NULL);
		nvgText(vg, FAULT_X + 0.75f, ROW_TRIG - 17.5f, "AMOUNT", NULL);
		nvgText(vg, FAULT_X + 0.75f, ROW_CV - 17.5f, "ACTIVE", NULL);

		nvgFontSize(vg, 8.5f);
		nvgTextLetterSpacing(vg, 4.f);
		nvgText(vg, MIX_X + 2.f, NAME_Y, "MIX", NULL);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		// In the order the sound meets them: the duck, the filter, the overload. FILTER, WIDTH and
		// OVERLOAD each have their CV jack beside them.
		nvgText(vg, MIX_X - MIX_DX + 0.75f, KNOB_Y[0] - 16.5f, "DUCK", NULL);
		nvgText(vg, MIX_X + MIX_DX + 0.75f, KNOB_Y[0] - 16.5f, "RECOVER", NULL);
		nvgText(vg, MIX_X - MIX_DX + 0.75f, KNOB_Y[1] - 16.5f, "FILTER", NULL);
		nvgText(vg, MIX_X + MIX_DX + 0.75f, KNOB_Y[1] - 16.5f, "CV", NULL);
		nvgText(vg, MIX_X - MIX_DX + 0.75f, KNOB_Y[2] - 16.5f, "WIDTH", NULL);
		nvgText(vg, MIX_X + MIX_DX + 0.75f, KNOB_Y[2] - 16.5f, "CV", NULL);
		nvgText(vg, MIX_X - MIX_DX + 0.75f, KNOB_Y[3] - 16.5f, "OVERLOAD", NULL);
		nvgText(vg, MIX_X + MIX_DX + 0.75f, KNOB_Y[3] - 16.5f, "CV", NULL);
		nvgFillColor(vg, ink);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, MIX_X + 0.5f, ROW_LEFT - 17.5f, "L/MONO", NULL);
		nvgText(vg, MIX_X + 0.5f, ROW_IO - 17.5f, "R", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct HearmWidget : ModuleWidget {
	HearmWidget(Hearm* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Hearm.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		HearmLabels* labels = new HearmLabels;
		labels->box.size = box.size;
		labels->module = module;
		addChild(labels);

		// Row by row, three across; the last row's second and third places are the SOLO latch and the NEW button.
		static const int knobs[13] = {Hearm::TUNE_PARAM, Hearm::DECAY_PARAM, Hearm::RANDOM_PARAM,
		                              Hearm::A_PARAM, Hearm::B_PARAM, Hearm::TARGET_PARAM,
		                              Hearm::C_PARAM, Hearm::DRIVE_PARAM, Hearm::LOOP_PARAM,
		                              Hearm::RUST_PARAM, Hearm::LEVEL_PARAM, Hearm::SKIP_PARAM,
		                              Hearm::PAN_PARAM};
		for (int k = 0; k < NUM_VOICES; k++) {
			const float x = columnX(k);
			for (int i = 0; i < 13; i++)
				addParam(createParamCentered<RoundSmallBlackKnob>(Vec(x + SLOT_DX[i % 3], KNOB_Y[i / 3]), module, knobs[i] + k));
			addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TABoneLight<>>>>(
				Vec(x + SLOT_DX[1], KNOB_Y[4]), module, Hearm::SOLO_PARAM + k, Hearm::SOLO_LIGHT + k));
			addParam(createParamCentered<VCVButton>(Vec(x + SLOT_DX[2], KNOB_Y[4]), module, Hearm::NEW_PARAM + k));
			addInput(createInputCentered<PJ301MPort>(Vec(x + SLOT_DX[0], ROW_TRIG), module, Hearm::TRIG_INPUT + k));
			addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TABloodLight<>>>>(
				Vec(x + SLOT_DX[1], ROW_TRIG), module, Hearm::HIT_PARAM + k, Hearm::HIT_LIGHT + k));
			addInput(createInputCentered<PJ301MPort>(Vec(x + SLOT_DX[2], ROW_TRIG), module, Hearm::ACCENT_INPUT + k));
			addInput(createInputCentered<PJ301MPort>(Vec(x + SLOT_DX[0], ROW_CV), module, Hearm::TUNE_INPUT + k));
			addInput(createInputCentered<PJ301MPort>(Vec(x + SLOT_DX[1], ROW_CV), module, Hearm::DECAY_INPUT + k));
			addInput(createInputCentered<PJ301MPort>(Vec(x + SLOT_DX[2], ROW_CV), module, Hearm::A_INPUT + k));
			addOutput(createOutputCentered<PJ301MPort>(Vec(x + OUT_DX[0], ROW_IO), module, Hearm::VOICE_OUTPUT + k));
			addOutput(createOutputCentered<PJ301MPort>(Vec(x + OUT_DX[1], ROW_IO), module, Hearm::TRIG_OUTPUT + k));
		}
		// The faults: the sag with its meter and REFILL under it, then the other two; below, the jack that
		// scales all three and a light that shows when one is at work.
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(FAULT_X, KNOB_Y[0]), module, Hearm::SAG_PARAM));
		SagMeter* meter = new SagMeter;
		meter->module = module;
		meter->box.size = Vec(METER_W, METER_PITCH * (METER_SEGMENTS - 1) + METER_SEGMENT);
		meter->box.pos = Vec(FAULT_X - METER_W / 2.f, KNOB_Y[1] - meter->box.size.y / 2.f);
		addChild(meter);
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TABoneLight<>>>>(
			Vec(FAULT_X, KNOB_Y[2]), module, Hearm::REFILL_PARAM, Hearm::REFILL_LIGHT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(FAULT_X, KNOB_Y[3]), module, Hearm::MISFIRE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(FAULT_X, KNOB_Y[4]), module, Hearm::DROPOUT_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(FAULT_X, ROW_TRIG), module, Hearm::FAULT_INPUT));
		addChild(createLightCentered<MediumLight<TABloodLight<>>>(Vec(FAULT_X, ROW_CV), module, Hearm::FAULT_LIGHT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(MIX_X - MIX_DX, KNOB_Y[0]), module, Hearm::DUCK_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(MIX_X + MIX_DX, KNOB_Y[0]), module, Hearm::RECOVER_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(MIX_X - MIX_DX, KNOB_Y[1]), module, Hearm::FILTER_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(MIX_X + MIX_DX, KNOB_Y[1]), module, Hearm::FILTER_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(MIX_X - MIX_DX, KNOB_Y[2]), module, Hearm::WIDTH_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(MIX_X + MIX_DX, KNOB_Y[2]), module, Hearm::WIDTH_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(MIX_X - MIX_DX, KNOB_Y[3]), module, Hearm::OVERLOAD_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(MIX_X + MIX_DX, KNOB_Y[3]), module, Hearm::OVERLOAD_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(MIX_X, ROW_LEFT), module, Hearm::MIX_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(MIX_X, ROW_IO), module, Hearm::RIGHT_OUTPUT));

		// The sequencer: the four patterns, RUN and RATE along the top; a lane of eight steps for each voice;
		// then its jacks, with the mutes in the bottom row.
		for (int p = 0; p < NUM_PATTERNS; p++)
			addParam(createLightParamCentered<PatternButton>(
				Vec(STEP_X + STEP_DX * p, KNOB_Y[0]), module, Hearm::PATTERN_PARAM + p, Hearm::PATTERN_LIGHT + 2 * p));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TABloodLight<>>>>(
			Vec(SEQ_TOP[0], KNOB_Y[0]), module, Hearm::RUN_PARAM, Hearm::RUN_LIGHT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(SEQ_TOP[1], KNOB_Y[0]), module, Hearm::RATE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(SEQ_TOP[2], KNOB_Y[0]), module, Hearm::SWING_PARAM));
		for (int k = 0; k < NUM_VOICES; k++) {
			for (int i = 0; i < NUM_STEPS; i++)
				addParam(createLightParamCentered<VCVLightBezel<TAStepLight<>>>(
					Vec(STEP_X + STEP_DX * i, KNOB_Y[k + 1]), module, Hearm::STEP_PARAM + NUM_STEPS * k + i,
					Hearm::STEP_LIGHT + 2 * (NUM_STEPS * k + i)));
			addInput(createInputCentered<PJ301MPort>(Vec(SEQ_SLOT[k], ROW_IO), module, Hearm::MUTE_INPUT + k));
		}
		static const int transport[4] = {Hearm::CLOCK_INPUT, Hearm::RESET_INPUT, Hearm::RUN_INPUT, Hearm::RATE_INPUT};
		static const int choosing[3] = {Hearm::PREV_INPUT, Hearm::NEXT_INPUT, Hearm::PATTERN_INPUT};
		for (int i = 0; i < 4; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(SEQ_SLOT[i], ROW_TRIG), module, transport[i]));
		for (int i = 0; i < 3; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(SEQ_SLOT[i], ROW_CV), module, choosing[i]));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TABoneLight<>>>>(
			Vec(SEQ_SLOT[3], ROW_CV), module, Hearm::CHAIN_PARAM, Hearm::CHAIN_LIGHT));
	}

	void appendContextMenu(Menu* menu) override {
		Hearm* m = dynamic_cast<Hearm*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("RUN input", {"Automatic (start pulse, start/stop pulses or run gate)", "Trigger toggles run", "Gate: runs while high", "Start pulse: always starts"},
			[=]() { return (size_t) m->runMode; },
			[=](size_t i) { m->runMode = clamp((int) i, 0, 3); }));
		menu->addChild(createIndexSubmenuItem("A newly chosen pattern starts", {"At the next step", "When the one playing ends"},
			[=]() { return (size_t) (m->seq.waitForEnd ? 1 : 0); },
			[=](size_t i) { m->seq.waitForEnd = i == 1; }));
		menu->addChild(createIndexSubmenuItem("Copy this pattern to", {"Pattern 1", "Pattern 2", "Pattern 3", "Pattern 4"},
			[=]() { return (size_t) m->seq.shown(); },
			[=](size_t i) { m->seq.copy(m->seq.shown(), (int) i); }));
		menu->addChild(createMenuItem("Clear this pattern", "", [=]() { m->seq.clear(m->seq.shown()); }));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: Rack does not run process() without an audio
	// device, so drive it directly and log what came out, to
	// hearm-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Hearm* m = dynamic_cast<Hearm*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("hearm-selftest.log").c_str(), "w");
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
		const int OUTS = Hearm::OUTPUTS_LEN;
		float peak[Hearm::OUTPUTS_LEN];
		bool finite = true;
		// Runs the module, noting the loudest each output got.
		auto run = [&](int samples) {
			for (int o = 0; o < OUTS; o++)
				peak[o] = 0.f;
			for (int i = 0; i < samples; i++) {
				m->process(args);
				args.frame++;
				for (int o = 0; o < OUTS; o++) {
					float v = m->outputs[o].getVoltage();
					finite = finite && std::isfinite(v);
					peak[o] = std::max(peak[o], std::fabs(v));
				}
			}
		};
		// A trigger pulse into one voice, then `samples` of its sound.
		auto pulse = [&](int k, int samples) {
			m->inputs[Hearm::TRIG_INPUT + k].channels = 1;
			m->inputs[Hearm::TRIG_INPUT + k].setVoltage(0.f);
			run(8);
			m->inputs[Hearm::TRIG_INPUT + k].setVoltage(10.f);
			run(48);
			float early[Hearm::OUTPUTS_LEN];
			for (int o = 0; o < OUTS; o++)
				early[o] = peak[o];
			m->inputs[Hearm::TRIG_INPUT + k].setVoltage(0.f);
			run(samples);
			for (int o = 0; o < OUTS; o++)
				peak[o] = std::max(peak[o], early[o]);
		};
		auto silence = [&]() {
			m->onReset();
			run(64);
		};

		silence();
		check(peak[NUM_VOICES] == 0.f, "in Rack, nothing sounds until something is hit");
		for (int k = 0; k < NUM_VOICES; k++) {
			std::string name = voiceName(k);
			silence();
			pulse(k, 4800);
			bool alone = true;
			for (int o = 0; o < NUM_VOICES; o++)
				alone = alone && (o == k || peak[o] == 0.f);
			check(peak[k] > 1.5f && peak[k] < 8.f, string::f("%s: a trigger sounds it (peak %.2f V)", name.c_str(), peak[k]));
			check(alone, name + ": and no other voice");
			check(peak[NUM_VOICES] > 1.5f, string::f("%s: it reaches the mix (peak %.2f V)", name.c_str(), peak[NUM_VOICES]));
			float full = peak[k];

			silence();
			m->inputs[Hearm::ACCENT_INPUT + k].channels = 1;
			m->inputs[Hearm::ACCENT_INPUT + k].setVoltage(3.f);
			pulse(k, 4800);
			check(peak[k] < 0.6f * full && peak[k] > 0.05f * full, string::f("%s: 3 V on ACC is a softer hit (peak %.2f V)", name.c_str(), peak[k]));
			m->inputs[Hearm::ACCENT_INPUT + k].setVoltage(0.f);
			m->inputs[Hearm::ACCENT_INPUT + k].channels = 0;

			silence();
			m->outputs[Hearm::VOICE_OUTPUT + k].channels = 1;
			pulse(k, 4800);
			check(peak[k] > 1.5f && peak[NUM_VOICES] == 0.f, name + ": with its own output in use it leaves the mix");
			m->outputs[Hearm::VOICE_OUTPUT + k].channels = 0;

			silence();
			m->params[Hearm::HIT_PARAM + k].setValue(1.f);
			run(4800);
			m->params[Hearm::HIT_PARAM + k].setValue(0.f);
			check(peak[k] > 1.5f, name + ": the HIT button sounds it");
		}

		// The trigger outputs: one pulse of a millisecond for each hit that sounds, and none for a hit left out.
		for (int k = 0; k < NUM_VOICES; k++) {
			silence();
			m->inputs[Hearm::TRIG_INPUT + k].channels = 1;
			m->inputs[Hearm::TRIG_INPUT + k].setVoltage(0.f);
			run(8);
			int high = 0, rises = 0, others = 0;
			bool was = false;
			for (int i = 0; i < 2400; i++) {
				m->inputs[Hearm::TRIG_INPUT + k].setVoltage(i < 480 ? 10.f : 0.f);
				m->process(args);
				args.frame++;
				bool now = m->outputs[Hearm::TRIG_OUTPUT + k].getVoltage() == 10.f;
				high += now ? 1 : 0;
				rises += now && !was ? 1 : 0;
				was = now;
				for (int o = 0; o < NUM_VOICES; o++)
					others += o != k && m->outputs[Hearm::TRIG_OUTPUT + o].getVoltage() != 0.f ? 1 : 0;
			}
			check(rises == 1 && high >= 47 && high <= 49 && others == 0,
			      string::f("%s: a hit sends one pulse of a millisecond from its TRIG output, and from no other (%d pulses, %d samples)", voiceName(k), rises, high));
			m->params[Hearm::SKIP_PARAM + k].setValue(1.f);
			pulse(k, 2400);
			bool skipped = peak[Hearm::TRIG_OUTPUT + k] == 0.f;
			m->params[Hearm::HIT_PARAM + k].setValue(1.f);
			run(2400);
			m->params[Hearm::HIT_PARAM + k].setValue(0.f);
			check(skipped && peak[Hearm::TRIG_OUTPUT + k] == 10.f, std::string(voiceName(k)) + ": a hit left out by SKIP sends no pulse; the HIT button sends one");
			m->params[Hearm::SKIP_PARAM + k].setValue(0.f);
			m->inputs[Hearm::TRIG_INPUT + k].channels = 0;
		}
		// soloed out, a voice is silent but its triggers still go out
		silence();
		m->params[Hearm::SOLO_PARAM + SNARE].setValue(1.f);
		pulse(KICK, 2400);
		check(peak[KICK] == 0.f && peak[Hearm::TRIG_OUTPUT + KICK] == 10.f, "a voice silenced by another's solo still sends its triggers");
		m->params[Hearm::SOLO_PARAM + SNARE].setValue(0.f);
		m->inputs[Hearm::TRIG_INPUT + KICK].channels = 0;

		// Solo: with the snare soloed, the kick is silent everywhere and the snare is not.
		silence();
		m->params[Hearm::SOLO_PARAM + SNARE].setValue(1.f);
		pulse(KICK, 4800);
		check(peak[KICK] == 0.f && peak[NUM_VOICES] == 0.f, "solo: with the snare soloed the kick is silent, at the mix and at its own output");
		pulse(SNARE, 4800);
		check(peak[SNARE] > 1.5f && peak[NUM_VOICES] > 1.5f, "solo: and the snare still sounds");
		m->params[Hearm::SOLO_PARAM + KICK].setValue(1.f);
		silence();
		pulse(KICK, 4800);
		check(peak[KICK] > 1.5f, "solo: two can be soloed at once");
		m->params[Hearm::SOLO_PARAM + SNARE].setValue(0.f);
		m->params[Hearm::SOLO_PARAM + KICK].setValue(0.f);

		// Stereo: only with both mix outputs in use.
		silence();
		pulse(HAT, 4800);
		check(peak[Hearm::RIGHT_OUTPUT] == peak[Hearm::MIX_OUTPUT] && peak[Hearm::MIX_OUTPUT] > 1.5f, "with neither or one mix output in use, both carry the mix in mono");
		m->outputs[Hearm::MIX_OUTPUT].channels = 1;
		m->outputs[Hearm::RIGHT_OUTPUT].channels = 1;
		silence();
		pulse(HAT, 4800);
		float ratio = peak[Hearm::RIGHT_OUTPUT] / std::max(peak[Hearm::MIX_OUTPUT], 1e-6f);
		check(ratio > 1.6f && ratio < 2.f, string::f("stereo: the hat sits to the right as a new module is set (R is %.2f times L)", ratio));
		// against the same hit at the hat's own output, since no two hits of noise peak alike
		check(peak[Hearm::MIX_OUTPUT] < peak[HAT] && peak[Hearm::RIGHT_OUTPUT] > peak[HAT], "stereo: quieter than mono on the left, louder on the right");
		silence();
		pulse(KICK, 4800);
		check(std::fabs(peak[Hearm::RIGHT_OUTPUT] - peak[Hearm::MIX_OUTPUT]) < 1e-4f && peak[Hearm::MIX_OUTPUT] > 1.5f, "stereo: the kick is in the middle");
		m->params[Hearm::PAN_PARAM + KICK].setValue(-1.f);
		silence();
		pulse(KICK, 4800);
		check(peak[Hearm::RIGHT_OUTPUT] < 1e-4f && peak[Hearm::MIX_OUTPUT] > 1.5f, "stereo: PAN hard left takes it out of the right");
		m->paramQuantities[Hearm::PAN_PARAM + KICK]->reset();
		m->outputs[Hearm::MIX_OUTPUT].channels = 0;
		m->outputs[Hearm::RIGHT_OUTPUT].channels = 0;

		// Decay CV: the kick is still going after half a second with 10 V in, and long gone with -10 V.
		silence();
		m->inputs[Hearm::DECAY_INPUT + KICK].channels = 1;
		m->inputs[Hearm::DECAY_INPUT + KICK].setVoltage(10.f);
		pulse(KICK, 24000);
		run(480);
		float longTail = peak[KICK];
		silence();
		m->inputs[Hearm::DECAY_INPUT + KICK].setVoltage(-10.f);
		pulse(KICK, 24000);
		run(480);
		check(longTail > 0.3f && peak[KICK] == 0.f, string::f("kick: DECAY CV lengthens and shortens it (%.2f V left after half a second at 10 V)", longTail));
		m->inputs[Hearm::DECAY_INPUT + KICK].setVoltage(0.f);
		m->inputs[Hearm::DECAY_INPUT + KICK].channels = 0;

		// Overload on the mix.
		silence();
		m->params[Hearm::LEVEL_PARAM + HAT].setValue(0.3f);
		pulse(HAT, 2400);
		float quiet = peak[NUM_VOICES];
		silence();
		m->params[Hearm::OVERLOAD_PARAM].setValue(1.f);
		pulse(HAT, 2400);
		check(peak[NUM_VOICES] > 2.f * quiet && peak[NUM_VOICES] <= 10.f, string::f("OVERLOAD lifts a quiet mix (%.2f V to %.2f V)", quiet, peak[NUM_VOICES]));
		float byKnob = peak[NUM_VOICES];
		m->params[Hearm::OVERLOAD_PARAM].setValue(0.f);
		// the same from its CV jack: 10 V is the whole knob, 5 V half of it, and more than 10 V goes no further
		m->inputs[Hearm::OVERLOAD_INPUT].channels = 1;
		m->inputs[Hearm::OVERLOAD_INPUT].setVoltage(10.f);
		silence();
		pulse(HAT, 2400);
		float byJack = peak[NUM_VOICES];
		m->inputs[Hearm::OVERLOAD_INPUT].setVoltage(5.f);
		silence();
		pulse(HAT, 2400);
		float halfway = peak[NUM_VOICES];
		m->inputs[Hearm::OVERLOAD_INPUT].setVoltage(20.f);
		silence();
		pulse(HAT, 2400);
		check(byJack > 2.f * quiet && halfway > quiet && halfway < byJack && peak[NUM_VOICES] <= 10.f && std::fabs(peak[NUM_VOICES] - byJack) < 0.15f * byJack,
		      string::f("OVERLOAD by CV: 10 V does what the knob at full does (%.2f V by knob, %.2f V by jack, %.2f V at 5 V)", byKnob, byJack, halfway));
		m->inputs[Hearm::OVERLOAD_INPUT].setVoltage(0.f);
		m->inputs[Hearm::OVERLOAD_INPUT].channels = 0;
		m->params[Hearm::LEVEL_PARAM + HAT].setValue(0.8f);

		// The random loop. Its steps are set by hand here so the outcome is known.
		auto loopOf = [&](int k, int choice, float v0, float v1, float c0, float c1) {
			m->params[Hearm::LOOP_PARAM + k].setValue((float) choice);
			m->loops[k].value[0] = v0;
			m->loops[k].value[1] = v1;
			m->loops[k].chance[0] = c0;
			m->loops[k].chance[1] = c1;
		};
		silence();
		pulse(KICK, 9600);
		float plain = peak[KICK];
		m->params[Hearm::TARGET_PARAM + KICK].setValue((float) TO_LEVEL);
		m->params[Hearm::RANDOM_PARAM + KICK].setValue(0.5f);
		loopOf(KICK, 1, -1.f, 0.4f, 0.9f, 0.9f); // two steps: level 0.3, then level 1
		silence();
		pulse(KICK, 9600);
		float stepOne = peak[KICK];
		pulse(KICK, 9600);
		float stepTwo = peak[KICK];
		pulse(KICK, 9600);
		check(stepOne < 0.3f * plain && stepTwo > 1.2f * plain, string::f("loop: RANDOM on LEVEL makes one step quiet and the next loud (%.2f V, %.2f V; %.2f V untouched)", stepOne, stepTwo, plain));
		check(std::fabs(peak[KICK] - stepOne) < 0.02f * stepOne, "loop: two steps long, the third hit is the first again");
		// RESET: after one hit the next would be the loud step; a reset makes it the quiet one again.
		silence();
		pulse(KICK, 9600);
		m->inputs[Hearm::RESET_INPUT].channels = 1;
		m->inputs[Hearm::RESET_INPUT].setVoltage(0.f);
		run(8);
		m->inputs[Hearm::RESET_INPUT].setVoltage(10.f);
		run(8);
		m->inputs[Hearm::RESET_INPUT].setVoltage(0.f);
		pulse(KICK, 9600);
		check(std::fabs(peak[KICK] - stepOne) < 0.02f * stepOne, "loop: RESET sends it back to its first step");
		m->inputs[Hearm::RESET_INPUT].channels = 0;
		m->params[Hearm::RANDOM_PARAM + KICK].setValue(0.f);
		silence();
		pulse(KICK, 9600);
		check(std::fabs(peak[KICK] - plain) < 1e-4f, "loop: with RANDOM back at 0 the hit is as it was");
		m->paramQuantities[Hearm::TARGET_PARAM + KICK]->reset();

		// SKIP: the first step's chance is under the knob, the second's is over it.
		loopOf(SNARE, 1, 0.f, 0.f, 0.2f, 0.8f);
		m->params[Hearm::SKIP_PARAM + SNARE].setValue(0.5f);
		silence();
		pulse(SNARE, 4800);
		float skippedStep = peak[SNARE];
		pulse(SNARE, 24000); // long enough for it to ring out before the next
		float playedStep = peak[SNARE];
		pulse(SNARE, 4800);
		check(skippedStep == 0.f && playedStep > 1.5f && peak[SNARE] == 0.f, "skip: the same step of the loop is left out each time round");
		m->params[Hearm::SKIP_PARAM + SNARE].setValue(1.f);
		silence();
		pulse(SNARE, 4800);
		float allSkipped = peak[SNARE];
		m->params[Hearm::HIT_PARAM + SNARE].setValue(1.f);
		run(4800);
		m->params[Hearm::HIT_PARAM + SNARE].setValue(0.f);
		check(allSkipped == 0.f && peak[SNARE] > 1.5f, "skip: at full every trigger is left out, and the HIT button still sounds");
		m->params[Hearm::SKIP_PARAM + SNARE].setValue(0.f);

		// NEW, and the patterns going into a patch and coming back.
		float old[Loop::MAX_STEPS];
		for (int i = 0; i < Loop::MAX_STEPS; i++)
			old[i] = m->loops[HAT].value[i];
		m->params[Hearm::NEW_PARAM + HAT].setValue(1.f);
		run(8);
		m->params[Hearm::NEW_PARAM + HAT].setValue(0.f);
		run(8);
		int changed = 0;
		for (int i = 0; i < Loop::MAX_STEPS; i++)
			changed += m->loops[HAT].value[i] != old[i];
		check(changed == Loop::MAX_STEPS, "loop: NEW draws a whole new pattern");
		json_t* saved = m->dataToJson();
		float kept[NUM_VOICES][Loop::MAX_STEPS], keptChance[NUM_VOICES][Loop::MAX_STEPS];
		for (int k = 0; k < NUM_VOICES; k++)
			for (int i = 0; i < Loop::MAX_STEPS; i++) {
				kept[k][i] = m->loops[k].value[i];
				keptChance[k][i] = m->loops[k].chance[i];
				m->loops[k].value[i] = 0.f;
				m->loops[k].chance[i] = 0.f;
			}
		m->dataFromJson(saved);
		json_decref(saved);
		bool restored = true;
		for (int k = 0; k < NUM_VOICES; k++)
			for (int i = 0; i < Loop::MAX_STEPS; i++)
				restored = restored && std::fabs(m->loops[k].value[i] - kept[k][i]) < 1e-6f && std::fabs(m->loops[k].chance[i] - keptChance[k][i]) < 1e-6f;
		check(restored, "loop: every voice's pattern is saved with the patch and comes back the same");
		for (int k = 0; k < NUM_VOICES; k++)
			m->paramQuantities[Hearm::LOOP_PARAM + k]->reset();

		// Ducking: a hat straight after a kick is pushed down; the kick is not; later the hat is back.
		silence();
		pulse(KICK, 0);
		float freeKick = peak[KICK];
		pulse(HAT, 2400);
		float freeHat = peak[HAT];
		m->params[Hearm::DUCK_PARAM].setValue(1.f);
		silence();
		pulse(KICK, 0);
		float duckingKick = peak[KICK];
		pulse(HAT, 2400);
		float duckedHat = peak[HAT];
		check(duckedHat < 0.3f * freeHat && duckedHat > 0.f, string::f("duck: a hat straight after a kick is pushed down (%.2f V, from %.2f V)", duckedHat, freeHat));
		check(std::fabs(duckingKick - freeKick) < 1e-4f, "duck: the kick itself is untouched");
		run(96000);
		pulse(HAT, 2400);
		check(peak[HAT] > 0.8f * freeHat, string::f("duck: two seconds on, the hat is back (%.2f V)", peak[HAT]));
		silence();
		m->params[Hearm::SKIP_PARAM + KICK].setValue(1.f);
		pulse(KICK, 0);
		pulse(HAT, 2400);
		check(peak[HAT] > 0.8f * freeHat, "duck: a kick that was skipped pushes nothing down");
		m->params[Hearm::SKIP_PARAM + KICK].setValue(0.f);
		m->params[Hearm::DUCK_PARAM].setValue(0.f);

		// ---- the sequencer. Its buttons are pressed as a hand would press them.
		auto press = [&](int param) {
			m->params[param].setValue(1.f);
			run(4);
			m->params[param].setValue(0.f);
			run(4);
		};
		auto stepButton = [&](int k, int i) { press(Hearm::STEP_PARAM + NUM_STEPS * k + i); };
		// Stops every voice where it is, so the next step is heard on its own.
		auto hush = [&]() {
			for (int k = 0; k < NUM_VOICES; k++)
				m->voices[k].reset();
		};
		// One pulse into a jack, low first.
		auto pulseInto = [&](int input, int after) {
			m->inputs[input].channels = 1;
			m->inputs[input].setVoltage(0.f);
			run(8);
			m->inputs[input].setVoltage(10.f);
			float early[Hearm::OUTPUTS_LEN];
			run(48);
			for (int o = 0; o < OUTS; o++)
				early[o] = peak[o];
			m->inputs[input].setVoltage(0.f);
			run(after);
			for (int o = 0; o < OUTS; o++)
				peak[o] = std::max(peak[o], early[o]);
		};
		auto tick = [&]() {
			hush();
			pulseInto(Hearm::CLOCK_INPUT, 2400);
		};
		silence();
		stepButton(KICK, 0);
		stepButton(SNARE, 1);
		stepButton(KICK, 2);
		stepButton(HAT, 2);
		check(m->seq.on[0][KICK][0] && m->seq.on[0][SNARE][1] && m->seq.on[0][KICK][2] && m->seq.on[0][HAT][2] && !m->seq.on[0][KICK][1],
		      "sequencer: pressing a step button sets that step in the pattern on show");
		stepButton(KICK, 5);
		stepButton(KICK, 5);
		check(!m->seq.on[0][KICK][5], "sequencer: pressing it again takes the step off");
		tick();
		check(m->seq.step == 0 && peak[KICK] > 1.5f && peak[SNARE] == 0.f && peak[HAT] == 0.f, "sequencer: the first clock plays step one: the kick alone");
		tick();
		check(m->seq.step == 1 && peak[SNARE] > 1.5f && peak[KICK] == 0.f, "sequencer: the second plays the snare alone");
		tick();
		check(m->seq.step == 2 && peak[KICK] > 1.5f && peak[HAT] > 1.5f && peak[SNARE] == 0.f, "sequencer: the third plays kick and hat together");
		tick();
		check(m->seq.step == 3 && peak[NUM_VOICES] == 0.f, "sequencer: a step with nothing set is silent");
		for (int i = 0; i < 4; i++)
			tick();
		tick();
		check(m->seq.step == 0 && peak[KICK] > 1.5f, "sequencer: after eight steps it comes round to the first");

		// RESET, and RUN.
		tick();
		pulseInto(Hearm::RESET_INPUT, 8);
		tick();
		check(m->seq.step == 0 && peak[KICK] > 1.5f, "sequencer: after RESET the next clock plays step one");
		m->params[Hearm::RUN_PARAM].setValue(0.f);
		tick();
		check(m->seq.step == 0 && peak[NUM_VOICES] == 0.f, "sequencer: stopped, a clock plays nothing and the pattern stays where it is");
		pulse(KICK, 2400);
		check(peak[KICK] > 1.5f, "sequencer: stopped, the TRIG jacks still play");
		m->params[Hearm::RUN_PARAM].setValue(1.f);
		run(4800); // well clear of the clock that was dropped
		tick();
		check(m->seq.step == 1 && peak[SNARE] > 1.5f, "sequencer: running again, it carries on from where it stopped");
		m->inputs[Hearm::RUN_INPUT].channels = 1;
		m->runMode = Hearm::RUN_GATE;
		m->inputs[Hearm::RUN_INPUT].setVoltage(0.f);
		run(8);
		m->inputs[Hearm::RUN_INPUT].setVoltage(10.f);
		run(8);
		bool gateOn = m->isRunning();
		m->inputs[Hearm::RUN_INPUT].setVoltage(0.f);
		run(8);
		check(gateOn && !m->isRunning(), "sequencer: the RUN input as a gate starts and stops it");
		m->runMode = Hearm::RUN_TRIGGER;
		pulseInto(Hearm::RUN_INPUT, 8);
		bool toggledOn = m->isRunning();
		pulseInto(Hearm::RUN_INPUT, 8);
		check(toggledOn && !m->isRunning(), "sequencer: the RUN input as a trigger toggles it");
		m->runMode = Hearm::RUN_AUTO;
		m->inputs[Hearm::RUN_INPUT].channels = 0;
		m->params[Hearm::RUN_PARAM].setValue(1.f);
		run(4800);

		// MUTE.
		pulseInto(Hearm::RESET_INPUT, 8);
		m->inputs[Hearm::MUTE_INPUT + KICK].channels = 1;
		m->inputs[Hearm::MUTE_INPUT + KICK].setVoltage(10.f);
		tick();
		check(m->seq.step == 0 && peak[KICK] == 0.f, "mute: with its MUTE high, the kick's step is left out");
		tick();
		tick();
		check(peak[HAT] > 1.5f && peak[KICK] == 0.f, "mute: the other lanes play on");
		pulse(KICK, 2400);
		check(peak[KICK] > 1.5f, "mute: the kick's own TRIG jack still plays it");
		m->inputs[Hearm::MUTE_INPUT + KICK].setVoltage(0.f);
		m->inputs[Hearm::MUTE_INPUT + KICK].channels = 0;

		// Patterns: by button, by NEXT and PREV, and by voltage.
		press(Hearm::PATTERN_PARAM + 1);
		check(m->seq.pattern == 1, "patterns: the second button chooses the second pattern");
		stepButton(METAL, 0);
		check(m->seq.on[1][METAL][0] && !m->seq.on[0][METAL][0], "patterns: steps pressed now go into it and not the first");
		pulseInto(Hearm::RESET_INPUT, 8); // which goes back to the first pattern, so the second is chosen again
		press(Hearm::PATTERN_PARAM + 1);
		tick();
		check(peak[METAL] > 1.5f && peak[KICK] == 0.f, "patterns: and it is the one that plays");
		press(Hearm::PATTERN_PARAM + 0);
		tick();
		check(m->seq.step == 1 && peak[SNARE] > 1.5f, "patterns: back to the first, the very next step is its own");
		pulseInto(Hearm::NEXT_INPUT, 8);
		bool nextOne = m->seq.pattern == 1;
		pulseInto(Hearm::PREV_INPUT, 8);
		pulseInto(Hearm::PREV_INPUT, 8);
		check(nextOne && m->seq.pattern == 3, "patterns: NEXT moves on one, PREV back one, round the ends");
		m->inputs[Hearm::NEXT_INPUT].channels = 0;
		m->inputs[Hearm::PREV_INPUT].channels = 0;
		m->inputs[Hearm::PATTERN_INPUT].channels = 1;
		m->inputs[Hearm::PATTERN_INPUT].setVoltage(6.f);
		run(4);
		bool third = m->seq.pattern == 2;
		m->inputs[Hearm::PATTERN_INPUT].setVoltage(0.f);
		run(4);
		bool first = m->seq.pattern == 0;
		press(Hearm::PATTERN_PARAM + 3);
		check(third && first && m->seq.pattern == 0, "patterns: the PATTERN voltage picks one directly (6 V is the third), and decides while plugged in");
		m->inputs[Hearm::PATTERN_INPUT].channels = 0;
		m->seq.waitForEnd = true;
		pulseInto(Hearm::RESET_INPUT, 8);
		tick();
		press(Hearm::PATTERN_PARAM + 1);
		bool waiting = m->seq.pattern == 0 && m->seq.queued == 1;
		for (int i = 0; i < 7; i++)
			tick();
		bool stillFirst = m->seq.pattern == 0;
		tick();
		check(waiting && stillFirst && m->seq.pattern == 1 && peak[METAL] > 1.5f, "patterns: set to wait, a new one starts when the one playing ends");
		m->seq.waitForEnd = false;
		press(Hearm::PATTERN_PARAM + 0);

		// CHAIN: the four patterns in turn. The first has the kick on step one, the second the metal voice.
		m->params[Hearm::CHAIN_PARAM].setValue(1.f);
		pulseInto(Hearm::RESET_INPUT, 8);
		tick();
		bool firstOfFirst = m->seq.pattern == 0 && m->seq.step == 0 && peak[KICK] > 1.5f && peak[METAL] == 0.f;
		for (int i = 0; i < 7; i++)
			tick();
		tick();
		check(firstOfFirst && m->seq.pattern == 1 && m->seq.step == 0 && peak[METAL] > 1.5f && peak[KICK] == 0.f,
		      "chain: after the first pattern's eight steps the second plays");
		for (int i = 0; i < 23; i++)
			tick();
		bool lastOfLast = m->seq.pattern == 3 && m->seq.step == 7;
		tick();
		check(lastOfLast && m->seq.pattern == 0 && m->seq.step == 0 && peak[KICK] > 1.5f, "chain: after 32 steps it is back at the first step of the first");
		press(Hearm::PATTERN_PARAM + 2);
		stepButton(SNARE, 4);
		check(m->seq.pattern == 0 && m->seq.shown() == 2 && m->seq.on[2][SNARE][4], "chain: a pattern button puts its steps on show for pressing, and the playing carries on");
		pulseInto(Hearm::NEXT_INPUT, 8);
		m->inputs[Hearm::PATTERN_INPUT].channels = 1;
		m->inputs[Hearm::PATTERN_INPUT].setVoltage(9.f);
		run(8);
		check(m->seq.pattern == 0 && m->seq.shown() == 2, "chain: NEXT and the PATTERN voltage are not read");
		m->inputs[Hearm::PATTERN_INPUT].setVoltage(0.f);
		m->inputs[Hearm::PATTERN_INPUT].channels = 0;
		m->inputs[Hearm::NEXT_INPUT].channels = 0;
		for (int i = 0; i < 9; i++)
			tick();
		pulseInto(Hearm::RESET_INPUT, 8);
		tick();
		check(m->seq.pattern == 0 && m->seq.step == 0, "chain: RESET goes back to the first step of the first pattern");
		m->params[Hearm::CHAIN_PARAM].setValue(0.f);
		run(4);
		check(m->seq.pattern == 2 && !m->seq.chain, "chain: switched off, the pattern on show is the one that plays");
		stepButton(SNARE, 4);
		press(Hearm::PATTERN_PARAM + 0);
		check(m->seq.isEmpty(2) && m->seq.nextEmpty(0) == 2, "copy: with the first two patterns filled, the next empty one after the first is the third");
		m->seq.copy(0, m->seq.nextEmpty(0));
		check(m->seq.on[2][KICK][0] && m->seq.on[2][SNARE][1] && m->seq.on[2][HAT][2] && m->seq.nextEmpty(0) == 3, "copy: the copy lands there, and then the fourth is next");
		m->seq.clear(2);

		// RATE: at divide by 2, two clocks are one step.
		m->params[Hearm::RATE_PARAM].setValue(endeb::RATE_STRAIGHT - 1);
		pulseInto(Hearm::RESET_INPUT, 8);
		for (int i = 0; i < 6; i++)
			tick();
		check(m->seq.step == 2, string::f("RATE at divide by 2: six clocks play three steps (at step %d)", m->seq.step + 1));
		m->params[Hearm::RATE_PARAM].setValue(endeb::RATE_STRAIGHT);

		// SWING: a clock every 4800 samples, and the sample at which each step is taken.
		auto stepTimes = [&](int* taken, int steps) {
			int count = 0, last = m->seq.step;
			for (int i = 0; i < 4800 * steps + 4800 && count < steps; i++) {
				m->inputs[Hearm::CLOCK_INPUT].setVoltage(i % 4800 < 480 && i < 4800 * steps ? 10.f : 0.f);
				m->process(args);
				args.frame++;
				if (m->seq.step != last) {
					last = m->seq.step;
					taken[count++] = i;
				}
			}
			return count;
		};
		int taken[8];
		m->params[Hearm::SWING_PARAM].setValue(1.f);
		pulseInto(Hearm::RESET_INPUT, 8);
		m->swing.reset();
		bool firsts = stepTimes(taken, 8) == 8, seconds = firsts;
		for (int i = 0; i < 8 && firsts; i++) {
			if (i % 2 == 0)
				firsts = firsts && taken[i] == 4800 * i;
			else
				seconds = seconds && std::abs(taken[i] - (4800 * i + 2400)) <= 2;
		}
		check(firsts, "swing: the first step of each pair plays on its clock");
		check(seconds, string::f("swing: at full, the second of each pair plays half a step late (step two at sample %d, for a clock at 4800)", taken[1]));
		m->params[Hearm::SWING_PARAM].setValue(0.f);
		pulseInto(Hearm::RESET_INPUT, 8);
		check(stepTimes(taken, 4) == 4 && taken[1] == 4800 && taken[3] == 3 * 4800, "swing: at none, every step plays on its clock");
		m->params[Hearm::SWING_PARAM].setValue(1.f);
		pulseInto(Hearm::RESET_INPUT, 8);
		for (int i = 0; i < 4900; i++) { // two clocks: 100 samples after the second, its step is being held
			m->inputs[Hearm::CLOCK_INPUT].setVoltage(i % 4800 < 480 ? 10.f : 0.f);
			m->process(args);
			args.frame++;
		}
		bool holding = m->seq.step == 0 && m->swing.pending;
		m->params[Hearm::RUN_PARAM].setValue(0.f);
		m->inputs[Hearm::CLOCK_INPUT].setVoltage(0.f);
		run(4800);
		check(holding && m->seq.step == 0 && !m->swing.pending, "swing: stopping drops a step that was being held");
		m->params[Hearm::RUN_PARAM].setValue(1.f);
		m->params[Hearm::SWING_PARAM].setValue(0.f);
		run(4800);
		pulseInto(Hearm::RESET_INPUT, 8);

		// The patterns going into a patch and coming back.
		json_t* savedSeq = m->dataToJson();
		m->seq.clearAll();
		m->seq.pattern = 3;
		m->dataFromJson(savedSeq);
		json_decref(savedSeq);
		check(m->seq.on[0][KICK][0] && m->seq.on[0][SNARE][1] && m->seq.on[0][HAT][2] && m->seq.on[1][METAL][0] && !m->seq.on[0][KICK][1] && m->seq.pattern == 0,
		      "sequencer: the patterns and the one on show are saved with the patch and come back the same");
		// RESET goes back to the first pattern, whichever is playing.
		press(Hearm::PATTERN_PARAM + 2);
		check(m->seq.pattern == 2, "sequencer: the third pattern chosen");
		pulseInto(Hearm::RESET_INPUT, 8);
		check(m->seq.pattern == 0 && m->seq.step == -1, "sequencer: RESET goes back to the first pattern, before its first step");
		m->inputs[Hearm::PATTERN_INPUT].channels = 1;
		m->inputs[Hearm::PATTERN_INPUT].setVoltage(6.f);
		run(8);
		pulseInto(Hearm::RESET_INPUT, 8);
		check(m->seq.pattern == 2, "sequencer: with a voltage at PATTERN, RESET leaves the pattern to the voltage");
		m->inputs[Hearm::PATTERN_INPUT].setVoltage(0.f);
		run(8);
		m->inputs[Hearm::PATTERN_INPUT].channels = 0;
		check(m->seq.pattern == 0, "sequencer: and the first pattern is on show again for what follows");
		m->inputs[Hearm::CLOCK_INPUT].channels = 0;
		m->inputs[Hearm::RESET_INPUT].channels = 0;

		// The mix's band-pass. Narrow and set high, it holds the kick back; CV brings it down to where the kick is.
		silence();
		pulse(KICK, 9600);
		float openKick = peak[NUM_VOICES], ownKick = peak[KICK];
		m->params[Hearm::WIDTH_PARAM].setValue(0.2f);
		m->params[Hearm::FILTER_PARAM].setValue(1.f);
		silence();
		pulse(KICK, 9600);
		float heldBack = peak[NUM_VOICES];
		check(heldBack < 0.1f * openKick, string::f("filter: narrow and set high, it holds the kick back in the mix (%.2f V, from %.2f V)", heldBack, openKick));
		check(std::fabs(peak[KICK] - ownKick) < 1e-4f, "filter: the kick's own output is not filtered");
		m->inputs[Hearm::FILTER_INPUT].channels = 1;
		m->inputs[Hearm::FILTER_INPUT].setVoltage(-8.f);
		silence();
		pulse(KICK, 9600);
		check(peak[NUM_VOICES] > 10.f * heldBack && peak[NUM_VOICES] > 0.3f * openKick, string::f("filter: 8 V down at its CV jack brings the band to the kick (%.2f V)", peak[NUM_VOICES]));
		m->outputs[Hearm::MIX_OUTPUT].channels = 1;
		m->outputs[Hearm::RIGHT_OUTPUT].channels = 1;
		m->inputs[Hearm::FILTER_INPUT].setVoltage(0.f);
		silence();
		pulse(KICK, 9600);
		check(peak[Hearm::MIX_OUTPUT] < 0.1f * openKick && peak[Hearm::RIGHT_OUTPUT] < 0.1f * openKick && peak[Hearm::RIGHT_OUTPUT] > 0.f, "filter: in stereo both sides are filtered");
		m->outputs[Hearm::MIX_OUTPUT].channels = 0;
		m->outputs[Hearm::RIGHT_OUTPUT].channels = 0;
		m->inputs[Hearm::FILTER_INPUT].channels = 0;
		m->params[Hearm::WIDTH_PARAM].setValue(1.f);
		silence();
		pulse(KICK, 9600);
		check(std::fabs(peak[NUM_VOICES] - openKick) < 1e-4f, "filter: with WIDTH back at full the mix is as it was");
		// WIDTH by CV: with the knob at full (off), 8 V down narrows the band as the knob at 0.2 did; 10 V up from there opens it again.
		m->inputs[Hearm::WIDTH_INPUT].channels = 1;
		m->inputs[Hearm::WIDTH_INPUT].setVoltage(-8.f);
		silence();
		pulse(KICK, 9600);
		float narrowed = peak[NUM_VOICES];
		check(std::fabs(narrowed - heldBack) < 0.02f * openKick && narrowed < 0.1f * openKick,
		      string::f("filter: 8 V down at WIDTH's CV jack narrows the band as the knob does (%.2f V by jack, %.2f V by knob)", narrowed, heldBack));
		m->params[Hearm::WIDTH_PARAM].setValue(0.2f);
		m->inputs[Hearm::WIDTH_INPUT].setVoltage(10.f);
		silence();
		pulse(KICK, 9600);
		check(std::fabs(peak[NUM_VOICES] - openKick) < 1e-4f, "filter: 10 V at WIDTH's CV jack opens it all the way, and the filter is off");
		m->inputs[Hearm::WIDTH_INPUT].setVoltage(0.f);
		m->inputs[Hearm::WIDTH_INPUT].channels = 0;
		m->params[Hearm::WIDTH_PARAM].setValue(1.f);
		m->paramQuantities[Hearm::FILTER_PARAM]->reset();

		// A slow clock of 50% gates, as clock modules send by default: one step for each pulse, on its
		// rising edge, and once two pulses have come the clock is known to be running.
		for (int samples : {28800, 48000, 72000, 144000}) {
			silence();
			m->inputs[Hearm::CLOCK_INPUT].channels = 1;
			int count = 0, last = m->seq.step, offEdge = 0, waitingSamples = 0;
			for (int i = 0; i < samples * 6; i++) {
				m->inputs[Hearm::CLOCK_INPUT].setVoltage(i >= 100 && (i - 100) % samples < samples / 2 ? 10.f : 0.f);
				m->process(args);
				args.frame++;
				if (m->seq.step != last) {
					last = m->seq.step;
					count++;
					if (i < 100 || (i - 100) % samples > 1)
						offEdge++;
				}
				if (i >= 100 + 2 * samples && m->isWaiting())
					waitingSamples++;
			}
			check(count == 6 && offEdge == 0, string::f("a 50%% gate every %.1f s: one step for each pulse, on its rising edge (%d steps in 6 pulses, %d off the edge)",
			                                             samples / 48000.f, count, offEdge));
			check(std::fabs(m->scaler.period - samples / 48000.f) < 0.005f * samples / 48000.f && waitingSamples == 0,
			      string::f("a 50%% gate every %.1f s: the clock's time is learnt and it is not taken for stopped (learnt %.3f s, 'waiting' for %d samples)",
			                samples / 48000.f, m->scaler.period, waitingSamples));
		}
		m->inputs[Hearm::CLOCK_INPUT].setVoltage(0.f);
		m->inputs[Hearm::CLOCK_INPUT].channels = 0;

		// ---- the faults. One kick: when it began (samples after its trigger, or -1), how loud it got,
		// and the share of its samples that were exactly nothing once it had begun.
		struct Heard { int began; float loudest, nothing; };
		auto kick = [&](int samples, bool button) -> Heard {
			Heard h = {-1, 0.f, 1.f};
			hush();
			m->inputs[Hearm::TRIG_INPUT + KICK].channels = 1;
			m->inputs[Hearm::TRIG_INPUT + KICK].setVoltage(0.f);
			run(8);
			if (button)
				m->params[Hearm::HIT_PARAM + KICK].setValue(1.f);
			else
				m->inputs[Hearm::TRIG_INPUT + KICK].setVoltage(10.f);
			int zeros = 0, counted = 0;
			for (int i = 0; i < samples; i++) {
				if (i == 48) {
					m->params[Hearm::HIT_PARAM + KICK].setValue(0.f);
					m->inputs[Hearm::TRIG_INPUT + KICK].setVoltage(0.f);
				}
				m->process(args);
				args.frame++;
				float v = m->outputs[Hearm::VOICE_OUTPUT + KICK].getVoltage();
				finite = finite && std::isfinite(v);
				if (h.began < 0 && v != 0.f)
					h.began = i;
				if (h.began >= 0) {
					counted++;
					zeros += v == 0.f ? 1 : 0;
				}
				h.loudest = std::max(h.loudest, std::fabs(v));
			}
			if (counted)
				h.nothing = (float) zeros / counted;
			return h;
		};
		m->params[Hearm::DECAY_PARAM + KICK].setValue(1.f); // a long kick, so that there is something to cut holes in
		silence();
		Heard clean = kick(24000, false);
		check(clean.began >= 0 && clean.began < 8 && clean.loudest > 1.5f && clean.nothing < 0.01f,
		      string::f("fault: with none, a kick starts at once and has no holes (began %d, %.2f V, %.1f%% nothing)", clean.began, clean.loudest, 100.f * clean.nothing));

		m->params[Hearm::SAG_PARAM].setValue(1.f);
		silence();
		Heard firstKick = kick(2400, false), lastKick = firstKick;
		for (int i = 0; i < 9; i++)
			lastKick = kick(2400, false);
		check(lastKick.loudest < 0.75f * clean.loudest && lastKick.loudest < 0.9f * firstKick.loudest && lastKick.loudest > 0.2f * clean.loudest,
		      string::f("sag: ten kicks in a row pull it down (%.2f V clean, %.2f V the first, %.2f V the tenth)", clean.loudest, firstKick.loudest, lastKick.loudest));
		hush();
		run(4 * 48000);
		Heard rested = kick(2400, false);
		check(std::fabs(rested.loudest - firstKick.loudest) < 0.02f * clean.loudest, string::f("sag: four seconds on, the supply is full again (%.2f V)", rested.loudest));
		// REFILL: a kick on every step, a step every 50 ms. Nine steps in, the ninth is the first of the second bar.
		float ninth[2], shown[2];
		for (int on = 0; on < 2; on++) {
			m->params[Hearm::REFILL_PARAM].setValue(on ? 1.f : 0.f);
			silence();
			for (int i = 0; i < NUM_STEPS; i++)
				stepButton(KICK, i);
			for (int i = 0; i < 9; i++)
				tick();
			ninth[on] = m->sag.drawn;
			shown[on] = m->sagShown;
		}
		check(m->seq.step == 0 && ninth[0] > 0.6f && ninth[1] < 0.35f && ninth[1] > 0.2f,
		      string::f("REFILL: the second bar starts from a full supply (%.0f%% drawn without it, %.0f%% with)", 100.f * ninth[0], 100.f * ninth[1]));
		check(std::fabs(shown[0] - ninth[0]) < 0.02f && std::fabs(shown[1] - ninth[1]) < 0.02f, "sag: the meter shows what the voices feel");
		m->params[Hearm::REFILL_PARAM].setValue(0.f);
		m->params[Hearm::SAG_PARAM].setValue(0.f);
		silence();
		for (int i = 0; i < NUM_STEPS; i++)
			stepButton(KICK, i);
		for (int i = 0; i < 4; i++)
			tick();
		check(m->sagShown == 0.f && m->sag.drawn > 0.5f, "sag: with the knob at nothing the meter stays full");
		m->inputs[Hearm::CLOCK_INPUT].channels = 0;

		m->params[Hearm::MISFIRE_PARAM].setValue(1.f);
		silence();
		int lateHits = 0, weakHits = 0;
		for (int i = 0; i < 60; i++) {
			Heard h = kick(4800, false);
			if (h.began >= 200)
				lateHits++;
			else if (h.loudest < 0.8f * clean.loudest)
				weakHits++;
		}
		check(lateHits >= 5 && weakHits >= 5 && lateHits + weakHits <= 55,
		      string::f("misfire: of 60 kicks at full, %d came late and %d weak, the rest twice", lateHits, weakHits));
		silence();
		bool trueHits = true;
		for (int i = 0; i < 20; i++) {
			Heard h = kick(4800, true);
			trueHits = trueHits && h.began >= 0 && h.began < 8 && std::fabs(h.loudest - clean.loudest) < 1e-3f;
		}
		check(trueHits, "misfire: the HIT button always plays true");
		m->params[Hearm::MISFIRE_PARAM].setValue(0.f);

		m->params[Hearm::DROPOUT_PARAM].setValue(1.f);
		silence();
		Heard holed = kick(24000, false);
		check(holed.nothing > 0.2f && holed.nothing < 0.8f, string::f("dropout: at full a long kick is cut to pieces (%.0f%% nothing)", 100.f * holed.nothing));

		// the FAULT jack scales all three: at 0 V none of them does anything, at 10 V they are as set
		m->params[Hearm::SAG_PARAM].setValue(1.f);
		m->params[Hearm::MISFIRE_PARAM].setValue(1.f);
		m->inputs[Hearm::FAULT_INPUT].channels = 1;
		m->inputs[Hearm::FAULT_INPUT].setVoltage(0.f);
		silence();
		bool held = true;
		for (int i = 0; i < 10; i++) {
			Heard h = kick(4800, false);
			held = held && h.began >= 0 && h.began < 8 && std::fabs(h.loudest - clean.loudest) < 1e-3f && h.nothing < 0.01f;
		}
		check(held, "FAULT jack at 0 V: with all three knobs at full, nothing goes wrong");
		m->inputs[Hearm::FAULT_INPUT].setVoltage(10.f);
		silence();
		m->params[Hearm::MISFIRE_PARAM].setValue(0.f);
		Heard gated = kick(24000, false);
		check(gated.nothing > 0.2f && gated.loudest < 0.95f * clean.loudest, string::f("FAULT jack at 10 V: they are back (%.0f%% nothing, %.2f V)", 100.f * gated.nothing, gated.loudest));
		m->inputs[Hearm::FAULT_INPUT].setVoltage(0.f);
		m->inputs[Hearm::FAULT_INPUT].channels = 0;
		m->params[Hearm::SAG_PARAM].setValue(0.f);
		m->params[Hearm::DROPOUT_PARAM].setValue(0.f);
		m->inputs[Hearm::TRIG_INPUT + KICK].channels = 0;
		m->paramQuantities[Hearm::DECAY_PARAM + KICK]->reset();

		// Everything at once, flat out.
		silence();
		for (int k = 0; k < NUM_VOICES; k++) {
			m->params[Hearm::LEVEL_PARAM + k].setValue(1.f);
			m->params[Hearm::DRIVE_PARAM + k].setValue(1.f);
			m->inputs[Hearm::TRIG_INPUT + k].channels = 1;
			m->inputs[Hearm::TRIG_INPUT + k].setVoltage(10.f);
		}
		run(9600);
		check(peak[NUM_VOICES] <= 10.f && peak[NUM_VOICES] > 7.f, string::f("every voice at once, flat out, stays within 10 V on the mix (%.2f V)", peak[NUM_VOICES]));
		check(finite, "nothing ever came out that was not a number");
		for (int k = 0; k < NUM_VOICES; k++) {
			m->inputs[Hearm::TRIG_INPUT + k].setVoltage(0.f);
			m->inputs[Hearm::TRIG_INPUT + k].channels = 0;
			m->paramQuantities[Hearm::LEVEL_PARAM + k]->reset();
			m->paramQuantities[Hearm::DRIVE_PARAM + k]->reset();
		}
		silence();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelHearm = createModel<Hearm, HearmWidget>("Hearm");
