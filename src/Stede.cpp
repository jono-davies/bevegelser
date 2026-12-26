// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Stede: a sound put in a real place. The places are the sheds, ships, rooms
// and shelter of Chatham Historic Dockyard, from the Sonic Palimpsest Impulse
// Response Library (© 2022 Sonic Palimpsest team, CC BY 4.0), which are in
// res/rooms/. The convolver, what is done to a response and the reverb around
// them are in src/stede/ and have no Rack code in them; this file reads the
// rooms, makes them ready on a thread of its own, and is the panel, the
// screen and the jacks.
#include "plugin.hpp"
#include "sampler/SampleFile.hpp"
#include "stede/Reverb.hpp"
#include "stede/Room.hpp"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

struct Site {
	const char* name;
	int year;
};
const int SITES = 7;
const Site SITE[SITES] = {
	{"ROPERY", 1786}, {"TARRED YARN STORE", 1786}, {"NO. 3 COVERED SLIP", 1838}, {"HMS CAVALIER", 1944},
	{"HM SUBMARINE OCELOT", 1962}, {"COMMISSIONER'S HOUSE", 1703}, {"AIR RAID SHELTER", 1939},
};

struct Place {
	int site;
	const char* spot;
	const char* file;
	float seconds, decay;
};
const Place PLACE[] = {
#include "StedePlaces.inc"
};
const int PLACES = (int) (sizeof(PLACE) / sizeof(PLACE[0]));

// Where each site's spots begin in the list, and how many it has.
struct Sites {
	int first[SITES], count[SITES];
	Sites() {
		for (int s = 0; s < SITES; s++) {
			first[s] = -1;
			count[s] = 0;
		}
		for (int p = 0; p < PLACES; p++) {
			const int s = PLACE[p].site;
			if (s < 0 || s >= SITES)
				continue;
			if (first[s] < 0)
				first[s] = p;
			count[s]++;
		}
	}
};
const Sites& sites() {
	static const Sites s;
	return s;
}

const char* const PROJECT_URL = "https://research.kent.ac.uk/sonic-palimpsest/impulse-responses/";
const char* const LICENCE_URL = "https://creativecommons.org/licenses/by/4.0/";

// What is asked of the thread that makes rooms ready, packed into one number
// so that it can be handed across whole. It is also the kernel's name.
const int STEPS = 128; // a shaping knob's travel, in steps: an even number, so that the middle is a step
struct Want {
	int place = 0, outer = -1, size = STEPS / 2, decay = STEPS, ruin = 0, rate = 48000;
	bool reverse = false;
	uint64_t packed() const {
		return (1ull << 60) | ((uint64_t) place) | ((uint64_t) (outer + 1) << 6) | ((uint64_t) size << 12) | ((uint64_t) decay << 20) | ((uint64_t) ruin << 28)
			| ((uint64_t) (reverse ? 1 : 0) << 36) | ((uint64_t) rate << 37);
	}
	static Want from(uint64_t k) {
		Want w;
		w.place = (int) (k & 63);
		w.outer = (int) ((k >> 6) & 63) - 1;
		w.size = (int) ((k >> 12) & 255);
		w.decay = (int) ((k >> 20) & 255);
		w.ruin = (int) ((k >> 28) & 255);
		w.reverse = (k >> 36) & 1;
		w.rate = (int) ((k >> 37) & 0xfffff);
		return w;
	}
};

} // namespace

struct Stede : Module {
	enum ParamId {
		SITE_PARAM, SPOT_PARAM, SIZE_PARAM, DECAY_PARAM, RUIN_PARAM,
		PRE_PARAM, TONE_PARAM, DUCK_PARAM, MIX_PARAM,
		WITHIN_PARAM, REVERSE_PARAM, TAILS_PARAM,
		PARAMS_LEN
	};
	enum InputId { IN_L_INPUT, IN_R_INPUT, SITE_INPUT, SPOT_INPUT, SIZE_INPUT, DECAY_INPUT, RUIN_INPUT, MIX_INPUT, WITHIN_INPUT, REVERSE_INPUT, INPUTS_LEN };
	enum OutputId { OUT_L_OUTPUT, OUT_R_OUTPUT, RING_OUTPUT, OUTPUTS_LEN };
	enum LightId { WITHIN_LIGHT, REVERSE_LIGHT, LIGHTS_LEN };

	struct SpotQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Stede* m = dynamic_cast<Stede*>(module);
			const int p = m ? m->shownPlace.load() : sites().first[1];
			return p >= 0 && p < PLACES ? PLACE[p].spot : "";
		}
	};
	struct SizeQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.2f", stede::sizeOf(getValue())); }
	};
	struct DecayQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.0f", 100.f * stede::decayOf(getValue())); }
	};
	struct PreQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.0f", 1000.f * stede::preSeconds(getValue())); }
	};

	stede::Reverb reverb;
	stede::Controls controls;
	float rate = 0.f;
	int divider = 0;
	// held between looks at the knobs, so that a voltage at an edge does not chatter
	int site = 1, spot = 0, sizeStep = STEPS / 2, decayStep = STEPS, ruinStep = 0;
	bool withinHeld = false;
	int withinGate = -1;      // the WITHIN gate as last seen: -1 before it has been
	bool reverseGate = false;
	std::atomic<int> outer{-1}; // the outer place, when one is within another

	// Rooms are made ready by `maker`, a thread of this module's own, and
	// handed to the audio thread whole. `pending` is one waiting to be taken;
	// `spent` is one the audio thread has finished with, to be freed elsewhere.
	std::atomic<uint64_t> wanted{0};
	std::atomic<stede::Convolver*> pending{NULL}, spent{NULL};
	stede::Convolver* stale = NULL; // one made for a sample rate since left
	std::thread maker;
	std::atomic<bool> quit{false}, paused{false}, idle{false};

	// the maker's own (and the self-test's, while the maker is paused)
	std::shared_ptr<stede::Response> files[64];
	bool tried[64] = {};
	std::vector<std::shared_ptr<stede::Kernel>> kept; // the most recent first
	stede::Response pair;
	int pairInner = -1, pairOuter = -1;
	static const int KEPT = 8;

	// for the screen
	std::atomic<int> shownPlace{0}, shownOuter{-1};
	std::atomic<bool> shownBusy{false};
	std::mutex shownLock;
	std::shared_ptr<const stede::Kernel> shownKernel;

	Stede() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		std::vector<std::string> names;
		for (int s = 0; s < SITES; s++)
			names.push_back(string::f("%s, %d", SITE[s].name, SITE[s].year));
		configSwitch(SITE_PARAM, 0.f, (float) (SITES - 1), 1.f, "Site", names);
		configParam<SpotQuantity>(SPOT_PARAM, 0.f, 1.f, 0.f, "Spot");
		configParam<SizeQuantity>(SIZE_PARAM, 0.f, 1.f, 0.5f, "Size of the building", " times");
		configParam<DecayQuantity>(DECAY_PARAM, 0.f, 1.f, 1.f, "How long it rings", "% of the measured decay");
		configParam(RUIN_PARAM, 0.f, 1.f, 0.f, "Ruin", "%", 0.f, 100.f);
		configParam<PreQuantity>(PRE_PARAM, 0.f, 1.f, 0.f, "Delay before the place", " ms");
		configParam(TONE_PARAM, 0.f, 1.f, 0.5f, "Tone: darker to the left, thinner to the right", "%", 0.f, 200.f, -100.f);
		configParam(DUCK_PARAM, 0.f, 1.f, 0.f, "How far the place gives way to what is played into it", "%", 0.f, 100.f);
		configParam(MIX_PARAM, 0.f, 1.f, 0.35f, "Mix", "% wet", 0.f, 100.f);
		configButton(WITHIN_PARAM, "Within: holds this place as the outer one, or lets it go");
		configSwitch(REVERSE_PARAM, 0.f, 1.f, 0.f, "Reverse", {"As it was measured", "Backwards"});
		configSwitch(TAILS_PARAM, 0.f, 2.f, 1.f, "When the place changes, what is still ringing", {"Is cut", "Rings on where it was", "Moves to the new place"});
		configInput(IN_L_INPUT, "Left");
		configInput(IN_R_INPUT, "Right (takes the left when it has no cable)");
		configInput(SITE_INPUT, "Site CV: 0 to 10 V across the seven, added to the knob");
		configInput(SPOT_INPUT, "Spot CV: 0 to 10 V across the site's spots, added to the knob");
		configInput(SIZE_INPUT, "Size CV");
		configInput(DECAY_INPUT, "Decay CV");
		configInput(RUIN_INPUT, "Ruin CV");
		configInput(MIX_INPUT, "Mix CV");
		configInput(WITHIN_INPUT, "Within gate: the place chosen when it rises is held as the outer one until it falls");
		configInput(REVERSE_INPUT, "Reverse gate: while high, the other way round from the button");
		configOutput(OUT_L_OUTPUT, "Left");
		configOutput(OUT_R_OUTPUT, "Right");
		configOutput(RING_OUTPUT, "How loudly the place is ringing, 0 to 10 V");
		configBypass(IN_L_INPUT, OUT_L_OUTPUT);
		configBypass(IN_R_INPUT, OUT_R_OUTPUT);
		paramQuantities[SITE_PARAM]->snapEnabled = true;
		shownPlace.store(sites().first[1]);
		maker = std::thread([this]() { make(); });
	}

	~Stede() {
		quit.store(true);
		if (maker.joinable())
			maker.join();
		delete pending.exchange(NULL);
		delete spent.exchange(NULL);
		delete stale;
		reverb.reset();
		while (stede::Convolver* c = reverb.spent())
			delete c;
	}

	void onReset() override {
		outer.store(-1);
		withinHeld = false;
		withinGate = -1;
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		const int o = outer.load();
		if (o >= 0 && o < PLACES)
			json_object_set_new(root, "outer", json_string(PLACE[o].file));
		return root;
	}

	void dataFromJson(json_t* root) override {
		outer.store(-1);
		if (json_t* j = json_object_get(root, "outer")) {
			if (const char* name = json_string_value(j)) {
				for (int p = 0; p < PLACES; p++)
					if (std::string(PLACE[p].file) == name)
						outer.store(p);
			}
		}
	}

	// ---- the maker's side

	// A room's response as it shipped, read once. Empty if it cannot be read.
	const stede::Response& file(int place) {
		static const stede::Response none;
		if (place < 0 || place >= PLACES)
			return none;
		if (!tried[place]) {
			tried[place] = true;
			std::shared_ptr<stede::Response> r = std::make_shared<stede::Response>();
			const std::string path = asset::plugin(pluginInstance, std::string("res/rooms/") + PLACE[place].file);
			try {
				const std::vector<uint8_t> bytes = system::readFile(path);
				snaed::Sample s;
				std::string why;
				if (snaed::decode(bytes.data(), bytes.size(), s, why) && s.frames > 0) {
					r->l.assign(s.left(), s.left() + s.frames);
					r->r.assign(s.right(), s.right() + s.frames);
					r->rate = s.sampleRate;
				}
				else
					WARN("Stede: %s could not be read: %s", path.c_str(), why.c_str());
			}
			catch (std::exception& e) {
				WARN("Stede: %s could not be read: %s", path.c_str(), e.what());
			}
			files[place] = r;
		}
		return files[place] ? *files[place] : none;
	}

	// The kernel for what is wanted: found among those kept, or made.
	std::shared_ptr<stede::Kernel> kernel(uint64_t key) {
		for (size_t i = 0; i < kept.size(); i++) {
			if (kept[i]->key == key) {
				std::shared_ptr<stede::Kernel> k = kept[i];
				kept.erase(kept.begin() + i);
				kept.insert(kept.begin(), k);
				return k;
			}
		}
		const Want w = Want::from(key);
		const stede::Response* base = &file(w.place);
		if (w.outer >= 0) {
			if (pairInner != w.place || pairOuter != w.outer) {
				pair = stede::together(file(w.place), file(w.outer));
				pairInner = w.place;
				pairOuter = w.outer;
			}
			base = &pair;
		}
		stede::Shape shape;
		shape.size = (float) w.size / STEPS;
		shape.decay = (float) w.decay / STEPS;
		shape.ruin = (float) w.ruin / STEPS;
		shape.reverse = w.reverse;
		float decay = 0.f;
		const stede::Response made = stede::shaped(*base, shape, w.rate, &decay);
		std::shared_ptr<stede::Kernel> k = stede::kernelOf(made, key, decay);
		kept.insert(kept.begin(), k);
		if ((int) kept.size() > KEPT)
			kept.resize(KEPT);
		return k;
	}

	void show(const std::shared_ptr<stede::Kernel>& k) {
		std::lock_guard<std::mutex> lock(shownLock);
		shownKernel = k;
	}

	void make() {
		uint64_t made = 0;
		while (!quit.load()) {
			delete spent.exchange(NULL);
			if (paused.load()) {
				idle.store(true);
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
				continue;
			}
			idle.store(false);
			const uint64_t key = wanted.load();
			if (key && key != made) {
				std::shared_ptr<stede::Kernel> k = kernel(key);
				delete pending.exchange(new stede::Convolver(k));
				show(k);
				made = key;
			}
			else
				std::this_thread::sleep_for(std::chrono::milliseconds(3));
		}
	}

	// ---- the audio side

	static bool up(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }
	static int stepOf(float v, int held) {
		const float at = clamp(v, 0.f, 1.f) * STEPS;
		return std::fabs(at - held) > 0.75f ? (int) std::lround(at) : held;
	}
	// which of `count` equal shares of 0 to 1 a value is in, not leaving the one held until well out of it
	static int shareOf(float v, int count, int held) {
		const float at = clamp(v, 0.f, 1.f) * count;
		if (held >= 0 && held < count && at > held - 0.15f && at < held + 1.15f)
			return held;
		return clamp((int) at, 0, count - 1);
	}

	void look(const ProcessArgs& args) {
		// the knob stands at the middle of its site's share, so that a little voltage either way does not move it
		site = shareOf((params[SITE_PARAM].getValue() + 0.5f) / SITES + inputs[SITE_INPUT].getVoltage() / 10.f, SITES, site);
		const int count = std::max(1, sites().count[site]);
		spot = shareOf(params[SPOT_PARAM].getValue() + inputs[SPOT_INPUT].getVoltage() / 10.f, count, spot < count ? spot : -1);
		const int place = clamp(sites().first[site] + spot, 0, PLACES - 1);

		const bool within = params[WITHIN_PARAM].getValue() > 0.5f;
		if (within && !withinHeld)
			outer.store(outer.load() >= 0 ? -1 : place);
		withinHeld = within;
		// The gate: its rise holds the place now chosen, its fall lets go. Only
		// its edges do anything, so the button still works between them, and
		// a gate found already high (a cable put in, a patch opened) waits
		// for its next rise.
		if (inputs[WITHIN_INPUT].isConnected()) {
			const bool high = up(withinGate == 1, inputs[WITHIN_INPUT].getVoltage());
			if (withinGate == 0 && high)
				outer.store(place);
			else if (withinGate == 1 && !high)
				outer.store(-1);
			withinGate = high ? 1 : 0;
		}
		else
			withinGate = -1;
		reverseGate = inputs[REVERSE_INPUT].isConnected() && up(reverseGate, inputs[REVERSE_INPUT].getVoltage());

		sizeStep = stepOf(params[SIZE_PARAM].getValue() + inputs[SIZE_INPUT].getVoltage() / 10.f, sizeStep);
		decayStep = stepOf(params[DECAY_PARAM].getValue() + inputs[DECAY_INPUT].getVoltage() / 10.f, decayStep);
		ruinStep = stepOf(params[RUIN_PARAM].getValue() + inputs[RUIN_INPUT].getVoltage() / 10.f, ruinStep);

		Want w;
		w.place = place;
		w.outer = outer.load();
		w.size = sizeStep;
		w.decay = decayStep;
		w.ruin = ruinStep;
		w.reverse = (params[REVERSE_PARAM].getValue() > 0.5f) != reverseGate;
		w.rate = (int) std::lround(args.sampleRate);
		const uint64_t key = w.packed();
		wanted.store(key, std::memory_order_relaxed);

		controls.pre = params[PRE_PARAM].getValue();
		controls.tone = params[TONE_PARAM].getValue();
		controls.duck = params[DUCK_PARAM].getValue();
		controls.tails = clamp((int) std::lround(params[TAILS_PARAM].getValue()), 0, 2);

		shownPlace.store(place, std::memory_order_relaxed);
		shownOuter.store(w.outer, std::memory_order_relaxed);
		shownBusy.store(reverb.placed() != key, std::memory_order_relaxed);
		lights[WITHIN_LIGHT].setBrightness(w.outer >= 0 ? 1.f : 0.f);
		lights[REVERSE_LIGHT].setBrightness(w.reverse ? 1.f : 0.f);
	}

	void process(const ProcessArgs& args) override {
		if (args.sampleRate != rate) {
			rate = args.sampleRate;
			reverb.reset();
			reverb.setRate(rate);
			divider = 0;
			look(args);
		}
		if (++divider >= 32) {
			divider = 0;
			look(args);
		}
		// a room made ready is taken; one finished with is put where the maker will free it
		if (!stale && reverb.canTake() && pending.load(std::memory_order_relaxed)) {
			if (stede::Convolver* fresh = pending.exchange(NULL)) {
				if (Want::from(fresh->key()).rate == (int) std::lround(rate))
					reverb.give(fresh);
				else
					stale = fresh;
			}
		}
		if (!spent.load(std::memory_order_relaxed)) {
			if (stale) {
				spent.store(stale);
				stale = NULL;
			}
			else if (stede::Convolver* old = reverb.spent())
				spent.store(old);
		}

		controls.mix = clamp(params[MIX_PARAM].getValue() + inputs[MIX_INPUT].getVoltage() / 10.f, 0.f, 1.f);
		const float l = inputs[IN_L_INPUT].getVoltageSum();
		const float r = inputs[IN_R_INPUT].isConnected() ? inputs[IN_R_INPUT].getVoltageSum() : l;
		float outL = 0.f, outR = 0.f, ring = 0.f;
		reverb.process(controls, l, r, outL, outR, ring);
		outputs[OUT_L_OUTPUT].setVoltage(outL);
		outputs[OUT_R_OUTPUT].setVoltage(outR);
		outputs[RING_OUTPUT].setVoltage(ring);
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TRBoneLight : TBase {
	TRBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};

// Where things sit, in pixels (the panel is 330 by 380, 22 HP). The screen
// under the title; five knobs with their CV jacks under them; four more, and
// MIX's CV; the two buttons and the switch; and the sound in and out.
inline float col(int i) { return 37.f + 64.f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 302.f, SCREEN_H = 76.f;
const float Y_A = 148.f, Y_CV = 184.f, Y_B = 236.f, Y_C = 285.f, ROW = 340.f;

struct StedeScreen : TransparentWidget {
	Stede* module = NULL;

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

		// what the browser shows, with no module behind it: the Tarred Yarn Store, and a plain fall
		int place = sites().first[1], outer = -1;
		bool busy = false;
		float decay = PLACE[place].decay, outline[stede::OUTLINE];
		for (int p = 0; p < stede::OUTLINE; p++)
			outline[p] = 1.f - 0.85f * p / stede::OUTLINE;
		if (module) {
			place = clamp(module->shownPlace.load(), 0, PLACES - 1);
			outer = module->shownOuter.load();
			busy = module->shownBusy.load();
			std::lock_guard<std::mutex> lock(module->shownLock);
			if (module->shownKernel) {
				decay = module->shownKernel->decay;
				for (int p = 0; p < stede::OUTLINE; p++)
					outline[p] = module->shownKernel->outline[p];
			}
		}

		// the response, as its loudness over its length: red while another is being made ready
		const float gx = 8.f, gw = w - 16.f, gy = 38.f, gh = h - gy - 6.f;
		const float pitch = gw / stede::OUTLINE;
		for (int p = 0; p < stede::OUTLINE; p++) {
			const float v = clamp(outline[p], 0.f, 1.f);
			if (v <= 0.f)
				continue;
			nvgBeginPath(vg);
			nvgRect(vg, gx + pitch * p, gy + gh * (1.f - v), std::max(0.6f, pitch - 1.f), std::max(0.8f, gh * v));
			nvgFillColor(vg, busy ? blood : (p % 8 == 0 ? bone : ash));
			nvgFill(vg);
		}

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			const Place& p = PLACE[place];
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFontSize(vg, 8.4f);
			nvgTextLetterSpacing(vg, 1.6f);
			nvgFillColor(vg, bone);
			const float end = nvgText(vg, 8.f, 13.5f, SITE[p.site].name, NULL);
			nvgFontSize(vg, 6.6f);
			nvgTextLetterSpacing(vg, 1.f);
			nvgFillColor(vg, ash);
			nvgText(vg, end + 7.f, 13.5f, string::f("%d", SITE[p.site].year).c_str(), NULL);
			nvgFontSize(vg, 6.8f);
			nvgTextLetterSpacing(vg, 0.3f);
			nvgFillColor(vg, bone);
			nvgText(vg, 8.f, 23.5f, p.spot, NULL);
			if (outer >= 0 && outer < PLACES) {
				const Place& o = PLACE[outer];
				nvgFillColor(vg, blood);
				const float e = nvgText(vg, 8.f, 33.f, "within", NULL);
				nvgFillColor(vg, ash);
				std::string name = SITE[o.site].name;
				nvgText(vg, e + 4.f, 33.f, (name + ", " + o.spot).c_str(), NULL);
			}
			// how long it rings now
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgFontSize(vg, 8.4f);
			nvgTextLetterSpacing(vg, 0.5f);
			nvgFillColor(vg, busy ? blood : bone);
			nvgText(vg, w - 8.f, 13.5f, decay > 0.f ? string::f(decay < 10.f ? "%.2f s" : "%.1f s", decay).c_str() : "-", NULL);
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

struct StedeLabels : TransparentWidget {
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
				const float x = 0.5f * (col(3) + col(4)) - w / 2.f, y = Y_C - 3.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "STEDE", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "DOCKYARD REVERB", NULL);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const top[5] = {"SITE", "SPOT", "SIZE", "DECAY", "RUIN"};
		for (int i = 0; i < 5; i++)
			nvgText(vg, col(i) + 0.75f, Y_A - 21.f, top[i], NULL);
		static const char* const mid[4] = {"PRE", "TONE", "DUCK", "MIX"};
		for (int i = 0; i < 4; i++)
			nvgText(vg, col(i) + 0.75f, Y_B - 21.f, mid[i], NULL);
		nvgText(vg, col(4) + 0.75f, Y_B - 17.f, "MIX CV", NULL);
		nvgText(vg, col(0) + 0.75f, Y_C - 18.f, "WITHIN", NULL);
		nvgText(vg, col(1) + 0.75f, Y_C - 18.f, "REVERSE", NULL);
		nvgText(vg, col(2) + 0.75f, Y_C - 23.f, "TAILS", NULL);
		nvgText(vg, col(0) + 0.75f, ROW - 17.5f, "IN L", NULL);
		nvgText(vg, col(1) + 0.75f, ROW - 17.5f, "IN R", NULL);
		// the switch's two ends
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, col(2) + 4.f, Y_C - 9.f, "MOVE", NULL);
		nvgText(vg, col(2) + 4.f, Y_C + 0.5f, "RING", NULL);
		nvgText(vg, col(2) + 4.f, Y_C + 10.f, "CUT", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgText(vg, col(2) + 0.75f, ROW - 17.5f, "RING", NULL);
		nvgText(vg, col(3) + 0.75f, ROW - 17.5f, "OUT L", NULL);
		nvgText(vg, col(4) + 0.75f, ROW - 17.5f, "OUT R", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct StedeWidget : ModuleWidget {
	StedeWidget(Stede* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Stede.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		StedeLabels* labels = new StedeLabels;
		labels->box.size = box.size;
		addChild(labels);

		StedeScreen* screen = new StedeScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		for (int i = 0; i < 5; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(i), Y_A), module, Stede::SITE_PARAM + i));
			addInput(createInputCentered<PJ301MPort>(Vec(col(i), Y_CV), module, Stede::SITE_INPUT + i));
		}
		for (int i = 0; i < 4; i++)
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(i), Y_B), module, Stede::PRE_PARAM + i));
		addInput(createInputCentered<PJ301MPort>(Vec(col(4), Y_B), module, Stede::MIX_INPUT));
		// WITHIN and REVERSE: each a button with its gate jack beside it
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(0) - 15.f, Y_C), module, Stede::WITHIN_PARAM, Stede::WITHIN_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(0) + 13.f, Y_C), module, Stede::WITHIN_INPUT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(1) - 15.f, Y_C), module, Stede::REVERSE_PARAM, Stede::REVERSE_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(1) + 13.f, Y_C), module, Stede::REVERSE_INPUT));
		addParam(createParamCentered<CKSSThree>(Vec(col(2) - 8.f, Y_C), module, Stede::TAILS_PARAM));

		addInput(createInputCentered<PJ301MPort>(Vec(col(0), ROW), module, Stede::IN_L_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(1), ROW), module, Stede::IN_R_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(2), ROW), module, Stede::RING_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(3), ROW), module, Stede::OUT_L_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(4), ROW), module, Stede::OUT_R_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("About the rooms"));
		menu->addChild(createMenuLabel("Sonic Palimpsest Impulse Response Library"));
		menu->addChild(createMenuLabel("© 2022 Sonic Palimpsest team, CC BY 4.0"));
		menu->addChild(createMenuLabel("Trimmed and levelled for this module"));
		menu->addChild(createMenuItem("The project's page", "", []() { system::openBrowser(PROJECT_URL); }));
		menu->addChild(createMenuItem("The licence", "", []() { system::openBrowser(LICENCE_URL); }));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: drive process() directly and log what came
	// out, to stede-selftest.log in the Rack user folder. The maker is held
	// still for most of it and the rooms made here, so that nothing depends
	// on timing; near the end it is let go, to see that it does its work.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Stede* m = dynamic_cast<Stede*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("stede-selftest.log").c_str(), "w");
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
		auto still = [&]() {
			m->paused.store(true);
			for (int i = 0; i < 5000 && !m->idle.load(); i++)
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			delete m->pending.exchange(NULL);
		};
		still();
		check(m->idle.load(), "the maker stands still when asked");

		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		args.frame = 0;
		for (int o = 0; o < Stede::OUTPUTS_LEN; o++)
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
		std::vector<float> outL, outR, ring;
		bool finite = true;
		auto run = [&](long count, float l = 0.f) {
			for (long i = 0; i < count; i++) {
				if (m->inputs[Stede::IN_L_INPUT].channels)
					m->inputs[Stede::IN_L_INPUT].setVoltage(l);
				m->process(args);
				args.frame++;
				outL.push_back(m->outputs[Stede::OUT_L_OUTPUT].getVoltage());
				outR.push_back(m->outputs[Stede::OUT_R_OUTPUT].getVoltage());
				ring.push_back(m->outputs[Stede::RING_OUTPUT].getVoltage());
				finite = finite && std::isfinite(outL.back()) && std::isfinite(outR.back()) && std::isfinite(ring.back());
			}
		};
		auto forget = [&]() {
			outL.clear();
			outR.clear();
			ring.clear();
		};
		// what the knobs now ask for, made here and given to the reverb
		auto take = [&]() {
			m->look(args);
			std::shared_ptr<stede::Kernel> k = m->kernel(m->wanted.load());
			run(64);
			for (int i = 0; i < 4000 && !m->reverb.canTake(); i++)
				run(1);
			m->reverb.give(new stede::Convolver(k));
			m->show(k);
			run(2000);
			return k;
		};
		auto fresh = [&]() {
			for (int i = 0; i < Stede::INPUTS_LEN; i++)
				unplug(i);
			for (int i = 0; i < Stede::PARAMS_LEN; i++)
				set(i, m->paramQuantities[i]->getDefaultValue());
			m->outer.store(-1);
			m->withinHeld = false;
			args.sampleRate = 48000.f;
			args.sampleTime = 1.f / 48000.f;
			m->look(args);
		};
		auto choose = [&](int place) {
			const int s = PLACE[place].site, count = sites().count[s];
			set(Stede::SITE_PARAM, (float) s);
			set(Stede::SPOT_PARAM, (place - sites().first[s] + 0.5f) / count);
			m->look(args);
			m->look(args);
			return m->shownPlace.load();
		};

		// ---- the rooms as they shipped
		int read = 0, rightLength = 0, rightDecay = 0;
		double all = 0.0;
		std::string wrong;
		for (int p = 0; p < PLACES; p++) {
			const stede::Response& r = m->file(p);
			read += r.size() > 0 && r.rate == 48000.0 && r.l.size() == r.r.size();
			const bool length = std::fabs(r.seconds() - PLACE[p].seconds) < 0.002;
			const double t = stede::decayOf(r);
			const bool decay = std::fabs(t / PLACE[p].decay - 1.0) < 0.05;
			rightLength += length;
			rightDecay += decay;
			all += r.seconds();
			if (!length || !decay)
				wrong += string::f(" %s (%.2f s, decay %.2f s)", PLACE[p].file, r.seconds(), t);
		}
		check(PLACES == 44 && read == PLACES, string::f("%d of %d rooms are found and read, each stereo at 48 kHz (%.1f s in all)", read, PLACES, all));
		check(rightLength == PLACES && rightDecay == PLACES, "each is as long as the list says and rings as long" + (wrong.empty() ? std::string() : ":" + wrong));
		int counted = 0;
		for (int s = 0; s < SITES; s++)
			counted += sites().count[s];
		check(counted == PLACES && sites().count[0] == 3 && sites().count[2] == 11 && sites().count[5] == 12, "seven sites, with 3, 6, 11, 4, 2, 12 and 6 spots");

		// ---- choosing a place
		fresh();
		int reached = 0;
		for (int p = 0; p < PLACES; p++)
			reached += choose(p) == p;
		check(reached == PLACES, string::f("SITE and SPOT between them reach every room (%d of %d)", reached, PLACES));
		choose(12);
		check(m->paramQuantities[Stede::SPOT_PARAM]->getDisplayValueString() == PLACE[12].spot && std::string(PLACE[12].spot) == "mezzanine, cardioid pair, distant", "SPOT says which spot it is in words: " + m->paramQuantities[Stede::SPOT_PARAM]->getDisplayValueString());
		fresh();
		set(Stede::SITE_PARAM, 0.f);
		plug(Stede::SITE_INPUT, 10.f);
		m->look(args);
		const int byTen = PLACE[m->shownPlace.load()].site;
		plug(Stede::SITE_INPUT, 4.f);
		m->look(args);
		const int byFive = PLACE[m->shownPlace.load()].site;
		unplug(Stede::SITE_INPUT);
		set(Stede::SITE_PARAM, 2.f);
		plug(Stede::SPOT_INPUT, 10.f);
		m->look(args);
		const int last = m->shownPlace.load();
		plug(Stede::SPOT_INPUT, 4.6f);
		m->look(args);
		const int sixth = m->shownPlace.load();
		check(byTen == 6 && byFive == 3 && last == sites().first[2] + 10 && sixth == sites().first[2] + 5,
			string::f("the CVs choose too: from the first site, 10 V at SITE is the %s and 4 V %s; in the slip 10 V at SPOT is its last spot and 4.6 V its sixth", SITE[byTen].name, SITE[byFive].name));

		// ---- the sound in a place
		fresh();
		set(Stede::MIX_PARAM, 1.f);
		plug(Stede::IN_L_INPUT, 0.f);
		const int yarn = sites().first[1];
		std::shared_ptr<stede::Kernel> k = take();
		const stede::Response want = stede::shaped(m->file(yarn), stede::Shape(), 48000.0);
		forget();
		run(1, 5.f);
		run(want.size() + 2000);
		double worst = 0.0, energy = 0.0;
		for (size_t i = 0; i < outL.size(); i++) {
			const float l = i < (size_t) want.size() ? 5.f * want.l[i] : 0.f, r = i < (size_t) want.size() ? 5.f * want.r[i] : 0.f;
			worst = std::max(worst, (double) std::max(std::fabs(outL[i] - l), std::fabs(outR[i] - r)));
			energy += 0.5 * ((double) outL[i] * outL[i] + (double) outR[i] * outR[i]);
		}
		check(m->shownPlace.load() == yarn && worst < 1e-3 && std::fabs(energy / 25.0 - 1.0) < 0.01,
			string::f("as it starts, the Tarred Yarn Store: a 5 V impulse at IN L alone gives the room's response at both outputs from the same sample on, with the energy that went in (worst difference %.2g V, energy %.3f of it)", worst, energy / 25.0));
		check(std::fabs(k->seconds - PLACE[yarn].seconds) < 0.002 && std::fabs(k->decay / PLACE[yarn].decay - 1.f) < 0.05f, string::f("the screen is told its length and its decay (%.2f s, %.2f s)", k->seconds, k->decay));
		fresh();
		plug(Stede::IN_L_INPUT, 0.f);
		forget();
		run(1, 5.f);
		const float dry = 5.f * std::cos(0.35f * 0.5f * (float) M_PI), wet = 5.f * want.l[0] * std::sin(0.35f * 0.5f * (float) M_PI);
		check(std::fabs(outL[0] - (dry + wet)) < 1e-3, string::f("MIX as it starts, at 35%%: the dry sound at %.2f V of 5 with the room under it", dry));
		run(want.size() + 2000);
		plug(Stede::MIX_INPUT, 10.f);
		forget();
		run(1, 5.f);
		check(std::fabs(outL[0] - 5.f * want.l[0]) < 1e-3, "10 V at MIX CV: the room alone");
		unplug(Stede::MIX_INPUT);
		run(want.size() + 2000);

		// ---- other sample rates
		for (float rate : {96000.f, 44100.f}) {
			args.sampleRate = rate;
			args.sampleTime = 1.f / rate;
			run(10);
			check(m->reverb.placed() == 0, string::f("at a change to %.0f Hz the rooms made for the old rate are let go", rate));
			k = take();
			check(std::abs(k->length - (int) std::lround(PLACE[yarn].seconds * rate)) <= 2 && std::fabs(k->decay / PLACE[yarn].decay - 1.f) < 0.06f && m->reverb.sounding() == k->key,
				string::f("and the room is made again for it: %d samples, the same %.2f s long, ringing %.2f s", k->length, k->seconds, k->decay));
		}
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		run(10);

		// ---- shaping
		fresh();
		k = take();
		const float seconds = k->seconds, decay = k->decay;
		set(Stede::SIZE_PARAM, 1.f);
		k = take();
		check(std::fabs(k->seconds / seconds - 2.f) < 0.01f && std::fabs(k->decay / decay - 2.f) < 0.1f, string::f("SIZE at full: twice as long, ringing twice as long (%.2f s, decay %.2f s)", k->seconds, k->decay));
		set(Stede::SIZE_PARAM, 0.f);
		k = take();
		check(std::fabs(k->seconds / seconds - 0.5f) < 0.01f && std::fabs(k->decay / decay - 0.5f) < 0.05f, string::f("SIZE at nothing: half (%.2f s, decay %.2f s)", k->seconds, k->decay));
		plug(Stede::SIZE_INPUT, 5.f);
		k = take();
		check(std::fabs(k->seconds / seconds - 1.f) < 0.02f, "and 5 V at its CV brings it back to the size it was measured at");
		unplug(Stede::SIZE_INPUT);
		fresh();
		set(Stede::DECAY_PARAM, 0.f);
		k = take();
		check(std::fabs(k->decay / decay - 0.1f) < 0.01f, string::f("DECAY at nothing: a tenth of the ring (%.3f s)", k->decay));
		fresh();
		set(Stede::RUIN_PARAM, 1.f);
		k = take();
		int sounding = 0;
		for (int p = 0; p < stede::OUTLINE; p++)
			sounding += k->outline[p] > 0.f;
		check(sounding >= 1 && sounding <= stede::MOMENTS_LEFT, string::f("RUIN at full: the picture has only its few moments left (%d of its %d parts sound)", sounding, stede::OUTLINE));
		fresh();
		set(Stede::REVERSE_PARAM, 1.f);
		k = take();
		check(k->outline[stede::OUTLINE - 1] > k->outline[0] + 0.3f && m->lights[Stede::REVERSE_LIGHT].getBrightness() == 1.f, "REVERSE: the picture rises where it fell, and the light is on");

		// ---- one place within another
		fresh();
		const int shelter = sites().first[6], ocelot = sites().first[4];
		choose(shelter);
		set(Stede::WITHIN_PARAM, 1.f);
		m->look(args);
		set(Stede::WITHIN_PARAM, 0.f);
		m->look(args);
		check(m->outer.load() == shelter && m->lights[Stede::WITHIN_LIGHT].getBrightness() == 1.f, "WITHIN pressed: the place now chosen is held as the outer one, and the light is on");
		choose(ocelot);
		k = take();
		check(m->shownOuter.load() == shelter && std::fabs(k->seconds - (PLACE[shelter].seconds + PLACE[ocelot].seconds)) < 0.01f, string::f("the submarine within the shelter: as long as the two together (%.2f s), ringing %.2f s", k->seconds, k->decay));
		json_t* saved = m->dataToJson();
		m->outer.store(-1);
		m->dataFromJson(saved);
		json_decref(saved);
		check(m->outer.load() == shelter, "the outer place is kept with the patch, by its file's name");
		set(Stede::WITHIN_PARAM, 1.f);
		m->look(args);
		set(Stede::WITHIN_PARAM, 0.f);
		m->look(args);
		check(m->outer.load() == -1 && m->lights[Stede::WITHIN_LIGHT].getBrightness() == 0.f, "pressed again: the outer place is let go");

		// ---- a change of place
		fresh();
		set(Stede::MIX_PARAM, 1.f);
		plug(Stede::IN_L_INPUT, 0.f);
		const int ground = sites().first[2] + 8;
		choose(ground);
		take();
		forget();
		run(1, 5.f);
		run(9599);
		choose(sites().first[5]);
		take();
		const bool two = m->reverb.two();
		forget();
		run(4800);
		double ringing = 0.0;
		for (float v : outL)
			ringing = std::max(ringing, (double) std::fabs(v));
		check(two && ringing > 0.01 && m->controls.tails == stede::TAILS_RING, string::f("TAILS at RING: after a change of place the slip's tail rings on (%.3f V a quarter of a second in)", ringing));
		choose(ground);
		take();
		run(1, 5.f);
		run(9599);
		set(Stede::TAILS_PARAM, 0.f);
		choose(sites().first[5]);
		take();
		forget();
		run(4800);
		double cut = 0.0;
		for (float v : outL)
			cut = std::max(cut, (double) std::fabs(v));
		check(m->controls.tails == stede::TAILS_CUT && cut == 0.0 && !m->reverb.two(), string::f("TAILS at CUT: it is gone (%.2g V)", cut));
		// MOVE: the slip's tail, a fifth of a second in, goes to the house's billiard room
		set(Stede::TAILS_PARAM, 1.f);
		choose(ground);
		take();
		run(want.size() + 20000); // (whatever was left of the last room is gone)
		forget();
		run(1, 5.f);
		run(9599);
		set(Stede::TAILS_PARAM, 2.f);
		const int billiards = sites().first[5] + 2;
		choose(billiards);
		k = take();
		const bool onItsWay = m->reverb.moving();
		run(12000); // (the last of it crosses within 8,192 samples and the fade of when the room was given)
		const stede::Response there = stede::shaped(m->file(billiards), stede::Shape(), 48000.0);
		double moved = 0.0, heard = 0.0;
		const size_t from = outL.size() - 4000;
		for (size_t i = from; i < outL.size(); i++) {
			const float w = i < (size_t) there.size() ? 5.f * there.l[i] : 0.f;
			moved = std::max(moved, (double) std::fabs(outL[i] - w));
			heard = std::max(heard, (double) std::fabs(w));
		}
		check(m->controls.tails == stede::TAILS_MOVE && onItsWay && !m->reverb.two() && moved < 1e-3 && heard > 1e-4,
			string::f("TAILS at MOVE: the sound goes with the change, and is then as if it had been played in the %s all along (worst difference %.2g V of %.2g)", PLACE[billiards].spot, moved, heard));

		// ---- the gates
		fresh();
		plug(Stede::WITHIN_INPUT, 10.f);
		choose(shelter);
		const bool waited = m->outer.load() == -1;
		plug(Stede::WITHIN_INPUT, 0.f);
		m->look(args);
		plug(Stede::WITHIN_INPUT, 10.f);
		m->look(args);
		const bool heldByGate = m->outer.load() == shelter && m->lights[Stede::WITHIN_LIGHT].getBrightness() == 1.f;
		choose(ocelot);
		const bool stays = m->outer.load() == shelter && m->shownPlace.load() == ocelot;
		plug(Stede::WITHIN_INPUT, 0.f);
		m->look(args);
		check(waited && heldByGate && stays && m->outer.load() == -1,
			"the WITHIN gate: found already high it waits; its rise holds the place then chosen as the outer one, SITE and SPOT then choose the inner, and its fall lets go");
		plug(Stede::WITHIN_INPUT, 10.f);
		m->look(args);
		set(Stede::WITHIN_PARAM, 1.f);
		m->look(args);
		set(Stede::WITHIN_PARAM, 0.f);
		m->look(args);
		const bool buttonLetsGo = m->outer.load() == -1;
		unplug(Stede::WITHIN_INPUT);
		check(buttonLetsGo, "and the button still lets go while the gate is high");
		fresh();
		plug(Stede::REVERSE_INPUT, 10.f);
		m->look(args);
		const bool back = Want::from(m->wanted.load()).reverse && m->lights[Stede::REVERSE_LIGHT].getBrightness() == 1.f;
		set(Stede::REVERSE_PARAM, 1.f);
		m->look(args);
		const bool forth = !Want::from(m->wanted.load()).reverse && m->lights[Stede::REVERSE_LIGHT].getBrightness() == 0.f;
		plug(Stede::REVERSE_INPUT, 0.5f);
		m->look(args);
		const bool heldHigh = !Want::from(m->wanted.load()).reverse;
		plug(Stede::REVERSE_INPUT, 0.f);
		m->look(args);
		check(back && forth && heldHigh && Want::from(m->wanted.load()).reverse,
			"the REVERSE gate: while high the response is backwards, or forwards if the button has it backwards; it is high from 1 V until it falls to 0.1 V");

		// ---- the maker, left to itself
		fresh();
		set(Stede::MIX_PARAM, 1.f);
		m->paused.store(false);
		auto wait = [&](const char* what) {
			m->look(args);
			const uint64_t key = m->wanted.load();
			const auto t0 = std::chrono::steady_clock::now();
			double took = -1.0;
			for (int i = 0; i < 10000; i++) {
				run(64);
				if (m->reverb.sounding() == key) {
					took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
					break;
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			}
			forget();
			check(took >= 0.0 && took < 5.0, string::f("%s: made ready by the maker and taken up in %.0f ms", what, 1000.0 * took));
			return took;
		};
		choose(sites().first[2] + 9);
		wait("a long room not made ready before (the slip's ground floor, binaural)");
		choose(sites().first[5]);
		wait("a room of the house");
		choose(ground);
		const double again = wait("the slip's ground floor again, which was kept");
		choose(shelter);
		set(Stede::WITHIN_PARAM, 1.f);
		m->look(args);
		set(Stede::WITHIN_PARAM, 0.f);
		choose(ground);
		wait("the slip within the shelter");
		set(Stede::SIZE_PARAM, 0.8f);
		wait("and that made larger");
		check(again < 0.25, "a room that was kept is back in under a quarter of a second");
		bool shown = false;
		{
			std::lock_guard<std::mutex> lock(m->shownLock);
			shown = m->shownKernel && m->shownKernel->key == m->wanted.load();
		}
		check(shown && !m->shownBusy.load(), "and the screen has the picture of what is sounding");

		// ---- everything at once
		for (int i = 0; i < Stede::PARAMS_LEN; i++)
			set(i, m->paramQuantities[i]->getMaxValue());
		set(Stede::DUCK_PARAM, 0.5f); // (at full, sound this loud silences the room, and there would be nothing to see)
		// (REVERSE's button on and its gate high is forwards: backwards, a response this long gives nothing for seconds)
		for (int i = 0; i < Stede::INPUTS_LEN; i++)
			plug(i, 10.f);
		finite = true;
		forget();
		uint32_t seed = 1;
		for (int i = 0; i < 96000; i++) {
			seed = seed * 1664525u + 1013904223u;
			m->inputs[Stede::IN_R_INPUT].setVoltage(10.f * ((float) (seed >> 8) / 8388608.f - 1.f));
			run(1, i % 3 ? 10.f : -10.f);
			if (i % 64 == 0)
				std::this_thread::sleep_for(std::chrono::microseconds(200));
		}
		float most = 0.f, rang = 0.f;
		for (size_t i = 0; i < outL.size(); i++) {
			most = std::max(most, std::max(std::fabs(outL[i]), std::fabs(outR[i])));
			rang = std::max(rang, ring[i]);
		}
		check(finite && rang <= 10.f, string::f("every knob all the way up but DUCK, and 10 V at every jack: every output still a number (largest %.1f V, RING %.1f V)", most, rang));
		check(m->bypassRoutes.size() == 2, "bypassed, each input goes to its output");

		still();
		fresh();
		m->paused.store(false);
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelStede = createModel<Stede, StedeWidget>("Stede");
