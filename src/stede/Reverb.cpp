// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Reverb.hpp"
#include <algorithm>
#include <cmath>

namespace stede {

static float unit(float k) { return std::isfinite(k) ? std::min(1.f, std::max(0.f, k)) : 0.f; }

float preSeconds(float knob) {
	const float k = unit(knob);
	return PRE_LONGEST * k * k;
}

Reverb::~Reverb() {
	// whoever made the rooms frees them; anything still here was never asked for back
	reset();
	while (Convolver* c = spent())
		delete c;
}

void Reverb::setRate(float r) {
	rate = std::isfinite(r) && r >= 1000.f ? r : 48000.f;
	int size = 64;
	while (size < (int) (PRE_LONGEST * rate) + 8)
		size <<= 1;
	for (int c = 0; c < 2; c++)
		line[c].assign(size, 0.f);
	mask = size - 1;
	write = 0;
	delay = 0.0;
}

void Reverb::letGo(Convolver*& room) {
	if (room && nSpent < MOST_SPENT)
		done[nSpent++] = room;
	room = NULL;
}

void Reverb::dropBefore() {
	letGo(before);
	crossing = false;
	for (int p = 0; p < PIECES; p++)
		beforePiece[p] = 1.f;
}

void Reverb::reset() {
	letGo(now);
	dropBefore();
	letGo(incoming);
	nowIn = beforeIn = 0.f;
	beforeOut = 1.f;
	fading = false;
	for (int p = 0; p < PIECES; p++)
		nowPiece[p] = 1.f;
	for (int c = 0; c < 2; c++) {
		std::fill(line[c].begin(), line[c].end(), 0.f);
		low[c] = high[c] = 0.f;
	}
	delay = 0.0;
	loud = rung = 0.f;
}

void Reverb::give(Convolver* room) {
	if (!room)
		return;
	letGo(incoming); // one that never got its turn
	incoming = room;
}

Convolver* Reverb::spent() {
	if (!nSpent)
		return NULL;
	return done[--nSpent];
}

void Reverb::process(const Controls& c, float inL, float inR, float& outL, float& outR, float& ring) {
	if (!std::isfinite(inL))
		inL = 0.f;
	if (!std::isfinite(inR))
		inR = 0.f;
	if (line[0].empty())
		setRate(rate);

	// ---- a change of room
	const bool move = c.tails == TAILS_MOVE;
	if (incoming) {
		if (!now) {
			now = incoming;
			incoming = NULL;
			nowIn = 0.f;
		}
		else if (before && !fading && before->key() == incoming->key() && (crossing || !move)) {
			// Back to the room that is still ringing: it takes the new sound
			// again. If the sound was on its way from it, it turns round.
			std::swap(now, before);
			std::swap(nowIn, beforeIn);
			for (int p = 0; p < PIECES; p++)
				std::swap(nowPiece[p], beforePiece[p]);
			if (!crossing) {
				beforeOut = 1.f;
				fading = c.tails == TAILS_CUT;
			}
			letGo(incoming);
		}
		else if (!before) {
			before = now;
			now = incoming;
			incoming = NULL;
			beforeIn = nowIn;
			beforeOut = 1.f;
			for (int p = 0; p < PIECES; p++)
				beforePiece[p] = nowPiece[p];
			if (move) {
				// The new room takes over what the old one held. Both are
				// given the sound until every piece has crossed.
				now->inherit(*before);
				crossing = true;
				fading = false;
				for (int p = 0; p < PIECES; p++)
					nowPiece[p] = 0.f;
			}
			else {
				crossing = false;
				fading = c.tails == TAILS_CUT;
				nowIn = 0.f;
				for (int p = 0; p < PIECES; p++)
					nowPiece[p] = 1.f;
			}
		}
		else
			fading = true; // a third: the oldest makes way
	}
	const float change = 1.f / (CHANGE * rate);
	if (now) {
		// a piece is heard once the room has made it for itself
		bool all = true;
		for (int p = 0; p < PIECES; p++) {
			if (nowPiece[p] < 1.f && now->live(p)) {
				nowPiece[p] = std::min(1.f, nowPiece[p] + change);
				if (before && crossing)
					beforePiece[p] = std::max(0.f, beforePiece[p] - change);
			}
			all = all && nowPiece[p] >= 1.f;
		}
		if (before && crossing && all)
			dropBefore(); // everything has crossed
	}
	if (before) {
		if (!crossing) {
			for (int p = 0; p < PIECES; p++)
				if (beforePiece[p] < 1.f && before->live(p))
					beforePiece[p] = std::min(1.f, beforePiece[p] + change);
		}
		if (fading) {
			beforeOut -= 1.f / (CUT * rate);
			if (beforeOut <= 0.f)
				dropBefore();
		}
		else if (!crossing && beforeIn <= 0.f && !before->ringing())
			dropBefore();
	}
	nowIn = std::min(1.f, nowIn + change);
	beforeIn = before && crossing ? nowIn : std::max(0.f, beforeIn - change);

	// ---- the delay before the room
	const double want = (double) preSeconds(c.pre) * rate;
	delay += (want - delay) * (1.0 - std::exp(-1.0 / (0.02 * rate)));
	if (std::fabs(want - delay) < 0.01)
		delay = want;
	line[0][write] = inL;
	line[1][write] = inR;
	float dl = inL, dr = inR;
	if (delay > 0.0) {
		const int whole = (int) delay;
		const float part = (float) (delay - whole);
		const int a = (write - whole) & mask, b = (write - whole - 1) & mask;
		dl = line[0][a] + (line[0][b] - line[0][a]) * part;
		dr = line[1][a] + (line[1][b] - line[1][a]) * part;
	}
	write = (write + 1) & mask;

	// ---- the rooms
	float wl = 0.f, wr = 0.f;
	if (now) {
		float l, r;
		now->process(dl * nowIn, dr * nowIn, l, r, nowPiece);
		wl += l;
		wr += r;
	}
	if (before) {
		float l, r;
		before->process(dl * beforeIn, dr * beforeIn, l, r, beforePiece);
		wl += l * beforeOut;
		wr += r * beforeOut;
	}

	// ---- tone: below the middle a low-pass comes down to 500 Hz; above it a
	// high-pass goes up to 1 kHz from 5 Hz. At the middle neither is in the way.
	const float t = unit(c.tone);
	const float lowAt = 500.f * std::pow(40.f, std::min(t, 0.48f) / 0.48f);
	const float lowMix = std::min(1.f, std::max(0.f, (0.48f - t) / 0.06f));
	const float highAt = 5.f * std::pow(200.f, std::max(0.f, t - 0.52f) / 0.48f);
	const float la = 1.f - std::exp(-2.f * (float) M_PI * std::min(lowAt, 0.45f * rate) / rate);
	const bool thin = t > 0.52f;
	const float ha = 1.f - std::exp(-2.f * (float) M_PI * std::min(highAt, 0.45f * rate) / rate);
	const float leak = 1.f - 1.f / (0.01f * rate); // what the high-pass held drains away once it is out of use
	float wet[2] = {wl, wr};
	for (int s = 0; s < 2; s++) {
		low[s] += la * (wet[s] - low[s]);
		wet[s] += (low[s] - wet[s]) * lowMix;
		if (thin)
			high[s] += ha * (wet[s] - high[s]);
		else
			high[s] = std::fabs(high[s]) < 1e-9f ? 0.f : high[s] * leak;
		wet[s] -= high[s];
		if (!std::isfinite(wet[s])) {
			wet[s] = 0.f;
			low[s] = high[s] = 0.f;
		}
	}

	// ---- the duck: the room gives way to what is played into it
	const float size = std::min(1.f, std::max(std::fabs(inL), std::fabs(inR)) / 5.f);
	loud += (size - loud) * (1.f - std::exp(-1.f / ((size > loud ? 0.005f : 0.25f) * rate)));
	const float room = std::max(0.f, 1.f - unit(c.duck) * loud);
	wet[0] *= room;
	wet[1] *= room;

	// ---- how loudly it rings, and the mix
	const float w = std::max(std::fabs(wet[0]), std::fabs(wet[1]));
	rung += (w - rung) * (1.f - std::exp(-1.f / ((w > rung ? 0.005f : 0.1f) * rate)));
	ring = std::min(10.f, 2.f * rung);
	const float mix = unit(c.mix), m = mix * 0.5f * (float) M_PI;
	const float dry = mix >= 1.f ? 0.f : std::cos(m), wetAmount = mix >= 1.f ? 1.f : std::sin(m); // the ends exact
	outL = dry * inL + wetAmount * wet[0];
	outR = dry * inR + wetAmount * wet[1];
}

} // namespace stede
