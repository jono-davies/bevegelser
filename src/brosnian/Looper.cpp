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
	newTape();
}

// A tape has gone on, or come off: the heads after the first come in again
// where they should be, and nothing is caught.
void Looper::newTape() {
	for (int k = 1; k < MOST_HEADS; k++)
		gains[k] = 0.f;
	for (int k = 0; k < MOST_HEADS - 1; k++)
		on[k] = false;
	moving = false;
	others = 1.f;
	sounding = 1;
	lag = 0.0;
	stuck = 0;
	grip = 0.f;
}

double Looper::headAt(int k) const {
	if (tape.length <= 0)
		return 0.0;
	double at = std::fmod(pos - k * space, (double) tape.length);
	return at < 0.0 ? at + tape.length : at;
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
	newTape();
}

void Looper::mend(float part) {
	if (state != PLAYING)
		return;
	oxide.mend(part);
	if (unit(part) >= 1.f)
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
	newTape();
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
	newTape();
}

// How far behind where it should be the tape is, in samples: it catches
// where it is worn, is held, and when let go runs on until it has made it up.
double Looper::sticking(float drag, double ratio) {
	const float k = unit(drag);
	if (stuck > 0)
		stuck--;
	else if (k > 0.f) {
		catches = catches * 1664525u + 1013904223u;
		const float chance = (float) (catches >> 8) / 16777216.f;
		const float worn = 1.f - std::min(unit(oxide.left()), unit(under));
		if (chance < k * k * STICKS * worn / tape.rate) {
			catches = catches * 1664525u + 1013904223u;
			const float u = (float) (catches >> 8) / 16777216.f;
			stuck = samplesOf(STUCK_LEAST + (STUCK_MOST - STUCK_LEAST) * u, tape.rate);
		}
	}
	const float edge = 1.f / (GRIP * tape.rate);
	grip += std::min(edge, std::max(-edge, (stuck > 0 ? 1.f : 0.f) - grip));
	lag += grip * ratio - (1.f - grip) * lag / ((double) SLIP * tape.rate);
	if (stuck <= 0 && grip <= 0.f && lag < 1e-3)
		lag = 0.0;
	return lag;
}

// How many heads, how loud each, and how far from one to the next.
void Looper::setHeads(int heads, float apart) {
	const float edge = 1.f / (2.f * EDGE * tape.rate);
	const bool were = gains[1] > 0.f || gains[2] > 0.f || gains[3] > 0.f;
	const float each = 1.f / std::sqrt((float) heads);
	sounding = 1;
	for (int k = 0; k < MOST_HEADS; k++) {
		const float want = k < heads ? each : 0.f;
		const float d = want - gains[k];
		gains[k] = std::fabs(d) <= edge ? want : gains[k] + (d > 0.f ? edge : -edge);
		if (gains[k] > 0.f)
			sounding = k + 1;
	}
	const double even = (double) tape.length / heads;
	const double nearest = std::min(even, (double) NEAREST * tape.rate);
	const double want = nearest * std::pow(even / nearest, (double) unit(apart));
	if (!were) {
		// none of them is to be heard yet: they come in where they should be
		space = want;
		others = 1.f;
		moving = false;
		return;
	}
	const double d = want - space;
	if (moving) {
		// a long way to go: turned down, moved, and turned up again
		others -= edge;
		if (others <= 0.f) {
			others = 0.f;
			space = want;
			moving = false;
		}
	}
	else if (std::fabs(d) > 0.25 * tape.rate)
		moving = true;
	else {
		// a little way: the heads slide along the tape, and the pitch bends as they go
		others = std::min(1.f, others + edge);
		space += std::min(0.5, std::max(-0.5, d / (0.05 * tape.rate)));
	}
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

	oxide.setGrain(c.grain);
	double ratio = std::pow(2.0, std::min(1.f, std::max(-1.f, std::isfinite(c.speed) ? c.speed : 0.f)));
	// worn tape runs slow
	const float drag = unit(c.drag);
	if (drag > 0.f || slow != 0.f) {
		slow += (drag * SLOW_MOST * (1.f - unit(oxide.left())) - slow) * (1.f / (0.1f * tape.rate));
		if (drag <= 0.f && slow < 1e-6f)
			slow = 0.f;
		ratio *= 1.0 - slow;
	}
	const double step = c.reverse ? -ratio : ratio;

	// where the head is reading: where it should be, and as far from it as the tape is running untrue
	double at = pos + wander(c.wow, ratio, oxide.left(), under);
	// and as far behind as it has been caught: a tape that is held is not heard
	float running = 1.f;
	if (drag > 0.f || lag != 0.0 || grip != 0.f || stuck > 0) {
		const double behind = sticking(drag, ratio);
		at += c.reverse ? behind : -behind;
		running = 1.f - grip;
	}
	float l, r;
	tape.read(at, l, r);
	if (running != 1.f) {
		l *= running;
		r *= running;
	}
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
	const int heads = std::max(1, std::min(MOST_HEADS, c.heads));
	if (heads > 1 || sounding > 1 || gains[0] != 1.f)
		setHeads(heads, c.apart);
	const float first = gains[0];
	out.shedL = first * (l - held[0]);
	out.shedR = first * (r - held[1]);
	const float dust = dustOf(unit(c.dust), o, std::min(1.f, std::fabs(o - was) / slew));
	out.outL += first * held[0] + dust;
	out.outR += first * held[1] + dust;
	// the heads behind the first: the same tape, where they are
	for (int k = 1; k < sounding; k++) {
		const int e = k - 1;
		if (gains[k] <= 0.f) {
			on[e] = false;
			continue;
		}
		const double place = at - k * space;
		float sound[2];
		tape.read(place, sound[0], sound[1]);
		sound[0] *= running;
		sound[1] *= running;
		const float oxideThere = oxide.at(place);
		if (!on[e]) {
			on[e] = true;
			unders[e] = oxideThere;
			lows[e][0] = sound[0];
			lows[e][1] = sound[1];
		}
		unders[e] += std::min(slew, std::max(-slew, oxideThere - unders[e]));
		const float ok = unders[e];
		const float gk = levelOf(ok);
		const float ak = 1.f - std::exp(-2.f * (float) M_PI * std::min(topOf(ok), 0.45f * tape.rate) / tape.rate);
		const float dullk = std::min(1.f, (1.f - ok) * 8.f);
		const float w = gains[k] * others;
		float kept[2];
		for (int s = 0; s < 2; s++) {
			lows[e][s] += ak * (sound[s] - lows[e][s]);
			if (!std::isfinite(lows[e][s]))
				lows[e][s] = 0.f;
			kept[s] = gk * (sound[s] + (lows[e][s] - sound[s]) * dullk);
		}
		out.outL += w * kept[0];
		out.outR += w * kept[1];
		out.shedL += w * (sound[0] - kept[0]);
		out.shedR += w * (sound[1] - kept[1]);
	}
	for (int k = std::max(1, sounding); k < MOST_HEADS; k++)
		on[k - 1] = false;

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
		oxide.passed(pos, step > 0.0, c.wear, c.first, c.spread, c.heal);

	out.left = oxide.left();
	out.head = o;
	hole = hole ? o < GAP_OVER : o < GAP_UNDER;
	out.gap = hole;
	out.gone = out.left < GONE_UNDER;
}

} // namespace brosnian
