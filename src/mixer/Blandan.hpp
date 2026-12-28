// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Blandan: a mixer of twenty-four strips, each stereo or mono as it is
// patched, on a desk that is in a condition. Each strip has four kinds of
// wear of its own (levels that wander, tape that wobbles, heat, dirt), and the
// desk has two faults of its own (channels leaking into their neighbours, a
// supply that gives way under a loud mix). With all of it at nothing the
// mixer changes nothing: what goes in comes out at the level and place set.
//
// Plain C++, no Rack: everything here is tested in test/test_blandan.cpp.
// Signals are in volts.
#pragma once
#include <cstdint>
#include <vector>

namespace blandan {

const int STRIPS = 24;
const int BLOCK = 16; // controls are read once in this many samples

// ---------------------------------------------------------------- the laws

// The fader, 0 to 1: nothing at the bottom, 0 dB three quarters of the way
// up, +6 dB at the top.
float faderGain(float level);
// A send's knob, 0 to 1: nothing to as much as is in the mix.
float sendGain(float send);
// Where a strip sits, -1 to 1. A mono strip is placed at constant power, at
// full size on both sides in the middle. A stereo strip is balanced: one side
// is turned down and the other left alone.
void panGains(float pan, bool stereo, float& left, float& right);
// LOW CUT and HIGH CUT, 0 to 1: off at 0, then up (or down) to about 1 kHz.
float lowCutHz(float knob);
float highCutHz(float knob);
// HEAT's shape: nothing at 0; 5 V stays 5 V however hot, and everything
// under it is pushed up towards it.
float heat(float volts, float amount);
// OVERLOAD, as Hearm's: the mix driven into a soft limit.
float overload(float volts, float amount);
// How far WOW moves the pitch at full, in cents either way.
float wowCents();
// How far DRIFT moves the level at full, in dB either way, and the place.
float driftDecibels();
float driftPan();
// How loud BLEED's leak into a neighbour is at full, for the top of the sound.
float bleedGain(float bleed);
// The most that ever comes out, in volts.
const float CEILING = 12.f;

// ---------------------------------------------------------------- controls

struct StripControls {
	float level = 0.75f; // the fader, 0 to 1
	float vca = 1.f;     // 0 to 1, read every sample; 1 with nothing at the jack
	float pan = 0.f;     // -1 to 1
	float sendA = 0.f, sendB = 0.f;
	float lowCut = 0.f, highCut = 0.f;
	float drift = 0.f, wow = 0.f, heat = 0.f, dirt = 0.f;
	bool mute = false, solo = false;
	bool used = false;   // something is plugged into it
	bool stereo = false; // both of its inputs are in use
};

struct DeskControls {
	float wear = 1.f;  // how much of every strip's wear is let through
	float bleed = 0.f, sag = 0.f;
	float returnA = 1.f, returnB = 1.f;
	float duck = 0.f, overload = 0.f;
	float master = 0.75f;
	float masterOpen = 1.f; // a VCA over the master fader, 0 to 1
	int key = -1;      // the strip DUCK dips the others under, or none
	bool preA = false, preB = false; // a send taken before the fader
};

struct Controls {
	StripControls strip[STRIPS];
	DeskControls desk;
};

// One sample, in and out.
struct Frame {
	float in[STRIPS][2];
	float returns[2][2]; // A and B, left and right
	float sends[2][2];
	float out[2];
	// For a recorder standing beside the mixer. Set `tap`, and each strip and
	// each return is given as it goes into the mix, at the level DUCK, SAG and
	// MASTER leave it: with OVERLOAD at nothing they add up to `out`.
	bool tap = false;
	float stems[STRIPS][2];
	float returnStems[2][2];
};

// ---------------------------------------------------------------- the mixer

class Mixer {
public:
	Mixer();
	void setSampleRate(float sampleRate);
	void seed(uint32_t seed);
	void reset();
	void process(const Controls& c, Frame& f);

	// For the panel.
	float stripLevel(int strip) const { return strips[strip].peak; } // after the fader, volts, falling
	float meter(int side) const { return peak[side]; }               // the output, volts, falling
	float sagNow() const { return sagging; }                         // 0 to 1
	// While any strip's WOW is up every channel is held back by this long, so
	// that they stay in step.
	int delaySamples() const { return hold; }
	bool delaying() const { return holding; }
	// For the tests: where DRIFT has a strip just now, -1 to 1.
	float driftLevel(int strip) const { return strips[strip].driftedLevel; }
	float driftPlace(int strip) const { return strips[strip].driftedPan; }

private:
	struct Ramp { // moves to where it is sent by the end of the block, and is then exactly there
		float now = 0.f, goal = 0.f, step = 0.f;
		int left = 0;
		void set(float v) { now = goal = v; step = 0.f; left = 0; }
		void aim(float target, float most);
		float tick() {
			if (left > 0) {
				left--;
				now = left == 0 ? goal : now + step;
			}
			return now;
		}
	};
	struct Filter { // two poles, state-variable
		float a1 = 0.f, a2 = 0.f, a3 = 0.f, ic1 = 0.f, ic2 = 0.f;
		void set(float hz, float sampleRate);
		void run(float x, float& low, float& high);
	};
	struct Wander { // a slow random motion between -1 and 1
		float aim = 0.f, a = 0.f, b = 0.f, left = 0.f;
		float step(float dt, uint32_t& rng);
	};
	struct Strip {
		uint32_t rng = 1;
		Ramp lev, gate, pl, pr, sa, sb, contact, delay;
		Filter low[2], high[2];
		float lowKnob = -1.f, highKnob = -1.f;
		bool lowOn = false, highOn = false, lowFresh = false, highFresh = false;
		std::vector<float> tape[2];
		float shelf[2] = {0.f, 0.f}, leakState[2] = {0.f, 0.f};
		float worn[2] = {0.f, 0.f}, leak[2] = {0.f, 0.f};
		Wander wanderLevel, wanderPan;
		float driftedLevel = 0.f, driftedPan = 0.f;
		float wowRate = 1.f, flutterRate = 8.f, wowPhase = 0.f, flutterPhase = 0.f, wowNow = 0.f;
		float heatNow = 0.f, dirtNow = 0.f;
		float cutLeft = 0.f, scratchLeft = 0.f, scratchGain = 1.f, scratchNoise = 0.f;
		float lastLevel = 0.f, lastPan = 0.f, lastSendA = 0.f, lastSendB = 0.f, lastVca = 0.f;
		bool known = false, active = false, used = false, stereo = false;
		float peak = 0.f;
	};

	void control(const Controls& c);
	float read(const std::vector<float>& tape, float delay) const;

	Strip strips[STRIPS];
	float sr = 48000.f;
	uint32_t rng = 0x2545F491u, seeded = 0x2545F491u;
	int countdown = 0, at = 0, hold = 288, size = 1024;
	bool holding = false, bleeding = false, anySolo = false, started = false;
	Ramp held, master;
	float bleedNow = 0.f, shelfRate = 0.f, leakRate = 0.f;
	float duckEnv = 0.f, sagEnv = 0.f, sagging = 0.f;
	float duckUp = 0.f, duckDown = 0.f, sagUp = 0.f, sagDown = 0.f, meterKeep = 0.f;
	float peak[2] = {0.f, 0.f};
};

// ---------------------------------------------------------------- scenes

const int SCENES = 8;
// What a scene keeps of each strip, in this order.
enum SceneValue { V_LEVEL, V_PAN, V_SEND_A, V_SEND_B, V_LOW_CUT, V_HIGH_CUT, V_DRIFT, V_WOW, V_HEAT, V_DIRT, V_MUTE, SCENE_VALUES };

struct Mix {
	float v[STRIPS][SCENE_VALUES];
	Mix(); // every strip as it starts: fader at 0 dB, in the middle, nothing else
};

class Scenes {
public:
	Mix scene[SCENES];
	void reset();
	void store(int which, const Mix& now) { scene[which < 0 ? 0 : (which >= SCENES ? SCENES - 1 : which)] = now; }
	// The mix at a place among the scenes, 0 to 7: between two of them, the
	// mix between them.
	Mix at(float position) const;
	// Called now and then with where SCENE is. When that moves, `now` is taken
	// towards the mix there, every control together, so as to arrive in
	// `glide` seconds. True while the desk is being moved. Mutes change half
	// way.
	bool follow(float position, float glide, float dt, Mix& now);
	bool isMoving() const { return moving; }

private:
	Mix target, shadow;
	float last = -1.f, left = 0.f;
	bool moving = false;
};

} // namespace blandan
