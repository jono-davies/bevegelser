// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// The sound of the weather in a place: the wind, what it moves, the rain and
// what it falls on, thunder, water, birds and insects. All of it is made
// here; none of it is a recording. No Rack in this file.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace weder {

enum Place { WOOD, GARDEN, FIELD, MOOR, SHORE, MACHAIR, NUM_PLACES };
enum Layer { L_WIND, L_TREES, L_RAIN, L_THUNDER, L_WATER, L_BIRDS, L_INSECTS, NUM_LAYERS };
enum TreeKind { TREE_PLACE, OAK, BIRCH, PINE, REED, HEATHER, GRASS, NUM_TREES };
enum Ground { GROUND_PLACE, LEAF, EARTH, POOL, SLATE, TIN, GLASS, NUM_GROUNDS };
enum WaterKind { WATER_PLACE, BURN, DRIP, SHINGLE, SAND, NUM_WATERS };

const char* placeName(int place);
const char* layerName(int layer);
const char* treeName(int kind);     // "AS THE PLACE" for the first
const char* groundName(int ground); // POOL is shown as WATER
const char* waterName(int kind);
int treeOfPlace(int place);
int groundOfPlace(int place, float leaves); // a wood's rain falls on leaves while there are any
int waterOfPlace(int place);

// The broadleaved trees' year: how much leaf, 0 to 1, and how dry it is.
// `day` is the day of the year, 0 to 365.
float leavesOn(float day);
float leavesDry(float day);
// When the sun comes up and goes down, in hours, at Weder's latitude.
void sunTimes(float day, float& rise, float& set);

// The weather at this sample, as Weder has it or as the jacks say.
struct Air {
	float wind = 0.f;       // m/s, gusts and all
	float rain = 0.f;       // how hard, 0 to 1
	float degrees = 12.f;   // C
	float light = 0.6f;     // the sun dimmed by cloud, 0 to 1
	float day = 130.f;      // of the year, 0 to 365
	float hour = 9.f;       // 0 to 24, noon at 12
	bool hoursHeard = true; // false when a day is too short for its hours to be followed
	bool drop = false;      // one of Weder's own drops, this sample
	bool strike = false;    // a stroke of lightning, this sample
	float strikeFar = 0.f;  // how far off, 0 to 1
	float thunder = 0.f;    // the rumble's shape, 0 to 1
	float wetDays = 0.f;    // the rain of the last three days, mm
	bool hardFrost = false; // a third day of frost
};

struct Knobs {
	int place = WOOD;
	float tune = 0.f;   // octaves, -1 to 1
	float width = 1.f;  // 0 one point, 1 the whole width
	float level = 0.7f; // the whole place
	float layer[NUM_LAYERS] = {0.7f, 0.7f, 0.7f, 0.7f, 0.7f, 0.7f, 0.7f};
	float open = 0.5f;      // WIND: in the lee to out on the top
	int tree = TREE_PLACE;  // TREES
	int ground = GROUND_PLACE; // RAIN
	float far = 0.5f;       // THUNDER: nearer or farther than Weder says
	float flow = 0.4f;      // WATER
	int water = WATER_PLACE;
	float birds = 6.f;      // BIRDS: how many singers, 1 to 12
	float insects = 0.5f;   // INSECTS: how many
};

// ---------------------------------------------------------------- small parts

struct Rng {
	uint64_t s = 0x9E3779B97F4A7C15ull;
	void seed(uint64_t v) { s = v ? v : 0x9E3779B97F4A7C15ull; for (int i = 0; i < 4; i++) next(); }
	uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t) (s >> 32); }
	float uni() { return (float) (next() >> 8) * (1.f / 16777216.f); }
	float bi() { return 2.f * uni() - 1.f; }
	// noise for a filter, as loud through it at one sample rate as at another
	float white = 1.f;
	void setRate(float rate) { white = std::sqrt(rate / 48000.f); }
	float hiss() { return bi() * white; }
	float range(float a, float b) { return a + (b - a) * uni(); }
	bool chance(float p) { return uni() < p; }
	int pick(int n) { return (int) (uni() * (float) n) % (n > 0 ? n : 1); }
};

inline float clampf(float x, float a, float b) { return !(x > a) ? a : (x > b ? b : x); }
inline float smoothf(float x) { x = clampf(x, 0.f, 1.f); return x * x * (3.f - 2.f * x); }
// sin(2 pi p), p from 0 to 1, near enough for a voice
inline float sine(float p) {
	const float t = p - 0.5f;
	float s = 8.f * t - 16.f * t * std::fabs(t);
	s = 0.225f * (s * std::fabs(s) - s) + s;
	return -s;
}

struct OnePole {
	float y = 0.f, a = 1.f;
	void set(float hz, float rate) { a = 1.f - std::exp(-6.2831853f * hz / rate); }
	float low(float x) { y += a * (x - y); return y; }
	float high(float x) { y += a * (x - y); return x - y; }
};

// A state variable filter. band() peaks at one; ring() peaks at Q; kick() strikes it.
struct Svf {
	float g = 0.1f, k = 1.f, a1 = 0.f, a2 = 0.f, a3 = 0.f, ic1 = 0.f, ic2 = 0.f, lp = 0.f;
	void set(float hz, float q, float rate) {
		g = std::tan(3.14159265f * clampf(hz, 10.f, 0.45f * rate) / rate);
		k = 1.f / (q > 0.05f ? q : 0.05f);
		a1 = 1.f / (1.f + g * (g + k));
		a2 = g * a1;
		a3 = g * a2;
	}
	float ring(float x) {
		const float v3 = x - ic2;
		const float v1 = a1 * ic1 + a2 * v3;
		const float v2 = ic2 + a2 * ic1 + a3 * v3;
		ic1 = 2.f * v1 - ic1;
		ic2 = 2.f * v2 - ic2;
		lp = v2;
		return v1;
	}
	float band(float x) { return k * ring(x); }
	float low(float x) { ring(x); return lp; }
	void kick(float a) { ic1 += a; }
	void clear() { ic1 = ic2 = lp = 0.f; }
};

// Bubbles: short tones that rise as they die. Rain on water, a burn, a drip.
struct Bubbles {
	static const int MOST = 48;
	struct One { float phase = 0.f, hz = 0.f, rise = 0.f, amp = 0.f, fall = 0.f, l = 0.f, r = 0.f; };
	One b[MOST];
	float rate = 48000.f;
	void add(float hz, float seconds, float amp, float pan, float rise);
	void process(float& l, float& r);
	int sounding() const;
};

// ---------------------------------------------------------------- the layers

struct Wind {
	Rng rng;
	float rate = 48000.f;
	Svf a[2], b[2], whistle[3], low;
	OnePole lee[2];
	float wob = 0.f, wobTo = 0.f, buff = 0.f, buffTo = 0.f, loud = 0.f, buffet = 0.f, whistleGain[3] = {};
	int untilWob = 0, untilBuff = 0;
	void setRate(float r) { rate = r; rng.setRate(r); }
	void control(const Air& air, const Knobs& k, int samples);
	void process(const Knobs& k, float& l, float& r);
};

struct Trees {
	struct Stand {
		int kind = OAK;
		float share = 1.f;
		Svf leaf[2][4], twig[2];
		float tapChance = 0.f, tapAmp = 1.f, twigGain = 0.f, swell = 1.f, swellTo = 1.f;
		int untilSwell = 0;
	};
	Rng rng;
	float rate = 48000.f;
	Stand stand[2];
	// a bough creaking
	Svf creak[2];
	float creakLeft = 0.f, creakLasts = 1.f, creakHz = 150.f, creakBend = 0.f, creakPhase = 0.f, creakChance = 0.f;
	// a bough breaking
	Svf thump;
	float crackLeft = 0.f, crackChance = 0.f, shower = 0.f;
	bool broke = false; // true for the one sample
	void setRate(float r) { rate = r; rng.setRate(r); }
	void control(const Air& air, const Knobs& k, int samples);
	void process(float& l, float& r);
};

struct Rain {
	Rng rng;
	float rate = 48000.f;
	Svf tap[2][4], bed[2], hard[2];
	float tapGain[4] = {}, midChance = 0.f, nearChance = 0.f, bedGain = 0.f, dripChance = 0.f;
	int taps = 1, ground = EARTH;
	float wet = 0.f, hush = 0.f, snow = 0.f, tune = 1.f, liquid = 0.f;
	bool hail = false;
	float sinceThunder = 100.f;
	struct Bounce { float wait = 0.f, amp = 0.f, pan = 0.f; };
	Bounce bounce[8];
	Bubbles bubbles;
	void setRate(float r) { rate = r; rng.setRate(r); bubbles.rate = r; }
	void control(const Air& air, const Knobs& k, int samples);
	void process(const Air& air, float& l, float& r);
	void nearDrop(float amp, float pan);
};

struct Thunder {
	Rng rng;
	float rate = 48000.f;
	Svf lowpass[2], body[2], tear[2];
	OnePole crackHigh[2];
	float roll = 1.f, rollTo = 1.f, far = 0.5f, gain = 1.f;
	int untilRoll = 0;
	struct Crack { float wait = -1.f, amp = 0.f; };
	Crack waiting[4];
	float crack = 0.f, tearing = 0.f, tearAmp = 0.f;
	void setRate(float r) { rate = r; rng.setRate(r); }
	void control(const Air& air, const Knobs& k, int samples);
	void process(const Air& air, const Knobs& k, float& l, float& r);
};

struct Water {
	Rng rng;
	float rate = 48000.f;
	int kind = BURN;
	Bubbles bubbles;
	Svf wash[2], roar[2], rush[2], pebble[2][6], hiss[2], ice[2];
	float flow = 0.f, still = 0.f, bubbleChance = 0.f, tune = 1.f, dripChance = 0.f, iceChance = 0.f;
	// the sea
	float wave = 0.f, period = 8.f, height = 0.f, lean = 0.f, rushGain = 0.f, drag = 0.f;
	// a drip's echoes
	struct Echo { float wait = 0.f, hz = 0.f, amp = 0.f, pan = 0.f; };
	Echo echo[4];
	void setRate(float r) { rate = r; rng.setRate(r); bubbles.rate = r; }
	void control(const Air& air, const Knobs& k, float wet, int samples);
	void process(float& l, float& r);
};

struct Insects {
	Rng rng;
	float rate = 48000.f;
	struct Bee { bool on = false; float age = 0.f, lasts = 3.f, hz = 190.f, phase = 0.f, from = -1.f, to = 1.f, wobble = 0.f; };
	Bee bee[3];
	OnePole beeLow[2];
	struct Hopper { float pan = 0.f, wait = 3.f, left = 0.f, lasts = 2.f, scrape = 0.f, far = 1.f; int n = 0; };
	Hopper hopper[4];
	Svf scrape[2];
	struct Midge { float phase = 0.f, hz = 800.f, hzTo = 800.f, amp = 0.f, ampTo = 0.f, pan = 0.f; int until = 0; };
	Midge midge[4];
	float bees = 0.f, hoppers = 0.f, midges = 0.f, pace = 5.5f, tune = 1.f, beeChance = 0.f;
	void setRate(float r) { rate = r; rng.setRate(r); }
	void control(const Air& air, const Knobs& k, int samples);
	void process(float& l, float& r);
};

// ---------------------------------------------------------------- the birds

enum { NUM_BIRDS = 21, MOST_SINGERS = 12, MOST_NOTES = 48 };

// One kind of bird: where its voice sits, how its song is built, and when
// and where it is heard. The figures for pitch and time were measured.
struct Species {
	const char* name;
	int song;            // how a verse is built (see Birds.cpp)
	float low, high;     // Hz: the span its notes are pitched in
	float noteLeast, noteMost; // seconds
	float gapLeast, gapMost;   // seconds, between notes
	int notesLeast, notesMost; // to a verse
	float waitLeast, waitMost; // seconds, between verses
	float slur;          // semitones a note may bend
	float rough;         // 0 a clean tone, 1 a rasp
	float buzz;          // Hz: how fast a rough voice beats
	float loud;          // against the others
	float dawn;          // minutes before sunrise that it begins
	float byDay;         // how much it sings through the day, 0 to 1
	float dusk;          // how much at dusk
	float night;         // how much at night
	float months[12];    // how much in each month
	unsigned places;     // a bit for each place it is heard in
	int flock;           // how many may call at once from one seat
	float height;        // 0 near, 1 far off or overhead
};
const Species& species(int which);
// How much a kind of bird sings now, 0 to 1: its place, month, hour and the weather.
float singsNow(int which, const Air& air, int place);

struct Birds {
	struct Note { float at, lasts, from, to, amp, trill, depth; };
	struct Singer {
		int kind = -1;
		float pan = 0.f, far = 0.3f;
		Note note[MOST_NOTES];
		int notes = 0, next = 0;
		float clock = 0.f, wait = 1.f, verseLasts = 0.f;
		bool singing = false;
		float phase = 0.f, pulse = 0.f, trillPhase = 0.f, age = 0.f, hz = 0.f;
		int playing = -1;
		Svf form[2];
		OnePole air;
		float hushed = 0.f, stay = 0.f, gl = 0.7f, gr = 0.7f, gain = 1.f, lift = 1.f, buzzPhase = 0.f;
		// what a kind remembers between verses
		float phraseHz[4] = {}, phraseLasts[4] = {};
		int phrase = 0;
	};
	Rng rng;
	float rate = 48000.f;
	Singer singer[MOST_SINGERS];
	float tune = 1.f;
	float sings[NUM_BIRDS] = {};
	int untilLook = 0;
	bool note = false;  // true for the one sample: the nearest singer began a note
	float noteHz = 0.f; // and its pitch
	uint32_t heard = 0; // a bit for each kind singing now
	int seats = 0;
	void setRate(float r) { rate = r; rng.setRate(r); }
	void seed(uint64_t v);
	void hush();        // every bird falls silent, and comes back in its own time
	void control(const Air& air, const Knobs& k, float snow, int samples);
	void process(float& l, float& r);
	void write(Singer& s);      // a new verse
	void seat(Singer& s, int place); // who sits here
};

// ---------------------------------------------------------------- the whole place

struct Heard {
	float left = 0.f, right = 0.f;        // volts, with every layer in
	float layerLeft[NUM_LAYERS] = {};     // volts, each layer after its LEVEL
	float layerRight[NUM_LAYERS] = {};
	bool song = false;   // the nearest bird began a note
	float songHz = 0.f;
	bool broke = false;  // a bough broke
	float env = 0.f;     // how loud the place is, 0 to 10 V
	uint32_t birds = 0;  // a bit for each kind of bird singing
	float snow = 0.f;    // 0 to 1: how far the snow has hushed it
};

struct Outdoors {
	Wind wind;
	Trees trees;
	Rain rain;
	Thunder thunder;
	Water water;
	Birds birds;
	Insects insects;
	float rate = 48000.f;
	int tick = 0;
	OnePole hush[NUM_LAYERS][2];
	float env = 0.f;
	static const int EVERY = 16; // samples between looks at the knobs and the weather

	Outdoors() { seed(1); setRate(48000.f); }
	void setRate(float sampleRate);
	void seed(uint64_t v); // chance: a different seed, a different day
	void reset();
	void hushBirds() { birds.hush(); }
	// `inMix[i]` false leaves that layer out of left and right.
	void process(const Air& air, const Knobs& k, const bool* inMix, Heard& out);
};

} // namespace weder
