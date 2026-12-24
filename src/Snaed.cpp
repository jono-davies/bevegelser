// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Snæd: one sample, played and chopped. A trigger plays a stretch of it; the
// same stretch can be read as grains whose order is a pattern that repeats,
// and whatever is read wears the sample where it was read. Eight stretches
// can be kept, each under a key, and chosen by hand or by a voltage. The
// sound is made in src/sampler (no Rack code there); this file is the panel,
// the screen, the jacks and the loading of files.
#include "plugin.hpp"
#include "sampler/Snaed.hpp"
#include <osdialog.h>
#include <atomic>
#include <mutex>

using namespace snaed;

struct Snaed : Module {
	enum { SLOTS = 8 }; // the stretches that are kept, each under its own key
	enum ParamId {
		START_PARAM, LENGTH_PARAM, PITCH_PARAM, MODE_PARAM, SNAP_PARAM, REVERSE_PARAM, PLAY_PARAM,
		SIZE_PARAM, RATE_PARAM, SCATTER_PARAM, SHAPE_PARAM, EDGE_PARAM, TRAVEL_PARAM, RATE_IS_PARAM,
		STEPS_PARAM, SKIP_PARAM, FLIP_PARAM, SPREAD_PARAM, NEW_PARAM,
		WEAR_PARAM, RESTORE_PARAM,
		MIX_PARAM, LEVEL_PARAM,
		QUALITY_PARAM, FILTER_PARAM, RES_PARAM,
		SLOT_PARAM, SLOT_PARAM_LAST = SLOT_PARAM + SLOTS - 1,
		PARAMS_LEN
	};
	enum InputId {
		TRIG_INPUT, CLOCK_INPUT, REVERSE_INPUT, NEW_INPUT, RESTORE_INPUT,
		START_INPUT, LENGTH_INPUT, VOCT_INPUT, SIZE_INPUT, RATE_INPUT, SCATTER_INPUT, WEAR_INPUT, MIX_INPUT,
		SELECT_INPUT, QUALITY_INPUT, FILTER_INPUT,
		INPUTS_LEN
	};
	enum OutputId { LEFT_OUTPUT, RIGHT_OUTPUT, END_OUTPUT, GRAIN_OUTPUT, OUTPUTS_LEN };
	enum LightId { PLAY_LIGHT, REVERSE_LIGHT, LIGHTS_LEN };

	struct StartQuantity : ParamQuantity {
		std::string getDisplayValueString() override;
	};
	struct LengthQuantity : ParamQuantity {
		std::string getDisplayValueString() override;
	};
	struct PitchQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%+.2f", 24.f * getValue()); }
	};
	struct SizeQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return seconds(sizeSeconds(getValue())); }
	};
	struct RateQuantity : ParamQuantity {
		std::string getDisplayValueString() override;
	};
	struct TravelQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float speed = travelSpeed(getValue());
			return speed == 0.f ? "standing still" : string::f("%.2f times the sample's speed", speed);
		}
	};
	struct StepsQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			int n = (int) std::round(getValue());
			return n >= NEVER ? "never repeats" : string::f("%d", n);
		}
	};
	struct QualityQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float v = getValue();
			if (v >= 1.f)
				return "clean";
			return string::f("%.1f kHz, %.0f bits", qualityHz(v) / 1000.f, qualityBits(v)) + (qualityAmount(v) < 1.f ? string::f(", %.0f%% of it", 100.f * qualityAmount(v)) : "");
		}
	};
	struct FilterQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float v = getValue(), hz = filterHz(v);
			if (!(hz > 0.f))
				return "off";
			return std::string(v < 0.f ? "low-pass at " : "high-pass at ") + (hz < 1000.f ? string::f("%.0f Hz", hz) : string::f("%.1f kHz", hz / 1000.f));
		}
	};
	struct ResQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.1f", filterQ(getValue())); }
	};
	struct LevelQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float gain = levelGain(getValue());
			if (gain <= 0.f)
				return "-inf";
			return string::f("%.1f", 20.f * std::log10(gain));
		}
	};

	static std::string seconds(float s) { return s < 1.f ? string::f("%.0f ms", s * 1000.f) : string::f("%.2f s", s); }
	static std::string noteName(float hz) {
		static const char* const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
		if (!(hz > 0.f))
			return "";
		int nearest = (int) std::round(12.f * std::log2(hz / 261.6256f));
		int note = ((nearest % 12) + 12) % 12;
		return string::f("%s%d", names[note], 4 + (nearest - note) / 12);
	}

	snaed::Engine engine; // Rack has an Engine of its own
	float rate = 0.f;
	dsp::SchmittTrigger trigIn, clockIn, newIn, restoreIn;
	dsp::BooleanTrigger playButton, newButton, restoreButton, slotButton[SLOTS];

	// The eight selections: under each key, a setting of every knob and
	// switch on the panel but MODE. The panel is the chosen one's; SELECT can
	// have another one play. MODE is the module's, the same for all eight:
	// what a trigger does should be what the panel says, whichever plays.
	enum { KEPT = 22 };
	struct Kept {
		int param;
		const char* name; // in the patch
	};
	static const Kept* kept() {
		static const Kept all[KEPT] = {
			{START_PARAM, "start"}, {LENGTH_PARAM, "length"}, {PITCH_PARAM, "pitch"}, {SNAP_PARAM, "snap"}, {REVERSE_PARAM, "reverse"},
			{SIZE_PARAM, "size"}, {RATE_PARAM, "rate"}, {SCATTER_PARAM, "scatter"}, {SHAPE_PARAM, "shape"}, {EDGE_PARAM, "edge"}, {TRAVEL_PARAM, "travel"}, {RATE_IS_PARAM, "rateIs"},
			{STEPS_PARAM, "steps"}, {SKIP_PARAM, "skip"}, {FLIP_PARAM, "flip"}, {SPREAD_PARAM, "spread"},
			{WEAR_PARAM, "wear"}, {QUALITY_PARAM, "quality"}, {FILTER_PARAM, "filter"}, {RES_PARAM, "resonance"},
			{MIX_PARAM, "mix"}, {LEVEL_PARAM, "level"},
		};
		return all;
	}
	struct Selection {
		float v[KEPT];
	};
	Selection slots[SLOTS];
	Selection blank;         // as a new module has them
	float keptLow[KEPT], keptHigh[KEPT];
	int keptAt[PARAMS_LEN];  // where a control is in a Selection, or -1
	int slot = 0;       // the one the knobs set
	int slotPlayed = 0; // the one that plays
	int slotByVoltage = 0;
	// for the screen: where each begins and ends, in frames
	float slotFrom[SLOTS] = {}, slotTo[SLOTS] = {};
	int slotLooked = 0;
	dsp::PulseGenerator endPulse, grainPulse;
	int lightDivider = 0;

	// from the menu
	int grid = 16;
	int sensitivity = 1;
	bool semitoneSlices = false;
	bool keepCopy = false;

	// The sample. It is read on the UI's thread and handed to the audio
	// thread, which hands the one it was using back to be let go.
	std::mutex handover;
	std::atomic<bool> waiting{false}, returned{false};
	std::shared_ptr<Sample> incoming, outgoing;
	bool incomingKept = false; // it comes with wear to put back
	float incomingWear[PARTS] = {};
	uint32_t incomingGrit = 0;
	std::shared_ptr<Sample> sounding; // the audio thread's

	// for the screen, and the menu (the UI's thread only)
	std::shared_ptr<Sample> shown;
	std::string path, name, problem;
	bool missing = false;
	double problemAt = 0.0;
	std::string keptFrom; // the file the copy kept with the patch was made from
	// for the panel
	int modeShown = SHOT, snapShown = SNAP_OFF, rateIsShown = FREE;
	int snapPlaying = SNAP_OFF; // for the screen, which shows what plays

	Snaed() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<StartQuantity>(START_PARAM, 0.f, 1.f, 0.f, "Start: where playing begins");
		configParam<LengthQuantity>(LENGTH_PARAM, 0.f, 1.f, 1.f, "Length: how much is played");
		configParam<PitchQuantity>(PITCH_PARAM, -1.f, 1.f, 0.f, "Pitch (and speed, as on tape)", " semitones");
		configSwitch(MODE_PARAM, 0.f, MODES - 1, SHOT, "What a trigger does", {"Shot: plays the stretch once", "Gate: plays while the gate is high", "Loop: plays it round and round"});
		configSwitch(SNAP_PARAM, 0.f, SNAPS - 1, SNAP_OFF, "Snap: where the stretch may begin and end", {"Off: anywhere", "Hits: at the hits found in the sample", "Grid: at equal divisions of it"});
		configSwitch(REVERSE_PARAM, 0.f, 1.f, 0.f, "Reverse", {"Off", "On"});
		configButton(PLAY_PARAM, "Play (in Loop, start and stop)");
		configParam<SizeQuantity>(SIZE_PARAM, 0.f, 1.f, 0.5f, "Size: how long each grain is");
		configParam<RateQuantity>(RATE_PARAM, 0.f, 1.f, 0.6157f, "Rate: how often a grain starts");
		configParam(SCATTER_PARAM, 0.f, 1.f, 0.f, "Scatter: how far grains are thrown from where they would be", "%", 0.f, 100.f);
		configParam(SHAPE_PARAM, 0.f, 1.f, 0.5f, "Shape: where a grain is loudest, from its start to its end", "%", 0.f, 100.f);
		configParam(EDGE_PARAM, 0.f, 1.f, 0.f, "Edge: how hard a grain's edges are, from a bell to a box", "%", 0.f, 100.f);
		configParam<TravelQuantity>(TRAVEL_PARAM, -1.f, 1.f, 0.5f, "Travel: how fast the place the grains read from moves");
		configSwitch(RATE_IS_PARAM, 0.f, RATES - 1, FREE, "What RATE is", {"Free: so many grains a second", "Clock: a division of the clock", "Note: the pitch at V/OCT, so the grains sound that note"});
		configParam<StepsQuantity>(STEPS_PARAM, 2.f, NEVER, 8.f, "Steps: how many grains before the pattern repeats");
		getParamQuantity(STEPS_PARAM)->snapEnabled = true;
		configParam(SKIP_PARAM, 0.f, 1.f, 0.f, "Skip: how many steps of the pattern are left out", "%", 0.f, 100.f);
		configParam(FLIP_PARAM, 0.f, 1.f, 0.f, "Flip: how many grains play backwards", "%", 0.f, 100.f);
		configParam(SPREAD_PARAM, 0.f, 1.f, 0.f, "Spread: how far left and right grains are thrown", "%", 0.f, 100.f);
		configButton(NEW_PARAM, "New pattern");
		configParam(WEAR_PARAM, 0.f, 1.f, 0.f, "Wear: how fast playing wears the sample (at nothing, no more is added)", "%", 0.f, 100.f);
		configButton(RESTORE_PARAM, "Restore: the sample as it was loaded");
		configParam(MIX_PARAM, 0.f, 1.f, 0.f, "Mix: from the plain sample to the grains", "%", 0.f, 100.f);
		configParam<LevelQuantity>(LEVEL_PARAM, 0.f, 1.f, 0.75f, "Level", " dB");
		configParam<QualityQuantity>(QUALITY_PARAM, 0.f, 1.f, 1.f, "Quality: the machine the sample is kept in, from an old one with few frames and few bits, to none");
		configParam<FilterQuantity>(FILTER_PARAM, -1.f, 1.f, 0.f, "Filter: a low-pass to the left, a high-pass to the right, none in the middle");
		configParam<ResQuantity>(RES_PARAM, 0.f, 1.f, 0.f, "Resonance: how sharp the filter's corner is (Q)");
		for (int i = 0; i < SLOTS; i++)
			configButton(SLOT_PARAM + i, string::f("Selection %d: its own setting of the panel", i + 1));
		for (int id : {MODE_PARAM, SNAP_PARAM, REVERSE_PARAM, RATE_IS_PARAM, PLAY_PARAM, NEW_PARAM, RESTORE_PARAM})
			getParamQuantity(id)->randomizeEnabled = false;
		for (int i = 0; i < SLOTS; i++)
			getParamQuantity(SLOT_PARAM + i)->randomizeEnabled = false;

		configInput(TRIG_INPUT, "Trigger (in Gate, a gate)");
		configInput(CLOCK_INPUT, "Clock, for RATE in Clock");
		configInput(REVERSE_INPUT, "Reverse gate (turns the button's choice round)");
		configInput(NEW_INPUT, "New pattern trigger");
		configInput(RESTORE_INPUT, "Restore trigger");
		configInput(START_INPUT, "Start CV (10 V = the whole sample)");
		configInput(LENGTH_INPUT, "Length CV (10 V = the whole knob)");
		configInput(VOCT_INPUT, "1 V/oct");
		configInput(SIZE_INPUT, "Size CV (10 V = the whole knob)");
		configInput(RATE_INPUT, "Rate CV (10 V = the whole knob)");
		configInput(SCATTER_INPUT, "Scatter CV (10 V = the whole knob)");
		configInput(WEAR_INPUT, "Wear CV (10 V = the whole knob)");
		configInput(MIX_INPUT, "Mix CV (10 V = the whole knob)");
		configInput(SELECT_INPUT, "Select: which selection plays (0 V the first, 1.25 V for each one after)");
		configInput(QUALITY_INPUT, "Quality CV (10 V = the whole knob)");
		configInput(FILTER_INPUT, "Filter CV (5 V = all the way to one side)");
		configOutput(LEFT_OUTPUT, "Left");
		configOutput(RIGHT_OUTPUT, "Right");
		configOutput(END_OUTPUT, "End: a trigger when the stretch finishes, or goes round");
		configOutput(GRAIN_OUTPUT, "Grain: a trigger as each grain starts");
		configLight(PLAY_LIGHT, "Playing");

		for (int i = 0; i < PARAMS_LEN; i++)
			keptAt[i] = -1;
		for (int k = 0; k < KEPT; k++) {
			const int id = kept()[k].param;
			keptAt[id] = k;
			blank.v[k] = paramQuantities[id]->getDefaultValue();
			keptLow[k] = paramQuantities[id]->getMinValue();
			keptHigh[k] = paramQuantities[id]->getMaxValue();
		}
		for (int i = 0; i < SLOTS; i++)
			slots[i] = blank;

		engine.seed(random::u32());
	}

	// ---- the eight selections

	// One control's value in a selection.
	float of(const Selection& s, int param) const { return s.v[keptAt[param]]; }
	// The panel, into a selection; and a selection, onto the panel.
	void take(Selection& s) {
		for (int k = 0; k < KEPT; k++) {
			const float v = params[kept()[k].param].getValue();
			s.v[k] = std::isfinite(v) ? clamp(v, keptLow[k], keptHigh[k]) : blank.v[k];
		}
	}
	void put(const Selection& s) {
		for (int k = 0; k < KEPT; k++)
			params[kept()[k].param].setValue(s.v[k]);
	}

	// Another key: the panel goes to what was last set under it, which for a
	// key not used before is the panel as a new module has it.
	void choose(int i) {
		i = clamp(i, 0, SLOTS - 1);
		if (i == slot)
			return;
		take(slots[slot]);
		slot = i;
		put(slots[i]);
	}

	void clearSelections() {
		for (int i = 0; i < SLOTS; i++)
			slots[i] = blank;
		slot = slotPlayed = slotByVoltage = 0;
		put(blank);
	}

	Selection selection(int i) {
		i = clamp(i, 0, SLOTS - 1);
		Selection s = slots[i];
		if (i == slot)
			take(s);
		return s;
	}

	// Whether anything has been set under a key.
	bool used(int i) {
		Selection s = selection(i);
		for (int k = 0; k < KEPT; k++)
			if (s.v[k] != blank.v[k])
				return true;
		return false;
	}

	// The chosen selection, under another key as well.
	void copyTo(int i) {
		i = clamp(i, 0, SLOTS - 1);
		if (i != slot)
			slots[i] = selection(slot);
	}

	// ---- the sample (all of this on the UI's thread)

	// Hands a sample (or none) to the audio thread, with wear to put back if there is any.
	void give(std::shared_ptr<Sample> sample, const float* wear = NULL, uint32_t grit = 0) {
		std::lock_guard<std::mutex> lock(handover);
		incoming = sample;
		incomingKept = wear != NULL;
		if (wear) {
			for (int i = 0; i < PARTS; i++)
				incomingWear[i] = wear[i];
			incomingGrit = grit;
		}
		waiting = true;
		shown = sample;
	}

	// Lets go of the sample the audio thread has finished with. Called as the panel is drawn.
	void collect() {
		if (!returned)
			return;
		std::shared_ptr<Sample> done;
		{
			std::lock_guard<std::mutex> lock(handover);
			done.swap(outgoing);
			returned = false;
		}
	}

	static bool read(const std::string& from, std::shared_ptr<Sample>& sample, std::string& why) {
		sample.reset();
		if (!system::isFile(from)) {
			why = "it is not there";
			WARN("Snaed: %s is not there", from.c_str());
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
		std::shared_ptr<Sample> s = std::make_shared<Sample>();
		if (!decode(bytes.data(), bytes.size(), *s, why)) {
			WARN("Snaed: %s was not read: %s", from.c_str(), why.c_str());
			return false;
		}
		INFO("Snaed: read %s", from.c_str());
		sample = s;
		return true;
	}

	// Loads a file. One that cannot be read is refused, and what was loaded stays.
	bool load(const std::string& from) {
		std::shared_ptr<Sample> sample;
		std::string why;
		if (!read(from, sample, why)) {
			problem = system::getFilename(from) + ": " + why;
			problemAt = system::getTime();
			return false;
		}
		path = from;
		name = system::getFilename(from);
		problem.clear();
		missing = false;
		give(sample);
		return true;
	}

	void clear() {
		path.clear();
		name.clear();
		problem.clear();
		missing = false;
		give(std::shared_ptr<Sample>());
	}

	std::string keptCopy() {
		std::string dir = getPatchStorageDirectory();
		if (dir.empty() || path.empty())
			return "";
		return system::join(dir, "sample" + string::lowercase(system::getExtension(path)));
	}

	void onSave(const SaveEvent& e) override {
		if (path.empty())
			return;
		if (keepCopy) {
			createPatchStorageDirectory();
			std::string copy = keptCopy();
			if (!copy.empty() && system::isFile(path) && (keptFrom != path || !system::isFile(copy))) {
				if (system::isFile(copy))
					system::remove(copy);
				if (system::copy(path, copy))
					keptFrom = path;
			}
		}
		else {
			std::string copy = keptCopy();
			if (!copy.empty() && system::isFile(copy))
				system::remove(copy);
			keptFrom.clear();
		}
	}

	void onReset() override {
		engine.reset();
		grid = 16;
		sensitivity = 1;
		semitoneSlices = false;
		keepCopy = false;
		clearSelections();
		clear();
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "path", json_string(path.c_str()));
		json_object_set_new(root, "keepCopy", json_boolean(keepCopy));
		json_object_set_new(root, "grid", json_integer(grid));
		json_object_set_new(root, "sensitivity", json_integer(sensitivity));
		json_object_set_new(root, "semitoneSlices", json_boolean(semitoneSlices));
		json_object_set_new(root, "pattern", json_integer(engine.pattern()));
		json_object_set_new(root, "selection", json_integer(slot));
		json_t* kept = json_array();
		for (int i = 0; i < SLOTS; i++) {
			Selection s = selection(i);
			json_t* one = json_object();
			for (int k = 0; k < KEPT; k++)
				json_object_set_new(one, Snaed::kept()[k].name, json_real(s.v[k]));
			json_array_append_new(kept, one);
		}
		json_object_set_new(root, "selections", kept);
		// the wear, a byte for each part, if there is any
		const float* wear = engine.wear();
		std::vector<uint8_t> bytes(PARTS);
		bool any = false;
		for (int i = 0; i < PARTS; i++) {
			bytes[i] = (uint8_t) clamp((int) std::round(wear[i] * 255.f), 0, 255);
			any = any || bytes[i] > 0;
		}
		if (any && !path.empty()) {
			json_object_set_new(root, "wear", json_string(string::toBase64(bytes).c_str()));
			json_object_set_new(root, "grit", json_integer(engine.grit()));
		}
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* j;
		if ((j = json_object_get(root, "keepCopy")))
			keepCopy = json_boolean_value(j);
		if (json_is_integer(j = json_object_get(root, "grid"))) {
			int n = (int) json_integer_value(j);
			grid = n == 8 || n == 32 ? n : 16;
		}
		if (json_is_integer(j = json_object_get(root, "sensitivity")))
			sensitivity = clamp((int) json_integer_value(j), 0, SENSITIVITIES - 1);
		if ((j = json_object_get(root, "semitoneSlices")))
			semitoneSlices = json_boolean_value(j);
		if (json_is_integer(j = json_object_get(root, "pattern")))
			engine.setPattern((uint32_t) json_integer_value(j));
		// The selections. The panel, which Rack has already set, is the chosen
		// one's. A patch from before there were any has its panel under the
		// first key; one from when a key kept only START and LENGTH has the
		// rest of its panel under every key, as it sounded then. (A MODE saved
		// under a key, from when keys kept that too, is passed over.)
		Selection panel;
		take(panel);
		for (int i = 0; i < SLOTS; i++)
			slots[i] = blank;
		slots[0] = panel;
		slot = slotPlayed = slotByVoltage = 0;
		json_t* saved8 = json_object_get(root, "selections");
		if (json_is_array(saved8)) {
			for (int i = 0; i < SLOTS; i++) {
				json_t* one = json_array_get(saved8, i);
				slots[i] = blank;
				if (json_is_object(one)) {
					for (int k = 0; k < KEPT; k++) {
						json_t* v = json_object_get(one, kept()[k].name);
						if (json_is_number(v) && std::isfinite(json_number_value(v)))
							slots[i].v[k] = clamp((float) json_number_value(v), keptLow[k], keptHigh[k]);
					}
				}
				else if (json_is_array(one) && json_array_size(one) >= 2) {
					slots[i] = panel;
					slots[i].v[keptAt[START_PARAM]] = clamp((float) json_number_value(json_array_get(one, 0)), 0.f, 1.f);
					slots[i].v[keptAt[LENGTH_PARAM]] = clamp((float) json_number_value(json_array_get(one, 1)), 0.f, 1.f);
				}
			}
			if (json_is_integer(j = json_object_get(root, "selection")))
				slot = slotPlayed = clamp((int) json_integer_value(j), 0, SLOTS - 1);
			put(slots[slot]);
		}

		std::string saved = json_is_string(j = json_object_get(root, "path")) ? json_string_value(j) : "";
		if (saved.empty()) {
			clear();
			return;
		}
		path = saved;
		name = system::getFilename(saved);
		problem.clear();
		// the copy kept with the patch, if there is one; otherwise the file where it was
		std::shared_ptr<Sample> sample;
		std::string why, copy = keepCopy ? keptCopy() : "";
		bool ok = false;
		if (!copy.empty() && system::isFile(copy)) {
			ok = read(copy, sample, why);
			if (ok)
				keptFrom = path;
		}
		if (!ok)
			ok = read(saved, sample, why);
		missing = !ok;
		if (!ok) {
			give(std::shared_ptr<Sample>());
			return;
		}
		std::vector<uint8_t> bytes;
		if (json_is_string(j = json_object_get(root, "wear")))
			bytes = string::fromBase64(json_string_value(j));
		if (bytes.size() == (size_t) PARTS) {
			float wear[PARTS];
			for (int i = 0; i < PARTS; i++)
				wear[i] = bytes[i] / 255.f;
			json_t* g = json_object_get(root, "grit");
			give(sample, wear, json_is_integer(g) ? (uint32_t) json_integer_value(g) : 1u);
		}
		else {
			give(sample);
		}
	}

	// ---- the sound

	void process(const ProcessArgs& args) override {
		if (args.sampleRate != rate) {
			rate = args.sampleRate;
			engine.setSampleRate(rate);
		}
		// another sample has been read: take it, and give back the one in use
		if (waiting.load(std::memory_order_relaxed) && handover.try_lock()) {
			outgoing = sounding;
			sounding = incoming;
			incoming.reset();
			engine.setSample(sounding);
			if (incomingKept && sounding) {
				engine.setWear(incomingWear);
				engine.setGrit(incomingGrit);
			}
			incomingKept = false;
			waiting = false;
			returned = true;
			handover.unlock();
		}

		// The keys; and the panel is the chosen selection's.
		for (int i = 0; i < SLOTS; i++)
			if (slotButton[i].process(params[SLOT_PARAM + i].getValue() > 0.5f))
				choose(i);
		take(slots[slot]);
		// With a cable in SELECT its voltage says which plays, an eighth of
		// 10 V each (and a little past an edge before it moves on).
		int played = slot;
		if (inputs[SELECT_INPUT].isConnected()) {
			float x = inputs[SELECT_INPUT].getVoltage() / 1.25f;
			if (!std::isfinite(x))
				x = 0.f;
			if (!(x >= slotByVoltage - 0.08f && x < slotByVoltage + 1.08f))
				slotByVoltage = clamp((int) std::floor(x), 0, SLOTS - 1);
			played = slotByVoltage;
		}
		slotPlayed = played;

		// What plays is that selection's setting of the panel, with the jacks added.
		const Selection& now = slots[played];
		auto at = [&](int param) { return of(now, param); };
		auto knob = [&](int param, int input) { return clamp(at(param) + inputs[input].getVoltage() * 0.1f, 0.f, 1.f); };
		Controls c;
		c.start = at(START_PARAM);
		c.startCv = inputs[START_INPUT].getVoltage();
		c.length = knob(LENGTH_PARAM, LENGTH_INPUT);
		c.snap = clamp((int) std::round(at(SNAP_PARAM)), 0, SNAPS - 1);
		c.grid = grid;
		c.sensitivity = sensitivity;
		c.semitoneSlices = semitoneSlices;
		c.pitch = at(PITCH_PARAM);
		c.voct = inputs[VOCT_INPUT].getVoltage();
		const bool turned = inputs[REVERSE_INPUT].getVoltage() >= 1.f;
		c.reverse = (at(REVERSE_PARAM) > 0.5f) != turned;
		c.mode = clamp((int) std::round(params[MODE_PARAM].getValue()), 0, MODES - 1);
		c.size = knob(SIZE_PARAM, SIZE_INPUT);
		c.rate = knob(RATE_PARAM, RATE_INPUT);
		c.rateIs = clamp((int) std::round(at(RATE_IS_PARAM)), 0, RATES - 1);
		c.shape = at(SHAPE_PARAM);
		c.edge = at(EDGE_PARAM);
		c.travel = at(TRAVEL_PARAM);
		c.scatter = knob(SCATTER_PARAM, SCATTER_INPUT);
		c.steps = clamp((int) std::round(at(STEPS_PARAM)), 2, NEVER);
		c.skip = at(SKIP_PARAM);
		c.flip = at(FLIP_PARAM);
		c.spread = at(SPREAD_PARAM);
		c.wear = knob(WEAR_PARAM, WEAR_INPUT);
		c.mix = knob(MIX_PARAM, MIX_INPUT);
		c.level = at(LEVEL_PARAM);
		c.quality = knob(QUALITY_PARAM, QUALITY_INPUT);
		c.filter = clamp(at(FILTER_PARAM) + inputs[FILTER_INPUT].getVoltage() * 0.2f, -1.f, 1.f);
		c.resonance = at(RES_PARAM);

		// The jack is a trigger, and in Gate a gate. The button is the same by
		// hand; in Loop it starts the loop and stops it.
		const bool held = params[PLAY_PARAM].getValue() > 0.5f;
		const bool jack = trigIn.process(inputs[TRIG_INPUT].getVoltage(), 0.1f, 1.f);
		const bool pressed = playButton.process(held);
		const bool going = engine.playing();
		Frame frame;
		frame.trig = jack || (pressed && !(c.mode == LOOP && going));
		frame.stop = pressed && c.mode == LOOP && going && !jack;
		frame.gate = trigIn.isHigh() || held;
		frame.clock = clockIn.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 1.f);
		const bool newJack = newIn.process(inputs[NEW_INPUT].getVoltage(), 0.1f, 1.f), newPressed = newButton.process(params[NEW_PARAM].getValue() > 0.5f);
		const bool restoreJack = restoreIn.process(inputs[RESTORE_INPUT].getVoltage(), 0.1f, 1.f), restorePressed = restoreButton.process(params[RESTORE_PARAM].getValue() > 0.5f);
		frame.fresh = newJack || newPressed;
		frame.restore = restoreJack || restorePressed;
		engine.process(c, frame);

		outputs[LEFT_OUTPUT].setVoltage(frame.out[0]);
		outputs[RIGHT_OUTPUT].setVoltage(frame.out[1]);
		if (frame.end)
			endPulse.trigger(1e-3f);
		if (frame.grain)
			grainPulse.trigger(1e-3f);
		outputs[END_OUTPUT].setVoltage(endPulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[GRAIN_OUTPUT].setVoltage(grainPulse.process(args.sampleTime) ? 10.f : 0.f);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[PLAY_LIGHT].setBrightness(engine.playing() ? 1.f : 0.f);
			snapPlaying = c.snap;
			// The panel shows the chosen selection, which SELECT may not have playing.
			const Selection& mine = slots[slot];
			lights[REVERSE_LIGHT].setBrightness((of(mine, REVERSE_PARAM) > 0.5f) != turned ? 1.f : 0.f);
			modeShown = c.mode;
			snapShown = clamp((int) std::round(of(mine, SNAP_PARAM)), 0, SNAPS - 1);
			rateIsShown = clamp((int) std::round(of(mine, RATE_IS_PARAM)), 0, RATES - 1);
			// for the screen: where one more of the selections lies
			const int i = slotLooked;
			slotLooked = (slotLooked + 1) % SLOTS;
			Controls one = c;
			one.start = of(slots[i], START_PARAM);
			one.length = of(slots[i], LENGTH_PARAM);
			one.snap = clamp((int) std::round(of(slots[i], SNAP_PARAM)), 0, SNAPS - 1);
			one.startCv = 0.f;
			double from = 0.0, to = 0.0;
			engine.stretchOf(one, from, to);
			slotFrom[i] = (float) from;
			slotTo[i] = (float) to;
		}
	}
};

std::string Snaed::StartQuantity::getDisplayValueString() {
	Snaed* m = dynamic_cast<Snaed*>(module);
	if (m && m->shown)
		return string::f("%.2f s", getValue() * m->shown->seconds());
	return string::f("%.1f%%", 100.f * getValue());
}
std::string Snaed::LengthQuantity::getDisplayValueString() {
	Snaed* m = dynamic_cast<Snaed*>(module);
	if (m && m->shown)
		return getValue() >= 1.f ? "all of it" : seconds(lengthSeconds(getValue(), m->shown->seconds()));
	return string::f("%.1f%%", 100.f * getValue());
}
std::string Snaed::RateQuantity::getDisplayValueString() {
	Snaed* m = dynamic_cast<Snaed*>(module);
	int is = m ? clamp((int) std::round(m->params[RATE_IS_PARAM].getValue()), 0, RATES - 1) : FREE;
	if (is == CLOCK) {
		int beats, grains;
		clockSteps(getValue(), beats, grains);
		return beats > 1 ? string::f("one in %d beats", beats) : (grains > 1 ? string::f("%d to the beat", grains) : "one to the beat");
	}
	if (is == NOTE)
		return noteName(noteHz(getValue(), 0.f)) + " at 0 V";
	float hz = freeHz(getValue());
	return string::f(hz < 10.f ? "%.2f a second" : "%.0f a second", hz);
}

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

// Where things sit, in pixels (the panel is 540 by 380): the screen across
// the top with the eight keys under it, then twelve columns with the same
// rows in each. Knobs in the first two rows, buttons under them, then a row
// of CV jacks, then triggers in and what comes out.
inline float col(int i) { return 27.f + 44.f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 35.f, SCREEN_W = 512.f, SCREEN_H = 53.f;
const float KEYS_Y = 90.f, KEY_H = 11.f, KEY_GAP = 3.f;
const float Y_HEAD = 111.f, Y_A = 145.f, Y_B = 196.f, Y_C = 238.f, Y_JACK = 283.f, ROW_IO = 346.f;
const int C_START = 0, C_LENGTH = 1, C_PITCH = 2, C_SIZE = 3, C_RATE = 4, C_SCATTER = 5, C_STEPS = 6, C_SKIP = 7, C_WEAR = 8, C_QUALITY = 9, C_FILTER = 10, C_OUT = 11;
const float PRINT_STRENGTH = 0.10f; // how visible the background print is, 0 to 1

// A button that steps through a few choices; the name under it says which.
struct StepButton : VCVButton {
	StepButton() { momentary = false; }
	void onChange(const ChangeEvent& e) override {}
};

// One of the eight keys under the screen. Its number is red while its
// selection is the one playing, and pale once something has been set under
// it; its edge is pale while it is the one the knobs set.
struct SlotKey : app::Switch {
	int index = 0;
	SlotKey() { momentary = true; }
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		Snaed* m = dynamic_cast<Snaed*>(module);
		const bool chosen = m ? m->slot == index : index == 0;
		const bool playing = m ? m->slotPlayed == index : index == 0;
		const bool used = m ? m->used(index) : index < 3;
		const float w = box.size.x, h = box.size.y;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.f);
		nvgFillColor(vg, playing ? nvgRGB(0x2c, 0x08, 0x0a) : nvgRGB(0x08, 0x07, 0x07));
		nvgFill(vg);
		nvgStrokeColor(vg, chosen ? nvgRGB(0xd8, 0xd3, 0xc6) : nvgRGB(0x3a, 0x38, 0x32));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		std::shared_ptr<window::Font> mono = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
		if (!mono || mono->handle < 0)
			return;
		nvgFontFaceId(vg, mono->handle);
		nvgFontSize(vg, 8.5f);
		nvgTextLetterSpacing(vg, 0.f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, playing ? nvgRGB(0xe0, 0x1c, 0x26) : (used ? nvgRGB(0xd8, 0xd3, 0xc6) : nvgRGB(0x5c, 0x59, 0x52)));
		char digit[2] = {(char) ('1' + index), 0};
		nvgText(vg, w / 2.f, h / 2.f + 0.4f, digit, NULL);
	}
};

// The screen: the whole sample, the stretch that will be played, the other
// selections, the hits, the wear, and where the player and each grain are
// reading. Dragging across it sets START and LENGTH.
struct SnaedScreen : OpaqueWidget {
	Snaed* module = NULL;
	float pressedAt = 0.f, draggedTo = 0.f;

	// what the browser shows, with no module behind it: a made-up loop
	static void pretend(float t, float& low, float& high) {
		static const float hits[] = {0.02f, 0.14f, 0.27f, 0.33f, 0.52f, 0.64f, 0.77f, 0.83f, 0.9f};
		static const float sizes[] = {1.f, 0.35f, 0.8f, 0.3f, 0.95f, 0.4f, 0.75f, 0.35f, 0.5f};
		float size = 0.f;
		for (int i = 0; i < 9; i++)
			if (t >= hits[i])
				size = std::max(size, sizes[i] * std::exp(-(t - hits[i]) * (i % 2 ? 60.f : 22.f)));
		float rough = 0.75f + 0.25f * std::sin(t * 913.f) * std::sin(t * 331.f);
		high = size * rough;
		low = -size * (1.5f - rough);
	}

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);
		if (module)
			module->collect();
		std::shared_ptr<Sample> sample = module ? module->shown : std::shared_ptr<Sample>();
		std::shared_ptr<window::Font> mono = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
		const bool lettered = mono && mono->handle >= 0;

		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		const float left = 4.f, wide = w - 8.f, middle = h / 2.f + 3.f, tall = h / 2.f - 9.f;
		const bool some = !module || (sample && sample->frames > 0);
		if (some) {
			const double frames = sample ? (double) sample->frames : 1.0;
			double from = 0.2 * frames, to = 0.7 * frames;
			if (module)
				module->engine.stretch(from, to);
			const float x0 = left + wide * (float) (from / frames), x1 = left + wide * (float) (to / frames);

			// the wear, a stain behind the sound and a line under it
			if (module) {
				const float* wear = module->engine.wear();
				for (int i = 0; i < PARTS; i += 4) {
					float worn = std::max(std::max(wear[i], wear[i + 1]), std::max(wear[i + 2], wear[i + 3]));
					if (worn <= 0.f)
						continue;
					float x = left + wide * i / PARTS;
					nvgBeginPath(vg);
					nvgRect(vg, x, 1.f, wide * 4.f / PARTS + 0.3f, h - 2.f);
					nvgFillColor(vg, nvgRGBAf(0.55f, 0.06f, 0.08f, 0.32f * worn));
					nvgFill(vg);
					nvgBeginPath(vg);
					nvgRect(vg, x, h - 4.f, wide * 4.f / PARTS + 0.3f, 3.f);
					nvgFillColor(vg, nvgRGBAf(0.88f, 0.11f, 0.15f, worn));
					nvgFill(vg);
				}
			}

			// the sound: dim all along, bright where it will be played
			const int columns = (int) (wide * 2.f);
			const float scale = sample ? 1.f / std::max(0.05f, sample->peak) : 1.f;
			for (int pass = 0; pass < 2; pass++) {
				nvgSave(vg);
				if (pass == 1)
					nvgIntersectScissor(vg, x0, 0.f, std::max(1.f, x1 - x0), h);
				nvgBeginPath(vg);
				for (int side = 0; side < 2; side++) {
					for (int k = 0; k < columns; k++) {
						int i = side == 0 ? k : columns - 1 - k;
						float low, high;
						if (sample) {
							int a = (int) ((int64_t) i * OVERVIEW / columns), b = std::max(a + 1, (int) ((int64_t) (i + 1) * OVERVIEW / columns));
							low = sample->low[a];
							high = sample->high[a];
							for (int n = a + 1; n < b && n < OVERVIEW; n++) {
								low = std::min(low, sample->low[n]);
								high = std::max(high, sample->high[n]);
							}
						}
						else {
							pretend((float) i / columns, low, high);
						}
						float x = left + wide * (i + 0.5f) / columns;
						float y = middle - tall * clamp((side == 0 ? high : low) * scale, -1.f, 1.f) + (side == 0 ? -0.35f : 0.35f);
						if (side == 0 && k == 0)
							nvgMoveTo(vg, x, y);
						else
							nvgLineTo(vg, x, y);
					}
				}
				nvgClosePath(vg);
				nvgFillColor(vg, pass == 0 ? nvgRGB(0x4a, 0x47, 0x40) : bone);
				nvgFill(vg);
				nvgRestore(vg);
			}

			// where the stretch begins and ends
			nvgBeginPath(vg);
			nvgRect(vg, x0 - 0.5f, 9.f, 1.f, h - 10.f);
			nvgRect(vg, x1 - 0.5f, 9.f, 1.f, h - 10.f);
			nvgFillColor(vg, nvgRGBA(0xd8, 0xd3, 0xc6, 0x70));
			nvgFill(vg);

			// The selections: a number where each begins, and for those not
			// playing a faint line there and a short one where it ends.
			for (int i = 0; i < Snaed::SLOTS; i++) {
				const bool playing = module ? i == module->slotPlayed : i == 0;
				if (!playing && !(module ? module->used(i) : i < 3))
					continue;
				static const float pretended[3][2] = {{0.2f, 0.7f}, {0.62f, 0.86f}, {0.05f, 0.16f}};
				float a = module ? (float) (module->slotFrom[i] / frames) : pretended[i][0], b = module ? (float) (module->slotTo[i] / frames) : pretended[i][1];
				float xa = playing ? x0 : left + wide * clamp(a, 0.f, 1.f), xb = left + wide * clamp(b, 0.f, 1.f);
				if (!playing) {
					nvgBeginPath(vg);
					nvgRect(vg, xa - 0.5f, 14.f, 1.f, h - 19.f);
					nvgRect(vg, xb - 0.5f, h - 13.f, 1.f, 8.f);
					nvgRect(vg, xb - 3.5f, h - 6.f, 3.f, 1.f);
					nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 0xa0));
					nvgFill(vg);
				}
				if (lettered) {
					nvgBeginPath(vg);
					nvgRect(vg, xa + 1.f, h - 14.f, 6.f, 9.f);
					nvgFillColor(vg, nvgRGBA(0x04, 0x03, 0x03, 0xd0));
					nvgFill(vg);
					nvgFontFaceId(vg, mono->handle);
					nvgFontSize(vg, 7.5f);
					nvgTextLetterSpacing(vg, 0.f);
					nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
					nvgFillColor(vg, playing ? bone : ash);
					char digit[2] = {(char) ('1' + i), 0};
					nvgText(vg, xa + 2.f, h - 13.5f, digit, NULL);
				}
			}

			// the hits, or the grid: ticks along the top, bright while SNAP goes to them
			int snap = module ? module->snapPlaying : SNAP_HITS;
			nvgBeginPath(vg);
			if (snap == SNAP_GRID && module) {
				for (int i = 1; i < module->grid; i++)
					nvgRect(vg, left + wide * i / module->grid - 0.5f, 9.f, 1.f, 4.f);
			}
			else if (sample) {
				for (uint32_t hit : sample->hits[clamp(module->sensitivity, 0, SENSITIVITIES - 1)])
					nvgRect(vg, left + wide * (float) (hit / frames) - 0.5f, 9.f, 1.f, 4.f);
			}
			else {
				static const float hits[] = {0.14f, 0.27f, 0.33f, 0.52f, 0.64f, 0.77f, 0.83f, 0.9f};
				for (float hit : hits)
					nvgRect(vg, left + wide * hit - 0.5f, 9.f, 1.f, 4.f);
			}
			nvgFillColor(vg, snap == SNAP_OFF ? nvgRGB(0x4a, 0x47, 0x40) : bone);
			nvgFill(vg);

			// the grains, and the player
			float where[MAX_GRAINS];
			int n = 0;
			double head = -1.0;
			if (module) {
				n = module->engine.grains(where, MAX_GRAINS);
				head = module->engine.playhead();
			}
			else {
				static const float pretended[] = {0.34f, 0.41f, 0.455f, 0.58f};
				for (float p : pretended)
					where[n++] = p;
				head = 0.47;
			}
			nvgBeginPath(vg);
			for (int i = 0; i < n; i++) {
				float x = left + wide * clamp((float) (where[i] / frames), 0.f, 1.f);
				nvgRect(vg, x - 0.75f, h - 15.f, 1.5f, 9.f);
			}
			nvgFillColor(vg, blood);
			nvgFill(vg);
			if (head >= 0.0) {
				float x = left + wide * clamp((float) (head / frames), 0.f, 1.f);
				nvgBeginPath(vg);
				nvgRect(vg, x - 0.5f, 9.f, 1.f, h - 10.f);
				nvgFillColor(vg, blood);
				nvgFill(vg);
			}
		}

		// what it is, in small letters along the top
		if (lettered) {
			nvgFontFaceId(vg, mono->handle);
			nvgFontSize(vg, 7.f);
			nvgTextLetterSpacing(vg, 0.3f);
			std::string leftText, rightText;
			NVGcolor leftColor = ash;
			if (!module) {
				leftText = "break.wav";
				rightText = "1.00 s of 2.00 s";
			}
			else if (!module->problem.empty() && system::getTime() - module->problemAt < 6.0) {
				leftText = module->problem;
				leftColor = blood;
			}
			else if (module->missing) {
				leftText = "missing: " + module->name;
				leftColor = blood;
			}
			else if (sample) {
				double from, to;
				module->engine.stretch(from, to);
				leftText = module->name;
				rightText = Snaed::seconds((float) ((to - from) / sample->sampleRate)) + " of " + Snaed::seconds(sample->seconds()) + (sample->cut ? " (cut)" : "");
			}
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
			nvgFillColor(vg, ash);
			float used = rightText.empty() ? 0.f : nvgTextBounds(vg, 0.f, 0.f, rightText.c_str(), NULL, NULL) + 10.f;
			if (!rightText.empty())
				nvgText(vg, w - 5.f, 2.f, rightText.c_str(), NULL);
			nvgSave(vg);
			nvgIntersectScissor(vg, 0.f, 0.f, w - 5.f - used, h);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
			nvgFillColor(vg, leftColor);
			nvgText(vg, 5.f, 2.f, leftText.c_str(), NULL);
			nvgRestore(vg);
			if (module && !some) {
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
				nvgFontSize(vg, 8.f);
				nvgTextLetterSpacing(vg, 1.f);
				nvgFillColor(vg, ash);
				nvgText(vg, w / 2.f, h / 2.f + 3.f, "DROP A SAMPLE HERE, OR LOAD ONE FROM THE MENU", NULL);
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

	// A place across the screen as START, and a width as LENGTH.
	void set(float a, float b, bool both) {
		if (!module || !module->shown || module->shown->frames == 0)
			return;
		const float left = 4.f, wide = box.size.x - 8.f;
		float from = clamp((std::min(a, b) - left) / wide, 0.f, 1.f), to = clamp((std::max(a, b) - left) / wide, 0.f, 1.f);
		module->paramQuantities[Snaed::START_PARAM]->setValue(from);
		if (both) {
			float total = module->shown->seconds();
			module->paramQuantities[Snaed::LENGTH_PARAM]->setValue(lengthKnob((to - from) * total, total));
		}
	}
	void onButton(const ButtonEvent& e) override {
		if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
			pressedAt = draggedTo = e.pos.x;
			set(pressedAt, pressedAt, false);
			e.consume(this);
		}
	}
	void onDragMove(const DragMoveEvent& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT)
			return;
		draggedTo += e.mouseDelta.x / getAbsoluteZoom();
		if (std::fabs(draggedTo - pressedAt) > 2.f)
			set(pressedAt, draggedTo, true);
	}
};

struct SnaedLabels : TransparentWidget {
	Snaed* module = NULL;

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

		// The print behind everything, pale on the black and very faint: at
		// its own shape (1178 by 919), in the middle of the panel, from under
		// the keys to just above the rule over the row of ins and outs.
		std::shared_ptr<window::Image> print = APP->window->loadImage(asset::plugin(pluginInstance, "res/snaed-corn.png"));
		if (print && print->handle >= 0) {
			const float y = KEYS_Y + KEY_H + 3.f, h = 301.f - y, w = h * 1178.f / 919.f;
			const float x = (box.size.x - w) / 2.f;
			nvgBeginPath(vg);
			nvgRect(vg, x, y, w, h);
			nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, print->handle, PRINT_STRENGTH));
			nvgFill(vg);
		}

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 56.f, h = w * ih / iw;
				const float x = 0.5f * (col(C_LENGTH) + col(C_PITCH)) - w / 2.f, y = Y_C + 3.f - h / 2.f;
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
		float end = nvgText(vg, 16.f, 21.f, "SNÆD", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 8.f, 21.f, "SAMPLE MANGLER", NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, box.size.x - 14.f, 21.f, "RASKELD MODULAR", NULL);

		// what each part of the panel is
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.6f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const struct { int from, to; const char* text; } heads[] = {
			{C_START, C_PITCH, "SAMPLE"}, {C_SIZE, C_SCATTER, "GRAINS"}, {C_STEPS, C_SKIP, "PATTERN"}, {C_WEAR, C_QUALITY, "WEAR"}, {C_FILTER, C_OUT, "OUT"},
		};
		for (const auto& h : heads)
			nvgText(vg, 0.5f * (col(h.from) + col(h.to)) + 0.8f, Y_HEAD, h.text, NULL);

		// names, above each control
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		static const struct { int c; float y; const char* text; } names[] = {
			{C_START, Y_A - 23.f, "START"}, {C_LENGTH, Y_A - 23.f, "LENGTH"}, {C_PITCH, Y_A - 23.f, "PITCH"},
			{C_SIZE, Y_A - 23.f, "SIZE"}, {C_RATE, Y_A - 23.f, "RATE"}, {C_SCATTER, Y_A - 23.f, "SCATTER"},
			{C_STEPS, Y_A - 23.f, "STEPS"}, {C_SKIP, Y_A - 23.f, "SKIP"}, {C_WEAR, Y_A - 23.f, "WEAR"}, {C_QUALITY, Y_A - 23.f, "QUALITY"},
			{C_FILTER, Y_A - 23.f, "FILTER"}, {C_OUT, Y_A - 23.f, "MIX"}, {C_FILTER, Y_B - 21.f, "RES"},
			{C_START, Y_B - 21.f, "MODE"}, {C_LENGTH, Y_B - 21.f, "SNAP"}, {C_PITCH, Y_B - 21.f, "REVERSE"},
			{C_SIZE, Y_B - 21.f, "SHAPE"}, {C_RATE, Y_B - 21.f, "EDGE"}, {C_SCATTER, Y_B - 21.f, "TRAVEL"},
			{C_STEPS, Y_B - 21.f, "FLIP"}, {C_SKIP, Y_B - 21.f, "SPREAD"}, {C_WEAR, Y_B - 21.f, "RESTORE"}, {C_OUT, Y_B - 21.f, "LEVEL"},
			{C_START, Y_C - 14.f, "PLAY"}, {C_STEPS, Y_C - 14.f, "NEW"},
			{C_PITCH, Y_JACK - 16.f, "V/OCT"},
			{0, ROW_IO - 17.5f, "TRIG"}, {1, ROW_IO - 17.5f, "CLOCK"}, {2, ROW_IO - 17.5f, "REV"}, {3, ROW_IO - 17.5f, "NEW"}, {5, ROW_IO - 17.5f, "SELECT"},
		};
		for (const auto& n : names)
			nvgText(vg, col(n.c) + 0.75f, n.y, n.text, NULL);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgText(vg, col(4) + 0.4f, ROW_IO - 17.5f, "RESTORE", NULL);

		// The outputs, on their bone plates.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, col(8) + 0.5f, ROW_IO - 17.5f, "END", NULL);
		nvgText(vg, col(9) + 0.5f, ROW_IO - 17.5f, "GRAIN", NULL);
		nvgText(vg, col(10) + 0.5f, ROW_IO - 17.5f, "OUT L", NULL);
		nvgText(vg, col(11) + 0.5f, ROW_IO - 17.5f, "OUT R", NULL);

		// Each of the other jacks is the CV for the knob at the top of its column.
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.2f);
		static const int cvs[] = {C_START, C_LENGTH, C_SIZE, C_RATE, C_SCATTER, C_WEAR, C_QUALITY, C_FILTER, C_OUT};
		for (int c : cvs)
			nvgText(vg, col(c) + 0.6f, Y_JACK - 16.f, "CV", NULL);
		nvgText(vg, col(C_RATE) + 0.6f, Y_C - 14.f, "RATE IS", NULL);

		// What each stepping button is set to, in red under it.
		static const char* const modes[MODES] = {"SHOT", "GATE", "LOOP"};
		static const char* const snaps[SNAPS] = {"OFF", "HITS", "GRID"};
		static const char* const rates[RATES] = {"FREE", "CLOCK", "NOTE"};
		nvgFillColor(vg, blood);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgText(vg, col(C_START) + 0.6f, Y_B + 17.f, modes[clamp(module ? module->modeShown : (int) SHOT, 0, MODES - 1)], NULL);
		nvgText(vg, col(C_LENGTH) + 0.6f, Y_B + 17.f, snaps[clamp(module ? module->snapShown : (int) SNAP_HITS, 0, SNAPS - 1)], NULL);
		nvgText(vg, col(C_RATE) + 0.6f, Y_C + 17.f, rates[clamp(module ? module->rateIsShown : (int) FREE, 0, RATES - 1)], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct SnaedWidget : ModuleWidget {
	SnaedWidget(Snaed* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Snaed.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		SnaedLabels* labels = new SnaedLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		SnaedScreen* screen = new SnaedScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		// the eight keys, under it
		const float keyWide = (SCREEN_W - (Snaed::SLOTS - 1) * KEY_GAP) / Snaed::SLOTS;
		for (int i = 0; i < Snaed::SLOTS; i++) {
			SlotKey* key = createParam<SlotKey>(Vec(SCREEN_X + i * (keyWide + KEY_GAP), KEYS_Y), module, Snaed::SLOT_PARAM + i);
			key->box.size = Vec(keyWide, KEY_H);
			key->index = i;
			addParam(key);
		}

		// the stretch that is played
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_START), Y_A), module, Snaed::START_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_LENGTH), Y_A), module, Snaed::LENGTH_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_PITCH), Y_A), module, Snaed::PITCH_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_START), Y_B), module, Snaed::MODE_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_LENGTH), Y_B), module, Snaed::SNAP_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(C_PITCH), Y_B), module, Snaed::REVERSE_PARAM, Snaed::REVERSE_LIGHT));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TRBloodLight<>>>>(Vec(col(C_START), Y_C), module, Snaed::PLAY_PARAM, Snaed::PLAY_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_START), Y_JACK), module, Snaed::START_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_LENGTH), Y_JACK), module, Snaed::LENGTH_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_PITCH), Y_JACK), module, Snaed::VOCT_INPUT));

		// the grains
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_SIZE), Y_A), module, Snaed::SIZE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_RATE), Y_A), module, Snaed::RATE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_SCATTER), Y_A), module, Snaed::SCATTER_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_SIZE), Y_B), module, Snaed::SHAPE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_RATE), Y_B), module, Snaed::EDGE_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_SCATTER), Y_B), module, Snaed::TRAVEL_PARAM));
		addParam(createParamCentered<StepButton>(Vec(col(C_RATE), Y_C), module, Snaed::RATE_IS_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_SIZE), Y_JACK), module, Snaed::SIZE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_RATE), Y_JACK), module, Snaed::RATE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_SCATTER), Y_JACK), module, Snaed::SCATTER_INPUT));

		// the pattern
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_STEPS), Y_A), module, Snaed::STEPS_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_SKIP), Y_A), module, Snaed::SKIP_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_STEPS), Y_B), module, Snaed::FLIP_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_SKIP), Y_B), module, Snaed::SPREAD_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(col(C_STEPS), Y_C), module, Snaed::NEW_PARAM));

		// wear, and the machine the sample is kept in
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_WEAR), Y_A), module, Snaed::WEAR_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(col(C_WEAR), Y_B), module, Snaed::RESTORE_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_WEAR), Y_JACK), module, Snaed::WEAR_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_QUALITY), Y_A), module, Snaed::QUALITY_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_QUALITY), Y_JACK), module, Snaed::QUALITY_INPUT));

		// out: the filter, then the mix and the level
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_FILTER), Y_A), module, Snaed::FILTER_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_FILTER), Y_B), module, Snaed::RES_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_FILTER), Y_JACK), module, Snaed::FILTER_INPUT));
		addParam(createParamCentered<RoundBlackKnob>(Vec(col(C_OUT), Y_A), module, Snaed::MIX_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(C_OUT), Y_B), module, Snaed::LEVEL_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(C_OUT), Y_JACK), module, Snaed::MIX_INPUT));

		addInput(createInputCentered<PJ301MPort>(Vec(col(0), ROW_IO), module, Snaed::TRIG_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(1), ROW_IO), module, Snaed::CLOCK_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(2), ROW_IO), module, Snaed::REVERSE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(3), ROW_IO), module, Snaed::NEW_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(4), ROW_IO), module, Snaed::RESTORE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(5), ROW_IO), module, Snaed::SELECT_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(8), ROW_IO), module, Snaed::END_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(9), ROW_IO), module, Snaed::GRAIN_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(10), ROW_IO), module, Snaed::LEFT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(11), ROW_IO), module, Snaed::RIGHT_OUTPUT));
	}

	// A file dropped anywhere on the panel is loaded.
	void onPathDrop(const PathDropEvent& e) override {
		Snaed* m = dynamic_cast<Snaed*>(module);
		if (m && !e.paths.empty()) {
			m->load(e.paths[0]);
			e.consume(this);
		}
	}

	void appendContextMenu(Menu* menu) override {
		Snaed* m = dynamic_cast<Snaed*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		if (m->shown) {
			menu->addChild(createMenuLabel(m->name));
			menu->addChild(createMenuLabel(string::f("%s, %.5g kHz, %s, %d hits", Snaed::seconds(m->shown->seconds()).c_str(), m->shown->sampleRate / 1000.f,
				m->shown->channels > 1 ? "stereo" : "mono", (int) m->shown->hits[clamp(m->sensitivity, 0, SENSITIVITIES - 1)].size())));
		}
		else if (m->missing) {
			menu->addChild(createMenuLabel("Missing: " + m->path));
		}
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
		menu->addChild(createMenuItem("Take the sample out", "", [=]() { m->clear(); }, !m->shown && !m->missing));
		menu->addChild(createBoolPtrMenuItem("Keep a copy of the file with the patch", "", &m->keepCopy));
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Hits: how readily a rise counts", {"Only the sharpest", "Middling", "Readily"},
			[=]() { return m->sensitivity; }, [=](int i) { m->sensitivity = clamp(i, 0, SENSITIVITIES - 1); }));
		menu->addChild(createIndexSubmenuItem("Grid: divisions of the sample", {"8", "16", "32"},
			[=]() { return m->grid == 8 ? 0 : (m->grid == 32 ? 2 : 1); }, [=](int i) { m->grid = i == 0 ? 8 : (i == 2 ? 32 : 16); }));
		menu->addChild(createBoolPtrMenuItem("START's CV picks slices, a semitone each (with SNAP on)", "", &m->semitoneSlices));
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("Copy this selection to", "", [=](Menu* sub) {
			for (int i = 0; i < Snaed::SLOTS; i++)
				sub->addChild(createMenuItem(string::f("Key %d", i + 1), m->used(i) ? "in use" : "", [=]() { m->copyTo(i); }, i == m->slot));
		}));
		menu->addChild(createMenuItem("Clear the eight selections", "", [=]() { m->clearSelections(); }));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: drive process() directly and log what came
	// out, to snaed-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Snaed* m = dynamic_cast<Snaed*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("snaed-selftest.log").c_str(), "w");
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

		// A file to play: two seconds of A at 440 Hz, 16 bits, one channel, with a click a second in.
		auto bytes16 = [](std::vector<uint8_t>& b, uint32_t v, int n) {
			for (int i = 0; i < n; i++)
				b.push_back((v >> (8 * i)) & 255);
		};
		auto wav = [&](double hz, int frames) {
			std::vector<uint8_t> b = {'R', 'I', 'F', 'F'};
			bytes16(b, 36 + 2 * frames, 4);
			for (char ch : std::string("WAVEfmt "))
				b.push_back(ch);
			bytes16(b, 16, 4);
			bytes16(b, 1, 2);
			bytes16(b, 1, 2);
			bytes16(b, 48000, 4);
			bytes16(b, 96000, 4);
			bytes16(b, 2, 2);
			bytes16(b, 16, 2);
			for (char ch : std::string("data"))
				b.push_back(ch);
			bytes16(b, 2 * frames, 4);
			for (int i = 0; i < frames; i++) {
				double v = 0.5 * std::sin(2.0 * PI * hz * i / 48000.0) * (i >= 48000 ? 1.0 : 0.2);
				bytes16(b, (uint32_t) (int32_t) std::lround(v * 32767.0), 2);
			}
			return b;
		};
		const std::string file = asset::user("snaed-selftest.wav"), other = asset::user("snaed-selftest-2.wav"), bad = asset::user("snaed-selftest-bad.wav");
		system::writeFile(file, wav(440.0, 96000));
		system::writeFile(other, wav(220.0, 48000));
		system::writeFile(bad, std::vector<uint8_t>(5000, 0x41));

		// Nothing is plugged in, so the jacks have to be told they are.
		auto plug = [&](int input, float volts) {
			m->inputs[input].channels = 1;
			m->inputs[input].setVoltage(volts);
		};
		auto unplug = [&](int input) {
			m->inputs[input].setVoltage(0.f);
			m->inputs[input].channels = 0;
		};
		auto set = [&](int param, float v) { m->params[param].setValue(v); };
		std::vector<float> left, right;
		int ends = 0, grains = 0;
		// Runs for a while; a trigger at TRIG on the first sample if asked.
		auto play = [&](int samples, bool trig = false) {
			left.clear();
			right.clear();
			ends = grains = 0;
			bool endWas = false, grainWas = false;
			for (int i = 0; i < samples; i++) {
				if (trig)
					plug(Snaed::TRIG_INPUT, i < 48 ? 10.f : 0.f);
				m->process(args);
				args.frame++;
				left.push_back(m->outputs[Snaed::LEFT_OUTPUT].getVoltage());
				right.push_back(m->outputs[Snaed::RIGHT_OUTPUT].getVoltage());
				bool end = m->outputs[Snaed::END_OUTPUT].getVoltage() > 5.f, grain = m->outputs[Snaed::GRAIN_OUTPUT].getVoltage() > 5.f;
				ends += end && !endWas;
				grains += grain && !grainWas;
				endWas = end;
				grainWas = grain;
			}
			if (trig)
				unplug(Snaed::TRIG_INPUT);
		};
		auto sizeAt = [&](const std::vector<float>& x, double hz, size_t from = 0) {
			double re = 0, im = 0;
			for (size_t i = from; i < x.size(); i++) {
				re += x[i] * std::cos(2.0 * PI * hz * i / 48000.0);
				im += x[i] * std::sin(2.0 * PI * hz * i / 48000.0);
			}
			return 2.0 * std::sqrt(re * re + im * im) / std::max<size_t>(1, x.size() - from);
		};
		auto most = [](const std::vector<float>& x, size_t from = 0) {
			float top = 0.f;
			for (size_t i = from; i < x.size(); i++)
				top = std::max(top, std::fabs(x[i]));
			return top;
		};
		auto fresh = [&]() {
			for (int i = 0; i < Snaed::PARAMS_LEN; i++)
				m->params[i].setValue(m->paramQuantities[i]->getDefaultValue());
			for (int i = 0; i < Snaed::INPUTS_LEN; i++)
				unplug(i);
			m->clearSelections();
			m->engine.reset();
			m->engine.restore();
			play(64);
		};
		auto worn = [&]() {
			float top = 0.f;
			for (int i = 0; i < PARTS; i++)
				top = std::max(top, m->engine.wear()[i]);
			return top;
		};

		check(m->paramQuantities[Snaed::LENGTH_PARAM]->getDefaultValue() == 1.f && m->paramQuantities[Snaed::MIX_PARAM]->getDefaultValue() == 0.f, "a new one plays the whole sample, plain");
		check(m->paramQuantities[Snaed::SIZE_PARAM]->getDisplayValueString() == "100 ms" && m->paramQuantities[Snaed::RATE_PARAM]->getDisplayValueString() == "20 a second",
			"SIZE starts at 100 ms and RATE at 20 a second (" + m->paramQuantities[Snaed::SIZE_PARAM]->getDisplayValueString() + ", " + m->paramQuantities[Snaed::RATE_PARAM]->getDisplayValueString() + ")");
		check(m->paramQuantities[Snaed::STEPS_PARAM]->getDisplayValueString() == "8" && m->paramQuantities[Snaed::TRAVEL_PARAM]->getDisplayValueString().substr(0, 4) == "1.00", "STEPS at 8, TRAVEL at the sample's speed");
		check(m->paramQuantities[Snaed::LEVEL_PARAM]->getDisplayValueString() == "0.0", "LEVEL at 0 dB");
		check(m->paramQuantities[Snaed::QUALITY_PARAM]->getDisplayValueString() == "clean" && m->paramQuantities[Snaed::FILTER_PARAM]->getDisplayValueString() == "off", "QUALITY clean and FILTER off");

		// With no sample.
		fresh();
		play(4800, true);
		check(most(left) == 0.f && !m->shown, "with no sample a trigger gives silence");

		// A file that is not a sound file is refused.
		check(!m->load(bad) && !m->problem.empty() && !m->shown, "a file that is not sound is refused, with a reason (" + m->problem + ")");
		check(!m->load(asset::user("snaed-no-such-file.wav")) && m->problem.find("not there") != std::string::npos, "so is one that is not there");

		// Loading.
		check(m->load(file) && m->shown && m->shown->frames == 96000 && m->shown->channels == 1 && m->name == "snaed-selftest.wav" && m->problem.empty(), "a WAV loads: two seconds, one channel");
		play(64);
		check(m->sounding == m->shown && !m->waiting, "and is handed to the audio thread");
		check(m->shown->hits[1].size() == 1 && std::abs((int) m->shown->hits[1][0] - 48000) < 240, string::f("its one hit is found (%d)", (int) m->shown->hits[1].size()));
		check(m->paramQuantities[Snaed::LENGTH_PARAM]->getDisplayValueString() == "all of it", "LENGTH reads all of it");
		check(!m->load(bad) && m->shown && m->shown->frames == 96000 && m->name == "snaed-selftest.wav", "a refused file leaves the loaded one where it was");
		m->problem.clear();

		// TRIG plays it.
		fresh();
		play(96000 + 4800, true);
		check(std::fabs(sizeAt(std::vector<float>(left.begin() + 48000, left.begin() + 96000), 440.0) - 2.5) < 0.01, string::f("TRIG plays it: 440 Hz at 2.5 V in its second half (%.3f V)", sizeAt(std::vector<float>(left.begin() + 48000, left.begin() + 96000), 440.0)));
		check(left == right && most(left, 96000 + 200) == 0.f && ends == 1, "both outputs carry it, it ends, and END fires once");
		check(m->lights[Snaed::PLAY_LIGHT].getBrightness() == 0.f, "the light goes out");

		// V/OCT and PITCH.
		plug(Snaed::VOCT_INPUT, 1.f);
		play(48000, true);
		check(sizeAt(left, 880.0, 24000 + 600) > 2.4, "1 V at V/OCT: an octave up");
		unplug(Snaed::VOCT_INPUT);
		set(Snaed::PITCH_PARAM, -0.5f);
		play(96000, true);
		check(sizeAt(left, 220.0, 0) > 0.4 && m->paramQuantities[Snaed::PITCH_PARAM]->getDisplayValueString() == "-12.00", "PITCH half way down: an octave lower");

		// The button, and the three modes.
		fresh();
		set(Snaed::PLAY_PARAM, 1.f);
		play(4800);
		set(Snaed::PLAY_PARAM, 0.f);
		play(4800);
		check(m->engine.playing() && most(left) > 0.3f && m->lights[Snaed::PLAY_LIGHT].getBrightness() == 1.f, "PLAY starts it, and it goes on when the button is let go (SHOT)");
		fresh();
		set(Snaed::MODE_PARAM, GATE);
		set(Snaed::PLAY_PARAM, 1.f);
		play(4800);
		bool held = m->engine.playing();
		set(Snaed::PLAY_PARAM, 0.f);
		play(4800);
		check(held && !m->engine.playing() && most(left, 200) == 0.f && m->modeShown == GATE, "GATE: it plays while the button is held");
		plug(Snaed::TRIG_INPUT, 10.f);
		play(4800);
		held = m->engine.playing();
		m->inputs[Snaed::TRIG_INPUT].setVoltage(0.f);
		play(4800);
		check(held && !m->engine.playing(), "and while the jack is high");
		unplug(Snaed::TRIG_INPUT);
		fresh();
		set(Snaed::MODE_PARAM, LOOP);
		set(Snaed::LENGTH_PARAM, lengthKnob(0.25f, 2.f));
		set(Snaed::PLAY_PARAM, 1.f);
		play(480);
		set(Snaed::PLAY_PARAM, 0.f);
		play(48000);
		check(m->engine.playing() && ends == 4, string::f("LOOP: PLAY starts it and it goes round (%d times in a second)", ends));
		set(Snaed::PLAY_PARAM, 1.f);
		play(480);
		set(Snaed::PLAY_PARAM, 0.f);
		play(4800);
		check(!m->engine.playing() && most(left, 200) == 0.f, "and PLAY again stops it");

		// START, its CV, SNAP and REVERSE.
		fresh();
		set(Snaed::START_PARAM, 0.25f);
		play(480, true);
		check(std::fabs(m->engine.playhead() - (24000.0 + 480.0)) < 2.0 && m->paramQuantities[Snaed::START_PARAM]->getDisplayValueString() == "0.50 s", "START a quarter up: it plays from half a second in");
		plug(Snaed::START_INPUT, 2.5f);
		play(480, true);
		check(std::fabs(m->engine.playhead() - (48000.0 + 480.0)) < 2.0, "2.5 V at its jack: a quarter of the sample further");
		unplug(Snaed::START_INPUT);
		set(Snaed::SNAP_PARAM, SNAP_HITS);
		set(Snaed::START_PARAM, 0.4f);
		play(480, true);
		check(std::fabs(m->engine.playhead() - (48000.0 + 480.0)) < 300.0 && m->snapShown == SNAP_HITS, "SNAP to hits: START goes to the hit");
		set(Snaed::SNAP_PARAM, SNAP_GRID);
		m->grid = 8;
		set(Snaed::START_PARAM, 0.3f);
		play(480, true);
		check(std::fabs(m->engine.playhead() - (24000.0 + 480.0)) < 2.0, "SNAP to a grid of 8: START at 0.3 is the third division");
		m->semitoneSlices = true;
		set(Snaed::START_PARAM, 0.f);
		plug(Snaed::START_INPUT, 2.f / 12.f);
		play(480, true);
		check(std::fabs(m->engine.playhead() - (24000.0 + 480.0)) < 2.0, "a semitone a slice: two semitones is the third");
		m->semitoneSlices = false;
		m->grid = 16;
		unplug(Snaed::START_INPUT);
		fresh();
		set(Snaed::REVERSE_PARAM, 1.f);
		play(480, true);
		check(std::fabs(m->engine.playhead() - (96000.0 - 1.0 - 480.0)) < 2.0 && m->lights[Snaed::REVERSE_LIGHT].getBrightness() == 1.f, "REVERSE: from the end, backwards");
		plug(Snaed::REVERSE_INPUT, 5.f);
		play(480, true);
		check(std::fabs(m->engine.playhead() - 480.0) < 2.0 && m->lights[Snaed::REVERSE_LIGHT].getBrightness() == 0.f, "a gate at its jack turns that round");
		unplug(Snaed::REVERSE_INPUT);

		// The grains.
		fresh();
		set(Snaed::MODE_PARAM, LOOP);
		set(Snaed::MIX_PARAM, 1.f);
		play(48000, true);
		check(grains >= 19 && grains <= 21 && most(left, 4800) > 0.3f, string::f("MIX to the grains: twenty a second (%d)", grains));
		set(Snaed::MIX_PARAM, 0.f);
		plug(Snaed::MIX_INPUT, 10.f);
		play(48000);
		check(grains >= 19 && grains <= 21, "10 V at the MIX jack does the same");
		unplug(Snaed::MIX_INPUT);
		set(Snaed::MIX_PARAM, 1.f);
		plug(Snaed::RATE_INPUT, 2.f);
		play(48000);
		check(grains > 55 && grains < 80, string::f("2 V at the RATE jack: more of them (%d)", grains));
		unplug(Snaed::RATE_INPUT);
		set(Snaed::RATE_IS_PARAM, CLOCK);
		m->inputs[Snaed::CLOCK_INPUT].channels = 1;
		int counted = 0;
		for (int i = 0; i < 96000; i++) {
			m->inputs[Snaed::CLOCK_INPUT].setVoltage(i % 12000 < 600 ? 10.f : 0.f);
			bool was = m->outputs[Snaed::GRAIN_OUTPUT].getVoltage() > 5.f;
			m->process(args);
			args.frame++;
			if (i >= 48000 && !was && m->outputs[Snaed::GRAIN_OUTPUT].getVoltage() > 5.f)
				counted++;
		}
		unplug(Snaed::CLOCK_INPUT);
		check(counted == 16 && m->rateIsShown == CLOCK && m->paramQuantities[Snaed::RATE_PARAM]->getDisplayValueString() == "4 to the beat", string::f("RATE in CLOCK: four to each beat of the clock (%d in four beats)", counted));
		set(Snaed::RATE_IS_PARAM, NOTE);
		check(m->paramQuantities[Snaed::RATE_PARAM]->getDisplayValueString() == "C4 at 0 V", "in NOTE the knob names its note");
		set(Snaed::RATE_IS_PARAM, FREE);
		set(Snaed::SIZE_PARAM, 0.f);
		plug(Snaed::SIZE_INPUT, 5.f);
		play(48000);
		check(m->paramQuantities[Snaed::SIZE_PARAM]->getDisplayValueString() == "5 ms" && most(left, 4800) > 0.3f, "SIZE and its jack");
		unplug(Snaed::SIZE_INPUT);

		// The pattern.
		fresh();
		uint32_t pattern = m->engine.pattern();
		set(Snaed::NEW_PARAM, 1.f);
		play(64);
		set(Snaed::NEW_PARAM, 0.f);
		play(64);
		check(m->engine.pattern() != pattern, "NEW makes another pattern");
		pattern = m->engine.pattern();
		plug(Snaed::NEW_INPUT, 10.f);
		play(64);
		unplug(Snaed::NEW_INPUT);
		check(m->engine.pattern() != pattern, "so does a trigger at its jack");
		set(Snaed::STEPS_PARAM, (float) NEVER);
		check(m->paramQuantities[Snaed::STEPS_PARAM]->getDisplayValueString() == "never repeats", "STEPS at the top never repeats");
		set(Snaed::MODE_PARAM, LOOP);
		set(Snaed::MIX_PARAM, 1.f);
		set(Snaed::SPREAD_PARAM, 1.f);
		set(Snaed::SCATTER_PARAM, 1.f);
		play(48000, true);
		check(left != right && most(left, 4800) > 0.2f && most(right, 4800) > 0.2f, "SPREAD: the two sides differ");

		// Wear.
		fresh();
		set(Snaed::MODE_PARAM, LOOP);
		set(Snaed::WEAR_PARAM, 1.f);
		play(96000 * 2, true);
		float after = worn();
		check(after > 0.2f && after < 0.3f, string::f("WEAR at full, twice round: a quarter worn (%.3f)", after));
		set(Snaed::WEAR_PARAM, 0.f);
		play(96000);
		check(worn() == after, "WEAR at nothing adds no more");
		plug(Snaed::WEAR_INPUT, 10.f);
		play(96000);
		check(worn() > after + 0.1f, "10 V at its jack wears it again");
		unplug(Snaed::WEAR_INPUT);

		// Saved and loaded: the file, the settings, the pattern and the wear.
		m->grid = 32;
		m->sensitivity = 2;
		m->semitoneSlices = true;
		pattern = m->engine.pattern();
		float before = worn();
		json_t* saved = m->dataToJson();
		m->onReset();
		play(64);
		check(!m->shown && !m->sounding && m->grid == 16 && m->path.empty() && worn() == 0.f, "initialised, the sample is gone and the menu is as it began");
		m->engine.setPattern(12345u);
		m->dataFromJson(saved);
		play(64);
		check(m->shown && m->shown->frames == 96000 && m->sounding == m->shown && m->path == file, "saved and loaded, the file is read again");
		check(m->grid == 32 && m->sensitivity == 2 && m->semitoneSlices && m->engine.pattern() == pattern, "with the menu's choices and the pattern");
		check(std::fabs(worn() - before) < 0.01f, string::f("and the wear (%.3f, it was %.3f)", worn(), before));
		m->semitoneSlices = false;

		// RESTORE.
		set(Snaed::RESTORE_PARAM, 1.f);
		play(64);
		set(Snaed::RESTORE_PARAM, 0.f);
		check(worn() == 0.f, "RESTORE: the sample as it was loaded");
		float all[PARTS];
		for (int i = 0; i < PARTS; i++)
			all[i] = 0.5f;
		m->engine.setWear(all);
		plug(Snaed::RESTORE_INPUT, 10.f);
		play(64);
		unplug(Snaed::RESTORE_INPUT);
		check(worn() == 0.f, "so does a trigger at its jack");

		// A file that has gone.
		json_t* gone = m->dataToJson();
		json_object_set_new(gone, "path", json_string(asset::user("snaed-moved-away.wav").c_str()));
		m->dataFromJson(gone);
		json_decref(gone);
		play(4800, true);
		check(m->missing && !m->shown && m->name == "snaed-moved-away.wav" && most(left) == 0.f, "a patch whose file has gone says so, and is silent");
		m->dataFromJson(saved);
		json_decref(saved);
		play(64);
		check(!m->missing && m->shown, "and one whose file is there loads it");

		// Another sample while playing; and letting go of the old one.
		fresh();
		set(Snaed::MODE_PARAM, LOOP);
		play(4800, true);
		std::weak_ptr<Sample> old = m->shown;
		check(m->load(other), "another file loads while the first plays");
		play(4800);
		m->collect();
		check(old.expired() && !m->engine.playing() && m->sounding->frames == 48000, "the audio thread takes it, stops, and the old one is let go");
		play(48000, true);
		check(sizeAt(left, 220.0) > 0.45 && sizeAt(left, 440.0) < 0.01, "and it is the new one that plays"); // (the file is quiet for its first second)

		// The eight selections.
		auto press = [&](int key) {
			set(Snaed::SLOT_PARAM + key, 1.f);
			play(64);
			set(Snaed::SLOT_PARAM + key, 0.f);
			play(64);
		};
		auto knobs = [&](float start, float length) {
			return std::fabs(m->params[Snaed::START_PARAM].getValue() - start) < 1e-6f && std::fabs(m->params[Snaed::LENGTH_PARAM].getValue() - length) < 1e-6f;
		};
		fresh();
		m->load(file); // the two seconds again
		play(64);
		check(m->slot == 0 && m->slotPlayed == 0 && !m->used(0) && !m->used(7), "a new one is on the first selection, and none has been used");
		const float half = lengthKnob(1.f, 2.f), quarter = lengthKnob(0.5f, 2.f);
		set(Snaed::START_PARAM, 0.25f);
		set(Snaed::LENGTH_PARAM, half);
		play(64);
		press(2);
		check(m->slot == 2 && knobs(0.f, 1.f) && m->used(0) && !m->used(2), "a key not used before starts from the whole sample");
		set(Snaed::START_PARAM, 0.5f);
		set(Snaed::LENGTH_PARAM, quarter);
		play(64);
		press(0);
		check(m->slot == 0 && knobs(0.25f, half), "the first key gives back what was set under it");
		press(2);
		check(m->slot == 2 && knobs(0.5f, quarter) && m->used(2) && !m->used(1), "and the third what was set under that");
		m->engine.reset();
		play(480, true);
		check(std::fabs(m->engine.playhead() - (48000.0 + 480.0)) < 2.0 && m->slotPlayed == 2, "it is the chosen one that plays");
		play(64 * 16);
		check(std::fabs(m->slotFrom[0] - 24000.f) < 2.f && std::fabs(m->slotTo[0] - 72000.f) < 2.f && std::fabs(m->slotFrom[2] - 48000.f) < 2.f && std::fabs(m->slotTo[2] - 72000.f) < 2.f && m->slotFrom[5] == 0.f && m->slotTo[5] == 96000.f,
			string::f("the screen is told where each lies (%.0f to %.0f, %.0f to %.0f)", m->slotFrom[0], m->slotTo[0], m->slotFrom[2], m->slotTo[2]));
		// SELECT
		plug(Snaed::SELECT_INPUT, 0.f);
		play(480, true);
		check(std::fabs(m->engine.playhead() - (24000.0 + 480.0)) < 2.0 && m->slotPlayed == 0 && m->slot == 2 && knobs(0.5f, quarter), "0 V at SELECT: the first plays, and the knobs stay the chosen one's");
		plug(Snaed::SELECT_INPUT, 2.6f);
		play(480, true);
		check(std::fabs(m->engine.playhead() - (48000.0 + 480.0)) < 2.0 && m->slotPlayed == 2, "2.6 V: the third");
		plug(Snaed::SELECT_INPUT, 2.45f);
		play(480, true);
		check(m->slotPlayed == 2, "a little under its edge it stays there");
		plug(Snaed::SELECT_INPUT, 2.3f);
		play(480, true);
		check(m->slotPlayed == 1 && std::fabs(m->engine.playhead() - 480.0) < 2.0, "further under, the second, which is the whole sample");
		plug(Snaed::SELECT_INPUT, 10.f);
		play(480, true);
		check(m->slotPlayed == 7, "10 V: the eighth");
		plug(Snaed::SELECT_INPUT, -4.f);
		play(480, true);
		check(m->slotPlayed == 0, "under 0 V: the first");
		set(Snaed::START_PARAM, 0.75f);
		plug(Snaed::SELECT_INPUT, 2.6f);
		play(480, true);
		check(std::fabs(m->engine.playhead() - (72000.0 + 480.0)) < 2.0, "the knobs still set the chosen one while SELECT has it play");
		plug(Snaed::LENGTH_INPUT, -10.f);
		play(4800, true);
		check(!m->engine.playing() && ends == 1, "LENGTH's CV is added to whichever plays");
		unplug(Snaed::LENGTH_INPUT);
		unplug(Snaed::SELECT_INPUT);
		// saved and loaded
		json_t* keys = m->dataToJson();
		m->clearSelections();
		play(64);
		check(m->slot == 0 && knobs(0.f, 1.f) && !m->used(0) && !m->used(2), "cleared from the menu: all eight are the whole sample again");
		m->dataFromJson(keys);
		json_decref(keys);
		play(64);
		check(m->slot == 2 && knobs(0.75f, quarter) && std::fabs(m->of(m->slots[0], Snaed::START_PARAM) - 0.25f) < 1e-6f && std::fabs(m->of(m->slots[0], Snaed::LENGTH_PARAM) - half) < 1e-6f && !m->used(1), "saved and loaded: the selections, and which was chosen");
		json_t* older = m->dataToJson();
		json_object_del(older, "selections");
		json_object_del(older, "selection");
		m->dataFromJson(older);
		json_decref(older);
		play(64);
		check(m->slot == 0 && knobs(0.75f, quarter) && !m->used(2), "a patch from before there were selections keeps its knobs, under the first key");

		// Each key keeps the whole panel: every knob and switch.
		auto panelIs = [&](const Snaed::Selection& want) {
			for (int k = 0; k < Snaed::KEPT; k++)
				if (std::fabs(m->params[Snaed::kept()[k].param].getValue() - want.v[k]) > 1e-6f)
					return false;
			return true;
		};
		auto isA = [&](int i, const Snaed::Selection& want) {
			Snaed::Selection got = m->selection(i);
			for (int k = 0; k < Snaed::KEPT; k++)
				if (std::fabs(got.v[k] - want.v[k]) > 1e-6f)
					return false;
			return true;
		};
		auto turn = [&](const Snaed::Selection& to) {
			for (int k = 0; k < Snaed::KEPT; k++)
				set(Snaed::kept()[k].param, to.v[k]);
			play(64);
		};
		// two settings unlike a new module's, and unlike each other, in every control (REVERSE has only the one other)
		Snaed::Selection first, third;
		bool unlike = true;
		for (int k = 0; k < Snaed::KEPT; k++) {
			const int id = Snaed::kept()[k].param;
			const float low = m->keptLow[k], wide = m->keptHigh[k] - m->keptLow[k], usual = m->blank.v[k];
			if (id == Snaed::SNAP_PARAM || id == Snaed::RATE_IS_PARAM) {
				first.v[k] = low + std::fmod(usual - low + 1.f, 3.f);
				third.v[k] = low + std::fmod(usual - low + 2.f, 3.f);
			}
			else if (id == Snaed::REVERSE_PARAM) {
				first.v[k] = third.v[k] = 1.f;
			}
			else if (id == Snaed::STEPS_PARAM) {
				first.v[k] = 5.f;
				third.v[k] = 12.f;
			}
			else {
				first.v[k] = low + 0.3f * wide;
				third.v[k] = low + 0.8f * wide;
			}
			unlike = unlike && first.v[k] != usual && third.v[k] != usual && (first.v[k] != third.v[k] || id == Snaed::REVERSE_PARAM);
		}
		int counted22 = 0;
		for (int i = 0; i < Snaed::PARAMS_LEN; i++)
			counted22 += m->keptAt[i] >= 0;
		check(unlike && counted22 == Snaed::KEPT && Snaed::KEPT == 22 && m->keptAt[Snaed::MODE_PARAM] < 0 && m->keptAt[Snaed::PLAY_PARAM] < 0 && m->keptAt[Snaed::NEW_PARAM] < 0 && m->keptAt[Snaed::RESTORE_PARAM] < 0 && m->keptAt[Snaed::SLOT_PARAM] < 0,
			"(a key keeps 22 knobs and switches: all but MODE, and none of the push buttons)");
		fresh();
		m->engine.reset();
		turn(first);
		check(m->used(0) && !m->used(2), "any control turned makes a key a used one");
		press(2);
		check(m->slot == 2 && panelIs(m->blank) && !m->used(2), "a key not used before has the whole panel as a new module has it");
		turn(third);
		press(0);
		check(panelIs(first) && isA(2, third), "the first key gives back every knob and switch set under it");
		press(2);
		check(panelIs(third) && isA(0, first), "and the third its own");
		m->copyTo(5);
		press(5);
		check(m->slot == 5 && panelIs(third) && isA(2, third) && isA(0, first) && !m->used(4), "copied to the sixth key from the menu");
		set(Snaed::FILTER_PARAM, 0.25f);
		play(64);
		check(isA(2, third) && std::fabs(m->selection(5).v[m->keptAt[Snaed::FILTER_PARAM]] - 0.25f) < 1e-6f, "and the copy is its own from then on");
		json_t* whole = m->dataToJson();
		m->clearSelections();
		play(64);
		check(m->slot == 0 && panelIs(m->blank) && !m->used(0) && !m->used(2) && !m->used(5), "cleared: all eight as a new module has them");
		m->dataFromJson(whole);
		play(64);
		check(m->slot == 5 && std::fabs(m->params[Snaed::FILTER_PARAM].getValue() - 0.25f) < 1e-6f && isA(0, first) && isA(2, third) && !m->used(1) && !m->used(7), "saved and loaded: every knob and switch under each key");
		// a patch from when a key kept only START and LENGTH: the rest of its panel goes under every key
		json_t* two = json_array();
		for (int i = 0; i < Snaed::SLOTS; i++)
			json_array_append_new(two, json_pack("[f, f]", i == 0 ? 0.1 : (i == 2 ? 0.5 : 0.0), i == 0 ? 0.9 : (i == 2 ? 0.4 : 1.0)));
		json_object_set_new(whole, "selections", two);
		json_object_set_new(whole, "selection", json_integer(2));
		turn(third);
		m->dataFromJson(whole);
		json_decref(whole);
		play(64);
		{
			Snaed::Selection a = third, b = third, c8 = third;
			a.v[m->keptAt[Snaed::START_PARAM]] = 0.1f;
			a.v[m->keptAt[Snaed::LENGTH_PARAM]] = 0.9f;
			b.v[m->keptAt[Snaed::START_PARAM]] = 0.5f;
			b.v[m->keptAt[Snaed::LENGTH_PARAM]] = 0.4f;
			c8.v[m->keptAt[Snaed::START_PARAM]] = 0.f;
			c8.v[m->keptAt[Snaed::LENGTH_PARAM]] = 1.f;
			check(m->slot == 2 && panelIs(b) && isA(0, a) && isA(7, c8), "a patch from when a key kept two knobs: each key has its two, and the rest as the panel was");
		}

		// And it is the playing selection's panel that is heard. (The second half of the file is 440 Hz at 2.5 V;
		// the voltages at SELECT are the middles of their steps.)
		fresh();
		auto hear = [&]() {
			m->engine.reset();
			play(24000, true);
		};
		const float eighth = lengthKnob(0.25f, 2.f);
		set(Snaed::START_PARAM, 0.5f);
		press(1);
		set(Snaed::START_PARAM, 0.5f);
		set(Snaed::PITCH_PARAM, -0.5f);
		press(2);
		set(Snaed::START_PARAM, 0.5f);
		set(Snaed::FILTER_PARAM, -1.f);
		press(3);
		set(Snaed::START_PARAM, 0.5f);
		set(Snaed::LEVEL_PARAM, 0.f);
		press(4);
		set(Snaed::START_PARAM, 0.5f);
		set(Snaed::LENGTH_PARAM, eighth);
		set(Snaed::REVERSE_PARAM, 1.f);
		play(64);
		press(1);
		hear();
		check(sizeAt(left, 220.0, 2400) > 2.0 && sizeAt(left, 440.0, 2400) < 0.2, string::f("the second key, with PITCH an octave down under it, plays an octave down (%.2f V at 220 Hz)", sizeAt(left, 220.0, 2400)));
		press(0);
		hear();
		check(std::fabs(sizeAt(left, 440.0, 2400) - 2.5) < 0.05, "and the first plays as it is");
		plug(Snaed::SELECT_INPUT, 1.9f);
		hear();
		check(sizeAt(left, 220.0, 2400) > 2.0 && m->slotPlayed == 1 && m->slot == 0 && m->params[Snaed::PITCH_PARAM].getValue() == 0.f, "SELECT has the second play with its own PITCH, and the knob stays the chosen one's");
		plug(Snaed::SELECT_INPUT, 3.1f);
		hear();
		check(sizeAt(left, 440.0, 4800) < 0.05 && m->params[Snaed::FILTER_PARAM].getValue() == 0.f, string::f("the third with its own FILTER (%.3f V)", sizeAt(left, 440.0, 4800)));
		plug(Snaed::SELECT_INPUT, 4.4f);
		hear();
		check(most(left, 100) == 0.f, "the fourth with its own LEVEL");
		plug(Snaed::SELECT_INPUT, 5.6f);
		hear();
		check(!m->engine.playing() && ends == 1 && m->lights[Snaed::REVERSE_LIGHT].getBrightness() == 0.f,
			string::f("the fifth with its own LENGTH and REVERSE, once and no more, while the panel shows the chosen one's (%d ends)", ends));
		// MODE is the module's: what the panel says is what a trigger does, whichever plays.
		set(Snaed::MODE_PARAM, LOOP);
		hear();
		check(m->engine.playing() && ends >= 1 && m->modeShown == LOOP && m->engine.playhead() < 60001.0, string::f("MODE to LOOP with the first key chosen: the fifth, playing, goes round (%d times)", ends));
		press(6);
		check(m->slot == 6 && m->params[Snaed::MODE_PARAM].getValue() == (float) LOOP && m->modeShown == LOOP, "another key leaves MODE where it is");
		set(Snaed::MODE_PARAM, SHOT);
		play(24000);
		check(!m->engine.playing() && m->modeShown == SHOT, "MODE back to SHOT: it stops at the end of the stretch");
		hear();
		play(24000);
		check(!m->engine.playing() && most(left) == 0.f, "and a trigger then plays the stretch once, with nothing after it");
		// a patch saved when keys kept a MODE of their own: with the panel in SHOT, no key loops
		{
			json_t* was = m->dataToJson();
			json_t* each = json_object_get(was, "selections");
			for (int i = 0; i < Snaed::SLOTS; i++)
				json_object_set_new(json_array_get(each, i), "mode", json_real(2.0));
			m->dataFromJson(was);
			json_decref(was);
			play(64);
			hear();
			play(24000);
			check(m->slotPlayed == 4 && !m->engine.playing() && most(left) == 0.f && m->params[Snaed::MODE_PARAM].getValue() == (float) SHOT, "a patch whose keys were saved in LOOP: the panel says SHOT, and it plays once");
		}
		press(0);
		plug(Snaed::SELECT_INPUT, 0.f);
		set(Snaed::PITCH_PARAM, 0.5f);
		hear();
		check(sizeAt(left, 880.0, 2400) > 2.0, "a knob turned still sets the chosen one, heard when SELECT comes back to it");
		unplug(Snaed::SELECT_INPUT);
		m->engine.reset();

		// QUALITY, the filter, and their jacks. (The second half of the file, which is the loud half.)
		auto again = [&]() {
			m->engine.reset();
			play(24000, true);
		};
		auto same = [&](const std::vector<float>& x) {
			int n = 0;
			for (size_t i = 1001; i < x.size(); i++)
				n += x[i] == x[i - 1];
			return (double) n / (x.size() - 1001);
		};
		fresh();
		set(Snaed::START_PARAM, 0.5f);
		again();
		const std::vector<float> clean = left;
		check(std::fabs(sizeAt(clean, 440.0, 2400) - 2.5) < 0.02, "(the second half of the file is 440 Hz at 2.5 V)");
		set(Snaed::QUALITY_PARAM, 0.4f);
		again();
		check(m->paramQuantities[Snaed::QUALITY_PARAM]->getDisplayValueString() == "6.0 kHz, 8 bits" && std::fabs(same(left) - 0.75) < 0.02 && sizeAt(left, 440.0, 2400) > 2.3 && left == right,
			string::f("QUALITY at 0.4: 6 kHz and 8 bits, each frame held for 8 samples (%.3f), the note still there", same(left)));
		plug(Snaed::QUALITY_INPUT, 10.f);
		again();
		check(left == clean, "10 V at its jack: clean again, to the sample");
		set(Snaed::QUALITY_PARAM, 1.f);
		plug(Snaed::QUALITY_INPUT, -10.f);
		again();
		check(same(left) > 0.92 && sizeAt(left, 440.0, 2400) > 1.5, string::f("-10 V from the top: the bottom, each frame held for 32 samples (%.3f)", same(left)));
		unplug(Snaed::QUALITY_INPUT);
		set(Snaed::FILTER_PARAM, -1.f);
		again();
		check(sizeAt(left, 440.0, 4800) < 0.05 && m->paramQuantities[Snaed::FILTER_PARAM]->getDisplayValueString() == "low-pass at 30 Hz", string::f("FILTER all the way left: a low-pass at 30 Hz, and the note is gone (%.3f V)", sizeAt(left, 440.0, 4800)));
		plug(Snaed::FILTER_INPUT, 5.f);
		again();
		check(left == clean, "5 V at its jack brings it to the middle: the sample, to the sample");
		plug(Snaed::FILTER_INPUT, 10.f);
		again();
		check(sizeAt(left, 440.0, 4800) < 0.05, string::f("10 V: all the way right, a high-pass at 8 kHz (%.3f V)", sizeAt(left, 440.0, 4800)));
		unplug(Snaed::FILTER_INPUT);
		set(Snaed::FILTER_PARAM, 1.f);
		check(m->paramQuantities[Snaed::FILTER_PARAM]->getDisplayValueString() == "high-pass at 8.0 kHz", "the knob names it");
		set(Snaed::FILTER_PARAM, -0.5f);
		again();
		double flat = sizeAt(left, 440.0, 4800);
		set(Snaed::RES_PARAM, 1.f);
		again();
		check(flat > 2.0 && sizeAt(left, 440.0, 4800) > 1.2 * flat && m->paramQuantities[Snaed::RES_PARAM]->getDisplayValueString() == "12.0", string::f("RES lifts what is near the corner (%.2f V, from %.2f V)", sizeAt(left, 440.0, 4800), flat));

		// LEVEL, and everything at once at another sample rate.
		fresh();
		set(Snaed::LEVEL_PARAM, 0.f);
		play(4800, true);
		check(most(left, 100) == 0.f, "LEVEL at nothing is silence");
		fresh();
		args.sampleRate = 96000.f;
		args.sampleTime = 1.f / 96000.f;
		for (int i = 0; i < Snaed::PARAMS_LEN; i++)
			m->params[i].setValue(m->paramQuantities[i]->getMaxValue());
		set(Snaed::MIX_PARAM, 0.5f);
		set(Snaed::STEPS_PARAM, 5.f);
		set(Snaed::SKIP_PARAM, 0.2f);
		set(Snaed::PLAY_PARAM, 0.f);
		set(Snaed::QUALITY_PARAM, 0.5f);
		set(Snaed::FILTER_PARAM, -0.5f);
		for (int i = 0; i < Snaed::SLOTS; i++)
			set(Snaed::SLOT_PARAM + i, 0.f);
		set(Snaed::START_PARAM, 0.f);
		plug(Snaed::VOCT_INPUT, -1.f);
		play(96000, true);
		bool sound = true;
		for (size_t i = 0; i < left.size(); i++)
			sound = sound && std::isfinite(left[i]) && std::isfinite(right[i]);
		check(sound && most(left) <= CEILING && most(right) <= CEILING && most(left, 9600) > 0.1f, "everything at full at 96 kHz: what comes out is sound and inside the ceiling");
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;

		// Put everything back as it was found.
		fresh();
		m->onReset();
		m->process(args);
		m->collect();
		system::remove(file);
		system::remove(other);
		system::remove(bad);
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelSnaed = createModel<Snaed, SnaedWidget>("Snaed");
