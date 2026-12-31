// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Æðm's choir: up to sixteen singers to a part, four parts. A singer is a
// train of pulses at their own pitch; the singers of a part are shared
// among four throats, each five resonances set by the vowel and the
// throat's size: the lowest lets through what is under it, which is the
// body of the voice; the others are each two stages in a row, for steep
// sides. Each singer is a little off the note, has a vibrato and a
// way in of their own, and lungs: they run out of breath, and breathe in
// turn or together. Sung long without rest the choir tires and sinks flat.
// No Rack code.
#pragma once
#include <cstdint>

namespace aethm {

const int PARTS = 4, SINGERS = 16, THROATS = 4, FORMANTS = 5;
const float C4 = 261.6256f;
const float SCATTER_MOST = 60.f;   // cents
const float VIBRATO_MOST = 100.f;  // cents either way
const float ENTRY_MOST = 0.15f;    // seconds
const float LUNGS_LEAST = 3.f, LUNGS_MOST = 40.f;     // seconds a breath lasts at full voice
const float LISTEN_LEAST = 0.03f, LISTEN_MOST = 10.f; // seconds to close in on a new note
const float THROAT_LEAST = 0.6f, THROAT_MOST = 1.6f;  // times every resonance
const float FLAT_MOST = 200.f;     // cents the choir can sink
const float REST_FILLS = 0.5f;     // seconds of rest that fill empty lungs
const float SPENT = 0.15f;         // of the lungs: under this a singer is at the end of them

// The vowels, in the order of the knob: 0 HUM, 1 OO, 2 OH, 3 AH, 4 EH, 5 EE, and anywhere between.
const float VOWEL_MOST = 5.f;
const char* vowelName(float vowel);
struct Mouth {
	float hz[FORMANTS], db[FORMANTS], wide[FORMANTS];
};
// A vowel's five resonances for a throat between a bass's (small 0) and a soprano's (small 1).
void mouthFor(float vowel, float small, Mouth& out);
// The same for a throat of a size, singing a note: a singer opens the mouth so that the lowest resonance is never
// under the note, and the second keeps clear of the first.
void mouthFor(float vowel, float small, float factor, float noteHz, Mouth& out);
// How small a throat sings a note: 0 at an octave under middle C and below, 1 at an octave over and above.
float smallFor(float volts);

float lungsOf(float knob);   // 0..1 to seconds
float listenOf(float knob);  // 0..1 to seconds
float throatOf(float knob);  // 0..1 to a factor
float soft(float volts);     // as it is up to 6 V, bent over above, never past 10 V

struct Controls {
	int singers = 8;        // to a part
	float vowel = 3.f;      // 0 to 5
	float throat = 1.f;     // a factor
	float loud = 0.75f;     // 0 to 1
	float scatter = 15.f;   // cents
	float listen = 0.33f;   // seconds
	float vibrato = 16.7f;  // cents either way
	float entry = 0.04f;    // seconds
	float lungs = 12.f;     // seconds
	float together = 0.f;   // 0 staggered to 1 all at once
	float breath = 0.2f;    // 0 to 1: how much breath is heard
	float tire = 0.f;       // 0 never to 1
	float width = 0.75f;    // 0 to 1
};

struct PartIn {
	float volts = 0.f;    // the note, 1 V/oct, 0 V middle C
	float gate = 0.f;     // volts: high from 1 V, low again at 0.1 V; its height is how hard the part sings
	bool patched = false; // a part with no gate cable is silent
};

struct Output {
	float left = 0.f, right = 0.f, part[PARTS] = {0.f, 0.f, 0.f, 0.f};
	float air = 10.f;  // volts: how full the lungs are, taken together
	float flat = 0.f;  // volts at 1 V/oct: how far the choir has sunk (0 or under)
	bool gasp = false; // true for the one sample
};

// What can be seen of a singer.
struct Seen {
	bool member = false, breathing = false;
	float lung = 1.f, level = 0.f, cents = 0.f, hz = 0.f;
};

class Choir {
public:
	Choir();
	void setRate(float sampleRate);
	void reset(uint32_t seed); // everyone silent, rested and in tune
	void breathe();            // everyone who is singing breathes now
	void giveNote();           // the pitch comes back up
	void process(const Controls& c, const PartIn in[PARTS], Output& out);

	Seen seen(int part, int k) const;
	float tiredness() const { return tired; }
	float flatCents() const { return flat; }
	bool sings(int part) const { return gateWas[part]; }
	int breathingIn(int part) const;

private:
	struct Singer {
		// a character of their own, the same in every performance
		float bias = 0.f, late = 0.f, capacity = 1.f, breathTime = 0.5f, vibRate = 5.5f, vibDepth = 1.f, glideTime = 0.04f, attack = 0.07f, release = 0.18f, vibOnset = 0.35f;
		// where they are now
		bool singing = false, afterBreath = false, member = false;
		float startIn = -1.f, stopIn = -1.f, breathLeft = 0.f;
		float lung = 1.f, need = 0.3f;
		float level = 0.f, intake = 0.f;
		float glide = 0.f, land = 0.f, wander = 0.f, wanderTo = 0.f, wanderIn = 0.f, vibAge = 0.f, vibPhase = 0.f;
		float cents = 0.f, hz = C4;
		// the sound
		float phase = 0.f, inc = 0.f, amp = 0.f, da = 0.f, last = 0.f;
	};
	struct Throat {
		float vowel = 3.f, small = 0.5f, factor = 1.f, note = 0.f, lag = 0.08f;
		float a1[FORMANTS] = {}, a2[FORMANTS] = {}, gain[FORMANTS] = {}, again[FORMANTS] = {};
		float y1[FORMANTS] = {}, y2[FORMANTS] = {}, z1[FORMANTS] = {}, z2[FORMANTS] = {};
		float x1 = 0.f, x2 = 0.f, tilt = 0.f, tiltG = 1.f, noiseG = 0.002f, low = 0.f, lowG = 0.09f;
		float noise = 0.f, noiseTo = 0.f, left = 0.7071f, right = 0.7071f, even = 1.f, evenTo = 1.f;
		bool set = false;
	};

	float rate = 48000.f;
	int block = 16, tick = 0, turn = 0;
	uint32_t rng = 0x2545F491u, hiss = 0x9E3779B9u;
	double clock = 0.0;
	Singer singers[PARTS][SINGERS];
	Throat throats[PARTS][THROATS];
	bool gateWas[PARTS] = {false, false, false, false};
	float noteWas[PARTS] = {0.f, 0.f, 0.f, 0.f}, height[PARTS] = {1.f, 1.f, 1.f, 1.f}, noteNow[PARTS] = {0.f, 0.f, 0.f, 0.f};
	int quiet[PARTS] = {0, 0, 0, 0}, first[PARTS] = {0, 0, 0, 0};
	double starts[PARTS][SINGERS];
	int startAt[PARTS] = {0, 0, 0, 0};
	double gasped[PARTS];
	float tired = 0.f, flat = 0.f, air = 10.f;
	float share = 0.f; // each singer's share of a part's loudness, which follows the number of them; 0 before it is known
	bool breatheNow = false, gaspNow = false;

	float chance();   // 0 up to 1
	float normal();   // about nothing, spread 1
	void control(const Controls& c, const PartIn in[PARTS]);
	void beginBreath(int part, Singer& s, float together);
};

} // namespace aethm
