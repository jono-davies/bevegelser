// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Dræn: a drone voice. Five saws, each tuned on its own over a root that
// follows 1 V/oct; eight chords under eight buttons that move the knobs
// themselves; beating in Hz that a clock can hold; saws that push on each
// other, and droop when the supply is starved; a rough filter on each side;
// and three LFOs that can be sent to different places. The sound is made in
// src/drone (no Rack code there); this file is the panel, the screen and the
// jacks.
#include "plugin.hpp"
#include "drone/Draen.hpp"

using namespace draen;

struct Draen : Module {
	enum ParamId {
		TUNE_PARAM, SCALE_PARAM, ROOT_PARAM, TUNING_PARAM, INKEY_PARAM, GLIDE_PARAM,
		SAW_TUNE_PARAM,
		SAW_LEVEL_PARAM = SAW_TUNE_PARAM + SAWS,
		SAW_ON_PARAM = SAW_LEVEL_PARAM + SAWS,
		CHORD_PARAM = SAW_ON_PARAM + SAWS,
		STORE_PARAM = CHORD_PARAM + CHORDS,
		BEAT_PARAM, DRIFT_PARAM, TANGLE_PARAM, STARVE_PARAM, FADE_PARAM, WIDTH_PARAM, INTIME_PARAM,
		CUTOFF_PARAM, RES_PARAM, DRIVE_PARAM, SPLIT_PARAM, MODE_PARAM, KEY_PARAM,
		LFO_RATE_PARAM,
		LFO_DEPTH_PARAM = LFO_RATE_PARAM + NUM_LFOS,
		LFO_SHAPE_PARAM = LFO_DEPTH_PARAM + NUM_LFOS,
		LFO_TO_PARAM = LFO_SHAPE_PARAM + NUM_LFOS,
		SYNC_PARAM = LFO_TO_PARAM + NUM_LFOS,
		LEVEL_PARAM,
		PREV_PARAM, NEXT_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT_INPUT, CHORD_INPUT, CLOCK_INPUT,
		SAW_INPUT,
		BEAT_INPUT = SAW_INPUT + SAWS,
		TANGLE_INPUT, STARVE_INPUT, CUTOFF_INPUT, RES_INPUT, DRIVE_INPUT, LEVEL_INPUT,
		PREV_INPUT, NEXT_INPUT,
		RESET_INPUT,
		INPUTS_LEN
	};
	enum OutputId { LEFT_OUTPUT, RIGHT_OUTPUT, LFO_OUTPUT, OUTPUTS_LEN = LFO_OUTPUT + NUM_LFOS };
	enum LightId {
		SAW_LIGHT,
		CHORD_LIGHT = SAW_LIGHT + SAWS,
		STORE_LIGHT = CHORD_LIGHT + CHORDS,
		INKEY_LIGHT, KEY_LIGHT, SYNC_LIGHT,
		LIGHTS_LEN
	};

	static std::string seconds(float s) {
		return s < 1.f ? string::f("%.*f ms", s < 0.01f ? 1 : 0, 1000.f * s) : string::f("%.*f s", s < 10.f ? 2 : 1, s);
	}
	// A pitch as its note; `tight` is for the screen, where there is no room.
	static std::string note(float volts, bool cents = true, bool tight = false) {
		const int nearest = (int) std::floor(volts * 12.f + 0.5f);
		const int off = (int) std::floor((volts * 12.f - nearest) * 100.f + 0.5f);
		const int name = ((nearest % 12) + 12) % 12;
		std::string s = string::f("%s%d", noteName(name), 4 + (nearest - name) / 12);
		return cents && off ? s + string::f(tight ? "%+d" : " %+d", off) : s;
	}
	struct TuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return note(getValue()); }
	};
	struct SawTuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const Draen* m = dynamic_cast<Draen*>(module);
			if (m && m->tuningShown == FREE)
				return string::f("%+.2f semitones", getValue());
			return string::f("%+d semitones", (int) std::floor(getValue() + 0.5f));
		}
	};
	struct GlideQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return getValue() <= 0.f ? "at once" : seconds(glideSeconds(getValue())); }
	};
	struct FadeQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return seconds(fadeSeconds(getValue())); }
	};
	struct BeatQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.2f Hz a step", beatHz(getValue())); }
	};
	struct DriftQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.0f cents", DRIFT_CENTS * getValue()); }
	};
	struct CutoffQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float hz = cutoffHz(getValue());
			return hz < 1000.f ? string::f("%.0f Hz", hz) : string::f("%.1f kHz", hz / 1000.f);
		}
	};
	struct DriveQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.1f dB", 30.f * getValue()); }
	};
	struct SplitQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.2f octaves either way", getValue()); }
	};
	struct LevelQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float gain = levelGain(getValue());
			if (gain <= 0.f)
				return "off";
			const float dB = 20.f * std::log10(gain);
			return std::fabs(dB) < 0.05f ? "0.0 dB" : string::f("%+.1f dB", dB);
		}
	};
	struct RateQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const Draen* m = dynamic_cast<Draen*>(module);
			if (m && m->syncShown) {
				const float beats = lfoBeats(getValue());
				return beats < 1.f ? string::f("1/%.0f of a beat", 1.f / beats) : string::f("%.0f beat%s", beats, beats == 1.f ? "" : "s");
			}
			const float hz = lfoHz(getValue());
			return hz >= 1.f ? string::f("%.2f Hz", hz) : string::f("%.1f s a cycle", 1.f / hz);
		}
	};

	Drone drone;
	Chords chords;
	int lit = 0;              // which chord's button is lit, 0 to 7
	float position = 0.f;     // where the buttons and CHORD's jack point together
	bool sliding = false;
	int chordDivider = 0, lightDivider = 0;
	float stored = 0.f;       // how long ago STORE was pressed, for its light
	dsp::BooleanTrigger chordButton[CHORDS], storeButton, prevButton, nextButton;
	dsp::SchmittTrigger prevTrigger, nextTrigger, resetTrigger;
	int stepWanted = 0;       // triggers at PREV and NEXT since the chords were last moved: so many chords on, or back
	bool resetWanted = false; // a trigger at RESET since then: the first chord, and the steps counted are those after it
	float sinceReset = 1.f;   // seconds since a trigger at RESET: PREV and NEXT are not heeded for a millisecond after one
	// asked for from the menu, done between two samples
	int presetWanted = -1;
	int presetInto = -1;      // which chord it is for; -1, the one the buttons and the jack point at
	int copyWanted = -1;      // the chord to copy
	int copyInto = -1;        // and the one it is copied into
	bool chordsBackWanted = false;
	// for the panel and the screen
	int scaleShown = SCALE_OFF, rootShown = 0, tuningShown = EQUAL, inTimeShown = IN_FREE, modeShown = LOW_PASS;
	int shapeShown[NUM_LFOS] = {}, toShown[NUM_LFOS] = {};
	bool syncShown = false, polyShown = false, lockedShown = false;
	float positionShown = 0.f;
	float pitchShown = -2.f;            // the root, volts
	float semisShown[SAWS] = {-12.f, 0.f, 0.f, 12.f, 24.f}; // each saw over the root
	float voltsShown[SAWS] = {-3.f, -2.f, -2.f, -1.f, 0.f};
	float loudShown[SAWS] = {1.f, 1.f, 1.f, 1.f, 1.f};
	// the notes of the saws that are on and up, in semitones from a C, for
	// the chord's name; none while a chord is on its way
	float chordSemisShown[SAWS] = {};
	int chordCountShown = 0;
	// What the saws make together ("Cmaj7"), or nothing if it is no chord.
	std::string chordShown() const {
		float semis[SAWS];
		const int count = clamp(chordCountShown, 0, (int) SAWS);
		for (int i = 0; i < count; i++)
			semis[i] = chordSemisShown[i];
		return chordName(semis, count);
	}

	Draen() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<TuneQuantity>(TUNE_PARAM, -3.f, 3.f, -2.f, "Tune: the root with nothing at V/OCT");
		configSwitch(SCALE_PARAM, 0.f, NUM_SCALES - 1, SCALE_OFF, "Scale: the notes V/OCT is held to, and the notes IN KEY makes a chord from",
			{"Off", "Chromatic", "Major", "Minor", "Harmonic minor", "Dorian", "Phrygian", "Major pentatonic", "Minor pentatonic"});
		configSwitch(ROOT_PARAM, 0.f, 11.f, 0.f, "Root of the scale", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"});
		configSwitch(TUNING_PARAM, 0.f, NUM_TUNINGS - 1, EQUAL, "Tuning: how the saws' TUNE knobs are read",
			{"Equal: in semitones", "Pure: in semitones, each made its exact ratio over the root", "Free: as they are"});
		configSwitch(INKEY_PARAM, 0.f, 1.f, 0.f, "In key: each saw is moved to the scale's own note, so one chord is right on every root", {"Off", "On"});
		configParam<GlideQuantity>(GLIDE_PARAM, 0.f, 1.f, 0.22f, "Glide: how long a chord, and the root, take to move");
		static const float first[SAWS] = {-12.f, 0.f, 0.f, 12.f, 24.f};
		for (int i = 0; i < SAWS; i++) {
			configParam<SawTuneQuantity>(SAW_TUNE_PARAM + i, TUNE_LOW, TUNE_HIGH, first[i], string::f("Saw %d tune, over the root", i + 1));
			configParam(SAW_LEVEL_PARAM + i, 0.f, 1.f, 1.f, string::f("Saw %d level", i + 1), "%", 0.f, 100.f);
			configSwitch(SAW_ON_PARAM + i, 0.f, 1.f, 1.f, string::f("Saw %d", i + 1), {"Off", "On"});
			configInput(SAW_INPUT + i, string::f("Saw %d level CV (0 to 10 V; all the way up with nothing here)", i + 1));
			configLight(SAW_LIGHT + i, string::f("Saw %d", i + 1));
			getParamQuantity(SAW_ON_PARAM + i)->randomizeEnabled = false;
		}
		for (int n = 0; n < CHORDS; n++) {
			configButton(CHORD_PARAM + n, string::f("Chord %d: the saws' TUNE, LEVEL and ON go to where it keeps them (right-click to choose its chord)", n + 1));
			configLight(CHORD_LIGHT + n, string::f("Chord %d", n + 1));
		}
		configButton(STORE_PARAM, "Store the saws' TUNE, LEVEL and ON as the lit chord");
		configButton(PREV_PARAM, "Previous chord (before the first, the eighth)");
		configButton(NEXT_PARAM, "Next chord (after the eighth, the first)");
		getParamQuantity(PREV_PARAM)->randomizeEnabled = false;
		getParamQuantity(NEXT_PARAM)->randomizeEnabled = false;
		configParam<BeatQuantity>(BEAT_PARAM, 0.f, 1.f, 0.3f, "Beat: saws 2 and 3 a step above and below their notes, 4 and 5 two steps, in Hz");
		configParam<DriftQuantity>(DRIFT_PARAM, 0.f, 1.f, 0.25f, "Drift: how far saws 2 to 5 wander, each in its own slow time");
		configParam(TANGLE_PARAM, 0.f, 1.f, 0.f, "Tangle: each saw pushes the pitch of the next, round in a ring, as hard as it is loud", "%", 0.f, 100.f);
		configParam(STARVE_PARAM, 0.f, 1.f, 0.f, "Starve: the more saws are sounding the further everything droops", "%", 0.f, 100.f);
		configParam<FadeQuantity>(FADE_PARAM, 0.f, 1.f, 0.3f, "Fade: how long a saw takes to come and go");
		configParam(WIDTH_PARAM, 0.f, 1.f, 0.6f, "Width: how far left and right the saws are placed", "%", 0.f, 100.f);
		configSwitch(INTIME_PARAM, 0.f, NUM_IN_TIME - 1, IN_FREE, "In time: the beating repeats once in this long, by the clock", {"Free", "1 beat", "1 bar", "4 bars"});
		configParam<CutoffQuantity>(CUTOFF_PARAM, 0.f, 1.f, 0.72f, "Cutoff");
		configParam(RES_PARAM, 0.f, 1.f, 0.25f, "Resonance: it sings by itself from four fifths of the way up", "%", 0.f, 100.f);
		configParam<DriveQuantity>(DRIVE_PARAM, 0.f, 1.f, 0.f, "Drive: the saws into the filter harder, made up in level after");
		configParam<SplitQuantity>(SPLIT_PARAM, 0.f, 1.f, 0.f, "Split: the left side's cutoff down and the right side's up");
		configSwitch(MODE_PARAM, 0.f, NUM_MODES - 1, LOW_PASS, "Filter", {"Low-pass", "Band-pass"});
		configSwitch(KEY_PARAM, 0.f, 1.f, 0.f, "Key: the cutoff follows the root (where the knob says at C2)", {"Off", "On"});
		for (int j = 0; j < NUM_LFOS; j++) {
			configParam<RateQuantity>(LFO_RATE_PARAM + j, 0.f, 1.f, 0.35f + 0.1f * j, string::f("LFO %d rate", j + 1));
			configParam(LFO_DEPTH_PARAM + j, 0.f, 1.f, 0.5f, string::f("LFO %d depth, to where TO sends it (its jack is always all of it)", j + 1), "%", 0.f, 100.f);
			configSwitch(LFO_SHAPE_PARAM + j, 0.f, NUM_SHAPES - 1, SINE, string::f("LFO %d shape", j + 1), {"Sine", "Triangle", "Ramp", "Square", "Steps", "Wander"});
			configSwitch(LFO_TO_PARAM + j, 0.f, NUM_TO - 1, TO_OFF, string::f("LFO %d to", j + 1),
				{"Off", "Cutoff", "Resonance", "Split", "Drive", "Tangle", "Beat", "Width", "Starve", "Pitch", "Tide: the saws' levels, one after another",
					j == NUM_LFOS - 1 ? "Next: the rate of LFO 1" : string::f("Next: the rate of LFO %d", j + 2)});
			configOutput(LFO_OUTPUT + j, string::f("LFO %d, -5 to 5 V", j + 1));
			for (int id : {LFO_SHAPE_PARAM + j, LFO_TO_PARAM + j})
				getParamQuantity(id)->randomizeEnabled = false;
		}
		configSwitch(SYNC_PARAM, 0.f, 1.f, 0.f, "Sync: the LFOs' rates are counted in beats of the clock", {"Off", "On"});
		configParam<LevelQuantity>(LEVEL_PARAM, 0.f, 1.f, 0.8944272f, "Level");
		for (int id : {TUNE_PARAM, SCALE_PARAM, ROOT_PARAM, TUNING_PARAM, INKEY_PARAM, INTIME_PARAM, MODE_PARAM, KEY_PARAM, SYNC_PARAM, LEVEL_PARAM, STORE_PARAM})
			getParamQuantity(id)->randomizeEnabled = false;
		for (int n = 0; n < CHORDS; n++)
			getParamQuantity(CHORD_PARAM + n)->randomizeEnabled = false;

		configInput(VOCT_INPUT, "1 V/oct (polyphonic: a note for each saw, and the TUNE knobs left out)");
		configInput(CHORD_INPUT, "Chord CV (1 V a chord, added to the lit button; between two, the tuning between them)");
		configInput(CLOCK_INPUT, "Clock, a pulse a beat: for IN TIME and the LFOs' SYNC");
		configInput(PREV_INPUT, "Previous chord: a trigger lights the chord before (before the first, the eighth)");
		configInput(NEXT_INPUT, "Next chord: a trigger lights the chord after (after the eighth, the first)");
		configInput(RESET_INPUT, "Reset: a trigger lights the first chord. A trigger at PREV or NEXT with it, or within a millisecond after, is not counted");
		configInput(BEAT_INPUT, "Beat CV (10 V = the whole knob)");
		configInput(TANGLE_INPUT, "Tangle CV (10 V = the whole knob)");
		configInput(STARVE_INPUT, "Starve CV (10 V = the whole knob)");
		configInput(CUTOFF_INPUT, "Cutoff CV (1 V/oct)");
		configInput(RES_INPUT, "Resonance CV (10 V = the whole knob)");
		configInput(DRIVE_INPUT, "Drive CV (10 V = the whole knob)");
		configInput(LEVEL_INPUT, "Level CV (0 to 10 V; all the way up with nothing here)");
		configOutput(LEFT_OUTPUT, "Left (both sides, with nothing in Right)");
		configOutput(RIGHT_OUTPUT, "Right (both sides, with nothing in Left)");
		configLight(STORE_LIGHT, "Stored");
		configLight(INKEY_LIGHT, "In key");
		configLight(KEY_LIGHT, "Key");
		configLight(SYNC_LIGHT, "Sync");
		drone.seed = random::u32() | 1u;
	}

	void onReset() override {
		drone.reset();
		chords.reset();
		lit = 0;
		position = 0.f;
		sliding = false;
		presetWanted = -1;
		presetInto = -1;
		copyWanted = -1;
		copyInto = -1;
		chordsBackWanted = false;
		stepWanted = 0;
		prevTrigger.reset();
		nextTrigger.reset();
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_t* all = json_array();
		for (int n = 0; n < CHORDS; n++) {
			json_t* one = json_array();
			for (int i = 0; i < SAWS; i++)
				json_array_append_new(one, json_real(chords.chord[n].tune[i]));
			for (int i = 0; i < SAWS; i++)
				json_array_append_new(one, json_real(chords.chord[n].level[i]));
			for (int i = 0; i < SAWS; i++)
				json_array_append_new(one, json_real(chords.chord[n].on[i]));
			json_array_append_new(all, one);
		}
		json_object_set_new(root, "chords", all);
		json_object_set_new(root, "chord", json_integer(lit));
		json_object_set_new(root, "drift", json_integer(drone.seed));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* all = json_object_get(root, "chords");
		if (json_is_array(all)) {
			for (int n = 0; n < CHORDS && n < (int) json_array_size(all); n++) {
				json_t* one = json_array_get(all, n);
				if (!json_is_array(one) || (int) json_array_size(one) != 3 * SAWS)
					continue;
				for (int i = 0; i < SAWS; i++) {
					const float tune = (float) json_number_value(json_array_get(one, i));
					const float level = (float) json_number_value(json_array_get(one, SAWS + i));
					chords.chord[n].tune[i] = std::isfinite(tune) ? clamp(tune, TUNE_LOW, TUNE_HIGH) : 0.f;
					chords.chord[n].level[i] = std::isfinite(level) ? clamp(level, 0.f, 1.f) : 1.f;
					chords.chord[n].on[i] = json_number_value(json_array_get(one, 2 * SAWS + i)) >= 0.5 ? 1.f : 0.f;
				}
			}
		}
		json_t* j = json_object_get(root, "chord");
		if (json_is_integer(j))
			lit = clamp((int) json_integer_value(j), 0, CHORDS - 1);
		j = json_object_get(root, "drift");
		if (json_is_integer(j))
			drone.seed = (uint32_t) json_integer_value(j) | 1u;
		chords.jump(); // the knobs are as they were saved: nothing is to move
	}

	// What a chord keeps, read from the knobs.
	Chord desk() {
		Chord c;
		for (int i = 0; i < SAWS; i++) {
			c.tune[i] = params[SAW_TUNE_PARAM + i].getValue();
			c.level[i] = params[SAW_LEVEL_PARAM + i].getValue();
			c.on[i] = params[SAW_ON_PARAM + i].getValue() > 0.5f ? 1.f : 0.f;
		}
		return c;
	}

	// The chords: they move the knobs themselves.
	void moveChords(float dt, int tuning) {
		const float glide = glideSeconds(params[GLIDE_PARAM].getValue());
		const float cv = inputs[CHORD_INPUT].getVoltage();
		Chord now = desk();
		position = clamp((float) lit + cv, 0.f, (float) (CHORDS - 1));
		for (int n = 0; n < CHORDS; n++) {
			if (!chordButton[n].process(params[CHORD_PARAM + n].getValue() > 0.5f))
				continue;
			lit = n;
			const float to = clamp((float) lit + cv, 0.f, (float) (CHORDS - 1));
			if (to == position)
				chords.go(to, glide, now); // the same button again: the chord comes back
			position = to;
		}
		// RESET: as pressing the first chord's button, but with the first
		// chord lit already it does nothing, so that knobs turned since are
		// not put back by a trigger.
		if (resetWanted) {
			resetWanted = false;
			if (lit != 0) {
				lit = 0;
				const float to = clamp((float) lit + cv, 0.f, (float) (CHORDS - 1));
				if (to == position)
					chords.go(to, glide, now);
				position = to;
			}
		}
		// PREV and NEXT: as pressing the button before the lit one, or after
		// it, and round from the eighth to the first.
		int step = stepWanted;
		stepWanted = 0;
		if (prevButton.process(params[PREV_PARAM].getValue() > 0.5f))
			step--;
		if (nextButton.process(params[NEXT_PARAM].getValue() > 0.5f))
			step++;
		if (step % CHORDS) {
			lit = (((lit + step) % CHORDS) + CHORDS) % CHORDS;
			const float to = clamp((float) lit + cv, 0.f, (float) (CHORDS - 1));
			if (to == position)
				chords.go(to, glide, now);
			position = to;
		}
		const int nearest = (int) std::floor(position + 0.5f);
		if (storeButton.process(params[STORE_PARAM].getValue() > 0.5f)) {
			chords.store(nearest, now);
			stored = 0.4f;
		}
		if (presetWanted >= 0) {
			const int into = presetInto >= 0 && presetInto < CHORDS ? presetInto : nearest;
			chords.store(into, presetChord(presetWanted));
			// the knobs go to it only if they are at that chord, or part of the way to it
			if (std::fabs((float) into - position) < 1.f)
				chords.go(position, glide, now);
			presetWanted = -1;
			presetInto = -1;
		}
		if (copyWanted >= 0) {
			const int from = copyWanted, into = copyInto;
			if (from < CHORDS && into >= 0 && into < CHORDS && into != from) {
				chords.store(into, chords.chord[from]);
				if (std::fabs((float) into - position) < 1.f)
					chords.go(position, glide, now);
			}
			copyWanted = -1;
			copyInto = -1;
		}
		if (chordsBackWanted) {
			chords.reset();
			chords.go(position, glide, now);
			chordsBackWanted = false;
		}
		const bool between = std::fabs(position - (float) nearest) > 1e-3f;
		const bool moved = chords.follow(position, glide, dt, now);
		// Not in FREE, a chord is arrived at in whole semitones, so that the
		// saws do not step at the end of the slide.
		if (chords.moving && tuning != FREE && !between)
			for (int i = 0; i < SAWS; i++)
				chords.target.tune[i] = std::floor(chords.target.tune[i] + 0.5f);
		if (moved) {
			for (int i = 0; i < SAWS; i++) {
				params[SAW_TUNE_PARAM + i].setValue(now.tune[i]);
				params[SAW_LEVEL_PARAM + i].setValue(now.level[i]);
				params[SAW_ON_PARAM + i].setValue(now.on[i]);
			}
		}
		sliding = chords.moving || between;
	}

	void process(const ProcessArgs& args) override {
		const int tuning = clamp((int) std::round(params[TUNING_PARAM].getValue()), 0, NUM_TUNINGS - 1);
		// A trigger can be shorter than the time between two looks at the
		// chords, so the jacks are watched every sample.
		// RESET is the first chord. A clock that arrives with it, or just
		// after, is the same moment and not a step on from it.
		if (resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f)) {
			resetWanted = true;
			stepWanted = 0;
			sinceReset = 0.f;
		}
		const bool heeded = sinceReset >= 1e-3f;
		if (sinceReset < 1.f)
			sinceReset += args.sampleTime;
		if (prevTrigger.process(inputs[PREV_INPUT].getVoltage(), 0.1f, 1.f) && heeded)
			stepWanted--;
		if (nextTrigger.process(inputs[NEXT_INPUT].getVoltage(), 0.1f, 1.f) && heeded)
			stepWanted++;
		if (++chordDivider >= BLOCK) {
			chordDivider = 0;
			moveChords(BLOCK * args.sampleTime, tuning);
		}

		draen::Input in;
		in.voct = inputs[VOCT_INPUT].getVoltage();
		in.channels = inputs[VOCT_INPUT].getChannels();
		for (int i = 0; i < SAWS; i++)
			in.notes[i] = inputs[VOCT_INPUT].getVoltage(i);
		in.scale = clamp((int) std::round(params[SCALE_PARAM].getValue()), 0, NUM_SCALES - 1);
		in.root = clamp((int) std::round(params[ROOT_PARAM].getValue()), 0, 11);
		in.tune = params[TUNE_PARAM].getValue();
		in.glide = params[GLIDE_PARAM].getValue();
		in.tuning = tuning;
		in.inKey = params[INKEY_PARAM].getValue() > 0.5f;
		in.slide = sliding;
		for (int i = 0; i < SAWS; i++) {
			in.semis[i] = params[SAW_TUNE_PARAM + i].getValue();
			in.level[i] = params[SAW_LEVEL_PARAM + i].getValue();
			in.on[i] = params[SAW_ON_PARAM + i].getValue() > 0.5f;
			in.cv[i] = inputs[SAW_INPUT + i].isConnected() ? clamp(inputs[SAW_INPUT + i].getVoltage() * 0.1f, 0.f, 1.f) : 1.f;
		}
		in.fade = params[FADE_PARAM].getValue();
		in.width = params[WIDTH_PARAM].getValue();
		in.beat = clamp(params[BEAT_PARAM].getValue() + inputs[BEAT_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		in.drift = params[DRIFT_PARAM].getValue();
		in.tangle = clamp(params[TANGLE_PARAM].getValue() + inputs[TANGLE_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		in.starve = clamp(params[STARVE_PARAM].getValue() + inputs[STARVE_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		in.inTime = clamp((int) std::round(params[INTIME_PARAM].getValue()), 0, NUM_IN_TIME - 1);
		in.cutoff = params[CUTOFF_PARAM].getValue();
		in.cutoffCv = inputs[CUTOFF_INPUT].getVoltage();
		in.res = clamp(params[RES_PARAM].getValue() + inputs[RES_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		in.drive = clamp(params[DRIVE_PARAM].getValue() + inputs[DRIVE_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		in.split = params[SPLIT_PARAM].getValue();
		in.mode = clamp((int) std::round(params[MODE_PARAM].getValue()), 0, NUM_MODES - 1);
		in.key = params[KEY_PARAM].getValue() > 0.5f;
		for (int j = 0; j < NUM_LFOS; j++) {
			in.lfoRate[j] = params[LFO_RATE_PARAM + j].getValue();
			in.lfoDepth[j] = params[LFO_DEPTH_PARAM + j].getValue();
			in.lfoShape[j] = clamp((int) std::round(params[LFO_SHAPE_PARAM + j].getValue()), 0, NUM_SHAPES - 1);
			in.lfoTo[j] = clamp((int) std::round(params[LFO_TO_PARAM + j].getValue()), 0, NUM_TO - 1);
		}
		in.sync = params[SYNC_PARAM].getValue() > 0.5f;
		in.clockConnected = inputs[CLOCK_INPUT].isConnected();
		in.clock = inputs[CLOCK_INPUT].getVoltage();
		in.volume = params[LEVEL_PARAM].getValue();
		in.volumeCv = inputs[LEVEL_INPUT].isConnected() ? clamp(inputs[LEVEL_INPUT].getVoltage() * 0.1f, 0.f, 1.f) : 1.f;

		float left = 0.f, right = 0.f;
		drone.process(in, args.sampleRate, left, right);
		// With one output patched it carries both sides.
		if (outputs[LEFT_OUTPUT].isConnected() != outputs[RIGHT_OUTPUT].isConnected())
			left = right = 0.5f * (left + right);
		outputs[LEFT_OUTPUT].setVoltage(left);
		outputs[RIGHT_OUTPUT].setVoltage(right);
		for (int j = 0; j < NUM_LFOS; j++)
			outputs[LFO_OUTPUT + j].setVoltage(5.f * drone.lfo[j]);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			stored = std::max(0.f, stored - 64.f * args.sampleTime);
			lights[STORE_LIGHT].setBrightness(stored > 0.f ? 1.f : 0.f);
			for (int n = 0; n < CHORDS; n++)
				lights[CHORD_LIGHT + n].setBrightness(clamp(1.f - std::fabs(position - (float) n), 0.f, 1.f));
			for (int i = 0; i < SAWS; i++)
				lights[SAW_LIGHT + i].setBrightness(in.on[i] ? 1.f : 0.f);
			lights[INKEY_LIGHT].setBrightness(in.inKey ? 1.f : 0.f);
			lights[KEY_LIGHT].setBrightness(in.key ? 1.f : 0.f);
			lights[SYNC_LIGHT].setBrightness(in.sync ? 1.f : 0.f);
			scaleShown = in.scale;
			rootShown = in.root;
			tuningShown = tuning;
			inTimeShown = in.inTime;
			modeShown = in.mode;
			syncShown = in.sync;
			lockedShown = drone.clock.locked;
			polyShown = in.channels >= 2;
			positionShown = position;
			for (int j = 0; j < NUM_LFOS; j++) {
				shapeShown[j] = in.lfoShape[j];
				toShown[j] = in.lfoTo[j];
			}
			// where each saw is, for the screen: its note, without the
			// beating, the drift and the droop
			const float held = quantise(clamp(in.voct, -8.f, 8.f), in.scale, in.root);
			pitchShown = drone.note[0] + in.tune;
			for (int i = 0; i < SAWS; i++) {
				float semis = 12.f * (drone.note[i] - drone.note[0]);
				if (!polyShown)
					semis = sliding ? sawSlide(in.semis[i], tuning, in.inKey, held, in.scale, in.root) : sawSemis(in.semis[i], tuning, in.inKey, held, in.scale, in.root);
				semisShown[i] = semis;
				voltsShown[i] = pitchShown + semis / 12.f;
				loudShown[i] = drone.loud[i];
			}
			// The chord's name goes by the saws that are on and up, and by the
			// notes as they are meant: in PURE, the semitone each ratio stands
			// for. While a chord is on its way there is none.
			int count = 0;
			if (polyShown || !sliding) {
				for (int i = 0; i < SAWS; i++) {
					if (!in.on[i] || in.level[i] <= 0.001f)
						continue;
					float semis = semisShown[i];
					if (!polyShown && tuning != FREE)
						semis = sawSemis(in.semis[i], EQUAL, in.inKey, held, in.scale, in.root);
					chordSemisShown[count++] = 12.f * pitchShown + semis;
				}
			}
			chordCountShown = count;
		}
	}
};

// ---------------------------------------------------------------- widget

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TRBoneLight : TBase {
	TRBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TRBloodLight : TBase {
	TRBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 615 by 380, 41 HP). Across the
// top the screen, then the chords. Under them fifteen columns with the same
// rows in each: the root, the five saws, what moves them, the three LFOs,
// the filter and the way out.
inline float col(int i) { return 27.5f + 40.f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 35.f, SCREEN_W = 186.f, SCREEN_H = 64.f;
const float Y_TOP = 68.f; // the chords' row, beside the screen
inline float chordX(int n) { return 217.5f + 25.f * n; }
const float Y_HEAD = 111.f, Y_A = 145.f, Y_B = 196.f, Y_C = 238.f, Y_JACK = 283.f, ROW_IO = 346.f;
const int C_PITCH = 0, C_SAW = 1, C_BEAT = 6, C_TANGLE = 7, C_STARVE = 8, C_LFO = 9, C_CUTOFF = 12, C_RES = 13, C_OUT = 14;
const int C_STORE = 10, C_CHORD = 11, C_TUNING = 12, C_INKEY = 13, C_GLIDE = 14; // in the chords' row

// A button that steps through a few choices; the name under it says which.
// A chord button. A right click, under what Rack offers for any button, has
// the list of chords: choosing one lays it into this button.
struct ChordButton : VCVLightButton<MediumSimpleLight<TRBloodLight<>>> {
	void appendContextMenu(Menu* menu) override {
		Draen* m = dynamic_cast<Draen*>(module);
		if (!m)
			return;
		const int n = paramId - Draen::CHORD_PARAM;
		if (n < 0 || n >= CHORDS)
			return;
		menu->addChild(new MenuSeparator);
		// another chord's TUNEs, LEVELs and ONs, as a place to start from
		menu->addChild(createSubmenuItem("Copy from", "", [=](Menu* sub) {
			for (int k = 0; k < CHORDS; k++) {
				if (k == n)
					continue;
				std::string notes;
				for (int i = 0; i < SAWS; i++) {
					const float tune = m->chords.chord[k].tune[i];
					const bool whole = tune == std::floor(tune);
					notes += (i ? " " : "") + (m->chords.chord[k].on[i] < 0.5f ? std::string("-") : whole ? string::f("%+d", (int) tune) : string::f("%+.2f", tune));
				}
				sub->addChild(createMenuItem(string::f("Chord %d", k + 1), notes, [=]() {
					m->copyInto = n;
					m->copyWanted = k;
				}));
			}
		}));
		menu->addChild(createMenuLabel(string::f("Chord %d holds", n + 1)));
		for (int p = 0; p < NUM_PRESETS; p++) {
			std::string notes;
			for (int i = 0; i < SAWS; i++)
				notes += string::f(i ? " %+d" : "%+d", PRESETS[p].semis[i]);
			menu->addChild(createCheckMenuItem(PRESETS[p].name, notes,
				[=]() {
					const Chord have = m->chords.chord[n];
					const Chord want = presetChord(p);
					for (int i = 0; i < SAWS; i++)
						if (have.tune[i] != want.tune[i] || have.level[i] != want.level[i] || have.on[i] != want.on[i])
							return false;
					return true;
				},
				[=]() {
					m->presetInto = n;
					m->presetWanted = p;
				}));
		}
	}
};

struct StepButton : VCVButton {
	StepButton() { momentary = false; }
	void onChange(const ChangeEvent& e) override {}
};

// The screen: the five saws as lines where they sit over the root, as tall
// as they are loud; the root, the chord, and each saw's note.
struct DraenScreen : TransparentWidget {
	Draen* module = NULL;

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

		// what the browser shows, with no module behind it
		float semis[SAWS] = {0.f, 7.f, 11.f, 16.f, 19.f}, volts[SAWS], loud[SAWS] = {1.f, 1.f, 0.8f, 0.6f, 0.9f};
		float pitch = -2.f, position = 5.f;
		int tuning = PURE;
		bool poly = false;
		for (int i = 0; i < SAWS; i++)
			volts[i] = pitch + semis[i] / 12.f;
		std::string called = "Cmaj7";
		if (module) {
			called = module->chordShown();
			for (int i = 0; i < SAWS; i++) {
				semis[i] = module->semisShown[i];
				volts[i] = module->voltsShown[i];
				loud[i] = module->loudShown[i];
			}
			pitch = module->pitchShown;
			position = module->positionShown;
			tuning = module->tuningShown;
			poly = module->polyShown;
		}

		// Pitch runs left to right: two octaves under the root to three over.
		const float from = 9.f, span = w - 18.f, foot = h - 15.f, tall = h - 34.f;
		auto across = [&](float s) { return from + span * (clamp(s, TUNE_LOW, TUNE_HIGH) - TUNE_LOW) / (TUNE_HIGH - TUNE_LOW); };
		std::shared_ptr<window::Font> mono = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
		const bool lettered = mono && mono->handle >= 0;
		nvgBeginPath(vg);
		nvgRect(vg, 4.f, foot, w - 8.f, 1.f);
		nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 90));
		nvgFill(vg);
		for (int octave = -2; octave <= 3; octave++) {
			nvgBeginPath(vg);
			nvgRect(vg, across(12.f * octave) - 0.5f, foot, 1.f, octave == 0 ? 4.f : 2.5f);
			nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, octave == 0 ? 230 : 150));
			nvgFill(vg);
		}
		// the saws; the first is the root's own, and red
		for (int i = SAWS - 1; i >= 0; i--) {
			const float up = tall * clamp(loud[i], 0.f, 1.f);
			if (up <= 0.25f)
				continue;
			NVGcolor c = i == 0 ? blood : bone;
			c.a = 0.9f;
			nvgBeginPath(vg);
			nvgRect(vg, across(semis[i]) - 0.9f, foot - up, 1.8f, up);
			nvgFillColor(vg, c);
			nvgFill(vg);
		}
		if (lettered) {
			nvgFontFaceId(vg, mono->handle);
			nvgFontSize(vg, 9.f);
			nvgTextLetterSpacing(vg, 0.6f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
			nvgFillColor(vg, bone);
			const std::string root = Draen::note(pitch, tuning == FREE, true);
			nvgText(vg, 6.f, 5.f, root.c_str(), NULL);
			float rootBounds[4] = {};
			nvgTextBounds(vg, 6.f, 5.f, root.c_str(), NULL, rootBounds);
			// which chord; between two, both
			const int under = clamp((int) std::floor(position), 0, CHORDS - 1), nearest = clamp((int) std::floor(position + 0.5f), 0, CHORDS - 1);
			std::string chord = std::fabs(position - nearest) > 1e-3f ? string::f("CHORD %d-%d", under + 1, under + 2) : string::f("CHORD %d", nearest + 1);
			if (poly)
				chord = "NOTES";
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
			nvgFillColor(vg, blood);
			const float edge = w - 6.f;
			nvgText(vg, edge, 5.f, chord.c_str(), NULL);
			float bounds[4] = {};
			nvgTextBounds(vg, edge, 5.f, chord.c_str(), NULL, bounds);
			float tuningBounds[4] = {};
			nvgTextBounds(vg, bounds[0] - 7.f, 5.f, tuningName(tuning), NULL, tuningBounds);
			// What the saws make together, between the root and the tuning.
			// If it is too long for there the tuning gives way to it, and
			// then it is written smaller.
			bool room = true;
			if (!called.empty()) {
				const float gap = 9.f, start = rootBounds[2] + gap;
				float nameBounds[4] = {};
				nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
				nvgTextBounds(vg, start, 5.f, called.c_str(), NULL, nameBounds);
				const float wide = nameBounds[2] - nameBounds[0];
				room = start + wide + gap <= tuningBounds[0];
				const float to = (room ? tuningBounds[0] : bounds[0]) - gap;
				if (wide > to - start && wide > 0.f)
					nvgFontSize(vg, std::max(6.f, 9.f * (to - start) / wide));
				nvgFillColor(vg, blood);
				nvgText(vg, start, 5.f, called.c_str(), NULL);
				nvgFontSize(vg, 9.f);
				nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
			}
			if (room) {
				nvgFillColor(vg, ash);
				nvgText(vg, bounds[0] - 7.f, 5.f, tuningName(tuning), NULL);
			}
			// each saw's note, in a place of its own
			nvgFontSize(vg, 7.5f);
			nvgTextLetterSpacing(vg, 0.2f);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
			for (int i = 0; i < SAWS; i++) {
				NVGcolor c = i == 0 ? blood : bone;
				c.a = loud[i] > 0.01f ? 1.f : 0.35f;
				nvgFillColor(vg, c);
				nvgText(vg, w * (i + 0.5f) / SAWS, h - 4.f, Draen::note(volts[i], tuning == FREE, true).c_str(), NULL);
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

struct DraenLabels : TransparentWidget {
	Draen* module = NULL;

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

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 56.f, h = w * ih / iw;
				const float x = 0.5f * (col(C_TANGLE) + col(C_STARVE)) - w / 2.f, y = Y_C + 3.f - h / 2.f;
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
		float end = nvgText(vg, 16.f, 21.f, "DR\xc3\x86N", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 8.f, 21.f, "DRONE VOICE", NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, box.size.x - 14.f, 21.f, "RASKELD MODULAR", NULL);

		// what each part of the panel is
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.6f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const struct { int from, to; const char* text; } heads[] = {
			{C_PITCH, C_PITCH, "PITCH"}, {C_SAW, C_SAW, "SAW 1"}, {C_SAW + 1, C_SAW + 1, "SAW 2"}, {C_SAW + 2, C_SAW + 2, "SAW 3"},
			{C_SAW + 3, C_SAW + 3, "SAW 4"}, {C_SAW + 4, C_SAW + 4, "SAW 5"}, {C_BEAT, C_STARVE, "MOTION"},
			{C_LFO, C_LFO, "LFO 1"}, {C_LFO + 1, C_LFO + 1, "LFO 2"}, {C_LFO + 2, C_LFO + 2, "LFO 3"}, {C_CUTOFF, C_RES, "FILTER"}, {C_OUT, C_OUT, "OUT"},
		};
		for (const auto& h : heads)
			nvgText(vg, 0.5f * (col(h.from) + col(h.to)) + 0.8f, Y_HEAD, h.text, NULL);
		// the chords, with a rule either side of the word and a number under each
		const float middle = 0.5f * (chordX(0) + chordX(CHORDS - 1));
		nvgText(vg, middle + 0.8f, Y_TOP - 20.f, "CHORDS", NULL);
		for (int n = 0; n < CHORDS; n++)
			nvgText(vg, chordX(n) + 0.5f, Y_TOP + 20.f, string::f("%d", n + 1).c_str(), NULL);
		nvgBeginPath(vg);
		nvgRect(vg, chordX(0) - 9.f, Y_TOP - 22.5f, middle - 22.f - (chordX(0) - 9.f), 1.f);
		nvgRect(vg, middle + 22.f, Y_TOP - 22.5f, chordX(CHORDS - 1) + 9.f - (middle + 22.f), 1.f);
		nvgFillColor(vg, nvgRGB(0x26, 0x26, 0x26));
		nvgFill(vg);

		// names, above each control
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		static const struct { int c; float y; const char* text; } names[] = {
			{C_STORE, Y_TOP - 20.f, "STORE"}, {C_CHORD, Y_TOP - 20.f, "CHORD"}, {C_TUNING, Y_TOP - 20.f, "TUNING"}, {C_INKEY, Y_TOP - 20.f, "IN KEY"}, {C_GLIDE, Y_TOP - 20.f, "GLIDE"},
			{C_PITCH, Y_A - 23.f, "TUNE"}, {C_BEAT, Y_A - 23.f, "BEAT"}, {C_TANGLE, Y_A - 23.f, "TANGLE"}, {C_STARVE, Y_A - 23.f, "STARVE"},
			{C_CUTOFF, Y_A - 23.f, "CUTOFF"}, {C_RES, Y_A - 23.f, "RES"}, {C_OUT, Y_A - 23.f, "LEVEL"},
			{C_PITCH, Y_B - 21.f, "SCALE"}, {C_BEAT, Y_B - 21.f, "DRIFT"}, {C_TANGLE, Y_B - 21.f, "FADE"},
			{C_CUTOFF, Y_B - 21.f, "DRIVE"}, {C_RES, Y_B - 21.f, "SPLIT"}, {C_OUT, Y_B - 21.f, "WIDTH"},
			{C_PITCH, Y_C - 14.f, "ROOT"}, {C_BEAT, Y_C - 14.f, "IN TIME"}, {C_CUTOFF, Y_C - 14.f, "MODE"}, {C_RES, Y_C - 14.f, "KEY"},
			{C_PITCH, Y_JACK - 16.f, "V/OCT"},
			{C_PITCH, ROW_IO - 17.5f, "CLOCK"}, {C_BEAT, ROW_IO - 17.5f, "RESET"}, {C_STARVE, ROW_IO - 17.5f, "SYNC"}, {C_CUTOFF, ROW_IO - 17.5f, "DRIVE"},
		};
		for (const auto& n : names)
			nvgText(vg, col(n.c) + 0.75f, n.y, n.text, NULL);
		// each over its jack and its button
		nvgText(vg, 0.5f * (col(C_SAW + 1) + col(C_SAW + 2)) + 0.75f, ROW_IO - 17.5f, "PREV CHORD", NULL);
		nvgText(vg, 0.5f * (col(C_SAW + 3) + col(C_SAW + 4)) + 0.75f, ROW_IO - 17.5f, "NEXT CHORD", NULL);
		for (int i = 0; i < SAWS; i++) {
			nvgText(vg, col(C_SAW + i) + 0.75f, Y_A - 23.f, "TUNE", NULL);
			nvgText(vg, col(C_SAW + i) + 0.75f, Y_B - 21.f, "LEVEL", NULL);
			nvgText(vg, col(C_SAW + i) + 0.75f, Y_C - 14.f, "ON", NULL);
		}
		for (int j = 0; j < NUM_LFOS; j++) {
			nvgText(vg, col(C_LFO + j) + 0.75f, Y_A - 23.f, "RATE", NULL);
			nvgText(vg, col(C_LFO + j) + 0.75f, Y_B - 21.f, "TO", NULL);
			nvgText(vg, col(C_LFO + j) + 0.75f, Y_C - 14.f, "SHAPE", NULL);
			nvgText(vg, col(C_LFO + j) + 0.75f, Y_JACK - 17.f, "DEPTH", NULL);
		}

		// The outputs, on their bone plates.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.f);
		for (int j = 0; j < NUM_LFOS; j++)
			nvgText(vg, col(C_LFO + j) + 0.5f, ROW_IO - 17.5f, string::f("LFO %d", j + 1).c_str(), NULL);
		nvgText(vg, col(C_RES) + 0.5f, ROW_IO - 17.5f, "OUT L", NULL);
		nvgText(vg, col(C_OUT) - 1.5f, ROW_IO - 17.5f, "OUT R", NULL);

		// Each of the other jacks is the CV for the knob at the top of its column.
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.2f);
		for (int c : {C_SAW, C_SAW + 1, C_SAW + 2, C_SAW + 3, C_SAW + 4, C_BEAT, C_TANGLE, C_STARVE, C_CUTOFF, C_RES, C_OUT})
			nvgText(vg, col(c) + 0.6f, Y_JACK - 16.f, "CV", NULL);

		// What each stepping control is set to, in red under it.
		static const char* const scales[NUM_SCALES] = {"OFF", "CHROM", "MAJOR", "MINOR", "HARM", "DORIAN", "PHRYG", "MAJ P", "MIN P"};
		static const char* const shapes[NUM_SHAPES] = {"SINE", "TRI", "RAMP", "SQUARE", "STEPS", "WANDER"};
		const Draen* m = module;
		nvgFillColor(vg, blood);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgText(vg, col(C_TUNING) + 0.6f, Y_TOP + 20.f, tuningName(m ? m->tuningShown : (int) PURE), NULL);
		nvgText(vg, col(C_PITCH) + 0.6f, Y_B + 17.f, scales[clamp(m ? m->scaleShown : (int) SCALE_MINOR, 0, NUM_SCALES - 1)], NULL);
		nvgText(vg, col(C_PITCH) + 0.6f, Y_C + 17.f, noteName(m ? m->rootShown : 0), NULL);
		nvgText(vg, col(C_BEAT) + 0.6f, Y_C + 17.f, inTimeName(m ? m->inTimeShown : (int) IN_BAR), NULL);
		nvgText(vg, col(C_CUTOFF) + 0.6f, Y_C + 17.f, (m ? m->modeShown : (int) LOW_PASS) == BAND_PASS ? "BAND" : "LOW", NULL);
		static const int shown[NUM_LFOS] = {TO_CUTOFF, TO_TIDE, TO_NEXT};
		for (int j = 0; j < NUM_LFOS; j++) {
			nvgText(vg, col(C_LFO + j) + 0.6f, Y_B + 17.f, toName(m ? m->toShown[j] : shown[j]), NULL);
			nvgText(vg, col(C_LFO + j) + 0.6f, Y_C + 17.f, shapes[clamp(m ? m->shapeShown[j] : j, 0, NUM_SHAPES - 1)], NULL);
		}
		nvgRestore(vg);
	}
};

} // namespace

struct DraenWidget : ModuleWidget {
	DraenWidget(Draen* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Draen.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		DraenLabels* labels = new DraenLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		DraenScreen* screen = new DraenScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		// the chords, beside the screen
		for (int n = 0; n < CHORDS; n++)
			addParam(createLightParamCentered<ChordButton>(Vec(chordX(n), Y_TOP), module, Draen::CHORD_PARAM + n, Draen::CHORD_LIGHT + n));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TRBloodLight<>>>>(Vec(col(C_STORE), Y_TOP), module, Draen::STORE_PARAM, Draen::STORE_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_CHORD), Y_TOP), module, Draen::CHORD_INPUT));
		addParam(createParamCentered<StepButton>(Vec(col(C_TUNING), Y_TOP), module, Draen::TUNING_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(C_INKEY), Y_TOP), module, Draen::INKEY_PARAM, Draen::INKEY_LIGHT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_GLIDE), Y_TOP), module, Draen::GLIDE_PARAM));

		// pitch
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_PITCH), Y_A), module, Draen::TUNE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_PITCH), Y_B), module, Draen::SCALE_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_PITCH), Y_C), module, Draen::ROOT_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_PITCH), Y_JACK), module, Draen::VOCT_INPUT));

		// the five saws
		for (int i = 0; i < SAWS; i++) {
			const float x = col(C_SAW + i);
			addParam(createParamCentered<RoundBlackKnob>(Vec(x, Y_A), module, Draen::SAW_TUNE_PARAM + i));
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(x, Y_B), module, Draen::SAW_LEVEL_PARAM + i));
			if (i == 0)
				addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBloodLight<>>>>(Vec(x, Y_C), module, Draen::SAW_ON_PARAM + i, Draen::SAW_LIGHT + i));
			else
				addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(x, Y_C), module, Draen::SAW_ON_PARAM + i, Draen::SAW_LIGHT + i));
			addInput(createInputCentered<PJ301MPort>(Vec(x, Y_JACK), module, Draen::SAW_INPUT + i));
		}

		// what moves them
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_BEAT), Y_A), module, Draen::BEAT_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_TANGLE), Y_A), module, Draen::TANGLE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_STARVE), Y_A), module, Draen::STARVE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_BEAT), Y_B), module, Draen::DRIFT_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_TANGLE), Y_B), module, Draen::FADE_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_BEAT), Y_C), module, Draen::INTIME_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_BEAT), Y_JACK), module, Draen::BEAT_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_TANGLE), Y_JACK), module, Draen::TANGLE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_STARVE), Y_JACK), module, Draen::STARVE_INPUT));

		// the LFOs
		for (int j = 0; j < NUM_LFOS; j++) {
			const float x = col(C_LFO + j);
			addParam(createParamCentered<RoundBlackKnob>(Vec(x, Y_A), module, Draen::LFO_RATE_PARAM + j));
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(x, Y_B), module, Draen::LFO_TO_PARAM + j));
			addParam(createParamCentered<StepButton>(Vec(x, Y_C), module, Draen::LFO_SHAPE_PARAM + j));
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(x, Y_JACK), module, Draen::LFO_DEPTH_PARAM + j));
			addOutput(createOutputCentered<PJ301MPort>(Vec(x, ROW_IO), module, Draen::LFO_OUTPUT + j));
		}

		// the filter, and the way out
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_CUTOFF), Y_A), module, Draen::CUTOFF_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_RES), Y_A), module, Draen::RES_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_CUTOFF), Y_B), module, Draen::DRIVE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_RES), Y_B), module, Draen::SPLIT_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_CUTOFF), Y_C), module, Draen::MODE_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(C_RES), Y_C), module, Draen::KEY_PARAM, Draen::KEY_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_CUTOFF), Y_JACK), module, Draen::CUTOFF_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_RES), Y_JACK), module, Draen::RES_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_OUT), Y_A), module, Draen::LEVEL_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_OUT), Y_B), module, Draen::WIDTH_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_OUT), Y_JACK), module, Draen::LEVEL_INPUT));

		// what goes in, and what comes out
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_PITCH), ROW_IO), module, Draen::CLOCK_INPUT));
		// PREV and NEXT: the two buttons side by side, each with its jack outside it
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_SAW + 1), ROW_IO), module, Draen::PREV_INPUT));
		addParam(createParamCentered<VCVButton>(Vec(col(C_SAW + 2), ROW_IO), module, Draen::PREV_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(col(C_SAW + 3), ROW_IO), module, Draen::NEXT_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_SAW + 4), ROW_IO), module, Draen::NEXT_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_BEAT), ROW_IO), module, Draen::RESET_INPUT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(C_STARVE), ROW_IO), module, Draen::SYNC_PARAM, Draen::SYNC_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_CUTOFF), ROW_IO), module, Draen::DRIVE_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(C_RES), ROW_IO), module, Draen::LEFT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(C_OUT), ROW_IO), module, Draen::RIGHT_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		Draen* m = dynamic_cast<Draen*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		const int nearest = clamp((int) std::floor(m->positionShown + 0.5f), 0, CHORDS - 1);
		menu->addChild(createSubmenuItem(string::f("Lay a chord into chord %d", nearest + 1), "", [=](Menu* sub) {
			for (int p = 0; p < NUM_PRESETS; p++) {
				std::string notes;
				for (int i = 0; i < SAWS; i++)
					notes += string::f(i ? " %+d" : "%+d", PRESETS[p].semis[i]);
				sub->addChild(createMenuItem(PRESETS[p].name, notes, [=]() { m->presetWanted = p; }));
			}
		}));
		menu->addChild(createMenuItem("Put the eight chords back as they came", "", [=]() { m->chordsBackWanted = true; }));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: drive process() directly and log what came
	// out, to draen-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Draen* m = dynamic_cast<Draen*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("draen-selftest.log").c_str(), "w");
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
		const double PI = 3.14159265358979323846;

		// Nothing is plugged in, so the jacks have to be told they are.
		auto plug = [&](int input, float volts, int channel = 0) {
			m->inputs[input].channels = std::max((int) m->inputs[input].channels, channel + 1);
			m->inputs[input].setVoltage(volts, channel);
		};
		auto unplug = [&](int input) {
			for (int c = 0; c < 16; c++)
				m->inputs[input].setVoltage(0.f, c);
			m->inputs[input].channels = 0;
		};
		auto set = [&](int param, float v) { m->params[param].setValue(v); };
		auto get = [&](int param) { return m->params[param].getValue(); };
		auto name = [&](int param) { return m->paramQuantities[param]->getDisplayValueString(); };
		std::vector<float> left, right, lfo;
		long clockEvery = 0, at = 0;
		auto play = [&](int samples) {
			left.clear();
			right.clear();
			lfo.clear();
			for (int i = 0; i < samples; i++) {
				if (clockEvery > 0)
					plug(Draen::CLOCK_INPUT, at % clockEvery < 48 ? 10.f : 0.f);
				m->process(args);
				args.frame++;
				at++;
				left.push_back(m->outputs[Draen::LEFT_OUTPUT].getVoltage());
				right.push_back(m->outputs[Draen::RIGHT_OUTPUT].getVoltage());
				lfo.push_back(m->outputs[Draen::LFO_OUTPUT].getVoltage());
			}
		};
		auto press = [&](int param) {
			set(param, 1.f);
			play(2 * BLOCK);
			set(param, 0.f);
			play(2 * BLOCK);
		};
		auto sizeAt = [&](const std::vector<float>& x, double hz, size_t from = 0) {
			double re = 0, im = 0, sum = 0;
			const size_t n = x.size() - from;
			for (size_t i = 0; i < n; i++) {
				const double w = 0.5 - 0.5 * std::cos(2.0 * PI * (i + 0.5) / n);
				re += w * x[from + i] * std::cos(2.0 * PI * hz * i / args.sampleRate);
				im += w * x[from + i] * std::sin(2.0 * PI * hz * i / args.sampleRate);
				sum += w;
			}
			return 2.0 * std::sqrt(re * re + im * im) / sum;
		};
		auto most = [](const std::vector<float>& x, size_t from = 0) {
			float top = 0.f;
			for (size_t i = from; i < x.size(); i++)
				top = std::max(top, std::fabs(x[i]));
			return top;
		};
		auto least = [](const std::vector<float>& x) {
			float low = 1e9f;
			for (float v : x)
				low = std::min(low, v);
			return low;
		};
		auto apart = [](const std::vector<float>& a, const std::vector<float>& b) {
			float top = 0.f;
			for (size_t i = 0; i < std::min(a.size(), b.size()); i++)
				top = std::max(top, std::fabs(a[i] - b[i]));
			return top;
		};
		auto fresh = [&]() {
			for (int i = 0; i < Draen::PARAMS_LEN; i++)
				m->params[i].setValue(m->paramQuantities[i]->getDefaultValue());
			for (int i = 0; i < Draen::INPUTS_LEN; i++)
				unplug(i);
			clockEvery = 0;
			for (int i = 0; i < Draen::OUTPUTS_LEN; i++)
				m->outputs[i].channels = 1;
			m->onReset();
			play(64);
		};
		// a plain voice: the filter open and nothing moving, so that what is asked for can be measured
		auto plain = [&]() {
			fresh();
			set(Draen::BEAT_PARAM, 0.f);
			set(Draen::DRIFT_PARAM, 0.f);
			set(Draen::WIDTH_PARAM, 0.f);
			set(Draen::CUTOFF_PARAM, 1.f);
			set(Draen::RES_PARAM, 0.f);
			set(Draen::FADE_PARAM, 0.f);
			set(Draen::GLIDE_PARAM, 0.f);
			play(64);
		};
		auto tune = [&](int saw) { return get(Draen::SAW_TUNE_PARAM + saw); };
		auto cents = [](double a, double b) { return 1200.0 * std::log2(a / b); };
		const double c2 = FREQ_C4 / 4.0;

		fresh();
		check(name(Draen::TUNE_PARAM) == "C2" && name(Draen::CUTOFF_PARAM) == "2.9 kHz" && name(Draen::SAW_TUNE_PARAM) == "-12 semitones" && name(Draen::SAW_TUNE_PARAM + 4) == "+24 semitones",
			"a new one: C2, the first chord on the knobs, the filter part open (" + name(Draen::TUNE_PARAM) + ", " + name(Draen::CUTOFF_PARAM) + ", " + name(Draen::SAW_TUNE_PARAM) + ")");
		check(name(Draen::GLIDE_PARAM) == "968 ms" && name(Draen::FADE_PARAM) == "60 ms" && name(Draen::BEAT_PARAM) == "0.36 Hz a step" && name(Draen::DRIFT_PARAM) == "5 cents" && name(Draen::LEVEL_PARAM) == "0.0 dB"
				&& name(Draen::LFO_RATE_PARAM) == "14.3 s a cycle" && name(Draen::DRIVE_PARAM) == "0.0 dB",
			"the knobs read in their own units (" + name(Draen::GLIDE_PARAM) + ", " + name(Draen::FADE_PARAM) + ", " + name(Draen::BEAT_PARAM) + ", " + name(Draen::DRIFT_PARAM) + ", " + name(Draen::LEVEL_PARAM) + ", " + name(Draen::LFO_RATE_PARAM) + ")");
		play(96000);
		check(most(left, 9600) > 2.f && most(right, 9600) > 2.f && most(left) <= 12.f && apart(left, right) > 0.5f, string::f("with nothing patched it drones, in stereo (%.1f V at most)", most(left, 9600)));
		check(m->lights[Draen::CHORD_LIGHT].getBrightness() == 1.f && m->lights[Draen::CHORD_LIGHT + 1].getBrightness() == 0.f && m->lights[Draen::SAW_LIGHT + 3].getBrightness() == 1.f
				&& Draen::note(m->pitchShown) == "C2" && Draen::note(m->voltsShown[0]) == "C1" && Draen::note(m->voltsShown[4]) == "C4",
			"chord 1 is lit, every saw is on, and the screen has the notes: C1 to C4 over a root of C2");

		// pitch
		plain();
		for (int i = 1; i < SAWS; i++)
			set(Draen::SAW_ON_PARAM + i, 0.f);
		set(Draen::SAW_TUNE_PARAM, 0.f);
		set(Draen::TUNE_PARAM, 0.f);
		plug(Draen::VOCT_INPUT, std::log2(440.f / FREQ_C4));
		play(4800);
		play(48000);
		check(sizeAt(left, 440.0, 4800) > 0.8 && left == right && std::fabs(cents(m->drone.hz[0], 440.0)) < 0.1, string::f("V/OCT and TUNE: saw 1 alone at A, the same on both sides (%.2f V at 440 Hz)", sizeAt(left, 440.0, 4800)));
		set(Draen::TUNE_PARAM, -2.f);
		set(Draen::SAW_TUNE_PARAM, 7.f);
		play(4800);
		check(std::fabs(cents(m->drone.hz[0], 110.0 * std::pow(2.0, 7.0 / 12.0))) < 0.1 && Draen::note(m->voltsShown[0]) == "E3" && Draen::note(m->pitchShown) == "A2",
			"TUNE two octaves down and the saw's own TUNE at +7: a fifth over A2, and the screen says E3");
		set(Draen::TUNING_PARAM, PURE);
		play(4800);
		const double pure = m->drone.hz[0];
		set(Draen::TUNING_PARAM, FREE);
		set(Draen::SAW_TUNE_PARAM, 6.25f);
		play(4800);
		check(std::fabs(pure / 110.0 - 1.5) < 1e-5 && std::fabs(cents(m->drone.hz[0], 110.0 * std::pow(2.0, 6.25 / 12.0))) < 0.1 && name(Draen::SAW_TUNE_PARAM) == "+6.25 semitones" && Draen::note(m->voltsShown[0], true, true) == "D#3+25",
			string::f("TUNING: PURE makes the fifth 3:2 (%.6f); FREE takes the knob as it is, and the screen gives the cents", pure / 110.0));
		set(Draen::TUNING_PARAM, EQUAL);
		play(4800);
		check(std::fabs(cents(m->drone.hz[0], 110.0 * std::pow(2.0, 6.0 / 12.0))) < 0.1 && name(Draen::SAW_TUNE_PARAM) == "+6 semitones", "and EQUAL the nearest semitone");
		set(Draen::SCALE_PARAM, SCALE_MAJOR);
		set(Draen::SAW_TUNE_PARAM, 4.f);
		set(Draen::INKEY_PARAM, 1.f);
		plug(Draen::VOCT_INPUT, 2.f / 12.f + 0.02f);
		play(4800);
		check(std::fabs(cents(m->drone.hz[0], c2 * std::pow(2.0, 5.0 / 12.0))) < 0.1 && m->lights[Draen::INKEY_LIGHT].getBrightness() == 1.f,
			"SCALE holds V/OCT to C major, and IN KEY makes the third over D a minor one");

		// a note for each saw
		plain();
		plug(Draen::VOCT_INPUT, 0.f, 0);
		plug(Draen::VOCT_INPUT, 4.f / 12.f, 1);
		plug(Draen::VOCT_INPUT, 7.f / 12.f, 2);
		play(4800);
		check(std::fabs(cents(m->drone.hz[0], c2)) < 0.1 && std::fabs(cents(m->drone.hz[1], c2 * std::pow(2.0, 4.0 / 12.0))) < 0.1 && std::fabs(cents(m->drone.hz[2], c2 * std::pow(2.0, 7.0 / 12.0))) < 0.1
				&& std::fabs(cents(m->drone.hz[3], 2.0 * c2)) < 0.1 && std::fabs(cents(m->drone.hz[4], 2.0 * c2 * std::pow(2.0, 4.0 / 12.0))) < 0.1 && m->polyShown && Draen::note(m->voltsShown[4]) == "E3",
			"three channels at V/OCT: a saw each, the other two an octave over the first two, and the TUNE knobs left out");

		// chords
		plain();
		press(Draen::CHORD_PARAM + 1);
		check(tune(0) == -12.f && tune(1) == 0.f && tune(2) == 7.f && tune(3) == 12.f && tune(4) == 19.f && m->lit == 1 && m->lights[Draen::CHORD_LIGHT + 1].getBrightness() == 1.f,
			"chord 2 pressed with GLIDE at nothing: the TUNE knobs themselves are at Fifths, and its button is lit");
		set(Draen::GLIDE_PARAM, std::sqrt(0.05f)); // a second
		press(Draen::CHORD_PARAM + 4);
		play(24000 - 4 * BLOCK);
		const float halfway = tune(2), sliding = m->drone.hz[2];
		play(26000);
		check(std::fabs(halfway - 7.f) < 0.01f && std::fabs(tune(3) - 16.f) < 1e-4f && std::fabs(cents(m->drone.hz[3], c2 * std::pow(2.0, 16.0 / 12.0))) < 0.1, "chord 5 with GLIDE at a second: the knobs arrive at Triad");
		press(Draen::CHORD_PARAM + 5);
		play(24000 - 4 * BLOCK);
		check(std::fabs(tune(2) - 9.f) < 0.05f && std::fabs(cents(m->drone.hz[2], c2 * std::pow(2.0, 9.0 / 12.0))) < 2.0 && m->sliding,
			string::f("on to chord 6: half way there saw 3 is half way from G to B, sliding and not stepping (%.2f, %.1f cents off; before, %.2f at %.1f Hz)", tune(2), cents(m->drone.hz[2], c2 * std::pow(2.0, 9.0 / 12.0)), halfway, sliding));
		play(26000);
		check(tune(2) == 11.f && !m->sliding, "and it arrives on the semitone");
		set(Draen::GLIDE_PARAM, 0.f);
		set(Draen::SAW_TUNE_PARAM + 2, 3.f);
		set(Draen::SAW_LEVEL_PARAM + 1, 0.25f);
		set(Draen::SAW_ON_PARAM + 4, 0.f);
		press(Draen::STORE_PARAM);
		check(m->chords.chord[5].tune[2] == 3.f && m->chords.chord[5].level[1] == 0.25f && m->chords.chord[5].on[4] == 0.f && m->chords.chord[4].tune[2] == 7.f, "STORE keeps the knobs as the lit chord, and leaves the others");
		press(Draen::CHORD_PARAM);
		const bool away = tune(2) == 0.f && get(Draen::SAW_LEVEL_PARAM + 1) == 1.f && get(Draen::SAW_ON_PARAM + 4) == 1.f;
		press(Draen::CHORD_PARAM + 5);
		check(away && tune(2) == 3.f && get(Draen::SAW_LEVEL_PARAM + 1) == 0.25f && get(Draen::SAW_ON_PARAM + 4) == 0.f, "to chord 1 and back to 6: what was stored, LEVEL and ON with it");
		set(Draen::SAW_TUNE_PARAM + 2, -5.f);
		press(Draen::CHORD_PARAM + 5);
		check(tune(2) == 3.f, "a knob moved by hand, and the lit button pressed again: the chord is back");
		press(Draen::CHORD_PARAM);
		plug(Draen::CHORD_INPUT, 0.5f);
		play(4 * BLOCK);
		const float between = tune(2);
		const float bright = m->lights[Draen::CHORD_LIGHT].getBrightness();
		play(64);
		const double slid = cents(m->drone.hz[2], c2 * std::pow(2.0, 3.5 / 12.0));
		plug(Draen::CHORD_INPUT, 1.f);
		play(4 * BLOCK);
		check(between == 3.5f && std::fabs(slid) < 0.1 && tune(2) == 7.f && tune(4) == 19.f, string::f("0.5 V at CHORD's jack: half way from chord 1 to chord 2, the saw between two semitones (%.2f); 1 V: chord 2", between));
		check(std::fabs(bright - 0.5f) < 0.01f && m->lights[Draen::CHORD_LIGHT + 1].getBrightness() == 1.f && m->lit == 0, "the lights follow the voltage, and the lit button is still the first");
		unplug(Draen::CHORD_INPUT);
		play(4 * BLOCK);
		m->presetWanted = 19;
		play(4 * BLOCK);
		check(tune(0) == 12.f && tune(1) == 0.f && tune(4) == -16.f && m->chords.chord[0].tune[2] == -7.f, "the menu lays a chord from the list into the lit one (Undertones), and the knobs go to it");
		m->chordsBackWanted = true;
		play(4 * BLOCK);
		check(tune(1) == 0.f && tune(4) == 24.f && m->chords.chord[5].tune[2] == 11.f, "and can put the eight back as they came");
		// a chord button's own menu: into that button, whichever is lit
		m->presetInto = 3;
		m->presetWanted = 19;
		play(4 * BLOCK);
		check(m->chords.chord[3].tune[4] == -16.f && tune(1) == 0.f && tune(4) == 24.f && m->lit == 0 && m->presetInto == -1, "a chord button's own menu lays a chord into that button: the lit one and the knobs are left alone");
		press(Draen::CHORD_PARAM + 3);
		play(4 * BLOCK);
		check(tune(0) == 12.f && tune(4) == -16.f, "and pressing that button brings it");
		m->presetInto = 3;
		m->presetWanted = 4;
		play(4 * BLOCK);
		check(tune(0) == (float) PRESETS[4].semis[0] && tune(4) == (float) PRESETS[4].semis[4] && m->chords.chord[3].tune[2] == (float) PRESETS[4].semis[2], "into the lit button, the knobs go to it");
		{
			ChordButton* button = NULL;
			for (ParamWidget* w : getParams())
				if (w->paramId == Draen::CHORD_PARAM + 3)
					button = dynamic_cast<ChordButton*>(w);
			Menu* menu = new Menu;
			if (button)
				button->appendContextMenu(menu);
			int items = 0, ticked = 0;
			std::string tickedName;
			for (Widget* w : menu->children) {
				MenuItem* item = dynamic_cast<MenuItem*>(w);
				if (!item)
					continue;
				items++;
				item->step();
				if (!item->rightText.empty() && item->rightText.find(CHECKMARK_STRING) != std::string::npos) {
					ticked++;
					tickedName = item->text;
				}
			}
			delete menu;
			check(button && items == NUM_PRESETS + 1 && ticked == 1 && tickedName == PRESETS[4].name, string::f("the button's menu has Copy from and the %d chords (%d entries) and ticks the one it holds (%s)", NUM_PRESETS, items, tickedName.c_str()));
		}
		// a chord copied into another
		set(Draen::SAW_TUNE_PARAM + 2, 9.f);
		set(Draen::SAW_LEVEL_PARAM + 1, 0.25f);
		set(Draen::SAW_ON_PARAM + 4, 0.f);
		press(Draen::STORE_PARAM);
		play(4 * BLOCK);
		m->copyInto = 6;
		m->copyWanted = 3;
		play(4 * BLOCK);
		check(m->chords.chord[6].tune[2] == 9.f && m->chords.chord[6].level[1] == 0.25f && m->chords.chord[6].on[4] == 0.f && m->chords.chord[6].tune[0] == m->chords.chord[3].tune[0]
				&& m->lit == 3 && tune(2) == 9.f && m->copyWanted == -1 && m->copyInto == -1,
			"Copy from: chord 7 holds what chord 4 does, its TUNEs, LEVELs and ONs, and the lit chord and the knobs are left alone");
		press(Draen::CHORD_PARAM + 6);
		play(4 * BLOCK);
		const bool brought = tune(2) == 9.f && get(Draen::SAW_LEVEL_PARAM + 1) == 0.25f && get(Draen::SAW_ON_PARAM + 4) == 0.f;
		set(Draen::SAW_TUNE_PARAM + 2, 10.f);
		press(Draen::STORE_PARAM);
		play(4 * BLOCK);
		const bool itsOwn = m->chords.chord[6].tune[2] == 10.f && m->chords.chord[3].tune[2] == 9.f;
		m->copyInto = 6;
		m->copyWanted = 0;
		play(4 * BLOCK);
		check(brought && itsOwn && tune(0) == -12.f && tune(2) == 0.f && get(Draen::SAW_ON_PARAM + 4) == 1.f && get(Draen::SAW_LEVEL_PARAM + 1) == 1.f,
			"pressing chord 7 brings the copy, changing it leaves chord 4 as it was, and a copy into the lit chord moves the knobs to it");
		m->chordsBackWanted = true;
		press(Draen::CHORD_PARAM);
		play(4 * BLOCK);

		// PREV and NEXT, and their jacks
		press(Draen::NEXT_PARAM);
		play(4 * BLOCK);
		const bool on = m->lit == 1 && tune(2) == 7.f && m->lights[Draen::CHORD_LIGHT + 1].getBrightness() == 1.f;
		press(Draen::PREV_PARAM);
		press(Draen::PREV_PARAM);
		play(4 * BLOCK);
		const bool round = m->lit == 7 && tune(4) == 28.f;
		press(Draen::NEXT_PARAM);
		play(4 * BLOCK);
		check(on && round && m->lit == 0 && tune(4) == 24.f, "NEXT lights the chord after and the knobs go to it; PREV from the first goes round to the eighth, and NEXT from there to the first");
		plug(Draen::NEXT_INPUT, 10.f);
		play(4800);
		const bool once = m->lit == 1;
		plug(Draen::NEXT_INPUT, 0.f);
		play(4 * BLOCK);
		plug(Draen::NEXT_INPUT, 10.f);
		play(2);
		plug(Draen::NEXT_INPUT, 0.f);
		play(4 * BLOCK);
		const bool brief = m->lit == 2 && tune(3) == 14.f;
		plug(Draen::PREV_INPUT, 10.f);
		play(2);
		plug(Draen::PREV_INPUT, 0.f);
		play(4 * BLOCK);
		check(once && brief && m->lit == 1 && tune(2) == 7.f, "a trigger at NEXT's jack is one chord on however long it is held, one of two samples is not missed, and PREV's jack goes back");
		plug(Draen::CHORD_INPUT, 1.f);
		plug(Draen::NEXT_INPUT, 10.f);
		play(4 * BLOCK);
		check(m->lit == 2 && tune(1) == 5.f && m->lights[Draen::CHORD_LIGHT + 3].getBrightness() == 1.f, "with a volt at CHORD's jack NEXT still moves the lit button, and the jack is added to it");
		unplug(Draen::CHORD_INPUT);
		unplug(Draen::NEXT_INPUT);
		unplug(Draen::PREV_INPUT);

		// RESET's jack
		press(Draen::CHORD_PARAM + 4);
		play(4 * BLOCK);
		const bool fifth = m->lit == 4;
		plug(Draen::RESET_INPUT, 10.f);
		play(2);
		plug(Draen::RESET_INPUT, 0.f);
		play(4 * BLOCK);
		check(fifth && m->lit == 0 && tune(4) == 24.f && m->lights[Draen::CHORD_LIGHT].getBrightness() == 1.f, "a trigger of two samples at RESET's jack lights the first chord and the knobs go to it");
		// held high it is one reset, and NEXT goes on from it
		press(Draen::CHORD_PARAM + 5);
		play(4 * BLOCK);
		plug(Draen::RESET_INPUT, 10.f);
		play(4800);
		const bool there = m->lit == 0;
		plug(Draen::NEXT_INPUT, 10.f);
		play(4 * BLOCK);
		plug(Draen::NEXT_INPUT, 0.f);
		play(4 * BLOCK);
		check(there && m->lit == 1, "RESET held high is one reset, and a trigger at NEXT goes on from the first chord while it is held");
		plug(Draen::RESET_INPUT, 0.f);
		play(4 * BLOCK);
		// a clock with the reset is the same moment
		press(Draen::CHORD_PARAM + 3);
		play(4 * BLOCK);
		plug(Draen::RESET_INPUT, 10.f);
		plug(Draen::NEXT_INPUT, 10.f);
		play(48);
		plug(Draen::RESET_INPUT, 0.f);
		plug(Draen::NEXT_INPUT, 0.f);
		play(4 * BLOCK);
		const bool together = m->lit == 0;
		press(Draen::CHORD_PARAM + 3);
		play(4 * BLOCK);
		plug(Draen::NEXT_INPUT, 10.f);
		play(1);
		plug(Draen::RESET_INPUT, 10.f);
		play(20);
		plug(Draen::NEXT_INPUT, 0.f);
		play(4);
		plug(Draen::NEXT_INPUT, 10.f);
		play(48);
		plug(Draen::RESET_INPUT, 0.f);
		plug(Draen::NEXT_INPUT, 0.f);
		play(4 * BLOCK);
		const bool about = m->lit == 0;
		plug(Draen::NEXT_INPUT, 10.f);
		play(48);
		plug(Draen::NEXT_INPUT, 0.f);
		play(4 * BLOCK);
		check(together && about && m->lit == 1, "a trigger at NEXT with the reset, a sample before it or within a millisecond after it is not a step on; the next one is");
		// with the first chord lit already, knobs turned since are left alone
		press(Draen::CHORD_PARAM);
		play(4 * BLOCK);
		set(Draen::SAW_TUNE_PARAM + 2, 3.f);
		play(4 * BLOCK);
		plug(Draen::RESET_INPUT, 10.f);
		play(48);
		plug(Draen::RESET_INPUT, 0.f);
		play(4 * BLOCK);
		const bool leftAlone = m->lit == 0 && tune(2) == 3.f;
		// and with a volt at CHORD's jack the jack is still added
		press(Draen::CHORD_PARAM);
		play(4 * BLOCK);
		press(Draen::CHORD_PARAM + 6);
		play(4 * BLOCK);
		plug(Draen::CHORD_INPUT, 1.f);
		plug(Draen::RESET_INPUT, 10.f);
		play(48);
		plug(Draen::RESET_INPUT, 0.f);
		play(4 * BLOCK);
		check(leftAlone && m->lit == 0 && tune(2) == 7.f && m->lights[Draen::CHORD_LIGHT + 1].getBrightness() == 1.f, "with the first chord lit already RESET leaves turned knobs alone; with a volt at CHORD's jack it lights the first button and the jack is added");
		unplug(Draen::CHORD_INPUT);
		unplug(Draen::RESET_INPUT);
		unplug(Draen::NEXT_INPUT);
		press(Draen::CHORD_PARAM);
		play(4 * BLOCK);

		// the chord's name, for the screen
		plain();
		play(256);
		const std::string octaves = m->chordShown();
		press(Draen::CHORD_PARAM + 5);
		play(256);
		const std::string seventh = m->chordShown();
		set(Draen::TUNING_PARAM, PURE);
		play(256);
		const std::string inPure = m->chordShown();
		set(Draen::TUNING_PARAM, EQUAL);
		set(Draen::SAW_ON_PARAM + 2, 0.f);
		play(256);
		const std::string less = m->chordShown();
		set(Draen::SAW_ON_PARAM + 2, 1.f);
		set(Draen::SAW_LEVEL_PARAM + 2, 0.f);
		play(256);
		const std::string down = m->chordShown();
		set(Draen::SAW_LEVEL_PARAM + 2, 1.f);
		plug(Draen::VOCT_INPUT, 2.f / 12.f);
		play(256);
		const std::string onD = m->chordShown();
		check(octaves == "" && seventh == "Cmaj7" && inPure == "Cmaj7" && less == "C" && down == "C" && onD == "Dmaj7",
			"the screen has the chord's name: none for octaves, " + seventh + " for chord 6, in PURE too; with the seventh's saw off or down, " + less + "; and over D, " + onD);
		press(Draen::CHORD_PARAM + 4);
		set(Draen::SCALE_PARAM, SCALE_MAJOR);
		set(Draen::INKEY_PARAM, 1.f);
		play(256);
		const std::string keyed = m->chordShown();
		set(Draen::INKEY_PARAM, 0.f);
		set(Draen::SCALE_PARAM, SCALE_OFF);
		set(Draen::TUNING_PARAM, FREE);
		set(Draen::SAW_TUNE_PARAM + 3, 15.9f);
		play(256);
		const std::string near = m->chordShown();
		set(Draen::SAW_TUNE_PARAM + 3, 15.5f);
		play(256);
		const std::string off = m->chordShown();
		check(keyed == "Dm" && near == "D" && off == "", "IN KEY makes the triad over D " + keyed + "; in FREE a saw a tenth of a semitone out is still its note (" + near + "), and half a semitone out there is no name");
		set(Draen::TUNING_PARAM, EQUAL);
		set(Draen::GLIDE_PARAM, std::sqrt(0.05f));
		press(Draen::CHORD_PARAM + 2);
		play(4800);
		const std::string moving = m->chordShown();
		play(96000);
		const std::string arrived = m->chordShown();
		set(Draen::GLIDE_PARAM, 0.f);
		unplug(Draen::VOCT_INPUT);
		plug(Draen::VOCT_INPUT, -2.f, 0);
		plug(Draen::VOCT_INPUT, -2.f + 3.f / 12.f, 1);
		plug(Draen::VOCT_INPUT, -2.f + 7.f / 12.f, 2);
		play(4800);
		const std::string poly = m->chordShown();
		unplug(Draen::VOCT_INPUT);
		check(moving == "" && arrived == "Dsus2" && poly == "Cm", "while a chord is on its way there is no name, then " + arrived + "; and three notes at V/OCT are named (" + poly + ")");

		// the saws' levels
		plain();
		for (int i = 1; i < SAWS; i++)
			set(Draen::SAW_ON_PARAM + i, 0.f);
		set(Draen::SAW_TUNE_PARAM, 12.f);
		play(4800);
		play(24000);
		const double whole = sizeAt(left, 2.0 * c2);
		plug(Draen::SAW_INPUT, 5.f);
		play(4800);
		play(24000);
		const double halved = sizeAt(left, 2.0 * c2);
		plug(Draen::SAW_INPUT, 0.f);
		play(4800);
		play(4800);
		const float shut = most(left);
		unplug(Draen::SAW_INPUT);
		set(Draen::SAW_ON_PARAM, 0.f);
		play(4800);
		play(4800);
		check(std::fabs(halved / whole - 0.5) < 0.01 && shut < 0.01f && most(left) < 0.01f && m->lights[Draen::SAW_LIGHT].getBrightness() == 0.f,
			string::f("a saw's jack: 5 V halves it (%.3f), 0 V shuts it; ON off is silence, and its light goes out", halved / whole));
		set(Draen::SAW_ON_PARAM, 1.f);
		plug(Draen::LEVEL_INPUT, 0.f);
		play(4800);
		play(4800);
		const float levelShut = most(left);
		plug(Draen::LEVEL_INPUT, 10.f);
		play(4800);
		play(24000);
		check(levelShut < 0.01f && std::fabs(sizeAt(left, 2.0 * c2) / whole - 1.0) < 0.01, "LEVEL's jack: 0 V shuts the voice, 10 V is all of it");

		// the outputs
		plain();
		set(Draen::WIDTH_PARAM, 1.f);
		for (int i = 0; i < SAWS; i++)
			set(Draen::SAW_ON_PARAM + i, i == 3 ? 1.f : 0.f);
		play(4800);
		play(24000);
		const double leftOnly = sizeAt(left, 2.0 * c2), rightOnly = sizeAt(right, 2.0 * c2);
		m->outputs[Draen::RIGHT_OUTPUT].channels = 0;
		play(24000);
		check(leftOnly > 3.0 * rightOnly && std::fabs(sizeAt(left, 2.0 * c2) - 0.5 * (leftOnly + rightOnly)) < 0.02 * leftOnly, "WIDTH all the way puts saw 4 on the left; with one cable, that cable carries both sides");
		m->outputs[Draen::RIGHT_OUTPUT].channels = 1;

		// motion, by its jacks
		plain();
		plug(Draen::BEAT_INPUT, 5.f);
		play(4800);
		check(std::fabs((m->drone.hz[3] - 2.0 * c2) - 2.0) < 0.01 && std::fabs((m->drone.hz[2] - c2) + 1.0) < 0.01, "5 V at BEAT's jack: a step of 1 Hz, saw 3 a step under its note and saw 4 two over");
		unplug(Draen::BEAT_INPUT);
		clockEvery = 24000;
		set(Draen::BEAT_PARAM, 0.2739f);
		set(Draen::INTIME_PARAM, IN_BAR);
		play(8 * 24000);
		check(m->lockedShown && std::fabs(m->drone.lockCycles[1] * 4.f - 1.f) < 1e-4f && std::fabs((m->drone.hz[1] - c2) - 0.5) < 0.01,
			string::f("with a clock and IN TIME at 1 BAR, saw 2 gains one whole cycle a bar (%.3f Hz over its note at 120)", m->drone.hz[1] - c2));
		clockEvery = 0;
		plain();
		play(24000);
		const std::vector<float> clean = left;
		plain();
		plug(Draen::TANGLE_INPUT, 6.f);
		play(24000);
		const float tangled = apart(clean, left);
		plain();
		plug(Draen::STARVE_INPUT, 10.f);
		play(96000);
		check(tangled > 0.5f && m->drone.sag > 0.3f && m->drone.hz[4] < 4.0 * c2 * 0.98, string::f("TANGLE's jack changes the sound; 10 V at STARVE's droops it (saw 5 %.0f cents down)", -cents(m->drone.hz[4], 4.0 * c2)));

		// the filter
		plain();
		for (int i = 0; i < SAWS; i++)
			set(Draen::SAW_ON_PARAM + i, 0.f);
		set(Draen::RES_PARAM, 1.f);
		set(Draen::CUTOFF_PARAM, std::log(220.f / 20.f) / std::log(1000.f));
		play(48000);
		const double sung = sizeAt(left, 220.0, 4800);
		plug(Draen::CUTOFF_INPUT, 1.f);
		play(48000);
		check(sung > 1.0 && sizeAt(left, 440.0, 4800) > 1.0 && sizeAt(left, 220.0, 4800) < 0.1, string::f("RES all the way with every saw off: it sings at CUTOFF (%.1f V at 220 Hz), and an octave up with 1 V at CUTOFF's jack", sung));
		unplug(Draen::CUTOFF_INPUT);
		set(Draen::RES_PARAM, 0.f);
		plug(Draen::RES_INPUT, 10.f);
		play(48000);
		check(sizeAt(left, 220.0, 4800) > 1.0, "10 V at RES's jack does the same as the knob");
		unplug(Draen::RES_INPUT);
		set(Draen::RES_PARAM, 1.f);
		set(Draen::KEY_PARAM, 1.f);
		plug(Draen::VOCT_INPUT, 1.f);
		play(48000);
		check(sizeAt(left, 440.0, 4800) > 1.0 && m->lights[Draen::KEY_LIGHT].getBrightness() == 1.f, "KEY: the cutoff goes up an octave with the root");
		plain();
		play(24000);
		const std::vector<float> undriven = left;
		plug(Draen::DRIVE_INPUT, 8.f);
		play(4800);
		play(24000);
		check(apart(undriven, left) > 0.5f && most(left) <= 12.f && m->drone.driveNow > 10.f, "DRIVE's jack drives it");

		// the LFOs
		plain();
		const float oneHz = std::log(300.f) / std::log(6000.f);
		set(Draen::LFO_RATE_PARAM, oneHz);
		play(96000);
		int rises = 0;
		for (size_t i = 1; i < lfo.size(); i++)
			rises += lfo[i - 1] < 0.f && lfo[i] >= 0.f;
		check(rises == 2 && std::fabs(most(lfo) - 5.f) < 0.01f && std::fabs(least(lfo) + 5.f) < 0.01f && name(Draen::LFO_RATE_PARAM) == "1.00 Hz", "LFO 1's jack: a sine from -5 to 5 V, at RATE, whatever DEPTH and TO are");
		set(Draen::LFO_TO_PARAM, TO_CUTOFF);
		set(Draen::LFO_DEPTH_PARAM, 0.5f);
		set(Draen::CUTOFF_PARAM, 0.5f);
		float low = 1e9f, high = 0.f;
		for (int i = 0; i < 3000; i++) {
			play(BLOCK);
			low = std::min(low, m->drone.g[0]);
			high = std::max(high, m->drone.g[0]);
		}
		const double swing = cents(std::atan(high), std::atan(low));
		check(std::fabs(swing - 3600.0) < 60.0, string::f("TO at CUTOFF and DEPTH at half: the cutoff swings three octaves in all (%.0f cents)", swing));
		set(Draen::LFO_TO_PARAM, TO_OFF);
		clockEvery = 24000;
		set(Draen::SYNC_PARAM, 1.f);
		set(Draen::LFO_RATE_PARAM, 0.75f);
		play(8 * 24000);
		check(std::fabs(m->drone.lfoRateNow[0] - 2.f) < 0.01f && name(Draen::LFO_RATE_PARAM) == "1 beat" && m->lights[Draen::SYNC_LIGHT].getBrightness() == 1.f,
			string::f("SYNC with a clock at 120: RATE reads in beats, and a cycle a beat is 2 Hz (%.3f)", m->drone.lfoRateNow[0]));
		clockEvery = 0;

		// saved and loaded
		plain();
		press(Draen::CHORD_PARAM + 2);
		set(Draen::SAW_TUNE_PARAM + 1, 5.f);
		press(Draen::STORE_PARAM);
		const Chords kept = m->chords;
		const uint32_t seed = m->drone.seed;
		json_t* saved = m->dataToJson();
		m->onReset();
		const bool wiped = m->chords.chord[2].tune[1] == 7.f && m->lit == 0;
		m->drone.seed = 99u;
		m->dataFromJson(saved);
		json_decref(saved);
		play(4 * BLOCK);
		bool same = m->lit == 2 && m->drone.seed == seed;
		for (int n = 0; n < CHORDS; n++)
			for (int i = 0; i < SAWS; i++)
				same = same && m->chords.chord[n].tune[i] == kept.chord[n].tune[i] && m->chords.chord[n].level[i] == kept.chord[n].level[i] && m->chords.chord[n].on[i] == kept.chord[n].on[i];
		check(wiped && same && tune(1) == 5.f && m->lights[Draen::CHORD_LIGHT + 2].getBrightness() == 1.f, "saved and loaded: the eight chords, which is lit and the pattern of DRIFT are what they were, and no knob moves");

		// everything at once
		fresh();
		for (int i = 0; i < Draen::PARAMS_LEN; i++)
			if (i < Draen::CHORD_PARAM || i > Draen::STORE_PARAM)
				set(i, m->paramQuantities[i]->getMaxValue());
		for (int i = 0; i < Draen::INPUTS_LEN; i++)
			plug(i, 10.f);
		clockEvery = 6000;
		play(96000);
		bool finite = true;
		for (size_t i = 0; i < left.size(); i++)
			finite = finite && std::isfinite(left[i]) && std::isfinite(right[i]);
		check(finite && most(left) <= 12.f && most(right) <= 12.f, string::f("every knob all the way up and 10 V at every jack: still a number, and no more than 12 V (%.1f)", std::max(most(left), most(right))));

		fresh();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelDraen = createModel<Draen, DraenWidget>("Draen");
