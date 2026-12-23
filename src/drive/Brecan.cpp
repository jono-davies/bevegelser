// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Brecan.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <vector>

namespace brecan {

namespace {

const double PI = 3.14159265358979323846;
typedef std::complex<double> Complex;

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float clamp01(float x) { return clampf(x, 0.f, 1.f); }

// 5 V is "one": the size the circuits are worked out for.
const float UNIT = 5.f;
// At DRIVE's lowest a 5 V signal sits this far under a circuit's limit.
const double HEADROOM = 0.5;
// The gain each circuit has at full DRIVE, in dB. FOLD is counted in folds.
const float GAIN_DB[CIRCUITS] = {30.f, 50.f, 70.f, 0.f};
const float FOLDS = 12.f;
// How uneven each circuit's clipping is on a whole supply.
const double WARM_BIAS = 0.3;
const double FUZZ_BIAS = 0.2;   // with a loud note; it rises as the note dies
const double FUZZ_GATE = 0.004; // FUZZ lets go of anything smaller than this
// How far the lows are held back ahead of the clipping at full DRIVE, in dB,
// and how much of that is put back after.
const float TILT_DB[CIRCUITS] = {9.f, 12.f, 0.f, 0.f};
const float RESTORE[CIRCUITS] = {0.67f, 1.f, 0.f, 0.f};
// The roll-off after: how far above the top of the band it starts, and how sharp.
const float AFTER[CIRCUITS] = {8.f, 12.f, 5.f, 4.f};
const float AFTER_Q[CIRCUITS] = {0.5f, 0.7071f, 0.5f, 0.5f};
// Under this much DRIVE a band is faded between untouched and driven.
const float FADE_IN = 0.04f;

// ---- the curves, each with the area under it, which is what lets them be
// ---- worked out without the fizz of a curve sampled point by point

inline double cubic(double v) { return v >= 1.0 ? 1.0 : (v <= -1.0 ? -1.0 : 1.5 * v - 0.5 * v * v * v); }
inline double cubicArea(double v) {
	double a = std::fabs(v);
	return a >= 1.0 ? a - 0.375 : 0.75 * v * v - 0.125 * v * v * v * v;
}
inline double tanhArea(double v) {
	double a = std::fabs(v);
	return a + std::log1p(std::exp(-2.0 * a)) - 0.6931471805599453;
}
inline double fold(double v) { return (2.0 / PI) * std::sin(0.5 * PI * v); }
inline double foldArea(double v) { return -(4.0 / (PI * PI)) * std::cos(0.5 * PI * v); }
inline double dead(double v, double up, double down) { return v > up ? v - up : (v < -down ? v + down : 0.0); }
inline double deadArea(double v, double up, double down) {
	if (v > up)
		return 0.5 * (v - up) * (v - up);
	if (v < -down)
		return 0.5 * (v + down) * (v + down);
	return 0.0;
}

// The last point a curve was asked for, and the area under it up to there.
struct Last {
	double v = 0.0, area = 0.0;
	bool known = false;
};
// The average height of a curve between the last point and this one.
#define BRECAN_BETWEEN(last, v, AREA, CURVE) \
	double area = AREA; \
	double out; \
	double step = (v) - (last).v; \
	if ((last).known && std::fabs(step) > 1e-6) \
		out = (area - (last).area) / step; \
	else \
		out = CURVE; \
	(last).v = (v); \
	(last).area = area; \
	(last).known = true; \
	return out;

inline double tanhBetween(Last& last, double v) { BRECAN_BETWEEN(last, v, tanhArea(v), std::tanh(last.known ? 0.5 * (v + last.v) : v)) }
inline double cubicBetween(Last& last, double v) { BRECAN_BETWEEN(last, v, cubicArea(v), cubic(last.known ? 0.5 * (v + last.v) : v)) }
inline double foldBetween(Last& last, double v) { BRECAN_BETWEEN(last, v, foldArea(v), fold(last.known ? 0.5 * (v + last.v) : v)) }
inline double deadBetween(Last& last, double v, double up, double down) {
	BRECAN_BETWEEN(last, v, deadArea(v, up, down), dead(last.known ? 0.5 * (v + last.v) : v, up, down))
}

// ---- filters

// A two-pole filter that gives low, band and high at once and can be moved
// while it runs.
struct Svf {
	float g = 0.1f, k = 1.4142f, a1 = 0.f, a2 = 0.f, a3 = 0.f;
	float s1 = 0.f, s2 = 0.f;
	void set(float hz, float sampleRate, float q) {
		g = (float) std::tan(PI * std::min(hz, 0.45f * sampleRate) / sampleRate);
		k = 1.f / q;
		a1 = 1.f / (1.f + g * (g + k));
		a2 = g * a1;
		a3 = g * a2;
	}
	void reset() { s1 = s2 = 0.f; }
	inline void tick(float x, float& low, float& band, float& high) {
		float v3 = x - s2;
		float v1 = a1 * s1 + a2 * v3;
		float v2 = s2 + a2 * s1 + a3 * v3;
		s1 = 2.f * v1 - s1;
		s2 = 2.f * v2 - s2;
		low = v2;
		band = v1;
		high = x - k * v1 - v2;
	}
	inline float low(float x) {
		float l, b, h;
		tick(x, l, b, h);
		return l;
	}
	inline float high(float x) {
		float l, b, h;
		tick(x, l, b, h);
		return h;
	}
	// Every frequency at full size, turned in phase: what a low and a high
	// that have each been through two of these add up to.
	inline float allpass(float x) {
		float l, b, h;
		tick(x, l, b, h);
		return x - 2.f * k * b;
	}
	// What it does to a steady sine of this pitch.
	void at(double hz, double sampleRate, Complex& low, Complex& band, Complex& high) const {
		double w = std::tan(PI * hz / sampleRate) / g;
		Complex den(1.0 - w * w, k * w);
		low = 1.0 / den;
		band = Complex(0.0, w) / den;
		high = -w * w / den;
	}
};

// A split at 48 dB an octave: a low side and a high side that are in step
// with each other at every pitch, so that added together they are level. Each
// side is a four-pole filter twice over, and a four-pole filter is two of the
// two-pole ones, with these two sharpnesses.
const float SHARP[2] = {0.54119610f, 1.30656296f};

struct Split {
	Svf first, low[3], high[3];
	void set(float hz, float sampleRate) {
		first.set(hz, sampleRate, SHARP[0]);
		for (int i = 0; i < 3; i++) {
			low[i].set(hz, sampleRate, SHARP[(i + 1) & 1]);
			high[i].set(hz, sampleRate, SHARP[(i + 1) & 1]);
		}
	}
	void reset() {
		first.reset();
		for (int i = 0; i < 3; i++) {
			low[i].reset();
			high[i].reset();
		}
	}
	inline void run(float x, float& under, float& over) {
		float l, b, h;
		first.tick(x, l, b, h);
		under = low[2].low(low[1].low(low[0].low(l)));
		over = high[2].high(high[1].high(high[0].high(h)));
	}
	// What each side does to a steady sine of this pitch.
	void at(double hz, double sampleRate, Complex& under, Complex& over) const {
		Complex l0, b0, h0, l1, b1, h1;
		first.at(hz, sampleRate, l0, b0, h0);
		low[0].at(hz, sampleRate, l1, b1, h1);
		under = l0 * l1 * l0 * l1;
		over = h0 * h1 * h0 * h1;
	}
};

// What the two sides of a Split add up to: every pitch at full size, turned
// in phase. For keeping something that did not go through the split in step
// with what did.
struct Turn {
	Svf a, b;
	void set(float hz, float sampleRate) {
		a.set(hz, sampleRate, SHARP[0]);
		b.set(hz, sampleRate, SHARP[1]);
	}
	void reset() {
		a.reset();
		b.reset();
	}
	inline float run(float x) { return b.allpass(a.allpass(x)); }
	Complex at(double hz, double sampleRate) const {
		Complex l, b0, h, b1;
		a.at(hz, sampleRate, l, b0, h);
		b.at(hz, sampleRate, l, b1, h);
		return (1.0 - 2.0 * (double) a.k * b0) * (1.0 - 2.0 * (double) b.k * b1);
	}
};

struct OnePole {
	float g = 0.1f, G = 0.f, s = 0.f;
	void set(float hz, float sampleRate) {
		g = (float) std::tan(PI * std::min(hz, 0.45f * sampleRate) / sampleRate);
		G = g / (1.f + g);
	}
	void reset() { s = 0.f; }
	inline float low(float x) {
		float v = (x - s) * G;
		float y = v + s;
		s = y + v;
		return y;
	}
	Complex lowAt(double hz, double sampleRate) const {
		double w = std::tan(PI * hz / sampleRate) / g;
		return 1.0 / Complex(1.0, w);
	}
};

// A straight run from one value to the next, arriving as the block ends.
struct Ramp {
	float v = 0.f, step = 0.f;
	void jump(float to) {
		v = to;
		step = 0.f;
	}
	void to(float target) { step = (target - v) / BLOCK; }
	inline float next() {
		v += step;
		return v;
	}
};

// ---- running the circuits faster than the samples come

// One low-pass, used to fill in the samples between on the way up and to take
// them out again on the way down. Together the two hold the sound back by
// exactly LATENCY samples, whatever the factor.
struct Resampler {
	int factor = 0;
	int taps = 0;
	std::vector<float> h;
	static double bessel(double x) {
		double sum = 1.0, term = 1.0;
		for (int i = 1; i < 40; i++) {
			term *= (x / (2.0 * i)) * (x / (2.0 * i));
			sum += term;
		}
		return sum;
	}
	void design(int by) {
		factor = by;
		taps = LATENCY * by + 1;
		h.assign(taps, 0.f);
		const double beta = 6.2;
		const double cutoff = 0.5 / by; // half the slower rate, as a share of the faster
		double centre = 0.5 * (taps - 1), total = 0.0;
		std::vector<double> d(taps);
		for (int i = 0; i < taps; i++) {
			double t = i - centre;
			double sinc = t == 0.0 ? 2.0 * cutoff : std::sin(2.0 * PI * cutoff * t) / (PI * t);
			double r = t / centre;
			double window = bessel(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / bessel(beta);
			d[i] = sinc * window;
			total += d[i];
		}
		for (int i = 0; i < taps; i++)
			h[i] = (float) (d[i] / total);
	}
};

struct Up {
	float x[32] = {};
	int at = 0;
	void reset() {
		std::memset(x, 0, sizeof x);
		at = 0;
	}
	inline void run(const Resampler& r, float in, float* out) {
		at = (at + 1) & 31;
		x[at] = in;
		const int by = r.factor;
		for (int p = 0; p < by; p++) {
			float sum = 0.f;
			for (int j = 0, i = p; i < r.taps; j++, i += by)
				sum += r.h[i] * x[(at - j) & 31];
			out[p] = sum * by;
		}
	}
};

struct Down {
	float x[256] = {};
	int at = 0;
	void reset() {
		std::memset(x, 0, sizeof x);
		at = 0;
	}
	inline float run(const Resampler& r, const float* in) {
		const int by = r.factor;
		for (int p = 0; p < by; p++) {
			at = (at + 1) & 255;
			x[at] = in[p];
		}
		// centred on the first of the samples just put in, so that up and down
		// together are a whole number of samples late
		int newest = at - (by - 1);
		float sum = 0.f;
		for (int i = 0; i < r.taps; i++)
			sum += r.h[i] * x[(newest - i) & 255];
		return sum;
	}
};

// Holds a signal back by LATENCY samples.
struct Hold {
	float x[32] = {};
	inline float run(float in, int at) {
		float out = x[(at - LATENCY) & 31];
		x[at & 31] = in;
		return out;
	}
	void reset() { std::memset(x, 0, sizeof x); }
};

// The table behind compensation().
struct Loudness {
	static const int POINTS = 33;
	float gain[CIRCUITS][POINTS];
	Loudness() {
		const int N = 1024;
		for (int c = 0; c < CIRCUITS; c++) {
			for (int p = 0; p < POINTS; p++) {
				double g = circuitGain(c, (float) p / (POINTS - 1));
				std::vector<double> y(N);
				double mean = 0.0;
				if (c == FUZZ) {
					double g1 = std::sqrt(g), g2 = std::sqrt(g);
					double first = std::tanh(FUZZ_BIAS), inner = 0.0;
					for (int i = 0; i < N; i++) {
						double x = dead(std::sin(2.0 * PI * i / N), FUZZ_GATE, FUZZ_GATE);
						y[i] = std::tanh(HEADROOM * g1 * x + FUZZ_BIAS) - first;
						inner += y[i] / N;
					}
					for (int i = 0; i < N; i++)
						y[i] = cubic(g2 * (y[i] - inner));
				}
				else {
					for (int i = 0; i < N; i++)
						y[i] = shape(c, (float) (HEADROOM * g * std::sin(2.0 * PI * i / N)));
				}
				for (int i = 0; i < N; i++)
					mean += y[i] / N;
				double power = 0.0;
				for (int i = 0; i < N; i++)
					power += (y[i] - mean) * (y[i] - mean) / N;
				gain[c][p] = (float) (std::sqrt(0.5) / std::max(1e-3, std::sqrt(power)));
			}
		}
	}
};

} // namespace

// ---------------------------------------------------------------- the laws

float inputGain(float knob) { return std::pow(10.f, (-12.f + 48.f * clamp01(knob)) / 20.f); }
float levelGain(float knob) { return knob <= 0.f ? 0.f : std::pow(std::min(knob, 1.f) / 0.75f, 2.4094208f); }
float splitLowHz(float knob) { return 40.f * std::pow(20.f, clamp01(knob)); }
float splitHighHz(float knob) { return 800.f * std::pow(12.5f, clamp01(knob)); }

float circuitGain(int circuit, float drive) {
	drive = clamp01(drive);
	if (circuit == FOLD)
		return 1.f + (FOLDS - 1.f) * drive * drive;
	return std::pow(10.f, drive * GAIN_DB[circuit < 0 || circuit >= CIRCUITS ? WARM : circuit] / 20.f);
}

float shape(int circuit, float v) {
	switch (circuit) {
		case HARD: return (float) cubic(v);
		case FUZZ: return (float) cubic(std::tanh(v + FUZZ_BIAS) - std::tanh(FUZZ_BIAS));
		case FOLD: return (float) fold(v);
		default: return (float) (std::tanh(v + WARM_BIAS) - std::tanh(WARM_BIAS));
	}
}

float compensation(int circuit, float drive) {
	static const Loudness table;
	if (circuit < 0 || circuit >= CIRCUITS)
		circuit = WARM;
	float at = clamp01(drive) * (Loudness::POINTS - 1);
	int i = std::min((int) at, Loudness::POINTS - 2);
	float f = at - i;
	return table.gain[circuit][i] * (1.f - f) + table.gain[circuit][i + 1] * f;
}

float tuneHz(float tune, float voct) { return 261.6256f * std::pow(2.f, 3.f * clampf(tune, -1.f, 1.f) + clampf(voct, -10.f, 10.f)); }
float feedbackGain(float knob) { return 1.2f * clamp01(knob); }
float dampQ(float knob) { return 0.5f * std::pow(16.f, clamp01(knob)); }
float followerSeconds(float speed) { return 0.01f * std::pow(200.f, clamp01(speed)); }
float starvedSupply(float starve) { return 1.f - 0.75f * clamp01(starve); }
float starvedGate(float starve) { return 0.2f * clamp01(starve) * clamp01(starve); }

// ---------------------------------------------------------------- the engine

struct Engine::Impl {
	float sampleRate = 48000.f;
	Resampler resampler;
	int count = 0;  // samples into the block
	int clock = 0;  // samples since the start, for the holds
	uint32_t noise = 22222u;

	// One band in one channel.
	struct Driven {
		Hold clean;
		OnePole tilt, restore, still, between;
		Svf after;
		Up up;
		Down down;
		Last gate, first, second;
		float level = 0.f; // of what reaches it, for FUZZ's bias
		void reset() {
			tilt.reset();
			restore.reset();
			still.reset();
			between.reset();
			after.reset();
			up.reset();
			down.reset();
			gate = first = second = Last();
			level = 0.f;
		}
	};
	struct Channel {
		Split split1, split2;
		Turn lowTurn, dryTurn1, dryTurn2;
		Hold dry;
		Driven band[BANDS];
		std::vector<float> line; // the loop's delay
		Svf held;                // the loop held to its pitch
		float back = 0.f;        // what comes back into the next sample
	};
	Channel channel[2];
	int lineAt = 0;

	// What a band is set to for this block.
	struct Band {
		int circuit = WARM;
		bool live = false;       // it has any drive
		float drive = 0.f;
		Ramp gain, makeup, fade, level;
		float tiltLow = 1.f, tiltNorm = 1.f, restoreLow = 1.f, restoreNorm = 1.f;
		float heat = 0.f;
	};
	Band band[BANDS];
	Ramp inGain, outGain, mix, supplyRamp, backGain, delay;
	float gateUp = 0.f, gateDown = 0.f, lean = 0.f; // what STARVE does to the circuits
	float follower = 0.f, followerUp = 0.f, followerDown = 0.f;
	float load = 0.f, loadUp = 0.f, loadDown = 0.f;
	float levelUp = 0.f, levelDown = 0.f;
	float peak = 0.f, peakFall = 0.f;
	float pitch = 130.8128f;
	bool loop = false;
	bool stereo = false;
	float supplyNow = 1.f;

	// Listening to the loop. What the circuits do to the phase of a note can
	// be worked out only roughly, since it depends on how hard they are
	// clipping and on what else is going round. So the note the loop is
	// meant to sound is picked out of what goes into the bands and what comes
	// out of them, over a few whole cycles, and the difference between the
	// two is how far the working out was wrong.
	struct Probe {
		double c = 1.0, s = 0.0, turnC = 1.0, turnS = 0.0; // a sine and cosine at the pitch
		double wc = 1.0, ws = 0.0, stepC = 1.0, stepS = 0.0; // once round over the whole stretch, to fade its ends
		int n = 0, length = 0;
		double hz = 0.0;
		double sum[4][2];
	};
	Probe probe;
	double solving = 0.0;   // the pitch the delay is being worked out for
	double predicted = 0.0; // the phase worked out for it
	double trim = 0.0;      // and how far out that was found to be
	double trimHz = 0.0;
	bool fresh = true;

	static double wrap(double phase) { return phase - 2.0 * PI * std::floor(phase / (2.0 * PI) + 0.5); }

	inline void listen(float sent, float sum, float pre, float back) {
		Probe& p = probe;
		if (p.length == 0 || std::fabs(solving - p.hz) > 0.003 * p.hz) {
			// a stretch of whole cycles, three at the least
			p.hz = solving;
			double cycle = sampleRate / p.hz;
			double cycles = std::max(3.0, std::ceil(512.0 / cycle));
			p.length = (int) (cycles * cycle + 0.5);
			double w = 2.0 * PI * cycles / p.length; // a whole number of cycles in the stretch exactly
			p.turnC = std::cos(w);
			p.turnS = std::sin(w);
			p.stepC = std::cos(2.0 * PI / p.length);
			p.stepS = std::sin(2.0 * PI / p.length);
			p.c = p.wc = 1.0;
			p.s = p.ws = 0.0;
			p.n = 0;
			std::memset(p.sum, 0, sizeof p.sum);
		}
		const double window = 0.5 - 0.5 * p.wc;
		const double re = window * p.c, im = -window * p.s;
		const float heard[4] = {sent, sum, pre, back};
		for (int i = 0; i < 4; i++) {
			p.sum[i][0] += heard[i] * re;
			p.sum[i][1] += heard[i] * im;
		}
		double c = p.c * p.turnC - p.s * p.turnS;
		p.s = p.c * p.turnS + p.s * p.turnC;
		p.c = c;
		c = p.wc * p.stepC - p.ws * p.stepS;
		p.ws = p.wc * p.stepS + p.ws * p.stepC;
		p.wc = c;
		if (++p.n < p.length)
			return;

		const Complex in(p.sum[0][0], p.sum[0][1]), out(p.sum[1][0], p.sum[1][1]);
		const Complex before(p.sum[2][0], p.sum[2][1]), after(p.sum[3][0], p.sum[3][1]);
		const double scale = 4.0 / p.length; // to volts
		if (std::abs(in) * scale > 0.05 && std::abs(out) * scale > 0.01) {
			double w = 2.0 * PI * p.hz / sampleRate;
			double found = std::arg(out * std::conj(in)) + w * LATENCY;
			if (std::abs(before) * scale > 0.05 && std::abs(after) * scale > 0.01)
				found += std::arg(after * std::conj(before)); // the limiter on the way back
			double out_by = wrap(found - predicted);
			if (fresh)
				trim = out_by;
			else
				trim += 0.5 * wrap(out_by - trim);
			trimHz = p.hz;
			fresh = false;
		}
		p.length = 0;
	}

	Impl() {
		for (int ch = 0; ch < 2; ch++)
			channel[ch].line.assign(16384, 0.f);
		resampler.design(4);
		setRate(48000.f);
		reset();
	}

	void setRate(float rate) {
		sampleRate = clampf(rate, 8000.f, 768000.f);
		followerUp = 1.f - std::exp(-1.f / (0.002f * sampleRate));
		loadUp = 1.f - std::exp(-1.f / (0.015f * sampleRate));
		loadDown = 1.f - std::exp(-1.f / (0.35f * sampleRate));
		levelUp = 1.f - std::exp(-1.f / (0.005f * sampleRate));
		levelDown = 1.f - std::exp(-1.f / (0.1f * sampleRate));
		peakFall = std::exp(-1.f / (0.1f * sampleRate));
	}

	void reset() {
		for (int ch = 0; ch < 2; ch++) {
			Channel& c = channel[ch];
			c.split1.reset();
			c.split2.reset();
			c.lowTurn.reset();
			c.dryTurn1.reset();
			c.dryTurn2.reset();
			c.held.reset();
			c.dry.reset();
			for (int b = 0; b < BANDS; b++) {
				c.band[b].reset();
				c.band[b].clean.reset();
			}
			std::fill(c.line.begin(), c.line.end(), 0.f);
			c.back = 0.f;
		}
		for (int b = 0; b < BANDS; b++) {
			band[b] = Band();
			band[b].gain.jump(1.f);
			band[b].makeup.jump(1.f);
			band[b].level.jump(1.f);
		}
		inGain.jump(1.f);
		outGain.jump(1.f);
		mix.jump(1.f);
		supplyRamp.jump(1.f);
		backGain.jump(0.f);
		delay.jump(100.f);
		follower = load = peak = 0.f;
		supplyNow = 1.f;
		count = clock = lineAt = 0;
		loop = false;
		first = true;
		probe = Probe();
		solving = predicted = trim = trimHz = 0.0;
		fresh = true;
	}
	bool first = true;

	// The frequencies a band covers.
	static void reach(int b, float low, float high, float& from, float& to) {
		from = b == 0 ? 20.f : (b == 1 ? low : high);
		to = b == 0 ? low : (b == 1 ? high : 20000.f);
	}

	// What the three bands, their circuits and everything round them do to the
	// phase of a steady sine at this pitch going round the loop.
	double turn(double hz, const Controls& c, bool anySolo, float supply) const {
		const Channel& ch = channel[0];
		Complex under1, over1, under2, over2;
		ch.split1.at(hz, sampleRate, under1, over1);
		ch.split2.at(hz, sampleRate, under2, over2);
		Complex through[BANDS] = {under1 * ch.lowTurn.at(hz, sampleRate), over1 * under2, over1 * over2};
		double w = 2.0 * PI * hz / sampleRate;
		Complex sum(0.0, 0.0);
		for (int b = 0; b < BANDS; b++) {
			const Band& set = band[b];
			double level = levelGain(c.band[b].level) * (anySolo && !c.band[b].solo ? 0.0 : 1.0);
			if (level <= 0.0)
				continue;
			float fade = clamp01(set.drive / FADE_IN);
			fade = fade * fade * (3.f - 2.f * fade);
			Complex path = through[b] * (double) (1.f - fade);
			if (set.live) {
				const Driven& d = ch.band[b];
				Complex before = (double) set.tiltNorm * (1.0 + (double) (set.tiltLow - 1.f) * d.tilt.lowAt(hz, sampleRate));
				Complex after = (double) set.restoreNorm * (1.0 + (double) (set.restoreLow - 1.f) * d.restore.lowAt(hz, sampleRate));
				Complex al, ab, ah;
				d.after.at(hz, sampleRate, al, ab, ah);
				after *= al * (1.0 - d.still.lowAt(hz, sampleRate));
				bool gated = set.circuit == FUZZ || gateUp > 0.f;
				double halves = (set.circuit == FUZZ ? 2.0 : 1.0) + (gated ? 1.0 : 0.0);
				if (set.circuit == FUZZ)
					after *= 1.0 - d.between.lowAt(hz, (double) sampleRate * resampler.factor);
				after *= std::polar(1.0, -w * 0.5 * halves / resampler.factor);
				// how much of it gets through: all its gain while small, no more than the supply allows once it clips
				double in = 0.6 * std::abs(through[b] * before);
				double gain = HEADROOM * circuitGain(set.circuit, set.drive);
				if (set.circuit != FOLD)
					gain = std::min(gain, 1.2 * supply / std::max(in, 1e-6));
				gain *= compensation(set.circuit, set.drive);
				path += through[b] * before * after * (gain * fade);
			}
			sum += path * level;
		}
		return std::abs(sum) < 1e-9 ? 0.0 : std::arg(sum);
	}

	void settle(const Controls& c) {
		// the oversampling
		int by = c.oversample == 2 || c.oversample == 8 ? c.oversample : 4;
		if (by != resampler.factor) {
			resampler.design(by);
			for (int ch = 0; ch < 2; ch++)
				for (int b = 0; b < BANDS; b++)
					channel[ch].band[b].reset();
		}
		stereo = c.stereo;

		bool anySolo = false;
		for (int b = 0; b < BANDS; b++)
			anySolo = anySolo || c.band[b].solo;

		inGain.to(inputGain(c.input));
		outGain.to(levelGain(c.output));
		mix.to(anySolo ? 1.f : clamp01(c.mix));

		// the split
		float low = splitLowHz(c.splitLow), high = splitHighHz(c.splitHigh);
		for (int ch = 0; ch < 2; ch++) {
			Channel& k = channel[ch];
			k.split1.set(low, sampleRate);
			k.dryTurn1.set(low, sampleRate);
			k.split2.set(high, sampleRate);
			k.lowTurn.set(high, sampleRate);
			k.dryTurn2.set(high, sampleRate);
		}

		// the follower
		followerDown = 1.f - std::exp(-1.f / (followerSeconds(c.speed) * sampleRate));
		float moved = clampf(c.env, -1.f, 1.f) * std::min(1.f, follower / UNIT);

		// the supply: STARVE lowers it, and SAG lets the load pull it down further
		float starve = clamp01(c.starve);
		float supply = starvedSupply(starve) - 0.6f * clamp01(c.sag) * load / (load + 0.5f);
		supply = std::max(0.06f, supply);
		supplyRamp.to(supply);
		gateUp = starvedGate(starve);
		gateDown = 0.6f * gateUp;
		lean = 0.5f * starve;

		// the bands
		for (int b = 0; b < BANDS; b++) {
			Band& set = band[b];
			const BandControls& k = c.band[b];
			int circuit = k.circuit < 0 || k.circuit >= CIRCUITS ? WARM : k.circuit;
			float drive = clamp01(k.drive + c.drive + moved);
			bool live = drive > 0.f;
			if (circuit != set.circuit || (live && !set.live)) {
				for (int ch = 0; ch < 2; ch++)
					channel[ch].band[b].reset();
			}
			set.circuit = circuit;
			set.live = live;
			set.drive = drive;
			float fade = clamp01(drive / FADE_IN);
			set.fade.to(fade * fade * (3.f - 2.f * fade));
			set.gain.to(circuitGain(circuit, drive));
			set.makeup.to(compensation(circuit, drive));
			set.level.to(levelGain(k.level) * (anySolo && !k.solo ? 0.f : 1.f));
			if (live) {
				float from, to;
				reach(b, low, high, from, to);
				float centre = std::sqrt(from * to);
				// lows held back ahead of the clipping, with the middle of the band left where it was
				float cut = std::pow(10.f, -TILT_DB[circuit] * drive / 20.f);
				set.tiltLow = cut;
				set.tiltNorm = 1.f / std::sqrt(0.5f * (1.f + cut * cut));
				// and put back after, in whole or in part
				float back = std::pow(cut, RESTORE[circuit]);
				set.restoreLow = 1.f / back;
				set.restoreNorm = std::sqrt(0.5f * (1.f + back * back));
				float reachUp = circuit == FOLD ? AFTER[FOLD] * std::pow(10.f, drive) : AFTER[circuit];
				float corner = std::min(std::min(18000.f, 0.42f * sampleRate), reachUp * to);
				for (int ch = 0; ch < 2; ch++) {
					Driven& d = channel[ch].band[b];
					d.tilt.set(centre, sampleRate);
					d.restore.set(back * centre, sampleRate);
					d.after.set(corner, sampleRate, AFTER_Q[circuit]);
					d.still.set(5.f, sampleRate);
					d.between.set(20.f, sampleRate * resampler.factor);
				}
			}
		}

		// the loop
		float gain = feedbackGain(c.feedback);
		loop = gain > 0.f;
		backGain.to(c.inverted ? -gain : gain);
		if (loop) {
			float lowest = std::max(16.f, sampleRate / 15000.f), highest = std::min(4186.f, sampleRate / 12.f);
			pitch = clampf(tuneHz(c.tune, c.voct), lowest, highest);
			double hz = c.inverted ? 0.5 * pitch : pitch; // turned over, it is the octave below that goes round
			for (int ch = 0; ch < 2; ch++)
				channel[ch].held.set((float) hz, sampleRate, dampQ(c.damp));
			// One cycle round the whole loop: the delay is what is left of it
			// after everything else in the loop has taken its share.
			double w = 2.0 * PI * hz / sampleRate;
			solving = hz;
			predicted = turn(hz, c, anySolo, supply);
			if (trimHz <= 0.0 || std::fabs(std::log2(hz / trimHz)) > 1.0 / 12.0) {
				// another note: what was found for the last one says nothing about this
				trim = 0.0;
				trimHz = hz;
				fresh = true;
			}
			double phase = predicted + trim + (c.inverted ? PI : 0.0);
			double need = phase / w - (LATENCY + 1);
			double cycle = 2.0 * PI / w;
			while (need < 3.0)
				need += cycle;
			while (need - cycle >= 3.0)
				need -= cycle;
			float to = (float) std::min(need, 16000.0);
			if (first || std::fabs(to - delay.v) > 0.5 * cycle)
				delay.jump(to); // a whole cycle's difference is the same sound, so it need not slide
			else
				delay.to(to);
		}
		else {
			delay.step = 0.f;
			probe.length = 0;
			trim = trimHz = 0.0;
			fresh = true;
		}
		first = false;
	}

	// One sample of a band through its circuit, in units of 5 V.
	inline float drive(Driven& d, const Band& set, float x, float gain, float supply, float& most) {
		x = set.tiltNorm * (x + (set.tiltLow - 1.f) * d.tilt.low(x));
		float size = std::fabs(x);
		d.level += (size > d.level ? levelUp : levelDown) * (size - d.level);

		const int by = resampler.factor;
		float fast[8];
		d.up.run(resampler, x, fast);
		const double s = supply, g = HEADROOM * gain / s;
		const bool gated = set.circuit == FUZZ || gateUp > 0.f;
		const double up = gateUp + (set.circuit == FUZZ ? FUZZ_GATE : 0.0), down = gateDown + (set.circuit == FUZZ ? FUZZ_GATE : 0.0);
		switch (set.circuit) {
			case HARD: {
				const double bias = 1.2 * lean, rest = cubic(bias);
				for (int i = 0; i < by; i++) {
					double v = gated ? deadBetween(d.gate, fast[i], up, down) : fast[i];
					v = g * v + bias;
					most = std::max(most, (float) std::fabs(v));
					fast[i] = (float) (s * (cubicBetween(d.first, v) - rest));
				}
				break;
			}
			case FUZZ: {
				// two stages; the first leans further over as the note dies
				const double g1 = HEADROOM * std::sqrt(gain) / s, g2 = std::sqrt(gain);
				const double bias1 = FUZZ_BIAS + 0.35 * (1.0 - std::min(1.f, d.level)) + lean, rest1 = std::tanh(bias1);
				const double bias2 = 0.6 * lean, rest2 = cubic(bias2);
				for (int i = 0; i < by; i++) {
					double v = deadBetween(d.gate, fast[i], up, down);
					v = g1 * v + bias1;
					most = std::max(most, (float) std::fabs(v));
					float one = (float) (tanhBetween(d.first, v) - rest1);
					one -= d.between.low(one);
					fast[i] = (float) (s * (cubicBetween(d.second, g2 * one + bias2) - rest2));
				}
				break;
			}
			case FOLD: {
				for (int i = 0; i < by; i++) {
					double v = gated ? deadBetween(d.gate, fast[i], up, down) : fast[i];
					v = g * v;
					most = std::max(most, (float) std::fabs(v));
					fast[i] = (float) (s * foldBetween(d.first, v));
				}
				break;
			}
			default: {
				const double bias = WARM_BIAS + lean, rest = std::tanh(bias);
				for (int i = 0; i < by; i++) {
					double v = gated ? deadBetween(d.gate, fast[i], up, down) : fast[i];
					v = g * v + bias;
					most = std::max(most, (float) std::fabs(v));
					fast[i] = (float) (s * (tanhBetween(d.first, v) - rest));
				}
				break;
			}
		}
		float y = d.down.run(resampler, fast);
		y = set.restoreNorm * (y + (set.restoreLow - 1.f) * d.restore.low(y));
		y = d.after.low(y);
		y -= d.still.low(y);
		return y;
	}

	void process(const Controls& c, Frame& frame) {
		if (count == 0)
			settle(c);
		count = (count + 1) % BLOCK;
		clock = (clock + 1) & 0xffff;

		const int channels = stereo ? 2 : 1;
		const float in = inGain.next(), out = outGain.next(), wet = mix.next(), supply = supplyRamp.next();
		const float back = backGain.next(), length = delay.next();
		supplyNow = supply;
		float gains[BANDS], makeups[BANDS], fades[BANDS], levels[BANDS], most[BANDS] = {0.f, 0.f, 0.f};
		for (int b = 0; b < BANDS; b++) {
			gains[b] = band[b].gain.next();
			makeups[b] = band[b].makeup.next();
			fades[b] = band[b].fade.next();
			levels[b] = band[b].level.next();
		}

		// what came in, and what the follower hears
		float x[2];
		float heard = 0.f;
		for (int ch = 0; ch < channels; ch++) {
			float v = frame.in[ch];
			if (!std::isfinite(v))
				v = 0.f;
			x[ch] = clampf(v, -100.f, 100.f) * in;
			heard = std::max(heard, std::fabs(x[ch]));
		}
		peak = std::max(heard, peak * peakFall);
		if (c.sidechained) {
			float v = frame.sidechain;
			heard = std::isfinite(v) ? std::min(100.f, std::fabs(v)) : 0.f;
		}
		follower += (heard > follower ? followerUp : followerDown) * (heard - follower);
		frame.env = 10.f * std::min(1.f, follower / UNIT);

		float pulled = 0.f; // how hard the circuits are working, for SAG
		int working = 0;
		lineAt = (lineAt + 1) & 16383;
		for (int ch = 0; ch < channels; ch++) {
			Channel& k = channel[ch];
			float dry = k.dry.run(k.dryTurn2.run(k.dryTurn1.run(x[ch])), clock);
			float sent = x[ch] + k.back;
			if (loop) {
				noise = noise * 1664525u + 1013904223u; // a breath of hiss, for the loop to start from
				sent += 1e-4f * ((float) (noise >> 8) / 8388608.f - 1.f);
			}

			// the split: low, and the rest; then the rest into middle and high
			float parts[BANDS], under, rest;
			k.split1.run(sent, under, rest);
			parts[0] = k.lowTurn.run(under);
			k.split2.run(rest, parts[1], parts[2]);

			float sum = 0.f;
			for (int b = 0; b < BANDS; b++) {
				Driven& d = k.band[b];
				float y = d.clean.run(parts[b], clock);
				if (band[b].live || fades[b] > 0.f) {
					float driven = drive(d, band[b], parts[b] / UNIT, gains[b], supply, most[b]);
					pulled += std::fabs(driven);
					working++;
					y += fades[b] * (UNIT * driven * makeups[b] - y);
				}
				sum += y * levels[b];
			}
			if (!std::isfinite(sum)) {
				reset();
				frame.out[0] = frame.out[1] = 0.f;
				return;
			}

			// round the loop: a delay, held to the pitch, and never more than 5 V
			k.line[lineAt] = sum;
			if (loop || back != 0.f) {
				int whole = (int) length;
				float f = length - whole;
				float a = k.line[(lineAt - whole + 1) & 16383], b0 = k.line[(lineAt - whole) & 16383];
				float b1 = k.line[(lineAt - whole - 1) & 16383], b2 = k.line[(lineAt - whole - 2) & 16383];
				float read = -f * (f - 1.f) * (f - 2.f) / 6.f * a + (f + 1.f) * (f - 1.f) * (f - 2.f) / 2.f * b0
					- (f + 1.f) * f * (f - 2.f) / 2.f * b1 + (f + 1.f) * f * (f - 1.f) / 6.f * b2;
				float lo, mid, hi;
				k.held.tick(read, lo, mid, hi);
				float pre = back * k.held.k * mid;
				k.back = UNIT * std::tanh(pre / UNIT);
				if (ch == 0 && loop)
					listen(sent, sum, pre, k.back);
			}
			else {
				k.back = 0.f;
			}

			float y = (dry + wet * (sum - dry)) * out;
			frame.out[ch] = clampf(y, -CEILING, CEILING);
		}
		if (channels == 1)
			frame.out[1] = frame.out[0];

		float pull = working ? pulled / working : 0.f;
		load += (pull > load ? loadUp : loadDown) * (pull - load);
		for (int b = 0; b < BANDS; b++) {
			float now = clamp01((most[b] - 0.3f) / 2.7f);
			band[b].heat = std::max(now, band[b].heat * peakFall);
		}
	}
};

Engine::Engine() : impl(new Impl) {}
Engine::~Engine() {}
void Engine::setSampleRate(float sampleRate) { impl->setRate(sampleRate); }
void Engine::seed(uint32_t seed) { impl->noise = seed * 2654435761u + 1u; }
void Engine::reset() { impl->reset(); }
void Engine::process(const Controls& c, Frame& frame) { impl->process(c, frame); }
float Engine::supply() const { return impl->supplyNow; }
float Engine::heat(int band) const { return band >= 0 && band < BANDS ? impl->band[band].heat : 0.f; }
float Engine::inputPeak() const { return impl->peak; }
float Engine::loopHz() const { return impl->pitch; }
float Engine::loopDelay() const { return impl->delay.v; }
bool Engine::looping() const { return impl->loop; }

} // namespace brecan
