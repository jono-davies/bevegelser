// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Swearm's sound engine: seven saws round one pitch, whose beating can be
// locked to a clock, which a gate can gather into one saw, whose spread goes
// on from detune into a chord, and which wander on a path that repeats; then
// grit, a drive, a low-pass filter, a sub and an ADSR, with three shared
// LFOs. Plain C++11, no Rack code, so it can be tested on its own (see
// test/test_swearm.cpp). Voltages follow Rack: 1 V/oct with C4 at 0 V, audio
// around +-5 V.
#pragma once
#include <cmath>
#include <cstdint>

namespace swearm {

const float FREQ_C4 = 261.6256f;
const int SAWS = 7;           // 3 is the middle one; 2 and 4, 1 and 5, 0 and 6 are the pairs round it
const int MIDDLE = 3;
const int BLOCK = 16;         // how often the slow things are worked out, in samples
const int WANDER_STEPS = 16;
const float FULL_SCALE = 5.f; // volts, one saw
const float CEILING = 12.f;   // volts, nothing leaves louder
const float GATHER_SECONDS = 0.003f;
const int DRIVE_TAPS = 31;    // the drive's filters, at twice the sample rate
const int DRIVE_DELAY = 15;   // what they hold a sample back by, in samples

// ---------------------------------------------------------------- pitch

enum Scale {
	SCALE_OFF, SCALE_CHROMATIC, SCALE_MAJOR, SCALE_MINOR, SCALE_HARMONIC_MINOR, SCALE_DORIAN, SCALE_PHRYGIAN,
	SCALE_MAJOR_PENTATONIC, SCALE_MINOR_PENTATONIC, NUM_SCALES
};
const char* scaleName(int scale);
const char* noteName(int note); // 0 = C
// The nearest note of the scale, in volts. `root` is 0 (C) to 11 (B).
float quantise(float volts, int scale, int root);
// The third and the fifth over a note, in semitones: the scale's own, or a
// major third and a perfect fifth with the scale off. `volts` is the note.
void chordOver(float volts, int scale, int root, int& third, int& fifth);

// ---------------------------------------------------------------- laws

// SPREAD's first half: how far out the outer pair is, in cents, 0 to 100.
float outerCents(float spread);
// Where a saw sits, in semitones from the middle one; and `chord`, how far
// (0 to 1) it has left its detune for its note of the chord.
float sawSemis(int saw, float spread, int third, int fifth, float& chord);
inline float sawSemis(int saw, float spread, int third, int fifth) {
	float chord;
	return sawSemis(saw, spread, third, fifth, chord);
}
inline int rankOf(int saw) { return saw < MIDDLE ? MIDDLE - saw : saw - MIDDLE; } // 0 the middle, 3 the outer pair

enum InTime { IN_FREE, IN_BEAT, IN_2_BEATS, IN_BAR, IN_2_BARS, IN_4_BARS, NUM_IN_TIME };
int inTimeBeats(int inTime);    // 0 for free
const char* inTimeName(int inTime);

float cutoffOctaves(float knob); // 0 to 1: 20 Hz to 20 kHz, in octaves from C4
float cutoffHz(float knob);
float attackSeconds(float knob); // 1 ms to 5 s
float decaySeconds(float knob);  // 5 ms to 10 s, the time to fall 60 dB; release is the same
float bloomSeconds(float knob);  // 0, then 10 ms to 8 s
float driveGain(float knob);     // 1 to 31.6
float gritBlep(float knob);      // how much of the band-limiting is left, 1 to 0
float gritHold(float knob);      // how many samples each is held for, 1 to 12
const float WANDER_CENTS = 40.f;
const float ENV_OCTAVES = 5.f;

// ---------------------------------------------------------------- what the voices share

enum LfoSpeed { LFO_OFF = -1, LFO_SLOW, LFO_MEDIUM, LFO_FAST };
const int NUM_LFOS = 3; // to SPREAD, to CUTOFF, to WIDTH
extern const float LFO_FREE_HZ[NUM_LFOS][3];
extern const float LFO_SYNC_CYCLES[NUM_LFOS][3]; // cycles in a beat
const float LFO_SPREAD_DEPTH = 0.2f;  // of the knob
const float LFO_CUTOFF_DEPTH = 2.f;   // octaves
const float LFO_WIDTH_DEPTH = 0.5f;

// The clock, the LFOs and the wander: one for the module. Call process()
// once a sample, before the voices.
struct Common {
	// the clock
	bool clockHigh = false, haveLast = false;
	double since = 0.0;   // seconds since the last pulse
	double period = 0.0;  // seconds between pulses; 0 = not known
	double rate = 0.0;    // beats a second, as steered to stay in step
	double beat = 0.0;    // beats since the clock was found
	double beatStep = 0.0; // how far it moved this sample
	bool locked = false;
	// the LFOs, 0 to 1
	double lfoPhase[NUM_LFOS] = {};
	float lfo[NUM_LFOS] = {};
	// the wander: this sample's push for each saw, -1 to 1
	uint32_t pattern = 1;
	double freeStep = 0.0;
	float push[SAWS] = {};

	void reset();
	void process(float dt, bool clockConnected, float clockVolts, const int speed[NUM_LFOS], bool sync);
	float lfoRate(int lfo, int speed, bool sync) const; // Hz, as running now
	// Where a saw is on a step of the pattern, -1 to 1 (the same at step 16 as at 0).
	float place(int saw, int step) const;
};

// ---------------------------------------------------------------- a voice

struct VoiceInput {
	float pitch = -1.f;      // volts, the middle saw (C4 = 0)
	int third = 4, fifth = 7; // the chord over the note, in semitones
	float spread = 0.3f;     // 0 to 1 (LFO already added)
	float mix = 0.5f;        // 0 the middle saw alone, 1 the six round it alone
	float width = 0.7f;      // 0 to 1 (LFO already added)
	float wander = 0.f;      // 0 to 1
	float bloom = 0.f;       // 0 to 1, the knob
	bool gather = false;
	int inTime = IN_FREE;
	float sub = 0.f;         // 0 to 1
	float grit = 0.f;        // 0 to 1
	float drive = 0.f;       // 0 to 1
	float cutoff = 6.f;      // octaves from C4 (CV and LFO already added)
	float resonance = 0.f;   // 0 to 1
	float env = 0.f;         // 0 to 1: how far the envelope opens the filter
	float attack = 0.1f, decay = 0.5f, sustain = 0.8f, release = 0.5f; // the knobs, 0 to 1
	bool gate = false;
	bool gateConnected = false; // nothing in GATE: the envelope stands open
};

struct Voice {
	// the saws
	double phase[SAWS] = {}, inc[SAWS] = {};
	float lockCycles[SAWS] = {};      // cycles in a beat, from IN TIME
	float gainL[SAWS] = {}, gainR[SAWS] = {};
	double oldPhase[SAWS] = {}, oldInc[SAWS] = {};
	float oldLock[SAWS] = {}, oldL[SAWS] = {}, oldR[SAWS] = {}, oldNorm = 0.f;
	float oldFade = 0.f, oldFadeStep = 0.f;
	float norm = 0.f, normStep = 0.f;
	float blep = 1.f;
	double subPhase = 0.0, oldSubPhase = 0.0, subInc = 0.0;
	float bloomAt = 1.f;              // 0 to 1 since the gate
	int blockAt = 0;
	bool started = false;
	// after the saws
	float hp[2] = {}, hpA = 0.f;      // the high-pass under the lowest saw
	float holdPhase = 1.f, holdStep = 1.f, held[2] = {};
	float up[2][DRIVE_TAPS / 2 + 1] = {}; // the drive: what went in, newest first
	float down[2][DRIVE_TAPS] = {};
	float dry[2][DRIVE_DELAY] = {};
	int upAt = 0, downAt = 0, dryAt = 0;
	float driveAmount = 0.f, driveGainNow = 1.f, driveBias = 0.f, driveLevel = 1.f;
	float dc[2] = {}, dcA = 0.f;      // what the lopsided drive leaves standing is taken out again
	float s[2][4] = {};               // the filter, four stages a side
	float g = 0.f, gStep = 0.f, k = 0.f, kStep = 0.f;
	float subGain = 0.f, subStep = 0.f;
	// the envelope
	float env = 0.f;
	int stage = 0;                    // 0 idle or released, 1 attack, 2 decay and sustain
	bool gateWas = false;
	float aCoef = 0.f, dCoef = 0.f, rCoef = 0.f, openCoef = 0.f, sustain = 0.f;
	bool idle = false;
	// for the screen
	float semis[SAWS] = {}, level[SAWS] = {};
	float coherence = 0.f;

	void reset();
	void process(const VoiceInput& in, const Common& common, float sampleRate, float& left, float& right);
	float envelope() const { return env > 1.f ? 1.f : env; }

private:
	void refresh(const VoiceInput& in, const Common& common, float sampleRate, bool exact);
	void gatherNow();
	void quiet();
};

} // namespace swearm
