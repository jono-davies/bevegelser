// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Dræn's sound engine: five saws, each tuned on its own over one root, that
// beat at a rate in Hz, push on each other in a ring and droop when the
// supply is starved; then a rough two-pole filter on each side, and three
// LFOs that can be sent to different places. Plain C++11, no Rack code, so
// it can be tested on its own (see test/test_draen.cpp). Voltages follow
// Rack: 1 V/oct with C4 at 0 V, audio around +-5 V.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>

namespace draen {

const float FREQ_C4 = 261.6256f;
const int SAWS = 5;
const int CHORDS = 8;
const int NUM_LFOS = 3;
const int BLOCK = 16;            // how often the slow things are worked out, in samples
const float FULL_SCALE = 5.f;    // volts
const float CEILING = 12.f;      // volts, nothing leaves louder
const float SAW_GAIN = 0.4f;     // one saw, of full scale: five together are about as loud as one oscillator
const float TUNE_LOW = -24.f, TUNE_HIGH = 36.f; // a saw's TUNE knob, in semitones over the root
const int TAPS = 31;             // the filter that brings the sound back from twice the sample rate

// ---------------------------------------------------------------- pitch

enum Scale {
	SCALE_OFF, SCALE_CHROMATIC, SCALE_MAJOR, SCALE_MINOR, SCALE_HARMONIC_MINOR, SCALE_DORIAN, SCALE_PHRYGIAN,
	SCALE_MAJOR_PENTATONIC, SCALE_MINOR_PENTATONIC, NUM_SCALES
};
const char* scaleName(int scale);
const char* noteName(int note); // 0 = C
// The nearest note of the scale, in volts. `root` is 0 (C) to 11 (B).
float quantise(float volts, int scale, int root);

enum Tuning { EQUAL, PURE, FREE, NUM_TUNINGS };
const char* tuningName(int tuning);
// A whole number of semitones as its exact ratio over the root, in semitones
// (a fifth is 7.0196, a major third 3.8631).
float pureSemis(int semis);
// IN KEY: the scale's own note for a saw's place in the chord, in semitones
// over `noteVolts` (the root, already on a note of the scale). A third stays
// a third, a seventh a seventh. In a scale of other than seven notes, the
// nearest note of the scale; with the scale off or chromatic, as it was.
int keyed(int semis, float noteVolts, int scale, int root);
// Where a saw sits over the root, in semitones, from its TUNE knob.
float sawSemis(float knob, int tuning, bool inKey, float noteVolts, int scale, int root);
// The same while a chord is moving the knob: between two semitones it is
// between where each of them would be, so that the saw slides and arrives
// exactly.
float sawSlide(float knob, int tuning, bool inKey, float noteVolts, int scale, int root);

// ---------------------------------------------------------------- chords

// What a chord button keeps: the saws' TUNE and LEVEL knobs and which are on.
struct Chord {
	float tune[SAWS];
	float level[SAWS];
	float on[SAWS]; // 0 or 1
};
struct ChordPreset {
	const char* name;
	int semis[SAWS];
};
extern const ChordPreset PRESETS[];
extern const int NUM_PRESETS;
extern const int FACTORY[CHORDS]; // which presets a new module's eight buttons hold
Chord presetChord(int preset);

// What some notes are called together: "Cmaj7", "Dm", "G5", and "Fm/C" when
// the lowest of them is not the chord's own root. `semis` is each note in
// semitones from a C, in any octave; where a note is and how many there are
// of it does not matter, only which notes they are and which is lowest.
// Nothing ("") if they are all one note, if they make no chord it knows, or
// if any is further than `slack` semitones from a whole number of semitones
// over the lowest.
std::string chordName(const float* semis, int count, float slack = 0.2f);

// The eight chords, and the move from one to another. As Blandan's scenes:
// follow() is called every block with where the buttons and the CV point,
// and when that has moved it carries `now` (the knobs) to the chord there.
struct Chords {
	Chord chord[CHORDS];
	float last = -1.f;  // where it pointed when last looked at; below 0 = not yet
	bool moving = false;
	float left = 0.f;   // seconds of the move still to go
	Chord shadow, target;

	Chords() { reset(); }
	void reset();
	void store(int n, const Chord& c);
	Chord at(float position) const; // between two chords: the tuning between them
	bool follow(float position, float glide, float dt, Chord& now);
	// Go to where `position` is though it has not moved: a chord's button pressed again, to have the chord back.
	void go(float position, float glide, const Chord& now);
	void jump() { last = -1.f; moving = false; } // forget where it was: nothing moves on the next look
};

// ---------------------------------------------------------------- laws

float glideSeconds(float knob);  // 0, then up to 20 s
float fadeSeconds(float knob);   // 5 ms to 20 s
float beatHz(float knob);        // one step: 0 to 4 Hz
float tangleDepth(float knob);   // how far a saw is pushed, as a share of its own pitch: 0 to 1.5
float driveGain(float knob);     // 1 to 31.6
float cutoffOctaves(float knob); // 0 to 1: 20 Hz to 20 kHz, in octaves from C4
float cutoffHz(float knob);
float resDamping(float knob);    // 2 (none) through 0 (it sings) to a little under
float levelGain(float knob);     // 0 to 1.25
float lfoHz(float knob);         // a cycle in five minutes to 20 Hz
float lfoBeats(float knob);      // with SYNC: beats in a cycle, 64 down to a quarter
extern const float BEAT_STEPS[SAWS];  // how many steps of BEAT each saw is shifted by
extern const float PAN_AT[SAWS];      // where each sits at full WIDTH, -1 to 1
const float DRIFT_CENTS = 20.f;
const float LFO_CUTOFF_OCTAVES = 3.f;
const float LFO_PITCH_SEMIS = 1.f;
const float LFO_NEXT_OCTAVES = 2.f;
const float LFO_KNOB = 0.5f;          // of the knob's travel, for the other places
const float STARVE_OCTAVES = 2.f;
const float KEY_AT = -2.f;            // volts: the root at which KEY leaves CUTOFF where it is (C2)

enum InTime { IN_FREE, IN_BEAT, IN_BAR, IN_4_BARS, NUM_IN_TIME };
int inTimeBeats(int inTime); // 0 for free
const char* inTimeName(int inTime);

enum Shape { SINE, TRIANGLE, RAMP, SQUARE, STEPS, WANDER, NUM_SHAPES };
const char* shapeName(int shape);
enum To { TO_OFF, TO_CUTOFF, TO_RES, TO_SPLIT, TO_DRIVE, TO_TANGLE, TO_BEAT, TO_WIDTH, TO_STARVE, TO_PITCH, TO_TIDE, TO_NEXT, NUM_TO };
const char* toName(int to);
enum Mode { LOW_PASS, BAND_PASS, NUM_MODES };

// ---------------------------------------------------------------- the clock

struct Clock {
	bool high = false, haveLast = false;
	double since = 0.0;    // seconds since the last pulse
	double period = 0.0;   // seconds between pulses; 0 = not known
	double rate = 0.0;     // beats a second, as steered to stay in step
	double beat = 0.0;     // beats since the clock was found
	double beatStep = 0.0; // how far it moved this sample
	bool locked = false;
	void process(float dt, bool connected, float volts);
};

// ---------------------------------------------------------------- the drone

struct Input {
	// pitch
	float voct = -2.f;          // volts at V/OCT, before the quantiser (C2 with no cable)
	int channels = 1;           // of the cable at V/OCT: with two or more, each saw has a note of its own
	float notes[SAWS] = {};     // those notes, volts, one for each of the first five channels
	int scale = SCALE_OFF, root = 0;
	float tune = 0.f;           // volts, added after the quantiser
	float glide = 0.f;          // the knob, 0 to 1
	int tuning = EQUAL;
	bool inKey = false;
	// the saws
	float semis[SAWS] = {0.f, 0.f, 0.f, 0.f, 0.f}; // the TUNE knobs
	float level[SAWS] = {1.f, 1.f, 1.f, 1.f, 1.f};
	bool on[SAWS] = {true, true, true, true, true};
	bool slide = false;         // a chord is moving the TUNE knobs, or CHORD's jack holds them between two chords
	float cv[SAWS] = {1.f, 1.f, 1.f, 1.f, 1.f};    // the level jacks, 0 to 1; 1 with no cable
	float fade = 0.f, width = 0.f;                 // knobs, 0 to 1
	// motion (knobs, 0 to 1, their CVs already added)
	float beat = 0.f, drift = 0.f, tangle = 0.f, starve = 0.f;
	int inTime = IN_FREE;
	// the filter
	float cutoff = 1.f;         // the knob
	float cutoffCv = 0.f;       // volts, 1 V/oct
	float res = 0.f, drive = 0.f, split = 0.f;
	int mode = LOW_PASS;
	bool key = false;
	// the LFOs
	float lfoRate[NUM_LFOS] = {0.5f, 0.5f, 0.5f};
	float lfoDepth[NUM_LFOS] = {};
	int lfoShape[NUM_LFOS] = {};
	int lfoTo[NUM_LFOS] = {};
	bool sync = false;
	// the clock
	bool clockConnected = false;
	float clock = 0.f;
	// level
	float volume = 0.9f;        // the LEVEL knob
	float volumeCv = 1.f;       // its jack, 0 to 1; 1 with no cable
};

struct Drone {
	Clock clock;
	// the saws
	double phase[SAWS] = {0.0, 0.37, 0.71, 0.13, 0.53}; // not all at the start together: five on one note are not one saw five times as loud
	double inc[SAWS] = {};        // cycles a step, at twice the sample rate
	float lockCycles[SAWS] = {};  // cycles in a beat, from IN TIME
	float note[SAWS] = {};        // volts, where GLIDE has each saw's note
	float noteTo[SAWS] = {}, noteRate[SAWS] = {};
	float gain[SAWS] = {}, gainTo[SAWS] = {}; // how loud each is, as FADE has it
	float fadeStep = 1.f;
	float tide[SAWS] = {1.f, 1.f, 1.f, 1.f, 1.f}, tideTo[SAWS] = {1.f, 1.f, 1.f, 1.f, 1.f};
	float panL[SAWS] = {}, panR[SAWS] = {};
	float was[SAWS] = {};         // what each saw last gave, for the one it pushes
	float tangle = 0.f;
	double driftAt[SAWS] = {};
	// the supply
	float loadFast = 0.f, loadSlow = 0.f, sag = 0.f, sagLevel = 1.f;
	// the drive and the filter, at twice the sample rate
	float driveNow = 1.f, driveTo = 1.f, driveLevel = 1.f, driveLevelTo = 1.f;
	float g[2] = {}, gStep[2] = {}, k = 2.f, kStep = 0.f;
	float s1[2] = {}, s2[2] = {}, bpWas[2] = {};
	int mode = LOW_PASS;
	float down[2][TAPS] = {};
	int downAt = 0;
	float volume = 0.f, volumeTo = 0.f;
	// the LFOs
	double lfoPhase[NUM_LFOS] = {};
	uint32_t lfoCycle[NUM_LFOS] = {};
	float lfo[NUM_LFOS] = {};     // -1 to 1, for the jacks
	float lfoRateNow[NUM_LFOS] = {}; // Hz
	// what is worked out every so often
	int blockAt = 0;
	bool started = false;
	uint32_t seed = 0x1234567u;
	// for the screen
	float hz[SAWS] = {};          // what each saw is playing
	float loud[SAWS] = {};        // 0 to 1

	void reset();
	void process(const Input& in, float sampleRate, float& left, float& right);

private:
	void refresh(const Input& in, float sampleRate, bool exact);
	void runLfos(const Input& in, float dt);
	float shapeAt(int lfo, int shape, double phase, uint32_t cycle, uint32_t salt) const;
};

} // namespace draen
