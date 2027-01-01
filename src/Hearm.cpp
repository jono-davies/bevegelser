// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Hearm: four industrial drum voices and a step sequencer to play them. The
// sound and the patterns are made in src/drum (no Rack code there); this file
// is the panel and the jacks.
#include "plugin.hpp"
#include "drum/Hearm.hpp"
#include "drum/HearmVoices.hpp"
#include "sampler/SampleFile.hpp" // the Hearm Expander's SAMPLE voice reads a file as Snæd does
#include "seq/Endebyrdnes.hpp" // for the clock divider and multiplier it shares with Endebyrdnes
#include <osdialog.h>
#include <atomic>
#include <mutex>

using namespace hearm;

// ---------------------------------------------------------------- the row of expanders
//
// Hearm Expanders stand in a row at Hearm's right, each a drum voice more.
// Hearm puts out one message a sample, which every expander in the row reads
// for itself; each expander puts out one, which Hearm reads. Rack hands a
// message over at the end of the sample, so every expander hears Hearm one
// sample late and Hearm hears it one sample after that, whatever its place.
const int MOST_EXPANDERS = 8;

struct HearmToRow {
	uint32_t serial = 0;     // goes up with every message, so that one read twice is known
	// the sequencer
	bool running = false;
	bool stepped = false;    // it took a clock this sample
	bool restarted = false;  // a reset: the next clock plays the first step
	bool second = false;     // the step it is on is the held-back one of its pair
	bool recording = false, later = false;
	int count = -1, pattern = 0, shown = 0, upcoming = 0;
	int shift = 0, shiftPattern = 0; // SHIFT was pressed: that pattern's steps move this many places later
	float period = 0.f, swing = 0.f;
	// the faults, the duck and the solos
	float droop = 0.f, sagging = 1.f, misfire = 0.f, dropout = 0.f, ducked = 1.f;
	bool anySolo = false;
};

struct RowToHearm {
	float sound = 0.f;   // the voice, as it is at its OUT
	float pan = 0.f;
	bool inMix = false;  // nothing is plugged into its OUT
	bool solo = false;
	float draw = 0.f;    // the share of the sag's supply a hit this sample drew
	float fault = 0.f;   // a fault was at work on it
	unsigned filled = 0; // bit p: its lane has steps in pattern p
};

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
		// a voice bent by its neighbour, its filter and the click that opens it, and HOLD
		ENUMS(FM_PARAM, NUM_VOICES), ENUMS(CUTOFF_PARAM, NUM_VOICES), ENUMS(CLICK_PARAM, NUM_VOICES), ENUMS(HOLD_PARAM, NUM_VOICES),
		REC_PARAM, // hits played by hand are put into the pattern
		SHIFT_BACK_PARAM, SHIFT_ON_PARAM, // the pattern on show, a step earlier or later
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
		ENUMS(CHOKE_INPUT, NUM_VOICES), ENUMS(IN_INPUT, NUM_VOICES),
		INPUTS_LEN
	};
	// MIX_OUTPUT is left, or mono. TRIG_OUTPUT: a pulse each time the voice is hit. RND_OUTPUT: its random loop's last number.
	enum OutputId { ENUMS(VOICE_OUTPUT, NUM_VOICES), MIX_OUTPUT, RIGHT_OUTPUT, ENUMS(TRIG_OUTPUT, NUM_VOICES), ENUMS(RND_OUTPUT, NUM_VOICES), OUTPUTS_LEN };
	enum LightId {
		ENUMS(HIT_LIGHT, NUM_VOICES), ENUMS(SOLO_LIGHT, NUM_VOICES),
		RUN_LIGHT,
		// two each: bone for "set" or "chosen", red for the step playing or the pattern waiting
		ENUMS(PATTERN_LIGHT, NUM_PATTERNS * 2), ENUMS(STEP_LIGHT, NUM_VOICES * NUM_STEPS * 2),
		CHAIN_LIGHT,
		FAULT_LIGHT,
		REFILL_LIGHT,
		ENUMS(HOLD_LIGHT, NUM_VOICES), REC_LIGHT,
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

	// A voice's own filter: where it rests, and "Open" at the top, where it is out of the path.
	struct CutoffQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return getValue() >= 1.f ? "Open" : string::f("%.0f", voiceFilterHz(getValue())); }
		std::string getUnit() override { return getValue() >= 1.f ? "" : " Hz"; }
	};

	struct WidthQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return getValue() >= 1.f ? "Off" : string::f("%.1f", bandOctaves(getValue())); }
		std::string getUnit() override { return getValue() >= 1.f ? "" : " octaves"; }
	};

	// Spread a little, as a kit is seen from the front: the hat to the right, the metal opposite it.
	static constexpr float PAN_REST[NUM_VOICES] = {0.f, 0.1f, 0.35f, -0.35f};

	static const int LOOP_REST = 7; // eight steps
	static constexpr float CHOKE_GRACE = 0.001f; // a choke this soon after a hit began came with it, and leaves it alone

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
	dsp::SchmittTrigger chokeTriggers[NUM_VOICES];
	int effects[NUM_VOICES] = {}; // what each voice's RUST knob is: an Effect
	bool alone[NUM_VOICES] = {};  // with a cable at IN, the voice's own sound is left out
	float sincePlayed = 1e9f;     // seconds since the sequencer last played a step: where REC puts a hit

	// The sequencer. Its clock, run and reset are read as Endebyrdnes reads them.
	Sequencer seq;
	Swing swing;
	Ratchets ratchets;        // the hits still to come of steps that sound more than once
	endeb::ClockScaler scaler;
	enum RunMode { RUN_AUTO, RUN_TRIGGER, RUN_GATE, RUN_START };
	int runMode = RUN_AUTO;
	float sinceStep = 1e9f;   // seconds since the clock last called for a step
	bool stepDropped = false; // that step was not played, because it was stopped
	bool wasRunning = true;
	dsp::SchmittTrigger clockTrigger, runTrigger, prevTrigger, nextTrigger;
	dsp::BooleanTrigger patternButtons[NUM_PATTERNS], stepButtons[NUM_VOICES * NUM_STEPS], shiftButtons[2];
	std::atomic<int> shiftAsk{0}; // the menu's shifts, waiting for the next sample: steps later, or earlier below 0
	int lightDivider = 0;
	// The row of expanders at the right.
	HearmToRow toRow[2];
	uint32_t serial = 0;
	unsigned rowFilled = 0; // bit p: some expander's lane has steps in pattern p
	int rowLength = 0;      // how many expanders are answering

	Hearm() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		rightExpander.producerMessage = &toRow[0];
		rightExpander.consumerMessage = &toRow[1];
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
			configParam(RUST_PARAM + k, 0.f, 1.f, rest[k][6], name + " rust", "%", 0.f, 100.f);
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

			const std::string neighbour = string::lowercase(voiceName((k + NUM_VOICES - 1) % NUM_VOICES));
			configParam(FM_PARAM + k, 0.f, 1.f, 0.f, name + " FM from the " + neighbour, "%", 0.f, 100.f)->description =
				"How hard the " + neighbour + "'s sound bends this voice's oscillators, at audio rate, as one operator of an FM synth bends another. "
				"The voice keeps its pitch. The " + neighbour + " is taken after its envelope and before its drive, so its LEVEL does not matter";
			configParam<CutoffQuantity>(CUTOFF_PARAM + k, 0.f, 1.f, 1.f, name + " cutoff")->description =
				"A low-pass on the voice, before its drive. At the top it is out of the path";
			configParam(CLICK_PARAM + k, 0.f, 1.f, 0.f, name + " click", "%", 0.f, 100.f)->description =
				"How far each hit throws the filter open, and how long it takes to fall back (5 to 150 ms). A harder hit opens it further. "
				"Does nothing while CUTOFF is at the top";
			configSwitch(HOLD_PARAM + k, 0.f, 1.f, 0.f, "Hold the " + string::lowercase(name), {"Off", "On"})->description =
				"On: the voice sounds for as long as its TRIG jack or HIT button is held, and dies by DECAY when let go. "
				"The sequencer's steps are never held";
			getParamQuantity(HOLD_PARAM + k)->randomizeEnabled = false;
			configInput(CHOKE_INPUT + k, name + " choke: a trigger shuts the voice in 5 ms, whatever its decay. A hit that arrives with it still plays");
			configInput(IN_INPUT + k, name + " audio in: joins the voice's own sound ahead of its envelope, filter, drive and rust "
			            "(5 V is as loud as the voice; right-click to leave the voice's own sound out)");
			configOutput(RND_OUTPUT + k, name + " random loop: the number drawn for the last hit that sounded, -5 to 5 V");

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
			setEffect(k, RUSTS);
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
		configSwitch(REC_PARAM, 0.f, 1.f, 0.f, "Record", {"Off", "On"})->description =
			"On, while the sequencer runs: a hit played at a voice's TRIG jack or HIT button is put on the nearest step of the pattern playing. "
			"Steps are only added";
		getParamQuantity(REC_PARAM)->randomizeEnabled = false;
		configButton(SHIFT_BACK_PARAM, "Shift: the pattern on show, a step earlier")->description =
			"Every step moves one place earlier and the first comes round to the end. A lane with a length of its own goes round that length";
		configButton(SHIFT_ON_PARAM, "Shift: the pattern on show, a step later")->description =
			"Every step moves one place later and the last comes round to the start. A lane with a length of its own goes round that length";
		for (int p = 0; p < NUM_PATTERNS; p++)
			configButton(PATTERN_PARAM + p, string::f("Pattern %d", p + 1));
		for (int k = 0; k < NUM_VOICES; k++) {
			std::string name = voiceName(k);
			for (int i = 0; i < NUM_STEPS; i++)
				configButton(STEP_PARAM + NUM_STEPS * k + i, string::f("%s, step %d", name.c_str(), i + 1))->description =
					"Right-click for a ratchet: how many times the step sounds";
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
		ratchets.reset();
		scaler = endeb::ClockScaler();
		runMode = RUN_AUTO;
		for (int k = 0; k < NUM_VOICES; k++) {
			setEffect(k, RUSTS);
			alone[k] = false;
		}
		sincePlayed = 1e9f;
	}

	// What a voice's RUST knob is. The knob and the random loop's choice of it take the effect's name.
	void setEffect(int k, int effect) {
		effects[k] = clamp(effect, 0, NUM_EFFECTS - 1);
		static const char* const what[NUM_EFFECTS] = {
			"Holds the sound to a low sample rate and a few bits",
			"Two short delays wandering a few milliseconds apart",
			"A very short delay, swept and fed back on itself",
			"Four all-pass stages, swept and fed back",
			"The top filtered off, a tape's soft ceiling, a slow waver in pitch, and hiss that comes up with the sound",
		};
		ParamQuantity* q = getParamQuantity(RUST_PARAM + k);
		q->name = std::string(voiceName(k)) + " " + string::lowercase(effectName(effects[k]));
		q->description = std::string(what[effects[k]]) + (effects[k] == RUSTS || effects[k] == AGE ? "" : ". Its sweep starts again at each hit")
			+ ". Right-click for what this knob is";
		SwitchQuantity* target = dynamic_cast<SwitchQuantity*>(getParamQuantity(TARGET_PARAM + k));
		if (target && (int) target->labels.size() > TO_RUST)
			target->labels[TO_RUST] = effectName(effects[k]);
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

	// A pattern with no steps in it, in Hearm's four lanes or in any expander's.
	bool isEmpty(int p) { return seq.isEmpty(p) && !((rowFilled >> p) & 1u); }
	int nextEmpty(int from) {
		for (int n = 1; n < NUM_PATTERNS; n++)
			if (isEmpty((from + n) % NUM_PATTERNS))
				return (from + n) % NUM_PATTERNS;
		return -1;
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
		// each lane's ratchets as a number, three bits a step: how many times it sounds, less one
		json_t* ratchetsJ = json_array();
		for (int p = 0; p < NUM_PATTERNS; p++) {
			json_t* lanes = json_array();
			for (int k = 0; k < NUM_VOICES; k++) {
				int bits = 0;
				for (int i = 0; i < NUM_STEPS; i++)
					bits |= (seq.hits[p][k][i] - 1) << (3 * i);
				json_array_append_new(lanes, json_integer(bits));
			}
			json_array_append_new(ratchetsJ, lanes);
		}
		json_object_set_new(root, "ratchets", ratchetsJ);
		json_object_set_new(root, "pattern", json_integer(seq.pattern));
		json_object_set_new(root, "waitForEnd", json_boolean(seq.waitForEnd));
		json_object_set_new(root, "runMode", json_integer(runMode));
		// each voice's effect in RUST's place and what its IN does, and each lane's length and division
		json_t* effectsJ = json_array();
		json_t* aloneJ = json_array();
		json_t* lengthsJ = json_array();
		json_t* dividesJ = json_array();
		for (int k = 0; k < NUM_VOICES; k++) {
			json_array_append_new(effectsJ, json_integer(effects[k]));
			json_array_append_new(aloneJ, json_boolean(alone[k]));
			json_array_append_new(lengthsJ, json_integer(seq.length[k]));
			json_array_append_new(dividesJ, json_integer(seq.divide[k]));
		}
		json_object_set_new(root, "effects", effectsJ);
		json_object_set_new(root, "inAlone", aloneJ);
		json_object_set_new(root, "laneLengths", lengthsJ);
		json_object_set_new(root, "laneDivisions", dividesJ);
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
		json_t* ratchetsJ = json_object_get(root, "ratchets");
		for (int p = 0; p < NUM_PATTERNS && json_is_array(ratchetsJ); p++) {
			json_t* lanes = json_array_get(ratchetsJ, p);
			for (int k = 0; k < NUM_VOICES; k++) {
				json_t* v = json_array_get(lanes, k);
				if (!json_is_integer(v))
					continue;
				int bits = (int) json_integer_value(v);
				for (int i = 0; i < NUM_STEPS; i++)
					seq.hits[p][k][i] = (unsigned char) (((bits >> (3 * i)) & 7) + 1);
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
		// A patch from before these were there has none of them, and is left as a new module has them.
		for (int k = 0; k < NUM_VOICES; k++) {
			json_t* e = json_array_get(json_object_get(root, "effects"), k);
			setEffect(k, json_is_integer(e) ? (int) json_integer_value(e) : RUSTS);
			alone[k] = json_is_true(json_array_get(json_object_get(root, "inAlone"), k));
			json_t* len = json_array_get(json_object_get(root, "laneLengths"), k);
			seq.setLength(k, json_is_integer(len) ? (int) json_integer_value(len) : NUM_STEPS);
			json_t* by = json_array_get(json_object_get(root, "laneDivisions"), k);
			seq.setDivide(k, json_is_integer(by) ? (int) json_integer_value(by) : 1);
		}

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
		s.fm = params[FM_PARAM + k].getValue();
		s.filter = params[CUTOFF_PARAM + k].getValue();
		s.click = params[CLICK_PARAM + k].getValue();
		s.effect = effects[k];
		s.hold = params[HOLD_PARAM + k].getValue() > 0.5f;
		s.own = !(alone[k] && inputs[IN_INPUT + k].isConnected());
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
		// ---- the row of expanders: what each said a sample ago. Their solos count with the four here,
		// their hits draw on the one supply, and their sound joins the mix further down.
		float rowMono = 0.f, rowLeft = 0.f, rowRight = 0.f, rowFault = 0.f;
		unsigned filled = 0;
		int answering = 0;
		bool reset = false;
		{
			Module* x = rightExpander.module;
			for (int n = 0; n < MOST_EXPANDERS && x && x->model == modelHearmExpander; n++, x = x->rightExpander.module) {
				const RowToHearm* from = (const RowToHearm*) x->leftExpander.consumerMessage;
				if (!from || x->isBypassed())
					continue;
				answering++;
				anySolo = anySolo || from->solo;
				filled |= from->filled;
				rowFault = std::max(rowFault, from->fault);
				if (from->draw > 0.f)
					sag.draw(from->draw);
				if (!from->inMix)
					continue;
				rowMono += from->sound;
				if (stereo) {
					float gl = 1.f, gr = 1.f;
					panGains(from->pan, gl, gr);
					rowLeft += gl * from->sound;
					rowRight += gr * from->sound;
				}
			}
		}
		rowFilled = filled;
		rowLength = answering;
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
		// SHIFT: the pattern on show moves a step earlier or later, each lane round its own length.
		// The expanders are told further down, and move their lanes with it.
		int shiftBy = shiftAsk.exchange(0);
		if (shiftButtons[0].process(params[SHIFT_BACK_PARAM].getValue() > 0.5f))
			shiftBy--;
		if (shiftButtons[1].process(params[SHIFT_ON_PARAM].getValue() > 0.5f))
			shiftBy++;
		const int shiftOf = seq.shown();
		if (shiftBy != 0)
			seq.shift(shiftOf, shiftBy);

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
			ratchets.reset();
			reset = true;
			for (int k = 0; k < NUM_VOICES; k++)
				loops[k].restart();
			if (recent)
				step = scaler.begin(rate()) || step;
		}
		// Swing: the second step of each pair is held back a share of the time between
		// the clock's steps, and played when that time has passed.
		const int stepBefore = seq.step, countBefore = seq.count;
		// Ratchets: the later hits of a step that sounds more than once come due here.
		unsigned plays = ratchets.process(args.sampleTime);
		bool due = swing.process(args.sampleTime);
		if (!running) {
			swing.drop();
			ratchets.reset();
			plays = 0u;
		}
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
		if (seq.count != countBefore) {
			sincePlayed = 0.f;
			// Each lane whose step this was: its hits after the first are spread through
			// the step's own time, and whatever was left of its last step is dropped.
			for (int k = 0; k < NUM_VOICES; k++)
				if (seq.struck[k] >= 0)
					ratchets.start(k, seq.struck[k], stepSeconds(swing.period, seq.divide[k], seq.step % 2 == 1, params[SWING_PARAM].getValue()));
		}
		else if (sincePlayed < 100.f)
			sincePlayed += args.sampleTime;
		// REC: a hit played by hand goes on the step it is nearest, as the swing shares the time out.
		const bool recording = running && params[REC_PARAM].getValue() > 0.5f;
		const bool later = nearerNext(sincePlayed, swing.period, seq.step % 2 == 0, params[SWING_PARAM].getValue());
		// REFILL: the first step of a bar finds the supply full, before its own hits draw on it.
		if (seq.step == 0 && stepBefore != 0 && params[REFILL_PARAM].getValue() > 0.5f)
			sag.refill();

		// ---- the faults. With the FAULT jack in use, its voltage scales all three.
		float fault = inputs[FAULT_INPUT].isConnected() ? clamp(inputs[FAULT_INPUT].getVoltage() * 0.1f, 0.f, 1.f) : 1.f;
		float droop = sag.process(params[SAG_PARAM].getValue() * fault, args.sampleRate);
		float sagging = sagGain(droop);
		float misfire = params[MISFIRE_PARAM].getValue() * fault;
		float dropout = params[DROPOUT_PARAM].getValue() * fault;
		faultShow = std::max(std::max(faultShow, droop), rowFault);
		sagShown = droop;

		// ---- the voices
		float mono = rowMono, left = rowLeft, right = rowRight, ducked = 1.f;
		for (int k = 0; k < NUM_VOICES; k++) {
			if (newButtons[k].process(params[NEW_PARAM + k].getValue() > 0.5f))
				loops[k].scramble();
			bool hit = triggers[k].process(inputs[TRIG_INPUT + k].getVoltage(), 0.1f, 1.f);
			const bool byJack = hit;
			// the sequencer's step for this voice, unless its lane is muted
			if (((plays >> k) & 1u) && !isMuted(k))
				hit = true;
			bool pressed = buttons[k].process(params[HIT_PARAM + k].getValue() > 0.5f);
			if (recording && (byJack || pressed))
				seq.record(k, later);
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
			outputs[RND_OUTPUT + k].setVoltage(5.f * loops[k].held);
			// CHOKE shuts what is ringing. A hit that came with it, a moment before, is left to play.
			if (chokeTriggers[k].process(inputs[CHOKE_INPUT + k].getVoltage(), 0.1f, 1.f)
			    && !(voices[k].rising && voices[k].age < CHOKE_GRACE))
				voices[k].choke();
			// What reaches the voice from outside: a sound at IN, its neighbour for FM, and whether its trigger is still held.
			Feed feed;
			feed.plugged = inputs[IN_INPUT + k].isConnected();
			if (feed.plugged)
				feed.in = clamp(inputs[IN_INPUT + k].getVoltageSum(), -12.f, 12.f) * 0.2f;
			feed.bend = voices[(k + NUM_VOICES - 1) % NUM_VOICES].raw;
			feed.gate = triggers[k].isHigh() || params[HIT_PARAM + k].getValue() > 0.5f;
			float v = voices[k].process(s, args.sampleRate, feed) * sagging;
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

		// ---- what the row is told. It is written only while there is a row to read it.
		if (rightExpander.module && rightExpander.module->model == modelHearmExpander) {
			HearmToRow* to = (HearmToRow*) rightExpander.producerMessage;
			to->serial = ++serial;
			to->running = running;
			to->stepped = seq.count != countBefore;
			to->restarted = reset;
			to->second = seq.step % 2 == 1;
			to->recording = recording;
			to->later = later;
			to->count = seq.count;
			to->pattern = seq.pattern;
			to->shown = seq.shown();
			to->upcoming = seq.upcoming();
			to->shift = shiftBy;
			to->shiftPattern = shiftOf;
			to->period = swing.period;
			to->swing = params[SWING_PARAM].getValue();
			to->droop = droop;
			to->sagging = sagging;
			to->misfire = misfire;
			to->dropout = dropout;
			to->ducked = ducked;
			to->anySolo = anySolo;
			rightExpander.messageFlipRequested = true;
		}

		if (++lightDivider >= 64) {
			lightDivider = 0;
			for (int k = 0; k < NUM_VOICES; k++) {
				lights[HIT_LIGHT + k].setBrightnessSmooth(voices[k].env * voices[k].accent, 64.f * args.sampleTime);
				lights[SOLO_LIGHT + k].setBrightness(solo[k] ? 1.f : 0.f);
				lights[HOLD_LIGHT + k].setBrightness(params[HOLD_PARAM + k].getValue() > 0.5f ? 1.f : 0.f);
				// The steps of the pattern on show: bone where set (dimmer on a muted lane, and faint past the
				// lane's length), red where the lane is playing, which is its own place.
				bool muted = isMuted(k);
				for (int i = 0; i < NUM_STEPS; i++) {
					bool on = seq.on[seq.shown()][k][i], here = seq.laneStep[k] == i && seq.pattern == seq.shown();
					int id = STEP_LIGHT + 2 * (NUM_STEPS * k + i);
					lights[id].setBrightness(on && !here ? (i >= seq.length[k] ? 0.1f : (muted ? 0.3f : 0.85f)) : 0.f);
					lights[id + 1].setBrightness(here ? (on && !muted ? 1.f : 0.3f) : 0.f);
				}
			}
			// The pattern on show is bright, the others faint if they have steps and dark if empty.
			// Red is the pattern waiting its turn or, in a chain, the one playing.
			for (int p = 0; p < NUM_PATTERNS; p++) {
				bool red = seq.chain ? (p == seq.pattern && seq.step >= 0) : p == seq.queued;
				lights[PATTERN_LIGHT + 2 * p].setBrightness(p == seq.shown() ? (red ? 0.45f : 0.85f) : (isEmpty(p) ? 0.f : 0.12f));
				lights[PATTERN_LIGHT + 2 * p + 1].setBrightness(red ? 0.8f : 0.f);
			}
			lights[CHAIN_LIGHT].setBrightness(seq.chain ? 1.f : 0.f);
			lights[REC_LIGHT].setBrightness(params[REC_PARAM].getValue() > 0.5f ? (running ? 1.f : 0.3f) : 0.f); // dim while stopped: nothing is taken down
			lights[RUN_LIGHT].setBrightness(running ? (isWaiting() ? 0.25f : 1.f) : 0.f); // dim while its clock is stopped
			lights[REFILL_LIGHT].setBrightness(params[REFILL_PARAM].getValue() > 0.5f ? 1.f : 0.f);
			lights[FAULT_LIGHT].setBrightnessSmooth(faultShow, 64.f * args.sampleTime);
			faultShow = 0.f;
		}
	}
};

constexpr float Hearm::PAN_REST[NUM_VOICES];
constexpr float Hearm::CHOKE_GRACE;
const int Hearm::LOOP_REST;

// ---------------------------------------------------------------- the expander
//
// One more drum voice for Hearm, with a lane of its own in Hearm's sequencer.
// The voices are made in src/drum/HearmVoices; this is the panel and the jacks.
struct HearmExpander : Module {
	enum ParamId {
		TUNE_PARAM, DECAY_PARAM, A_PARAM, B_PARAM, C_PARAM, DRIVE_PARAM, RUST_PARAM, LEVEL_PARAM, // the eight MOD can go to, in this order
		PAN_PARAM, HIT_PARAM, SOLO_PARAM, ENUMS(STEP_PARAM, NUM_STEPS), PARAMS_LEN
	};
	enum InputId { TRIG_INPUT, ACCENT_INPUT, CHOKE_INPUT, TUNE_INPUT, MOD_INPUT, MUTE_INPUT, INPUTS_LEN };
	enum OutputId { VOICE_OUTPUT, TRIG_OUTPUT, OUTPUTS_LEN };
	enum LightId { HIT_LIGHT, SOLO_LIGHT, ENUMS(STEP_LIGHT, NUM_STEPS * 2), LINK_LIGHT, LIGHTS_LEN };
	static const int KNOBS = 8;

	struct TuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			HearmExpander* m = dynamic_cast<HearmExpander*>(module);
			if (m && m->kind == SAMPLE)
				return string::f("%+.1f", 12.f * getValue());
			return ParamQuantity::getDisplayValueString();
		}
	};
	struct DecayQuantity : ParamQuantity {
		int kind() { HearmExpander* m = dynamic_cast<HearmExpander*>(module); return m ? m->kind : STRUCK; }
		bool whole() { return kind() == SAMPLE && getValue() >= 0.98f; }
		std::string getDisplayValueString() override {
			if (whole())
				return "Not faded";
			float s = extraDecaySeconds(kind(), getValue());
			return s < 1.f ? string::f("%.0f", s * 1000.f) : string::f("%.2f", s);
		}
		std::string getUnit() override { return whole() ? "" : (extraDecaySeconds(kind(), getValue()) < 1.f ? " ms" : " s"); }
	};
	// The first of the voice's own knobs. On BOX it chooses a sound, and says which.
	struct FirstQuantity : ParamQuantity {
		bool box() { HearmExpander* m = dynamic_cast<HearmExpander*>(module); return m && m->kind == BOX; }
		std::string getDisplayValueString() override { return box() ? boxName(boxKind(getValue())) : ParamQuantity::getDisplayValueString(); }
		std::string getUnit() override { return box() ? "" : ParamQuantity::getUnit(); }
	};

	ExtraVoice voice;
	Lane lane;
	Ratchets ratchets; // its first lane is this one
	Misfire misfire;
	Dropout dropout;
	int kind = STRUCK;          // the voice chosen; the audio thread takes it up at its next sample
	int effect = RUSTS;         // what the RUST knob is
	bool effectChosen = false;  // by hand, so that a change of voice leaves it
	int modTarget = A_PARAM;    // the knob MOD is added to
	bool outsideDuck = false;   // the kick does not push it down
	dsp::SchmittTrigger trigger, chokeTrigger;
	dsp::BooleanTrigger button, stepButtons[NUM_STEPS];
	dsp::PulseGenerator trigPulse;
	RowToHearm toHearm[2];
	uint32_t lastSerial = 0;
	bool linked = false;        // a Hearm at the left end of the row is answering
	int shown = 0, playing = 0; // Hearm's pattern on show, and the one playing
	int lightDivider = 0;
	// SAMPLE's file. Loaded on the UI's thread and handed over.
	std::string path, name, problem;
	bool missing = false;
	std::mutex handover;
	std::atomic<bool> waiting{false}, returned{false};
	std::shared_ptr<snaed::Sample> incoming, outgoing;
	std::shared_ptr<snaed::Sample> sounding; // the audio thread's
	std::shared_ptr<snaed::Sample> held;     // the UI's

	HearmExpander() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		leftExpander.producerMessage = &toHearm[0];
		leftExpander.consumerMessage = &toHearm[1];
		const float* rest = extraRest(STRUCK);
		configParam<TuneQuantity>(TUNE_PARAM, -2.f, 2.f, 0.f, "Tune");
		configParam<DecayQuantity>(DECAY_PARAM, 0.f, 1.f, rest[0], "Decay");
		configParam<FirstQuantity>(A_PARAM, 0.f, 1.f, rest[1], "", "%", 0.f, 100.f);
		configParam(B_PARAM, 0.f, 1.f, rest[2], "", "%", 0.f, 100.f);
		configParam(C_PARAM, 0.f, 1.f, rest[3], "", "%", 0.f, 100.f);
		configParam(DRIVE_PARAM, 0.f, 1.f, 0.f, "Drive", "%", 0.f, 100.f)->description = "A lopsided overdrive";
		configParam(RUST_PARAM, 0.f, 1.f, 0.f, "Rust", "%", 0.f, 100.f);
		configParam(LEVEL_PARAM, 0.f, 1.f, 0.8f, "Level", "%", 0.f, 100.f);
		configParam(PAN_PARAM, -1.f, 1.f, 0.f, "Pan", "%", 0.f, 100.f)->description =
			"Where it sits in Hearm's mix when both of Hearm's mix outputs are used (-100% left, 100% right)";
		configButton(HIT_PARAM, "Hit");
		configSwitch(SOLO_PARAM, 0.f, 1.f, 0.f, "Solo", {"Off", "On"})->description =
			"With any solo on, on Hearm or on an expander, only the soloed voices are heard";
		getParamQuantity(SOLO_PARAM)->randomizeEnabled = false;
		for (int i = 0; i < NUM_STEPS; i++)
			configButton(STEP_PARAM + i, string::f("Step %d", i + 1))->description =
				"Of the pattern Hearm has on show. Right-click for a ratchet: how many times the step sounds";
		configInput(TRIG_INPUT, "Trigger");
		configInput(ACCENT_INPUT, "Accent (0 to 10 V, read at each hit; full with nothing plugged in)");
		configInput(CHOKE_INPUT, "Choke: a trigger shuts the voice in 5 ms, whatever its decay. A hit that arrives with it still plays");
		configInput(TUNE_INPUT, "Tune CV (1 V/oct)");
		configInput(MOD_INPUT, "Mod: 0 to 10 V is the whole of a knob's range, added to it. Which knob is in the menu");
		configInput(MUTE_INPUT, "Mute: while high, the lane's steps are left out (the TRIG jack and HIT button still play)");
		configOutput(VOICE_OUTPUT, "The voice alone (plugging in takes it out of Hearm's mix)");
		configOutput(TRIG_OUTPUT, "Trigger: a 10 V pulse each time the voice is hit, by its TRIG jack, its lane or its button, "
		             "once the mute and Hearm's MISFIRE have had their say");
		configLight(LINK_LIGHT, "A Hearm is at the left end of the row");
		voice.rng.seed(random::u32());
		misfire.rng.seed(random::u32());
		dropout.rng.seed(random::u32());
		setVoice(STRUCK);
	}

	// Names the knobs for the voice, and for what the RUST knob is.
	void rename() {
		const std::string v = extraName(kind);
		ParamQuantity* tune = getParamQuantity(TUNE_PARAM);
		tune->name = v + " tune";
		if (kind == SAMPLE) {
			tune->unit = " semitones";
			tune->displayBase = 0.f;
			tune->displayMultiplier = 12.f;
			tune->description = "The speed it plays at, and so its pitch";
		}
		else {
			tune->unit = kind == MOTOR ? " pulses a second" : " Hz";
			tune->displayBase = std::pow(2.f, extraTuneSpan(kind));
			tune->displayMultiplier = extraBaseHz(kind, params[A_PARAM].getValue());
			tune->description = "";
		}
		getParamQuantity(DECAY_PARAM)->name = v + " decay";
		for (int c = 0; c < 3; c++) {
			ParamQuantity* q = getParamQuantity(A_PARAM + c);
			q->name = v + " " + string::lowercase(extraControl(kind, c));
			q->description = extraControlSays(kind, c);
		}
		getParamQuantity(DRIVE_PARAM)->name = v + " drive";
		static const char* const what[NUM_EFFECTS] = {
			"Holds the sound to a low sample rate and a few bits",
			"Two short delays wandering a few milliseconds apart",
			"A very short delay, swept and fed back on itself",
			"Four all-pass stages, swept and fed back",
			"The top filtered off, a tape's soft ceiling, a slow waver in pitch, and hiss that comes up with the sound",
		};
		ParamQuantity* rust = getParamQuantity(RUST_PARAM);
		rust->name = v + " " + string::lowercase(effectName(effect));
		rust->description = std::string(what[effect]) + (effect == RUSTS || effect == AGE ? "" : ". Its sweep starts again at each hit")
			+ ". Right-click for what this knob is";
		getParamQuantity(LEVEL_PARAM)->name = v + " level";
		getParamQuantity(PAN_PARAM)->name = v + " pan";
		getParamQuantity(HIT_PARAM)->name = "Hit the " + string::lowercase(v);
		getParamQuantity(SOLO_PARAM)->name = "Solo the " + string::lowercase(v);
	}

	void setVoice(int k) {
		kind = clamp(k, 0, NUM_EXTRAS - 1);
		if (!effectChosen)
			effect = extraEffect(kind);
		rename();
	}
	void setEffect(int e, bool byHand) {
		effect = clamp(e, 0, NUM_EFFECTS - 1);
		effectChosen = byHand;
		rename();
	}
	// Puts the voice's knobs where a plain version of it has them.
	void rest() {
		const float* r = extraRest(kind);
		params[TUNE_PARAM].setValue(0.f);
		params[DECAY_PARAM].setValue(r[0]);
		for (int c = 0; c < 3; c++)
			params[A_PARAM + c].setValue(r[1 + c]);
	}

	// ---- the sample (all of this on the UI's thread)
	void give(std::shared_ptr<snaed::Sample> sample) {
		std::lock_guard<std::mutex> lock(handover);
		incoming = sample;
		waiting = true;
		held = sample;
	}
	// Lets go of the sample the audio thread has finished with. Called as the panel is drawn.
	void collect() {
		if (!returned)
			return;
		std::shared_ptr<snaed::Sample> done;
		{
			std::lock_guard<std::mutex> lock(handover);
			done.swap(outgoing);
			returned = false;
		}
	}
	static bool read(const std::string& from, std::shared_ptr<snaed::Sample>& sample, std::string& why) {
		sample.reset();
		if (!system::isFile(from)) {
			why = "it is not there";
			return false;
		}
		if (system::getFileSize(from) > (uint64_t) 1 << 30) {
			why = "it is too large (over 1 GB)";
			return false;
		}
		std::vector<uint8_t> bytes;
		try {
			bytes = system::readFile(from);
		}
		catch (std::exception& e) {
			why = "it could not be opened";
			return false;
		}
		std::shared_ptr<snaed::Sample> s = std::make_shared<snaed::Sample>();
		if (!snaed::decode(bytes.data(), bytes.size(), *s, why))
			return false;
		// The voice is mono: a stereo file's two sides are added, at half size.
		if (s->channels > 1) {
			for (size_t i = 0; i < s->frames; i++)
				s->data[0][i] = 0.5f * (s->data[0][i] + s->data[1][i]);
			s->data[1].clear();
			s->data[1].shrink_to_fit();
			s->channels = 1;
		}
		sample = s;
		return true;
	}
	// Loads a file. One that cannot be read is refused, and what was loaded stays.
	bool load(const std::string& from) {
		std::shared_ptr<snaed::Sample> sample;
		std::string why;
		if (!read(from, sample, why)) {
			problem = system::getFilename(from) + ": " + why;
			WARN("Hearm Expander: %s was not read: %s", from.c_str(), why.c_str());
			return false;
		}
		path = from;
		name = system::getFilename(from);
		problem.clear();
		missing = false;
		give(sample);
		return true;
	}
	void unload() {
		path.clear();
		name.clear();
		problem.clear();
		missing = false;
		give(std::shared_ptr<snaed::Sample>());
	}

	void onReset() override {
		lane = Lane();
		ratchets.reset();
		misfire.reset();
		dropout.reset();
		effectChosen = false;
		setVoice(STRUCK);
		modTarget = A_PARAM;
		outsideDuck = false;
		unload();
	}

	void onRandomize(const RandomizeEvent& e) override {
		Module::onRandomize(e);
		for (int i = 0; i < NUM_STEPS; i++)
			lane.on[shown][i] = random::uniform() < 0.3f;
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "voice", json_integer(kind));
		json_object_set_new(root, "effect", json_integer(effect));
		json_object_set_new(root, "effectChosen", json_boolean(effectChosen));
		json_object_set_new(root, "mod", json_integer(modTarget));
		json_object_set_new(root, "outsideDuck", json_boolean(outsideDuck));
		// each pattern of the lane as a number, its lowest bit the first step; and its ratchets, three bits a step
		json_t* patterns = json_array();
		json_t* ratchetsJ = json_array();
		for (int p = 0; p < NUM_PATTERNS; p++) {
			int bits = 0, more = 0;
			for (int i = 0; i < NUM_STEPS; i++) {
				bits |= lane.on[p][i] ? 1 << i : 0;
				more |= (lane.hits[p][i] - 1) << (3 * i);
			}
			json_array_append_new(patterns, json_integer(bits));
			json_array_append_new(ratchetsJ, json_integer(more));
		}
		json_object_set_new(root, "patterns", patterns);
		json_object_set_new(root, "ratchets", ratchetsJ);
		json_object_set_new(root, "laneLength", json_integer(lane.length));
		json_object_set_new(root, "laneDivision", json_integer(lane.divide));
		json_object_set_new(root, "path", json_string(path.c_str()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* v;
		effectChosen = json_is_true(json_object_get(root, "effectChosen"));
		if ((v = json_object_get(root, "effect")) && json_is_integer(v))
			effect = clamp((int) json_integer_value(v), 0, NUM_EFFECTS - 1);
		const int e = effect;
		setVoice(json_is_integer(v = json_object_get(root, "voice")) ? (int) json_integer_value(v) : STRUCK);
		effect = e; // as it was saved, chosen by hand or not
		rename();
		modTarget = json_is_integer(v = json_object_get(root, "mod")) ? clamp((int) json_integer_value(v), 0, KNOBS - 1) : (int) A_PARAM;
		outsideDuck = json_is_true(json_object_get(root, "outsideDuck"));
		json_t* patterns = json_object_get(root, "patterns");
		json_t* ratchetsJ = json_object_get(root, "ratchets");
		for (int p = 0; p < NUM_PATTERNS; p++) {
			json_t* a = json_array_get(patterns, p);
			json_t* b = json_array_get(ratchetsJ, p);
			for (int i = 0; i < NUM_STEPS; i++) {
				if (json_is_integer(a))
					lane.on[p][i] = (json_integer_value(a) >> i) & 1;
				if (json_is_integer(b))
					lane.hits[p][i] = (unsigned char) (((json_integer_value(b) >> (3 * i)) & 7) + 1);
			}
		}
		lane.setLength(json_is_integer(v = json_object_get(root, "laneLength")) ? (int) json_integer_value(v) : NUM_STEPS);
		lane.setDivide(json_is_integer(v = json_object_get(root, "laneDivision")) ? (int) json_integer_value(v) : 1);
		lane.restart();
		std::string saved = json_is_string(v = json_object_get(root, "path")) ? json_string_value(v) : "";
		if (saved.empty()) {
			unload();
			return;
		}
		if (!load(saved)) {
			// the file has gone: its place is kept, so that it comes back when the file does
			path = saved;
			name = system::getFilename(saved);
			missing = true;
			give(std::shared_ptr<snaed::Sample>());
		}
	}

	// The Hearm at the left end of the row, if this is one of the first eight of its expanders and it is not bypassed.
	Module* hearm() {
		Module* x = leftExpander.module;
		for (int place = 0; place < MOST_EXPANDERS && x; place++, x = x->leftExpander.module) {
			if (x->model == modelHearm)
				return x->isBypassed() ? NULL : x;
			if (x->model != modelHearmExpander)
				return NULL;
		}
		return NULL;
	}

	Settings settings() {
		float knob[KNOBS];
		for (int i = 0; i < KNOBS; i++)
			knob[i] = params[TUNE_PARAM + i].getValue();
		if (inputs[MOD_INPUT].isConnected())
			knob[modTarget] += inputs[MOD_INPUT].getVoltage() * 0.1f * (modTarget == TUNE_PARAM ? 4.f : 1.f);
		Settings s;
		s.tune = knob[TUNE_PARAM] * extraTuneSpan(kind) + inputs[TUNE_INPUT].getVoltage();
		s.decay = clamp(knob[DECAY_PARAM], 0.f, 1.f);
		s.a = clamp(knob[A_PARAM], 0.f, 1.f);
		s.b = clamp(knob[B_PARAM], 0.f, 1.f);
		s.c = clamp(knob[C_PARAM], 0.f, 1.f);
		s.drive = clamp(knob[DRIVE_PARAM], 0.f, 1.f);
		s.rust = clamp(knob[RUST_PARAM], 0.f, 1.f);
		s.level = clamp(knob[LEVEL_PARAM], 0.f, 1.f);
		s.effect = effect;
		return s;
	}

	void process(const ProcessArgs& args) override {
		// a sample loaded or taken out
		if (waiting.load(std::memory_order_relaxed) && handover.try_lock()) {
			outgoing = sounding;
			sounding = incoming;
			incoming.reset();
			waiting = false;
			returned = true;
			handover.unlock();
			if (voice.kind == SAMPLE)
				voice.reset();
			voice.sample = sounding ? sounding->left() : NULL;
			voice.frames = sounding ? sounding->frames : 0;
			voice.fileRate = sounding ? sounding->sampleRate : 0.f;
		}
		if (voice.kind != kind) {
			voice.reset();
			voice.kind = kind;
		}

		// ---- Hearm, as it was a sample ago. With none, or one that has stopped answering, this is a voice on its own.
		static const HearmToRow alone;
		const HearmToRow* h = &alone;
		Module* main = hearm();
		const HearmToRow* said = main ? (const HearmToRow*) main->rightExpander.consumerMessage : NULL;
		linked = said && said->serial != lastSerial;
		if (said)
			lastSerial = said->serial;
		if (linked) {
			h = said;
			shown = clamp(h->shown, 0, NUM_PATTERNS - 1);
			playing = clamp(h->pattern, 0, NUM_PATTERNS - 1);
		}

		// ---- the lane
		for (int i = 0; i < NUM_STEPS; i++)
			if (stepButtons[i].process(params[STEP_PARAM + i].getValue() > 0.5f) && linked)
				lane.toggle(shown, i);
		if (h->shift != 0) // Hearm's SHIFT moves this lane with its own
			lane.shift(h->shiftPattern, h->shift);
		if (h->restarted) {
			lane.restart();
			ratchets.reset();
		}
		bool plays = (ratchets.process(args.sampleTime) & 1u) != 0u;
		if (!h->running) {
			ratchets.reset();
			plays = false;
		}
		if (h->stepped) {
			const int n = lane.clock(h->count, h->pattern);
			if (n >= 0)
				ratchets.start(0, n, stepSeconds(h->period, lane.divide, h->second, h->swing));
			if (n > 0)
				plays = true;
		}
		const bool muted = inputs[MUTE_INPUT].getVoltage() >= 1.f;

		// ---- the hit
		bool hit = trigger.process(inputs[TRIG_INPUT].getVoltage(), 0.1f, 1.f);
		const bool byJack = hit;
		if (plays && !muted)
			hit = true;
		const bool pressed = button.process(params[HIT_PARAM].getValue() > 0.5f);
		if (h->recording && (byJack || pressed))
			lane.record(h->count, h->pattern, h->upcoming, h->later);
		// A low supply pulls the voice down with it.
		const Settings s = sagged(settings(), h->droop);
		// A misfire may weaken the hit, keep it for later, or send a second after it. The button plays true.
		float fault = 0.f, draw = 0.f, strength = 1.f;
		const bool sounds = hit || pressed;
		bool fires = sounds && (pressed || misfire.hit(h->misfire, strength));
		if (sounds && !pressed && (!fires || strength < 1.f || misfire.pending))
			fault = 1.f;
		if (misfire.process(args.sampleTime, strength))
			fires = true;
		if (fires) {
			float accent = 1.f;
			if (inputs[ACCENT_INPUT].isConnected())
				accent = clamp(inputs[ACCENT_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
			accent *= strength;
			voice.trigger(accent, s);
			draw = extraSagCost(kind) * accent;
			trigPulse.trigger(1e-3f);
		}
		outputs[TRIG_OUTPUT].setVoltage(trigPulse.process(args.sampleTime) ? 10.f : 0.f);
		// CHOKE shuts what is ringing. A hit that came with it, a moment before, is left to play.
		if (chokeTrigger.process(inputs[CHOKE_INPUT].getVoltage(), 0.1f, 1.f) && !voice.young(Hearm::CHOKE_GRACE))
			voice.choke();

		// ---- the voice. DUST's bed sounds while Hearm runs; on its own, always.
		voice.bed = !linked || h->running;
		float v = voice.process(s, args.sampleRate) * h->sagging;
		// a bad contact on the way out
		const float contact = dropout.process(h->dropout, args.sampleRate);
		if (contact == 0.f && voice.sounding())
			fault = 1.f;
		v *= contact;
		if (!outsideDuck)
			v *= h->ducked;
		const bool solo = params[SOLO_PARAM].getValue() > 0.5f;
		// A voice silenced by another's solo still plays on underneath, so it comes back mid-hit.
		if (h->anySolo && !solo)
			v = 0.f;
		outputs[VOICE_OUTPUT].setVoltage(v);

		// ---- what Hearm is told
		RowToHearm* to = (RowToHearm*) leftExpander.producerMessage;
		to->sound = v;
		to->pan = params[PAN_PARAM].getValue();
		to->inMix = !outputs[VOICE_OUTPUT].isConnected();
		to->solo = solo;
		to->draw = draw;
		to->fault = fault;
		to->filled = 0;
		for (int p = 0; p < NUM_PATTERNS; p++)
			to->filled |= lane.isEmpty(p) ? 0u : 1u << p;
		leftExpander.messageFlipRequested = true;

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[HIT_LIGHT].setBrightnessSmooth(voice.glow, 64.f * args.sampleTime);
			lights[SOLO_LIGHT].setBrightness(solo ? 1.f : 0.f);
			lights[LINK_LIGHT].setBrightness(linked ? 1.f : 0.f);
			// The steps of the pattern Hearm has on show, lit as Hearm's are. Away from Hearm the lane is dark.
			for (int i = 0; i < NUM_STEPS; i++) {
				const bool on = lane.on[shown][i], here = lane.laneStep == i && playing == shown;
				lights[STEP_LIGHT + 2 * i].setBrightness(linked && on && !here ? (i >= lane.length ? 0.1f : (muted ? 0.3f : 0.85f)) : 0.f);
				lights[STEP_LIGHT + 2 * i + 1].setBrightness(linked && here ? (on && !muted ? 1.f : 0.3f) : 0.f);
			}
			// BOX's pitch at rest is that of the sound KIND has chosen, and THUD's moves with WEIGHT.
			if (kind == BOX)
				getParamQuantity(TUNE_PARAM)->displayMultiplier = extraBaseHz(BOX, params[A_PARAM].getValue());
			else if (kind == THUD)
				getParamQuantity(TUNE_PARAM)->displayMultiplier = extraBaseHz(THUD) * std::pow(2.f, 1.3f * (1.f - params[C_PARAM].getValue()) - 0.4f);
		}
	}
};

const int HearmExpander::KNOBS;

// The expanders in a Hearm's row, from the UI's thread: Hearm's menu reaches their lanes through this.
static std::vector<HearmExpander*> rowOf(Hearm* m) {
	std::vector<HearmExpander*> row;
	int64_t id = m->rightExpander.moduleId;
	while (id >= 0 && (int) row.size() < MOST_EXPANDERS) {
		HearmExpander* x = dynamic_cast<HearmExpander*>(APP->engine->getModule(id));
		if (!x)
			break;
		row.push_back(x);
		id = x->rightExpander.moduleId;
	}
	return row;
}
static void copyPattern(Hearm* m, int from, int to) {
	if (from < 0 || to < 0 || from == to)
		return;
	m->seq.copy(from, to);
	for (HearmExpander* x : rowOf(m))
		x->lane.copy(from, to);
}
static void clearPattern(Hearm* m, int p) {
	m->seq.clear(p);
	for (HearmExpander* x : rowOf(m))
		x->lane.clear(p);
}
static void plainPattern(Hearm* m, int p) {
	for (int k = 0; k < NUM_VOICES; k++)
		for (int i = 0; i < NUM_STEPS; i++)
			m->seq.hits[p][k][i] = 1;
	for (HearmExpander* x : rowOf(m))
		x->lane.plain(p);
}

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
		const int to = m->nextEmpty(from);
		std::string text = "Copy to the next empty pattern";
		if (m->isEmpty(from))
			text += " (this one is empty)";
		else if (to < 0)
			text += " (none is empty)";
		else
			text += string::f(" (%d)", to + 1);
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem(text, "", [=]() { copyPattern(m, from, m->nextEmpty(from)); }, to < 0 || m->isEmpty(from)));
	}
};

// A step's button. Right-clicking it offers a ratchet: how many times the step sounds.
struct StepButton : VCVLightBezel<TAStepLight<>> {
	void appendContextMenu(Menu* menu) override {
		Hearm* m = dynamic_cast<Hearm*>(module);
		if (!m)
			return;
		const int b = paramId - Hearm::STEP_PARAM, k = b / NUM_STEPS, i = b % NUM_STEPS;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Ratchet: the step sounds"));
		for (int n = 1; n <= Sequencer::MOST_HITS; n++)
			menu->addChild(createCheckMenuItem(n == 1 ? "Once" : (n == 2 ? "Twice" : string::f("%d times", n)), "",
				[=]() { return m->seq.hitsAt(k, i) == n; },
				[=]() { m->seq.setHits(k, i, n); }));
	}
};

// A lane's length and division, as menus.
void appendLaneMenu(Menu* menu, Hearm* m, int k) {
	std::vector<std::string> lengths, divisions = {"Every step", "Every second step", "Every third step", "Every fourth step"};
	for (int i = 1; i <= NUM_STEPS; i++)
		lengths.push_back(i == 1 ? "1 step" : (i == NUM_STEPS ? string::f("%d steps (all)", i) : string::f("%d steps", i)));
	menu->addChild(createIndexSubmenuItem("Length", lengths,
		[=]() { return (size_t) (m->seq.length[k] - 1); },
		[=](size_t i) { m->seq.setLength(k, (int) i + 1); }));
	menu->addChild(createIndexSubmenuItem("Takes", divisions,
		[=]() { return (size_t) (m->seq.divide[k] - 1); },
		[=](size_t i) { m->seq.setDivide(k, (int) i + 1); }));
}

// What a voice's RUST knob is.
void appendEffectMenu(Menu* menu, Hearm* m, int k) {
	std::vector<std::string> names;
	for (int e = 0; e < NUM_EFFECTS; e++)
		names.push_back(effectName(e));
	menu->addChild(createIndexSubmenuItem("This knob is", names,
		[=]() { return (size_t) m->effects[k]; },
		[=](size_t i) { m->setEffect(k, (int) i); }));
}

// Whether a voice's own sound is heard beside what comes in at its IN.
void appendInMenu(Menu* menu, Hearm* m, int k, const std::string& title) {
	menu->addChild(createIndexSubmenuItem(title, {"Kept", "Left out"},
		[=]() { return (size_t) (m->alone[k] ? 1 : 0); },
		[=](size_t i) { m->alone[k] = i == 1; }));
}

struct RustKnob : RoundSmallBlackKnob {
	void appendContextMenu(Menu* menu) override {
		Hearm* m = dynamic_cast<Hearm*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		appendEffectMenu(menu, m, paramId - Hearm::RUST_PARAM);
	}
};

struct InPort : PJ301MPort {
	void appendContextMenu(Menu* menu) override {
		Hearm* m = dynamic_cast<Hearm*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		appendInMenu(menu, m, portId - Hearm::IN_INPUT, "With a cable here, the voice's own sound is");
	}
};

// A lane's name, at the left of its steps. Right-clicking it offers the lane's length and division.
struct LaneName : OpaqueWidget {
	Hearm* module = nullptr;
	int lane = 0;
	void onButton(const ButtonEvent& e) override {
		if (module && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_RIGHT) {
			Menu* menu = createMenu();
			menu->addChild(createMenuLabel(std::string(voiceName(lane)) + " lane"));
			appendLaneMenu(menu, module, lane);
			e.consume(this);
			return;
		}
		OpaqueWidget::onButton(e);
	}
};

// Where things sit, in pixels (the panel is 1035 by 380). The sequencer is on
// the left, 255 wide. Then each voice is a column 150 wide, four controls
// across: the first two columns of knobs are its sound, the third is its
// random loop, and the fourth is what bends, filters, holds and feeds it. The
// mix has the column at the right, 106 wide, two knobs across.
const float PANEL_W = 1035.f;
const float SEQ_W = 255.f;
const float STEP_X = 61.f, STEP_DX = 26.f;             // the eight step buttons of a lane
const float SEQ_SLOT[4] = {74.f, 126.f, 178.f, 230.f}; // the sequencer's jacks, under each pair of steps
const float LANE_NAME_X = 44.f;                        // lane names end here, left of their buttons
const float SEQ_TOP[3] = {165.f, 203.f, 243.f};        // RUN and SWING over the fifth and eighth steps, RATE midway
const float COLUMN_X = 14.f + SEQ_W, COLUMN_W = 150.f;
const float SLOT_DX[4] = {21.f, 57.f, 93.f, 129.f};
const float OUT_DX[3] = {39.f, 75.f, 111.f}; // a voice's three outputs, side by side on its plate
const float SHIFT_DX = 10.f;                 // SHIFT's two buttons, either side of REC's place, a row down
const float REC_X = 30.f;                    // REC, at the left of the sequencer's first row of jacks
const float NAME_Y = 42.5f;
const float KNOB_Y[5] = {70.f, 106.f, 142.f, 178.f, 214.f};
const float ROW_TRIG = 258.f, ROW_CV = 295.f, ROW_IO = 348.f;
const float FAULT_W = 60.f, FAULT_X = COLUMN_X + 4.f * COLUMN_W + FAULT_W / 2.f; // the faults: one narrow column
const float MIX_X = COLUMN_X + 4.f * COLUMN_W + FAULT_W + 53.f, ROW_LEFT = 300.f; // the mix's two outputs are one above the other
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
		nvgText(vg, REC_X + 0.75f, ROW_TRIG - 17.5f, "REC", NULL);
		nvgText(vg, REC_X + 0.75f, ROW_CV - 17.5f, "SHIFT", NULL);
		// an arrow under each of SHIFT's two buttons: earlier, later
		nvgBeginPath(vg);
		for (int side = -1; side <= 1; side += 2) {
			const float x = REC_X + side * SHIFT_DX, y = ROW_CV + 13.5f;
			nvgMoveTo(vg, x + side * 3.f, y);
			nvgLineTo(vg, x - side * 2.f, y - 2.8f);
			nvgLineTo(vg, x - side * 2.f, y + 2.8f);
			nvgClosePath(vg);
		}
		nvgFill(vg);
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
		for (int k = 0; k < NUM_VOICES; k++) {
			// A lane with a length or a division of its own says so under its name, in red.
			const int length = module ? module->seq.length[k] : NUM_STEPS, divide = module ? module->seq.divide[k] : 1;
			std::string own;
			if (length != NUM_STEPS)
				own = length == 1 ? "1" : string::f("1-%d", length);
			if (divide != 1)
				own += string::f("%s/%d", own.empty() ? "" : " ", divide);
			nvgFillColor(vg, bone);
			nvgText(vg, LANE_NAME_X, KNOB_Y[k + 1] + (own.empty() ? 0.5f : -4.f), upper(voiceName(k)).c_str(), NULL);
			if (!own.empty()) {
				nvgFillColor(vg, blood);
				nvgText(vg, LANE_NAME_X, KNOB_Y[k + 1] + 5.5f, own.c_str(), NULL);
			}
		}
		nvgFillColor(vg, bone);
		nvgText(vg, LANE_NAME_X, ROW_IO + 0.5f, "MUTE", NULL);
		// A step that sounds more than once has that many pips over its button, in
		// rows of four: bone while the step is set, dim while it is off and only keeping its number.
		for (int k = 0; module && k < NUM_VOICES; k++)
			for (int i = 0; i < NUM_STEPS; i++) {
				const int n = module->seq.hitsAt(k, i);
				if (n < 2)
					continue;
				nvgBeginPath(vg);
				for (int j = 0; j < n; j++) {
					const int inRow = j < 4 ? std::min(n, 4) : n - 4;
					const float left = STEP_X + STEP_DX * i - 0.5f * (3.5f * inRow - 1.f);
					nvgRect(vg, left + 3.5f * (j % 4), KNOB_Y[k + 1] - (j < 4 ? 15.f : 18.5f), 2.5f, 2.5f);
				}
				nvgFillColor(vg, module->seq.on[module->seq.shown()][k][i] ? bone : nvgRGB(0x4a, 0x47, 0x40));
				nvgFill(vg);
			}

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
			int target = TO_TUNE, steps = loopLength(Hearm::LOOP_REST), effect = RUSTS;
			if (module) {
				target = (int) std::round(module->params[Hearm::TARGET_PARAM + k].getValue());
				steps = loopLength((int) std::round(module->params[Hearm::LOOP_PARAM + k].getValue()));
				effect = module->effects[k];
			}
			// RUST's knob is named for what it is, in red when that is not rust; the loop's choice of it follows.
			const std::string rust = upper(effectName(effect));
			const std::string knobs[20] = {"TUNE", "DECAY", "RANDOM", "FM",
			                               upper(controlName(k, 0)), upper(controlName(k, 1)), target == TO_RUST ? rust : upper(targetName(k, target)), "CUTOFF",
			                               upper(controlName(k, 2)), "DRIVE", steps > 0 ? string::f("LOOP %d", steps) : std::string("FREE"), "CLICK",
			                               rust, "LEVEL", "SKIP", "HOLD",
			                               "PAN", "SOLO", "NEW", ""};
			for (int i = 0; i < 20; i++) {
				nvgFillColor(vg, i == 6 || i == 10 || (i == 12 && effect != RUSTS) ? blood : bone);
				nvgText(vg, x + SLOT_DX[i % 4] + 0.75f, KNOB_Y[i / 4] - 16.5f, knobs[i].c_str(), NULL);
			}

			const std::string top[4] = {"TRIG", "HIT", "ACC", "CHOKE"};
			const std::string cv[4] = {"TUNE", "DECAY", upper(controlName(k, 0)), "IN"};
			for (int i = 0; i < 4; i++) {
				nvgFillColor(vg, i == 1 ? ash : bone);
				nvgText(vg, x + SLOT_DX[i] + 0.75f, ROW_TRIG - 17.5f, top[i].c_str(), NULL);
				nvgFillColor(vg, bone);
				nvgText(vg, x + SLOT_DX[i] + 0.75f, ROW_CV - 17.5f, cv[i].c_str(), NULL);
			}
			// the voice's own three outputs, on its bone plate: its sound, its triggers and its random loop's number
			nvgFillColor(vg, ink);
			nvgText(vg, x + OUT_DX[0] + 0.75f, ROW_IO - 17.5f, "OUT", NULL);
			nvgText(vg, x + OUT_DX[1] + 0.75f, ROW_IO - 17.5f, "TRIG", NULL);
			nvgText(vg, x + OUT_DX[2] + 0.75f, ROW_IO - 17.5f, "RND", NULL);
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
			for (int i = 0; i < 13; i++) {
				const Vec at(x + SLOT_DX[i % 3], KNOB_Y[i / 3]);
				if (knobs[i] == Hearm::RUST_PARAM)
					addParam(createParamCentered<RustKnob>(at, module, knobs[i] + k));
				else
					addParam(createParamCentered<RoundSmallBlackKnob>(at, module, knobs[i] + k));
			}
			// the fourth column: FM, CUTOFF, CLICK, HOLD, and under them CHOKE and IN
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(x + SLOT_DX[3], KNOB_Y[0]), module, Hearm::FM_PARAM + k));
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(x + SLOT_DX[3], KNOB_Y[1]), module, Hearm::CUTOFF_PARAM + k));
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(x + SLOT_DX[3], KNOB_Y[2]), module, Hearm::CLICK_PARAM + k));
			addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TABoneLight<>>>>(
				Vec(x + SLOT_DX[3], KNOB_Y[3]), module, Hearm::HOLD_PARAM + k, Hearm::HOLD_LIGHT + k));
			addInput(createInputCentered<PJ301MPort>(Vec(x + SLOT_DX[3], ROW_TRIG), module, Hearm::CHOKE_INPUT + k));
			addInput(createInputCentered<InPort>(Vec(x + SLOT_DX[3], ROW_CV), module, Hearm::IN_INPUT + k));
			addOutput(createOutputCentered<PJ301MPort>(Vec(x + OUT_DX[2], ROW_IO), module, Hearm::RND_OUTPUT + k));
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
				addParam(createLightParamCentered<StepButton>(
					Vec(STEP_X + STEP_DX * i, KNOB_Y[k + 1]), module, Hearm::STEP_PARAM + NUM_STEPS * k + i,
					Hearm::STEP_LIGHT + 2 * (NUM_STEPS * k + i)));
			addInput(createInputCentered<PJ301MPort>(Vec(SEQ_SLOT[k], ROW_IO), module, Hearm::MUTE_INPUT + k));
			LaneName* name = new LaneName;
			name->module = module;
			name->lane = k;
			name->box.pos = Vec(12.f, KNOB_Y[k + 1] - 11.f);
			name->box.size = Vec(LANE_NAME_X - 10.f, 22.f);
			addChild(name);
		}
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TABloodLight<>>>>(
			Vec(REC_X, ROW_TRIG), module, Hearm::REC_PARAM, Hearm::REC_LIGHT));
		addParam(createParamCentered<TL1105>(Vec(REC_X - SHIFT_DX, ROW_CV), module, Hearm::SHIFT_BACK_PARAM));
		addParam(createParamCentered<TL1105>(Vec(REC_X + SHIFT_DX, ROW_CV), module, Hearm::SHIFT_ON_PARAM));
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
			[=](size_t i) { copyPattern(m, m->seq.shown(), (int) i); }));
		// These three reach the lanes of the expanders in the row too.
		menu->addChild(createMenuItem("Clear this pattern", "", [=]() { clearPattern(m, m->seq.shown()); }));
		menu->addChild(createMenuItem("Shift this pattern a step earlier", "", [=]() { m->shiftAsk--; }));
		menu->addChild(createMenuItem("Shift this pattern a step later", "", [=]() { m->shiftAsk++; }));
		menu->addChild(createMenuItem("Take the ratchets off this pattern", "", [=]() { plainPattern(m, m->seq.shown()); }));
		// Each voice's own choices, which are also on its lane's name, its RUST knob and its IN jack.
		menu->addChild(new MenuSeparator);
		for (int k = 0; k < NUM_VOICES; k++)
			menu->addChild(createSubmenuItem(voiceName(k), "", [=](Menu* sub) {
				sub->addChild(createMenuLabel("Its lane in the sequencer"));
				appendLaneMenu(sub, m, k);
				sub->addChild(new MenuSeparator);
				sub->addChild(createMenuLabel("Its RUST knob"));
				appendEffectMenu(sub, m, k);
				sub->addChild(new MenuSeparator);
				appendInMenu(sub, m, k, "With a cable at IN, its own sound is");
			}));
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
		auto near = [](float a, float b, float tol) { return std::fabs(a - b) <= tol; };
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

		// ---- HOLD, CHOKE, IN, FM, CUTOFF and CLICK, RUST's alternatives, RND, REC and the lanes
		// The mean size of one output over a stretch.
		auto mean = [&](int out, int samples) {
			double sum = 0.0;
			for (int i = 0; i < samples; i++) {
				m->process(args);
				args.frame++;
				float v = m->outputs[out].getVoltage();
				finite = finite && std::isfinite(v);
				sum += std::fabs(v);
			}
			return (float) (sum / samples);
		};
		auto plug = [&](int input, float volts) {
			m->inputs[input].channels = 1;
			m->inputs[input].setVoltage(volts);
		};
		auto unplug = [&](int input) {
			m->inputs[input].setVoltage(0.f);
			m->inputs[input].channels = 0;
		};
		bool rests = true;
		for (int k = 0; k < NUM_VOICES; k++)
			rests = rests && m->params[Hearm::FM_PARAM + k].getValue() == 0.f && m->params[Hearm::CUTOFF_PARAM + k].getValue() == 1.f
				&& m->params[Hearm::CLICK_PARAM + k].getValue() == 0.f && m->params[Hearm::HOLD_PARAM + k].getValue() == 0.f
				&& m->effects[k] == RUSTS && !m->alone[k] && m->seq.length[k] == NUM_STEPS && m->seq.divide[k] == 1;
		check(rests && m->params[Hearm::REC_PARAM].getValue() == 0.f, "the new controls all rest where they do nothing");

		// HOLD: the kick sounds for as long as its trigger is high.
		silence();
		plug(Hearm::TRIG_INPUT + KICK, 0.f);
		run(8);
		m->inputs[Hearm::TRIG_INPUT + KICK].setVoltage(10.f);
		run(96000);
		run(4800);
		check(peak[KICK] == 0.f, "HOLD off: a trigger held high for two seconds holds nothing");
		m->inputs[Hearm::TRIG_INPUT + KICK].setVoltage(0.f);
		m->params[Hearm::HOLD_PARAM + KICK].setValue(1.f);
		run(8);
		m->inputs[Hearm::TRIG_INPUT + KICK].setVoltage(10.f);
		int pulses = 0;
		bool wasUp = false;
		for (int i = 0; i < 96000; i++) {
			m->process(args);
			args.frame++;
			bool isUp = m->outputs[Hearm::TRIG_OUTPUT + KICK].getVoltage() > 5.f;
			pulses += isUp && !wasUp;
			wasUp = isUp;
		}
		run(4800);
		check(peak[KICK] > 1.5f, string::f("HOLD on: the kick is still sounding two seconds into a held trigger (%.2f V)", peak[KICK]));
		check(pulses == 1, string::f("and its TRIG output sent one pulse, at the start (%d)", pulses));
		m->inputs[Hearm::TRIG_INPUT + KICK].setVoltage(0.f);
		run(144000);
		run(480);
		check(peak[KICK] == 0.f, "let go, it dies away");
		// the HIT button holds too
		unplug(Hearm::TRIG_INPUT + KICK);
		m->params[Hearm::HIT_PARAM + KICK].setValue(1.f);
		run(48000);
		run(4800);
		check(peak[KICK] > 1.5f, "HOLD on: the HIT button held down holds it too");
		m->params[Hearm::HIT_PARAM + KICK].setValue(0.f);
		run(144000);
		run(480);
		check(peak[KICK] == 0.f, "and lets it go");
		// the sequencer's steps are not held
		silence();
		stepButton(KICK, 0);
		pulseInto(Hearm::CLOCK_INPUT, 144000);
		run(480);
		check(m->seq.step == 0 && peak[KICK] == 0.f, "HOLD on: a step of the sequencer is a plain hit");
		unplug(Hearm::CLOCK_INPUT);
		m->params[Hearm::HOLD_PARAM + KICK].setValue(0.f);

		// CHOKE: a trigger shuts a ringing hat within 5 ms; one that comes with the hit leaves it.
		silence();
		m->params[Hearm::DECAY_PARAM + HAT].setValue(1.f);
		pulse(HAT, 2400);
		run(480);
		const float ringing = peak[HAT];
		plug(Hearm::CHOKE_INPUT + HAT, 0.f);
		run(8);
		m->inputs[Hearm::CHOKE_INPUT + HAT].setVoltage(10.f);
		run(241);
		run(480);
		check(ringing > 0.5f && peak[HAT] == 0.f, string::f("CHOKE: a ringing hat (%.2f V) is silent 5 ms after a trigger at CHOKE", ringing));
		check(peak[Hearm::TRIG_OUTPUT + HAT] == 0.f, "and the choke hit nothing");
		m->inputs[Hearm::CHOKE_INPUT + HAT].setVoltage(0.f);
		m->inputs[Hearm::TRIG_INPUT + HAT].setVoltage(0.f);
		run(64);
		m->inputs[Hearm::CHOKE_INPUT + HAT].setVoltage(10.f);
		m->inputs[Hearm::TRIG_INPUT + HAT].setVoltage(10.f);
		run(480);
		run(480);
		check(peak[HAT] > 0.5f, string::f("CHOKE: a hit that arrives with the choke still plays (%.2f V 10 ms on)", peak[HAT]));
		unplug(Hearm::CHOKE_INPUT + HAT);
		unplug(Hearm::TRIG_INPUT + HAT);
		m->paramQuantities[Hearm::DECAY_PARAM + HAT]->reset();

		// IN: a steady 5 V through the kick, its own sound left out, is a burst the shape of the hit.
		silence();
		plug(Hearm::IN_INPUT + KICK, 5.f);
		m->alone[KICK] = true;
		run(4800);
		check(peak[KICK] == 0.f && m->alone[KICK], "IN: a sound patched in is not heard until the voice is hit");
		m->params[Hearm::DRIVE_PARAM + KICK].setValue(0.f);
		pulse(KICK, 4800);
		const float through = peak[KICK];
		check(near(through, levelVolts(m->params[Hearm::LEVEL_PARAM + KICK].getValue()), 0.05f * through),
		      string::f("IN: hit, 5 V comes through as loud as the voice's own sound (%.2f V)", through));
		silence();
		m->alone[KICK] = true;
		m->inputs[Hearm::IN_INPUT + KICK].setVoltage(0.f);
		pulse(KICK, 4800);
		check(peak[KICK] == 0.f, "IN: with its own sound left out and silence patched in, the kick is silent");
		silence();
		pulse(KICK, 4800);
		check(peak[KICK] > 1.5f, "IN: with its own sound kept, it is there");
		m->alone[KICK] = true;
		unplug(Hearm::IN_INPUT + KICK);
		silence(); // onReset keeps its own sound again
		check(!m->alone[KICK], "initialising brings the voice's own sound back");
		m->alone[KICK] = true;
		pulse(KICK, 4800);
		check(peak[KICK] > 1.5f, "IN: with no cable there, the voice's own sound is heard whatever the menu says");
		m->alone[KICK] = false;
		m->paramQuantities[Hearm::DRIVE_PARAM + KICK]->reset();

		// FM: the kick is bent by the metal, whether or not the metal is heard. Both play the same every
		// time, so the kick's sound can be set beside itself sample by sample.
		auto kickWithMetal = [&](bool metal, float fm, float metalLevel) {
			silence();
			m->params[Hearm::FM_PARAM + KICK].setValue(fm);
			m->params[Hearm::LEVEL_PARAM + METAL].setValue(metalLevel);
			plug(Hearm::TRIG_INPUT + KICK, 0.f);
			plug(Hearm::TRIG_INPUT + METAL, 0.f);
			run(8);
			m->inputs[Hearm::TRIG_INPUT + KICK].setVoltage(10.f);
			if (metal)
				m->inputs[Hearm::TRIG_INPUT + METAL].setVoltage(10.f);
			std::vector<float> got(4800);
			for (float& v : got) {
				m->process(args);
				args.frame++;
				v = m->outputs[KICK].getVoltage();
				finite = finite && std::isfinite(v);
			}
			unplug(Hearm::TRIG_INPUT + KICK);
			unplug(Hearm::TRIG_INPUT + METAL);
			return got;
		};
		// how far apart two takes are, as a share of the first
		auto apart = [](const std::vector<float>& a, const std::vector<float>& b) {
			double diff = 0.0, all = 0.0;
			for (size_t i = 0; i < a.size(); i++) {
				diff += (double) (a[i] - b[i]) * (a[i] - b[i]);
				all += (double) a[i] * a[i];
			}
			return (float) std::sqrt(diff / all);
		};
		const std::vector<float> straight = kickWithMetal(false, 0.f, 0.8f);
		check(kickWithMetal(true, 0.f, 0.8f) == straight, "FM at nothing: the metal sounding beside it does not touch the kick");
		check(kickWithMetal(false, 1.f, 0.8f) == straight, "FM full: a silent metal bends nothing");
		const std::vector<float> bentKick = kickWithMetal(true, 1.f, 0.8f);
		check(apart(straight, bentKick) > 0.05f, string::f("FM full: the metal sounding bends the kick (%.0f%% of its sound is changed)", 100.f * apart(straight, bentKick)));
		check(kickWithMetal(true, 1.f, 0.f) == bentKick, "and bends it the same with the metal's LEVEL at nothing");
		m->paramQuantities[Hearm::FM_PARAM + KICK]->reset();
		m->paramQuantities[Hearm::LEVEL_PARAM + METAL]->reset();

		// CUTOFF and CLICK on the hat.
		auto hatWith = [&](float cutoff, float click, int samples) {
			silence();
			m->params[Hearm::CUTOFF_PARAM + HAT].setValue(cutoff);
			m->params[Hearm::CLICK_PARAM + HAT].setValue(click);
			plug(Hearm::TRIG_INPUT + HAT, 0.f);
			run(8);
			m->inputs[Hearm::TRIG_INPUT + HAT].setVoltage(10.f);
			float got = mean(HAT, samples);
			unplug(Hearm::TRIG_INPUT + HAT);
			return got;
		};
		const float openHat = hatWith(1.f, 0.f, 480), darkHat = hatWith(0.2f, 0.f, 480), clickedHat = hatWith(0.2f, 1.f, 480);
		check(darkHat < 0.3f * openHat, string::f("CUTOFF low darkens the hat (%.3f V against %.3f)", darkHat, openHat));
		check(clickedHat > 3.f * darkHat, string::f("CLICK opens it again for the hit (%.3f V)", clickedHat));
		check(std::fabs(hatWith(1.f, 1.f, 480) - openHat) < 0.25f * openHat, "CLICK alone, with CUTOFF at the top, changes nothing but the noise's own chance");
		m->paramQuantities[Hearm::CUTOFF_PARAM + HAT]->reset();
		m->paramQuantities[Hearm::CLICK_PARAM + HAT]->reset();

		// RUST's knob as each of the other three, on the kick, which plays the same every time.
		auto kickAs = [&](int effect, float amount) {
			silence();
			m->setEffect(KICK, effect);
			m->params[Hearm::RUST_PARAM + KICK].setValue(amount);
			plug(Hearm::TRIG_INPUT + KICK, 0.f);
			run(8);
			m->inputs[Hearm::TRIG_INPUT + KICK].setVoltage(10.f);
			float got = mean(KICK, 9600);
			unplug(Hearm::TRIG_INPUT + KICK);
			return got;
		};
		const float cleanKick = kickAs(RUSTS, 0.f);
		float as[NUM_EFFECTS];
		bool heardAll = true, quietAll = true, named = true;
		for (int e = 0; e < NUM_EFFECTS; e++) {
			quietAll = quietAll && kickAs(e, 0.f) == cleanKick;
			as[e] = kickAs(e, 1.f);
			// (AGE leans the sound on a tape's ceiling, which brings its quiet parts up)
			heardAll = heardAll && as[e] != cleanKick && as[e] > 0.3f * cleanKick && as[e] < (e == AGE ? 2.2f : 1.5f) * cleanKick;
			named = named && m->paramQuantities[Hearm::RUST_PARAM + KICK]->name == std::string("Kick ") + string::lowercase(effectName(e));
			SwitchQuantity* target = dynamic_cast<SwitchQuantity*>(m->paramQuantities[Hearm::TARGET_PARAM + KICK]);
			named = named && target && target->labels[TO_RUST] == effectName(e);
		}
		check(quietAll, "RUST's knob as rust, chorus, flange, phase or age: at nothing each leaves the kick alone");
		check(heardAll && as[CHORUS] != as[FLANGE] && as[FLANGE] != as[PHASE] && as[PHASE] != as[AGE],
		      string::f("and at full each is heard, differently (%.3f clean; %.3f, %.3f, %.3f, %.3f, %.3f)", cleanKick, as[RUSTS], as[CHORUS], as[FLANGE], as[PHASE], as[AGE]));
		check(named, "the knob, and the random loop's choice of it, take the effect's name");
		m->paramQuantities[Hearm::RUST_PARAM + KICK]->reset();

		// RND: the loop's number for the last hit that sounded, with RANDOM at nothing.
		silence();
		m->params[Hearm::LOOP_PARAM + METAL].setValue(1.f); // two steps
		float drawn[4];
		bool follows = true;
		for (int i = 0; i < 4; i++) {
			pulse(METAL, 480);
			drawn[i] = m->outputs[Hearm::RND_OUTPUT + METAL].getVoltage();
			follows = follows && drawn[i] == 5.f * m->loops[METAL].held && std::fabs(drawn[i]) <= 5.f;
		}
		check(follows && drawn[0] == drawn[2] && drawn[1] == drawn[3] && drawn[0] != drawn[1] && m->params[Hearm::RANDOM_PARAM + METAL].getValue() == 0.f,
		      string::f("RND: a loop of two steps gives two voltages in turn (%.2f V, %.2f V)", drawn[0], drawn[1]));
		unplug(Hearm::TRIG_INPUT + METAL);
		m->paramQuantities[Hearm::LOOP_PARAM + METAL]->reset();

		// REC: a hit played by hand is put on the nearest step.
		silence();
		for (int i = 0; i < 3; i++)
			tick(); // the clock's time is known from the second on; step 2 has just played, and the next is nearly due
		press(Hearm::HIT_PARAM + SNARE);
		check(m->seq.isEmpty(0), "REC off: a hit played by hand is not kept");
		m->params[Hearm::REC_PARAM].setValue(1.f);
		press(Hearm::HIT_PARAM + SNARE);
		check(m->seq.on[0][SNARE][3] && !m->seq.on[0][SNARE][2], "REC on: a hit late in a step is put on the next");
		tick();
		check(m->seq.step == 3 && peak[SNARE] == 0.f, "which does not play it a second time");
		hush();
		pulseInto(Hearm::CLOCK_INPUT, 200); // step 4, a moment ago
		plug(Hearm::TRIG_INPUT + KICK, 0.f);
		run(4);
		m->inputs[Hearm::TRIG_INPUT + KICK].setVoltage(10.f);
		run(48);
		check(m->seq.on[0][KICK][4] && peak[KICK] > 1.f, "REC on: a hit at the TRIG jack just after a step is put on that step, and heard");
		unplug(Hearm::TRIG_INPUT + KICK);
		run(2200);
		for (int i = 0; i < 6; i++)
			tick(); // 5, 6, 7, 0, 1, 2
		tick();
		check(m->seq.step == 3 && peak[SNARE] > 1.5f, "and the recorded step plays the next time round");
		// stopped, nothing is taken down
		m->params[Hearm::RUN_PARAM].setValue(0.f);
		run(8);
		press(Hearm::HIT_PARAM + METAL);
		bool none = true;
		for (int i = 0; i < NUM_STEPS; i++)
			none = none && !m->seq.on[0][METAL][i];
		check(none, "REC on but stopped: nothing is taken down");
		m->params[Hearm::RUN_PARAM].setValue(1.f);
		m->params[Hearm::REC_PARAM].setValue(0.f);
		unplug(Hearm::CLOCK_INPUT);

		// A lane with a length of its own lights its own step.
		silence();
		m->seq.setLength(KICK, 3);
		m->seq.setDivide(HAT, 2);
		stepButton(KICK, 0);
		for (int i = 0; i < 4; i++)
			tick();
		check(m->seq.step == 3 && m->seq.laneStep[KICK] == 0 && m->seq.laneStep[HAT] == 1 && peak[KICK] > 1.5f,
		      "a kick lane of three steps is back at its first on the fourth clock, and plays it");
		check(m->lights[Hearm::STEP_LIGHT + 2 * (NUM_STEPS * KICK + 0) + 1].getBrightness() > 0.5f
		      && m->lights[Hearm::STEP_LIGHT + 2 * (NUM_STEPS * KICK + 3) + 1].getBrightness() == 0.f
		      && m->lights[Hearm::STEP_LIGHT + 2 * (NUM_STEPS * SNARE + 3) + 1].getBrightness() > 0.f
		      && m->lights[Hearm::STEP_LIGHT + 2 * (NUM_STEPS * HAT + 1) + 1].getBrightness() > 0.f,
		      "each lane's red light is on its own step");
		unplug(Hearm::CLOCK_INPUT);

		// Saved and loaded: the choices come back. A patch from before they existed is left at rest.
		m->setEffect(METAL, PHASE);
		m->alone[SNARE] = true;
		json_t* keptPatch = m->dataToJson();
		silence();
		check(m->effects[METAL] == RUSTS && !m->alone[SNARE] && m->seq.length[KICK] == NUM_STEPS && m->seq.divide[HAT] == 1, "initialising puts them all back");
		m->dataFromJson(keptPatch);
		check(m->effects[METAL] == PHASE && m->alone[SNARE] && m->seq.length[KICK] == 3 && m->seq.divide[HAT] == 2 && m->seq.on[0][KICK][0]
		      && m->paramQuantities[Hearm::RUST_PARAM + METAL]->name == "Metal phase", "saved and loaded, they come back");
		json_object_del(keptPatch, "effects");
		json_object_del(keptPatch, "inAlone");
		json_object_del(keptPatch, "laneLengths");
		json_object_del(keptPatch, "laneDivisions");
		m->dataFromJson(keptPatch);
		check(m->effects[METAL] == RUSTS && !m->alone[SNARE] && m->seq.length[KICK] == NUM_STEPS && m->seq.divide[HAT] == 1 && m->seq.on[0][KICK][0]
		      && m->paramQuantities[Hearm::RUST_PARAM + METAL]->name == "Metal rust", "a patch saved before they existed opens with none of them set, its steps as they were");
		json_decref(keptPatch);
		silence();

		// Everything new at once, on every voice, with noise at every IN.
		for (int k = 0; k < NUM_VOICES; k++) {
			m->params[Hearm::FM_PARAM + k].setValue(1.f);
			m->params[Hearm::CUTOFF_PARAM + k].setValue(0.4f);
			m->params[Hearm::CLICK_PARAM + k].setValue(1.f);
			m->params[Hearm::HOLD_PARAM + k].setValue(1.f);
			m->params[Hearm::RUST_PARAM + k].setValue(1.f);
			m->setEffect(k, 1 + k % 3);
			plug(Hearm::IN_INPUT + k, 0.f);
			plug(Hearm::TRIG_INPUT + k, 0.f);
		}
		run(8);
		float most = 0.f;
		for (int i = 0; i < 48000; i++) {
			for (int k = 0; k < NUM_VOICES; k++) {
				m->inputs[Hearm::TRIG_INPUT + k].setVoltage(i < 36000 ? 10.f : 0.f);
				m->inputs[Hearm::IN_INPUT + k].setVoltage(10.f * random::uniform() - 5.f);
			}
			m->process(args);
			args.frame++;
			for (int o = 0; o < OUTS; o++) {
				float v = m->outputs[o].getVoltage();
				finite = finite && std::isfinite(v);
				most = std::max(most, std::fabs(v));
			}
		}
		check(finite && most <= 12.f, string::f("everything new at once, held, with noise at every IN: finite and within bounds (%.2f V)", most));
		for (int k = 0; k < NUM_VOICES; k++) {
			m->paramQuantities[Hearm::FM_PARAM + k]->reset();
			m->paramQuantities[Hearm::CUTOFF_PARAM + k]->reset();
			m->paramQuantities[Hearm::CLICK_PARAM + k]->reset();
			m->paramQuantities[Hearm::HOLD_PARAM + k]->reset();
			m->paramQuantities[Hearm::RUST_PARAM + k]->reset();
			unplug(Hearm::IN_INPUT + k);
			unplug(Hearm::TRIG_INPUT + k);
		}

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
		// ---- ratchets. A clock of 6000 samples; the kick's triggers are counted at its TRIG output.
		silence();
		{
			m->params[Hearm::RUN_PARAM].setValue(1.f);
			m->inputs[Hearm::CLOCK_INPUT].channels = 1;
			m->outputs[Hearm::TRIG_OUTPUT + KICK].channels = 1;
			std::vector<int> at;
			int sample = 0;
			bool was = false;
			// `clocks` clocks from where it stands, noting where each of the kick's triggers begins.
			auto play = [&](int clocks) {
				for (int n = 0; n < clocks * 6000; n++, sample++) {
					m->inputs[Hearm::CLOCK_INPUT].setVoltage(n % 6000 < 48 ? 10.f : 0.f);
					m->process(args);
					args.frame++;
					bool high = m->outputs[Hearm::TRIG_OUTPUT + KICK].getVoltage() > 5.f;
					if (high && !was)
						at.push_back(sample);
					was = high;
				}
			};
			m->seq.setHits(KICK, 2, 4);
			check(m->seq.on[0][KICK][2], "ratchet: choosing a number for a step sets it");
			play(8);
			bool even = at.size() == 4;
			for (size_t i = 0; even && i < 4; i++)
				even = std::abs(at[i] - (2 * 6000 + (int) i * 1500)) <= 3;
			check(even, string::f("ratchet: a step set to four sounds four times, evenly through its step (%d triggers)", (int) at.size()));
			// muted part way through
			at.clear();
			sample = 0;
			play(2);
			m->inputs[Hearm::MUTE_INPUT + KICK].channels = 1;
			for (int n = 0; n < 6000; n++, sample++) {
				m->inputs[Hearm::CLOCK_INPUT].setVoltage(n < 48 ? 10.f : 0.f);
				m->inputs[Hearm::MUTE_INPUT + KICK].setVoltage(n >= 2000 ? 10.f : 0.f);
				m->process(args);
				args.frame++;
				bool high = m->outputs[Hearm::TRIG_OUTPUT + KICK].getVoltage() > 5.f;
				if (high && !was)
					at.push_back(sample);
				was = high;
			}
			check(at.size() == 2, string::f("ratchet: a mute part way through a step leaves the rest out (%d triggers)", (int) at.size()));
			m->inputs[Hearm::MUTE_INPUT + KICK].setVoltage(0.f);
			m->inputs[Hearm::MUTE_INPUT + KICK].channels = 0;
			play(5);
			// stopped part way through
			at.clear();
			sample = 0;
			play(2);
			for (int n = 0; n < 6000; n++, sample++) {
				m->inputs[Hearm::CLOCK_INPUT].setVoltage(n < 48 ? 10.f : 0.f);
				if (n == 2000)
					m->params[Hearm::RUN_PARAM].setValue(0.f);
				m->process(args);
				args.frame++;
				bool high = m->outputs[Hearm::TRIG_OUTPUT + KICK].getVoltage() > 5.f;
				if (high && !was)
					at.push_back(sample);
				was = high;
			}
			check(at.size() == 2, string::f("ratchet: stopping the sequencer part way through leaves the rest out (%d triggers)", (int) at.size()));
			m->params[Hearm::RUN_PARAM].setValue(1.f);
			// saved and brought back
			m->seq.setHits(HAT, 7, 8);
			m->seq.setHits(SNARE, 0, 3);
			m->seq.toggle(SNARE, 0);
			json_t* saved = m->dataToJson();
			m->onReset();
			check(m->seq.hits[0][HAT][7] == 1, "ratchet: a reset module's steps sound once");
			m->dataFromJson(saved);
			json_decref(saved);
			check(m->seq.hits[0][KICK][2] == 4 && m->seq.hits[0][HAT][7] == 8 && m->seq.hits[0][SNARE][0] == 3 && !m->seq.on[0][SNARE][0] && m->seq.on[0][HAT][7],
			      "ratchet: the numbers are saved with the patch, a step that is off keeping its own");
			m->inputs[Hearm::CLOCK_INPUT].setVoltage(0.f);
			m->inputs[Hearm::CLOCK_INPUT].channels = 0;
			m->outputs[Hearm::TRIG_OUTPUT + KICK].channels = 0;
		}
		// SHIFT: the pattern on show a step earlier or later, round the end.
		{
			silence();
			auto only = [&](int p, int k, int i) {
				bool ok = true;
				for (int j = 0; j < NUM_STEPS; j++)
					ok = ok && m->seq.on[p][k][j] == (j == i);
				return ok;
			};
			stepButton(KICK, 0);
			stepButton(HAT, 7);
			m->seq.setHits(HAT, 7, 3);
			press(Hearm::SHIFT_ON_PARAM);
			check(only(0, KICK, 1) && only(0, HAT, 0) && m->seq.hits[0][HAT][0] == 3 && m->seq.hits[0][HAT][7] == 1,
			      "shift: the right-hand button moves the pattern a step later, the last step round to the first with its ratchet");
			press(Hearm::SHIFT_BACK_PARAM);
			press(Hearm::SHIFT_BACK_PARAM);
			check(only(0, KICK, 7) && only(0, HAT, 6), "shift: the left-hand button moves it earlier, the first step round to the last");
			m->shiftAsk++;
			run(4);
			check(only(0, KICK, 0) && only(0, HAT, 7), "shift: the menu's entry does as the button does");
			m->params[Hearm::SHIFT_ON_PARAM].setValue(1.f);
			run(4800);
			m->params[Hearm::SHIFT_ON_PARAM].setValue(0.f);
			run(4);
			check(only(0, KICK, 1), "shift: a button held down is one step and no more");
			press(Hearm::PATTERN_PARAM + 1);
			stepButton(SNARE, 2);
			press(Hearm::SHIFT_ON_PARAM);
			check(only(1, SNARE, 3) && only(0, KICK, 1) && only(0, HAT, 0), "shift: only the pattern on show moves");
			m->seq.setLength(SNARE, 4);
			press(Hearm::SHIFT_ON_PARAM);
			check(only(1, SNARE, 0), "shift: a lane four steps long goes round its four");
			m->seq.setLength(SNARE, NUM_STEPS);
			press(Hearm::PATTERN_PARAM + 0);
		}
		silence();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelHearm = createModel<Hearm, HearmWidget>("Hearm");

// ---------------------------------------------------------------- the expander's widget

namespace {

// Where things sit on the expander, in pixels (the panel is 105 by 380). The voice's name is on a
// screen at the top with HIT and SOLO beside it; the lane runs down the left, the first step at the
// top; the eight knobs are beside it in two columns set against each other, so that each has its
// name above it; then the six inputs, and the two outputs on their plate with PAN beside them.
const float XS_SCREEN_X = 8.f, XS_SCREEN_Y = 40.f, XS_SCREEN_W = 54.f, XS_SCREEN_H = 14.f;
const float XS_HIT_X = 75.f, XS_SOLO_X = 94.f, XS_TOP_Y = 52.f;
const float XS_STEP_X = 17.f, XS_STEP_Y = 72.f, XS_STEP_DY = 24.5f;
const float XS_KNOB_X[2] = {52.f, 84.f}, XS_KNOB_Y = 80.f, XS_KNOB_DY = 23.5f; // the knobs in order go left, right, left, right, each a step lower
const float XS_COL[3] = {19.f, 52.f, 85.f};
const float XS_ROW[3] = {281.f, 316.f, 352.f};
const float XS_LINK_X = 96.f, XS_LINK_Y = 17.5f;

Vec xsKnob(int i) { return Vec(XS_KNOB_X[i % 2], XS_KNOB_Y + XS_KNOB_DY * i); }

void appendXsLaneMenu(Menu* menu, HearmExpander* m) {
	std::vector<std::string> lengths, divisions = {"Every step", "Every second step", "Every third step", "Every fourth step"};
	for (int i = 1; i <= NUM_STEPS; i++)
		lengths.push_back(i == 1 ? "1 step" : (i == NUM_STEPS ? string::f("%d steps (all)", i) : string::f("%d steps", i)));
	menu->addChild(createIndexSubmenuItem("Length", lengths,
		[=]() { return (size_t) (m->lane.length - 1); },
		[=](size_t i) { m->lane.setLength((int) i + 1); }));
	menu->addChild(createIndexSubmenuItem("Takes", divisions,
		[=]() { return (size_t) (m->lane.divide - 1); },
		[=](size_t i) { m->lane.setDivide((int) i + 1); }));
}

void appendXsVoices(Menu* menu, HearmExpander* m) {
	for (int k = 0; k < NUM_EXTRAS; k++)
		menu->addChild(createCheckMenuItem(extraName(k), "", [=]() { return m->kind == k; }, [=]() { m->setVoice(k); }));
}

void appendXsEffectMenu(Menu* menu, HearmExpander* m) {
	std::vector<std::string> names;
	for (int e = 0; e < NUM_EFFECTS; e++)
		names.push_back(effectName(e));
	menu->addChild(createIndexSubmenuItem("This knob is", names,
		[=]() { return (size_t) m->effect; },
		[=](size_t i) { m->setEffect((int) i, true); }));
}

void appendXsSampleMenu(Menu* menu, HearmExpander* m) {
	if (m->held)
		menu->addChild(createMenuLabel(string::f("%s, %.2f s", m->name.c_str(), m->held->seconds())));
	else if (m->missing)
		menu->addChild(createMenuLabel("Missing: " + m->path));
	if (!m->problem.empty())
		menu->addChild(createMenuLabel("Not read: " + m->problem));
	menu->addChild(createMenuItem("Load a sample...", "", [=]() {
		osdialog_filters* filters = osdialog_filters_parse("WAV or AIFF:wav,WAV,aif,AIF,aiff,AIFF,aifc,AIFC");
		std::string dir = m->path.empty() ? "" : system::getDirectory(m->path);
		char* chosen = osdialog_file(OSDIALOG_OPEN, dir.empty() ? NULL : dir.c_str(), NULL, filters);
		osdialog_filters_free(filters);
		if (chosen) {
			m->load(chosen);
			std::free(chosen);
		}
	}));
	menu->addChild(createMenuItem("Take the sample out", "", [=]() { m->unload(); }, !m->held && !m->missing));
}

// The voice's name, on its screen. A click is the next voice; right-click lists them.
struct VoiceScreen : OpaqueWidget {
	HearmExpander* module = NULL;
	void onButton(const ButtonEvent& e) override {
		if (module && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
			module->setVoice((module->kind + 1) % NUM_EXTRAS);
			e.consume(this);
			return;
		}
		if (module && e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_RIGHT) {
			Menu* menu = createMenu();
			menu->addChild(createMenuLabel("Voice"));
			appendXsVoices(menu, module);
			if (module->kind == SAMPLE) {
				menu->addChild(new MenuSeparator);
				appendXsSampleMenu(menu, module);
			}
			e.consume(this);
			return;
		}
		OpaqueWidget::onButton(e);
	}
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 1.f, 1.f, box.size.x - 2.f, box.size.y - 2.f, 2.f);
		nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, 0.f, 0.f, box.size.y, nvgRGBA(0, 0, 0, 0), nvgRGBA(0xe0, 0x1c, 0x26, 0x16)));
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f, 2.5f);
		nvgStrokeColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
	}
	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer == 1) {
			NVGcontext* vg = args.vg;
			std::shared_ptr<window::Font> mono = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
			if (mono && mono->handle >= 0) {
				if (module)
					module->collect();
				const int kind = module ? module->kind : STRUCK;
				std::string name = extraName(kind);
				for (char& c : name)
					c = (char) std::toupper((unsigned char) c);
				// A lane with a length or a division of its own says so beside the name.
				const int length = module ? module->lane.length : NUM_STEPS, divide = module ? module->lane.divide : 1;
				std::string own;
				if (length != NUM_STEPS)
					own = length == 1 ? "1" : string::f("1-%d", length);
				if (divide != 1)
					own += string::f("/%d", divide);
				// SAMPLE with nothing to play is a ghost of itself.
				const bool empty = module && kind == SAMPLE && !module->held;
				const NVGcolor lit = empty ? nvgRGB(0x7a, 0x1a, 0x1e) : nvgRGB(0xe0, 0x1c, 0x26);
				nvgSave(vg);
				nvgFontFaceId(vg, mono->handle);
				for (int pass = 0; pass < 2; pass++) {
					nvgFontBlur(vg, pass == 0 ? 2.f : 0.f);
					nvgFillColor(vg, pass == 0 ? nvgRGBA(0xe0, 0x1c, 0x26, empty ? 0x30 : 0x80) : lit);
					nvgFontSize(vg, 10.f);
					nvgTextLetterSpacing(vg, 0.6f);
					nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
					nvgText(vg, 4.f, box.size.y / 2.f + 0.5f, name.c_str(), NULL);
					if (!own.empty()) {
						nvgFontSize(vg, 6.5f);
						nvgTextLetterSpacing(vg, 0.f);
						nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
						nvgText(vg, box.size.x - 2.5f, box.size.y / 2.f + 0.5f, own.c_str(), NULL);
					}
				}
				nvgRestore(vg);
			}
		}
		Widget::drawLayer(args, layer);
	}
};

// A step of the expander's lane. Right-clicking it offers a ratchet.
struct XsStepButton : VCVLightBezel<TAStepLight<>> {
	void appendContextMenu(Menu* menu) override {
		HearmExpander* m = dynamic_cast<HearmExpander*>(module);
		if (!m)
			return;
		const int i = paramId - HearmExpander::STEP_PARAM;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Ratchet: the step sounds"));
		for (int n = 1; n <= Sequencer::MOST_HITS; n++)
			menu->addChild(createCheckMenuItem(n == 1 ? "Once" : (n == 2 ? "Twice" : string::f("%d times", n)), "",
				[=]() { return m->lane.hitsAt(m->shown, i) == n; },
				[=]() { m->lane.setHits(m->shown, i, n); }));
	}
};

struct XsRustKnob : RoundSmallBlackKnob {
	void appendContextMenu(Menu* menu) override {
		HearmExpander* m = dynamic_cast<HearmExpander*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		appendXsEffectMenu(menu, m);
	}
};

struct HearmExpanderLabels : TransparentWidget {
	HearmExpander* module = NULL;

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

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 13.f);
		nvgTextLetterSpacing(vg, 6.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		nvgText(vg, 10.f, 20.f, "HEARM", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, 10.5f, 30.f, "DRUM VOICE", NULL);

		const int kind = module ? module->kind : STRUCK, effect = module ? module->effect : RUSTS;
		const int mod = module ? module->modTarget : (int) HearmExpander::A_PARAM;
		const std::string knobs[8] = {"TUNE", "DECAY", upper(extraControl(kind, 0)), upper(extraControl(kind, 1)), upper(extraControl(kind, 2)),
		                              "DRIVE", upper(effectName(effect)), "LEVEL"};
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		// RUST's knob is named for what it is, in red when that is not rust.
		for (int i = 0; i < 8; i++) {
			nvgFillColor(vg, i == 6 && effect != RUSTS ? blood : bone);
			nvgText(vg, xsKnob(i).x + 0.75f, xsKnob(i).y - 16.5f, knobs[i].c_str(), NULL);
		}
		// MOD's jack takes the name of the knob it goes to, in red, when that is not the first of the voice's own.
		static const char* const jacks[2][3] = {{"TRIG", "ACC", "CHOKE"}, {"TUNE", "MOD", "MUTE"}};
		for (int r = 0; r < 2; r++)
			for (int c = 0; c < 3; c++) {
				const bool sent = r == 1 && c == 1 && mod != HearmExpander::A_PARAM;
				nvgFillColor(vg, sent ? blood : bone);
				nvgText(vg, XS_COL[c] + 0.75f, XS_ROW[r] - 17.5f, sent ? knobs[mod].c_str() : jacks[r][c], NULL);
			}
		nvgFillColor(vg, bone);
		nvgText(vg, XS_COL[2] + 0.75f, XS_ROW[2] - 17.5f, "PAN", NULL);
		nvgFillColor(vg, ink);
		nvgText(vg, XS_COL[0] + 0.75f, XS_ROW[2] - 15.5f, "OUT", NULL);
		nvgText(vg, XS_COL[1] + 0.75f, XS_ROW[2] - 15.5f, "TRIG", NULL);
		// HIT and SOLO, over their buttons
		nvgTextLetterSpacing(vg, 0.8f);
		nvgFillColor(vg, ash);
		nvgText(vg, XS_HIT_X + 0.4f, XS_TOP_Y - 11.5f, "HIT", NULL);
		nvgFillColor(vg, bone);
		nvgText(vg, XS_SOLO_X + 0.4f, XS_TOP_Y - 11.5f, "SOLO", NULL);

		// A step that sounds more than once has that many pips beside its button, in a column:
		// bone while the step is set, dim while it is off and only keeping its number.
		for (int i = 0; module && module->linked && i < NUM_STEPS; i++) {
			const int n = module->lane.hitsAt(module->shown, i);
			if (n < 2)
				continue;
			nvgBeginPath(vg);
			for (int j = 0; j < n; j++)
				nvgRect(vg, XS_STEP_X + 12.5f, XS_STEP_Y + XS_STEP_DY * i + 0.5f * (2.6f * n - 0.6f) - 2.f - 2.6f * j, 2.f, 2.f);
			nvgFillColor(vg, module->lane.on[module->shown][i] ? bone : nvgRGB(0x4a, 0x47, 0x40));
			nvgFill(vg);
		}
		nvgRestore(vg);
	}
};

} // namespace

struct HearmExpanderWidget : ModuleWidget {
	HearmExpanderWidget(HearmExpander* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/HearmExpander.svg")));

		addChild(createWidget<ScrewBlack>(Vec(0, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		HearmExpanderLabels* labels = new HearmExpanderLabels;
		labels->box.size = box.size;
		labels->module = module;
		addChild(labels);

		VoiceScreen* screen = new VoiceScreen;
		screen->module = module;
		screen->box.pos = Vec(XS_SCREEN_X, XS_SCREEN_Y);
		screen->box.size = Vec(XS_SCREEN_W, XS_SCREEN_H);
		addChild(screen);

		addChild(createLightCentered<SmallLight<TABoneLight<>>>(Vec(XS_LINK_X, XS_LINK_Y), module, HearmExpander::LINK_LIGHT));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TABloodLight<>>>>(
			Vec(XS_HIT_X, XS_TOP_Y), module, HearmExpander::HIT_PARAM, HearmExpander::HIT_LIGHT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TABoneLight<>>>>(
			Vec(XS_SOLO_X, XS_TOP_Y), module, HearmExpander::SOLO_PARAM, HearmExpander::SOLO_LIGHT));
		for (int i = 0; i < NUM_STEPS; i++)
			addParam(createLightParamCentered<XsStepButton>(Vec(XS_STEP_X, XS_STEP_Y + XS_STEP_DY * i), module,
				HearmExpander::STEP_PARAM + i, HearmExpander::STEP_LIGHT + 2 * i));
		for (int i = 0; i < HearmExpander::KNOBS; i++) {
			if (i == HearmExpander::RUST_PARAM)
				addParam(createParamCentered<XsRustKnob>(xsKnob(i), module, HearmExpander::TUNE_PARAM + i));
			else
				addParam(createParamCentered<RoundSmallBlackKnob>(xsKnob(i), module, HearmExpander::TUNE_PARAM + i));
		}
		static const int jacks[2][3] = {{HearmExpander::TRIG_INPUT, HearmExpander::ACCENT_INPUT, HearmExpander::CHOKE_INPUT},
		                                {HearmExpander::TUNE_INPUT, HearmExpander::MOD_INPUT, HearmExpander::MUTE_INPUT}};
		for (int r = 0; r < 2; r++)
			for (int c = 0; c < 3; c++)
				addInput(createInputCentered<PJ301MPort>(Vec(XS_COL[c], XS_ROW[r]), module, jacks[r][c]));
		addOutput(createOutputCentered<PJ301MPort>(Vec(XS_COL[0], XS_ROW[2]), module, HearmExpander::VOICE_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(XS_COL[1], XS_ROW[2]), module, HearmExpander::TRIG_OUTPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(XS_COL[2], XS_ROW[2]), module, HearmExpander::PAN_PARAM));
	}

	void appendContextMenu(Menu* menu) override {
		HearmExpander* m = dynamic_cast<HearmExpander*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("Voice", extraName(m->kind), [=](Menu* sub) { appendXsVoices(sub, m); }));
		menu->addChild(createMenuItem("Put the knobs where this voice rests", "", [=]() { m->rest(); }));
		if (m->kind == SAMPLE) {
			menu->addChild(new MenuSeparator);
			appendXsSampleMenu(menu, m);
		}
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Its lane in Hearm's sequencer"));
		appendXsLaneMenu(menu, m);
		menu->addChild(createMenuItem("Clear the lane", "", [=]() { m->lane.clearAll(); }));
		menu->addChild(new MenuSeparator);
		std::vector<std::string> knobs = {"Tune", "Decay", extraControl(m->kind, 0), extraControl(m->kind, 1), extraControl(m->kind, 2),
		                                  "Drive", effectName(m->effect), "Level"};
		menu->addChild(createIndexSubmenuItem("MOD goes to", knobs,
			[=]() { return (size_t) m->modTarget; },
			[=](size_t i) { m->modTarget = clamp((int) i, 0, HearmExpander::KNOBS - 1); }));
		menu->addChild(createBoolPtrMenuItem("Stands outside the duck", "", &m->outsideDuck));
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Its RUST knob"));
		appendXsEffectMenu(menu, m);
	}

#ifdef MOVEMENTS_SELFTEST
	// The expander touching Hearm drives Hearm and the whole row a sample at a
	// time, passing the messages across as the engine would (every module, then
	// every message), and logs what happened to hearmexpander-selftest.log in
	// the Rack user folder.
	bool tested = false;
	int waited = 0;
	void step() override {
		ModuleWidget::step();
		HearmExpander* m = dynamic_cast<HearmExpander*>(module);
		if (!m || tested)
			return;
		if (++waited < 10)
			return; // Hearm's own test goes first
		tested = true;
		Hearm* h = m->leftExpander.moduleId >= 0 ? dynamic_cast<Hearm*>(APP->engine->getModule(m->leftExpander.moduleId)) : NULL;
		if (!h)
			return; // not the first of the row
		FILE* log = std::fopen(asset::user("hearmexpander-selftest.log").c_str(), "w");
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
		auto near = [](float a, float b, float tol) { return std::fabs(a - b) <= tol; };
		typedef HearmExpander X;
		// The engine joins neighbours up as it runs, and here it is not running: do as it would.
		std::vector<X*> row;
		{
			Module* before = h;
			int64_t id = h->rightExpander.moduleId;
			while (id >= 0) {
				Module* x = APP->engine->getModule(id);
				if (!x)
					break;
				before->rightExpander.module = x;
				x->leftExpander.module = before;
				if (!dynamic_cast<X*>(x))
					break;
				row.push_back((X*) x);
				before = x;
				id = x->rightExpander.moduleId;
			}
		}
		check(row.size() == 9, string::f("the patch has nine expanders at Hearm's right (%d)", (int) row.size()));
		if (row.size() < 9) {
			std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
			std::fclose(log);
			return;
		}
		check(rowOf(h).size() == 8, "Hearm's menu reaches eight of them");
		const int N = (int) row.size();
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		args.frame = 0;
		auto flip = [](Module::Expander& e) {
			if (e.messageFlipRequested) {
				std::swap(e.producerMessage, e.consumerMessage);
				e.messageFlipRequested = false;
			}
		};
		bool finite = true;
		float peakMix = 0.f, peakOut[9] = {};
		std::vector<float> mixed, heard; // Hearm's mix, and the first expander's OUT, when kept
		bool keep = false;
		auto tick = [&]() {
			if (!h->isBypassed())
				h->process(args);
			for (X* x : row)
				if (!x->isBypassed())
					x->process(args);
			flip(h->rightExpander);
			for (X* x : row)
				flip(x->leftExpander);
			args.frame++;
			const float mix = h->outputs[Hearm::MIX_OUTPUT].getVoltage();
			finite = finite && std::isfinite(mix);
			peakMix = std::max(peakMix, std::fabs(mix));
			for (int i = 0; i < N; i++) {
				const float v = row[i]->outputs[X::VOICE_OUTPUT].getVoltage();
				finite = finite && std::isfinite(v);
				peakOut[i] = std::max(peakOut[i], std::fabs(v));
			}
			if (keep) {
				mixed.push_back(mix);
				heard.push_back(row[0]->outputs[X::VOICE_OUTPUT].getVoltage());
			}
		};
		auto run = [&](int n) {
			peakMix = 0.f;
			for (int i = 0; i < N; i++)
				peakOut[i] = 0.f;
			for (int i = 0; i < n; i++)
				tick();
		};
		auto more = [&](int n) { for (int i = 0; i < n; i++) tick(); }; // as run(), keeping the peaks so far
		// Everything as a new module has it, and quiet.
		auto fresh = [&]() {
			APP->engine->resetModule(h);
			for (X* x : row) {
				APP->engine->resetModule(x);
				for (int j = 0; j < X::INPUTS_LEN; j++) {
					x->inputs[j].setVoltage(0.f);
					x->inputs[j].channels = 0;
				}
				x->outputs[X::VOICE_OUTPUT].channels = 0;
			}
			for (int j = 0; j < Hearm::INPUTS_LEN; j++) {
				h->inputs[j].setVoltage(0.f);
				h->inputs[j].channels = 0;
			}
			for (int j = 0; j < Hearm::OUTPUTS_LEN; j++)
				h->outputs[j].channels = 0;
			run(4800);
		};
		// A plain, repeatable voice: the hum of ARC, with no sparks and no stutter.
		auto hum = [&](X* x, float decay) {
			x->setVoice(ARC);
			x->params[X::DECAY_PARAM].setValue(decay);
			x->params[X::A_PARAM].setValue(0.f);
			x->params[X::B_PARAM].setValue(0.f);
			x->params[X::C_PARAM].setValue(0.f);
		};
		auto press = [&](X* x) {
			x->params[X::HIT_PARAM].setValue(1.f);
			more(4);
			x->params[X::HIT_PARAM].setValue(0.f);
			more(4);
		};
		auto pressKick = [&]() {
			h->params[Hearm::HIT_PARAM + KICK].setValue(1.f);
			more(4);
			h->params[Hearm::HIT_PARAM + KICK].setValue(0.f);
			more(4);
		};
		// One clock into Hearm, and `after` samples more.
		auto clockOnce = [&](int after) {
			h->inputs[Hearm::CLOCK_INPUT].channels = 1;
			h->inputs[Hearm::CLOCK_INPUT].setVoltage(10.f);
			more(48);
			h->inputs[Hearm::CLOCK_INPUT].setVoltage(0.f);
			more(after);
		};

		// ---- the row
		fresh();
		{
			bool eight = true;
			for (int i = 0; i < 8; i++)
				eight = eight && row[i]->linked && row[i]->lights[X::LINK_LIGHT].getBrightness() > 0.9f;
			check(eight, "the first eight are joined to Hearm, and their lights say so");
			check(!row[8]->linked && row[8]->lights[X::LINK_LIGHT].getBrightness() == 0.f, "a ninth is not, and is a voice on its own");
			check(h->rowLength == 8, "Hearm hears eight");
		}
		// ---- in the mix, a sample behind
		{
			hum(row[0], 0.5f);
			run(8);
			keep = true;
			mixed.clear();
			heard.clear();
			run(0);
			press(row[0]);
			more(9600);
			keep = false;
			bool same = true;
			for (size_t i = 1; i < mixed.size() && same; i++)
				same = near(mixed[i], heard[i - 1], 1e-5f);
			check(peakOut[0] > 1.f, string::f("a hit on an expander is heard at its OUT (%.2f V)", peakOut[0]));
			check(same && peakMix > 1.f, string::f("and in Hearm's mix, one sample later (%.2f V)", peakMix));
			check(row[0]->outputs[X::TRIG_OUTPUT].getVoltage() == 0.f && row[0]->lights[X::HIT_LIGHT].getBrightness() > 0.f, "its TRIG output has pulsed and its light is lit");
			// OUT plugged takes it out of the mix
			fresh();
			hum(row[0], 0.5f);
			row[0]->outputs[X::VOICE_OUTPUT].channels = 1;
			run(8);
			press(row[0]);
			more(4800);
			check(peakOut[0] > 1.f && peakMix < 1e-4f, string::f("with a cable at OUT it is out of the mix (%.2f V, %.5f V)", peakOut[0], peakMix));
			// the ninth plays, at its OUT only
			fresh();
			hum(row[8], 0.5f);
			run(8);
			press(row[8]);
			more(4800);
			check(peakOut[8] > 1.f && peakMix < 1e-4f, "the ninth plays at its OUT and is not in the mix");
		}
		// ---- the lane: with the same steps, ratchets, length and division as the kick's, it plays as the kick's lane does, a sample later
		{
			fresh();
			h->params[Hearm::SWING_PARAM].setValue(0.6f);
			uint32_t dice = 12345u;
			auto draw = [&]() { dice = dice * 1664525u + 1013904223u; return dice >> 8; };
			for (int p = 0; p < NUM_PATTERNS; p++)
				for (int i = 0; i < NUM_STEPS; i++) {
					const bool on = draw() % 3 != 0;
					const int hits = 1 + (draw() % 4 == 0 ? (int) (draw() % 4) : 0);
					h->seq.on[p][KICK][i] = on;
					h->seq.hits[p][KICK][i] = (unsigned char) hits;
					for (int k : {0, 7}) {
						row[k]->lane.on[p][i] = on;
						row[k]->lane.hits[p][i] = (unsigned char) hits;
					}
				}
			h->seq.setLength(KICK, 7);
			h->seq.setDivide(KICK, 2);
			for (int k : {0, 7}) {
				row[k]->lane.setLength(7);
				row[k]->lane.setDivide(2);
				hum(row[k], 0.1f);
			}
			h->params[Hearm::CHAIN_PARAM].setValue(1.f);
			h->outputs[Hearm::TRIG_OUTPUT + KICK].channels = 1;
			std::vector<int> kick, first, last;
			bool wasKick = false, wasFirst = false, wasLast = false;
			h->inputs[Hearm::CLOCK_INPUT].channels = 1;
			for (int n = 0; n < 240 * 2400; n++) {
				h->inputs[Hearm::CLOCK_INPUT].setVoltage(n % 2400 < 100 ? 10.f : 0.f);
				tick();
				const bool a = h->outputs[Hearm::TRIG_OUTPUT + KICK].getVoltage() > 5.f;
				const bool b = row[0]->outputs[X::TRIG_OUTPUT].getVoltage() > 5.f, c = row[7]->outputs[X::TRIG_OUTPUT].getVoltage() > 5.f;
				if (a && !wasKick) kick.push_back(n);
				if (b && !wasFirst) first.push_back(n);
				if (c && !wasLast) last.push_back(n);
				wasKick = a;
				wasFirst = b;
				wasLast = c;
			}
			bool same = kick.size() == first.size() && kick.size() > 60;
			int wrong = -1;
			for (size_t i = 0; i < kick.size() && same; i++)
				if (first[i] != kick[i] + 1) {
					same = false;
					wrong = (int) i;
				}
			check(same, string::f("the lane plays as a lane of Hearm's does, with swing, ratchets, a chain, a length and a division, one sample later (%d hits, %d%s)",
			                      (int) kick.size(), (int) first.size(), wrong < 0 ? "" : string::f("; hit %d at %d against %d", wrong, first[wrong], kick[wrong]).c_str()));
			check(first == last && !first.empty(), "the first expander and the eighth play on the same sample");
			check(row[0]->shown == h->seq.shown() && row[0]->playing == h->seq.pattern, "it shows the pattern Hearm has on show");
			// the lights
			more(128);
			const int at = row[0]->lane.laneStep;
			bool lit = at >= 0;
			if (row[0]->playing == row[0]->shown)
				lit = lit && row[0]->lights[X::STEP_LIGHT + 2 * at + 1].getBrightness() > 0.f;
			check(lit && at == h->seq.laneStep[KICK], "its step light follows Hearm's");
			// MUTE
			row[0]->inputs[X::MUTE_INPUT].channels = 1;
			row[0]->inputs[X::MUTE_INPUT].setVoltage(10.f);
			first.clear();
			last.clear();
			for (int n = 0; n < 16 * 2400; n++) {
				h->inputs[Hearm::CLOCK_INPUT].setVoltage(n % 2400 < 100 ? 10.f : 0.f);
				tick();
				const bool b = row[0]->outputs[X::TRIG_OUTPUT].getVoltage() > 5.f, c = row[7]->outputs[X::TRIG_OUTPUT].getVoltage() > 5.f;
				if (b && !wasFirst) first.push_back(n);
				if (c && !wasLast) last.push_back(n);
				wasFirst = b;
				wasLast = c;
			}
			check(first.empty() && last.size() > 4, "MUTE leaves the lane's steps out");
			run(0);
			press(row[0]);
			more(2400);
			check(peakOut[0] > 1.f, "and the HIT button still plays");
			// stopped: nothing plays; RESET: the lane starts again
			row[0]->inputs[X::MUTE_INPUT].setVoltage(0.f);
			h->params[Hearm::RUN_PARAM].setValue(0.f);
			first.clear();
			for (int n = 0; n < 8 * 2400; n++) {
				h->inputs[Hearm::CLOCK_INPUT].setVoltage(n % 2400 < 100 ? 10.f : 0.f);
				tick();
				const bool b = row[0]->outputs[X::TRIG_OUTPUT].getVoltage() > 5.f;
				if (b && !wasFirst) first.push_back(n);
				wasFirst = b;
			}
			check(first.empty(), "with Hearm stopped the lane does not play");
			h->params[Hearm::RUN_PARAM].setValue(1.f);
			h->inputs[Hearm::RESET_INPUT].channels = 1;
			h->inputs[Hearm::RESET_INPUT].setVoltage(10.f);
			more(48);
			h->inputs[Hearm::RESET_INPUT].setVoltage(0.f);
			more(48);
			check(row[0]->lane.laneStep == -1, "a reset at Hearm starts the lane again");
			clockOnce(400);
			check(row[0]->lane.laneStep == 0 && row[0]->playing == 0, "and the next clock is its first step, of the first pattern");
		}
		// ---- the buttons, and Hearm's menu
		{
			fresh();
			h->seq.choose(2);
			more(8);
			row[1]->params[X::STEP_PARAM + 3].setValue(1.f);
			more(4);
			row[1]->params[X::STEP_PARAM + 3].setValue(0.f);
			more(4);
			check(row[1]->lane.on[2][3] && !row[1]->lane.on[0][3], "a step button sets the step of the pattern Hearm has on show");
			check(!h->isEmpty(2) && h->seq.isEmpty(2) && h->isEmpty(1), "Hearm counts a pattern with steps only in an expander's lane as not empty");
			check(h->nextEmpty(2) == 3 && h->nextEmpty(1) == 3, "and the next empty pattern passes over it");
			more(128);
			check(h->lights[Hearm::PATTERN_LIGHT + 2 * 2].getBrightness() > 0.f, "its pattern light is lit");
			row[1]->lane.setHits(2, 3, 5);
			row[6]->lane.toggle(2, 0);
			h->seq.toggle(HAT, 6);
			copyPattern(h, 2, 0);
			check(row[1]->lane.on[0][3] && row[1]->lane.hitsAt(0, 3) == 5 && row[6]->lane.on[0][0] && h->seq.on[0][HAT][6],
			      "Copy this pattern to copies the expanders' lanes with Hearm's");
			plainPattern(h, 0);
			check(row[1]->lane.on[0][3] && row[1]->lane.hitsAt(0, 3) == 1 && row[1]->lane.hitsAt(2, 3) == 5, "Take the ratchets off reaches them");
			clearPattern(h, 2);
			check(row[1]->lane.isEmpty(2) && row[6]->lane.isEmpty(2) && h->seq.isEmpty(2) && !row[1]->lane.isEmpty(0), "Clear this pattern clears them");
			// SHIFT on Hearm moves the expanders' lanes with its own. Pattern 1 has the hat on 6,
			// the second expander's step 3 and the seventh's step 0.
			h->seq.choose(0);
			more(8);
			auto shift = [&](int param) {
				h->params[param].setValue(1.f);
				more(4);
				h->params[param].setValue(0.f);
				more(4);
			};
			shift(Hearm::SHIFT_ON_PARAM);
			check(h->seq.on[0][HAT][7] && !h->seq.on[0][HAT][6] && row[1]->lane.on[0][4] && !row[1]->lane.on[0][3] && row[6]->lane.on[0][1] && !row[6]->lane.on[0][0],
			      "SHIFT moves the expanders' lanes a step later with Hearm's");
			shift(Hearm::SHIFT_BACK_PARAM);
			shift(Hearm::SHIFT_BACK_PARAM);
			check(h->seq.on[0][HAT][5] && row[1]->lane.on[0][2] && row[6]->lane.on[0][7] && !row[6]->lane.on[0][0] && !row[6]->lane.on[0][1],
			      "and earlier, the seventh's first step going round to its last");
			h->shiftAsk += 2;
			more(8);
			check(h->seq.on[0][HAT][7] && row[1]->lane.on[0][4] && row[6]->lane.on[0][1], "and so do the menu's entries");
			bool once = true;
			for (X* x : row) {
				int n = 0;
				for (int i = 0; i < NUM_STEPS; i++)
					n += x->lane.on[0][i];
				once = once && n <= 1;
			}
			check(once && row[1]->lane.isEmpty(2), "each lane moved once for each press, and in no other pattern");
			// the ninth's buttons do nothing
			row[8]->params[X::STEP_PARAM + 3].setValue(1.f);
			more(4);
			row[8]->params[X::STEP_PARAM + 3].setValue(0.f);
			more(4);
			bool empty = true;
			for (int p = 0; p < NUM_PATTERNS; p++)
				empty = empty && row[8]->lane.isEmpty(p);
			check(empty, "away from Hearm the step buttons do nothing");
		}
		// ---- REC
		{
			fresh();
			h->params[Hearm::REC_PARAM].setValue(1.f);
			clockOnce(2352); // three steps, 50 ms apart
			clockOnce(2352);
			clockOnce(200);  // just after the third
			run(0);
			press(row[2]);
			more(600);
			check(row[2]->lane.on[0][2] && peakOut[2] > 0.5f, "REC: a hit played just after a step is put on that step, and is heard");
			more(1300);          // and now late in the step: nearer the next
			press(row[2]);
			check(row[2]->lane.on[0][3], "REC: a hit played late in a step is put on the next");
			more(100); // the pulse of the hit itself is over
			int hits = 0;
			bool was = false;
			for (int n = 0; n < 2400; n++) {
				h->inputs[Hearm::CLOCK_INPUT].setVoltage(n >= 300 && n < 348 ? 10.f : 0.f);
				tick();
				const bool b = row[2]->outputs[X::TRIG_OUTPUT].getVoltage() > 5.f;
				hits += b && !was;
				was = b;
			}
			check(hits == 0, "and is not played again when that step comes a moment later");
			h->params[Hearm::REC_PARAM].setValue(0.f);
			more(8);
			press(row[2]);
			int set = 0;
			for (int i = 0; i < NUM_STEPS; i++)
				set += row[2]->lane.on[0][i];
			check(set == 2, "with REC off a hit is not taken down");
		}
		// ---- SOLO
		{
			fresh();
			hum(row[0], 0.5f);
			hum(row[1], 0.5f);
			row[1]->params[X::SOLO_PARAM].setValue(1.f);
			run(8);
			press(row[0]);
			press(row[1]);
			pressKick();
			more(2400);
			check(peakOut[0] == 0.f && peakOut[1] > 1.f && h->outputs[Hearm::VOICE_OUTPUT + KICK].getVoltage() == 0.f,
			      "SOLO on an expander leaves the other expanders and Hearm's voices silent");
			check(row[1]->lights[X::SOLO_LIGHT].getBrightness() == 1.f, "its SOLO light is lit");
			row[1]->params[X::SOLO_PARAM].setValue(0.f);
			h->params[Hearm::SOLO_PARAM + SNARE].setValue(1.f);
			run(8);
			press(row[0]);
			more(2400);
			check(peakOut[0] == 0.f, "SOLO on a voice of Hearm's silences the expanders");
			h->params[Hearm::SOLO_PARAM + SNARE].setValue(0.f);
			run(8);
			press(row[0]);
			more(2400);
			check(peakOut[0] > 1.f, "with no solo on, it is heard again");
			// the ninth has no part in it
			row[8]->params[X::SOLO_PARAM].setValue(1.f);
			run(8);
			press(row[0]);
			more(2400);
			check(peakOut[0] > 1.f, "a solo on the ninth, which is on its own, silences nothing");
		}
		// ---- DUCK
		{
			fresh();
			hum(row[0], 0.6f);
			hum(row[1], 0.6f);
			row[1]->outsideDuck = true;
			h->params[Hearm::DUCK_PARAM].setValue(1.f);
			h->params[Hearm::RECOVER_PARAM].setValue(1.f);
			run(8);
			press(row[0]);
			press(row[1]);
			more(2400);
			const float open = peakOut[0];
			pressKick();
			run(2400);
			check(peakOut[0] < 0.4f * open, string::f("DUCK: a kick pushes the expander's voice down (%.2f V from %.2f V)", peakOut[0], open));
			check(peakOut[1] > 0.6f * open, string::f("and not one that stands outside the duck (%.2f V)", peakOut[1]));
		}
		// ---- SAG
		{
			fresh();
			for (int i = 0; i < 4; i++) {
				row[i]->setVoice(THUD);
				row[i]->rest();
			}
			run(8);
			press(row[0]);
			more(4800);
			const float full = peakOut[0];
			check(h->sag.drawn > 0.f, "SAG: an expander's hit draws on Hearm's supply");
			fresh();
			for (int i = 0; i < 4; i++) {
				row[i]->setVoice(THUD);
				row[i]->rest();
			}
			h->params[Hearm::SAG_PARAM].setValue(1.f);
			run(8);
			for (int n = 0; n < 3; n++)
				for (int i = 1; i < 4; i++)
					press(row[i]);
			more(48);
			const float drawn = h->sag.drawn;
			run(0);
			press(row[0]);
			more(4800);
			check(drawn > 0.6f && h->sagShown > 0.3f, string::f("SAG: a run of hits empties it (%.2f)", drawn));
			check(peakOut[0] < 0.75f * full, string::f("SAG: and the voice plays quieter (%.2f V from %.2f V)", peakOut[0], full));
			more(128);
			check(h->lights[Hearm::FAULT_LIGHT].getBrightness() > 0.f, "the FAULT light shows it");
		}
		// ---- MISFIRE and DROPOUT
		{
			fresh();
			hum(row[0], 0.1f);
			h->params[Hearm::MISFIRE_PARAM].setValue(1.f);
			row[0]->inputs[X::TRIG_INPUT].channels = 1;
			int onTime = 0, pulses = 0;
			bool was = false;
			for (int n = 0; n < 60; n++)
				for (int i = 0; i < 4800; i++) {
					row[0]->inputs[X::TRIG_INPUT].setVoltage(i < 100 ? 10.f : 0.f);
					tick();
					const bool b = row[0]->outputs[X::TRIG_OUTPUT].getVoltage() > 5.f;
					if (b && !was) {
						pulses++;
						onTime += i < 4;
					}
					was = b;
				}
			check(pulses != 60 || onTime < 60, string::f("MISFIRE: with Hearm's knob at full, an expander's triggers go wrong (%d pulses for 60 triggers, %d on time)", pulses, onTime));
			pulses = 0;
			row[0]->inputs[X::TRIG_INPUT].setVoltage(0.f);
			more(9600);
			for (int n = 0; n < 20; n++) {
				row[0]->params[X::HIT_PARAM].setValue(1.f);
				for (int i = 0; i < 2400; i++) {
					if (i == 100)
						row[0]->params[X::HIT_PARAM].setValue(0.f);
					tick();
					const bool b = row[0]->outputs[X::TRIG_OUTPUT].getVoltage() > 5.f;
					pulses += b && !was;
					was = b;
				}
			}
			check(pulses == 20, string::f("MISFIRE: the HIT button always plays true (%d of 20)", pulses));
			fresh();
			hum(row[0], 1.f);
			row[0]->params[X::TUNE_PARAM].setValue(2.f);
			h->params[Hearm::DROPOUT_PARAM].setValue(1.f);
			run(8);
			press(row[0]);
			int silent = 0, loud = 0;
			for (int i = 0; i < 96000; i++) {
				tick();
				const float v = row[0]->outputs[X::VOICE_OUTPUT].getVoltage();
				silent += v == 0.f;
				loud += std::fabs(v) > 0.2f;
			}
			check(silent > 2000 && loud > 2000, string::f("DROPOUT: its contact cuts out and comes back (%d samples silent, %d loud)", silent, loud));
			// the ninth has neither
			hum(row[8], 1.f);
			row[8]->params[X::TUNE_PARAM].setValue(2.f);
			press(row[8]);
			silent = 0;
			for (int i = 0; i < 48000; i++) {
				tick();
				silent += row[8]->outputs[X::VOICE_OUTPUT].getVoltage() == 0.f;
			}
			check(silent < 600, string::f("away from Hearm there are no faults (%d samples silent, which are the hum's own crossings)", silent));
		}
		// ---- the voices, each through the module
		{
			fresh();
			bool all = true, named = true;
			std::string quiet;
			for (int k = 0; k < NUM_EXTRAS; k++) {
				if (k == SAMPLE)
					continue; // below, with a file
				row[0]->setVoice(k);
				row[0]->rest();
				run(8);
				press(row[0]);
				more(4800);
				if (peakOut[0] < 0.5f) {
					all = false;
					quiet += std::string(" ") + extraName(k);
				}
				named = named && row[0]->getParamQuantity(X::A_PARAM)->name == std::string(extraName(k)) + " " + string::lowercase(extraControl(k, 0));
				more(96000);
			}
			check(all, "every voice is heard through the module" + (quiet.empty() ? std::string() : " (quiet:" + quiet + ")"));
			check(named, "the knobs take the names of the voice's own controls");
			check(finite, "every output so far has been finite");
			// changing the voice keeps the knobs, and RUST follows the voice until it is chosen by hand
			fresh();
			check(row[0]->kind == STRUCK && row[0]->effect == RUSTS && near(row[0]->params[X::A_PARAM].getValue(), 0.7f, 1e-6f), "a new module is STRUCK, with RUST");
			row[0]->params[X::B_PARAM].setValue(0.33f);
			row[0]->setVoice(THUD);
			check(near(row[0]->params[X::B_PARAM].getValue(), 0.33f, 1e-6f) && row[0]->effect == AGE, "changing the voice keeps the knobs; THUD's RUST knob is AGE");
			check(row[0]->getParamQuantity(X::RUST_PARAM)->name == "Thud age", "and is named for it");
			row[0]->setEffect(FLANGE, true);
			row[0]->setVoice(GRIT);
			check(row[0]->effect == FLANGE, "an effect chosen by hand stays when the voice changes");
			row[0]->rest();
			check(near(row[0]->params[X::A_PARAM].getValue(), extraRest(GRIT)[1], 1e-6f) && near(row[0]->params[X::DECAY_PARAM].getValue(), extraRest(GRIT)[0], 1e-6f),
			      "the menu puts the knobs where the voice rests");
			row[0]->setVoice(BOX);
			row[0]->params[X::A_PARAM].setValue(0.4f);
			check(row[0]->getParamQuantity(X::A_PARAM)->getDisplayValueString() == "Cowbell", "BOX's KIND knob says which sound it has chosen");
			row[0]->setVoice(MOTOR);
			row[0]->params[X::TUNE_PARAM].setValue(2.f);
			check(near(row[0]->getParamQuantity(X::TUNE_PARAM)->getDisplayValue(), 400.f, 1.f), "MOTOR's TUNE knob reads in pulses a second, up to 400");
		}
		// ---- TUNE, MOD and CHOKE
		{
			fresh();
			auto pitch = [&](X* x) {
				run(8);
				press(x);
				int ups = 0;
				float last = 0.f;
				for (int i = 0; i < 24000; i++) {
					tick();
					const float v = x->outputs[X::VOICE_OUTPUT].getVoltage();
					ups += last <= 0.f && v > 0.f;
					last = v;
				}
				more(48000);
				return ups * 2.f;
			};
			hum(row[0], 0.9f);
			const float rest = pitch(row[0]);
			row[0]->inputs[X::TUNE_INPUT].channels = 1;
			row[0]->inputs[X::TUNE_INPUT].setVoltage(1.f);
			const float up = pitch(row[0]);
			row[0]->inputs[X::TUNE_INPUT].setVoltage(0.f);
			row[0]->modTarget = X::TUNE_PARAM;
			row[0]->inputs[X::MOD_INPUT].channels = 1;
			row[0]->inputs[X::MOD_INPUT].setVoltage(5.f);
			const float modded = pitch(row[0]);
			check(near(rest, 50.f, 3.f) && near(up, 100.f, 5.f), string::f("the TUNE jack is 1 V/oct (%.0f Hz, %.0f Hz)", rest, up));
			check(near(modded, 200.f, 10.f), string::f("MOD sent to TUNE: 5 V is half the knob's range, two octaves (%.0f Hz)", modded));
			row[0]->modTarget = X::LEVEL_PARAM;
			row[0]->params[X::LEVEL_PARAM].setValue(0.f);
			row[0]->inputs[X::MOD_INPUT].setVoltage(8.f);
			run(8);
			press(row[0]);
			more(2400);
			check(peakOut[0] > 1.f, "MOD sent to LEVEL opens a voice whose LEVEL is at nothing");
			row[0]->inputs[X::CHOKE_INPUT].channels = 1;
			row[0]->inputs[X::CHOKE_INPUT].setVoltage(10.f);
			more(480);
			run(480);
			check(peakOut[0] < 0.01f, "CHOKE shuts it within 10 ms");
		}
		// ---- DUST's bed sounds while Hearm runs
		{
			fresh();
			for (int i : {0, 8}) {
				row[i]->setVoice(DUST);
				row[i]->rest();
				row[i]->params[X::B_PARAM].setValue(0.8f);
			}
			run(48000);
			const float running = peakOut[0], alone = peakOut[8];
			h->params[Hearm::RUN_PARAM].setValue(0.f);
			run(480);
			run(48000);
			check(running > 0.02f && peakOut[0] == 0.f, string::f("DUST's bed sounds while Hearm runs and not while it is stopped (%.3f V)", running));
			check(alone > 0.02f && peakOut[8] > 0.02f, "on its own, the bed always sounds");
		}
		// ---- SAMPLE
		{
			fresh();
			// a quarter of a second of 440 Hz, 16 bits, mono, 48 kHz
			const std::string file = asset::user("hearmexpander-selftest.wav");
			{
				const int frames = 12000;
				std::vector<uint8_t> bytes(44 + 2 * frames);
				auto put32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; i++) bytes[at + i] = (uint8_t) (v >> (8 * i)); };
				auto put16 = [&](int at, uint16_t v) { bytes[at] = (uint8_t) v; bytes[at + 1] = (uint8_t) (v >> 8); };
				std::memcpy(&bytes[0], "RIFF", 4);
				put32(4, 36 + 2 * frames);
				std::memcpy(&bytes[8], "WAVEfmt ", 8);
				put32(16, 16);
				put16(20, 1);
				put16(22, 1);
				put32(24, 48000);
				put32(28, 96000);
				put16(32, 2);
				put16(34, 16);
				std::memcpy(&bytes[36], "data", 4);
				put32(40, 2 * frames);
				for (int i = 0; i < frames; i++)
					put16(44 + 2 * i, (uint16_t) (int16_t) (24000.f * std::sin(6.2831853f * 440.f * i / 48000.f)));
				system::writeFile(file, bytes);
			}
			row[0]->setVoice(SAMPLE);
			row[0]->rest();
			run(8);
			press(row[0]);
			more(4800);
			check(peakOut[0] == 0.f, "SAMPLE with no file is silent");
			check(row[0]->load(file) && row[0]->held && row[0]->name == "hearmexpander-selftest.wav", "a WAV file loads");
			run(8);
			check(row[0]->sounding == row[0]->held && !row[0]->waiting, "and is handed to the audio thread");
			press(row[0]);
			int ups = 0;
			float last = 0.f;
			for (int i = 0; i < 9600; i++) {
				tick();
				const float v = row[0]->outputs[X::VOICE_OUTPUT].getVoltage();
				ups += last <= 0.f && v > 0.f;
				last = v;
			}
			check(peakOut[0] > 2.f && near(ups * 5.f, 440.f, 10.f), string::f("it plays, at its own pitch (%.2f V, %.0f Hz)", peakOut[0], ups * 5.f));
			more(9600);
			run(4800);
			check(peakOut[0] == 0.f, "and stops at its end");
			// saved with the patch, and found again
			row[0]->lane.toggle(1, 5);
			row[0]->lane.setHits(1, 5, 6);
			row[0]->lane.setLength(5);
			row[0]->lane.setDivide(3);
			row[0]->modTarget = X::DECAY_PARAM;
			row[0]->outsideDuck = true;
			row[0]->setEffect(PHASE, true);
			json_t* saved = row[0]->dataToJson();
			APP->engine->resetModule(row[0]);
			run(8);
			check(row[0]->kind == STRUCK && !row[0]->held && row[0]->lane.isEmpty(1) && row[0]->lane.length == NUM_STEPS && !row[0]->outsideDuck,
			      "Initialize puts the expander back as new, its lane empty and its sample out");
			row[0]->dataFromJson(saved);
			run(8);
			check(row[0]->kind == SAMPLE && row[0]->effect == PHASE && row[0]->effectChosen && row[0]->modTarget == X::DECAY_PARAM && row[0]->outsideDuck,
			      "the voice, its effect, MOD's knob and the duck's choice are saved with the patch");
			check(row[0]->lane.on[1][5] && row[0]->lane.hitsAt(1, 5) == 6 && row[0]->lane.length == 5 && row[0]->lane.divide == 3,
			      "and so is the lane: its steps, ratchets, length and division");
			check(row[0]->held && row[0]->sounding == row[0]->held && row[0]->path == file, "and the sample is read again from where it was");
			// the file gone
			system::remove(file);
			row[0]->dataFromJson(saved);
			json_decref(saved);
			run(8);
			check(!row[0]->held && row[0]->missing && row[0]->path == file, "a file that has gone is said to be missing, and its place is kept");
			press(row[0]);
			more(2400);
			check(peakOut[0] == 0.f, "and the voice is silent");
		}
		// ---- AGE on Hearm's own voices
		{
			fresh();
			h->setEffect(KICK, AGE);
			h->params[Hearm::RUST_PARAM + KICK].setValue(0.8f);
			check(h->getParamQuantity(Hearm::RUST_PARAM + KICK)->name == "Kick age", "AGE can be chosen for a voice of Hearm's");
			run(8);
			pressKick();
			more(9600);
			check(peakMix > 1.f && finite, string::f("and the kick sounds through it (%.2f V)", peakMix));
		}
		// ---- Hearm bypassed
		{
			fresh();
			hum(row[0], 0.5f);
			APP->engine->bypassModule(h, true);
			run(128);
			bool none = true;
			for (int i = 0; i < 8; i++)
				none = none && !row[i]->linked;
			check(none && row[0]->lights[X::LINK_LIGHT].getBrightness() == 0.f, "with Hearm bypassed the expanders are on their own");
			press(row[0]);
			more(2400);
			check(peakOut[0] > 1.f, "and still play at their OUT");
			APP->engine->bypassModule(h, false);
			run(128);
			check(row[0]->linked && row[7]->linked, "with Hearm back they are joined again");
			// an expander bypassed is not heard, and the ones beyond it still are
			hum(row[2], 0.5f);
			APP->engine->bypassModule(row[1], true);
			run(8);
			press(row[2]);
			more(2400);
			check(row[2]->linked && peakMix > 1.f && h->rowLength == 7, "past a bypassed expander the row still reaches Hearm");
			APP->engine->bypassModule(row[1], false);
		}
		// ---- the screen: a click is the next voice
		{
			fresh();
			VoiceScreen* screen = NULL;
			for (Widget* w : children)
				if (VoiceScreen* s = dynamic_cast<VoiceScreen*>(w))
					screen = s;
			check(screen != NULL, "the panel has the voice's screen");
			if (screen) {
				ButtonEvent e;
				e.action = GLFW_PRESS;
				e.button = GLFW_MOUSE_BUTTON_LEFT;
				screen->onButton(e);
				check(m->kind == GRIT, "a click on it is the next voice");
				for (int i = 0; i < NUM_EXTRAS - 1; i++)
					screen->onButton(e);
				check(m->kind == STRUCK, "and after the last comes the first");
			}
		}
		check(finite, "every output was finite throughout");
		fresh();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelHearmExpander = createModel<HearmExpander, HearmExpanderWidget>("HearmExpander");
