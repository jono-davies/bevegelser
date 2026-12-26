// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Oxide.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace brosnian {

static float unit(float k) { return std::isfinite(k) ? std::min(1.f, std::max(0.f, k)) : 0.f; }

float passesOf(float wear) {
	const float k = unit(wear);
	if (k <= 0.f)
		return 0.f;
	return 4.f * std::pow(500.f, 1.f - k);
}

float shedOf(float wear) {
	const float p = passesOf(wear);
	return p > 0.f ? 1.f / p : 0.f;
}

Oxide::Oxide() {
	o.assign(MOST_FLAKES, 0.f);
	before.assign(MOST_FLAKES, 0.f);
	g.assign(MOST_FLAKES, 0.f);
	lv.assign(MOST_FLAKES, 0.f);
	weak.assign(MOST_FLAKES, 0.f);
	fac.assign(MOST_FLAKES, 1.f);
	scratch.assign(MOST_FLAKES, 0.f);
	seeded.assign(MOST_FLAKES, 0);
}

void Oxide::begin(float rate) {
	nominal = std::max(8, (int) std::lround((double) FLAKE * (std::isfinite(rate) && rate >= 1000.f ? rate : 48000.f)));
	got = made = 0;
	squares = 0.0;
	hash = 2166136261u;
	n = 0;
	sum = 0.0;
}

static uint32_t bitsOf(float v) {
	uint32_t b;
	std::memcpy(&b, &v, sizeof(b));
	return b;
}

void Oxide::take(float l, float r) {
	squares += (double) l * l + (double) r * r;
	hash = (hash ^ bitsOf(l)) * 16777619u;
	hash = (hash ^ bitsOf(r)) * 16777619u;
	if (++got >= nominal && made < MOST_FLAKES) {
		lv[made] = (float) std::sqrt(squares / (2.0 * got));
		g[made] = (float) (hash >> 8) / 16777216.f;
		made++;
		got = 0;
		squares = 0.0;
		hash = 2166136261u ^ (uint32_t) made * 2654435761u;
	}
}

void Oxide::close(int length) {
	if (length <= 0) {
		clear();
		return;
	}
	int count = std::max(1, (int) std::lround((double) length / nominal));
	count = std::min(count, MOST_FLAKES);
	if (count > made && made < MOST_FLAKES) {
		// the last part, short of a whole flake, is a flake after all
		lv[made] = got ? (float) std::sqrt(squares / (2.0 * got)) : 0.f;
		g[made] = (float) (hash >> 8) / 16777216.f;
		made++;
	}
	n = std::min(count, std::max(1, made));
	flake = (double) length / n;
	for (int i = 0; i < n; i++)
		o[i] = before[i] = 1.f;
	sum = n;
	last = 0;
	stale = true;
	since = 1 << 20;
}

void Oxide::clear() {
	n = 0;
	sum = 0.0;
	last = 0;
	stale = true;
}

void Oxide::set(int length, int count, const float* oxide, const float* grain, const float* level) {
	if (length <= 0 || count <= 0) {
		clear();
		return;
	}
	n = std::min(count, MOST_FLAKES);
	flake = (double) length / n;
	sum = 0.0;
	for (int i = 0; i < n; i++) {
		o[i] = before[i] = oxide ? unit(oxide[i]) : 1.f;
		g[i] = grain ? unit(grain[i]) : 0.5f;
		lv[i] = level && std::isfinite(level[i]) ? std::max(0.f, level[i]) : 0.f;
		sum += o[i];
	}
	last = 0;
	stale = true;
	since = 1 << 20;
}

void Oxide::stretch(int length) {
	if (n && length > 0)
		flake = (double) length / n;
}

void Oxide::relevel(int i, const float* l, const float* r, int length) {
	if (i < 0 || i >= n || length <= 0)
		return;
	const int from = std::min(length - 1, (int) std::floor(i * flake)), to = std::min(length, std::max(from + 1, (int) std::floor((i + 1) * flake)));
	double s = 0.0;
	for (int k = from; k < to; k++)
		s += (double) l[k] * l[k] + (double) r[k] * r[k];
	lv[i] = (float) std::sqrt(s / (2.0 * (to - from)));
	stale = true;
}

void Oxide::mend(float part) {
	const float p = unit(part);
	if (p >= 1.f) {
		for (int i = 0; i < n; i++)
			o[i] = before[i] = 1.f;
		sum = n;
		return;
	}
	sum = 0.0;
	for (int i = 0; i < n; i++) {
		o[i] = before[i] = std::min(1.f, o[i] + p * (1.f - o[i]));
		sum += o[i];
	}
}

void Oxide::setGrain(int c) {
	c = std::max(0, std::min(GRAINS - 1, c));
	if (c == choice)
		return;
	choice = c;
	stale = true;
	since = 1 << 20;
}

float Oxide::grainOf(int i) const {
	if (i < 0 || i >= n)
		return 0.5f;
	if (!choice)
		return g[i];
	uint32_t h = (uint32_t) (unit(g[i]) * 16777215.f) ^ ((uint32_t) choice * 0x9e3779b9u) ^ ((uint32_t) (i + 1) * 2654435761u);
	h ^= h >> 16;
	h *= 0x85ebca6bu;
	h ^= h >> 13;
	h *= 0xc2b2ae35u;
	h ^= h >> 16;
	return (float) (h >> 8) / 16777216.f;
}

int Oxide::flakeAt(double pos) const {
	if (!n)
		return 0;
	int i = (int) std::floor(pos / flake);
	i %= n;
	return i < 0 ? i + n : i;
}

float Oxide::at(double pos) const {
	if (!n)
		return 0.f;
	const double x = pos / flake - 0.5;
	int i0 = (int) std::floor(x);
	const float f = (float) (x - i0);
	i0 %= n;
	if (i0 < 0)
		i0 += n;
	const int i1 = i0 + 1 < n ? i0 + 1 : 0;
	return o[i0] + (o[i1] - o[i0]) * f;
}

void Oxide::seek(double pos) {
	if (!n)
		return;
	int i0 = (int) std::floor(pos / flake - 0.5) % n;
	last = i0 < 0 ? i0 + n : i0;
}

void Oxide::settle(float first) {
	if (!n)
		return;
	const float f = unit(first), lean = std::fabs(2.f * f - 1.f);
	float loudest = 0.f;
	for (int i = 0; i < n; i++)
		loudest = std::max(loudest, lv[i]);
	float least = 1e9f, most = -1e9f;
	for (int i = 0; i < n; i++) {
		// how loud the flake is, from 0 (QUIET dB under the loudest, or less) to 1 (the loudest)
		float loud = 0.5f;
		if (loudest > 0.f)
			loud = unit(1.f + 20.f * std::log10(std::max(lv[i], 1e-12f) / loudest) / QUIET);
		// how weak: by its grain in the middle, by its quietness to the left, its loudness to the right
		const float gi = grainOf(i);
		const float w = (1.f - lean) * gi + lean * (f < 0.5f ? 1.f - loud : loud) + 1e-4f * gi;
		weak[i] = w;
		least = std::min(least, w);
		most = std::max(most, w);
	}
	// the weakest tenth start holes
	std::memcpy(scratch.data(), weak.data(), sizeof(float) * n);
	const int k = std::min(n - 1, (int) std::floor((1.0 - SEEDS) * n));
	std::nth_element(scratch.begin(), scratch.begin() + k, scratch.begin() + n);
	const float mark = scratch[k];
	const float range = most - least;
	const float ln = std::log(UNEVEN);
	for (int i = 0; i < n; i++) {
		seeded[i] = weak[i] >= mark;
		fac[i] = range > 1e-6f ? std::exp(ln * ((weak[i] - least) / range - 0.5f)) : 1.f;
	}
	stale = false;
	settledFor = f;
	since = 0;
}

static float bareness(float oxide) {
	return oxide < BARE ? (BARE - oxide) / BARE : 0.f;
}

// The other way about: how whole a flake is, for a neighbour that is coming back.
static float wholeness(float oxide) {
	return oxide > 1.f - BARE ? (oxide - (1.f - BARE)) / BARE : 0.f;
}

void Oxide::wearOne(int i, bool forward, float wear, float spread, float heal) {
	const float rate = shedOf(wear);
	const float was = o[i];
	before[i] = was;
	const float b = unit(spread);
	const int down = i ? i - 1 : n - 1, up = i + 1 < n ? i + 1 : 0;
	const float back = shedOf(heal);
	if (back > 0.f) {
		// the wear run backwards: the strongest flake gains at the rate named, the weakest a third of it
		if (was >= 1.f)
			return;
		const float whole = forward ? std::max(wholeness(before[down]), wholeness(o[up])) : std::max(wholeness(o[down]), wholeness(before[up]));
		static const float ROOT = std::sqrt(UNEVEN);
		const float gain = back / fac[i] * ((1.f - b) + b * (1.f / ROOT + SPREADS * whole));
		const float now = std::min(1.f, was + gain);
		sum += (double) now - was;
		o[i] = now;
		return;
	}
	if (rate <= 0.f || was <= 0.f)
		return;
	// the flake the head has just left was worn a moment ago: it counts as it was before that
	const float bare = forward ? std::max(bareness(before[down]), bareness(o[up])) : std::max(bareness(o[down]), bareness(before[up]));
	// one of the weakest tenth wears of itself, the very weakest at the rate WEAR names
	static const float TOP = std::sqrt(UNEVEN);
	const float shed = rate * fac[i] * ((1.f - b) + b * ((seeded[i] ? 1.f / TOP : 0.f) + SPREADS * bare));
	const float now = std::max(0.f, was - shed);
	sum += (double) now - was;
	o[i] = now;
}

void Oxide::passed(double pos, bool forward, float wear, float first, float spread, float heal) {
	if (!n)
		return;
	int i0 = (int) std::floor(pos / flake - 0.5) % n;
	if (i0 < 0)
		i0 += n;
	if (i0 == last)
		return;
	// which flakes are weak is worked out again when it may have changed, but not at every flake
	since++;
	if (settledFor < 0.f || ((stale || std::fabs(unit(first) - settledFor) > 1.f / 256.f) && since >= 8))
		settle(first);
	wearOne(forward ? last : (last + 1 < n ? last + 1 : 0), forward, wear, spread, heal);
	last = i0;
	if (sum < 0.0)
		sum = 0.0;
}

} // namespace brosnian
