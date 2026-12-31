// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// The voices of the Hearm Expander: eight more drum voices on the frame of a
// voice of Hearm's. Each takes the same Settings (tune, decay, three of its
// own, drive, rust, level) and gives one sample at a time.
//
// Plain C++, no Rack: tested in test/test_hearmvoices.cpp.
#pragma once
#include "Hearm.hpp"
#include <cstddef>

namespace hearm {

enum ExtraKind { STRUCK, GRIT, ARC, MOTOR, BOX, DUST, THUD, SAMPLE, NUM_EXTRAS };
const char* extraName(int kind);

// What the three knobs of the voice's own (a, b, c) are:
//   struck  STUFF  wood to glass to metal    SHAPE  bar, skin, plate          BLOW   felt to hammer, and a bend
//   grit    THICK  how many grains           GRAIN  click, tick, ping         FALL   thinning, even, gathering
//   arc     BUZZ   sine, rectifier, buzz     SPARK  crackle                   FLICK  the arc stutters
//   motor   RUN    runs down, holds, spins up  AIR  tick, knock, breath       TEETH  weak and missing pulses
//   box     KIND   six sounds                TONE   dull to bright            BODY   click to ring
//   dust    RING   click to ping             DUST   the bed of crackle        OPEN   the bed ducks, or opens
//   thud    FAR    distance                  ROOM   the space                 WEIGHT knock to something felt
//   sample  START  where it begins           SPAN   how much is played        DROP   the speed falls
const char* extraControl(int kind, int control);     // control 0 to 2
const char* extraControlSays(int kind, int control); // a line saying what it does

// The pitch the voice has with TUNE at rest; for BOX it depends on the sound chosen. 0 for SAMPLE, which has none of its own.
float extraBaseHz(int kind, float a = 0.f);
// How many octaves a volt of the TUNE knob is. 1, but for MOTOR, whose knob runs from 4 to 400 pulses a second.
float extraTuneSpan(int kind);
// The time a hit takes to fall by 60 dB (for GRIT and MOTOR, how long it lasts).
float extraDecaySeconds(int kind, float decay);
// The share of the sag's supply that a full hit draws.
float extraSagCost(int kind);
// What the RUST knob is on a voice that has not had it chosen by hand.
int extraEffect(int kind);
// Where the knobs sit for a plain version of the voice: decay, a, b, c.
const float* extraRest(int kind);

// BOX's six sounds.
enum BoxKind { RIM, CLAVE, COWBELL, TAMBOURINE, GUIRO, MARACAS, NUM_BOX };
int boxKind(float a);
const char* boxName(int box);

// STRUCK: where the eight modes lie, as multiples of the lowest, for SHAPE 0 to 1.
const int STRUCK_MODES = 8;
void struckRatios(float shape, float* ratios);
// GRIT: how many grains THICK asks for.
int gritGrains(float thick);
// MOTOR: the share of its full speed it has `part` of the way through the hit (0 to 1), for RUN 0 to 1.
float motorSpeed(float run, float part);
// THUD: how late FAR makes it, in seconds.
float thudDelay(float far);

struct ExtraVoice {
	int kind = STRUCK;
	Rng rng;
	Damage damage;
	// DUST: whether its bed may sound (the module says: Hearm is running, or there is no Hearm).
	bool bed = true;
	// SAMPLE: the sound, in mono, at `fileRate`. Not owned.
	const float* sample = nullptr;
	std::size_t frames = 0;
	float fileRate = 0.f;

	ExtraVoice();
	void reset();
	// `accent` 0 to 1 scales the hit: its loudness, and how hard it meets the overdrive.
	void trigger(float accent, const Settings& s);
	// Shuts the voice in CHOKE_SECONDS, whatever its decay.
	void choke();
	// A hit is still going, or an effect is still ringing after one. DUST's bed is not a hit.
	bool sounding() const { return active || tail > 0.f; }
	// One sample, in volts.
	float process(const Settings& s, float sampleRate);
	// The hit began less than `seconds` ago.
	bool young(float seconds) const { return active && age < seconds; }
	float glow = 0.f; // for a light: the size of the last hit, dying away

private:
	bool active = false;
	bool fresh = false;   // the hit began this sample
	bool rising = false;
	bool choking = false;
	float age = 0.f;      // seconds since the trigger
	float accent = 1.f, half = 1.f, env = 0.f;
	float shut = 1.f, shutStep = 0.f, shutRate = -1.f;
	float tail = 0.f;
	float setDecay = -1.f, setRate = -1.f, setA = -1.f, fall = 0.f;
	// what depends only on the sample rate
	float coefRate = -1.f, fall1 = 0.f, fall3 = 0.f, fall4 = 0.f, fall12 = 0.f, fall40 = 0.f, fall60 = 0.f, bloomFall = 0.f, gateSlew = 0.f, hissCoef = 0.f, glowFall = 0.f;
	// oscillators and modes
	float phase[STRUCK_MODES], amp[STRUCK_MODES], keep[STRUCK_MODES], ratio[STRUCK_MODES];
	float norm = 1.f, bendOct = 0.f, bendEnv = 0.f, bendFall = 0.f, bloom = 0.f, bloomEnv = 0.f;
	float clickEnv = 0.f, clickAmt = 0.f;
	Svf filters[8];
	// grains
	static const int MOST_GRAINS = 400;
	float when[MOST_GRAINS];
	int grains = 0, nextGrain = 0, pool = 0;
	int burstLeft[8];
	float burstAmp[8];
	bool burstNoise[8];
	float span = 0.f, endAt = 0.f, grainQ = 1.f, fallWay = 0.f;
	// arc, motor, box, dust, thud
	float gate = 1.f, gateWant = 1.f, gateLeft = 0.f;
	int tooth = 0, box = 0, strikes = 0;
	float strikeWait = 0.f, airEnv = 0.f, hitEnv = 0.f, hissLow = 0.f, dropEnv = 0.f, knockEnv = 0.f, damp[2];
	bool bodyOver = false;
	static const int LINE_A = 32768, LINE_B = 8192, LINE_D = 2048;
	float lineA[LINE_A];
	float lineB[LINE_B], lineC[LINE_B], lineD[LINE_D];
	int atA = 0, atB = 0, atD = 0;
	bool linesUsed = true;
	// sample
	double pos = 0.0, endPos = 0.0;
	float playSeconds = 0.f;

	void rates(float sampleRate);
	void fallFor(const Settings& s, float sampleRate);
	void clearLines();
	float struck(const Settings& s, float sampleRate);
	float grit(const Settings& s, float sampleRate);
	float arc(const Settings& s, float sampleRate);
	float motor(const Settings& s, float sampleRate);
	float boxSound(const Settings& s, float sampleRate);
	float dust(const Settings& s, float sampleRate, bool bedOn);
	float thud(const Settings& s, float sampleRate);
	float played(const Settings& s, float sampleRate);
};

} // namespace hearm
