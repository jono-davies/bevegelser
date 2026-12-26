// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Brosnian: a looper whose loop dies. What is recorded goes round, and each
// time round the tape sheds a little of its oxide, at the same weak places
// every time, until what is left is gaps and then nothing. What it still
// holds comes out of one pair of jacks and what it has let go out of
// another; how much is left, what is under the head, a hole, the loop
// coming round and its being gone are voltages and gates.
//
// The engine (src/brosnian/) has no Rack code and is tested in
// test/test_brosnian.cpp. This file is the controls, the screen, and the
// keeping of the tape with the patch.
#include "plugin.hpp"
#include "brosnian/Looper.hpp"
#include "recorder/Stilk.hpp"
#include "sampler/SampleFile.hpp"
#include <osdialog.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

const char TAPE_FILE[] = "tape.wav";   // the sound, in the patch's own folder
const char OXIDE_FILE[] = "oxide.bin"; // and how worn it is
const char OXIDE_MARK[8] = {'B', 'R', 'O', 'S', 'N', 'I', 'A', 'N'};
const float VOLTS = stilk::FULL_SCALE; // volts for a sample of 1 in a file

// A jack is high from 1 V and low again at 0.1 V.
bool up(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

// How worn a tape is, as it is kept beside the tape.
struct Worn {
	float rate = 0.f;
	int length = 0, count = 0;
	long passes = 0;
	std::vector<float> oxide, grain, level;
};

bool writeWorn(const std::string& path, const Worn& w) {
	FILE* f = std::fopen(path.c_str(), "wb");
	if (!f)
		return false;
	const uint32_t version = 1;
	const int32_t length = w.length, count = w.count;
	const int64_t passes = w.passes;
	bool ok = std::fwrite(OXIDE_MARK, 1, 8, f) == 8;
	ok = ok && std::fwrite(&version, 4, 1, f) == 1;
	ok = ok && std::fwrite(&w.rate, 4, 1, f) == 1;
	ok = ok && std::fwrite(&length, 4, 1, f) == 1;
	ok = ok && std::fwrite(&count, 4, 1, f) == 1;
	ok = ok && std::fwrite(&passes, 8, 1, f) == 1;
	ok = ok && std::fwrite(w.oxide.data(), 4, count, f) == (size_t) count;
	ok = ok && std::fwrite(w.grain.data(), 4, count, f) == (size_t) count;
	ok = ok && std::fwrite(w.level.data(), 4, count, f) == (size_t) count;
	return std::fclose(f) == 0 && ok;
}

bool readWorn(const std::string& path, Worn& w) {
	FILE* f = std::fopen(path.c_str(), "rb");
	if (!f)
		return false;
	char mark[8];
	uint32_t version = 0;
	int32_t length = 0, count = 0;
	int64_t passes = 0;
	bool ok = std::fread(mark, 1, 8, f) == 8 && std::memcmp(mark, OXIDE_MARK, 8) == 0;
	ok = ok && std::fread(&version, 4, 1, f) == 1 && version == 1;
	ok = ok && std::fread(&w.rate, 4, 1, f) == 1;
	ok = ok && std::fread(&length, 4, 1, f) == 1;
	ok = ok && std::fread(&count, 4, 1, f) == 1;
	ok = ok && std::fread(&passes, 8, 1, f) == 1;
	ok = ok && length > 0 && count > 0 && count <= brosnian::MOST_FLAKES && std::isfinite(w.rate);
	if (ok) {
		w.oxide.resize(count);
		w.grain.resize(count);
		w.level.resize(count);
		ok = std::fread(w.oxide.data(), 4, count, f) == (size_t) count;
		ok = ok && std::fread(w.grain.data(), 4, count, f) == (size_t) count;
		ok = ok && std::fread(w.level.data(), 4, count, f) == (size_t) count;
	}
	std::fclose(f);
	w.length = length;
	w.count = count;
	w.passes = (long) std::max<int64_t>(0, passes);
	return ok;
}

// A file written beside where it is to go and then put there, so that what
// was there is never left half replaced.
bool putInPlace(const std::string& made, const std::string& path) {
	if (system::rename(made, path))
		return true;
	if (system::isFile(path))
		system::remove(path);
	if (system::rename(made, path))
		return true;
	system::remove(made);
	return false;
}

bool writeSound(const std::string& path, const float* l, const float* r, int frames, float rate) {
	stilk::WavWriter file;
	if (!file.open(path, 2, (int) std::lround(rate), 32))
		return false;
	const int BLOCK = 4096;
	std::vector<float> both(2 * BLOCK);
	bool ok = true;
	for (int at = 0; at < frames && ok; at += BLOCK) {
		const int n = std::min(BLOCK, frames - at);
		for (int i = 0; i < n; i++) {
			both[2 * i] = l[at + i];
			both[2 * i + 1] = r[at + i];
		}
		ok = file.write(both.data(), (size_t) n);
	}
	return file.close() && ok;
}

} // namespace

struct Brosnian : Module {
	enum ParamId {
		WEAR_PARAM, FIRST_PARAM, SPREAD_PARAM, DUST_PARAM, SPEED_PARAM,
		REC_PARAM, DUB_PARAM, MEND_PARAM, KEEP_PARAM, REVERSE_PARAM,
		LENGTH_PARAM, THRU_PARAM,
		WOW_PARAM,
		DRAG_PARAM, HEADS_PARAM, APART_PARAM, PART_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		IN_L_INPUT, IN_R_INPUT,
		WEAR_INPUT, FIRST_INPUT, SPREAD_INPUT, SPEED_INPUT,
		REC_INPUT, DUB_INPUT, MEND_INPUT, KEEP_INPUT, REVERSE_INPUT,
		WOW_INPUT,
		DRAG_INPUT, CLOCK_INPUT,
		INPUTS_LEN
	};
	enum OutputId { OUT_L_OUTPUT, OUT_R_OUTPUT, SHED_L_OUTPUT, SHED_R_OUTPUT, LEFT_OUTPUT, HEAD_OUTPUT, GAP_OUTPUT, END_OUTPUT, GONE_OUTPUT, OUTPUTS_LEN };
	enum LightId { REC_LIGHT, DUB_LIGHT, MEND_LIGHT, KEEP_LIGHT, REVERSE_LIGHT, LIGHTS_LEN };

	struct WearQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float passes = brosnian::passesOf(getValue());
			return passes > 0.f ? string::f(passes < 20.f ? "%.1f" : "%.0f", passes) : "never";
		}
		std::string getUnit() override { return brosnian::passesOf(getValue()) > 0.f ? " passes" : ""; }
	};
	struct FirstQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.48f)
				return string::f("the quiet parts, %.0f%%", 100.f * (1.f - 2.f * v));
			if (v > 0.52f)
				return string::f("the loud parts, %.0f%%", 100.f * (2.f * v - 1.f));
			return "by the tape's grain";
		}
	};
	struct SpeedQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.3g", std::pow(2.f, getValue())); }
	};
	// How far it is from one head to the next, on the loop that is there.
	struct ApartQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Brosnian* m = dynamic_cast<Brosnian*>(module);
			const float v = getValue();
			if (!m || !m->looper.playing() || m->looper.length() <= 0 || m->looper.rate() <= 0.f)
				return v >= 1.f ? "evenly round the loop" : string::f("%.0f%% of the way from 20 ms to evenly round the loop", 100.f * v);
			const int heads = std::max(2, (int) std::lround(m->params[HEADS_PARAM].getValue()));
			const double even = m->looper.length() / (double) m->looper.rate() / heads, nearest = std::min(even, (double) brosnian::NEAREST);
			const double seconds = nearest * std::pow(even / nearest, (double) v);
			const std::string far = seconds < 1.0 ? string::f("%.0f ms", 1000.0 * seconds) : string::f("%.2f s", seconds);
			return v >= 1.f ? far + ", evenly round the loop" : far;
		}
	};

	brosnian::Looper looper;
	brosnian::Controls controls;
	brosnian::Sound sound;

	// The tape goes between the threads whole. A loop read from a file waits
	// in `pending` for the audio thread, which leaves the tape that was on in
	// `spent` to be freed elsewhere. `handover` is held by whoever, off the
	// audio thread, is reading the tape's memory or changing it; the audio
	// thread only ever tries it, and only where the memory changes hands.
	std::mutex handover;
	std::atomic<brosnian::Reel*> pending{NULL}, spent{NULL};
	std::atomic<bool> clearAsked{false};
	uint32_t savedEdits = 0;
	bool tapeSaved = false;

	bool recButton = false, mendButton = false;
	int recGate = -1, mendGate = -1; // as last seen: -1 before they have been
	int clockGate = -1;
	brosnian::Beat wait;       // a press of REC waiting for its beat
	bool wasRecording = false;
	std::atomic<int> grain{0}; // which grain the tape has: 0 is its own
	bool dubGate = false, keepGate = false, reverseGate = false;
	dsp::PulseGenerator endPulse;
	float mendShown = 0.f;
	int lightDivider = 0;

	Brosnian() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<WearQuantity>(WEAR_PARAM, 0.f, 1.f, 0.5f, "Wear: an ordinary flake of the tape lasts");
		configParam<FirstQuantity>(FIRST_PARAM, 0.f, 1.f, 0.5f, "What goes first");
		configParam(SPREAD_PARAM, 0.f, 1.f, 0.5f, "Spread: from thinning all over to holes that grow", "%", 0.f, 100.f);
		configParam(DUST_PARAM, 0.f, 1.f, 0.25f, "Dust: the noise of the bare places", "%", 0.f, 100.f);
		configParam<SpeedQuantity>(SPEED_PARAM, -1.f, 1.f, 0.f, "Speed", " times");
		configParam(WOW_PARAM, 0.f, 1.f, 0.5f, "Wow and flutter: the tape running untrue, more as it wears", "%", 0.f, 100.f);
		configParam(DRAG_PARAM, 0.f, 1.f, 0.f, "Drag: worn tape running slow, and catching on the head", "%", 0.f, 100.f);
		configParam(HEADS_PARAM, 1.f, 4.f, 1.f, "Heads on the tape");
		paramQuantities[HEADS_PARAM]->snapEnabled = true;
		configParam<ApartQuantity>(APART_PARAM, 0.f, 1.f, 1.f, "Apart: from one head to the next");
		configParam(PART_PARAM, 0.f, 1.f, 1.f, "Part: how much of what is gone a press of MEND gives back", "%", 0.f, 100.f);
		configButton(REC_PARAM, "Record: a press starts a new tape, a second closes the loop");
		configSwitch(DUB_PARAM, 0.f, 1.f, 0.f, "Dub: what comes in is added to the tape, where there is oxide to take it", {"Off", "On"});
		configButton(MEND_PARAM, "Mend: the oxide given back, as much of it as PART says");
		configSwitch(KEEP_PARAM, 0.f, 1.f, 0.f, "Keep: nothing sheds", {"Off", "On"});
		configSwitch(REVERSE_PARAM, 0.f, 1.f, 0.f, "Reverse", {"As it was recorded", "Backwards"});
		configSwitch(LENGTH_PARAM, 0.f, 1.f, 0.f, "Length of a new recording", {"Free: until REC is pressed again", "Kept: as long as the loop that is there"});
		configSwitch(THRU_PARAM, 0.f, 1.f, 1.f, "Thru: what comes in is also heard at OUT", {"Off", "On"});
		configInput(IN_L_INPUT, "Left");
		configInput(IN_R_INPUT, "Right (takes the left when it has no cable)");
		configInput(WEAR_INPUT, "Wear CV: 0 to 10 V across the knob, added to it. Taken below nothing, the wear runs backwards and the tape comes back");
		configInput(FIRST_INPUT, "First CV: 0 to 10 V across the knob, added to it");
		configInput(SPREAD_INPUT, "Spread CV: 0 to 10 V across the knob, added to it");
		configInput(SPEED_INPUT, "Speed, 1 V/oct, added to the knob: from half speed to double");
		configInput(WOW_INPUT, "Wow CV: 0 to 10 V across the knob, added to it");
		configInput(DRAG_INPUT, "Drag CV: 0 to 10 V across the knob, added to it");
		configInput(CLOCK_INPUT, "Clock: with a cable here a press of REC waits for the next beat, so the loop is whole beats long");
		configInput(REC_INPUT, "Record trigger: does what a press does");
		configInput(DUB_INPUT, "Dub gate: while high, the other way round from the button");
		configInput(MEND_INPUT, "Mend trigger: does what a press does");
		configInput(KEEP_INPUT, "Keep gate: while high, the other way round from the button");
		configInput(REVERSE_INPUT, "Reverse gate: while high, the other way round from the button");
		configOutput(OUT_L_OUTPUT, "What the tape still holds, left");
		configOutput(OUT_R_OUTPUT, "What the tape still holds, right");
		configOutput(SHED_L_OUTPUT, "What the tape has let go, left");
		configOutput(SHED_R_OUTPUT, "What the tape has let go, right");
		configOutput(LEFT_OUTPUT, "How much oxide is left on the whole loop, 0 to 10 V");
		configOutput(HEAD_OUTPUT, "How much oxide is under the head, 0 to 10 V");
		configOutput(GAP_OUTPUT, "Gate: the head is over a hole");
		configOutput(END_OUTPUT, "Trigger: the loop has come round");
		configOutput(GONE_OUTPUT, "Gate: nothing is left");
		configBypass(IN_L_INPUT, OUT_L_OUTPUT);
		configBypass(IN_R_INPUT, OUT_R_OUTPUT);
		// buttons and switches are not thrown about by Randomize: a press of REC is the end of a loop
		for (int p = REC_PARAM; p <= THRU_PARAM; p++)
			paramQuantities[p]->randomizeEnabled = false;
	}

	~Brosnian() {
		delete pending.exchange(NULL);
		delete spent.exchange(NULL);
	}

	void onReset() override {
		clearAsked.store(true);
		recGate = mendGate = clockGate = -1;
		wait = brosnian::Beat();
		grain.store(0);
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "grain", json_integer(grain.load()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		if (json_t* g = json_object_get(root, "grain"))
			grain.store(clamp((int) json_integer_value(g), 0, brosnian::GRAINS - 1));
	}

	// ---- the tape and the rate (these two are called with the engine held still)

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		std::lock_guard<std::mutex> lock(handover);
		looper.setRate(e.sampleRate);
	}

	void onAdd(const AddEvent& e) override {
		const std::string dir = getPatchStorageDirectory();
		if (dir.empty())
			return;
		const std::string tapePath = system::join(dir, TAPE_FILE);
		if (!system::isFile(tapePath))
			return;
		std::lock_guard<std::mutex> lock(handover);
		if (!looper.ready())
			looper.setRate(APP->engine->getSampleRate());
		std::string why;
		int frames = 0;
		float fileRate = 0.f;
		brosnian::Reel* reel = read(tapePath, looper.rate(), why, &frames, &fileRate);
		if (!reel)
			return;
		Worn worn;
		if (readWorn(system::join(dir, OXIDE_FILE), worn) && worn.length == frames && std::lround(worn.rate) == std::lround(fileRate)) {
			reel->count = worn.count;
			reel->oxide.swap(worn.oxide);
			reel->grain.swap(worn.grain);
			reel->level.swap(worn.level);
			reel->passes = worn.passes;
		}
		looper.put(*reel);
		delete reel;
		savedEdits = looper.edits();
		tapeSaved = looper.playing();
	}

	void onSave(const SaveEvent& e) override {
		std::lock_guard<std::mutex> lock(handover);
		delete spent.exchange(NULL);
		const uint32_t edits = looper.edits();
		const brosnian::Tape& tape = looper.theTape();
		const int length = tape.length;
		if (!looper.playing() || length <= 0) {
			// only a closed loop is kept
			const std::string dir = getPatchStorageDirectory();
			if (!dir.empty()) {
				for (const char* name : {TAPE_FILE, OXIDE_FILE}) {
					const std::string path = system::join(dir, name);
					if (system::isFile(path))
						system::remove(path);
				}
			}
			tapeSaved = false;
			return;
		}
		const std::string dir = createPatchStorageDirectory();
		if (dir.empty())
			return;
		const std::string tapePath = system::join(dir, TAPE_FILE), oxidePath = system::join(dir, OXIDE_FILE);
		// the sound, only if it has been recorded on since it was last written
		if (!tapeSaved || edits != savedEdits || !system::isFile(tapePath)) {
			if (writeSound(tapePath + ".new", tape.l.data(), tape.r.data(), length, tape.rate) && putInPlace(tapePath + ".new", tapePath)) {
				savedEdits = edits;
				tapeSaved = true;
			}
		}
		// how worn it is, every time
		Worn worn;
		wornNow(worn);
		worn.length = length;
		if (writeWorn(oxidePath + ".new", worn))
			putInPlace(oxidePath + ".new", oxidePath);
	}

	void wornNow(Worn& worn) {
		const brosnian::Oxide& oxide = looper.theOxide();
		worn.rate = looper.rate();
		worn.length = looper.theTape().length;
		worn.count = oxide.count();
		worn.passes = looper.passes();
		worn.oxide.assign(oxide.oxide(), oxide.oxide() + worn.count);
		worn.grain.assign(oxide.grain(), oxide.grain() + worn.count);
		worn.level.assign(oxide.level(), oxide.level() + worn.count);
	}

	// ---- files (none of this on the audio thread)

	// A reel from a WAV or AIFF file, made for a rate. NULL, with why, if it cannot be.
	static brosnian::Reel* read(const std::string& path, float rate, std::string& why, int* frames = NULL, float* fileRate = NULL, bool* cut = NULL) {
		std::vector<uint8_t> bytes;
		try {
			bytes = system::readFile(path);
		}
		catch (std::exception& e) {
			why = "The file could not be read";
			return NULL;
		}
		snaed::Sample sample;
		if (!snaed::decode(bytes.data(), bytes.size(), sample, why))
			return NULL;
		if (sample.seconds() < brosnian::SHORTEST) {
			why = "Under a tenth of a second";
			return NULL;
		}
		const size_t most = (size_t) std::floor((double) brosnian::LONGEST * sample.sampleRate);
		const int n = (int) std::min(sample.frames, most);
		if (cut)
			*cut = sample.frames > most;
		std::vector<float> l(n), r(n);
		const float* sl = sample.left();
		const float* sr = sample.right();
		for (int i = 0; i < n; i++) {
			l[i] = VOLTS * sl[i];
			r[i] = VOLTS * sr[i];
		}
		if (frames)
			*frames = (int) sample.frames;
		if (fileRate)
			*fileRate = sample.sampleRate;
		return new brosnian::Reel(brosnian::reelOf(l.data(), r.data(), n, sample.sampleRate, rate));
	}

	// A loop from a file, as new tape. It is on once the audio thread has taken it.
	bool loadFile(const std::string& path, std::string& why, bool* cut = NULL) {
		float rate = 0.f;
		{
			std::lock_guard<std::mutex> lock(handover);
			delete spent.exchange(NULL);
			rate = looper.ready() ? looper.rate() : APP->engine->getSampleRate();
		}
		brosnian::Reel* reel = read(path, rate, why, NULL, NULL, cut);
		if (!reel)
			return false;
		std::lock_guard<std::mutex> lock(handover);
		delete pending.exchange(reel);
		return true;
	}

	// The loop to a file: as it was recorded, or as it sounds now.
	bool saveLoop(const std::string& path, bool asHeard, std::string& why) {
		std::vector<float> l, r;
		Worn worn;
		float rate = 0.f;
		{
			std::lock_guard<std::mutex> lock(handover);
			delete spent.exchange(NULL);
			const brosnian::Tape& tape = looper.theTape();
			const int length = tape.length;
			if (!looper.playing() || length <= 0) {
				why = "There is no loop";
				return false;
			}
			l.assign(tape.l.begin(), tape.l.begin() + length);
			r.assign(tape.r.begin(), tape.r.begin() + length);
			rate = tape.rate;
			wornNow(worn);
		}
		if (asHeard) {
			std::vector<float> hl, hr;
			brosnian::heard(l.data(), r.data(), (int) l.size(), rate, worn.count, worn.oxide.data(), hl, hr);
			l.swap(hl);
			r.swap(hr);
		}
		if (l.empty() || !writeSound(path, l.data(), r.data(), (int) l.size(), rate)) {
			why = "The file could not be written";
			return false;
		}
		return true;
	}

	void collect() {
		if (spent.load(std::memory_order_relaxed)) {
			std::lock_guard<std::mutex> lock(handover);
			delete spent.exchange(NULL);
		}
	}

	// ---- the sound

	void quiet() {
		for (int o = 0; o < OUTPUTS_LEN; o++)
			outputs[o].setVoltage(0.f);
	}

	void process(const ProcessArgs& args) override {
		if (!looper.ready() || looper.rate() != args.sampleRate) {
			// the rate is set where the engine says it has changed; this is for when it has not said
			if (!handover.try_lock()) {
				quiet();
				return;
			}
			looper.setRate(args.sampleRate);
			handover.unlock();
		}
		if (pending.load(std::memory_order_relaxed) && !spent.load(std::memory_order_relaxed) && handover.try_lock()) {
			if (brosnian::Reel* reel = pending.exchange(NULL)) {
				if (reel->rate == looper.rate())
					looper.put(*reel);
				spent.store(reel);
			}
			handover.unlock();
		}
		if (clearAsked.load(std::memory_order_relaxed) && clearAsked.exchange(false))
			looper.clear();

		// WEAR taken below nothing by its jack runs backwards
		const float wear = params[WEAR_PARAM].getValue() + inputs[WEAR_INPUT].getVoltage() / 10.f;
		controls.wear = clamp(wear, 0.f, 1.f);
		controls.heal = clamp(-wear, 0.f, 1.f);
		controls.drag = clamp(params[DRAG_PARAM].getValue() + inputs[DRAG_INPUT].getVoltage() / 10.f, 0.f, 1.f);
		controls.heads = clamp((int) std::lround(params[HEADS_PARAM].getValue()), 1, brosnian::MOST_HEADS);
		controls.apart = params[APART_PARAM].getValue();
		controls.grain = grain.load(std::memory_order_relaxed);
		controls.first = clamp(params[FIRST_PARAM].getValue() + inputs[FIRST_INPUT].getVoltage() / 10.f, 0.f, 1.f);
		controls.spread = clamp(params[SPREAD_PARAM].getValue() + inputs[SPREAD_INPUT].getVoltage() / 10.f, 0.f, 1.f);
		controls.dust = params[DUST_PARAM].getValue();
		controls.wow = clamp(params[WOW_PARAM].getValue() + inputs[WOW_INPUT].getVoltage() / 10.f, 0.f, 1.f);
		controls.speed = clamp(params[SPEED_PARAM].getValue() + inputs[SPEED_INPUT].getVoltage(), -1.f, 1.f);
		controls.kept = params[LENGTH_PARAM].getValue() > 0.5f;
		controls.thru = params[THRU_PARAM].getValue() > 0.5f;
		dubGate = up(dubGate, inputs[DUB_INPUT].getVoltage());
		keepGate = up(keepGate, inputs[KEEP_INPUT].getVoltage());
		reverseGate = up(reverseGate, inputs[REVERSE_INPUT].getVoltage());
		controls.dub = (params[DUB_PARAM].getValue() > 0.5f) != dubGate;
		controls.keep = (params[KEEP_PARAM].getValue() > 0.5f) != keepGate;
		controls.reverse = (params[REVERSE_PARAM].getValue() > 0.5f) != reverseGate;

		// REC and MEND: a press, or a rise at the jack. A jack found high when first seen is not a rise.
		bool rec = false, mend = false;
		const bool recNow = params[REC_PARAM].getValue() > 0.5f;
		rec = recNow && !recButton;
		recButton = recNow;
		const bool recHigh = up(recGate > 0, inputs[REC_INPUT].getVoltage());
		rec = rec || (recGate == 0 && recHigh);
		recGate = recHigh;
		const bool mendNow = params[MEND_PARAM].getValue() > 0.5f;
		mend = mendNow && !mendButton;
		mendButton = mendNow;
		const bool mendHigh = up(mendGate > 0, inputs[MEND_INPUT].getVoltage());
		mend = mend || (mendGate == 0 && mendHigh);
		mendGate = mendHigh;
		// with a cable at CLOCK a press of REC waits for its beat
		const bool clocked = inputs[CLOCK_INPUT].isConnected();
		const bool clockHigh = clocked && up(clockGate > 0, inputs[CLOCK_INPUT].getVoltage());
		const bool beat = clockGate == 0 && clockHigh;
		clockGate = clocked ? (int) clockHigh : -1;
		const bool going = looper.recording();
		if (wasRecording && !going)
			wait.drop(); // the tape closed itself: a press waiting to close it has nothing left to do
		if (wait.step(clocked, rec, beat, going, (int) (0.001f * args.sampleRate)))
			looper.rec(controls);
		if (mend) {
			looper.mend(params[PART_PARAM].getValue());
			mendShown = 1.f;
		}

		const float l = inputs[IN_L_INPUT].getVoltageSum();
		const float r = inputs[IN_R_INPUT].isConnected() ? inputs[IN_R_INPUT].getVoltageSum() : l;
		looper.process(controls, l, r, sound);
		wasRecording = looper.recording();
		if (sound.end)
			endPulse.trigger(1e-3f);
		outputs[OUT_L_OUTPUT].setVoltage(sound.outL);
		outputs[OUT_R_OUTPUT].setVoltage(sound.outR);
		outputs[SHED_L_OUTPUT].setVoltage(sound.shedL);
		outputs[SHED_R_OUTPUT].setVoltage(sound.shedR);
		outputs[LEFT_OUTPUT].setVoltage(10.f * sound.left);
		outputs[HEAD_OUTPUT].setVoltage(10.f * sound.head);
		outputs[GAP_OUTPUT].setVoltage(sound.gap ? 10.f : 0.f);
		outputs[END_OUTPUT].setVoltage(endPulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[GONE_OUTPUT].setVoltage(sound.gone ? 10.f : 0.f);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			// REC's light is on while the tape goes on, and blinks while a press waits for its beat
			const bool blink = std::fmod(args.frame * args.sampleTime, 0.25) < 0.125;
			lights[REC_LIGHT].setBrightness(wait.held() ? (blink ? 1.f : 0.f) : (sound.recording ? 1.f : 0.f));
			lights[DUB_LIGHT].setBrightness(controls.dub ? 1.f : 0.f);
			lights[KEEP_LIGHT].setBrightness(controls.keep ? 1.f : 0.f);
			lights[REVERSE_LIGHT].setBrightness(controls.reverse ? 1.f : 0.f);
			lights[MEND_LIGHT].setBrightness(mendShown);
			mendShown = std::max(0.f, mendShown - 64.f * args.sampleTime / 0.15f);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TRBoneLight : TBase {
	TRBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TRBloodLight : TBase {
	TRBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 450 by 380, 30 HP). The screen
// under the title; the seven knobs, with a jack under each but DUST; the
// five buttons, each with its jack beside it, and PART beside MEND; the
// sound and the clock in, the two switches, HEADS and APART; and the nine
// outputs on the plate.
inline float knob(int i) { return 39.f + 62.f * i; }
inline float col(int i) { return 45.f + 72.f * i; }
inline float out(int i) { return 45.f + 45.f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 422.f, SCREEN_H = 66.f;
const float Y_A = 140.f, Y_CV = 176.f, Y_B = 229.f, Y_C = 281.f, ROW = 340.f;
const float IN_L_X = 39.f, IN_R_X = 83.f, CLOCK_X = 127.f, LENGTH_X = 180.f, THRU_X = 240.f, HEADS_X = 300.f, APART_X = 348.f, LOGO_X = 408.f;

struct BrosnianScreen : TransparentWidget {
	Brosnian* module = NULL;
	std::string note; // something to say for a moment (a file that could not be read)
	double noteUntil = 0.0;
	std::vector<float> high, held;

	void say(const std::string& what) {
		note = what;
		noteUntil = system::getTime() + 4.0;
	}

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

		// The strip: a column for each pixel, as tall as the loudest flake in
		// it and as bright as the oxide left on them.
		const int cols = (int) (w - 16.f);
		const float x0 = 8.f, mid = 0.5f * (20.f + h - 5.f), tall = 0.5f * (h - 5.f - 20.f) - 1.f;
		high.assign(cols, 0.f);
		held.assign(cols, 0.f);
		bool recording = false, tape = false;
		float seconds = 0.f, left = 0.f, head = -1.f;
		float behind[brosnian::MOST_HEADS - 1] = {-1.f, -1.f, -1.f}; // the heads after the first
		int grain = 0;
		bool waiting = false;
		long passes = 0;
		if (module) {
			const brosnian::Looper& lp = module->looper;
			const brosnian::Oxide& ox = lp.theOxide();
			recording = lp.recording();
			tape = lp.playing() && lp.length() > 0;
			const int n = std::min(brosnian::MOST_FLAKES, recording ? ox.recorded() : (tape ? ox.count() : 0));
			seconds = lp.rate() > 0.f ? lp.length() / lp.rate() : 0.f;
			if (tape) {
				left = ox.left();
				passes = lp.passes();
				head = (float) (lp.position() / lp.length());
				for (int k = 1; k < lp.heads() && k < brosnian::MOST_HEADS; k++)
					behind[k - 1] = (float) (lp.headAt(k) / lp.length());
			}
			grain = module->grain.load();
			waiting = module->wait.held();
			const float* level = ox.level();
			const float* oxide = ox.oxide();
			float loudest = 0.f;
			for (int i = 0; i < n; i++)
				loudest = std::max(loudest, level[i]);
			for (int c = 0; c < cols && n > 0; c++) {
				const int from = (int) ((long) c * n / cols), to = std::max(from + 1, (int) ((long) (c + 1) * n / cols));
				float most = 0.f, sum = 0.f;
				for (int i = from; i < to && i < n; i++) {
					most = std::max(most, level[i]);
					sum += recording ? 1.f : oxide[i];
				}
				high[c] = loudest > 0.f && most > 0.f ? clamp(1.f + 20.f * std::log10(most / loudest) / brosnian::QUIET, 0.06f, 1.f) : 0.03f;
				held[c] = clamp(sum / (to - from), 0.f, 1.f);
			}
		}
		else {
			// what the browser shows, with no module behind it: a loop part of the way through its dying
			tape = true;
			seconds = 4.27f;
			passes = 37;
			head = 0.31f;
			float sum = 0.f;
			for (int c = 0; c < cols; c++) {
				const float t = (float) c / cols;
				const float beat = std::fmod(t * 8.f, 1.f);
				high[c] = clamp(0.25f + 0.75f * std::exp(-5.f * beat) + 0.1f * std::sin(c * 0.9f), 0.06f, 1.f);
				const float hole = std::max(std::max(1.f - std::fabs(t - 0.22f) / 0.035f, 1.f - std::fabs(t - 0.58f) / 0.06f), 1.f - std::fabs(t - 0.86f) / 0.02f);
				held[c] = clamp(1.f - 2.f * std::max(0.f, hole), 0.f, 1.f);
				sum += held[c];
			}
			left = sum / cols;
		}

		// the tape itself, with or without anything on it
		nvgBeginPath(vg);
		nvgRect(vg, x0, mid - 0.5f, (float) cols, 1.f);
		nvgFillColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgFill(vg);
		if (tape || recording) {
			const NVGcolor ink = recording ? blood : bone;
			const int SHADES = 6;
			for (int s = 1; s <= SHADES; s++) {
				nvgBeginPath(vg);
				bool any = false;
				for (int c = 0; c < cols; c++) {
					if (held[c] < 0.02f)
						continue;
					const int shade = std::min(SHADES, 1 + (int) (held[c] * SHADES));
					if (shade != s)
						continue;
					const float y = std::max(0.5f, tall * high[c]);
					nvgRect(vg, x0 + c, mid - y, 1.f, 2.f * y);
					any = true;
				}
				if (any) {
					nvgFillColor(vg, nvgTransRGBAf(ink, 0.10f + 0.90f * (float) (s - 1) / (SHADES - 1)));
					nvgFill(vg);
				}
			}
		}
		for (int k = 0; k < brosnian::MOST_HEADS - 1 && tape; k++) {
			if (behind[k] < 0.f)
				continue;
			nvgBeginPath(vg);
			nvgRect(vg, x0 + clamp(behind[k], 0.f, 1.f) * (cols - 1), 19.f, 1.f, h - 23.f);
			nvgFillColor(vg, nvgTransRGBAf(blood, 0.45f));
			nvgFill(vg);
		}
		if (head >= 0.f && tape) {
			nvgBeginPath(vg);
			nvgRect(vg, x0 + clamp(head, 0.f, 1.f) * (cols - 1), 19.f, 1.f, h - 23.f);
			nvgFillColor(vg, blood);
			nvgFill(vg);
		}

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 8.4f);
			nvgTextLetterSpacing(vg, 0.5f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			if (!note.empty() && system::getTime() < noteUntil) {
				nvgFillColor(vg, blood);
				nvgText(vg, 8.f, 13.5f, note.c_str(), NULL);
			}
			else if (recording) {
				nvgFillColor(vg, blood);
				nvgText(vg, 8.f, 13.5f, string::f(waiting ? "RECORDING  %.1f s  TO THE BEAT" : "RECORDING  %.1f s", seconds).c_str(), NULL);
			}
			else if (tape) {
				nvgFillColor(vg, bone);
				const float end = nvgText(vg, 8.f, 13.5f, string::f(seconds < 10.f ? "%.2f s" : "%.1f s", seconds).c_str(), NULL);
				nvgFillColor(vg, ash);
				float after = nvgText(vg, end + 12.f, 13.5f, string::f(passes == 1 ? "%ld pass" : "%ld passes", passes).c_str(), NULL);
				// what is not as it was made: another grain, and a press waiting
				nvgFillColor(vg, blood);
				if (grain > 0)
					after = nvgText(vg, after + 12.f, 13.5f, string::f("GRAIN %d", grain + 1).c_str(), NULL);
				if (waiting)
					nvgText(vg, after + 12.f, 13.5f, "REC ON THE BEAT", NULL);
				nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
				nvgFillColor(vg, left < brosnian::GONE_UNDER ? blood : bone);
				nvgText(vg, w - 8.f, 13.5f, left < brosnian::GONE_UNDER ? "GONE" : string::f("%.0f%% left", 100.f * left).c_str(), NULL);
			}
			else {
				nvgFillColor(vg, waiting ? blood : ash);
				nvgText(vg, 8.f, 13.5f, waiting ? "REC ON THE BEAT" : "NO TAPE", NULL);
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

struct BrosnianLabels : TransparentWidget {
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
				const float x = LOGO_X - w / 2.f, y = Y_C - 3.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "BROSNIAN", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "DYING LOOPER", NULL);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const knobs[7] = {"WEAR", "FIRST", "SPREAD", "WOW", "DRAG", "SPEED", "DUST"};
		for (int i = 0; i < 7; i++)
			nvgText(vg, knob(i) + 0.75f, Y_A - 21.f, knobs[i], NULL);
		static const char* const buttons[6] = {"REC", "DUB", "KEEP", "REVERSE", "MEND", "PART"};
		for (int i = 0; i < 6; i++)
			nvgText(vg, col(i) + 0.75f, Y_B - 18.f, buttons[i], NULL);
		nvgText(vg, IN_L_X + 0.75f, Y_C - 17.f, "IN L", NULL);
		nvgText(vg, IN_R_X + 0.75f, Y_C - 17.f, "IN R", NULL);
		nvgText(vg, CLOCK_X + 0.75f, Y_C - 17.f, "CLOCK", NULL);
		nvgText(vg, LENGTH_X + 0.75f, Y_C - 18.f, "LENGTH", NULL);
		nvgText(vg, THRU_X + 0.75f, Y_C - 18.f, "THRU", NULL);
		nvgText(vg, HEADS_X + 0.75f, Y_C - 18.f, "HEADS", NULL);
		nvgText(vg, APART_X + 0.75f, Y_C - 18.f, "APART", NULL);
		// what SPEED's jack is, and the switches' ends
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, knob(5) + 0.5f, Y_CV + 20.f, "V/OCT", NULL);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, LENGTH_X + 2.f, Y_C - 5.f, "KEPT", NULL);
		nvgText(vg, LENGTH_X + 2.f, Y_C + 5.5f, "FREE", NULL);
		nvgText(vg, THRU_X + 2.f, Y_C - 5.f, "ON", NULL);
		nvgText(vg, THRU_X + 2.f, Y_C + 5.5f, "OFF", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const outs[9] = {"OUT L", "OUT R", "SHED L", "SHED R", "LEFT", "HEAD", "GAP", "END", "GONE"};
		for (int i = 0; i < 9; i++)
			nvgText(vg, out(i) + 0.6f, ROW - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct BrosnianWidget : ModuleWidget {
	BrosnianScreen* screen = NULL;

	BrosnianWidget(Brosnian* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Brosnian.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		BrosnianLabels* labels = new BrosnianLabels;
		labels->box.size = box.size;
		addChild(labels);

		screen = new BrosnianScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		static const int knobs[7] = {Brosnian::WEAR_PARAM, Brosnian::FIRST_PARAM, Brosnian::SPREAD_PARAM, Brosnian::WOW_PARAM, Brosnian::DRAG_PARAM, Brosnian::SPEED_PARAM, Brosnian::DUST_PARAM};
		static const int jacks[6] = {Brosnian::WEAR_INPUT, Brosnian::FIRST_INPUT, Brosnian::SPREAD_INPUT, Brosnian::WOW_INPUT, Brosnian::DRAG_INPUT, Brosnian::SPEED_INPUT};
		for (int i = 0; i < 7; i++)
			addParam(createParamCentered<RoundBlackKnob>(Vec(knob(i), Y_A), module, knobs[i]));
		for (int i = 0; i < 6; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(knob(i), Y_CV), module, jacks[i]));

		// the five buttons, each with its jack beside it: REC and MEND are presses, the others stay; and how much MEND gives back
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TRBloodLight<>>>>(Vec(col(0) - 15.f, Y_B), module, Brosnian::REC_PARAM, Brosnian::REC_LIGHT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(1) - 15.f, Y_B), module, Brosnian::DUB_PARAM, Brosnian::DUB_LIGHT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(2) - 15.f, Y_B), module, Brosnian::KEEP_PARAM, Brosnian::KEEP_LIGHT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(3) - 15.f, Y_B), module, Brosnian::REVERSE_PARAM, Brosnian::REVERSE_LIGHT));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(4) - 15.f, Y_B), module, Brosnian::MEND_PARAM, Brosnian::MEND_LIGHT));
		static const int gates[5] = {Brosnian::REC_INPUT, Brosnian::DUB_INPUT, Brosnian::KEEP_INPUT, Brosnian::REVERSE_INPUT, Brosnian::MEND_INPUT};
		for (int i = 0; i < 5; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(col(i) + 13.f, Y_B), module, gates[i]));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(5), Y_B), module, Brosnian::PART_PARAM));

		addInput(createInputCentered<PJ301MPort>(Vec(IN_L_X, Y_C), module, Brosnian::IN_L_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(IN_R_X, Y_C), module, Brosnian::IN_R_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(CLOCK_X, Y_C), module, Brosnian::CLOCK_INPUT));
		addParam(createParamCentered<CKSS>(Vec(LENGTH_X - 10.f, Y_C), module, Brosnian::LENGTH_PARAM));
		addParam(createParamCentered<CKSS>(Vec(THRU_X - 10.f, Y_C), module, Brosnian::THRU_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(HEADS_X, Y_C), module, Brosnian::HEADS_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(APART_X, Y_C), module, Brosnian::APART_PARAM));

		for (int i = 0; i < 9; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(out(i), ROW), module, Brosnian::OUT_L_OUTPUT + i));
	}

	void appendContextMenu(Menu* menu) override {
		Brosnian* m = dynamic_cast<Brosnian*>(module);
		if (!m)
			return;
		BrosnianScreen* shown = screen;
		const bool loop = m->looper.playing() && m->looper.length() > 0;
		menu->addChild(new MenuSeparator);
		if (loop)
			menu->addChild(createMenuLabel(string::f("The loop: %.2f s, %ld passes, %.0f%% left", m->looper.length() / m->looper.rate(), m->looper.passes(), 100.f * m->looper.theOxide().left())));
		else
			menu->addChild(createMenuLabel(m->looper.recording() ? "Recording" : "No tape"));
		menu->addChild(createMenuItem("Load a loop from a file...", "", [=]() {
			osdialog_filters* filters = osdialog_filters_parse("WAV or AIFF:wav,WAV,aif,AIF,aiff,AIFF,aifc,AIFC");
			char* chosen = osdialog_file(OSDIALOG_OPEN, NULL, NULL, filters);
			osdialog_filters_free(filters);
			if (!chosen)
				return;
			std::string why;
			bool cut = false;
			if (!m->loadFile(chosen, why, &cut))
				shown->say(why.empty() ? "The file could not be read" : why);
			else if (cut)
				shown->say("Longer than 60 seconds: the first 60 were taken");
			std::free(chosen);
		}));
		auto save = [=](bool asHeard) {
			osdialog_filters* filters = osdialog_filters_parse("WAV:wav");
			char* chosen = osdialog_file(OSDIALOG_SAVE, NULL, asHeard ? "loop as it sounds.wav" : "loop.wav", filters);
			osdialog_filters_free(filters);
			if (!chosen)
				return;
			std::string path = chosen, why;
			std::free(chosen);
			if (string::lowercase(system::getExtension(path)) != ".wav")
				path += ".wav";
			if (!m->saveLoop(path, asHeard, why))
				shown->say(why);
		};
		menu->addChild(createMenuItem("Save the loop as it was recorded...", "", [=]() { save(false); }, !loop));
		menu->addChild(createMenuItem("Save the loop as it sounds now...", "", [=]() { save(true); }, !loop));
		menu->addChild(createMenuItem("Clear the tape", "", [=]() { m->clearAsked.store(true); }, !loop && !m->looper.recording()));
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Grain: where the tape is weak", {"The tape's own", "2", "3", "4", "5", "6", "7", "8"},
			[=]() { return (size_t) m->grain.load(); },
			[=](size_t i) { m->grain.store((int) i); }));
	}

	void step() override {
		ModuleWidget::step();
		Brosnian* m = dynamic_cast<Brosnian*>(module);
		if (!m)
			return;
		m->collect();
#ifdef MOVEMENTS_SELFTEST
		if (!tested) {
			tested = true;
			selfTest(m);
		}
#endif
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: drive process() directly and log what came
	// out, to brosnian-selftest.log in the Rack user folder.
	bool tested = false;
	void selfTest(Brosnian* m) {
		FILE* log = std::fopen(asset::user("brosnian-selftest.log").c_str(), "w");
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
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		args.frame = 0;
		for (int o = 0; o < Brosnian::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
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
		bool finite = true;
		long ends = 0;
		bool endWas = false;
		long phase = 0;
		bool sine = false; // a 220 Hz sine at IN L while this is set
		auto step = [&]() {
			if (sine)
				m->inputs[Brosnian::IN_L_INPUT].setVoltage(5.f * std::sin(2.0 * M_PI * 220.0 * phase / 48000.0));
			phase++;
			m->process(args);
			args.frame++;
			for (int o = 0; o < Brosnian::OUTPUTS_LEN; o++)
				finite = finite && std::isfinite(volts(o));
			const bool end = volts(Brosnian::END_OUTPUT) > 5.f;
			ends += end && !endWas;
			endWas = end;
		};
		auto run = [&](long n) {
			for (long i = 0; i < n; i++)
				step();
		};
		auto press = [&](int param) {
			set(param, 1.f);
			step();
			set(param, 0.f);
			step();
		};
		auto pass = [&]() {
			const long before = ends;
			for (long i = 0; i < 4000000 && ends == before; i++)
				step();
		};
		auto passes = [&](int n) {
			for (int i = 0; i < n; i++)
				pass();
		};
		auto rms = [&](int output, long n) {
			double sq = 0;
			for (long i = 0; i < n; i++) {
				step();
				sq += (double) volts(output) * volts(output);
			}
			return std::sqrt(sq / n);
		};
		for (int p = 0; p < Brosnian::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Brosnian::INPUTS_LEN; i++)
			unplug(i);
		m->clearAsked.store(true);
		set(Brosnian::WEAR_PARAM, 0.f);
		set(Brosnian::DUST_PARAM, 0.f);
		set(Brosnian::WOW_PARAM, 0.f);
		set(Brosnian::THRU_PARAM, 0.f);

		// ---- no tape
		plug(Brosnian::IN_L_INPUT, 0.f);
		sine = true;
		run(2000);
		check(m->looper.ready() && m->looper.rate() == 48000.f, "the tape has its memory, for the rate the sound is made at");
		bool silent = true;
		for (int o = 0; o < Brosnian::OUTPUTS_LEN; o++)
			silent = silent && volts(o) == 0.f;
		check(silent, "no tape, THRU off: every output at nothing");
		set(Brosnian::THRU_PARAM, 1.f);
		step();
		check(volts(Brosnian::OUT_L_OUTPUT) == m->inputs[Brosnian::IN_L_INPUT].getVoltage() && volts(Brosnian::OUT_R_OUTPUT) == volts(Brosnian::OUT_L_OUTPUT) && volts(Brosnian::SHED_L_OUTPUT) == 0.f,
			"THRU on: what comes in is heard at OUT, the right taking the left with no cable");
		set(Brosnian::THRU_PARAM, 0.f);

		// ---- recording
		press(Brosnian::REC_PARAM);
		run(64);
		check(m->looper.recording() && m->lights[Brosnian::REC_LIGHT].getBrightness() == 1.f && volts(Brosnian::LEFT_OUTPUT) == 10.f && volts(Brosnian::GONE_OUTPUT) == 0.f,
			"a press of REC: recording, its light on, LEFT at 10 V");
		run(24000 - 66);
		press(Brosnian::REC_PARAM);
		check(m->looper.playing() && std::abs(m->looper.length() - 24000) <= 2, string::f("a second press closes the loop (%d samples)", m->looper.length()));
		const int length = m->looper.length();
		sine = false;
		plug(Brosnian::IN_L_INPUT, 0.f);
		ends = 0;
		passes(1);
		const double loud = rms(Brosnian::OUT_L_OUTPUT, length);
		check(std::fabs(loud - 5.0 / std::sqrt(2.0)) < 0.1 && volts(Brosnian::OUT_R_OUTPUT) == volts(Brosnian::OUT_L_OUTPUT), string::f("the loop plays, on both sides (%.2f V rms)", loud));
		check(volts(Brosnian::LEFT_OUTPUT) == 10.f && volts(Brosnian::HEAD_OUTPUT) == 10.f && volts(Brosnian::GAP_OUTPUT) == 0.f && volts(Brosnian::GONE_OUTPUT) == 0.f && volts(Brosnian::SHED_L_OUTPUT) == 0.f,
			"whole tape: LEFT and HEAD at 10 V, no gate high, nothing at SHED");
		// END: once a pass, a millisecond long
		ends = 0;
		long high = 0;
		for (long i = 0; i < 3L * length; i++) {
			step();
			high += volts(Brosnian::END_OUTPUT) > 5.f;
		}
		check(ends == 3 && std::labs(high - 3 * 48) <= 3, string::f("END: a trigger each time round, a millisecond long (%ld in three passes, %ld samples high)", ends, high));

		// ---- WOW, by the knob and by CV: how far a cycle of the 220 Hz loop is from the length it should be
		{
			auto untrue = [&](long n) {
				double worst = 0, lastCross = -1;
				float last = 0.f;
				for (long i = 0; i < n; i++) {
					step();
					const float v = volts(Brosnian::OUT_L_OUTPUT);
					if (last <= 0.f && v > 0.f) {
						const double cross = i - 1 + (double) -last / (v - last);
						const double period = cross - lastCross;
						if (lastCross >= 0 && period > 200 && period < 236)
							worst = std::max(worst, std::fabs(period / (48000.0 / 220.0) - 1.0));
						lastCross = cross;
					}
					last = v;
				}
				return worst;
			};
			run(4800);
			const double none = untrue(3L * length);
			set(Brosnian::WOW_PARAM, 1.f);
			run(24000);
			ends = 0;
			const double full = untrue(3L * length);
			check(none < 1e-4 && full > 0.002 && full < 0.007 && ends == 3, string::f("WOW at nothing: the tape runs true. At full, on new tape, a cycle is out by up to %.2f%%, and the loop still comes round when it did", 100 * full));
			set(Brosnian::WOW_PARAM, 0.f);
			plug(Brosnian::WOW_INPUT, 10.f);
			run(24000);
			const double byJack = untrue(3L * length);
			check(std::fabs(byJack - full) < 0.001, string::f("10 V at WOW's jack is the knob at full (%.2f%%)", 100 * byJack));
			unplug(Brosnian::WOW_INPUT);
			run(48000);
			pass();
		}

		// ---- wearing, by the knob and by CV
		set(Brosnian::SPREAD_PARAM, 0.f);
		passes(3);
		check(volts(Brosnian::LEFT_OUTPUT) == 10.f, "WEAR at nothing: three passes and LEFT is still 10 V");
		plug(Brosnian::WEAR_INPUT, 10.f);
		passes(2);
		const float partly = volts(Brosnian::LEFT_OUTPUT);
		check(partly < 8.f && partly > 2.f, string::f("10 V at WEAR's jack is the knob at full: two passes and LEFT is %.2f V", partly));
		// KEEP by its gate
		plug(Brosnian::KEEP_INPUT, 5.f);
		passes(3);
		check(volts(Brosnian::LEFT_OUTPUT) == partly && m->lights[Brosnian::KEEP_LIGHT].getBrightness() == 1.f, "KEEP's gate high: three passes and nothing has shed; its light is on");
		set(Brosnian::KEEP_PARAM, 1.f);
		passes(1);
		check(volts(Brosnian::LEFT_OUTPUT) < partly, "the gate high and the button on: the other way round, it wears");
		set(Brosnian::KEEP_PARAM, 0.f);
		unplug(Brosnian::KEEP_INPUT);
		// OUT and SHED together are the tape
		{
			double worst = 0;
			for (int i = 0; i < length; i++) {
				float tl, tr;
				m->looper.theTape().read(m->looper.position(), tl, tr);
				step();
				worst = std::max(worst, (double) std::fabs(volts(Brosnian::OUT_L_OUTPUT) + volts(Brosnian::SHED_L_OUTPUT) - tl));
			}
			check(worst < 1e-5, string::f("with DUST at nothing OUT and SHED together are the tape (worst difference %.2g V)", worst));
		}
		passes(8);
		check(volts(Brosnian::GONE_OUTPUT) == 10.f && volts(Brosnian::LEFT_OUTPUT) < 0.2f && volts(Brosnian::GAP_OUTPUT) == 10.f, string::f("worn out: GONE and GAP high, LEFT at %.2f V", volts(Brosnian::LEFT_OUTPUT)));
		const double gone = rms(Brosnian::OUT_L_OUTPUT, length), shed = rms(Brosnian::SHED_L_OUTPUT, length);
		check(gone < 1e-4 && std::fabs(shed - loud) < 0.1, string::f("OUT is silent and SHED is the whole loop (%.4f and %.2f V rms)", gone, shed));
		// DUST
		set(Brosnian::DUST_PARAM, 1.f);
		const double hiss = rms(Brosnian::OUT_L_OUTPUT, length);
		check(hiss > 0.03 && hiss < 0.3, string::f("DUST on bare tape is hiss (%.3f V rms)", hiss));
		set(Brosnian::DUST_PARAM, 0.f);

		// ---- MEND, by its jack and by the button
		unplug(Brosnian::WEAR_INPUT);
		plug(Brosnian::MEND_INPUT, 0.f);
		step();
		plug(Brosnian::MEND_INPUT, 10.f);
		run(200);
		check(volts(Brosnian::LEFT_OUTPUT) == 10.f && volts(Brosnian::GONE_OUTPUT) == 0.f && m->looper.passes() == 0, "a trigger at MEND: the tape is whole, GONE falls, the passes are counted from nothing");
		const double mended = rms(Brosnian::OUT_L_OUTPUT, length);
		check(std::fabs(mended - loud) < 0.1, string::f("and the loop is back as it was (%.2f V rms)", mended));
		unplug(Brosnian::MEND_INPUT);
		plug(Brosnian::WEAR_INPUT, 10.f);
		passes(3);
		unplug(Brosnian::WEAR_INPUT);
		press(Brosnian::MEND_PARAM);
		check(volts(Brosnian::LEFT_OUTPUT) == 10.f, "the MEND button does the same");
		// a jack found high is not a press
		{
			Brosnian* fresh = m;
			fresh->recGate = fresh->mendGate = -1;
			plug(Brosnian::REC_INPUT, 10.f);
			run(100);
			check(m->looper.playing(), "a REC jack found high when first seen is not taken for a press");
			plug(Brosnian::REC_INPUT, 0.f);
			run(10);
		}

		// ---- GONE into MEND, patched round
		plug(Brosnian::WEAR_INPUT, 10.f);
		plug(Brosnian::MEND_INPUT, 0.f);
		{
			int lives = 0;
			bool was = false;
			for (long i = 0; i < 40L * length && lives < 3; i++) {
				plug(Brosnian::MEND_INPUT, volts(Brosnian::GONE_OUTPUT));
				step();
				const bool now = volts(Brosnian::GONE_OUTPUT) > 5.f;
				lives += now && !was;
				was = now;
			}
			check(lives == 3, string::f("GONE into MEND: the loop dies and comes back (%d times in forty passes)", lives));
		}
		unplug(Brosnian::MEND_INPUT);
		unplug(Brosnian::WEAR_INPUT);
		press(Brosnian::MEND_PARAM);

		// ---- SPEED and REVERSE
		passes(1);
		plug(Brosnian::SPEED_INPUT, 1.f);
		pass();
		{
			const long before = ends;
			long n = 0;
			while (ends == before && n < 100000) {
				step();
				n++;
			}
			check(std::labs(n - length / 2) <= 2, string::f("1 V at SPEED's jack: an octave up, the loop round in half the time (%ld samples)", n));
		}
		plug(Brosnian::SPEED_INPUT, -3.f);
		pass();
		{
			const long before = ends;
			long n = 0;
			while (ends == before && n < 200000) {
				step();
				n++;
			}
			check(std::labs(n - 2 * length) <= 2, string::f("it goes no slower than half speed (%ld samples)", n));
		}
		unplug(Brosnian::SPEED_INPUT);
		pass();
		run(1000);
		const double at = m->looper.position();
		plug(Brosnian::REVERSE_INPUT, 10.f);
		run(500);
		check(m->looper.position() < at && m->lights[Brosnian::REVERSE_LIGHT].getBrightness() == 1.f, "REVERSE's gate high: the tape goes the other way, its light on");
		set(Brosnian::REVERSE_PARAM, 1.f);
		const double back = m->looper.position();
		run(500);
		check(m->looper.position() > back, "the gate high and the button on: forwards again");
		set(Brosnian::REVERSE_PARAM, 0.f);
		unplug(Brosnian::REVERSE_INPUT);

		// ---- DUB
		pass();
		run(length / 2);
		const double before = rms(Brosnian::OUT_L_OUTPUT, length);
		plug(Brosnian::DUB_INPUT, 10.f);
		plug(Brosnian::IN_L_INPUT, 3.f);
		run(length);
		unplug(Brosnian::DUB_INPUT);
		plug(Brosnian::IN_L_INPUT, 0.f);
		run(10);
		const double after = rms(Brosnian::OUT_L_OUTPUT, length);
		check(after > before + 0.5, string::f("DUB's gate high for a pass with 3 V coming in: it is on the tape (%.2f V rms, from %.2f)", after, before));

		// ---- LENGTH at KEPT, by the REC jack
		set(Brosnian::LENGTH_PARAM, 1.f);
		plug(Brosnian::REC_INPUT, 0.f);
		step();
		plug(Brosnian::REC_INPUT, 10.f);
		step();
		plug(Brosnian::REC_INPUT, 0.f);
		sine = true;
		long took = 0;
		while (m->looper.recording() && took < 100000) {
			step();
			took++;
		}
		sine = false;
		plug(Brosnian::IN_L_INPUT, 0.f);
		check(m->looper.playing() && m->looper.length() == length && std::labs(took - length) <= 2, string::f("LENGTH at KEPT, a trigger at REC: a new loop of the same length, closed by itself (%ld samples)", took));
		set(Brosnian::LENGTH_PARAM, 0.f);
		unplug(Brosnian::REC_INPUT);

		// ---- kept with the patch
		passes(1);
		plug(Brosnian::WEAR_INPUT, 10.f);
		set(Brosnian::SPREAD_PARAM, 0.6f);
		passes(3);
		unplug(Brosnian::WEAR_INPUT);
		const float leftThen = volts(Brosnian::LEFT_OUTPUT);
		const long passesThen = m->looper.passes();
		const std::string dir = m->createPatchStorageDirectory();
		check(!dir.empty(), "the patch has a folder for this module");
		if (!dir.empty()) {
			const std::string tapePath = system::join(dir, TAPE_FILE), oxidePath = system::join(dir, OXIDE_FILE);
			Module::SaveEvent saving;
			m->onSave(saving);
			check(system::isFile(tapePath) && system::isFile(oxidePath), "at a save the tape and its wear are written there");
			const std::vector<uint8_t> first = system::readFile(tapePath);
			passes(1);
			m->onSave(saving);
			check(m->tapeSaved && system::readFile(tapePath) == first, "saved again with nothing recorded since: the tape is not written again");
			std::vector<float> heardThen;
			pass();
			for (int i = 0; i < length; i++) {
				step();
				heardThen.push_back(volts(Brosnian::OUT_L_OUTPUT));
			}
			m->onSave(saving);
			// as a patch opening would: the tape gone, then read back
			m->looper.clear();
			step();
			check(!m->looper.playing(), "(the tape is cleared)");
			Module::AddEvent adding;
			m->onAdd(adding);
			step();
			check(m->looper.playing() && m->looper.length() == length && m->looper.passes() == passesThen + 3, string::f("opened again: the loop is there, %d samples, its passes counted on", m->looper.length()));
			check(std::fabs(volts(Brosnian::LEFT_OUTPUT) - leftThen) < 1e-3 && leftThen < 9.f, string::f("as worn as it was left (LEFT %.3f V, was %.3f)", volts(Brosnian::LEFT_OUTPUT), leftThen));
			pass();
			double worst = 0;
			for (int i = 0; i < length; i++) {
				step();
				worst = std::max(worst, (double) std::fabs(volts(Brosnian::OUT_L_OUTPUT) - heardThen[i]));
			}
			check(worst < 1e-4, string::f("and sounding as it did (worst difference %.2g V)", worst));
			// a recording under way is not kept
			press(Brosnian::REC_PARAM);
			run(3000);
			m->onSave(saving);
			check(!system::isFile(tapePath) && !system::isFile(oxidePath), "saved while recording: nothing is kept, the old loop having gone");
			run(21000);
			press(Brosnian::REC_PARAM);
			m->onSave(saving);
			check(system::isFile(tapePath), "and once the loop is closed it is");
			system::remove(tapePath);
			system::remove(oxidePath);
		}

		// ---- to a file and back
		{
			const std::string asRecorded = asset::user("brosnian-test-recorded.wav"), asHeard = asset::user("brosnian-test-heard.wav");
			// a loop of a sine, with a hole worn in it
			sine = true;
			press(Brosnian::REC_PARAM);
			run(24000 - 2);
			press(Brosnian::REC_PARAM);
			sine = false;
			plug(Brosnian::IN_L_INPUT, 0.f);
			passes(1);
			plug(Brosnian::WEAR_INPUT, 10.f);
			set(Brosnian::SPREAD_PARAM, 1.f);
			passes(4);
			unplug(Brosnian::WEAR_INPUT);
			const float worn = volts(Brosnian::LEFT_OUTPUT);
			pass();
			const double heardRms = rms(Brosnian::OUT_L_OUTPUT, m->looper.length());
			std::string why;
			const bool wrote = m->saveLoop(asRecorded, false, why) && m->saveLoop(asHeard, true, why);
			check(wrote && system::isFile(asRecorded) && system::isFile(asHeard), "the loop is saved to a file as it was recorded, and as it sounds");
			bool cut = false;
			const bool loaded = m->loadFile(asHeard, why, &cut);
			run(10);
			check(loaded && !cut && m->looper.playing() && m->looper.length() == 24000 && volts(Brosnian::LEFT_OUTPUT) == 10.f && m->looper.passes() == 0, "a loop loaded from a file is new tape, all its oxide");
			pass();
			const double fromHeard = rms(Brosnian::OUT_L_OUTPUT, m->looper.length());
			check(worn < 9.5f && std::fabs(fromHeard - heardRms) < 0.02, string::f("the file of the loop as it sounded is as it sounded (%.3f V rms, was %.3f with LEFT at %.2f V)", fromHeard, heardRms, worn));
			m->loadFile(asRecorded, why);
			run(10);
			pass();
			const double fromRecorded = rms(Brosnian::OUT_L_OUTPUT, m->looper.length());
			check(std::fabs(fromRecorded - 5.0 / std::sqrt(2.0)) < 0.1, string::f("and the file of it as recorded is whole (%.2f V rms)", fromRecorded));
			check(!m->loadFile(asset::user("no-such-file.wav"), why) && !why.empty(), "a file that is not there is refused, with a reason: " + why);
			m->collect();
			check(m->spent.load() == NULL && m->pending.load() == NULL, "the tapes taken off are let go");
			system::remove(asRecorded);
			system::remove(asHeard);
		}

		// ---- another rate
		{
			const int at48 = m->looper.length();
			args.sampleRate = 96000.f;
			args.sampleTime = 1.f / 96000.f;
			run(10);
			check(m->looper.rate() == 96000.f && m->looper.playing() && m->looper.length() == 2 * at48, "at 96 kHz the loop is made again, twice as many samples");
			args.sampleRate = 48000.f;
			args.sampleTime = 1.f / 48000.f;
			run(10);
		}

		// ---- the clock, a part mended, the wear run backwards, drag, heads and grains
		{
			m->onReset();
			run(10);
			for (int p = 0; p < Brosnian::PARAMS_LEN; p++)
				set(p, m->paramQuantities[p]->getDefaultValue());
			for (int i = 0; i < Brosnian::INPUTS_LEN; i++)
				unplug(i);
			set(Brosnian::WEAR_PARAM, 0.f);
			set(Brosnian::DUST_PARAM, 0.f);
			set(Brosnian::WOW_PARAM, 0.f);
			set(Brosnian::THRU_PARAM, 0.f);
			check(m->paramQuantities[Brosnian::DRAG_PARAM]->getDefaultValue() == 0.f && m->paramQuantities[Brosnian::HEADS_PARAM]->getDefaultValue() == 1.f && m->paramQuantities[Brosnian::PART_PARAM]->getDefaultValue() == 1.f && m->grain.load() == 0,
				"what a patch from before does not have is at rest: no drag, one head, MEND gives all back, the tape's own grain");
			plug(Brosnian::IN_L_INPUT, 0.f);
			sine = true;
			// a beat every eighth of a second
			long t = 0;
			plug(Brosnian::CLOCK_INPUT, 0.f);
			auto tick = [&](long n) {
				for (long i = 0; i < n; i++) {
					m->inputs[Brosnian::CLOCK_INPUT].setVoltage(t % 6000 < 10 ? 10.f : 0.f);
					t++;
					step();
				}
			};
			tick(6100);
			set(Brosnian::REC_PARAM, 1.f);
			tick(2);
			set(Brosnian::REC_PARAM, 0.f);
			tick(200);
			check(!m->looper.recording() && m->wait.held(), "with a cable at CLOCK a press of REC waits");
			tick(12001 - t);
			check(m->looper.recording() && m->looper.length() == 1 && !m->wait.held(), string::f("and the tape starts on the next beat (%d samples on, one sample after it)", m->looper.length()));
			tick(8000);
			set(Brosnian::REC_PARAM, 1.f);
			tick(2);
			set(Brosnian::REC_PARAM, 0.f);
			tick(200);
			check(m->looper.recording() && m->wait.held(), "pressed again, it goes on until its beat");
			tick(24001 - t);
			check(m->looper.playing() && m->looper.length() == 12000, string::f("and closes on it: the loop is %d samples, two beats", m->looper.length()));
			tick(600); // the join is made from what goes on coming in
			unplug(Brosnian::CLOCK_INPUT);
			sine = false;
			plug(Brosnian::IN_L_INPUT, 0.f);
			const int length = m->looper.length();
			auto round = [&]() {
				pass();
				const long before = ends;
				long took = 0;
				while (ends == before && took < 4000000) {
					step();
					took++;
				}
				return took;
			};
			check(round() == length, "it comes round in its own length");

			// MEND by a part
			set(Brosnian::WEAR_PARAM, 1.f);
			passes(3);
			set(Brosnian::WEAR_PARAM, 0.f);
			set(Brosnian::KEEP_PARAM, 1.f);
			run(10);
			const float low = volts(Brosnian::LEFT_OUTPUT) / 10.f;
			set(Brosnian::PART_PARAM, 0.5f);
			press(Brosnian::MEND_PARAM);
			run(4);
			const float half = volts(Brosnian::LEFT_OUTPUT) / 10.f;
			check(low < 0.8f && std::fabs(half - (low + 0.5f * (1.f - low))) < 0.005f, string::f("PART half way: a press of MEND gives back half of what is gone (%.0f%% left, then %.0f%%)", 100.f * low, 100.f * half));
			set(Brosnian::PART_PARAM, 1.f);
			press(Brosnian::MEND_PARAM);
			run(4);
			check(volts(Brosnian::LEFT_OUTPUT) == 10.f, "PART at full: all of it");
			set(Brosnian::KEEP_PARAM, 0.f);

			// WEAR below nothing
			set(Brosnian::WEAR_PARAM, 1.f);
			passes(3);
			set(Brosnian::WEAR_PARAM, 0.f);
			run(10);
			const float worn = volts(Brosnian::LEFT_OUTPUT);
			plug(Brosnian::WEAR_INPUT, -6.f);
			passes(2);
			const float coming = volts(Brosnian::LEFT_OUTPUT);
			passes(100);
			check(worn < 8.f && coming > worn && coming < 10.f && volts(Brosnian::LEFT_OUTPUT) > 9.99f, string::f("WEAR taken below nothing by its jack: the tape comes back (LEFT %.2f V, then %.2f, then %.2f)", worn, coming, volts(Brosnian::LEFT_OUTPUT)));
			unplug(Brosnian::WEAR_INPUT);

			// DRAG, by the knob and by CV
			set(Brosnian::WEAR_PARAM, 1.f);
			passes(2);
			set(Brosnian::WEAR_PARAM, 0.f);
			set(Brosnian::KEEP_PARAM, 1.f);
			run(10);
			const float left = volts(Brosnian::LEFT_OUTPUT) / 10.f;
			const double slowed = length / (1.0 - brosnian::SLOW_MOST * (1.0 - left));
			set(Brosnian::DRAG_PARAM, 1.f);
			run(48000);
			const long byKnob = round();
			set(Brosnian::DRAG_PARAM, 0.f);
			plug(Brosnian::DRAG_INPUT, 10.f);
			run(48000);
			const long byJack = round();
			unplug(Brosnian::DRAG_INPUT);
			run(48000);
			const long back = round();
			check(left < 0.9f && std::fabs(byKnob / slowed - 1.0) < 0.01 && std::fabs(byJack / slowed - 1.0) < 0.01 && back == length,
				string::f("DRAG at full on tape with %.0f%% left: the loop takes %ld samples to come round by the knob and %ld by the jack, for %.0f; with none, %ld", 100.f * left, byKnob, byJack, slowed, back));

			// HEADS and APART: the loop is 55 cycles of the tone, so heads half of it apart are a half cycle apart
			press(Brosnian::MEND_PARAM);
			run(4800);
			const double one = rms(Brosnian::OUT_L_OUTPUT, length);
			set(Brosnian::HEADS_PARAM, 2.f);
			run(4800);
			const double two = rms(Brosnian::OUT_L_OUTPUT, length);
			check(m->looper.heads() == 2 && two < 0.06 * one, string::f("two HEADS evenly round a loop of 55 cycles are half a cycle apart, and cancel (%.2f V rms for %.2f)", two, one));
			set(Brosnian::APART_PARAM, 0.f);
			run(36000);
			const double near = rms(Brosnian::OUT_L_OUTPUT, length);
			const double want = one * 2.0 * std::cos(M_PI * 220.0 * 0.02) / std::sqrt(2.0);
			check(std::fabs(near - want) < 0.05 * one, string::f("APART at nothing: 20 ms apart, 4.4 cycles (%.2f V rms for %.2f)", near, want));
			check(m->paramQuantities[Brosnian::APART_PARAM]->getDisplayValueString() == "20 ms", "and APART says how far that is: " + m->paramQuantities[Brosnian::APART_PARAM]->getDisplayValueString());
			set(Brosnian::HEADS_PARAM, 1.f);
			set(Brosnian::APART_PARAM, 1.f);
			run(4800);
			const double again = rms(Brosnian::OUT_L_OUTPUT, length);
			check(m->looper.heads() == 1 && std::fabs(again - one) < 1e-4, "back at one head, as it was");
			set(Brosnian::KEEP_PARAM, 0.f);

			// the grain, and its keeping
			m->grain.store(3);
			run(10);
			check(m->looper.theOxide().grainChoice() == 3, "a grain chosen is the tape's");
			json_t* keptGrain = m->dataToJson();
			m->grain.store(0);
			m->dataFromJson(keptGrain);
			json_decref(keptGrain);
			check(m->grain.load() == 3, "and is kept with the patch");
			m->onReset();
			run(10);
			check(m->grain.load() == 0 && !m->wait.held(), "Initialize gives the tape its own grain back");
		}

		// ---- Initialize, and everything at once
		m->onReset();
		run(10);
		check(!m->looper.playing() && !m->looper.recording() && volts(Brosnian::LEFT_OUTPUT) == 0.f, "Initialize clears the tape");
		for (int p = Brosnian::WEAR_PARAM; p <= Brosnian::DUST_PARAM; p++)
			set(p, 1.f);
		set(Brosnian::WOW_PARAM, 1.f);
		set(Brosnian::SPEED_PARAM, 1.f);
		set(Brosnian::THRU_PARAM, 1.f);
		set(Brosnian::DRAG_PARAM, 1.f);
		set(Brosnian::HEADS_PARAM, 4.f);
		set(Brosnian::APART_PARAM, 0.4f);
		set(Brosnian::PART_PARAM, 0.5f);
		m->grain.store(5);
		float most = 0.f;
		for (long i = 0; i < 300000; i++) {
			if (i % 7919 == 0)
				set(Brosnian::REC_PARAM, 1.f);
			if (i % 7919 == 2)
				set(Brosnian::REC_PARAM, 0.f);
			set(Brosnian::DUB_PARAM, (i / 5000) % 3 == 0 ? 1.f : 0.f);
			plug(Brosnian::IN_L_INPUT, i % 3 ? 10.f : -10.f);
			step();
			for (int o = 0; o < 4; o++)
				most = std::max(most, std::fabs(volts(o)));
		}
		check(finite && most < 40.f, string::f("every knob at full, 10 V coming in and REC pressed at odd times: every output a number all through (largest %.1f V)", most));
		m->onReset();
		run(10);
		for (int p = 0; p < Brosnian::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Brosnian::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Brosnian::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 0;

		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelBrosnian = createModel<Brosnian, BrosnianWidget>("Brosnian");
