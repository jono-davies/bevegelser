// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Harp.hpp"
#include <algorithm>
#include <cmath>

namespace windhearpe {

namespace {
const float PI = 3.14159265f;
inline float clampf(float x, float a, float b) { return !(x > a) ? a : (x > b ? b : x); }

const float SEMIS[TUNINGS][STRINGS] = {
	{0, 0, 0, 0, 0, 0, 0, 0},         // unison
	{0, 12, 0, 12, 24, 0, 12, 24},    // octaves
	{0, 7, 12, 19, 0, 7, 12, 19},     // fifths
	{0, 2, 4, 7, 9, 12, 14, 16},      // major pentatonic
	{0, 3, 5, 7, 10, 12, 15, 17},     // minor pentatonic
};
const float STRAYS[STRINGS] = {0.f, 0.7f, -0.5f, 0.3f, -1.f, 1.f, -0.3f, 0.55f};
// The first string is of the middle thickness; the rest go out either side of it.
const float THIN[STRINGS] = {0.5f, 0.15f, 0.85f, 0.3f, 0.7f, 0.f, 1.f, 0.6f};

const float GUST_SECONDS[4] = {8.f, 2.7f, 0.9f, 0.3f}; // the gusts are rough at four scales
const float GUST_WEIGHT[4] = {0.5f, 0.32f, 0.2f, 0.12f};
const float BOX_HZ[3] = {170.f, 390.f, 950.f}, BOX_WIDE[3] = {60.f, 110.f, 240.f}, BOX_GAIN[3] = {1.f, 0.8f, 0.6f};
const float WHISTLE = 0.18f;  // the wire's own whistle at full, beside a string at full
const float CRACK = 4.f;     // a string breaking
} // namespace

const char* tuningName(int tuning) {
	static const char* const NAMES[TUNINGS] = {"UNISON", "OCTAVES", "FIFTHS", "MAJOR PENTATONIC", "MINOR PENTATONIC"};
	return NAMES[std::max(0, std::min(TUNINGS - 1, tuning))];
}
float tuningSemis(int tuning, int string) { return SEMIS[std::max(0, std::min(TUNINGS - 1, tuning))][std::max(0, std::min(STRINGS - 1, string))]; }
float strayOf(int string) { return STRAYS[std::max(0, std::min(STRINGS - 1, string))]; }
float thinOf(int string) { return THIN[std::max(0, std::min(STRINGS - 1, string))]; }
float gaugeOf(float gauge, int string) { return std::pow(THINNEST, clampf(gauge, 0.f, 1.f) * (thinOf(string) - 0.5f)); }
float wireOf(float knob) { return WIRE_LEAST * std::pow(WIRE_MOST / WIRE_LEAST, clampf(knob, 0.f, 1.f)); }
float swellOf(float knob) { return SWELL_LEAST * std::pow(SWELL_MOST / SWELL_LEAST, clampf(knob, 0.f, 1.f)); }
float ringOf(float knob) { return RING_LEAST * std::pow(RING_MOST / RING_LEAST, clampf(knob, 0.f, 1.f)); }
bool snapOf(float knob, float& volts) {
	knob = clampf(knob, 0.f, 1.f);
	volts = SNAP_LEAST + (SNAP_MOST - SNAP_LEAST) * std::min(1.f, knob / 0.97f);
	return knob < 0.97f;
}
void holdOf(float hold, float& take, float& below, float& above) {
	hold = clampf(hold, 0.f, 1.f);
	take = 0.06f + 0.44f * hold;
	below = take + 0.02f + 0.23f * hold;
	above = take + 0.02f + 0.43f * hold;
}
float across(float west, float south, float facingDegrees) {
	const float size = std::sqrt(west * west + south * south);
	if (!(size > 1e-6f))
		return 1.f; // no wind to say where it is from
	// the way the harp faces, in the same two parts: facing north is to look at where a north wind is from
	const float f = facingDegrees * (PI / 180.f);
	const float fw = -std::sin(f), fs = -std::cos(f);
	return clampf(std::fabs(west * fw + south * fs) / size, 0.f, 1.f);
}
float soft(float v) {
	if (!(v == v))
		return 0.f;
	const float a = std::fabs(v);
	if (a <= 6.f)
		return v;
	const float bent = 6.f + 4.f * std::tanh((a - 6.f) * 0.25f);
	return v < 0.f ? -bent : bent;
}

Harp::Harp() {
	setRate(48000.f);
	reset(1);
}

void Harp::setRate(float sampleRate) {
	rate = sampleRate >= 1000.f ? sampleRate : 48000.f;
	block = std::max(1, (int) (rate / 1500.f + 0.5f));
	tick = 0;
	crackFall = std::exp(-1.f / (0.012f * rate));
	noiseG = 1.f - std::exp(-1.f / (0.01f * rate));
	for (int b = 0; b < 2; b++)
		for (int k = 0; k < 3; k++) {
			const float r = std::exp(-PI * BOX_WIDE[k] / rate);
			boxes[b].a1[k] = 2.f * r * std::cos(2.f * PI * BOX_HZ[k] / rate);
			boxes[b].a2[k] = -r * r;
			boxes[b].g[k] = BOX_GAIN[k] * 0.5f * (1.f - r * r);
		}
}

void Harp::reset(uint32_t seed) {
	rng = seed ? seed : 0x2545F491u;
	hiss = rng * 0x9E3779B1u + 0x7F4A7C15u;
	if (!hiss)
		hiss = 1;
	tick = 0;
	felt = sings = 0.f;
	crossing = 1.f;
	mendNow = snappedNow = false;
	for (int l = 0; l < 4; l++) {
		gustFrom[l] = 2.f * chance() - 1.f;
		gustTo[l] = 2.f * chance() - 1.f;
		gustAt[l] = chance();
	}
	for (int i = 0; i < STRINGS; i++) {
		String& s = strings[i];
		for (int n = 0; n <= HARMONICS; n++) {
			s.to[n] = s.cur[n] = s.da[n] = 0.f;
			s.re[n] = 1.f;
			s.im[n] = 0.f;
			s.live[n] = false;
		}
		s.count = 0;
		s.held = 0;
		s.broken = s.member = false;
		s.pushed = 0.f;
		s.y1 = s.y2 = s.x1 = s.x2 = s.noise = s.noiseTo = s.crack = 0.f;
	}
	for (int b = 0; b < 2; b++) {
		for (int k = 0; k < 3; k++)
			boxes[b].y1[k] = boxes[b].y2[k] = 0.f;
		boxes[b].x1 = boxes[b].x2 = 0.f;
	}
}

float Harp::chance() {
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return (float) (rng >> 8) * (1.f / 16777216.f);
}

void Harp::mend() { mendNow = true; }

int Harp::brokenCount() const {
	int n = 0;
	for (int i = 0; i < STRINGS; i++)
		n += strings[i].member && strings[i].broken;
	return n;
}

int Harp::brokenMask() const {
	int mask = 0;
	for (int i = 0; i < STRINGS; i++)
		if (strings[i].broken)
			mask |= 1 << i;
	return mask;
}

void Harp::setBrokenMask(int mask) {
	for (int i = 0; i < STRINGS; i++) {
		strings[i].broken = (mask >> i) & 1;
		if (strings[i].broken)
			strings[i].held = 0;
	}
}

Seen Harp::seen(int string) const {
	Seen v;
	if (string < 0 || string >= STRINGS)
		return v;
	const String& s = strings[string];
	v.member = s.member;
	v.broken = s.broken;
	v.held = s.held;
	v.pushed = s.pushed;
	v.thick = s.thick;
	v.hz = s.hz;
	for (int n = 1; n <= HARMONICS; n++) {
		// as loud as it is of as loud as that harmonic gets
		const float level = s.cur[n] * std::sqrt((float) n) / normNow;
		if (level > v.level) {
			v.other = v.harmonic;
			v.otherLevel = v.level;
			v.harmonic = n;
			v.level = level;
		}
		else if (level > v.otherLevel) {
			v.other = n;
			v.otherLevel = level;
		}
	}
	if (v.level < 1e-3f)
		v.harmonic = 0;
	if (v.otherLevel < 1e-3f)
		v.other = 0;
	return v;
}

// What changes slowly, worked out every few samples: the wind, which
// harmonic of each string it has hold of, and how loud each is to be.
void Harp::control(const Controls& c) {
	const float dt = (float) block / rate;
	const int members = std::max(1, std::min(STRINGS, c.strings));
	const int tuning = std::max(0, std::min(TUNINGS - 1, c.tuning));
	const float volts = clampf(c.volts == c.volts ? c.volts : 0.f, -6.f, 6.f);
	const float stray = clampf(c.stray, 0.f, 100.f);
	const float wire = clampf(c.wire, 0.05f, 32.f);
	const float air = clampf(c.air, 0.f, 1.f);
	const float width = clampf(c.width, 0.f, 1.f);
	const float swell = clampf(c.swell, 0.01f, 60.f), ring = clampf(c.ring, 0.01f, 120.f);
	float take, below, above;
	holdOf(c.hold, take, below, above);

	// the wind: what is given, its own gusts on it, and how much of it is across the strings
	const float gustiness = clampf(c.gust, 0.f, 1.f);
	float gust = 0.f;
	for (int l = 0; l < 4; l++) {
		gustAt[l] += dt / GUST_SECONDS[l];
		if (gustAt[l] >= 1.f) {
			gustAt[l] -= std::floor(gustAt[l]);
			gustFrom[l] = gustTo[l];
			gustTo[l] = 2.f * chance() - 1.f;
		}
		const float ease = 0.5f - 0.5f * std::cos(PI * gustAt[l]);
		gust += GUST_WEIGHT[l] * (gustFrom[l] + (gustTo[l] - gustFrom[l]) * ease);
	}
	const float given = clampf(c.wind == c.wind ? c.wind : 0.f, 0.f, 10.f);
	const float west = c.west == c.west ? c.west : 0.f, south = c.south == c.south ? c.south : 0.f;
	crossing = c.directed ? across(west, south, c.facing == c.facing ? c.facing : 0.f) : 1.f;
	// a gust is so many times the wind, never less than none: at full, from a third of it to three times
	felt = clampf(given * std::exp(1.6f * gustiness * gust) * crossing, 0.f, 10.f);

	const float loud = std::min(1.f, (felt / FULL_AT) * (felt / FULL_AT));
	const float base = C4 * std::exp2(volts);
	const float top = std::min(TOP_HZ, 0.42f * rate);
	const float norm = GAIN / std::sqrt((float) members);
	normNow = norm;
	const bool mending = mendNow;
	mendNow = false;

	float sum = 0.f;
	for (int i = 0; i < STRINGS; i++) {
		String& s = strings[i];
		s.member = i < members;
		if (mending)
			s.broken = false;
		const float thin = gaugeOf(c.gauge, i);
		s.thick = 1.f / thin;
		s.hz = base * std::exp2(tuningSemis(tuning, i) / 12.f + stray * strayOf(i) / 1200.f);
		// how often the wire is pushed, and where that is among this string's harmonics
		const float shed = felt * wire * thin * base;
		s.pushed = shed / s.hz;

		// which harmonic the wind has hold of
		const bool can = s.member && !s.broken && felt >= CALM;
		if (s.held && (!can || s.pushed < (float) s.held - below || s.pushed > (float) s.held + above || (float) s.held * s.hz > top))
			s.held = 0;
		if (!s.held && can) {
			const int n = (int) std::floor(s.pushed + 0.5f);
			if (n >= 1 && n <= HARMONICS && std::fabs(s.pushed - (float) n) <= take && (float) n * s.hz <= top)
				s.held = n;
		}

		// a string that is singing hard in a strong wind can break
		if (c.snaps && s.held && s.cur[s.held] * std::sqrt((float) s.held) > 0.3f * norm) {
			const float limit = c.snap + (1.f - thinOf(i)) * clampf(c.gauge, 0.f, 1.f) * SNAP_SPREAD;
			if (felt > limit && chance() < 0.3f * (felt - limit + 0.25f) * dt) {
				s.broken = true;
				s.held = 0;
				s.crack = CRACK;
				snappedNow = true;
			}
		}

		// how loud each harmonic is to be: the one held swells, the rest ring away
		const float up = 1.f - std::exp(-dt / swell);
		const float down = 1.f - std::exp(-dt / (!s.member ? 0.05f : (s.broken ? 0.03f : ring)));
		s.count = 0;
		float most = 0.f;
		for (int n = 1; n <= HARMONICS; n++) {
			s.cur[n] = s.to[n]; // where the last few samples were taking it
			float want = 0.f;
			if (n == s.held) {
				// loudest when the wind is right on it, less towards where it lets go
				const float off = (s.pushed - (float) n) / (s.pushed < (float) n ? below : above);
				want = norm * loud * (1.f - 0.5f * off * off) / std::sqrt((float) n);
			}
			if (want <= 0.f && s.to[n] <= 0.f && s.cur[n] <= 0.f) {
				s.live[n] = false;
				continue;
			}
			float to = s.to[n] + (want - s.to[n]) * (want > s.to[n] ? up : down);
			if (to < 1e-5f && want <= 0.f)
				to = 0.f;
			s.da[n] = (to - s.cur[n]) / (float) block;
			s.to[n] = to;
			if (!s.live[n]) {
				// begins wherever in its swing chance has it
				const float at = 2.f * PI * chance();
				s.re[n] = std::cos(at);
				s.im[n] = std::sin(at);
				s.live[n] = true;
			}
			else {
				const float size = std::sqrt(s.re[n] * s.re[n] + s.im[n] * s.im[n]);
				if (size > 1e-6f) {
					s.re[n] /= size;
					s.im[n] /= size;
				}
			}
			const float w = 2.f * PI * std::min((float) n * s.hz, 0.45f * rate) / rate;
			s.cw[n] = std::cos(w);
			s.sw[n] = std::sin(w);
			s.list[s.count++] = n;
			most = std::max(most, to * std::sqrt((float) n));
		}
		if (s.member)
			sum += (most / norm) * (most / norm);

		// the wire's own whistle: a band of noise at the rate it is pushed, quieter while the string has it
		const float whistle = clampf(shed, 40.f, top);
		const float wide = whistle / 5.f;
		const float r = std::exp(-PI * wide / rate);
		s.a1 = 2.f * r * std::cos(2.f * PI * whistle / rate);
		s.a2 = -r * r;
		s.g = 0.5f * (1.f - r * r);
		const float heard = shed > top ? std::max(0.f, 1.f - (shed - top) / top) : 1.f;
		s.noiseTo = s.member && !s.broken ? norm * WHISTLE * air * std::min(2.f, (felt / FULL_AT) * (felt / FULL_AT)) * (s.held ? 0.5f : 1.f) * heard * std::sqrt(rate / wide) * 1.4f : 0.f;

		const float where = members > 1 ? width * (2.f * (float) i / (float) (members - 1) - 1.f) : 0.f;
		s.left = std::cos((clampf(where, -1.f, 1.f) + 1.f) * PI * 0.25f);
		s.right = std::sin((clampf(where, -1.f, 1.f) + 1.f) * PI * 0.25f);
	}
	const float box = clampf(c.box, 0.f, 1.f);
	boxMix = 2.f * box;
	dry = 1.f - 0.6f * box;
	const float level = std::sqrt(sum / (float) members);
	sings += (10.f * std::min(1.f, level) - sings) * (1.f - std::exp(-dt / 0.05f));
}

void Harp::process(const Controls& c, Output& out) {
	if (tick <= 0) {
		control(c);
		tick = block;
	}
	tick--;

	float left = 0.f, right = 0.f;
	for (int i = 0; i < STRINGS; i++) {
		String& s = strings[i];
		float v = 0.f;
		for (int k = 0; k < s.count; k++) {
			const int n = s.list[k];
			const float re = s.re[n] * s.cw[n] - s.im[n] * s.sw[n];
			s.im[n] = s.re[n] * s.sw[n] + s.im[n] * s.cw[n];
			s.re[n] = re;
			s.cur[n] += s.da[n];
			v += s.cur[n] * s.im[n];
		}
		if (s.noiseTo > 0.f || s.noise > 1e-6f || s.crack > 1e-4f) {
			hiss ^= hiss << 13;
			hiss ^= hiss >> 17;
			hiss ^= hiss << 5;
			const float white = (float) (int32_t) hiss * (1.f / 2147483648.f);
			s.noise += (s.noiseTo - s.noise) * noiseG;
			const float x = s.noise * white;
			const float y = s.g * (x - s.x2) + s.a1 * s.y1 + s.a2 * s.y2;
			s.y2 = s.y1;
			s.y1 = y;
			s.x2 = s.x1;
			s.x1 = x;
			v += y + s.crack * white;
			s.crack *= crackFall;
		}
		else if (s.y1 != 0.f || s.y2 != 0.f)
			s.y1 = s.y2 = s.x1 = s.x2 = s.noise = 0.f;
		left += v * s.left;
		right += v * s.right;
	}

	// the box
	float sides[2] = {left, right};
	for (int b = 0; b < 2; b++) {
		Box& bx = boxes[b];
		const float x = sides[b], edge = x - bx.x2;
		float y = 0.f;
		for (int k = 0; k < 3; k++) {
			const float v = bx.g[k] * edge + bx.a1[k] * bx.y1[k] + bx.a2[k] * bx.y2[k];
			bx.y2[k] = bx.y1[k];
			bx.y1[k] = v;
			y += v;
		}
		bx.x2 = bx.x1;
		bx.x1 = x;
		sides[b] = dry * x + boxMix * y;
	}
	out.left = soft(sides[0]);
	out.right = soft(sides[1]);
	out.sings = sings;
	out.felt = felt;
	out.snapped = snappedNow;
	snappedNow = false;
}

} // namespace windhearpe
