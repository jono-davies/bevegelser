// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Looper.hpp"
#include <algorithm>
#include <cmath>

namespace brosnian {

static float unit(float k) { return std::isfinite(k) ? std::min(1.f, std::max(0.f, k)) : 0.f; }

float topOf(float oxide) {
	// whole tape to BRIGHT, half of it three octaves down, none of it three more
	return BRIGHT * std::pow(DULL / BRIGHT, 1.f - unit(oxide));
}

float levelOf(float oxide) {
	// half the oxide is 3 dB down; and it leaves nothing and arrives at all of it without a corner
	return std::sin(0.5f * (float) M_PI * unit(oxide));
}

Reel reelOf(const float* l, const float* r, int frames, float fromRate, float rate) {
	Reel reel;
	Tape tape;
	tape.get(std::isfinite(fromRate) && fromRate >= 1000.f ? fromRate : 48000.f);
	const int n = std::max(0, std::min(frames, tape.capacity));
	for (int i = 0; i < n; i++) {
		tape.l[i] = std::isfinite(l[i]) ? l[i] : 0.f;
		tape.r[i] = std::isfinite(r[i]) ? r[i] : 0.f;
	}
	tape.length = n;
	tape.remake(rate);
	if (!tape.capacity || tape.rate != rate)
		tape.get(rate);
	Oxide oxide;
	oxide.begin(tape.rate);
	for (int i = 0; i < tape.length; i++)
		oxide.take(tape.l[i], tape.r[i]);
	oxide.close(tape.length);
	reel.length = tape.length;
	reel.rate = tape.rate;
	reel.count = oxide.count();
	reel.oxide.assign(oxide.oxide(), oxide.oxide() + oxide.count());
	reel.grain.assign(oxide.grain(), oxide.grain() + oxide.count());
	reel.level.assign(oxide.level(), oxide.level() + oxide.count());
	reel.l.swap(tape.l);
	reel.r.swap(tape.r);
	return reel;
}

void heard(const float* l, const float* r, int length, float rate, int count, const float* oxide, std::vector<float>& outL, std::vector<float>& outR) {
	outL.clear();
	outR.clear();
	Looper looper;
	looper.setRate(rate);
	Reel reel = reelOf(l, r, length, looper.rate(), looper.rate());
	if (count > 0 && oxide) {
		reel.count = count;
		reel.oxide.assign(oxide, oxide + count);
		reel.grain.assign(count, 0.5f);
		reel.level.assign(count, 0.f);
	}
	looper.put(reel);
	if (!looper.playing())
		return;
	Controls c;
	c.wear = 0.f;
	c.keep = true;
	Sound s;
	const int n = looper.length();
	// once round first, so that it starts as it goes on
	for (int i = 0; i < n; i++)
		looper.process(c, 0.f, 0.f, s);
	outL.resize(n);
	outR.resize(n);
	for (int i = 0; i < n; i++) {
		looper.process(c, 0.f, 0.f, s);
		outL[i] = s.outL;
		outR[i] = s.outR;
	}
}

Looper::Looper() {}

void Looper::setRate(float rate) {
	if (tape.capacity && rate == tape.rate)
		return;
	const int before = tape.length;
	if (state == RECORDING) {
		// a recording cannot be carried from one rate to another: it is let go
		state = EMPTY;
		tape.length = 0;
		oxide.clear();
	}
	tape.remake(rate);
	if (state == PLAYING && tape.length > 0) {
		if (before > 0)
			pos = pos * tape.length / before;
		if (pos >= tape.length)
			pos = 0.0;
		oxide.stretch(tape.length);
		oxide.seek(pos);
		changed++;
	}
	else {
		state = EMPTY;
		tape.length = 0;
		oxide.clear();
	}
	fold = folds = 0;
	tail = 0;
	low[0] = low[1] = 0.f;
}

void Looper::rec(const Controls& c) {
	if (!tape.capacity)
		return;
	if (state == RECORDING) {
		closeTape();
		return;
	}
	// a new tape. The loop that was there is played out for a moment under it,
	// unless the head is where the new sound is about to be written.
	tails = samplesOf(EDGE, tape.rate);
	tail = 0;
	if (state == PLAYING && tape.length > 0) {
		const double ratio = std::pow(2.0, std::min(1.f, std::max(-1.f, c.speed)));
		oldStep = c.reverse ? -ratio : ratio;
		oldLength = tape.length;
		oldPos = pos;
		oldUnder = under;
		const double clearOf = 4.0 * tails;
		if (pos > clearOf && pos < oldLength - clearOf)
			tail = tails;
	}
	target = c.kept && state == PLAYING && tape.length > 0 ? tape.length : tape.capacity;
	state = RECORDING;
	written = 0;
	tape.length = 0;
	oxide.begin(tape.rate);
	fold = folds = 0;
	under = 0.f;
	hole = false;
	dubbed = -1;
	changed++;
}

void Looper::closeTape() {
	if (written < samplesOf(SHORTEST, tape.rate)) {
		clear();
		return;
	}
	tape.length = written;
	oxide.close(written);
	oxide.seek(0.0);
	pos = 0.0;
	rounds = 0;
	fold = 0;
	folds = std::min(samplesOf(SEAM, tape.rate), written / 2);
	state = PLAYING;
	dubbed = -1;
	changed++;
}

void Looper::mend() {
	if (state != PLAYING)
		return;
	oxide.mend();
	rounds = 0;
}

void Looper::clear() {
	state = EMPTY;
	tape.length = 0;
	written = 0;
	oxide.clear();
	fold = folds = 0;
	tail = 0;
	rounds = 0;
	pos = 0.0;
	under = 0.f;
	hole = false;
	dubbed = -1;
	changed++;
}

void Looper::put(Reel& reel) {
	if (!tape.capacity || reel.rate != tape.rate || (int) reel.l.size() < tape.capacity || (int) reel.r.size() < tape.capacity)
		return;
	tape.l.swap(reel.l);
	tape.r.swap(reel.r);
	const int n = std::max(0, std::min(reel.length, tape.capacity));
	reel.length = 0;
	if (n < samplesOf(SHORTEST, tape.rate)) {
		clear();
		return;
	}
	tape.length = n;
	if (reel.count > 0 && (int) reel.oxide.size() >= reel.count && (int) reel.grain.size() >= reel.count && (int) reel.level.size() >= reel.count)
		oxide.set(n, reel.count, reel.oxide.data(), reel.grain.data(), reel.level.data());
	else
		oxide.set(n, std::max(1, (int) std::lround(n / ((double) FLAKE * tape.rate))), NULL, NULL, NULL);
	oxide.seek(0.0);
	state = PLAYING;
	pos = 0.0;
	rounds = std::max(0L, reel.passes);
	fold = folds = 0;
	tail = 0;
	written = 0;
	dubbed = -1;
	hole = false;
	changed++;
}

// How far from where it should be the head is reading, in samples.
float Looper::wander(float amount, double ratio, float left, float head) {
	const float k = unit(amount);
	if (k <= 0.f && wowDepth <= 0.f && flutterDepth <= 0.f)
		return 0.f;
	const float kk = k * k;
	const float wowWant = kk * WOW_MOST * (WOW_NEW + (1.f - WOW_NEW) * (1.f - unit(left)));
	const float flutterWant = kk * FLUTTER_MOST * (FLUTTER_NEW + (1.f - FLUTTER_NEW) * (1.f - unit(head)));
	// the depths move slowly, so that a knob turned or a tape mended bends the pitch and does not break it
	wowDepth += (wowWant - wowDepth) * (1.f / (0.1f * tape.rate));
	flutterDepth += (flutterWant - flutterDepth) * (1.f / (0.02f * tape.rate));
	if (k <= 0.f && wowDepth < 1e-7f && flutterDepth < 1e-7f) {
		wowDepth = flutterDepth = 0.f;
		return 0.f;
	}
	static const float HZ[4] = {WOW_HZ[0], WOW_HZ[1], FLUTTER_HZ[0], FLUTTER_HZ[1]};
	static const float SHARE[4] = {0.7f, 0.3f, 0.6f, 0.4f};
	float seconds[4];
	for (int i = 0; i < 4; i++) {
		turn[i] += HZ[i] * ratio / tape.rate;
		if (turn[i] >= 1.0)
			turn[i] -= 1.0;
		// a wobble of the pitch by a share is a wobble of the place by that share over its rate
		seconds[i] = SHARE[i] * std::sin(2.f * (float) M_PI * (float) turn[i]) / (2.f * (float) M_PI * HZ[i]);
	}
	return tape.rate * (wowDepth * (seconds[0] + seconds[1]) + flutterDepth * (seconds[2] + seconds[3]));
}

// The noise of the bare places: hiss where the oxide is thin, and a crackle where it is changing.
float Looper::dustOf(float amount, float o, float moving) {
	if (amount <= 0.f) {
		crackle = 0.f;
		return 0.f;
	}
	noise = noise * 1664525u + 1013904223u;
	const float white = (float) (noise >> 8) / 8388608.f - 1.f;
	noise = noise * 1664525u + 1013904223u;
	const float chance = (float) (noise >> 8) / 16777216.f;
	crackle *= 0.55f;
	if (chance < 0.012f * moving)
		crackle = (white > 0.f ? 1.f : -1.f) * (0.6f + 0.9f * std::fabs(white));
	return amount * (0.12f * (1.f - o) * white + crackle);
}

void Looper::process(const Controls& c, float inL, float inR, Sound& out) {
	if (!std::isfinite(inL))
		inL = 0.f;
	if (!std::isfinite(inR))
		inR = 0.f;
	out = Sound();
	const float through = c.thru ? 1.f : 0.f;
	out.outL = through * inL;
	out.outR = through * inR;
	if (!tape.capacity)
		return;
	const float slew = 1.f / (EDGE * tape.rate);

	if (state == RECORDING) {
		// the loop that was there, going out
		if (tail > 0) {
			float l, r;
			tape.read(oldPos, oldLength, l, r);
			const float g = levelOf(oldUnder) * (float) tail / tails;
			out.outL += l * g;
			out.outR += r * g;
			oldPos += oldStep;
			if (oldPos >= oldLength)
				oldPos -= oldLength;
			if (oldPos < 0.0)
				oldPos += oldLength;
			tail--;
		}
		tape.l[written] = inL;
		tape.r[written] = inR;
		oxide.take(inL, inR);
		written++;
		out.recording = true;
		out.left = out.head = 1.f; // the tape going on is whole
		if (written >= target)
			closeTape();
		return;
	}
	if (state != PLAYING || tape.length <= 0)
		return;

	// the join: what comes in just after the tape is closed is laid over its start, going out as the start comes in
	if (fold < folds) {
		const float w = (float) fold / folds;
		tape.l[fold] = inL * (1.f - w) + tape.l[fold] * w;
		tape.r[fold] = inR * (1.f - w) + tape.r[fold] * w;
		if (++fold == folds)
			changed++;
	}

	const double ratio = std::pow(2.0, std::min(1.f, std::max(-1.f, std::isfinite(c.speed) ? c.speed : 0.f)));
	const double step = c.reverse ? -ratio : ratio;

	// where the head is reading: where it should be, and as far from it as the tape is running untrue
	const double at = pos + wander(c.wow, ratio, oxide.left(), under);
	float l, r;
	tape.read(at, l, r);
	// the oxide under the head, which never moves faster than a hole's edge at double speed
	const float there = oxide.at(at);
	const float was = under;
	under += std::min(slew, std::max(-slew, there - under));
	const float o = under;
	const float g = levelOf(o);
	const float a = 1.f - std::exp(-2.f * (float) M_PI * std::min(topOf(o), 0.45f * tape.rate) / tape.rate);
	const float dull = std::min(1.f, (1.f - o) * 8.f); // whole tape is not filtered at all
	const float tapeSound[2] = {l, r};
	float held[2];
	for (int s = 0; s < 2; s++) {
		low[s] += a * (tapeSound[s] - low[s]);
		if (!std::isfinite(low[s]))
			low[s] = 0.f;
		held[s] = g * (tapeSound[s] + (low[s] - tapeSound[s]) * dull);
	}
	out.shedL = l - held[0];
	out.shedR = r - held[1];
	const float dust = dustOf(unit(c.dust), o, std::min(1.f, std::fabs(o - was) / slew));
	out.outL += held[0] + dust;
	out.outR += held[1] + dust;

	// sound on sound: it takes only where there is oxide
	if (c.dub) {
		tape.add(at, step, inL * there, inR * there);
		const int flake = oxide.flakeAt(at);
		if (dubbed >= 0 && flake != dubbed) {
			oxide.relevel(dubbed, tape.l.data(), tape.r.data(), tape.length);
			changed++;
		}
		dubbed = flake;
	}
	else if (dubbed >= 0) {
		oxide.relevel(dubbed, tape.l.data(), tape.r.data(), tape.length);
		dubbed = -1;
		changed++;
	}

	pos += step;
	if (pos >= tape.length) {
		pos -= tape.length;
		rounds++;
		out.end = true;
	}
	else if (pos < 0.0) {
		pos += tape.length;
		rounds++;
		out.end = true;
	}
	if (c.keep)
		oxide.seek(pos);
	else
		oxide.passed(pos, step > 0.0, c.wear, c.first, c.spread);

	out.left = oxide.left();
	out.head = o;
	hole = hole ? o < GAP_OVER : o < GAP_UNDER;
	out.gap = hole;
	out.gone = out.left < GONE_UNDER;
}

} // namespace brosnian
