// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Windhearpe's harp: up to eight strings in a wind. A wire in a wind is
// pushed to and fro at a rate that goes by the wind's speed over the wire's
// thickness; when that rate comes near one of a string's harmonics, that
// harmonic swells, holds on while the wind stays near it, and rings away
// when the wind has gone past. Each harmonic is a sine. The wire's own
// whistle is a band of noise; the box is three resonances. No Rack code.
#pragma once
#include <cstdint>

namespace windhearpe {

const int STRINGS = 8, HARMONICS = 24, TUNINGS = 5;
const float C4 = 261.6256f;
const float MS_PER_VOLT = 2.f;          // the wind: 10 V is 20 m/s
const float CALM = 0.4f;                // volts of wind under which nothing sings
const float FULL_AT = 5.f;              // volts of wind at which a string is as loud as it gets
const float WIRE_LEAST = 0.5f, WIRE_MOST = 4.f;   // harmonics to a volt of wind
const float THINNEST = 3.f;             // with GAUGE at full, the thickest string is this many times the thinnest
const float STRAY_MOST = 30.f;          // cents
const float SWELL_LEAST = 0.2f, SWELL_MOST = 8.f; // seconds
const float RING_LEAST = 0.5f, RING_MOST = 20.f;  // seconds
const float SNAP_LEAST = 4.f, SNAP_MOST = 10.f;   // volts of wind
const float TOP_HZ = 14000.f;           // no harmonic sings above this
const float GAIN = 7.f;                 // one string alone, full on its first harmonic: volts
const float SNAP_SPREAD = 3.f;          // with GAUGE at full, the thickest string breaks in this many volts more wind than the thinnest

const char* tuningName(int tuning);
float tuningSemis(int tuning, int string);  // a string's note over the harp's
float strayOf(int string);                  // -1 to 1: how far off this string is, of what STRAY allows
float thinOf(int string);                   // 0 the thickest of the eight to 1 the thinnest
float gaugeOf(float gauge, int string);     // how much faster this string is pushed than WIRE says
float wireOf(float knob);                   // 0..1 to harmonics a volt
float swellOf(float knob);                  // 0..1 to seconds
float ringOf(float knob);                   // 0..1 to seconds
bool snapOf(float knob, float& volts);      // 0..1 to the wind that breaks strings; false at never
// How near to a harmonic the pushing must come for it to begin (take), and how far below and above it may go
// before a singing harmonic lets go, in harmonics, for HOLD from 0 to 1.
void holdOf(float hold, float& take, float& below, float& above);
// How much of a wind from one quarter a harp facing another feels: 1 across the strings, 0 along them.
// West and south as volts of any size; facing by the compass in degrees (0 north, 90 east).
float across(float west, float south, float facingDegrees);
float soft(float volts); // as it is up to 6 V, bent over above, never past 10 V

struct Controls {
	int strings = 6;
	int tuning = 0;
	float volts = -2.f;     // the harp's note, 1 V/oct, 0 V middle C
	float stray = 4.f;      // cents
	float wire = 1.5f;      // harmonics a volt
	float gauge = 0.5f;     // 0 to 1
	float wind = 0.f;       // volts, 0 to 10
	float gust = 0.3333f;   // 0 to 1
	bool directed = false;  // whether west and south say where the wind is from
	float west = 0.f, south = 0.f;
	float facing = 225.f;   // degrees
	float hold = 0.5f;      // 0 to 1
	float swell = 1.5f;     // seconds
	float ring = 4.f;       // seconds
	float air = 0.2f, box = 0.5f, width = 0.75f; // 0 to 1
	bool snaps = false;     // whether strings break
	float snap = 10.f;      // volts of wind at which the thinnest begins to
};

struct Output {
	float left = 0.f, right = 0.f;
	float sings = 0.f;   // 0 to 10 V: how loud the harp is
	float felt = 0.f;    // 0 to 10 V: the wind it feels
	bool snapped = false; // true for the one sample
};

// What can be seen of a string.
struct Seen {
	bool member = false, broken = false;
	int harmonic = 0, other = 0;       // the loudest harmonic and the next, 0 for none
	float level = 0.f, otherLevel = 0.f; // 0 to 1
	int held = 0;                      // the harmonic the wind has hold of now, 0 for none
	float pushed = 0.f;                // where the wind's pushing is, in this string's harmonics
	float thick = 1.f;                 // 1 the middle; more is thicker
	float hz = 0.f;                    // the string's own note
};

class Harp {
public:
	Harp();
	void setRate(float sampleRate);
	void reset(uint32_t seed); // every string whole and still, no wind
	void mend();               // broken strings are put back
	void process(const Controls& c, Output& out);

	Seen seen(int string) const;
	float feltNow() const { return felt; }
	float acrossNow() const { return crossing; }
	int brokenCount() const;
	int brokenMask() const;        // a bit for each string that is broken
	void setBrokenMask(int mask);  // as a saved patch had them

private:
	struct String {
		float to[HARMONICS + 1] = {}, cur[HARMONICS + 1] = {}, da[HARMONICS + 1] = {};
		float re[HARMONICS + 1] = {}, im[HARMONICS + 1] = {}, cw[HARMONICS + 1] = {}, sw[HARMONICS + 1] = {};
		bool live[HARMONICS + 1] = {};
		int list[HARMONICS] = {}, count = 0;
		int held = 0;
		bool broken = false, member = false;
		float hz = 0.f, pushed = 0.f, thick = 1.f;
		// the whistle
		float a1 = 0.f, a2 = 0.f, g = 0.f, y1 = 0.f, y2 = 0.f, x1 = 0.f, x2 = 0.f, noise = 0.f, noiseTo = 0.f;
		float crack = 0.f;
		float left = 0.7071f, right = 0.7071f;
	};
	struct Box {
		float a1[3] = {}, a2[3] = {}, g[3] = {}, y1[3] = {}, y2[3] = {}, x1 = 0.f, x2 = 0.f;
	};

	float rate = 48000.f;
	int block = 32, tick = 0;
	uint32_t rng = 0x2545F491u, hiss = 0x9E3779B9u;
	String strings[STRINGS];
	Box boxes[2];
	float gustFrom[4] = {}, gustTo[4] = {}, gustAt[4] = {};
	float felt = 0.f, crossing = 1.f, sings = 0.f, boxMix = 0.f, dry = 1.f, crackFall = 0.999f, noiseG = 0.002f, normNow = 1.f;
	bool mendNow = false, snappedNow = false;

	float chance();
	void control(const Controls& c);
};

} // namespace windhearpe
