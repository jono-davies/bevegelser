// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Machine.hpp"
#include <algorithm>
#include <cmath>

namespace woh {

namespace {
const float PI = 3.14159265f;
inline float clampf(float x, float a, float b) { return !(x > a) ? a : (x > b ? b : x); }
const float RATIO[STEPS] = {1.f, 2.f / 3.f, 0.5f, 1.f / 3.f, 0.25f};
const float OCTAVES[STEPS] = {0.f, -0.5849625f, -1.f, -1.5849625f, -2.f};
const float LEAK_AT[LINES] = {0.9f, 0.7f, 0.5f, 0.3f, 0.1f};
const float MU = 255.f;
const float MEND = 0.04f;       // how far above its mark a thing mends
const float WOB_SECONDS[2] = {0.7f, 0.83f};
const float Q[2] = {0.5412f, 1.3066f}; // two stages: four poles, flat
inline double wrap(double x, double n) {
	x = std::fmod(x, n);
	return x < 0.0 ? x + n : x;
}
inline double nearer(double x, double n) { // the same place, as the shortest way round: -n/2 to n/2
	x = std::fmod(x, n);
	if (x > 0.5 * n)
		x -= n;
	else if (x < -0.5 * n)
		x += n;
	return x;
}
} // namespace

float stepRatio(int step) { return RATIO[std::max(0, std::min(STEPS - 1, step))]; }
float stepOctaves(int step) { return OCTAVES[std::max(0, std::min(STEPS - 1, step))]; }
int nearestStep(float octaves) {
	int best = 0;
	for (int i = 1; i < STEPS; i++)
		if (std::fabs(octaves - OCTAVES[i]) < std::fabs(octaves - OCTAVES[best]))
			best = i;
	return best;
}
const char* stepName(int step) {
	static const char* const NAMES[STEPS] = {"FULL", "-5TH", "-8VE", "-12TH", "-15TH"};
	return NAMES[std::max(0, std::min(STEPS - 1, step))];
}
float spanOf(float knob) { return SPAN_LEAST + (SPAN_MOST - SPAN_LEAST) * clampf(knob, 0.f, 1.f); }
int pulsesOf(float knob) { return 1 << std::max(0, std::min(4, (int) (clampf(knob, 0.f, 1.f) * 4.f + 0.5f))); }
float recoverOf(float knob) { return RECOVER_LEAST * std::pow(RECOVER_MOST / RECOVER_LEAST, clampf(knob, 0.f, 1.f)); }
float leakAt(int line) { return LEAK_AT[std::max(0, std::min(LINES - 1, line))]; }

int mapSlice(int slice, int stuck, int values) {
	for (int k = 0; k < LINES; k++)
		if (stuck & (1 << k)) {
			const int bit = 1 << (LINES - 1 - k); // the 1/2 line is the address's top bit
			slice = (values & (1 << k)) ? (slice | bit) : (slice & ~bit);
		}
	return slice & (SLICES - 1);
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

// Squeezed before its bits are taken and opened out after, as old samplers did, so that quiet sound keeps more
// of them than loud.
float squeeze(float v, float bits) {
	if (bits >= 15.9f)
		return v;
	const float x = clampf(std::fabs(v) * 0.1f, 0.f, 1.f);
	const float half = 0.5f * std::exp2(clampf(bits, 1.f, 16.f));
	const float squeezed = std::log1p(MU * x) / std::log1p(MU);
	const float kept = std::floor(squeezed * half + 0.5f) / half;
	const float opened = std::expm1(std::min(1.f, kept) * std::log1p(MU)) / MU;
	return v < 0.f ? -10.f * opened : 10.f * opened;
}

float Machine::Filter::run(float x, const float* a1, const float* a2, const float* a3) {
	for (int i = 0; i < 2; i++) {
		const float v3 = x - s2[i];
		const float v1 = a1[i] * s1[i] + a2[i] * v3;
		const float v2 = s2[i] + a2[i] * s1[i] + a3[i] * v3;
		s1[i] = 2.f * v1 - s1[i];
		s2[i] = 2.f * v2 - s2[i];
		x = v2;
	}
	return x;
}

Machine::Machine() {
	setRate(48000.f);
	reset(1);
}

void Machine::setRate(float sampleRate) {
	rate = sampleRate >= 1000.f ? sampleRate : 48000.f;
	capacity = (int) (MOST_SECONDS * rate) + 4;
	for (int d = 0; d < 2; d++)
		sides[d].cell.assign((size_t) capacity, 0.f);
	period = 0.5f * rate;
	cells = std::max(64, std::min(capacity - 4, (int) (2.f * rate + 0.5f)));
	base = prevBase = 0.0;
	tick = 0;
}

float Machine::chance() {
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return (float) (rng >> 8) * (1.f / 16777216.f);
}

void Machine::reset(uint32_t seed) {
	rng = seed ? seed : 0x2545F491u;
	for (int d = 0; d < 2; d++) {
		Side& s = sides[d];
		std::fill(s.cell.begin(), s.cell.end(), 0.f);
		s.prevIn = s.lastWet = s.hp = s.hpIn = s.msIn = s.msKept = s.inPeak = 0.f;
		s.prevPm = s.prevRead = -1.0; // where the reader is before the first sample: a cell behind the writer
		s.oldHead = 0.0;
		s.fading = s.replaying = false;
		s.fade = 0.f;
		s.wobFrom = 2.f * chance() - 1.f;
		s.wobTo = 2.f * chance() - 1.f;
		s.wobAt = chance();
		s.wobTime = WOB_SECONDS[d];
		s.wobRef = 0.f;
		s.pre.clear();
		s.post.clear();
	}
	base = prevBase = 0.0;
	started = false;
	sinceClock = 0;
	sinceReset = 1 << 30;
	count = 0;
	ratio = wanted = ratioSmooth = 1.f;
	step = 0;
	for (int k = 0; k < LINES; k++) {
		active[k] = tripped[k] = byCrash[k] = invert[k] = false;
		value[k] = 0;
		lineIdx[k] = 0;
	}
	env = 0.f;
	supply = 1.f;
	depth = 1.f;
	bitsNowV = 16.f;
	writeGain = 1.f;
	fallen = 0;
	down = mending = crashNow = sliceNow = false;
	tick = 0;
	filtering = false;
	for (int i = 0; i < PEAKS; i++)
		peak[i] = 0.f;
	peakBin = -1;
}

void Machine::resize(int to) {
	to = std::max(64, std::min(capacity - 4, to));
	if (to == cells)
		return;
	cells = to;
	base = wrap(base, (double) cells);
	prevBase = base;
	for (int k = 0; k < LINES; k++)
		lineIdx[k] = (long) std::floor(wrap(base - 1.0, (double) cells) * (double) (2 << k) / (double) cells);
}

int Machine::stuckMask() const {
	int m = 0;
	for (int k = 0; k < LINES; k++)
		if (active[k])
			m |= 1 << k;
	return m;
}

int Machine::valueMask() const {
	int m = 0;
	for (int k = 0; k < LINES; k++)
		if (value[k])
			m |= 1 << k;
	return m;
}

uint32_t Machine::reach() const {
	uint32_t r = 0;
	const int stuck = stuckMask(), values = valueMask();
	for (int s = 0; s < SLICES; s++)
		r |= 1u << mapSlice(s, stuck, values);
	return r;
}

float Machine::readerAt() const { return (float) (wrap(sides[0].prevRead, (double) cells) / (double) cells); }

// What changes slowly, worked out every few samples: the supply and what its sinking sets off, the clock that is
// wanted, the filter that follows the clock.
void Machine::control(const Controls& c) {
	const float dt = 16.f / rate;

	if (!c.clocked) {
		started = false;
		resize((int) (clampf(c.seconds, 0.02f, MOST_SECONDS) * rate + 0.5f));
	}

	// the supply: loudness takes it away at once, and it comes back in the time RECOVER says
	const float loud = std::min(1.5f, env / LOUD);
	const float want = clampf(1.f - 1.5f * clampf(c.starve, 0.f, 1.f) * loud - clampf(c.supply == c.supply ? c.supply : 0.f, 0.f, 10.f) * 0.1f, 0.f, 1.f);
	supply += (want - supply) * (1.f - std::exp(-dt / (want < supply ? 0.03f : clampf(c.recover, 0.01f, 30.f))));
	supply = clampf(supply, 0.f, 1.f);

	// 1: the clock wanders more
	depth = 1.f + 2.f * (1.f - supply);
	// 2: bits thin
	const float bits = clampf(c.bits == c.bits ? c.bits : BITS_MOST, BITS_LEAST, BITS_MOST);
	const float thin = clampf((THIN_FROM - supply) / (THIN_FROM - THIN_TO), 0.f, 1.f);
	bitsNowV = std::floor(bits + (BITS_LEAST - bits) * thin + 0.5f); // bits are whole
	// 3: the clock falls, a step at a time
	while (fallen < 3 && supply < FALL_AT[fallen])
		fallen++;
	while (fallen > 0 && supply > FALL_AT[fallen - 1] + MEND)
		fallen--;
	// 4: weak lines stick, the shortest slice first
	for (int k = 0; k < LINES; k++) {
		if (supply < WEAK_AT[k])
			tripped[k] = true;
		else if (supply > WEAK_AT[k] + MEND)
			tripped[k] = false;
	}
	// 5: it locks up, in the eighth it is in, and comes back at the next edge of the span once the supply is back
	if (!down && supply < CRASH_AT) {
		down = true;
		mending = false;
		crashNow = true;
		for (int k = 0; k < CRASH_LINES; k++)
			if (!active[k]) {
				active[k] = true;
				byCrash[k] = true;
				value[k] = (int) (lineIdx[k] & 1);
			}
	}
	if (down && supply > MEND_AT)
		mending = true;
	else if (down && supply < CRASH_AT)
		mending = false;

	// the clock that is wanted
	const float asked = clampf(c.rate == c.rate ? c.rate : 0.f, -2.f, 0.f);
	if (c.free) {
		const float octaves = std::max(-2.f, asked - 2.f * clampf((FALL_AT[0] - supply) / (FALL_AT[0] - 0.15f), 0.f, 1.f));
		wanted = std::exp2(octaves);
		step = nearestStep(octaves);
		// it slides there
		ratio += (wanted - ratio) * (1.f - std::exp(-dt / 0.02f));
		if (std::fabs(wanted - ratio) < 1e-4f)
			ratio = wanted;
	}
	else {
		step = std::min(STEPS - 1, nearestStep(asked) + fallen);
		wanted = RATIO[step]; // taken up at the next edge of a thirty-second
	}
	ratioSmooth += (ratio - ratioSmooth) * (1.f - std::exp(-dt / 0.1f));

	// the lines of the two sides stick unlike
	const float leak = clampf(c.leak, 0.f, 1.f);
	for (int k = 0; k < LINES; k++)
		invert[k] = leak > LEAK_AT[k];

	// the fade where slices meet: up to a fifth of the shortest slice
	const float slice = (float) cells / (float) SLICES / std::max(0.05f, ratio); // in samples
	const float fadeLength = clampf(c.window, 0.f, 1.f) * 0.2f * slice;
	fadeStep = fadeLength >= 1.f ? 1.f / fadeLength : 1.f;

	// the wander of the clock, as a place the reader of a held slice strays from: at most DRIFT either way in pitch
	wobCells = 0.0595f * clampf(c.drift, 0.f, DRIFT_MOST) * depth * (1.f / PI) * rate * ratioSmooth;

	// the filter that follows the clock
	tone = clampf(c.tone, 0.f, 1.f);
	const float cut = 0.45f * rate * std::pow(clampf(ratioSmooth, 0.05f, 1.f), 1.f - tone);
	filtering = cut < 0.44f * rate;
	if (filtering) {
		const float g = std::tan(PI * cut / rate);
		for (int i = 0; i < 2; i++) {
			const float k = 1.f / Q[i];
			fa1[i] = 1.f / (1.f + g * (g + k));
			fa2[i] = g * fa1[i];
			fa3[i] = g * fa2[i];
		}
	}
}

// The edges of the slices, as the reader comes to them. A line sticks, and lets go, only on an edge of its own
// slice; it sticks at what it was in the slice just gone by.
void Machine::edges(const Controls& c) {
	const double at = wrap(base - 1.0, (double) cells);
	const bool round = at < wrap(prevBase - 1.0, (double) cells) - 0.5 * (double) cells; // once round: an edge of the span
	if (round && down && mending) {
		down = mending = false;
		for (int k = 0; k < LINES; k++)
			byCrash[k] = false;
	}
	for (int k = 0; k < LINES; k++) {
		const long idx = (long) std::floor(at * (double) (2 << k) / (double) cells);
		if (idx == lineIdx[k])
			continue;
		const bool want = c.stuck[k] || (c.weak[k] && tripped[k]) || (down && k < CRASH_LINES);
		if (want && !active[k]) {
			active[k] = true;
			value[k] = (int) (lineIdx[k] & 1);
		}
		else if (!want && active[k])
			active[k] = false;
		lineIdx[k] = idx;
		if (k == LINES - 1 && !c.free)
			ratio = wanted;
	}
}

float Machine::read(const Side& s, double at) const {
	at = wrap(at, (double) cells);
	const int i = (int) at;
	const float f = (float) (at - (double) i);
	const float a = s.cell[(size_t) (i < cells ? i : 0)], b = s.cell[(size_t) (i + 1 < cells ? i + 1 : 0)];
	return a + (b - a) * f * (1.f - tone); // raw, each cell is held till the next
}

void Machine::process(const Controls& c, const Input& in, Output& out) {
	// the clock that comes in
	if (in.reset) {
		base = 0.0;
		count = 0;
		sinceReset = 0;
	}
	else if (sinceReset < (1 << 30))
		sinceReset++;
	if (c.clocked && in.clock) {
		if (started && sinceClock > 8 && sinceClock < (long) (8.f * rate))
			period = (float) sinceClock;
		sinceClock = 0;
		const int pulses = std::max(1, std::min(64, c.pulses));
		if (!started) {
			started = true;
			count = 0;
			if (sinceReset > (long) (0.002f * rate))
				base = 0.0;
		}
		else if (sinceReset > (long) (0.002f * rate)) // a pulse that comes with a reset is the span's first
			count = (count + 1) % pulses;
		count %= pulses;
		resize((int) (period * (float) pulses + 0.5f));
		// at full, the writer is kept where the clock says it should be
		if (ratio == 1.f && !c.free) {
			const double should = (double) count / (double) pulses * (double) cells;
			if (std::fabs(nearer(should - base, (double) cells)) > (double) cells / 64.0)
				base = std::floor(should);
		}
	}
	sinceClock++;

	if (tick <= 0) {
		control(c);
		tick = 16;
	}
	tick--;

	// loudness, for the supply
	{
		const float x = c.side ? std::fabs(in.side) : std::max(std::fabs(in.left), std::fabs(in.right));
		const float level = x == x ? std::min(x, 100.f) : 0.f;
		env += (level - env) * (level > env ? 1.f - std::exp(-1.f / (0.003f * rate)) : 1.f - std::exp(-1.f / (0.06f * rate)));
	}

	// the machine's clock
	prevBase = base;
	if (ratio == 1.f)
		base = std::floor(base + 0.5) + 1.0; // at full a cell is a sample, and what is read is what was written
	else
		base += (double) ratio;
	if (base >= (double) cells)
		base -= (double) cells;
	double moved = base - prevBase;
	if (moved < 0.0)
		moved += (double) cells;
	if (moved > 4.0 || moved <= 0.0) // put somewhere else: by a reset, the clock, or a new span
		moved = (double) ratio;
	const double from = base - moved; // may be under nothing; cells are counted round

	edges(c);

	// writing stops and starts over a moment, so that what is kept has no step in it
	{
		const float to = c.hold || down ? 0.f : 1.f;
		const float move = std::max(fadeStep, 1.f / (0.02f * rate));
		writeGain = to > writeGain ? std::min(to, writeGain + move) : std::max(to, writeGain - move);
	}

	const int stuck = stuckMask(), values = valueMask();
	int otherValues = values;
	for (int k = 0; k < LINES; k++)
		if (invert[k])
			otherValues ^= 1 << k;
	const float loop = clampf(c.loop, 0.f, 1.f);
	const float mix = clampf(c.mix, 0.f, 1.f);
	const float inputs[2] = {in.left == in.left ? clampf(in.left, -100.f, 100.f) : 0.f, in.right == in.right ? clampf(in.right, -100.f, 100.f) : 0.f};
	float outs[2];
	sliceNow = false;

	for (int d = 0; d < 2; d++) {
		Side& s = sides[d];
		const float dry = inputs[d];
		const float x = filtering ? s.pre.run(dry, fa1, fa2, fa3) : dry;

		// the writer: every cell it has come to since the last sample
		const long first = (long) std::floor(from) + 1, last = (long) std::floor(base);
		if (writeGain > 0.f)
			for (long n = first; n <= last; n++) {
				const float t = (float) (((double) n - from) / moved);
				const float v = s.prevIn + (x - s.prevIn) * t;
				long i = n % (long) cells;
				if (i < 0)
					i += cells;
				float& cell = s.cell[(size_t) i];
				// LOOP: what is being read goes back in; where the reader is reading what comes in, what was there
				const float whole = soft(v + loop * (s.replaying ? s.lastWet : cell));
				float kept = whole;
				if (bitsNowV < 15.9f) {
					// Few bits round a sound up. It is never kept higher than what has lately come in, and it is
					// turned down again so that it is never kept louder.
					s.inPeak = std::max(std::fabs(whole), s.inPeak * (1.f - 1.f / (0.1f * rate)));
					kept = clampf(squeeze(whole, bitsNowV), -s.inPeak, s.inPeak);
					const float a = 1.f / (0.02f * rate);
					s.msIn += (whole * whole - s.msIn) * a;
					s.msKept += (kept * kept - s.msKept) * a;
					if (s.msKept > s.msIn)
						kept *= std::sqrt(s.msIn / s.msKept);
				}
				cell += (kept - cell) * writeGain;
				if (d == 0) {
					const int bin = (int) ((long) PEAKS * i / (long) cells);
					if (bin != peakBin) {
						peakBin = bin;
						peak[bin] = 0.f;
					}
					peak[bin] = std::max(peak[bin], std::min(1.f, std::fabs(cell) * 0.1f));
				}
			}
		s.prevIn = x;

		// the reader: a cell behind the writer, in the slice its lines allow
		const double natural = wrap(base - 1.0, (double) cells);
		const double width = (double) cells / (double) SLICES;
		const int slice = std::max(0, std::min(SLICES - 1, (int) (natural / width)));
		const int mapped = mapSlice(slice, stuck, d == 0 ? values : otherValues);
		const double pm = natural + (double) (mapped - slice) * width;
		const bool replaying = mapped != slice;

		// its own wander
		s.wobAt += 1.f / (s.wobTime * rate);
		if (s.wobAt >= 1.f) {
			s.wobAt -= 1.f;
			s.wobFrom = s.wobTo;
			s.wobTo = 2.f * chance() - 1.f;
		}
		const float wob = wobCells * s.wobTime * (s.wobFrom + (s.wobTo - s.wobFrom) * (0.5f - 0.5f * std::cos(PI * s.wobAt)));

		// where it leaves one slice for another, the two are faded across
		if (std::fabs(nearer(pm - (s.prevPm + moved), (double) cells)) > 0.5 || replaying != s.replaying) {
			s.oldHead = s.prevRead + moved;
			s.fading = fadeStep < 1.f;
			s.fade = 0.f;
			s.wobRef = wob;
			if (d == 0 && replaying)
				sliceNow = true;
		}
		s.replaying = replaying;
		s.prevPm = pm;
		const double at = replaying ? pm + (double) (wob - s.wobRef) : pm;
		s.prevRead = at;
		const float live = read(s, natural); // what it would be reading with nothing stuck
		float wet = replaying ? read(s, at) : live;
		if (s.fading) {
			const float old = read(s, s.oldHead);
			const float g = s.fade * s.fade * (3.f - 2.f * s.fade);
			wet = old + (wet - old) * g;
			s.oldHead += moved;
			s.fade += fadeStep;
			if (s.fade >= 1.f)
				s.fading = false;
		}
		s.lastWet = wet;
		if (c.block) {
			// What is under 15 Hz is taken out of the repeats, so that a slice going round leaves no standing
			// voltage; what the reader would have read anyway is left as it is.
			const float apart = wet - live;
			const float r = 1.f - 2.f * PI * 15.f / rate;
			s.hp = r * (s.hp + apart - s.hpIn);
			s.hpIn = apart;
			if (std::fabs(s.hp) < 1e-15f)
				s.hp = 0.f;
			wet = live + s.hp;
		}
		if (filtering)
			wet = s.post.run(wet, fa1, fa2, fa3);
		outs[d] = soft(wet * mix + dry * (1.f - mix));
	}

	out.left = outs[0];
	out.right = outs[1];
	out.slice = sliceNow;
	out.fault = stuck != 0;
	out.crash = crashNow;
	crashNow = false;
	out.supply = 10.f * supply;
	out.pitch = std::log2(std::max(0.01f, ratio));
}

} // namespace woh
