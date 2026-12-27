// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Tank.hpp"
#include <algorithm>
#include <cmath>

namespace scraef {

namespace {
const double PI = 3.14159265358979323846;
inline float clampf(float x, float a, float b) { return !(x > a) ? a : (x > b ? b : x); }
inline float tidy(float x) { return std::isfinite(x) ? clampf(x, -100.f, 100.f) : 0.f; }
} // namespace

float tensionOctaves(float knob) {
	knob = clampf(knob, -1.f, 1.f);
	return knob > 0.f ? knob * TIGHT : knob * SLACK;
}
float decaySeconds(float knob) { return DECAY_LEAST * std::pow(DECAY_MOST / DECAY_LEAST, clampf(knob, 0.f, 1.f)); }
float driveGain(float knob) { return 0.25f * std::pow(32.f, clampf(knob, 0.f, 1.f)); }
float wallVolts(float knob) { return WALL_FAR * std::pow(WALL_NEAR / WALL_FAR, clampf(knob, 0.f, 1.f)); }
float handSeconds(float knob) { return HAND_FAST * std::pow(HAND_MID / HAND_FAST, 2.f * (1.f - clampf(knob, 0.f, 1.f))); }

float limit(float x) {
	const float a = std::fabs(x);
	if (a <= KNEE)
		return x;
	const float over = (CEILING - KNEE) * std::tanh((a - KNEE) / (CEILING - KNEE));
	return x < 0.f ? -(KNEE + over) : KNEE + over;
}

void Low2::set(double ofRate) {
	if (!(ofRate > 0.0005))
		ofRate = 0.0005;
	else if (ofRate > 0.45)
		ofRate = 0.45;
	const double w = 2.0 * PI * ofRate, cs = std::cos(w), alpha = std::sin(w) / (2.0 * 0.7071);
	const double a0 = 1.0 + alpha;
	b0 = (1.0 - cs) / 2.0 / a0;
	b1 = (1.0 - cs) / a0;
	b2 = b0;
	a1 = -2.0 * cs / a0;
	a2 = (1.0 - alpha) / a0;
}

float Blow::next() {
	if (at >= length)
		return 0.f;
	if (wait > 0) {
		wait--;
		return 0.f;
	}
	const float y = size * 0.5f * (1.f - (float) std::cos(2.0 * PI * ((double) at + 0.5) / (double) length));
	at++;
	return y;
}

void Spring::clear() {
	std::fill(out.begin(), out.end(), 0.f);
	std::fill(back.begin(), back.end(), 0.f);
	for (int i = 0; i < SECTIONS; i++)
		z1[i] = z2[i] = 0.0;
	low = high = dc = 0.f;
	pickup.clear();
	pickup2.clear();
	mouth.clear();
	direct = Blow();
	thrown = Blow();
	heard = 0.f;
	touching = false;
	free = 0;
	reach = 0.f;
	cleared = true;
}

// The all-passes for the top as it is now. The wait is to grow evenly from
// nothing at 0 Hz to its most at the top, where the wave is slowest: a
// two-pole all-pass is late by one cycle's worth about its own frequency,
// so they are set closer together the higher they are, each as wide as its
// neighbours are far. Even ones are on the way out, odd on the way back.
void Spring::tune(double sr) {
	for (int i = 0; i < SECTIONS; i++) {
		const double x = ((double) i + 0.5) / (double) SECTIONS;
		const double f = top * std::sqrt(x);
		const double apart = top / (2.0 * (double) SECTIONS * std::sqrt(x));
		const double r = std::exp(-PI * 1.6 * apart / sr);
		a1[i] = -2.0 * r * std::cos(2.0 * PI * f / sr);
		a2[i] = r * r;
	}
	madeFor = top;
}

void Tank::setRate(float sampleRate) {
	if (!(sampleRate >= 1000.f))
		sampleRate = 48000.f;
	rate = sampleRate;
	// the longest way: the longest spring, as slack as it goes, and swaying
	const double longest = 0.5 * TRIP * std::pow(2.0, 0.5 * WIDEST + SLACK) * (1.0 + SWAY_SLACK) + 0.002;
	size = (int) (longest * rate) + 16;
	for (int k = 0; k < SPRINGS; k++) {
		spring[k].out.assign((size_t) size, 0.f);
		spring[k].back.assign((size_t) size, 0.f);
	}
	held.assign((size_t) size, 0.0);
	slide = 1.0 - std::exp(-1.0 / (SLIDE * rate));
	envUp = 1.f - (float) std::exp(-1.0 / (0.002 * rate));
	envDown = 1.f - (float) std::exp(-1.0 / (0.1 * rate));
	handFade = 1.f - (float) std::exp(-1.0 / (0.004 * rate));
	onStep = 1.f / (0.02f * rate);
	ready = true;
	reset();
}

void Tank::reset() {
	w = 0;
	count = 0;
	turn = 0;
	std::fill(held.begin(), held.end(), 0.0);
	taken = 0.0;
	hand = 0.f;
	supply.reset();
	fed = 0.f;
	env = 0.f;
	holds = false;
	for (int k = 0; k < SPRINGS; k++) {
		Spring& s = spring[k];
		s.clear();
		s.half = s.halfTo = 0.0; // set at the first look at the controls
		s.madeFor = 0.0;
		s.swayA = 0.13 * k;
		s.swayB = 0.41 * k;
		s.on = 1.f;
	}
}

float Tank::octavesNow(int k) const {
	const Spring& s = spring[k];
	return s.half > 0.0 && s.rest > 0.0 ? (float) (std::log(s.rest / s.half) / std::log(2.0)) : 0.f;
}

// ---------------------------------------------------------------- every BLOCK

void Tank::slow(const Controls& c) {
	const double sr = rate;
	n = c.springs < 1 ? 1 : (c.springs > SPRINGS ? SPRINGS : c.springs);

	// how tight: the knob, the voltage, and what GIVE has let go
	const float droop = supply.droop();
	float oct = (std::isfinite(c.tension) ? c.tension : 0.f) + (std::isfinite(c.bend) ? c.bend : 0.f) - GIVE_OCTAVES * droop;
	oct = clampf(oct, -SLACK, TIGHTEST);
	octaves = oct;
	const float slack = clampf(-oct / SLACK, 0.f, 1.f);
	const float spread = clampf(c.spread, 0.f, 1.f);
	swayDepth = clampf(c.sway, 0.f, 1.f) * (SWAY_TIGHT + (SWAY_SLACK - SWAY_TIGHT) * slack);
	wall = clampf(c.wall, WALL_NEAR, WALL_FAR) * (1.f - (1.f - WALL_SLACK) * slack);

	const float decay = clampf(c.decay, 0.05f, 60.f);
	const float damp = clampf(c.damp, 0.f, 1.f);
	float kept = 0.f;
	for (int k = 0; k < SPRINGS; k++) {
		Spring& s = spring[k];
		s.rest = 0.5 * TRIP * sr * std::pow(2.0, (double) (PLACE[k] * WIDEST * spread));
		s.halfTo = s.rest * std::pow(2.0, (double) -oct);
		if (s.half <= 0.0)
			s.half = s.halfTo;
		// the top follows the spring as it is, not as it is to be
		const double now = std::log(s.rest / s.half) / std::log(2.0);
		s.top = std::min((double) TOP * std::pow(2.0, TOP_BEND * now), std::min(16000.0, 0.42 * sr));
		// What is kept a trip, for the bottom of the sound to ring as long as
		// DECAY says. The top is slower round, so with DAMP at nothing it rings
		// longer than the bottom; DAMP is what brings it down.
		const double trip = 2.0 * s.half / sr;
		s.g = (float) std::pow(10.0, -3.0 * trip / decay);
		s.into = std::sqrt(1.f - s.g * s.g);
		// DAMP: over a third of the top, this much more is lost a trip; under it, nothing more
		s.dampK = (float) (1.0 - std::exp(-2.0 * PI * (s.top / 3.0) / sr));
		s.dampBy = DAMP_MOST * std::pow(damp, 2.3f);
		s.highK = (float) (1.0 - std::exp(-2.0 * PI * 5.0 / sr)); // nothing stands still in a spring
		const double edge = std::min(1.15 * s.top, 0.45 * sr) / sr;
		s.pickup.set(edge);
		s.pickup2.set(edge);
		s.mouth.set(edge);
		kept = std::max(kept, s.g);
	}
	// the all-passes, one spring a look, when its top has moved
	{
		Spring& s = spring[turn];
		if (s.madeFor <= 0.0 || std::fabs(s.top - s.madeFor) > 0.002 * s.madeFor)
			s.tune(sr);
		turn = (turn + 1) % SPRINGS;
	}

	drive = clampf(c.drive, 0.f, 16.f);
	const float f = clampf(c.feed, 0.f, 1.f);
	feed = f * f;
	// a spring rings loudest at its own notes: by this much, for a steady sound
	holds = feed * std::sqrt((1.f + kept) / (1.f - kept)) >= 1.f;

	// the hand
	grip = 6.908 / ((double) clampf(c.hand > 0.f ? handSeconds(c.hand) : 1e9f, 0.005f, 1e9f) * sr);

	// where the springs sit, and the mix
	const float width = clampf(c.width, 0.f, 1.f);
	for (int k = 0; k < SPRINGS; k++) {
		float p = 0.f;
		if (n == 3)
			p = (float) (k - 1);
		else if (n == 2)
			p = k == 0 ? -1.f : 1.f;
		p *= width;
		panL[k] = p <= 0.f ? 1.f : 1.f - p;
		panR[k] = p >= 0.f ? 1.f : 1.f + p;
	}
	share = 1.f / std::sqrt((float) n);
	const float mix = clampf(c.mix, 0.f, 1.f);
	dry = mix <= 0.5f ? 1.f : 2.f * (1.f - mix);
	wet = mix >= 0.5f ? 1.f : 2.f * mix;
}

// A spring thrown as far as the wall is stopped there, and what would have
// gone past is thrown back, less than it came.
float Tank::stop(Spring& s, float x, bool& clash) {
	const float a = std::fabs(x);
	if (!(a < 1e6f))
		return 0.f;
	const float of = a / wallNow;
	if (of > s.reach)
		s.reach = of;
	if (a <= wallNow)
		return x;
	if (!s.touching) {
		s.touching = true;
		clash = true;
	}
	s.free = 0;
	float y = wallNow - BOUNCE * (a - wallNow);
	if (y < 0.2f * wallNow)
		y = 0.2f * wallNow;
	return x < 0.f ? -y : y;
}

// ---------------------------------------------------------------- every sample

void Tank::process(const Controls& c, const Input& in, Output& out) {
	if (!ready)
		setRate(48000.f);
	if (count == 0)
		slow(c);
	count = (count + 1) % BLOCK;

	// the hand: how much it takes a sample, and how much it has taken
	hand += ((c.handOn ? 1.f : 0.f) - hand) * handFade;
	if (hand < 1e-5f && !c.handOn)
		hand = 0.f;
	const double takes = hand > 0.f ? (double) hand * grip : 0.0;
	taken += takes;
	held[(size_t) w] = taken;
	const float fade = takes > 0.0 ? (float) std::exp(-takes) : 1.f;

	wallNow += (wall - wallNow) * 0.002f;

	// the driver: the sound and what is fed back, giving way as it is pushed
	const float mono = 0.5f * (tidy(in.left) + tidy(in.right));
	const float pushed = mono * drive + fed * feed;
	const float driven = DRIVER * std::tanh(pushed / DRIVER);

	bool clash = false;
	float sum = 0.f, tankL = 0.f, tankR = 0.f, loudest = 0.f;
	for (int k = 0; k < SPRINGS; k++) {
		Spring& s = spring[k];
		const bool wanted = k < n;
		// in or out of the tank
		if (wanted && s.on < 1.f)
			s.on = std::min(1.f, s.on + onStep);
		else if (!wanted && s.on > 0.f)
			s.on = std::max(0.f, s.on - onStep);
		if (!wanted && s.on <= 0.f) {
			if (!s.cleared)
				s.clear();
			out.spring[k] = 0.f;
			continue;
		}
		s.cleared = false;

		// a blow, where WHERE has it
		const float hard = in.strike[k];
		if (wanted && hard > 0.f && std::isfinite(hard)) {
			const float v = clampf(hard, 0.f, 1.f);
			const int length = (int) (rate * (0.001f - 0.00075f * v));
			const float place = 0.5f * clampf(c.where, 0.f, 1.f); // of the way along
			int along = (int) (place * s.half);
			if (along > (int) s.half - 6)
				along = (int) s.half - 6;
			if (along < 0)
				along = 0;
			// two pushes, one each way; apart, each is given a little more so the blow is as loud
			const float apart = clampf((float) along / (float) length, 0.f, 1.f);
			const float each = STRIKE_VOLTS * v * 0.5f * (1.f + 0.41f * apart);
			s.ahead = along;
			s.direct.start(each, length, 0);
			s.thrown.start(each, length, along);
		}

		// its length: slid to where it is to be, and swaying
		s.swayA += 0.23 * (1.0 + 0.17 * k) / rate;
		s.swayB += 0.71 * (1.0 + 0.11 * k) / rate;
		if (s.swayA >= 1.0)
			s.swayA -= 1.0;
		if (s.swayB >= 1.0)
			s.swayB -= 1.0;
		const double wander = swayDepth > 0.f ? swayDepth * (0.6 * std::sin(2.0 * PI * s.swayA) + 0.4 * std::sin(2.0 * PI * s.swayB)) : 0.0;
		double step = (s.halfTo - s.half) * slide;
		if (step > 0.45)
			step = 0.45;
		else if (step < -1.5)
			step = -1.5;
		s.half += step;
		double d = s.half * (1.0 + wander);
		if (d < 4.0)
			d = 4.0;
		else if (d > (double) (size - 6))
			d = (double) (size - 6);

		// read both ways at once, with what the hand took while each was on its way
		const double pos = (double) w - d;
		const double whole = std::floor(pos);
		const float fr = (float) (pos - whole);
		int i1 = (int) whole;
		if (i1 < 0)
			i1 += size;
		int i0 = i1 - 1, i2 = i1 + 1;
		if (i0 < 0)
			i0 += size;
		if (i2 >= size)
			i2 -= size;
		int i3 = i2 + 1;
		if (i3 >= size)
			i3 -= size;
		const float c0 = -fr * (fr - 1.f) * (fr - 2.f) / 6.f, c1 = (fr + 1.f) * (fr - 1.f) * (fr - 2.f) / 2.f;
		const float c2 = -(fr + 1.f) * fr * (fr - 2.f) / 2.f, c3 = (fr + 1.f) * fr * (fr - 1.f) / 6.f;
		float a = c0 * s.out[(size_t) i0] + c1 * s.out[(size_t) i1] + c2 * s.out[(size_t) i2] + c3 * s.out[(size_t) i3];
		float b = c0 * s.back[(size_t) i0] + c1 * s.back[(size_t) i1] + c2 * s.back[(size_t) i2] + c3 * s.back[(size_t) i3];
		const double since = taken - held[(size_t) i1];
		if (since > 0.0) {
			const float left = since > 40.0 ? 0.f : (float) std::exp(-since);
			a *= left;
			b *= left;
		}

		// the way out, to the pickup
		double x = a;
		for (int i = 0; i < SECTIONS; i += 2) {
			const double y = s.a2[i] * x + s.z1[i];
			s.z1[i] = s.a1[i] * x - s.a1[i] * y + s.z2[i];
			s.z2[i] = x - s.a2[i] * y;
			x = y;
		}
		const float there = stop(s, (float) x, clash);
		s.heard = there;

		// the way back, and what the trip costs
		x = b;
		for (int i = 1; i < SECTIONS; i += 2) {
			const double y = s.a2[i] * x + s.z1[i];
			s.z1[i] = s.a1[i] * x - s.a1[i] * y + s.z2[i];
			s.z2[i] = x - s.a2[i] * y;
			x = y;
		}
		s.low += s.dampK * ((float) x - s.low);
		const float damped = (float) x - s.dampBy * ((float) x - s.low);
		s.dc += s.highK * (damped - s.dc);
		const float returned = (damped - s.dc) * s.g;

		// the hand is on what is in the filters too
		if (fade < 1.f) {
			for (int i = 0; i < SECTIONS; i++) {
				s.z1[i] *= fade;
				s.z2[i] *= fade;
			}
			s.low *= fade;
			s.dc *= fade;
		}

		// the driver's end
		float blow = s.thrown.going() ? s.thrown.next() : 0.f;
		if (s.ahead == 0 && s.direct.going())
			blow += s.direct.next();
		const float here = stop(s, (wanted ? s.mouth.process(driven) * s.into : 0.f) + returned + blow, clash);
		s.out[(size_t) w] = here;
		s.back[(size_t) w] = there;
		if (s.ahead > 0 && s.direct.going()) {
			int j = w - s.ahead;
			if (j < 0)
				j += size;
			s.out[(size_t) j] += s.direct.next();
		}

		if (s.touching && ++s.free > (int) (0.003f * rate))
			s.touching = false;
		s.reach *= 0.9997f;

		const float heard = s.pickup2.process(s.pickup.process(there)) * s.on;
		const float one = limit(heard);
		out.spring[k] = one;
		sum += heard;
		tankL += panL[k] * heard;
		tankR += panR[k] * heard;
		loudest = std::max(loudest, std::fabs(heard));
	}
	if (++w >= size)
		w = 0;

	fed = sum * share;
	if (!std::isfinite(fed))
		fed = 0.f;

	// how hard they are moving, and what that takes from them
	env += (loudest - env) * (loudest > env ? envUp : envDown);
	if (!(env >= 0.f))
		env = 0.f;
	supply.process(env, env, clampf(c.give, 0.f, 1.f), clampf(c.recover, 0.f, 1.f), rate);

	out.left = limit(dry * tidy(in.left) + wet * share * tankL);
	out.right = limit(dry * tidy(in.right) + wet * share * tankR);
	out.motion = clampf(env, 0.f, 10.f);
	out.clash = clash;
	out.droop = supply.droop();
}

} // namespace scraef
