// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Stefn's voice: a buzz and a hiss through four resonances, and the player
// that says a Script's phrases whole or a step at a time. No Rack code.
#pragma once
#include "Text.hpp"

namespace stefn {

enum Kind { VOWEL, GLIDE, NASAL, FRICATIVE, BREATHED, STOP, AFFRICATE };

// What one sound is to the mouth.
struct SoundSpec {
	float f[3];      // its three resonances, Hz, for a grown man's mouth
	float g[3];      // where a moving vowel ends; 0 if it stays
	float upper;     // how much of the second resonance and above gets out
	float buzz;      // how much buzz
	float hiss;      // how much hiss, and where and how wide it is
	float hissAt, hissWide;
	float seconds;   // its usual length
	uint8_t kind;
};
const SoundSpec& soundSpec(int sound);

const float FOURTH_RESONANCE = 3300.f;
float rateOf(float knob);      // times the usual speed: a quarter to four
float pitchOf(float knob);     // Hz: 40 to 400
float throatOf(float knob);    // times every resonance: 0.6 to 1.6
float slurSeconds(float knob); // how long the mouth takes to move; 0 at nothing
float gritSeconds(float knob); // how often the mouth is told where to go; 0 at nothing

struct Controls {
	float rate = 0.5f, pitch = 0.44f, throat = 0.5f, breath = 0.f, intone = 0.f, slur = 0.4f, stutter = 0.f, grit = 0.f;
	float voct = 0.f;     // volts, added to PITCH
	int phrase = 0;       // the phrase wanted; wrapped to those there are
	bool words = false;   // a step is a word, not a syllable
	bool loop = false;
	bool carrier = false; // something is plugged in at CARRIER
};

struct Input {
	bool speak = false, reset = false; // true on the sample they fire
	bool step = false;                 // the gate, as it stands
	float carrier = 0.f;               // about -1 to 1
};

struct Output {
	float out = 0.f;   // -1 to 1 as a rule, and never past 2
	bool syl = false, word = false;
	bool end = false;  // true for the one sample
	float mouth = 0.f; // 0 to 1
};

class Voice {
public:
	Voice();
	void seed(uint32_t s);
	void reset(); // silent, at the first syllable of the first phrase
	// The script is the caller's to keep alive, and to free. NULL is no text.
	void setScript(const Script* s);
	void process(const Controls& c, const Input& in, float sampleRate, Output& out);

	int phraseInHand() const { return phrase; }
	int syllableSounding() const { return segCount > 0 ? sounding : -1; }
	int nextSyllable() const { return pos; }
	bool busy() const { return segCount > 0; }
	float pitchNow() const { return hz; }
	float resonanceNow(int k) const { return k >= 0 && k < 3 ? cur[k] : 0.f; }

private:
	struct Seg {
		float f[3], g[3];
		float upper, buzz, breath, hiss, hissAt, hissWide, seconds;
		bool nucleus;
	};
	struct Resonator {
		double c1 = 0, c2 = 0, gain = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
		void set(double hz, double width, double sampleRate);
		double run(double x) {
			const double y = gain * (x - x2) + c1 * y1 + c2 * y2;
			x2 = x1;
			x1 = x;
			y2 = y1;
			y1 = y;
			return y;
		}
		void clear() { x1 = x2 = y1 = y2 = 0; }
	};
	enum Mode { IDLE, PHRASE, WORD, STEP };
	static const int MAX_SEGS = 96;

	const Phrase* phraseNow() const;
	int wanted(int knob) const;
	static int steps(const Phrase& p);
	bool atWordStart(const Phrase* p) const;
	void push(const Seg& s);
	void pushSound(int sound, int next, int prev, bool nucleus, float vowelScale);
	void load(const Controls& c, const Phrase& p);
	void finished(const Controls& c, Output& out);
	void hush();
	uint32_t dice();

	const Script* script = NULL;
	int phrase = 0, pos = 0, sounding = -1;
	Mode mode = IDLE;
	Seg segs[MAX_SEGS];
	int segCount = 0, seg = 0;
	double at = 0;
	bool loadedEndsWord = false, loadedFinal = false, wordHigh = false, wasStep = false;
	double wordDip = 0, sylDip = 0, idle = 1;
	float toneFrom = 0, toneTo = 0, tone = 0;
	double sylAt = 0, sylSeconds = 1;

	float held[3], cur[3];
	float heldUpper = 1, heldBuzz = 0, heldBreath = 0, heldHiss = 0, heldHissAt = 3000, heldHissWide = 2000;
	float upperA = 1, buzzA = 0, breathA = 0, hissA = 0, mouthA = 0;
	double frameLeft = 0;
	int coefLeft = 0;
	Resonator res[4], hissFilter;
	double phase = 0, crushPhase = 1;
	float crushed = 0, hz = 110;
	uint32_t noise = 0x9E3779B9u, chance = 0x1234567u;
};

} // namespace stefn
