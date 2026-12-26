// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Wanian.hpp"
#include <algorithm>
#include <cmath>

namespace wanian {

static inline float clamp01(float x) { return x > 0.f ? (x < 1.f ? x : 1.f) : 0.f; } // not a number comes out as 0

float mark(int lane, float rank) {
	static const float lean[LANES] = {0.3f, 0.1f, -0.1f, -0.3f};
	const int l = lane < 0 ? 0 : (lane >= LANES ? LANES - 1 : lane);
	return 0.5f + clamp01(rank) * lean[l];
}

void span(int lane, float rank, float chance, float& lo, float& hi) {
	const float m = mark(lane, rank), half = 0.5f * clamp01(chance);
	lo = std::max(0.f, m - half);
	hi = std::min(1.f, m + half);
}

float dropShare(int lane, float droop, float rank, float chance) {
	if (!(droop > 0.f))
		return 0.f;
	float lo, hi;
	span(lane, rank, chance, lo, hi);
	if (droop >= hi)
		return 1.f;
	if (droop <= lo)
		return 0.f;
	return (droop - lo) / (hi - lo);
}

float recoverSeconds(float knob) { return 0.25f * std::pow(64.f, clamp01(knob)); }

float tripSeconds(float knob) { return knob > 0.f ? 0.25f * std::pow(64.f, clamp01(knob)) : 0.f; }

float asked(float loudness, float sag, bool quiet) {
	const float s = clamp01(sag), l = loudness > 0.f ? loudness : 0.f;
	if (quiet)
		return s * (1.f - clamp01(2.f * l));
	return clamp01(l * 4.f * s * s);
}

void Starver::reset() {
	loud = drawn = felt = 0.0;
	tripped = false;
	left = tripLength = 0.0;
	for (int l = 0; l < LANES; l++) {
		had[l] = 0;
		for (int ch = 0; ch < MAX_CHANNELS; ch++)
			was[l][ch] = passing[l][ch] = false;
	}
}

void Starver::refill() {
	drawn = 0.0;
	tripped = false;
	left = 0.0;
}

void Starver::process(const Controls& c, const Input& in, float sampleRate, Output& out) {
	if (!(sampleRate >= 1.f))
		sampleRate = 48000.f;
	if (sampleRate != setRate) {
		setRate = sampleRate;
		const double sr = sampleRate;
		up = 1.0 - std::exp(-1.0 / (0.005 * sr));
		down = 1.0 - std::exp(-1.0 / (0.15 * sr));
		fall = 1.0 - std::exp(-1.0 / ((double) FALL_SECONDS * sr));
		slew = 1.0 - std::exp(-1.0 / (0.004 * sr));
		setRecover = -1.f;
	}
	const float recover = clamp01(c.recover);
	if (recover != setRecover) {
		setRecover = recover;
		fill = 1.0 - std::exp(-1.0 / ((double) recoverSeconds(recover) * (double) sampleRate));
	}
	out.back = false;

	// the mix's loudness
	float peak = std::max(std::fabs(in.left), std::fabs(in.right)) / 5.f;
	if (!(peak >= 0.f))
		peak = 0.f;
	else if (peak > 100.f)
		peak = 100.f;
	loud += (peak > loud ? up : down) * (peak - loud);
	if (!(loud >= 1e-9))
		loud = 0.0;

	// the breaker
	const float tripFor = tripSeconds(c.trip);
	bool ended = false;
	if (tripped) {
		if (in.refill || tripFor <= 0.f)
			ended = true;
		else {
			left = std::min(left, (double) tripFor) - 1.0 / (double) sampleRate;
			ended = left <= 1e-9;
			if (ended)
				left = 0.0;
		}
		if (ended) {
			refill();
			out.back = true;
		}
	}
	else if (in.refill)
		refill();

	// the supply
	const bool byTriggers = !c.listening && !c.quiet;
	if (!tripped) {
		const double want = byTriggers ? 0.0 : asked((float) loud, c.sag, c.quiet);
		drawn += (want > drawn ? fall : fill) * (want - drawn);
		if (!(drawn > 0.0))
			drawn = 0.0;
		else if (drawn > 1.0)
			drawn = 1.0;
		if (want < 1e-6 && drawn < 1e-6)
			drawn = 0.0; // full is exactly full
		if (tripFor > 0.f && drawn >= TRIP_AT && !ended) {
			tripped = true;
			left = tripLength = tripFor;
		}
	}

	// the triggers, each decided as it rises
	const float cost = TRIGGER_COST * clamp01(c.sag);
	for (int l = 0; l < LANES; l++) {
		const int n = in.channels[l] < 0 ? 0 : (in.channels[l] > MAX_CHANNELS ? MAX_CHANNELS : in.channels[l]);
		for (int ch = n; ch < had[l]; ch++)
			was[l][ch] = passing[l][ch] = false;
		had[l] = n;
		for (int ch = 0; ch < n; ch++) {
			const bool high = in.gate[l][ch];
			if (high && !was[l][ch]) {
				bool pass = true;
				if (!in.keep) {
					const float share = dropShare(l, droop(), c.rank, c.chance);
					pass = !(share >= 1.f || (share > 0.f && rng.unipolar() < share));
				}
				passing[l][ch] = pass;
				if (pass && byTriggers && !tripped)
					drawn = 1.0 - (1.0 - drawn) * (1.0 - cost);
			}
			was[l][ch] = high;
			out.pass[l][ch] = high && passing[l][ch];
			out.dropped[l][ch] = high && !passing[l][ch];
		}
	}

	felt += ((tripped ? 1.0 : drawn) - felt) * slew;
	if (!(felt >= 1e-6))
		felt = 0.0;
	out.supply = 1.f - clamp01((float) felt);
	out.tripped = tripped;
}

} // namespace wanian
