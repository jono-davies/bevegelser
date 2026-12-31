// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Choir.hpp"
#include <algorithm>
#include <cmath>

namespace aethm {

namespace {
const float PI = 3.14159265f;
inline float clampf(float x, float a, float b) { return !(x > a) ? a : (x > b ? b : x); }

// The resonances of sung vowels. The figures for the bass and the soprano
// are measurements, as given in the Csound manual's appendix of formant
// values (read 2026-12-27; the page names no source for them). The hum is
// this module's own: a closed mouth, so little but the lowest resonance.
// Rows: HUM, OO (u), OH (o), AH (a), EH (e), EE (i).
struct Row {
	float hz[FORMANTS], db[FORMANTS], wide[FORMANTS];
};
const Row BASS[6] = {
	{{250, 1000, 2200, 2700, 3000}, {0, -30, -38, -44, -50}, {120, 150, 200, 250, 300}},
	{{350, 600, 2400, 2675, 2950}, {0, -20, -32, -28, -36}, {40, 80, 100, 120, 120}},
	{{400, 750, 2400, 2600, 2900}, {0, -11, -21, -20, -40}, {40, 80, 100, 120, 120}},
	{{600, 1040, 2250, 2450, 2750}, {0, -7, -9, -9, -20}, {60, 70, 110, 120, 130}},
	{{400, 1620, 2400, 2800, 3100}, {0, -12, -9, -12, -18}, {40, 80, 100, 120, 120}},
	{{250, 1750, 2600, 3050, 3340}, {0, -30, -16, -22, -28}, {60, 90, 100, 120, 120}},
};
const Row SOPRANO[6] = {
	{{280, 1200, 2700, 3800, 4950}, {0, -30, -40, -46, -60}, {120, 150, 200, 250, 300}},
	{{325, 700, 2700, 3800, 4950}, {0, -16, -35, -40, -60}, {50, 60, 170, 180, 200}},
	{{450, 800, 2830, 3800, 4950}, {0, -11, -22, -22, -50}, {40, 80, 100, 120, 120}},
	{{800, 1150, 2900, 3900, 4950}, {0, -6, -32, -20, -50}, {80, 90, 120, 130, 140}},
	{{350, 2000, 2800, 3600, 4950}, {0, -20, -15, -40, -56}, {60, 100, 120, 150, 200}},
	{{270, 2140, 2950, 3900, 4950}, {0, -12, -26, -26, -44}, {60, 90, 100, 120, 120}},
};

// each singer's character: arithmetic on who they are, so it is the same every time
float character(int part, int k, int what) {
	uint32_t x = (uint32_t) (part * 4099 + k * 131 + what * 17 + 1) * 0x9E3779B1u;
	x ^= x >> 15;
	x *= 0x85EBCA77u;
	x ^= x >> 13;
	x *= 0xC2B2AE3Du;
	x ^= x >> 16;
	return (float) (x >> 8) * (1.f / 16777216.f);
}

const float SIZES[THROATS] = {0.955f, 1.02f, 0.985f, 1.05f};  // each throat a little larger or smaller
const float STANDS[THROATS] = {-0.18f, 0.06f, -0.06f, 0.18f}; // where in its part's place
const float CENTRES[PARTS] = {-0.72f, -0.24f, 0.24f, 0.72f};
const float GAIN = 100.f;       // the choir's size at the outputs
const float HISS = 0.2f;        // breath in the tone, beside the tone
const float INTAKE = 0.15f;     // a breath in
const float STAGE = 1.f / 0.644f; // two stages in a row are this much narrower than one
const float EVEN = 0.75f;       // how far a throat makes up for a note that falls between its resonances
} // namespace

const char* vowelName(float vowel) {
	static const char* const NAMES[6] = {"HUM", "OO", "OH", "AH", "EH", "EE"};
	return NAMES[(int) clampf(vowel + 0.5f, 0.f, 5.f)];
}

void mouthFor(float vowel, float small, Mouth& out) {
	vowel = clampf(vowel, 0.f, VOWEL_MOST);
	small = clampf(small, 0.f, 1.f);
	const int i = std::min(4, (int) vowel);
	const float f = vowel - (float) i;
	for (int k = 0; k < FORMANTS; k++) {
		// between two vowels the resonances move by ratio, and between two throats too
		const float lowHz = BASS[i].hz[k] * std::pow(BASS[i + 1].hz[k] / BASS[i].hz[k], f);
		const float highHz = SOPRANO[i].hz[k] * std::pow(SOPRANO[i + 1].hz[k] / SOPRANO[i].hz[k], f);
		out.hz[k] = lowHz * std::pow(highHz / lowHz, small);
		const float lowDb = BASS[i].db[k] + (BASS[i + 1].db[k] - BASS[i].db[k]) * f, highDb = SOPRANO[i].db[k] + (SOPRANO[i + 1].db[k] - SOPRANO[i].db[k]) * f;
		out.db[k] = lowDb + (highDb - lowDb) * small;
		const float lowWide = BASS[i].wide[k] + (BASS[i + 1].wide[k] - BASS[i].wide[k]) * f, highWide = SOPRANO[i].wide[k] + (SOPRANO[i + 1].wide[k] - SOPRANO[i].wide[k]) * f;
		out.wide[k] = lowWide + (highWide - lowWide) * small;
	}
}

void mouthFor(float vowel, float small, float factor, float noteHz, Mouth& out) {
	mouthFor(vowel, small, out);
	for (int k = 0; k < FORMANTS; k++)
		out.hz[k] *= factor;
	if (out.hz[0] < noteHz)
		out.hz[0] = noteHz;
	if (out.hz[1] < 1.3f * out.hz[0])
		out.hz[1] = 1.3f * out.hz[0];
}

float smallFor(float volts) { return clampf(0.5f * (volts + 1.f), 0.f, 1.f); }
float lungsOf(float knob) { return LUNGS_LEAST * std::pow(LUNGS_MOST / LUNGS_LEAST, clampf(knob, 0.f, 1.f)); }
float listenOf(float knob) { return LISTEN_LEAST * std::pow(LISTEN_MOST / LISTEN_LEAST, clampf(knob, 0.f, 1.f)); }
float throatOf(float knob) { return THROAT_LEAST * std::pow(THROAT_MOST / THROAT_LEAST, clampf(knob, 0.f, 1.f)); }

float soft(float v) {
	if (!(v == v))
		return 0.f;
	const float a = std::fabs(v);
	if (a <= 6.f)
		return v;
	const float bent = 6.f + 4.f * std::tanh((a - 6.f) * 0.25f);
	return v < 0.f ? -bent : bent;
}

Choir::Choir() {
	for (int p = 0; p < PARTS; p++)
		for (int k = 0; k < SINGERS; k++) {
			Singer& s = singers[p][k];
			// about nothing with a spread of 1, from three numbers
			s.bias = clampf(2.f * (character(p, k, 0) + character(p, k, 1) + character(p, k, 2) - 1.5f), -2.f, 2.f);
			s.late = character(p, k, 3);
			s.capacity = 0.75f + 0.5f * character(p, k, 4);
			s.breathTime = 0.4f + 0.3f * character(p, k, 5);
			s.vibRate = 5.f + 1.5f * character(p, k, 6);
			s.vibDepth = 0.6f + 0.7f * character(p, k, 7);
			s.glideTime = 0.02f + 0.06f * character(p, k, 8);
			s.attack = 0.05f + 0.04f * character(p, k, 9);
			s.release = 0.15f + 0.1f * character(p, k, 10);
			s.vibOnset = 0.25f + 0.25f * character(p, k, 11);
		}
	for (int p = 0; p < PARTS; p++)
		for (int h = 0; h < THROATS; h++)
			throats[p][h].lag = 0.06f + 0.05f * character(p, h, 12);
	setRate(48000.f);
	reset(1);
}

void Choir::setRate(float sampleRate) {
	rate = sampleRate >= 1000.f ? sampleRate : 48000.f;
	block = std::max(1, (int) (rate / 3000.f + 0.5f));
	tick = 0;
	for (int p = 0; p < PARTS; p++)
		for (int h = 0; h < THROATS; h++)
			throats[p][h].set = false;
}

void Choir::reset(uint32_t seed) {
	rng = seed ? seed : 0x2545F491u;
	hiss = rng * 0x9E3779B1u + 0x7F4A7C15u;
	if (!hiss)
		hiss = 1;
	clock = 0.0;
	tick = 0;
	tired = flat = 0.f;
	air = 10.f;
	share = 0.f;
	breatheNow = gaspNow = false;
	for (int p = 0; p < PARTS; p++) {
		gateWas[p] = false;
		noteWas[p] = noteNow[p] = 0.f;
		height[p] = 1.f;
		quiet[p] = 1 << 30;
		first[p] = 0;
		startAt[p] = 0;
		gasped[p] = -10.0;
		for (int k = 0; k < SINGERS; k++) {
			Singer& s = singers[p][k];
			starts[p][k] = -10.0;
			s.singing = s.afterBreath = s.member = false;
			s.startIn = s.stopIn = -1.f;
			s.breathLeft = 0.f;
			s.lung = 1.f;
			s.need = 0.16f + 0.3f * chance();
			s.level = s.intake = 0.f;
			s.glide = s.land = s.wander = s.wanderTo = s.wanderIn = s.vibAge = 0.f;
			s.vibPhase = chance();
			s.cents = 0.f;
			s.hz = C4;
			s.phase = chance();
			s.inc = s.amp = s.da = s.last = 0.f;
		}
		for (int h = 0; h < THROATS; h++) {
			Throat& t = throats[p][h];
			for (int f = 0; f < FORMANTS; f++)
				t.y1[f] = t.y2[f] = t.z1[f] = t.z2[f] = 0.f;
			t.x1 = t.x2 = t.tilt = t.noise = t.noiseTo = t.low = 0.f;
			t.set = false;
		}
	}
}

float Choir::chance() {
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return (float) (rng >> 8) * (1.f / 16777216.f);
}
float Choir::normal() { return 2.f * (chance() + chance() + chance() - 1.5f); }

void Choir::breathe() { breatheNow = true; }
void Choir::giveNote() { flat = 0.f; }

Seen Choir::seen(int part, int k) const {
	Seen v;
	if (part < 0 || part >= PARTS || k < 0 || k >= SINGERS)
		return v;
	const Singer& s = singers[part][k];
	v.member = s.member;
	v.breathing = s.breathLeft > 0.f;
	v.lung = s.lung;
	v.level = s.level;
	v.cents = s.cents;
	v.hz = s.hz;
	return v;
}

int Choir::breathingIn(int part) const {
	int n = 0;
	for (int k = 0; k < SINGERS; k++)
		n += singers[part][k].member && singers[part][k].breathLeft > 0.f;
	return n;
}

void Choir::beginBreath(int part, Singer& s, float together) {
	s.breathLeft = 0.06f + s.breathTime; // the voice goes, then the breath in
	// when to want the next one: at all sorts of times when they take turns, at much the same time when they do not
	s.need = 0.16f + 0.3f * (1.f - together) * chance();
	starts[part][startAt[part]] = clock;
	startAt[part] = (startAt[part] + 1) % SINGERS;
}

// What changes slowly, worked out every few samples: who is singing and
// who is breathing, each singer's pitch and size, each throat's shape.
void Choir::control(const Controls& c, const PartIn in[PARTS]) {
	const float dt = (float) block / rate;
	clock += dt;
	const int n = std::max(1, std::min(SINGERS, c.singers));
	const float together = clampf(c.together, 0.f, 1.f);
	const float breath = clampf(c.breath, 0.f, 1.f);
	const float entry = clampf(c.entry, 0.f, ENTRY_MOST);
	const float listen = clampf(c.listen, 0.005f, 60.f);
	const float scatter = clampf(c.scatter, 0.f, 200.f) * (1.f + tired);
	const float vibrato = clampf(c.vibrato, 0.f, 400.f) * (1.f + 0.6f * tired);
	const float lungs = clampf(c.lungs, 0.5f, 600.f) * (1.f - 0.4f * tired);
	const float width = clampf(c.width, 0.f, 1.f);
	// more singers are each quieter. Their number may be turned by a voltage: the share follows it in a moment,
	// not at once, so that those who go on singing do not jump. It rises no faster than those who step out fade.
	{
		const float to = 1.f / std::sqrt((float) n);
		share = share <= 0.f ? to : share + (to - share) * (1.f - std::exp(-dt / (to > share ? 0.18f : 0.06f)));
	}
	const float norm = GAIN * share;
	const float pulses = norm * rate / 48000.f; // a pulse is one sample long: at a higher rate it has less in it
	const bool all = breatheNow;
	breatheNow = false;

	bool anySings = false;
	float lungSum = 0.f;
	int lungCount = 0;
	for (int p = 0; p < PARTS; p++) {
		const bool patched = in[p].patched;
		const float gate = in[p].gate == in[p].gate ? in[p].gate : 0.f;
		const bool high = patched && (gateWas[p] ? gate > 0.1f : gate >= 1.f);
		const float volts = clampf(in[p].volts == in[p].volts ? in[p].volts : 0.f, -5.f, 5.f);
		const bool rise = high && !gateWas[p], fall = !high && gateWas[p];
		const bool moved = high && !rise && std::fabs(volts - noteWas[p]) > 0.2f / 12.f;
		if (high) {
			// the height of the gate is how hard the part sings
			const float to = clampf(gate * 0.1f, 0.1f, 1.f);
			height[p] = rise ? to : height[p] + (to - height[p]) * (1.f - std::exp(-dt / 0.02f));
			noteWas[p] = volts;
			anySings = true;
		}
		gateWas[p] = high;
		noteNow[p] += (volts - noteNow[p]) * (1.f - std::exp(-dt / 0.1f));
		const float effort = clampf(c.loud, 0.f, 1.f) * height[p];
		const float level = 0.12f + 0.88f * std::pow(effort, 1.4f);

		// who starts and stops
		int singingCount = 0, breathing = 0;
		for (int k = 0; k < SINGERS; k++) {
			Singer& s = singers[p][k];
			const bool was = s.member;
			s.member = patched && k < n;
			if (!s.member) {
				// one who has stepped out stops, and rests
				s.singing = false;
				s.startIn = s.stopIn = -1.f;
				s.breathLeft = 0.f;
				if (s.level < 0.3f)
					s.lung = std::min(1.f, s.lung + dt / REST_FILLS);
			}
			else {
				// one who steps in while the part is singing comes in on its note
				if (rise || (!was && high)) {
					s.startIn = entry * (0.4f * s.late + 0.6f * chance());
					s.stopIn = -1.f;
					// they land wide of the note, more often under it, and then close in
					s.land = scatter * (1.5f * normal() - 0.5f);
					if (s.level < 0.02f) {
						s.glide = volts;
						s.vibAge = 0.f;
					}
				}
				else if (moved)
					s.land += scatter * 0.8f * normal();
				if (fall)
					s.stopIn = std::max(0.f, s.startIn) + (s.startIn >= 0.f ? 0.05f : 0.f) + entry * 0.6f * chance();
				if (s.startIn >= 0.f) {
					s.startIn -= dt;
					if (s.startIn < 0.f)
						s.singing = true;
				}
				if (s.stopIn >= 0.f) {
					s.stopIn -= dt;
					if (s.stopIn < 0.f)
						s.singing = false;
				}
			}
			singingCount += s.singing;
			breathing += s.member && s.breathLeft > 0.f;
		}

		// breath
		bool began = false;
		const int most = std::max(1, (int) ((float) n * (0.25f + 0.75f * together) + 0.5f));
		for (int j = 0; j < SINGERS; j++) {
			Singer& s = singers[p][(first[p] + j) % SINGERS];
			if (!s.member)
				continue;
			if (s.breathLeft > 0.f) {
				s.breathLeft -= dt;
				if (s.breathLeft < s.breathTime)
					s.lung = std::min(1.f, s.lung + dt * 1.3f / s.breathTime);
				if (s.breathLeft <= 0.f) {
					s.breathLeft = 0.f;
					s.afterBreath = true;
				}
			}
			else if (s.singing) {
				s.lung -= dt * (0.5f + 0.5f * effort) / (lungs * s.capacity);
				const bool must = s.lung <= 0.f;
				if (must)
					s.lung = 0.f;
				if (must || all || (s.lung < s.need && breathing < most)) {
					beginBreath(p, s, together);
					breathing++;
					began = true;
				}
			}
			else if (s.level < 0.3f)
				s.lung = std::min(1.f, s.lung + dt / REST_FILLS);
		}
		first[p] = (first[p] + 1) % SINGERS;
		if (began && together > 0.f) {
			// the others follow, more of them the more they breathe together
			const float follows = together * together;
			for (int k = 0; k < SINGERS; k++) {
				Singer& s = singers[p][k];
				if (s.member && s.singing && s.breathLeft <= 0.f && s.lung < 0.92f && (together > 0.999f || chance() < follows))
					beginBreath(p, s, together);
			}
		}
		if (began) {
			int lately = 0;
			for (int k = 0; k < SINGERS; k++)
				lately += clock - starts[p][k] < 0.1;
			if (lately >= std::max(1, (singingCount + 1) / 2) && clock - gasped[p] > 0.3) {
				gasped[p] = clock;
				gaspNow = true;
			}
		}

		// each singer's size and pitch
		float tone[THROATS] = {0.f, 0.f, 0.f, 0.f}, airy[THROATS] = {0.f, 0.f, 0.f, 0.f}, drawn[THROATS] = {0.f, 0.f, 0.f, 0.f};
		bool busy = false;
		for (int k = 0; k < SINGERS; k++) {
			Singer& s = singers[p][k];
			const bool on = s.singing && s.breathLeft <= 0.f;
			const float spent = s.lung < SPENT ? 1.f - s.lung / SPENT : 0.f;
			const float to = on ? 1.f - 0.6f * spent : 0.f;
			if (to > s.level) {
				s.level = std::min(to, s.level + dt / (s.afterBreath ? 0.15f : s.attack));
				if (s.level >= to)
					s.afterBreath = false;
			}
			else if (to < s.level)
				s.level = std::max(to, s.level - dt / (s.breathLeft > 0.f ? 0.06f : s.release));
			// a breath in is heard while the lungs fill
			const bool filling = s.member && s.lung < 0.999f && ((s.breathLeft > 0.f && s.breathLeft < s.breathTime) || (!s.singing && s.breathLeft <= 0.f && s.level < 0.3f));
			s.intake += ((filling ? 1.f : 0.f) - s.intake) * (1.f - std::exp(-dt / 0.03f));
			if (s.intake < 1e-4f)
				s.intake = 0.f;

			if (s.level > 0.f || s.amp > 0.f) {
				s.glide += (volts - s.glide) * (1.f - std::exp(-dt / s.glideTime));
				s.wanderIn -= dt;
				if (s.wanderIn <= 0.f) {
					s.wanderTo = 1.3f * normal();
					s.wanderIn = 1.5f + 2.5f * chance();
				}
				s.wander += (s.wanderTo - s.wander) * (1.f - std::exp(-dt / 1.f));
				s.land *= std::exp(-dt / listen);
				s.vibAge += dt;
				s.vibPhase += dt * s.vibRate * (1.f + 0.05f * s.wander);
				if (s.vibPhase >= 1.f)
					s.vibPhase -= 1.f;
				const float onset = clampf((s.vibAge - s.vibOnset) * 2.f, 0.f, 1.f);
				s.cents = scatter * (0.8f * s.bias + 0.6f * s.wander) + s.land - 25.f * spent;
				const float cents = s.cents + vibrato * s.vibDepth * onset * std::sin(2.f * PI * s.vibPhase) - flat;
				s.hz = clampf(C4 * std::exp2(s.glide + cents * (1.f / 1200.f)), 20.f, std::min(4000.f, 0.2f * rate));
				s.inc = s.hz / rate;
				busy = true;
			}
			// higher notes have more pulses to the second: that is taken off
			const float amp = s.level * level * pulses * C4 / s.hz;
			s.da = (amp - s.amp) / (float) block;
			const int h = k % THROATS;
			const float inTone = s.level * (breath * (1.1f - 0.8f * effort) + 0.8f * spent);
			airy[h] += inTone * inTone;
			drawn[h] += s.intake * s.intake;
			tone[h] += s.level;
			if (s.member) {
				lungSum += s.lung;
				lungCount++;
			}
			if (s.intake > 0.f)
				busy = true;
		}
		if (busy)
			quiet[p] = 0;

		// the throats
		const float small = smallFor(noteNow[p]);
		const float cut = 600.f * std::pow(20.f, effort);
		for (int h = 0; h < THROATS; h++) {
			Throat& t = throats[p][h];
			// a throat's shape is worked out on every fourth turn, the throats in turn
			if (!t.set || ((turn + p * THROATS + h) & 3) == 0) {
				const float factor = clampf(c.throat, 0.3f, 3.f) * SIZES[h];
				const float vowel = clampf(c.vowel, 0.f, VOWEL_MOST);
				const float note = noteNow[p] - flat * (1.f / 1200.f);
				const float g = 1.f - std::exp(-4.f * dt / t.lag);
				const float was[4] = {t.vowel, t.small, t.factor, t.note};
				if (!t.set) {
					t.vowel = vowel;
					t.small = small;
					t.factor = factor;
					t.note = note;
				}
				else {
					t.vowel += (vowel - t.vowel) * g;
					t.small += (small - t.small) * g;
					t.factor += (factor - t.factor) * g;
					t.note += (note - t.note) * g;
				}
				if (!t.set || std::fabs(t.vowel - was[0]) > 1e-5f || std::fabs(t.small - was[1]) > 1e-5f || std::fabs(t.factor - was[2]) > 1e-5f || std::fabs(t.note - was[3]) > 1e-5f) {
					Mouth m;
					mouthFor(t.vowel, t.small, t.factor, C4 * std::exp2(t.note), m);
					// the lowest resonance lets through everything under it: the body of the voice. As loud at its
					// peak as the figures say.
					{
						const float hz = std::min(m.hz[0], 0.45f * rate), r = std::exp(-PI * m.wide[0] / rate), w = 2.f * PI * hz / rate;
						t.a1[0] = 2.f * r * std::cos(w);
						t.a2[0] = -r * r;
						t.gain[0] = std::pow(10.f, m.db[0] * 0.05f) * (1.f - r) * std::sqrt(1.f - 2.f * r * std::cos(2.f * w) + r * r);
						t.again[0] = 0.f;
					}
					// the others side by side, each two stages in a row
					for (int f = 1; f < FORMANTS; f++) {
						const float hz = std::min(m.hz[f], 0.45f * rate);
						const float r = std::exp(-PI * m.wide[f] * STAGE / rate);
						t.a1[f] = 2.f * r * std::cos(2.f * PI * hz / rate);
						t.a2[f] = -r * r;
						t.again[f] = 0.5f * (1.f - r * r);
						t.gain[f] = std::pow(10.f, m.db[f] * 0.05f) * t.again[f];
					}
					// How much of this note the mouth lets through: the sum, over the note's harmonics, of what each
					// resonance passes. A note that falls between the resonances would be quiet and one that falls on
					// them loud; a singer evens that out, and so does this, most of the way.
					{
						const float note = C4 * std::exp2(t.note);
						const int count = std::max(1, std::min(48, (int) (6000.f / note)));
						float amp2[FORMANTS];
						for (int f = 0; f < FORMANTS; f++)
							amp2[f] = std::pow(10.f, m.db[f] * 0.1f);
						float through = 0.f;
						for (int k = 1; k <= count; k++) {
							const float hz = note * (float) k, hz2 = hz * hz;
							const float d0 = m.hz[0] * m.hz[0] - hz2, w0 = m.wide[0] * m.hz[0], v0 = m.wide[0] * hz;
							through += amp2[0] * w0 * w0 / (d0 * d0 + v0 * v0);
							for (int f = 1; f < FORMANTS; f++) {
								const float d = m.hz[f] * m.hz[f] - hz2, v = m.wide[f] * STAGE * hz;
								const float one = v * v / (d * d + v * v);
								through += amp2[f] * one * one;
							}
						}
						// a hum is quieter than an open mouth
						const float shut = t.vowel < 1.f ? 0.55f + 0.45f * t.vowel : 1.f;
						t.evenTo = shut * clampf(std::pow(1.5f / (through + 1e-6f), 0.5f * EVEN), 0.25f, 4.f);
						if (!t.set)
							t.even = t.evenTo;
					}
					t.set = true;
				}
			}
			t.tiltG = 1.f - std::exp(-2.f * PI * std::min(cut, 0.45f * rate) / rate);
			t.noiseG = 1.f - std::exp(-1.f / (0.01f * rate));
			t.lowG = 1.f - std::exp(-2.f * PI * 700.f / rate);
			t.noiseTo = level * norm * (HISS * std::sqrt(airy[h]) * std::sqrt(rate / 48000.f)) + norm * INTAKE * breath * std::sqrt(drawn[h]) * std::sqrt(rate / 48000.f);
			const float where = clampf(width * (CENTRES[p] + STANDS[h]), -1.f, 1.f);
			t.left = std::cos((where + 1.f) * PI * 0.25f);
			t.right = std::sin((where + 1.f) * PI * 0.25f);
		}
	}

	// tiring: it builds while they sing and goes while they rest; a tired choir sinks
	const float tire = clampf(c.tire, 0.f, 1.f);
	if (tire > 0.f) {
		const float time = 120.f * std::pow(1.f / 6.f, 2.f * tire - 1.f);                // to be wholly tired
		const float reach = tire >= 0.5f ? 100.f * (2.f * tire) : 100.f;                // cents sunk by then
		const float eased = std::min(1.f, tire / 0.05f);
		if (anySings) {
			tired = std::min(1.f, tired + eased * dt / time);
			flat = std::min(FLAT_MOST, flat + eased * dt * (0.3f + tired) * reach / (0.8f * time));
		}
		else {
			tired = std::max(0.f, tired - 3.f * dt / time);
			flat = std::max(0.f, flat - 3.f * dt * reach / (0.8f * time));
		}
	}
	else if (!anySings) {
		// with TIRE at nothing, what tiredness there was goes in a few seconds of rest
		tired = std::max(0.f, tired - dt / 5.f);
		flat = std::max(0.f, flat - dt * 40.f);
	}
	air = lungCount ? 10.f * lungSum / (float) lungCount : 10.f;
	turn++;
}

void Choir::process(const Controls& c, const PartIn in[PARTS], Output& out) {
	if (tick <= 0) {
		control(c, in);
		tick = block;
	}
	tick--;

	float left = 0.f, right = 0.f;
	const int silentAfter = (int) (0.15f * rate);
	for (int p = 0; p < PARTS; p++) {
		if (quiet[p] > silentAfter) {
			out.part[p] = 0.f;
			if (quiet[p] < (1 << 30)) {
				// the throats have rung out: leave them empty
				for (int h = 0; h < THROATS; h++) {
					Throat& t = throats[p][h];
					for (int f = 0; f < FORMANTS; f++)
						t.y1[f] = t.y2[f] = t.z1[f] = t.z2[f] = 0.f;
					t.x1 = t.x2 = t.tilt = t.noise = t.low = 0.f;
				}
				for (int k = 0; k < SINGERS; k++)
					singers[p][k].amp = singers[p][k].da = 0.f;
				quiet[p] = 1 << 30;
			}
			continue;
		}
		quiet[p]++;
		float into[THROATS] = {0.f, 0.f, 0.f, 0.f};
		for (int k = 0; k < SINGERS; k++) {
			Singer& s = singers[p][k];
			if (s.amp <= 0.f && s.da <= 0.f)
				continue;
			s.amp += s.da;
			if (s.amp < 0.f)
				s.amp = 0.f;
			// a sawtooth with its step rounded off, and the change in it from one sample to the next: a pulse each time round
			s.phase += s.inc;
			if (s.phase >= 1.f)
				s.phase -= 1.f;
			float saw = 2.f * s.phase - 1.f;
			if (s.phase < s.inc) {
				const float x = s.phase / s.inc;
				saw -= x + x - x * x - 1.f;
			}
			else if (s.phase > 1.f - s.inc) {
				const float x = (s.phase - 1.f) / s.inc;
				saw -= x * x + x + x + 1.f;
			}
			into[k % THROATS] += (saw - s.last) * s.amp;
			s.last = saw;
		}
		float sum = 0.f;
		for (int h = 0; h < THROATS; h++) {
			Throat& t = throats[p][h];
			t.tilt += t.tiltG * (into[h] - t.tilt);
			t.noise += (t.noiseTo - t.noise) * t.noiseG;
			hiss ^= hiss << 13;
			hiss ^= hiss >> 17;
			hiss ^= hiss << 5;
			// breath is hiss: what is low in it is taken out
			const float white = (float) (int32_t) hiss * (1.f / 2147483648.f);
			t.low += t.lowG * (white - t.low);
			const float x = t.tilt + t.noise * (white - t.low);
			const float edge = x - t.x2;
			float y = t.gain[0] * x + t.a1[0] * t.y1[0] + t.a2[0] * t.y2[0];
			t.y2[0] = t.y1[0];
			t.y1[0] = y;
			for (int f = 1; f < FORMANTS; f++) {
				const float v = t.gain[f] * edge + t.a1[f] * t.y1[f] + t.a2[f] * t.y2[f];
				const float w = t.again[f] * (v - t.y2[f]) + t.a1[f] * t.z1[f] + t.a2[f] * t.z2[f];
				t.y2[f] = t.y1[f];
				t.y1[f] = v;
				t.z2[f] = t.z1[f];
				t.z1[f] = w;
				y += w;
			}
			t.x2 = t.x1;
			t.x1 = x;
			t.even += (t.evenTo - t.even) * t.noiseG;
			y *= t.even;
			sum += y;
			left += y * t.left;
			right += y * t.right;
		}
		out.part[p] = soft(sum);
	}
	out.left = soft(left);
	out.right = soft(right);
	out.air = air;
	out.flat = -flat * (1.f / 1200.f);
	out.gasp = gaspNow;
	gaspNow = false;
}

} // namespace aethm
