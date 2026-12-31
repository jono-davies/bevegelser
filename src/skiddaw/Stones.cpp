// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Stones.hpp"
#include <cmath>

namespace skiddaw {

namespace {

const double PI = 3.14159265358979323846;
const int CONTROL_EVERY = 16;
const float KNOCK = 1.5f;       // how much of the mallet's own push is heard
const float VOLTS = 11.f;       // a hard stroke on one stone, about
const float HAND_SECONDS = 0.04f;
const float LET_GO_SECONDS = 0.03f;
const float FALL_SECONDS = 0.06f;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// A bar free at both ends: where its bending modes lie, and each against the first.
const double BETA[NUM_BEND] = {4.730040745, 7.853204624, 10.995607838, 14.137165491, 17.278759657};
const float BEND[NUM_BEND] = {1.f, 2.7565f, 5.4039f, 8.9330f, 13.3443f};
const float GAIN[NUM_MODES] = {1.f, 0.7f, 0.5f, 0.35f, 0.25f, 0.6f, 0.3f};

const RockKind ROCKS[NUM_ROCKS] = {
	{"HORNFELS", 5200.f, 3200.f, 600.f, 0.0275f, 0.f},
	{"LIMESTONE", 4700.f, 2900.f, 350.f, 0.030f, -0.3f},
	{"GRANITE", 4300.f, 2650.f, 250.f, 0.035f, 0.1f},
	{"SLATE", 5600.f, 3450.f, 180.f, 0.012f, 0.f},
};

// A number from -1 to 1 for a stone of a set, the same every time.
float chance(int set, int stone, int what) {
	uint32_t h = (uint32_t) (set + 1) * 0x9E3779B1u ^ (uint32_t) (stone + 1) * 0x85EBCA6Bu ^ (uint32_t) (what + 1) * 0xC2B2AE35u;
	h ^= h >> 16;
	h *= 0x7FEB352Du;
	h ^= h >> 15;
	h *= 0x846CA68Bu;
	h ^= h >> 16;
	return (float) (h >> 8) / 8388608.f - 1.f;
}

// What is asked of chance, by number.
enum { CH_CENTS = 0, CH_RATIO = 1 /* and the six after */, CH_RING = 10, CH_DULL = 11 };

// Where each stone stands among its set, from the first to go dull to the last.
struct DullRanks {
	uint8_t rank[NUM_SETS][NUM_STONES];
	DullRanks() {
		for (int s = 0; s < NUM_SETS; s++)
			for (int i = 0; i < NUM_STONES; i++) {
				const float mine = chance(s, i, CH_DULL);
				int before = 0;
				for (int j = 0; j < NUM_STONES; j++) {
					const float theirs = chance(s, j, CH_DULL);
					if (theirs < mine || (theirs == mine && j < i))
						before++;
				}
				rank[s][i] = (uint8_t) before;
			}
	}
};
const DullRanks& dullRanks() {
	static const DullRanks ranks;
	return ranks;
}

// A stubby bar bends less freely than a thin one: how far a mode falls short.
float stub(int mode, float thickOverLength) {
	const float b = (float) BETA[mode] * thickOverLength;
	return 1.f / std::sqrt(1.f + b * b / 3.f);
}

// Past 8 V the sum of many stones is bent in, to 12 V at most.
inline float bend(float v) {
	const float a = std::fabs(v);
	if (a <= 8.f)
		return v;
	const float b = 8.f + 4.f * std::tanh((a - 8.f) / 4.f);
	return v < 0.f ? -b : b;
}

} // namespace

const RockKind& rockKind(int rock) { return ROCKS[clampi(rock, 0, NUM_ROCKS - 1)]; }

float ringTimes(float knob) { return 0.1f * std::pow(30.f, clampf(knob, 0.f, 1.f)); }

int dullCount(float found) {
	found = clampf(found, 0.f, 1.f);
	if (found < 0.5f)
		return 0;
	const float share = 1.f / 12.f + (found - 0.5f) * 2.f * (1.f / 4.f - 1.f / 12.f);
	return (int) std::floor(share * NUM_STONES + 0.5f);
}

bool isSharp(int index) {
	static const bool sharp[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
	return sharp[((index % 12) + 12) % 12];
}

int stoneOf(float volts) {
	int i = (int) std::floor(volts * 12.f + 0.5f) + 12; // C3 is the lowest
	while (i < 0)
		i += 12;
	while (i >= NUM_STONES)
		i -= 12;
	return i;
}

double bendShape(int mode, double place) {
	mode = clampi(mode, 0, NUM_BEND - 1);
	const double b = BETA[mode];
	const double sigma = (std::cosh(b) - std::cos(b)) / (std::sinh(b) - std::sin(b));
	const double z = b * (place < 0. ? 0. : (place > 1. ? 1. : place));
	return 0.5 * (std::cosh(z) + std::cos(z) - sigma * (std::sinh(z) + std::sin(z)));
}

float contactTime(float hard, float vel) {
	hard = clampf(hard, 0.f, 1.f);
	vel = clampf(vel, 0.f, 1.f);
	// felt is on the stone for three thousandths of a second, steel for a fifth of one; a harder stroke is a shorter one
	return 0.003f * std::pow(0.2f / 3.f, hard) * (1.3f - 0.6f * vel);
}

Stone makeStone(int index, const Knobs& k) {
	index = clampi(index, 0, NUM_STONES - 1);
	const RockKind& rock = rockKind(k.rock);
	const int set = clampi(k.set, 0, NUM_SETS - 1);
	const float found = clampf(k.found, 0.f, 1.f);
	Stone s;
	s.cents = 35.f * found * chance(set, index, CH_CENTS);
	const float nominal = C3 * std::exp2((float) index / 12.f);

	// Its size with TUNE at its middle. A free bar's note is 1.028 times its
	// thickness over its length squared, times the speed of sound along it,
	// less what a stubby bar falls short by.
	const float t = rock.thick;
	float len = std::sqrt(1.028f * t * rock.speed / nominal);
	for (int pass = 0; pass < 4; pass++)
		len = std::sqrt(1.028f * t * rock.speed * stub(0, t / len) / nominal);
	const float w = 0.08f - 0.02f * (float) index / (float) (NUM_STONES - 1);

	// Bending: a plain bar's modes, lower in a stubby stone.
	const float slim = t / len;
	const float first = stub(0, slim);
	float nat[NUM_BEND];
	for (int m = 0; m < NUM_BEND; m++)
		nat[m] = BEND[m] * stub(m, slim) / first;
	// CHIP: stone taken from the middle leaves the overtones high, to two
	// octaves for the second mode; chipped at the ends, low, to 2.2.
	const float chip = clampf(k.chip, 0.f, 1.f);
	const float amount = std::fabs(chip - 0.5f) * 2.f;
	const float target = chip < 0.5f ? 4.f : 2.2f;
	const float second = nat[1] * std::pow(target / nat[1], amount);
	const float moved = second / nat[1];
	static const float SHARE[NUM_BEND] = {0.f, 1.f, 0.75f, 0.55f, 0.4f}; // the higher modes are moved less
	s.ratio[0] = 1.f;
	for (int m = 1; m < NUM_BEND; m++)
		s.ratio[m] = nat[m] * std::pow(moved, SHARE[m]);
	// Twisting: its note goes as one over the length, so it does not keep step with the bending.
	const float beta = (1.f - 0.63f * t / w) / 3.f;
	const float twist = rock.shear * std::sqrt(12.f * beta * t * t / (w * w + t * t)) / (2.f * len);
	s.ratio[NUM_BEND] = twist / nominal;
	s.ratio[NUM_BEND + 1] = 2.f * twist / nominal;
	// FOUND: a found slab's overtones are where its shape puts them.
	for (int m = 1; m < NUM_MODES; m++) {
		s.ratio[m] *= 1.f + 0.25f * found * chance(set, index, CH_RATIO + m - 1);
		if (s.ratio[m] < 1.05f)
			s.ratio[m] = 1.05f;
	}
	for (int m = 0; m < NUM_MODES; m++)
		s.gain[m] = GAIN[m] * std::pow(s.ratio[m], rock.tilt);
	s.ringScale = std::exp2(found * chance(set, index, CH_RING));
	s.dull = dullRanks().rank[set][index] < dullCount(found);

	// TUNE makes every stone larger or smaller, alike in every way.
	const float size = std::exp2(-k.tune);
	s.hz = nominal * std::exp2(k.tune + s.cents / 1200.f);
	s.length = len * size;
	s.width = w * size;
	s.thick = t * size;
	s.pan = (float) index / (float) (NUM_STONES - 1) * 2.f - 1.f;
	return s;
}

float ringOf(const Stone& s, int mode, const Knobs& k) {
	mode = clampi(mode, 0, NUM_MODES - 1);
	const float hz = s.hz * s.ratio[mode];
	const float quality = rockKind(k.rock).quality / (1.f + hz / 8000.f);
	float t = 2.2f * quality / hz * ringTimes(k.ring) * s.ringScale * (s.dull ? 0.1f : 1.f);
	if (t > 40.f)
		t = 40.f;
	// What it lies on: ropes under the still places lose nothing, a bench takes the note most.
	const float rest = clampf(k.rest, 0.f, 1.f);
	const float taken = rest * rest * 46.f * (mode == 0 ? 1.f : (mode < NUM_BEND ? 0.5f : 0.7f));
	return 6.9078f / (6.9078f / t + taken);
}

bool Roll::process(bool on, float pace, float asked, float sampleTime, float& vel) {
	if (!on) {
		was = false;
		return false;
	}
	asked = clampf(asked, 0.f, 1.f);
	// a louder roll is a faster one
	const float pair = 2.f / (clampf(pace, 1.f, 60.f) * (0.8f + 0.4f * asked));
	bool falls = false;
	if (!was) {
		was = true;
		hand = 0;
		wait = 0.f;
		falls = true;
	}
	else {
		wait -= sampleTime;
		if (wait <= 0.f) {
			hand ^= 1;
			falls = true;
		}
	}
	if (falls) {
		// the second hand is a little softer and a little late
		vel = hand ? asked * 0.85f : asked;
		wait += pair * (hand ? 0.46f : 0.54f);
		if (wait < sampleTime)
			wait = sampleTime;
	}
	return falls;
}

Frame::Frame() { reset(); }

void Frame::setRate(float r) {
	rate = r > 1000.f ? r : 1000.f;
	envFall = std::exp(-1.f / (0.15f * rate));
	for (int n = 0; n < numLive; n++)
		tuneRing(live[n]);
}

void Frame::reset() {
	for (int i = 0; i < NUM_STONES; i++)
		rings[i] = Ring();
	numLive = 0;
	last = -1;
	dullStruck = false;
	hand = false;
	tick = 0;
	env = 0.f;
	if (envFall == 0.f)
		envFall = std::exp(-1.f / (0.15f * rate));
	if (!built)
		set(knobs);
}

void Frame::set(const Knobs& k) {
	const bool again = !built || k.set != knobs.set || k.rock != knobs.rock || k.found != knobs.found
		|| k.chip != knobs.chip || k.tune != knobs.tune;
	knobs = k;
	if (again) {
		built = true;
		for (int i = 0; i < NUM_STONES; i++)
			stones[i] = makeStone(i, knobs);
	}
}

int Frame::ringing() const {
	int n = 0;
	for (int a = 0; a < numLive; a++)
		if (!rings[live[a]].letGo)
			n++;
	return n;
}

void Frame::still(int i) {
	Ring& g = rings[i];
	g = Ring();
	for (int a = 0; a < numLive; a++)
		if (live[a] == i) {
			live[a] = live[--numLive];
			break;
		}
}

// A ringing stone's modes, as the knobs now stand.
void Frame::tuneRing(int i) {
	Ring& g = rings[i];
	const Stone& st = stones[i];
	const float stopped = g.letGo ? LET_GO_SECONDS : (hand ? HAND_SECONDS : (g.damped ? FALL_SECONDS : 0.f));
	for (int m = 0; m < NUM_MODES; m++) {
		const float hz = st.hz * st.ratio[m];
		if (hz > 0.45f * rate) { // too high to be made at this rate
			g.c[m] = g.s[m] = g.r[m] = g.g[m] = 0.f;
			g.x[m] = g.y[m] = 0.f;
			continue;
		}
		const float w = 2.f * (float) PI * hz / rate;
		g.c[m] = std::cos(w);
		g.s[m] = std::sin(w);
		float t = ringOf(st, m, knobs);
		if (stopped > 0.f && t > stopped)
			t = stopped;
		g.r[m] = std::exp(-6.9078f / (t * rate));
		g.g[m] = st.gain[m];
	}
	// A cracked stone rattles when it is struck hard, and so does any stone on a bench.
	g.rattle = st.dull ? 0.12f : (knobs.rest > 0.7f ? 0.35f - 0.75f * (knobs.rest - 0.7f) : 0.f);
	const float angle = (clampf(st.pan * clampf(knobs.width, 0.f, 1.f), -1.f, 1.f) + 1.f) * (float) PI / 4.f;
	g.pl = std::cos(angle);
	g.pr = std::sin(angle);
}

void Frame::control() {
	for (int a = numLive - 1; a >= 0; a--) {
		const int i = live[a];
		Ring& g = rings[i];
		tuneRing(i);
		float sum = 0.f;
		for (int m = 0; m < NUM_MODES; m++)
			sum += g.g[m] * g.g[m] * (g.x[m] * g.x[m] + g.y[m] * g.y[m]);
		const float now = std::sqrt(sum);
		g.level = g.pulseLeft > 0 && g.level > now ? g.level : now;
		if (g.pulseLeft == 0 && now < 2e-5f)
			still(i);
	}
}

void Frame::strike(int i, float vel) {
	if (i < 0 || i >= NUM_STONES)
		return;
	if (!built)
		set(knobs);
	Ring& g = rings[i];
	vel = clampf(vel, 0.f, 1.f);
	const float push = 0.03f + 0.97f * std::pow(vel, 1.7f);
	// The head is thrown back sooner by a small stone than by a great one:
	// its time on the stone is as the knob says at C4, shorter above, longer below.
	const float size = clampf(std::pow(261.6256f / stones[i].hz, 0.6f), 0.2f, 3.f);
	const int n = clampi((int) std::floor(contactTime(knobs.hard, vel) * size * rate + 0.5f), 1, 4096);
	g.pulseLen = n;
	g.pulseLeft = n;
	g.pulseSize = push * (float) std::sin(PI / (2. * n)); // so that the whole push adds up to `push`
	const double place = 0.5 + 0.5 * clampf(knobs.where, 0.f, 1.f);
	for (int m = 0; m < NUM_BEND; m++)
		g.in[m] = (float) bendShape(m, place);
	const float edge = clampf(knobs.edge, 0.f, 1.f);
	g.in[NUM_BEND] = edge * (float) std::cos(PI * place);
	g.in[NUM_BEND + 1] = edge * (float) std::cos(2. * PI * place);
	g.damped = false;
	g.letGo = false;
	if (!g.active) {
		g.active = true;
		live[numLive++] = i;
	}
	tuneRing(i);
	if (g.level < push)
		g.level = push;
	last = i;
	if (stones[i].dull)
		dullStruck = true;
	// too many: the quietest of the others is let go
	while (ringing() > MAX_RINGING) {
		int quiet = -1;
		for (int a = 0; a < numLive; a++) {
			const int j = live[a];
			if (j != i && !rings[j].letGo && (quiet < 0 || rings[j].level < rings[quiet].level))
				quiet = j;
		}
		if (quiet < 0)
			break;
		rings[quiet].letGo = true;
		tuneRing(quiet);
	}
}

void Frame::release(int i) {
	if (i < 0 || i >= NUM_STONES || !knobs.dampOnFall)
		return;
	Ring& g = rings[i];
	if (g.active && !g.damped) {
		g.damped = true;
		tuneRing(i);
	}
}

void Frame::process(const Knobs& k, bool handOn, Heard& out) {
	if (--tick <= 0) {
		tick = CONTROL_EVERY;
		set(k);
		hand = handOn;
		control();
	}
	float l = 0.f, r = 0.f;
	for (int a = 0; a < numLive; a++) {
		Ring& g = rings[live[a]];
		float push = 0.f;
		if (g.pulseLeft > 0) {
			const int at = g.pulseLen - g.pulseLeft;
			push = g.pulseSize * (float) std::sin(PI * (at + 0.5) / g.pulseLen);
			g.pulseLeft--;
		}
		float sum = 0.f;
		for (int m = 0; m < NUM_MODES; m++) {
			const float x = g.r[m] * (g.c[m] * g.x[m] - g.s[m] * g.y[m]) + push * g.in[m];
			const float y = g.r[m] * (g.s[m] * g.x[m] + g.c[m] * g.y[m]);
			g.x[m] = x;
			g.y[m] = y;
			sum += g.g[m] * y;
		}
		if (g.rattle > 0.f) {
			const float y0 = g.y[0];
			if (!g.below && y0 < -g.rattle) {
				// the crack closes: the note is checked and its overtones jarred
				g.below = true;
				const float jar = 0.25f * -y0;
				g.x[2] += jar;
				g.x[3] -= 0.7f * jar;
				g.x[0] *= 0.9f;
				g.y[0] *= 0.9f;
			}
			else if (g.below && y0 > 0.f)
				g.below = false;
		}
		sum += KNOCK * push;
		l += g.pl * sum;
		r += g.pr * sum;
	}
	const float lv = clampf(k.level, 0.f, 1.f) / 0.7f;
	const float gain = VOLTS * lv * lv;
	out.l = bend(l * gain);
	out.r = bend(r * gain);
	const float loud = std::fabs(out.l) > std::fabs(out.r) ? std::fabs(out.l) : std::fabs(out.r);
	env = loud > env ? loud : env * envFall;
	out.env = clampf(env * 1.25f, 0.f, 10.f);
}

} // namespace skiddaw
