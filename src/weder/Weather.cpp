// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Weather.hpp"
#include <algorithm>
#include <cmath>

namespace weder {

namespace {
const double PI = 3.14159265358979323846;
inline float clampf(float x, float a, float b) { return !(x > a) ? a : (x > b ? b : x); }
inline float smooth(float x) {
	x = clampf(x, 0.f, 1.f);
	return x * x * (3.f - 2.f * x);
}
inline float cubic(float p0, float p1, float p2, float p3, float f) {
	return p1 + 0.5f * f * (p2 - p0 + f * (2.f * p0 - 5.f * p1 + 4.f * p2 - p3 + f * (3.f * (p1 - p2) + p3 - p0)));
}

// The showers. Two kinds of bumps through the day, slow for steady rain and
// quick for showers, each turned into a share (how much of the time the
// bumps are under this height), so that "raining when over 0.8" is raining a
// fifth of the time. The shares are measured once.
struct Shares {
	float slow[257], quick[257];
	Shares() {
		const int N = 40000;
		std::vector<float> a((size_t) N), b((size_t) N);
		for (int i = 0; i < N; i++) {
			const double t = 0.0173 * i;
			a[(size_t) i] = slowAt(t);
			b[(size_t) i] = quickAt(t);
		}
		fill(a, slow);
		fill(b, quick);
	}
	static float slowAt(double t) { return bumps(t * 4.0, 41); }
	static float quickAt(double t) { return 0.6f * bumps(t * 24.0, 42) + 0.4f * bumps(t * 72.0, 43); }
	static void fill(std::vector<float>& v, float* table) {
		std::sort(v.begin(), v.end());
		size_t at = 0;
		for (int k = 0; k <= 256; k++) {
			const float height = (float) k / 256.f;
			while (at < v.size() && v[at] <= height)
				at++;
			table[k] = (float) at / (float) v.size();
		}
	}
	static float share(const float* table, float height) {
		const float x = clampf(height, 0.f, 1.f) * 256.f;
		const int k = std::min(255, (int) x);
		return table[k] + (table[k + 1] - table[k]) * (x - (float) k);
	}
};
const Shares& shares() {
	static const Shares made;
	return made;
}
// Two shares mixed are not a share: this makes them one again.
float evened(float x, float weight) {
	const float w = std::min(weight, 1.f - weight), W = 1.f - w;
	if (w < 1e-3f)
		return x;
	if (x < w)
		return x * x / (2.f * w * W);
	if (x <= W)
		return (x - 0.5f * w) / W;
	return 1.f - (1.f - x) * (1.f - x) / (2.f * w * W);
}
} // namespace

float dayLengthOf(float knob) { return DAY_LEAST * std::pow(DAY_MOST / DAY_LEAST, clampf(knob, 0.f, 1.f)); }

float rainScale(float storm) {
	storm = clampf(storm, 0.f, 1.f);
	return storm <= 0.5f ? 2.f * storm : 1.f + 6.f * (storm - 0.5f);
}
float windScale(float storm) { return 0.6f + 0.8f * clampf(storm, 0.f, 1.f); }
float thunderOver(float storm) {
	storm = clampf(storm, 0.f, 1.f);
	return storm >= 0.5f ? THUNDER_HIGH - 16.f * (storm - 0.5f) : THUNDER_HIGH + 20.f * (0.5f - storm);
}

float pressed(float v) {
	if (!(v == v))
		return 0.f;
	if (v < 1.f)
		return v < -30.f ? 0.f : std::exp(v - 1.f);
	if (v > 9.f)
		return v > 40.f ? 10.f : 10.f - std::exp(9.f - v);
	return v;
}

const char* beaufort(float speed) {
	static const char* const NAMES[10] = {"CALM", "LIGHT AIR", "LIGHT BREEZE", "GENTLE BREEZE", "MODERATE BREEZE", "FRESH BREEZE", "STRONG BREEZE", "NEAR GALE", "GALE", "STORM"};
	static const float OVER[9] = {0.4f, 1.1f, 2.f, 3.f, 4.2f, 5.5f, 7.f, GALE_OVER, 9.6f};
	int k = 0;
	while (k < 9 && speed >= OVER[k])
		k++;
	return NAMES[k];
}

// ---------------------------------------------------------------- the sky

float Sky::temp(double t) const {
	const Record& r = *record;
	const double whole = std::floor(t);
	const float f = (float) (t - whole);
	const long i = r.wrap((long) whole), before = r.wrap(i - 1), after = r.wrap(i + 1);
	const float rise = r.sunrise[r.yearDay[(size_t) i]];
	// down from yesterday afternoon to this dawn, up to this afternoon, down to tomorrow's dawn
	if (f < rise) {
		const float x = (f + 1.f - AFTERNOON) / (rise + 1.f - AFTERNOON);
		return r.high[(size_t) before] + (r.low[(size_t) i] - r.high[(size_t) before]) * smooth(std::pow(x, 0.8f));
	}
	if (f < AFTERNOON)
		return r.low[(size_t) i] + (r.high[(size_t) i] - r.low[(size_t) i]) * smooth((f - rise) / (AFTERNOON - rise));
	const float next = r.sunrise[r.yearDay[(size_t) after]];
	const float x = (f - AFTERNOON) / (1.f - AFTERNOON + next);
	return r.high[(size_t) i] + (r.low[(size_t) after] - r.high[(size_t) i]) * smooth(std::pow(x, 0.8f));
}

// the figures that belong to noon, joined through the four days about
#define NOON(values) \
	const Record& r = *record; \
	const double s = t - 0.5, whole = std::floor(s); \
	const float f = (float) (s - whole); \
	const long i = r.wrap((long) whole); \
	const size_t i0 = (size_t) r.wrap(i - 1), i1 = (size_t) i, i2 = (size_t) r.wrap(i + 1), i3 = (size_t) r.wrap(i + 2);

float Sky::glass(double t) const {
	NOON()
	return cubic(r.glass[i0], r.glass[i1], r.glass[i2], r.glass[i3], f);
}

void Sky::wind(double t, float storm, float& west, float& south) const {
	NOON()
	const float scale = windScale(storm);
	west = scale * cubic(r.west[i0], r.west[i1], r.west[i2], r.west[i3], f);
	south = scale * cubic(r.south[i0], r.south[i1], r.south[i2], r.south[i3], f);
}

float Sky::unsettled(double t) const {
	NOON()
	(void) i0;
	(void) i3;
	return r.wet[i1] + (r.wet[i2] - r.wet[i1]) * f;
}

float Sky::rainOfDay(double t, float storm) const {
	NOON()
	(void) i0;
	(void) i3;
	return rainScale(storm) * (r.rain[i1] + (r.rain[i2] - r.rain[i1]) * smooth(f));
}
#undef NOON

float Sky::stormHour(long day) const { return 0.55f + 0.3f * scatter((uint64_t) record->wrap(day), 51); }

bool Sky::thundery(long day, float storm) const {
	const Record& r = *record;
	const size_t i = (size_t) r.wrap(day);
	return r.high[i] > thunderOver(storm) && r.rain[i] * rainScale(storm) > THUNDER_RAIN;
}

float Sky::rain(double t, float storm) const {
	const Record& r = *record;
	const double whole = std::floor(t);
	const long day = r.wrap((long) whole);
	const double place = (double) day + (t - whole); // the same moment, in the record's own count
	float hard = 0.f;
	const float total = rainOfDay(t, storm);
	if (total >= DRY_UNDER) {
		// how much of the day it rains, and whether in long spells or showers
		const float wetShare = clampf(0.16f * std::pow(total, 0.62f), 0.f, 0.92f);
		const float steady = smooth((unsettled(t) - 0.35f) / 0.5f);
		const Shares& sh = shares();
		const float mixed = steady * Shares::share(sh.slow, Shares::slowAt(place)) + (1.f - steady) * Shares::share(sh.quick, Shares::quickAt(place));
		const float p = evened(mixed, steady);
		if (p > 1.f - wetShare)
			hard = std::pow((p - (1.f - wetShare)) / wetShare, 0.7f) * clampf(0.25f + total / 14.f, 0.f, 1.f);
	}
	// a thundery day has its downpour while the storm is overhead
	if (thundery(day, storm)) {
		const float away = std::fabs((float) (t - whole) - stormHour(day)) / 0.09f;
		if (away < 1.f)
			hard = std::max(hard, 0.95f * smooth(1.f - away));
	}
	return hard;
}

float Sky::sun(double t) const {
	const Record& r = *record;
	const double whole = std::floor(t);
	const long day = r.wrap((long) whole);
	const double decl = -23.44 * PI / 180.0 * std::cos(2.0 * PI * ((double) r.yearDay[(size_t) day] + 10.0) / 365.25);
	const double lat = (double) LATITUDE * PI / 180.0;
	const double up = std::sin(lat) * std::sin(decl) + std::cos(lat) * std::cos(decl) * std::cos(2.0 * PI * ((t - whole) - 0.5));
	return up > 0.0 ? std::min(1.f, (float) (up / 0.8741)) : 0.f;
}

float Sky::light(double t, float storm) const {
	const float height = sun(t);
	if (height <= 0.f)
		return 0.f;
	const Record& r = *record;
	const double whole = std::floor(t);
	const size_t day = (size_t) r.wrap((long) whole);
	const double place = (double) day + (t - whole);
	// cloud: more in unsettled weather, while it rains, and on a day whose swing is small
	const float swing = (r.high[day] - r.low[day]) / r.usualSwing[r.month[day] - 1];
	float cloud = 0.1f + 0.45f * unsettled(t) + 0.5f * rain(t, storm) + 0.3f * clampf(1.f - swing, -0.6f, 0.6f);
	cloud += 0.5f * (0.6f * bumps(place * 5.0, 61) + 0.4f * bumps(place * 17.0, 62) - 0.5f);
	return height * (1.f - 0.72f * clampf(cloud, 0.f, 1.f));
}

bool Sky::settled(double t) const {
	const Record& r = *record;
	const double whole = std::floor(t);
	const long day = r.wrap((long) whole);
	const float turnsAt = 0.9f * scatter((uint64_t) day, 71);
	return r.settled[(size_t) ((float) (t - whole) >= turnsAt ? day : r.wrap(day - 1))] != 0;
}

// Wind is rough at every scale, each scale a fixed step weaker than the one
// twice as long. So: layers of bumps, each twice as quick as the last and
// about a fifth weaker. The layers that matter to the ear are the ones whose
// bumps last from 16 s down to a quarter of a second, whatever a day lasts;
// under them are the squalls, which belong to the hours of the day. The
// knots of a layer are spread evenly through a day, and the last of a day is
// the first of the next, so there is no step at midnight.
float Sky::gust(double t, float seconds, int which) const {
	const Record& r = *record;
	const double whole = std::floor(t);
	const long day = r.wrap((long) whole);
	const float f = (float) (t - whole);
	auto layer = [&](long knots, uint64_t seed) {
		const float x = f * (float) knots;
		long k = (long) x;
		if (k >= knots)
			k = knots - 1;
		const float part = x - (float) k;
		const float a = scatter((uint64_t) day, seed, (uint64_t) k);
		const float b = k + 1 < knots ? scatter((uint64_t) day, seed, (uint64_t) (k + 1)) : scatter((uint64_t) r.wrap(day + 1), seed, 0);
		return 2.f * (a + (b - a) * part * part * (3.f - 2.f * part)) - 1.f;
	};
	const uint64_t base = which ? 200 : 100;
	float sum = 0.f, weight = 1.f;
	float lasts = 16.f;
	for (int l = 0; l < 7; l++) {
		long knots = (long) (seconds / lasts + 0.5f);
		if (knots < 1)
			knots = 1;
		sum += weight * layer(knots, base + (uint64_t) l + 1000u * (uint64_t) knots);
		weight *= 0.794f;
		lasts *= 0.5f;
	}
	// 1.61 is the layers' weights squared and summed, rooted; the squalls are 3 and 8 to a day
	return sum / 1.61f + 0.7f * layer(3, base + 50) + 0.5f * layer(8, base + 51);
}

void Sky::gusted(double t, float storm, float gustiness, float seconds, float& west, float& south) const {
	wind(t, storm, west, south);
	const float deep = 2.f * clampf(gustiness, 0.f, 1.f);
	if (deep <= 0.f)
		return;
	const float speed = std::sqrt(west * west + south * south) * std::max(0.f, 1.f + deep * 0.5f * gust(t, seconds, 0));
	const float from = std::atan2(west, south) + deep * 0.3f * gust(t, seconds, 1);
	west = speed * std::sin(from);
	south = speed * std::cos(from);
}

// ---------------------------------------------------------------- moving through it

void Weather::setRate(float sampleRate) {
	rate = sampleRate >= 1000.f ? sampleRate : 48000.f;
	every = std::max(1, (int) (rate / 6000.f + 0.5f));
	count = 0;
}

void Weather::reset() {
	pos = 0.0;
	anchor = 0.0;
	placed = false;
	begun = true;
	count = 0; // look at once
	for (Rumble& v : rumble)
		v.on = false;
}

void Weather::pulse(int toADay) {
	if (toADay < 1)
		return;
	// the pulse says where the time should be: at the nearest share of a day
	anchor = std::floor(pos * (double) toADay + 0.5) / (double) toADay;
	pos = anchor;
	clocked = true;
}

void Weather::storms(const Controls& c, long today, double share) {
	// the strikes of today's storm, if it is a thundery day, in the order they come
	stormDay = today;
	stormSet = c.storm;
	stormLength = c.dayLength;
	strikes = 0;
	if (sky.thundery(today, c.storm)) {
		const float hour = sky.stormHour(today), half = 0.06f;
		int n = (int) (2.f * half * c.dayLength * 0.6f + 0.5f);
		n = n < 3 ? 3 : (n > STRIKES_MOST ? STRIKES_MOST : n);
		for (int j = 0; j < n; j++) {
			const float far = 2.f * scatter((uint64_t) today, 52, (uint64_t) j) - 1.f;
			strikeAt[j] = hour + half * far;
			strikeFar[j] = std::fabs(far);
		}
		// in order
		for (int a = 1; a < n; a++)
			for (int b = a; b > 0 && strikeAt[b] < strikeAt[b - 1]; b--) {
				std::swap(strikeAt[b], strikeAt[b - 1]);
				std::swap(strikeFar[b], strikeFar[b - 1]);
			}
		strikes = n;
	}
	nextStrike = 0;
	while (nextStrike < strikes && (double) strikeAt[nextStrike] <= share)
		nextStrike++;
}

void Weather::look(const Controls& c, bool jumped, bool round) {
	const Record& r = *sky.record;
	Output& o = held;
	const double whole = std::floor(time);
	const long today = r.wrap((long) whole);
	const double share = time - whole;
	const float storm = clampf(c.storm, 0.f, 1.f);
	const float seconds = clampf(c.dayLength, 0.02f, DAY_LONGEST);

	o.drop = o.flash = o.change = o.newDay = false;
	if (today != day || round) {
		o.newDay = day >= 0; // not for the first day it finds itself in
		day = today;
	}

	// the slow weather
	o.degrees = sky.temp(time);
	o.millibars = sky.glass(time);
	o.temp = pressed(10.f * (o.degrees - TEMP_LOW) / (TEMP_HIGH - TEMP_LOW));
	o.glass = pressed(10.f * (o.millibars - GLASS_LOW) / (GLASS_HIGH - GLASS_LOW));
	o.frost = o.degrees < 0.f;
	o.light = 10.f * sky.light(time, storm);
	const bool fairNow = sky.settled(time);
	if (fairNow != fair && !jumped)
		o.change = true;
	fair = fairNow;
	o.fair = fair;

	// the wind: the day's, and its gusts
	float w, s;
	sky.gusted(time, storm, c.gust, seconds, w, s);
	const float speed = std::sqrt(w * w + s * s);
	o.speed = speed;
	o.wind = speed > 9.f ? pressed(speed) : speed;
	o.west = w >= 0.f ? std::min(w * 0.75f, 9.9f) : std::max(w * 0.75f, -9.9f);
	o.south = s >= 0.f ? std::min(s * 0.75f, 9.9f) : std::max(s * 0.75f, -9.9f);
	// pressed in to 5 V either way
	o.west = pressed(o.west + 5.f) - 5.f;
	o.south = pressed(o.south + 5.f) - 5.f;
	// where it is from, by the compass: 0 north, 90 east, 180 south, 270 west
	const float bearing = std::atan2(-w, -s) * 180.f / (float) PI;
	o.from = bearing < 0.f ? bearing + 360.f : bearing;
	gale = gale ? speed > GALE_UNDER : speed > GALE_OVER;
	o.gale = gale;

	// rain, and its drops: the day is cut into cells about a sixty-fourth of a
	// second long, and the day's number says which cells have a drop and where in them
	const float hard = sky.rain(time, storm);
	o.falling = hard;
	o.raining = hard > 0.f;
	long cells = (long) (seconds * 64.f + 0.5f);
	if (cells < 1)
		cells = 1;
	const long now = today * 4096 + std::min(cells - 1, (long) (share * (double) cells));
	if (now != cell || cells != cellsADay) {
		cell = now;
		cellsADay = cells;
		dropWaits = false;
		if (hard > 0.f && !jumped) {
			const long k = now - today * 4096;
			const float aSecond = DROPS_LEAST + (DROPS_MOST - DROPS_LEAST) * std::pow(hard, 1.5f);
			const float chance = aSecond * seconds / (float) cells;
			if (scatter((uint64_t) today, 81 + (uint64_t) cells * 8u, (uint64_t) k) < chance) {
				dropWaits = true;
				dropAt = ((double) k + 0.9 * (double) scatter((uint64_t) today, 82 + (uint64_t) cells * 8u, (uint64_t) k)) / (double) cells;
			}
		}
	}
	if (dropWaits && share >= dropAt) {
		o.drop = true;
		dropWaits = false;
	}

	// thunder
	if (jumped || today != stormDay || std::fabs(storm - stormSet) > 0.004f || std::fabs(seconds - stormLength) > 0.02f * stormLength)
		storms(c, today, share);
	while (nextStrike < strikes && share >= (double) strikeAt[nextStrike]) {
		const float far = strikeFar[nextStrike];
		o.flash = true;
		o.far = far;
		// the rumble comes after the flash by as long as the storm is far off, and is smaller for it
		Rumble* v = &rumble[0];
		for (Rumble& other : rumble)
			if (!other.on || other.age > v->age)
				v = &other;
		for (Rumble& other : rumble)
			if (!other.on) {
				v = &other;
				break;
			}
		v->on = true;
		v->wait = 0.15f + 2.5f * far;
		v->age = 0.f;
		v->lasts = 1.2f + 2.f * far;
		v->size = 10.f * (1.f - 0.45f * far);
		v->seed = (uint64_t) today * 64u + (uint64_t) nextStrike;
		nextStrike++;
	}
	const float step = (float) every / rate;
	float loud = 0.f;
	for (Rumble& v : rumble) {
		if (!v.on)
			continue;
		if (v.wait > 0.f) {
			v.wait -= step;
			continue;
		}
		v.age += step;
		if (v.age > 2.f * v.lasts) {
			v.on = false;
			continue;
		}
		const float rough = 0.6f + 0.4f * bumps((double) v.age * 11.0, 90 + v.seed);
		const float again = v.age > 0.35f * v.lasts ? 0.5f * std::exp(-3.2f * (v.age - 0.35f * v.lasts) / v.lasts) : 0.f;
		loud = std::max(loud, v.size * std::min(1.f, v.age / 0.03f) * (std::exp(-3.2f * v.age / v.lasts) + again) * rough);
	}
	o.thunder = std::min(10.f, loud);
	o.time = time;
}

void Weather::process(const Controls& c, Output& out) {
	const Record* r = sky.record;
	if (!r || !r->loaded) {
		out = Output();
		placed = false;
		return;
	}
	if (count == 0) {
		const double before = time;
		const bool first = !placed;
		const bool leading = c.pulsesToADay > 0;
		if (!leading)
			clocked = false;
		const float seconds = clampf(c.dayLength, 0.02f, DAY_LONGEST);
		if (c.run) {
			pos += (double) every / ((double) rate * (double) seconds);
			// with a clock, time waits at each share of the day for its pulse
			if (leading && clocked && pos > anchor + 1.0 / (double) c.pulsesToADay)
				pos = anchor + 1.0 / (double) c.pulsesToADay;
		}
		const double round = c.span > 0 ? (double) c.span : (double) r->days;
		bool jumped = !placed, went = begun;
		begun = false;
		// (a hair early, so that the last moment of a span is never taken for the day after it)
		if (pos >= round - 1e-9) {
			went = true;
			pos = std::max(0.0, std::fmod(pos, round) < round - 1e-9 ? std::fmod(pos, round) : 0.0);
			anchor = std::floor(pos * (double) std::max(1, c.pulsesToADay)) / (double) std::max(1, c.pulsesToADay);
			jumped = true;
		}
		else if (pos < 0.0)
			pos = 0.0;
		double t = std::fmod(c.start + pos, (double) r->days);
		if (!(t == t))
			t = 0.0;
		if (t < 0.0)
			t += (double) r->days;
		time = t;
		// anything but going on from where it was is a jump: nothing fires for the days passed over
		const double moved = time - before;
		if (placed && (moved < -1e-9 || moved > 0.05))
			jumped = true;
		placed = true;
		for (int k = 0; k < 7; k++)
			was[k] = goes[k];
		look(c, jumped, went);
		goes[0] = held.temp;
		goes[1] = held.light;
		goes[2] = held.glass;
		goes[3] = held.wind;
		goes[4] = held.west;
		goes[5] = held.south;
		goes[6] = held.thunder;
		if (jumped || first)
			for (int k = 0; k < 7; k++)
				was[k] = goes[k];
		out = held;
	}
	else {
		out = held;
		out.drop = out.flash = out.change = out.newDay = false;
	}
	// the voltages go in a straight line from the last look to this one
	const float along = (float) (count + 1) / (float) every;
	out.temp = was[0] + (goes[0] - was[0]) * along;
	out.light = was[1] + (goes[1] - was[1]) * along;
	out.glass = was[2] + (goes[2] - was[2]) * along;
	out.wind = was[3] + (goes[3] - was[3]) * along;
	out.west = was[4] + (goes[4] - was[4]) * along;
	out.south = was[5] + (goes[5] - was[5]) * along;
	out.thunder = was[6] + (goes[6] - was[6]) * along;
	if (++count >= every)
		count = 0;
}

} // namespace weder
