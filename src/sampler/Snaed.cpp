// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Snaed.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace snaed {

namespace {

const double PI = 3.14159265358979323846;
const double C4 = 261.6256;

const float FADE_IN = 0.0005f;      // seconds: a start that is not the start of the file
const float FADE = 0.002f;          // a stop, a retrigger, the join of a loop
const float GRAIN_FADE = 0.02f;     // grains still sounding when the playing stops
const float BRIGHT_HZ = 60000.f;    // a fresh part's top; as good as open
const float DULL_HZ = 1500.f;       // a worn-out part's top
const float FLUTTER = 0.015f;       // how far a worn-out part's speed strays
const float ROUGH = 0.25f;          // how much of a worn-out part's level is noise
const float HISS = 0.003f;          // the hiss of a worn-out part, a full-scale sample being 1
const float CRACKLES = 40.f;        // crackles a second from a worn-out part
const float CRUMBLE_FROM = 0.6f;    // the wear at which the first gaps open
const float CELL = 0.008f;          // seconds of sample that crumble together
const double MAX_STRETCH = 8.0;     // the fastest reading that is kept clean
const float QUALITY_FADE = 0.05f;   // the top of QUALITY, over which the machine fades in
const float FILTER_OFF = 0.03f;     // either side of FILTER's middle, where there is none
const float FILTER_FADE = 0.05f;    // and the way over which it fades in after that

// ------------------------------------------------------------ chance

inline uint32_t mix(uint32_t x) {
	x ^= x >> 16;
	x *= 0x7feb352dU;
	x ^= x >> 15;
	x *= 0x846ca68bU;
	x ^= x >> 16;
	return x;
}
inline float unit(uint32_t h) { return (float) (h >> 8) * (1.f / 16777216.f); } // 0 up to 1

struct Random {
	uint32_t state = 0x1234abcdU;
	uint32_t next() {
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return state;
	}
	float bipolar() { return (float) (int32_t) next() * (1.f / 2147483648.f); }
	float unipolar() { return unit(next()); }
};

// ------------------------------------------------------------ reading between the frames

// A windowed sinc, looked up from a table: `lobes` crossings of nothing on
// either side of its middle.
struct Kernel {
	enum { FINE = 256 };
	int lobes;
	std::vector<float> value, slope;

	static double bessel(double x) {
		double sum = 1.0, term = 1.0;
		for (int k = 1; k < 40; k++) {
			term *= (x / (2.0 * k)) * (x / (2.0 * k));
			sum += term;
		}
		return sum;
	}
	Kernel(int lobes, double beta) : lobes(lobes) {
		const int n = lobes * FINE;
		value.assign(n + 2, 0.f);
		slope.assign(n + 2, 0.f);
		for (int i = 0; i < n; i++) {
			double x = (double) i / FINE, across = x / lobes;
			double sinc = i == 0 ? 1.0 : std::sin(PI * x) / (PI * x);
			value[i] = (float) (sinc * bessel(beta * std::sqrt(std::max(0.0, 1.0 - across * across))) / bessel(beta));
		}
		for (int i = 0; i <= n; i++)
			slope[i] = value[i + 1] - value[i];
	}
};

const Kernel& fine() {
	static const Kernel k(8, 8.0);
	return k;
}
const Kernel& quick() {
	static const Kernel k(6, 7.0);
	return k;
}

// The sample at a place between its frames, as it should sound read `speed`
// times as fast as it was recorded: read faster, the top that would fold over
// is taken off. Outside the sample there is nothing.
inline void readAt(const float* left, const float* right, long frames, const Kernel& k, double pos, double speed, float& l, float& r) {
	const double whole = std::floor(pos);
	double stretch = std::fabs(speed);
	stretch = stretch < 1.0 ? 1.0 : (stretch > MAX_STRETCH ? MAX_STRETCH : stretch);
	if (stretch == 1.0 && whole == pos) {
		long n = (long) whole;
		if (n >= 0 && n < frames) {
			l = left[n];
			r = right[n];
		}
		else {
			l = r = 0.f;
		}
		return;
	}
	const double reach = k.lobes * stretch;
	long first = (long) std::ceil(pos - reach), last = (long) std::floor(pos + reach);
	if (first < 0)
		first = 0;
	if (last > frames - 1)
		last = frames - 1;
	const float scale = (float) (Kernel::FINE / stretch);
	float d = (float) ((double) first - pos);
	float sumL = 0.f, sumR = 0.f;
	const float* value = k.value.data();
	const float* slope = k.slope.data();
	const int top = k.lobes * Kernel::FINE;
	for (long n = first; n <= last; n++, d += 1.f) {
		float at = std::fabs(d) * scale;
		int i = (int) at;
		if (i > top)
			continue;
		float c = value[i] + slope[i] * (at - (float) i);
		sumL += c * left[n];
		sumR += c * right[n];
	}
	const float gain = (float) (1.0 / stretch);
	l = sumL * gain;
	r = sumR * gain;
}

inline float smooth(float g) { return g * g * (3.f - 2.f * g); }

// The sample as an old machine keeps it: so many of its frames taken as one
// (`hold` of them, not always a whole number), each such cell held until the
// next, and in so many levels. Cell c is the frames within half a cell of
// c * hold, so with hold at 1 a cell is a frame. The last two cells looked at
// are remembered.
struct Old {
	long cell[2] = {0, 0};
	bool known[2] = {false, false};
	float l[2] = {0.f, 0.f}, r[2] = {0.f, 0.f};
};

inline int heldCell(const float* left, const float* right, long frames, Old& o, long cell, double hold, float levels) {
	const int i = (int) (cell & 1);
	if (o.known[i] && o.cell[i] == cell)
		return i;
	long first = (long) std::ceil(((double) cell - 0.5) * hold), last = (long) std::ceil(((double) cell + 0.5) * hold) - 1;
	if (last < first)
		last = first;
	const float share = 1.f / (float) (last - first + 1);
	if (first < 0)
		first = 0;
	if (last > frames - 1)
		last = frames - 1;
	float sumL = 0.f, sumR = 0.f;
	for (long n = first; n <= last; n++) {
		sumL += left[n];
		sumR += right[n];
	}
	o.l[i] = std::floor(sumL * share * levels + 0.5f) / levels;
	o.r[i] = std::floor(sumR * share * levels + 0.5f) / levels;
	o.cell[i] = cell;
	o.known[i] = true;
	return i;
}

// What the machine gives over one sample of output, which is `step` frames of
// the sample with `pos` at its middle: where a cell ends part way through,
// some of each.
inline void readOld(const float* left, const float* right, long frames, Old& o, double pos, double step, double hold, float levels, float& l, float& r) {
	const double half = 0.5 * std::fabs(step);
	const double low = (pos - half) / hold + 0.5, high = (pos + half) / hold + 0.5;
	const long first = (long) std::floor(low), last = (long) std::floor(high);
	const int a = heldCell(left, right, frames, o, first, hold, levels);
	l = o.l[a];
	r = o.r[a];
	if (last != first) {
		const float later = (float) ((high - (double) last) / (high - low));
		if (later > 0.f) {
			const int b = heldCell(left, right, frames, o, last, hold, levels);
			l += (o.l[b] - l) * later;
			r += (o.r[b] - r) * later;
		}
	}
}

// What wear does to one voice's reading of the sample.
struct Worn {
	float w = 0.f;        // the wear where it is reading
	float a = 1.f;        // the dulling filter's coefficient
	float lp[2][2] = {{0.f, 0.f}, {0.f, 0.f}};
	bool primed = false;
	float hole = 1.f, holeTo = 1.f;
	float speed = 1.f;    // 1, or a little off it
};

struct Voice {
	bool alive = false;
	double pos = 0.0, from = 0.0, to = 0.0;
	float gain = 1.f, gainStep = 0.f; // the fade in
	bool releasing = false;
	float release = 1.f, releaseStep = 0.f;
	Worn worn;
	Old old;
};

struct Grain {
	bool alive = false;
	double pos = 0.0, inc = 0.0;
	float phase = 0.f, phaseInc = 0.f;
	float invRise = 2.f, invFall = 2.f, peak = 0.5f, hard = 1.f;
	float gainL = 1.f, gainR = 1.f;
	bool releasing = false;
	float release = 1.f;
	Worn worn;
	Old old;
};

inline float edgeHardness(float edge) {
	float soft = 1.f - 0.995f * std::max(0.f, std::min(1.f, edge));
	return 1.f / (soft * soft);
}
inline float peakOf(float shape) { return 0.02f + 0.96f * std::max(0.f, std::min(1.f, shape)); }

} // namespace

// ---------------------------------------------------------------- the laws

float lengthSeconds(float knob, float total) {
	if (!(total > 0.01f))
		return std::max(0.f, total);
	knob = std::max(0.f, std::min(1.f, knob));
	if (knob >= 1.f)
		return total;
	return 0.01f * std::pow(total / 0.01f, knob);
}

float lengthKnob(float seconds, float total) {
	if (!(total > 0.01f))
		return 1.f;
	seconds = std::max(0.01f, std::min(total, seconds));
	return std::log(seconds / 0.01f) / std::log(total / 0.01f);
}

float pitchRatio(float pitch, float voct) {
	float octaves = 2.f * std::max(-1.f, std::min(1.f, pitch)) + voct;
	octaves = std::max(-6.f, std::min(6.f, octaves));
	return std::pow(2.f, octaves);
}

float sizeSeconds(float knob) { return 0.005f * std::pow(400.f, std::max(0.f, std::min(1.f, knob))); }

float freeHz(float knob) { return 0.5f * std::pow(400.f, std::max(0.f, std::min(1.f, knob))); }

void clockSteps(float knob, int& beats, int& grains) {
	static const int BEATS[11] = {8, 4, 2, 1, 1, 1, 1, 1, 1, 1, 1};
	static const int GRAINS[11] = {1, 1, 1, 1, 2, 3, 4, 6, 8, 12, 16};
	int i = (int) std::floor(std::max(0.f, std::min(1.f, knob)) * 10.f + 0.5f);
	beats = BEATS[i];
	grains = GRAINS[i];
}

float noteHz(float knob, float voct) {
	float octave = std::floor((std::max(0.f, std::min(1.f, knob)) - 0.5f) * 4.f + 0.5f);
	float octaves = std::max(-6.f, std::min(5.f, octave + voct));
	return (float) (C4 * std::pow(2.0, (double) octaves));
}

float travelSpeed(float knob) {
	knob = std::max(-1.f, std::min(1.f, knob));
	return std::fabs(knob) < 0.02f ? 0.f : 2.f * knob;
}

float wearPerPass(float knob) {
	knob = std::max(0.f, std::min(1.f, knob));
	return knob * knob * knob / 8.f;
}

float levelGain(float knob) {
	if (knob <= 0.f)
		return 0.f;
	if (knob <= 0.75f) {
		float x = knob / 0.75f;
		return x * x;
	}
	return std::pow(10.f, (std::min(1.f, knob) - 0.75f) / 0.25f * 6.0206f / 20.f);
}

float qualityHz(float knob) { return 1500.f * std::pow(32.f, std::max(0.f, std::min(1.f, knob))); }

float qualityBits(float knob) { return 4.f + 10.f * std::max(0.f, std::min(1.f, knob)); }

float qualityAmount(float knob) {
	if (knob >= 1.f)
		return 0.f;
	return std::min(1.f, (1.f - std::max(0.f, knob)) / QUALITY_FADE);
}

float filterHz(float knob) {
	knob = std::max(-1.f, std::min(1.f, knob));
	const float t = (std::fabs(knob) - FILTER_OFF) / (1.f - FILTER_OFF);
	if (!(t > 0.f))
		return 0.f;
	return knob < 0.f ? 20000.f * std::pow(30.f / 20000.f, t) : 20.f * std::pow(8000.f / 20.f, t);
}

float filterAmount(float knob) {
	const float t = (std::fabs(std::max(-1.f, std::min(1.f, knob))) - FILTER_OFF) / (1.f - FILTER_OFF);
	return t > 0.f ? std::min(1.f, t / FILTER_FADE) : 0.f;
}

float filterQ(float knob) { return 0.7071f * std::pow(12.f / 0.7071f, std::max(0.f, std::min(1.f, knob))); }

float window(float t, float shape, float edge) {
	if (!(t >= 0.f && t <= 1.f))
		return 0.f;
	const float peak = peakOf(shape);
	float u = t < peak ? t / peak : (1.f - t) / (1.f - peak);
	return smooth(std::min(1.f, edgeHardness(edge) * u));
}

// ---------------------------------------------------------------- the engine

struct Engine::Impl {
	float rate = 48000.f;
	std::shared_ptr<const Sample> sample;
	long frames = 0;
	const float* left = NULL;
	const float* right = NULL;
	Random random;

	// wear
	float wear[PARTS];
	bool anyWear = false;
	float partsPerFrame = 0.f;
	uint32_t grit = 1;
	double wowPhase[2] = {0.0, 0.0};
	float wow = 0.f;
	float crackle = 0.f;

	// the pattern
	uint32_t pattern = 1;
	int stepAt = 0;
	uint32_t neverAt = 0;

	// where a stretch may begin and end, when SNAP is on
	std::vector<double> edges;
	const Sample* edgesFor = NULL;
	int edgesSnap = -1, edgesGrid = 0, edgesSense = -1;

	// the stretch as it stands, and its place among the edges
	double nowFrom = 0.0, nowTo = 0.0;
	int nowFirst = 0, nowLast = 0;

	// the player
	Voice lead, fading;
	int leadFirst = 0, leadLast = 0;
	bool isPlaying = false;

	// the grains
	Grain grain[MAX_GRAINS];
	double scan = 0.0;
	bool justStarted = false;
	double phase = 0.0;
	long sinceTrig = 1 << 30;
	// the clock
	long sinceClock = 0;
	bool clockSeen = false;
	double period = 0.0; // samples in a beat
	int beat = 0, made = 0;
	long within = 0; // samples since the beat the grains are counted from

	// what is worked out once a block
	int blockAt = 0;
	bool primed = false;
	double fileRatio = 1.0, ratio = 1.0, grainRatio = 1.0, travel = 0.0;
	float sizeSamples = 4800.f;
	double grainHz = 20.0;
	float grainLevel = 1.f;
	float wearK = 0.f;
	float playGain = 1.f, playStep = 0.f, playTo = 1.f;
	float grainGain = 0.f, grainStep = 0.f, grainTo = 0.f;
	float level = 1.f, levelStep = 0.f, levelTo = 1.f;
	// the machine the sample is kept in
	float oldMix = 0.f;
	double hold = 1.0;
	float levels = 8192.f;
	// the filter: two poles, the same for both sides
	bool highPass = false;
	float g = 0.f, gStep = 0.f, gTo = 0.f;
	float damp = 1.414f, dampStep = 0.f, dampTo = 1.414f;
	float wet = 0.f, wetStep = 0.f, wetTo = 0.f;
	float ic1[2] = {0.f, 0.f}, ic2[2] = {0.f, 0.f};

	Impl() {
		for (int i = 0; i < PARTS; i++)
			wear[i] = 0.f;
	}

	// ---- the stretch

	void lay(const Controls& c) {
		const Sample* s = sample.get();
		if (edgesFor == s && edgesSnap == c.snap && edgesGrid == c.grid && edgesSense == c.sensitivity)
			return;
		edgesFor = s;
		edgesSnap = c.snap;
		edgesGrid = c.grid;
		edgesSense = c.sensitivity;
		edges.clear();
		if (!s || frames <= 0)
			return;
		edges.push_back(0.0);
		if (c.snap == SNAP_HITS) {
			const std::vector<uint32_t>& hits = s->hits[std::max(0, std::min(SENSITIVITIES - 1, c.sensitivity))];
			for (uint32_t h : hits)
				if (h > 0 && (long) h < frames)
					edges.push_back((double) h);
		}
		else if (c.snap == SNAP_GRID) {
			int n = std::max(2, std::min(64, c.grid));
			for (int i = 1; i < n; i++) {
				double at = std::floor((double) i * frames / n + 0.5);
				if (at > edges.back() && at < frames)
					edges.push_back(at);
			}
		}
		edges.push_back((double) frames);
	}

	int nearest(int low, int high, double x) const {
		int best = low;
		double off = std::fabs(edges[low] - x);
		for (int i = low + 1; i <= high; i++) {
			double d = std::fabs(edges[i] - x);
			if (d < off) {
				off = d;
				best = i;
			}
		}
		return best;
	}

	void stretchOf(const Controls& c, double& from, double& to, int& first, int& last) {
		lay(c);
		const double n = (double) frames;
		const double want = (double) lengthSeconds(c.length, sample->seconds()) * sample->sampleRate;
		if (c.snap == SNAP_OFF || edges.size() < 2) {
			double pos = std::max(0.0, std::min(1.0, (double) c.start + 0.1 * c.startCv));
			from = std::max(0.0, std::min(n - 1.0, std::floor(pos * n + 0.5)));
			to = std::min(n, from + std::max(1.0, std::floor(want + 0.5)));
			first = last = 0;
			return;
		}
		const int count = (int) edges.size() - 1; // the last edge is the end, and nothing begins there
		if (c.semitoneSlices) {
			first = nearest(0, count - 1, std::max(0.0, std::min(1.0, (double) c.start)) * n);
			first = std::max(0, std::min(count - 1, first + (int) std::floor(12.0 * c.startCv + 0.5)));
		}
		else {
			first = nearest(0, count - 1, std::max(0.0, std::min(1.0, (double) c.start + 0.1 * c.startCv)) * n);
		}
		last = nearest(first + 1, count, edges[first] + want);
		from = edges[first];
		to = edges[last];
	}

	// ---- wear

	void look(Worn& worn, double pos) {
		if (!anyWear) {
			worn.w = 0.f;
			worn.holeTo = 1.f;
			worn.speed = 1.f;
			return;
		}
		float x = (float) (pos * partsPerFrame) - 0.5f;
		int i = (int) std::floor(x);
		float f = x - (float) i;
		float a = wear[std::max(0, std::min(PARTS - 1, i))], b = wear[std::max(0, std::min(PARTS - 1, i + 1))];
		float w = a + (b - a) * f;
		worn.w = w;
		if (w > 0.f) {
			float hz = BRIGHT_HZ * std::pow(DULL_HZ / BRIGHT_HZ, w);
			worn.a = 1.f - std::exp(-2.f * (float) PI * hz / rate);
			long cell = (long) std::floor(pos / (CELL * (double) sample->sampleRate));
			float h = unit(mix(grit ^ mix((uint32_t) cell + 1u)));
			worn.holeTo = w > CRUMBLE_FROM + 0.8f * h ? 0.f : 1.f;
			worn.speed = 1.f + FLUTTER * w * wow;
		}
		else {
			worn.holeTo = 1.f;
			worn.speed = 1.f;
		}
	}

	inline void age(Worn& worn, float& l, float& r, float noise, float holeStep) {
		if (worn.w > 0.f) {
			if (!worn.primed) {
				worn.lp[0][0] = worn.lp[0][1] = l;
				worn.lp[1][0] = worn.lp[1][1] = r;
			}
			worn.lp[0][0] += worn.a * (l - worn.lp[0][0]);
			worn.lp[0][1] += worn.a * (worn.lp[0][0] - worn.lp[0][1]);
			worn.lp[1][0] += worn.a * (r - worn.lp[1][0]);
			worn.lp[1][1] += worn.a * (worn.lp[1][0] - worn.lp[1][1]);
			float rough = 1.f + ROUGH * worn.w * worn.w * noise;
			l = worn.lp[0][1] * rough;
			r = worn.lp[1][1] * rough;
		}
		else {
			worn.lp[0][0] = worn.lp[0][1] = l;
			worn.lp[1][0] = worn.lp[1][1] = r;
		}
		worn.primed = true;
		if (worn.hole != worn.holeTo) {
			if (worn.hole < worn.holeTo)
				worn.hole = std::min(worn.holeTo, worn.hole + holeStep);
			else
				worn.hole = std::max(worn.holeTo, worn.hole - holeStep);
		}
		if (worn.hole != 1.f) {
			float g = smooth(worn.hole);
			l *= g;
			r *= g;
		}
	}

	inline void rub(double pos, float amount) {
		int i = (int) (pos * partsPerFrame);
		if (i < 0 || i >= PARTS)
			return;
		float w = wear[i] + amount;
		wear[i] = w > 1.f ? 1.f : w;
		anyWear = true;
	}

	// ---- reading: the sample as it is, or as the machine keeps it, or some of each

	inline void read(const Kernel& k, Old& old, double pos, double step, float& l, float& r) {
		if (oldMix <= 0.f) {
			readAt(left, right, frames, k, pos, step, l, r);
			return;
		}
		readOld(left, right, frames, old, pos, step, hold, levels, l, r);
		if (oldMix < 1.f) {
			float cleanL, cleanR;
			readAt(left, right, frames, k, pos, step, cleanL, cleanR);
			l = cleanL + (l - cleanL) * oldMix;
			r = cleanR + (r - cleanR) * oldMix;
		}
	}

	// ---- playing

	void release(Voice& v) {
		if (v.alive && !v.releasing) {
			v.releasing = true;
			v.release = 1.f;
			v.releaseStep = 1.f / std::max(1.f, FADE * rate);
		}
	}

	void begin(bool backwards, float fade) {
		if (lead.alive) {
			fading = lead;
			release(fading);
		}
		lead = Voice();
		lead.alive = true;
		lead.from = nowFrom;
		lead.to = nowTo;
		leadFirst = nowFirst;
		leadLast = nowLast;
		lead.pos = backwards ? nowTo - 1.0 : nowFrom;
		// from the very edge of the file there is nothing to fade from
		bool edge = backwards ? nowTo >= (double) frames : nowFrom <= 0.0;
		if (edge && fade <= FADE_IN) {
			lead.gain = 1.f;
		}
		else {
			lead.gain = 0.f;
			lead.gainStep = 1.f / std::max(1.f, fade * rate);
		}
	}

	void start(const Controls& c) {
		if (!sample || frames <= 0)
			return;
		stretchOf(c, nowFrom, nowTo, nowFirst, nowLast);
		begin(c.reverse, FADE_IN);
		isPlaying = true;
		scan = c.reverse ? nowTo - 1.0 : nowFrom;
		stepAt = 0;
		justStarted = true;
		phase = 0.0;
		beat = 0;
		made = 0;
		within = 0;
	}

	void stop() {
		release(lead);
		isPlaying = false;
		for (Grain& g : grain) {
			if (g.alive && !g.releasing) {
				g.releasing = true;
				g.release = 1.f;
			}
		}
	}

	// The stretch has been played through.
	void finished(const Controls& c, Frame& frame) {
		frame.end = true;
		if (c.mode != LOOP) {
			stop();
			return;
		}
		const bool backwards = c.reverse;
		const double length = lead.to - lead.from;
		if (lead.from <= 0.0 && lead.to >= (double) frames && nowFrom == lead.from && nowTo == lead.to) {
			// the whole file, round and round: nothing is faded, so a loop cut to join still joins
			if (backwards) {
				while (lead.pos < lead.from)
					lead.pos += length;
			}
			else {
				while (lead.pos >= lead.to)
					lead.pos -= length;
			}
			return;
		}
		begin(backwards, FADE);
	}

	// ---- grains

	void spawn(const Controls& c, double ago, Frame& frame) {
		uint32_t at;
		if (c.steps >= NEVER) {
			at = mix(pattern + 0x9e3779b9U * (++neverAt));
		}
		else {
			int steps = std::max(2, std::min(MAX_STEPS, c.steps));
			if (stepAt >= steps)
				stepAt = 0;
			at = mix(pattern ^ mix((uint32_t) stepAt + 1u));
			stepAt = (stepAt + 1) % steps;
		}
		const float thrown = 2.f * unit(mix(at ^ 0x68bc21ebU)) - 1.f;
		const float skipped = unit(mix(at ^ 0x02e5be93U));
		const float flipped = unit(mix(at ^ 0x967a889bU));
		const float side = 2.f * unit(mix(at ^ 0x3c6ef372U)) - 1.f;
		if (skipped < c.skip)
			return;
		Grain* g = NULL;
		for (Grain& candidate : grain) {
			if (!candidate.alive) {
				g = &candidate;
				break;
			}
		}
		if (!g)
			return;

		const double from = lead.from, to = lead.to, length = to - from;
		double place = scan + (double) (std::max(0.f, std::min(1.f, c.scatter)) * thrown) * length;
		place = from + std::fmod(std::fmod(place - from, length) + length, length);
		const bool snapped = c.snap != SNAP_OFF && leadLast > leadFirst && leadLast < (int) edges.size();
		if (snapped)
			place = edges[nearest(leadFirst, leadLast - 1, place)];

		const bool backwards = c.reverse != (flipped < c.flip);
		*g = Grain();
		g->alive = true;
		g->inc = backwards ? -grainRatio : grainRatio;
		g->phaseInc = 1.f / sizeSamples;
		g->phase = (float) ago * g->phaseInc;
		// backwards, it is the same piece of the sample, from its far end
		// It began a part of a sample ago, when the place was a little further back.
		// (Reading at the speed the place moves, that is exactly where the place is now.)
		if (!backwards && !snapped && g->inc == travel)
			g->pos = place;
		else
			g->pos = (backwards ? place + (double) sizeSamples * grainRatio : place) + ago * (g->inc - (snapped ? 0.0 : travel));
		g->peak = peakOf(c.shape);
		g->invRise = 1.f / g->peak;
		g->invFall = 1.f / (1.f - g->peak);
		g->hard = edgeHardness(c.edge);
		float pan = std::max(0.f, std::min(1.f, c.spread)) * side;
		g->gainL = grainLevel * (pan > 0.f ? 1.f - pan : 1.f);
		g->gainR = grainLevel * (pan < 0.f ? 1.f + pan : 1.f);
		look(g->worn, g->pos);
		frame.grain = true;
		sinceTrig = sinceTrig < 0 ? 0 : sinceTrig;
	}

	// ---- once a block

	void refresh(const Controls& c) {
		fileRatio = sample ? (double) sample->sampleRate / rate : 1.0;
		ratio = fileRatio * (double) pitchRatio(c.pitch, c.voct);
		grainRatio = fileRatio * (double) pitchRatio(c.pitch, c.rateIs == NOTE ? 0.f : c.voct);
		travel = fileRatio * (double) travelSpeed(c.travel) * (c.reverse ? -1.0 : 1.0);

		// how often the grains come, and so how long each may be
		float seconds = sizeSeconds(c.size);
		double hz = 0.0;
		if (c.rateIs == FREE) {
			hz = freeHz(c.rate);
		}
		else if (c.rateIs == NOTE) {
			hz = noteHz(c.rate, c.voct);
		}
		else if (period > 0.0) {
			int beats, grains;
			clockSteps(c.rate, beats, grains);
			hz = (double) grains * rate / (beats * period);
		}
		grainHz = hz;
		if (hz > 0.0)
			seconds = std::min(seconds, (float) ((MAX_GRAINS - 2) / hz));
		sizeSamples = std::max(2.f, seconds * rate);
		// Where they overlap the level is held: by the root of how many, since they do not line up.
		const float hard = edgeHardness(c.edge);
		const float meanSquare = 0.3714f / hard + 1.f - 1.f / hard;
		const float thick = (float) hz * seconds * (1.f - std::max(0.f, std::min(1.f, c.skip))) * meanSquare;
		grainLevel = 1.f / std::sqrt(std::max(1.f, thick));

		wearK = wearPerPass(c.wear) * partsPerFrame;

		oldMix = qualityAmount(c.quality);
		hold = sample ? std::max(1.0, (double) sample->sampleRate / (double) qualityHz(c.quality)) : 1.0;
		levels = std::pow(2.f, qualityBits(c.quality) - 1.f);

		const float corner = filterHz(c.filter);
		const bool was = wet > 0.f;
		wetTo = corner > 0.f ? filterAmount(c.filter) : 0.f;
		if (corner > 0.f) {
			const bool high = c.filter > 0.f;
			gTo = std::tan((float) PI * std::min(corner, 0.45f * rate) / rate);
			dampTo = 1.f / filterQ(c.resonance);
			if (!was || high != highPass) {
				// from nothing, or from the other kind: there is nothing to slide from
				highPass = high;
				g = gTo;
				damp = dampTo;
			}
		}
		if (!was && wetTo <= 0.f)
			ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0.f;

		const float mixed = std::max(0.f, std::min(1.f, c.mix));
		playTo = mixed >= 1.f ? 0.f : std::cos(mixed * (float) (PI / 2.0));
		grainTo = mixed <= 0.f ? 0.f : (mixed >= 1.f ? 1.f : std::sin(mixed * (float) (PI / 2.0)));
		levelTo = levelGain(c.level);
		if (!primed) {
			playGain = playTo;
			grainGain = grainTo;
			level = levelTo;
			wet = wetTo;
			g = gTo;
			damp = dampTo;
			primed = true;
		}
		playStep = (playTo - playGain) / BLOCK;
		grainStep = (grainTo - grainGain) / BLOCK;
		levelStep = (levelTo - level) / BLOCK;
		wetStep = (wetTo - wet) / BLOCK;
		gStep = (gTo - g) / BLOCK;
		dampStep = (dampTo - damp) / BLOCK;

		// a slow drift and a faster shake, for the speed of worn parts
		wowPhase[0] += 0.7 * BLOCK / rate;
		wowPhase[1] += 5.3 * BLOCK / rate;
		wowPhase[0] -= std::floor(wowPhase[0]);
		wowPhase[1] -= std::floor(wowPhase[1]);
		wow = anyWear ? (float) (0.6 * std::sin(2.0 * PI * wowPhase[0]) + 0.4 * std::sin(2.0 * PI * wowPhase[1])) : 0.f;

		if (sample && frames > 0) {
			stretchOf(c, nowFrom, nowTo, nowFirst, nowLast);
			if (c.mode == LOOP && lead.alive && !lead.releasing) {
				// a loop follows the knobs as they are turned
				lead.from = nowFrom;
				lead.to = nowTo;
				leadFirst = nowFirst;
				leadLast = nowLast;
			}
			if (lead.alive)
				look(lead.worn, lead.pos);
			if (fading.alive)
				look(fading.worn, fading.pos);
			for (Grain& g : grain)
				if (g.alive)
					look(g.worn, g.pos);
		}
	}

	void process(const Controls& c, Frame& frame) {
		frame.out[0] = frame.out[1] = 0.f;
		frame.end = frame.grain = false;

		// the clock is timed whether or not anything is playing
		sinceClock++;
		if (frame.clock) {
			period = clockSeen ? (double) sinceClock : 0.0;
			clockSeen = true;
			sinceClock = 0;
		}
		else if (clockSeen && sinceClock > (long) (4.f * rate)) {
			clockSeen = false;
			period = 0.0;
		}
		if (frame.fresh)
			pattern = random.next() | 1u;
		if (frame.restore)
			clearWear();
		if (sinceTrig < (1 << 30))
			sinceTrig++;

		if (blockAt == 0)
			refresh(c);
		blockAt = (blockAt + 1) % BLOCK;

		if (!sample || frames <= 0)
			return;

		if (frame.trig) {
			start(c);
			sinceTrig = -1; // the grain this starts with is the trigger's own
		}
		else if (frame.stop || (c.mode == GATE && isPlaying && !frame.gate)) {
			stop();
		}

		const float noise = anyWear ? random.bipolar() : 0.f;
		const float holeStep = 1.f / std::max(1.f, FADE * rate);
		float rough = 0.f;

		// ---- the player
		float playL = 0.f, playR = 0.f;
		bool through = false;
		for (int which = 1; which >= 0; which--) { // the one fading first: the lead may hand over to it below
			Voice& v = which == 0 ? lead : fading;
			if (!v.alive)
				continue;
			const double step = (c.reverse ? -ratio : ratio) * (double) v.worn.speed;
			if (playGain > 0.f || playTo > 0.f) {
				float g = v.gain < 1.f ? smooth(v.gain) : 1.f;
				if (v.releasing)
					g *= smooth(std::max(0.f, v.release));
				float l, r;
				read(fine(), v.old, v.pos, step, l, r);
				age(v.worn, l, r, noise, holeStep);
				playL += l * g;
				playR += r * g;
				const float heard = g * playGain;
				if (wearK > 0.f && heard > 0.f)
					rub(v.pos, wearK * (float) std::fabs(step) * heard);
				rough += heard * v.worn.w;
			}
			v.pos += step;
			if (v.gain < 1.f)
				v.gain = std::min(1.f, v.gain + v.gainStep);
			if (v.releasing) {
				v.release -= v.releaseStep;
				if (v.release <= 0.f)
					v.alive = false;
			}
			else if (which == 0) {
				through = c.reverse ? v.pos < v.from : v.pos >= v.to;
			}
		}
		if (through)
			finished(c, frame);

		// ---- the grains
		float cloudL = 0.f, cloudR = 0.f;
		const bool sounding = grainGain > 0.f || grainTo > 0.f;
		if (isPlaying) {
			if (sounding) {
				if (justStarted) {
					spawn(c, 0.0, frame);
					made = 1;
					within = 0;
					beat = frame.clock ? 1 : 0; // a beat that comes with the trigger has been counted
				}
				else if (c.rateIs == CLOCK) {
					int beats, grains;
					clockSteps(c.rate, beats, grains);
					if (frame.clock) {
						bool due = beat % beats == 0;
						beat++;
						if (due) {
							// a beat that comes with the trigger is the trigger's grain, not another
							if (sinceTrig > (long) (0.002f * rate))
								spawn(c, 0.0, frame);
							made = 1;
							within = 0;
						}
					}
					else if (grains > 1 && period > 0.0 && made > 0 && made < grains) {
						// the beat cut into equal parts, to the sample
						within++;
						if ((double) within * grains >= (double) made * period) {
							spawn(c, 0.0, frame);
							made++;
						}
					}
				}
				else if (grainHz > 0.0) {
					const double inc = std::min(0.5, grainHz / rate);
					phase += inc;
					if (phase >= 1.0) {
						phase -= 1.0;
						spawn(c, phase / inc, frame);
					}
				}
			}
			justStarted = false;
			// the place the grains read from moves on, round and round the stretch
			const double length = lead.to - lead.from;
			scan += travel;
			if (length > 0.0) {
				if (scan >= lead.to)
					scan -= length * std::floor((scan - lead.from) / length);
				else if (scan < lead.from)
					scan += length * std::ceil((lead.from - scan) / length);
			}
		}
		if (sounding) {
			const float fadeStep = 1.f / std::max(1.f, GRAIN_FADE * rate);
			for (Grain& g : grain) {
				if (!g.alive)
					continue;
				float u = g.phase < g.peak ? g.phase * g.invRise : (1.f - g.phase) * g.invFall;
				float v = g.hard * u;
				float w = v >= 1.f ? 1.f : smooth(v < 0.f ? 0.f : v);
				if (g.releasing) {
					w *= smooth(std::max(0.f, g.release));
					g.release -= fadeStep;
					if (g.release <= 0.f)
						g.alive = false;
				}
				const double step = g.inc * (double) g.worn.speed;
				float l, r;
				read(quick(), g.old, g.pos, step, l, r);
				age(g.worn, l, r, noise, holeStep);
				cloudL += l * w * g.gainL;
				cloudR += r * w * g.gainR;
				const float heard = w * std::max(g.gainL, g.gainR) * grainGain;
				if (wearK > 0.f && heard > 0.f)
					rub(g.pos, wearK * (float) std::fabs(step) * heard);
				rough += heard * g.worn.w;
				g.pos += step;
				g.phase += g.phaseInc;
				if (g.phase >= 1.f)
					g.alive = false;
			}
		}
		else {
			for (Grain& g : grain)
				g.alive = false;
		}

		// ---- together
		float outL = playL * playGain + cloudL * grainGain;
		float outR = playR * playGain + cloudR * grainGain;
		if (rough > 0.f || crackle != 0.f) {
			rough = std::min(1.f, rough);
			float hiss = HISS * rough * random.bipolar();
			if (random.unipolar() < CRACKLES / rate * rough * rough)
				crackle = (0.02f + 0.13f * random.unipolar()) * (random.next() & 1u ? 1.f : -1.f);
			outL += hiss + crackle;
			outR += hiss + crackle;
			crackle *= 0.93f;
			if (std::fabs(crackle) < 1e-6f)
				crackle = 0.f;
		}
		if (wet > 0.f || wetTo > 0.f) {
			const float a1 = 1.f / (1.f + g * (g + damp)), a2 = g * a1, a3 = g * a2;
			float* out[2] = {&outL, &outR};
			for (int ch = 0; ch < 2; ch++) {
				const float x = *out[ch];
				const float v3 = x - ic2[ch];
				const float v1 = a1 * ic1[ch] + a2 * v3;
				const float v2 = ic2[ch] + a2 * ic1[ch] + a3 * v3;
				ic1[ch] = 2.f * v1 - ic1[ch];
				ic2[ch] = 2.f * v2 - ic2[ch];
				if (!(std::fabs(ic1[ch]) < 1e6f && std::fabs(ic2[ch]) < 1e6f))
					ic1[ch] = ic2[ch] = 0.f;
				const float y = highPass ? x - damp * v1 - v2 : v2;
				*out[ch] = x + (y - x) * wet;
			}
		}
		outL = outL * FULL_SCALE * level;
		outR = outR * FULL_SCALE * level;
		frame.out[0] = outL > CEILING ? CEILING : (outL < -CEILING ? -CEILING : outL);
		frame.out[1] = outR > CEILING ? CEILING : (outR < -CEILING ? -CEILING : outR);
		if (!(frame.out[0] == frame.out[0]))
			frame.out[0] = 0.f;
		if (!(frame.out[1] == frame.out[1]))
			frame.out[1] = 0.f;

		if (blockAt == 0) {
			playGain = playTo;
			grainGain = grainTo;
			level = levelTo;
			wet = wetTo;
			g = gTo;
			damp = dampTo;
		}
		else {
			playGain += playStep;
			grainGain += grainStep;
			level += levelStep;
			wet += wetStep;
			g += gStep;
			damp += dampStep;
		}
	}

	void clearWear() {
		for (int i = 0; i < PARTS; i++)
			wear[i] = 0.f;
		anyWear = false;
		crackle = 0.f;
		// and nothing that is sounding stays worn
		auto mend = [](Worn& worn) {
			worn.w = 0.f;
			worn.hole = worn.holeTo = 1.f;
			worn.speed = 1.f;
		};
		mend(lead.worn);
		mend(fading.worn);
		for (Grain& g : grain)
			mend(g.worn);
	}

	void silence() {
		lead = Voice();
		fading = Voice();
		for (Grain& g : grain)
			g = Grain();
		isPlaying = false;
		justStarted = false;
		crackle = 0.f;
		primed = false;
		blockAt = 0;
		stepAt = 0;
		ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0.f;
	}
};

Engine::Engine() : impl(new Impl) {
	fine();
	quick();
}
Engine::~Engine() {}

void Engine::setSampleRate(float sampleRate) {
	impl->rate = sampleRate > 1000.f ? sampleRate : 48000.f;
	impl->primed = false;
	impl->blockAt = 0;
}

void Engine::seed(uint32_t seed) {
	impl->random.state = seed ? seed : 0x1234abcdU;
	impl->pattern = impl->random.next() | 1u;
	impl->grit = impl->random.next() | 1u;
}

void Engine::setSample(std::shared_ptr<const Sample> sample) {
	Impl& m = *impl;
	m.silence();
	m.sample = sample && sample->frames > 0 && sample->channels > 0 ? sample : std::shared_ptr<const Sample>();
	m.frames = m.sample ? (long) m.sample->frames : 0;
	m.left = m.sample ? m.sample->left() : NULL;
	m.right = m.sample ? m.sample->right() : NULL;
	m.partsPerFrame = m.frames > 0 ? (float) PARTS / (float) m.frames : 0.f;
	m.clearWear();
	m.grit = m.random.next() | 1u;
	m.edgesFor = NULL;
	m.edges.clear();
	m.nowFrom = 0.0;
	m.nowTo = (double) m.frames;
}

void Engine::reset() { impl->silence(); }

void Engine::process(const Controls& c, Frame& frame) { impl->process(c, frame); }

uint32_t Engine::pattern() const { return impl->pattern; }
void Engine::setPattern(uint32_t pattern) { impl->pattern = pattern | 1u; }
uint32_t Engine::grit() const { return impl->grit; }
void Engine::setGrit(uint32_t grit) { impl->grit = grit | 1u; }
const float* Engine::wear() const { return impl->wear; }
void Engine::setWear(const float* parts) {
	bool any = false;
	for (int i = 0; i < PARTS; i++) {
		float w = parts[i];
		impl->wear[i] = w > 0.f ? (w < 1.f ? w : 1.f) : 0.f;
		any = any || impl->wear[i] > 0.f;
	}
	impl->anyWear = any;
}
void Engine::restore() { impl->clearWear(); }

bool Engine::playing() const { return impl->isPlaying; }
double Engine::playhead() const { return impl->lead.alive && !impl->lead.releasing ? impl->lead.pos : -1.0; }
void Engine::stretch(double& from, double& to) const {
	from = impl->nowFrom;
	to = impl->nowTo;
}
bool Engine::stretchOf(const Controls& c, double& from, double& to) {
	if (!impl->sample || impl->frames <= 0)
		return false;
	int first, last;
	impl->stretchOf(c, from, to, first, last);
	return true;
}
int Engine::grains(float* where, int most) const {
	int n = 0;
	for (const Grain& g : impl->grain) {
		if (g.alive && n < most)
			where[n++] = (float) g.pos;
	}
	return n;
}
int Engine::step() const { return impl->stepAt; }
float Engine::clockSeconds() const { return (float) (impl->period / impl->rate); }

} // namespace snaed
