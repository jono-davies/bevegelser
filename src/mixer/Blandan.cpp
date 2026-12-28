// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Blandan.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace blandan {

namespace {

const float PI = 3.14159265358979323846f;
// How far the tape's speed is off at the top of a wow and of a flutter, as a
// share of the speed. Together they are wowCents().
const float WOW_DEPTH = 0.0125f, FLUTTER_DEPTH = 0.002f;
const float HOLD_SECONDS = 0.006f; // how long every channel is held back while tape is running

inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
inline float clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// 0 up to 1.
inline float uniform(uint32_t& s) {
	s ^= s << 13;
	s ^= s >> 17;
	s ^= s << 5;
	return (float) (s >> 8) * (1.f / 16777216.f);
}

} // namespace

// ---------------------------------------------------------------- the laws

float faderGain(float level) {
	level = clamp01(level);
	if (level <= 0.f)
		return 0.f;
	// (4/3)^2.4094 is 2: 0 dB at three quarters, +6 dB at the top.
	return std::pow(level / 0.75f, 2.4094208f);
}

float sendGain(float send) {
	send = clamp01(send);
	return send * send;
}

void panGains(float pan, bool stereo, float& left, float& right) {
	pan = clamp(pan, -1.f, 1.f);
	if (pan == 0.f) {
		left = right = 1.f;
		return;
	}
	if (stereo) {
		left = pan > 0.f ? std::cos(pan * PI / 2.f) : 1.f;
		right = pan < 0.f ? std::cos(-pan * PI / 2.f) : 1.f;
		return;
	}
	float angle = (pan + 1.f) * PI / 4.f;
	left = 1.41421356f * std::cos(angle);
	right = 1.41421356f * std::sin(angle);
	if (pan >= 1.f)
		left = 0.f;
	if (pan <= -1.f)
		right = 0.f;
}

float lowCutHz(float knob) { return 20.f * std::pow(50.f, clamp01(knob)); }
float highCutHz(float knob) { return 20000.f * std::pow(0.05f, clamp01(knob)); }

float heat(float volts, float amount) {
	float push = 3.f * clamp01(amount);
	if (push <= 0.f)
		return volts;
	return 5.f * std::tanh(push * volts / 5.f) / std::tanh(push);
}

float overload(float volts, float amount) {
	amount = clamp01(amount);
	if (amount <= 0.f)
		return volts;
	float gain = 1.f + 14.f * amount * amount;
	float crushed = 6.f * std::tanh(gain * volts / 6.f);
	volts += amount * (crushed - volts);
	// Straight up to 7 V, then leaning towards a ceiling of 10 V.
	float size = std::fabs(volts);
	if (size > 7.f)
		volts = (volts < 0.f ? -1.f : 1.f) * (7.f + 3.f * std::tanh((size - 7.f) / 3.f));
	return volts;
}

float wowCents() { return 1200.f * std::log2(1.f + WOW_DEPTH + FLUTTER_DEPTH); }
float driftDecibels() { return 3.f; }
float driftPan() { return 0.4f; }

float bleedGain(float bleed) {
	bleed = clamp01(bleed);
	return 0.05f * bleed * bleed; // -26 dB at full
}

// ---------------------------------------------------------------- the parts

void Mixer::Ramp::aim(float target, float most) {
	float move = target - now;
	if (move > most)
		move = most;
	if (move < -most)
		move = -most;
	goal = move == target - now ? target : now + move;
	step = (goal - now) / BLOCK;
	left = BLOCK;
}

void Mixer::Filter::set(float hz, float sampleRate) {
	float g = std::tan(PI * std::min(hz, 0.45f * sampleRate) / sampleRate);
	const float k = 1.41421356f;
	a1 = 1.f / (1.f + g * (g + k));
	a2 = g * a1;
	a3 = g * a2;
}

void Mixer::Filter::run(float x, float& low, float& high) {
	float v3 = x - ic2;
	float v1 = a1 * ic1 + a2 * v3;
	float v2 = ic2 + a2 * ic1 + a3 * v3;
	ic1 = 2.f * v1 - ic1;
	ic2 = 2.f * v2 - ic2;
	low = v2;
	high = x - 1.41421356f * v1 - v2;
}

// Somewhere new to head for every second or few, and two slow stages on the
// way there, so that it never turns a corner. It cannot leave -1 to 1.
float Mixer::Wander::step(float dt, uint32_t& rng) {
	left -= dt;
	if (left <= 0.f) {
		aim = 2.f * uniform(rng) - 1.f;
		left = 1.f + 3.f * uniform(rng);
	}
	float k = 1.f - std::exp(-dt / 0.7f);
	a += k * (aim - a);
	b += k * (a - b);
	return std::tanh(1.8f * b) / 0.9468f; // tanh(1.8)
}

// ---------------------------------------------------------------- the mixer

Mixer::Mixer() {
	setSampleRate(48000.f);
}

void Mixer::setSampleRate(float sampleRate) {
	sr = sampleRate < 8000.f ? 8000.f : sampleRate;
	hold = (int) std::floor(HOLD_SECONDS * sr + 0.5f);
	size = 64;
	while (size < 2 * hold + 16)
		size *= 2;
	for (Strip& s : strips)
		for (int ch = 0; ch < 2; ch++)
			s.tape[ch].assign(size, 0.f);
	shelfRate = 1.f - std::exp(-2.f * PI * 4000.f / sr);
	leakRate = 1.f - std::exp(-2.f * PI * 1500.f / sr);
	duckUp = 1.f - std::exp(-1.f / (0.001f * sr));
	duckDown = 1.f - std::exp(-1.f / (0.15f * sr));
	sagUp = 1.f - std::exp(-1.f / (0.03f * sr));
	sagDown = 1.f - std::exp(-1.f / (0.4f * sr));
	meterKeep = std::exp(-1.f / (0.3f * sr));
	reset();
}

void Mixer::seed(uint32_t seed) {
	seeded = seed ? seed : 1;
	reset();
}

void Mixer::reset() {
	rng = seeded;
	for (int i = 0; i < STRIPS; i++) {
		std::vector<float> tape0, tape1;
		tape0.swap(strips[i].tape[0]);
		tape1.swap(strips[i].tape[1]);
		strips[i] = Strip();
		strips[i].tape[0].swap(tape0);
		strips[i].tape[1].swap(tape1);
		std::fill(strips[i].tape[0].begin(), strips[i].tape[0].end(), 0.f);
		std::fill(strips[i].tape[1].begin(), strips[i].tape[1].end(), 0.f);
		Strip& s = strips[i];
		// Every strip has a transport and a wander of its own.
		s.rng = (seeded ^ (0x9E3779B9u * (uint32_t) (i + 1))) | 1u;
		for (int k = 0; k < 8; k++)
			uniform(s.rng);
		s.wowRate = 0.5f + 1.5f * uniform(s.rng);
		s.flutterRate = 6.f + 6.f * uniform(s.rng);
		s.wowPhase = 2.f * PI * uniform(s.rng);
		s.flutterPhase = 2.f * PI * uniform(s.rng);
	}
	countdown = 0;
	at = 0;
	holding = bleeding = anySolo = started = false;
	held.set(0.f);
	master.set(1.f);
	bleedNow = 0.f;
	duckEnv = sagEnv = sagging = 0.f;
	peak[0] = peak[1] = 0.f;
}

// Four points round where the tape is read, so that a reading between two
// samples does not dull the sound.
float Mixer::read(const std::vector<float>& tape, float delay) const {
	int mask = size - 1;
	int whole = (int) delay;
	float d = delay - (float) whole;
	// The samples whole-1, whole, whole+1 and whole+2 back from the newest.
	float x0 = tape[(at - whole + 1) & mask];
	float x1 = tape[(at - whole) & mask];
	float x2 = tape[(at - whole - 1) & mask];
	float x3 = tape[(at - whole - 2) & mask];
	float c0 = -d * (d - 1.f) * (d - 2.f) / 6.f;
	float c1 = (d + 1.f) * (d - 1.f) * (d - 2.f) / 2.f;
	float c2 = -(d + 1.f) * d * (d - 2.f) / 2.f;
	float c3 = (d + 1.f) * d * (d - 1.f) / 6.f;
	return c0 * x0 + c1 * x1 + c2 * x2 + c3 * x3;
}

void Mixer::control(const Controls& c) {
	const DeskControls& d = c.desk;
	const float dt = BLOCK / sr;
	const float per5ms = BLOCK / (0.005f * sr);
	const float wear = clamp01(d.wear);
	bleedNow = bleedGain(d.bleed);
	bleeding = bleedNow > 0.f;

	anySolo = false;
	bool tapeWanted = false;
	for (int i = 0; i < STRIPS; i++) {
		if (c.strip[i].solo)
			anySolo = true;
		if (c.strip[i].used && clamp01(c.strip[i].wow) * wear > 0.f)
			tapeWanted = true;
	}
	// One tape running holds every channel back alike. Going between held
	// back and not is a fade of a fiftieth of a second.
	if (!tapeWanted && holding && held.now == 0.f && held.goal == 0.f)
		holding = false;
	if (tapeWanted && !holding) {
		for (Strip& s : strips)
			for (int ch = 0; ch < 2; ch++)
				std::fill(s.tape[ch].begin(), s.tape[ch].end(), 0.f);
		holding = true;
		held.set(0.f);
	}
	held.aim(tapeWanted ? 1.f : 0.f, BLOCK / (0.02f * sr));

	for (int i = 0; i < STRIPS; i++) {
		Strip& s = strips[i];
		const StripControls& k = c.strip[i];
		bool active = k.used || bleeding;
		if (!active) {
			if (s.active) {
				s.peak = 0.f;
				s.worn[0] = s.worn[1] = s.leak[0] = s.leak[1] = 0.f;
				s.known = false;
			}
			s.active = s.used = false;
			continue;
		}
		s.active = true;
		s.used = k.used;
		s.stereo = k.used && k.stereo;

		bool lowOn = k.lowCut > 0.f, highOn = k.highCut > 0.f;
		if (lowOn && k.lowCut != s.lowKnob) {
			s.low[0].set(lowCutHz(k.lowCut), sr);
			s.low[1].a1 = s.low[0].a1, s.low[1].a2 = s.low[0].a2, s.low[1].a3 = s.low[0].a3;
			s.lowKnob = k.lowCut;
		}
		if (highOn && k.highCut != s.highKnob) {
			s.high[0].set(highCutHz(k.highCut), sr);
			s.high[1].a1 = s.high[0].a1, s.high[1].a2 = s.high[0].a2, s.high[1].a3 = s.high[0].a3;
			s.highKnob = k.highCut;
		}
		if (lowOn && !s.lowOn)
			s.lowFresh = true;
		if (highOn && !s.highOn)
			s.highFresh = true;
		s.lowOn = lowOn;
		s.highOn = highOn;

		// DRIFT: the level and the place wander, each its own way.
		float level = clamp01(k.level), pan = clamp(k.pan, -1.f, 1.f);
		float sendA = clamp01(k.sendA), sendB = clamp01(k.sendB), vca = clamp01(k.vca);
		float gain = faderGain(level);
		float drift = clamp01(k.drift) * wear;
		float place = pan;
		if (drift > 0.f) {
			s.driftedLevel = s.wanderLevel.step(dt, s.rng);
			s.driftedPan = s.wanderPan.step(dt, s.rng);
			gain *= std::pow(10.f, driftDecibels() * drift * s.driftedLevel / 20.f);
			place = clamp(pan + driftPan() * drift * s.driftedPan, -1.f, 1.f);
		}
		else {
			s.driftedLevel = s.driftedPan = 0.f;
		}

		// DIRT. Scratchy controls: the further one has just been moved, the
		// likelier the wiper loses its track for a moment. And bad contacts:
		// now and then the channel is gone for a moment whatever is done.
		float moved = 0.f;
		if (s.known)
			moved = std::fabs(level - s.lastLevel) + 0.5f * std::fabs(pan - s.lastPan) + std::fabs(sendA - s.lastSendA)
				+ std::fabs(sendB - s.lastSendB) + 0.25f * std::fabs(vca - s.lastVca);
		bool first = !s.known;
		s.known = true;
		s.lastLevel = level, s.lastPan = pan, s.lastSendA = sendA, s.lastSendB = sendB, s.lastVca = vca;
		float dirt = clamp01(k.dirt) * wear;
		s.dirtNow = dirt;
		float contact = 1.f;
		if (dirt > 0.f) {
			if (s.cutLeft > 0.f)
				s.cutLeft -= BLOCK;
			else if (uniform(s.rng) < 1.5f * dirt * dirt * dt) {
				float r = uniform(s.rng);
				s.cutLeft = sr * (0.005f + 0.075f * r * r);
			}
			if (s.scratchLeft > 0.f)
				s.scratchLeft -= BLOCK;
			else if (moved > 0.f && uniform(s.rng) < std::min(1.f, 60.f * dirt * moved)) {
				s.scratchLeft = sr * (0.0003f + 0.0017f * uniform(s.rng));
				s.scratchGain = 0.6f * uniform(s.rng);
			}
			if (s.cutLeft > 0.f)
				contact = 0.f;
			else if (s.scratchLeft > 0.f)
				contact = s.scratchGain;
			s.scratchNoise = s.scratchLeft > 0.f ? 0.2f * dirt : 0.f;
		}
		else {
			s.cutLeft = s.scratchLeft = s.scratchNoise = 0.f;
		}

		float gate = (k.mute || (anySolo && !k.solo)) ? 0.f : 1.f;
		float left, right;
		panGains(place, s.stereo, left, right);
		if (first) {
			// Nothing fades in when a cable is plugged: it is where it is set.
			s.lev.set(gain), s.gate.set(gate), s.pl.set(left), s.pr.set(right);
			s.sa.set(sendGain(sendA)), s.sb.set(sendGain(sendB)), s.contact.set(contact);
			s.delay.set((float) hold);
		}
		s.lev.aim(gain, 2.5f * per5ms);
		s.gate.aim(gate, per5ms);
		s.pl.aim(left, 1.5f * per5ms);
		s.pr.aim(right, 1.5f * per5ms);
		s.sa.aim(sendGain(sendA), per5ms);
		s.sb.aim(sendGain(sendB), per5ms);
		s.contact.aim(contact, 1.f);

		// WOW: the tape's speed swings slowly and shivers quickly, and what
		// was put on it comes back a little early or late.
		float wow = clamp01(k.wow) * wear;
		float most = dt / 0.2f;
		s.wowNow += clamp(wow - s.wowNow, -most, most);
		if (holding) {
			s.wowPhase += 2.f * PI * s.wowRate * dt;
			s.flutterPhase += 2.f * PI * s.flutterRate * dt;
			if (s.wowPhase > 2.f * PI)
				s.wowPhase -= 2.f * PI;
			if (s.flutterPhase > 2.f * PI)
				s.flutterPhase -= 2.f * PI;
			float seconds = s.wowNow * (WOW_DEPTH / (2.f * PI * s.wowRate) * std::cos(s.wowPhase)
				+ FLUTTER_DEPTH / (2.f * PI * s.flutterRate) * std::cos(s.flutterPhase));
			s.delay.aim((float) hold + seconds * sr, 1e9f);
		}
		else {
			s.delay.set((float) hold);
		}

		s.heatNow = clamp01(k.heat) * wear;
	}

	float gain = faderGain(d.master);
	if (!started)
		master.set(gain);
	started = true;
	master.aim(gain, 2.5f * per5ms);
}

void Mixer::process(const Controls& c, Frame& f) {
	if (countdown <= 0) {
		control(c);
		countdown = BLOCK;
	}
	countdown--;
	const DeskControls& d = c.desk;
	const int mask = size - 1;
	float heldNow = held.tick();
	if (holding)
		at = (at + 1) & mask;

	// What each strip's wear makes of what comes into it.
	for (int i = 0; i < STRIPS; i++) {
		Strip& s = strips[i];
		if (!s.active)
			continue;
		float contact = s.contact.tick();
		float delay = s.delay.tick();
		if (!s.used) {
			s.worn[0] = s.worn[1] = s.leak[0] = s.leak[1] = 0.f;
			continue;
		}
		int channels = s.stereo ? 2 : 1;
		for (int ch = 0; ch < channels; ch++) {
			float x = f.in[i][ch];
			if (!std::isfinite(x))
				x = 0.f;
			x = clamp(x, -100.f, 100.f);
			if (s.lowOn) {
				if (s.lowFresh)
					s.low[ch].ic1 = s.low[ch].ic2 = 0.f;
				float low, high;
				s.low[ch].run(x, low, high);
				x = high;
			}
			if (s.highOn) {
				if (s.highFresh)
					s.high[ch].ic1 = 0.f, s.high[ch].ic2 = x; // so that it starts where the sound is
				float low, high;
				s.high[ch].run(x, low, high);
				x = low;
			}
			if (holding) {
				s.tape[ch][at] = x;
				float back = s.wowNow > 0.f ? read(s.tape[ch], delay) : s.tape[ch][(at - hold) & mask];
				x = heldNow >= 1.f ? back : x + heldNow * (back - x);
			}
			if (s.heatNow > 0.f) {
				// Tape: pushed towards its ceiling, some of the top lost, a little hiss.
				x = heat(x, s.heatNow);
				s.shelf[ch] += shelfRate * (x - s.shelf[ch]);
				x -= 0.7f * s.heatNow * (x - s.shelf[ch]);
				x += 0.02f * s.heatNow * s.heatNow * (2.f * uniform(s.rng) - 1.f);
			}
			if (s.dirtNow > 0.f) {
				x *= contact;
				if (s.scratchNoise > 0.f)
					x += s.scratchNoise * (1.f - contact) * (2.f * uniform(s.rng) - 1.f);
			}
			s.worn[ch] = x;
			if (bleeding) {
				// What leaks is the top of the sound.
				s.leakState[ch] += leakRate * (x - s.leakState[ch]);
				s.leak[ch] = x - s.leakState[ch];
			}
		}
		s.lowFresh = s.highFresh = false;
		if (channels == 1) {
			s.worn[1] = s.worn[0];
			s.leak[1] = s.leak[0];
		}
	}

	// Each strip, with what leaks into it from either side, through its
	// fader to its place in the mix and to the sends.
	float rest[2] = {0.f, 0.f}, key[2] = {0.f, 0.f};
	float sends[2][2] = {{0.f, 0.f}, {0.f, 0.f}};
	if (f.tap)
		std::memset(f.stems, 0, sizeof f.stems);
	for (int i = 0; i < STRIPS; i++) {
		Strip& s = strips[i];
		if (!s.active)
			continue;
		float w0 = s.worn[0], w1 = s.worn[1];
		if (bleeding) {
			if (i > 0) {
				w0 += bleedNow * strips[i - 1].leak[0];
				w1 += bleedNow * strips[i - 1].leak[1];
			}
			if (i < STRIPS - 1) {
				w0 += bleedNow * strips[i + 1].leak[0];
				w1 += bleedNow * strips[i + 1].leak[1];
			}
		}
		float gate = s.gate.tick();
		float lev = s.lev.tick() * clamp01(c.strip[i].vca);
		float pl = s.pl.tick(), pr = s.pr.tick(), sa = s.sa.tick(), sb = s.sb.tick();
		float p0 = w0 * lev * gate, p1 = w1 * lev * gate;
		float size = std::max(std::fabs(p0), std::fabs(p1));
		s.peak = size > s.peak ? size : s.peak * meterKeep;
		float l = p0 * pl, r = p1 * pr;
		if (f.tap) {
			f.stems[i][0] = l;
			f.stems[i][1] = r;
		}
		if (i == d.key) {
			key[0] += l;
			key[1] += r;
		}
		else {
			rest[0] += l;
			rest[1] += r;
		}
		if (sa > 0.f) {
			sends[0][0] += sa * (d.preA ? w0 * gate * pl : l);
			sends[0][1] += sa * (d.preA ? w1 * gate * pr : r);
		}
		if (sb > 0.f) {
			sends[1][0] += sb * (d.preB ? w0 * gate * pl : l);
			sends[1][1] += sb * (d.preB ? w1 * gate * pr : r);
		}
	}

	// The desk.
	float back[2] = {clamp01(d.returnA), clamp01(d.returnB)};
	for (int which = 0; which < 2; which++) {
		for (int side = 0; side < 2; side++) {
			float x = f.returns[which][side];
			if (!std::isfinite(x))
				x = 0.f;
			x = back[which] * clamp(x, -100.f, 100.f);
			rest[side] += x;
			f.returnStems[which][side] = x;
		}
	}
	// DUCK: everything else dips under the strip chosen.
	float ducked = 1.f, sagged = 1.f;
	if (d.duck > 0.f && d.key >= 0 && d.key < STRIPS) {
		float size = std::max(std::fabs(key[0]), std::fabs(key[1]));
		duckEnv += (size > duckEnv ? duckUp : duckDown) * (size - duckEnv);
		float g = 1.f - clamp01(d.duck) * std::min(1.f, duckEnv / 5.f);
		rest[0] *= g;
		rest[1] *= g;
		ducked = g;
	}
	else {
		duckEnv = 0.f;
	}
	float out[2] = {rest[0] + key[0], rest[1] + key[1]};
	// SAG: the supply gives way under a loud mix, and comes back slowly.
	if (d.sag > 0.f) {
		float load = (out[0] * out[0] + out[1] * out[1]) / 50.f;
		sagEnv += (load > sagEnv ? sagUp : sagDown) * (load - sagEnv);
		sagging = clamp01(d.sag) * sagEnv / (sagEnv + 1.f);
		float g = 1.f - 0.7f * sagging;
		out[0] *= g;
		out[1] *= g;
		sagged = g;
	}
	else {
		sagEnv = sagging = 0.f;
	}
	float m = master.tick() * clamp01(d.masterOpen);
	if (f.tap) {
		// A strip with nothing in it still passes what BLEED leaks into it.
		// That is its neighbour's sound, so it goes with the neighbour.
		for (int i = 0; i < STRIPS; i++) {
			if (strips[i].used || (f.stems[i][0] == 0.f && f.stems[i][1] == 0.f))
				continue;
			int to = i > 0 && strips[i - 1].used ? i - 1 : i + 1;
			if (to < STRIPS && strips[to].used) {
				f.stems[to][0] += f.stems[i][0] * (to == d.key ? ducked : 1.f) / (i == d.key ? ducked > 0.f ? ducked : 1.f : 1.f);
				f.stems[to][1] += f.stems[i][1] * (to == d.key ? ducked : 1.f) / (i == d.key ? ducked > 0.f ? ducked : 1.f : 1.f);
				f.stems[i][0] = f.stems[i][1] = 0.f;
			}
		}
		// The same levels on each strip and return as on the mix they make.
		for (int i = 0; i < STRIPS; i++) {
			float g = (i == d.key ? 1.f : ducked) * sagged * m;
			f.stems[i][0] *= g;
			f.stems[i][1] *= g;
		}
		for (int which = 0; which < 2; which++) {
			f.returnStems[which][0] *= ducked * sagged * m;
			f.returnStems[which][1] *= ducked * sagged * m;
		}
	}
	for (int side = 0; side < 2; side++) {
		float x = out[side];
		if (d.overload > 0.f)
			x = overload(x, d.overload);
		x *= m;
		if (!std::isfinite(x))
			x = 0.f;
		x = clamp(x, -CEILING, CEILING);
		f.out[side] = x;
		float size = std::fabs(x);
		peak[side] = size > peak[side] ? size : peak[side] * meterKeep;
		for (int which = 0; which < 2; which++) {
			float v = sends[which][side];
			f.sends[which][side] = std::isfinite(v) ? clamp(v, -CEILING, CEILING) : 0.f;
		}
	}
}

// ---------------------------------------------------------------- scenes

Mix::Mix() {
	for (int i = 0; i < STRIPS; i++) {
		for (int k = 0; k < SCENE_VALUES; k++)
			v[i][k] = 0.f;
		v[i][V_LEVEL] = 0.75f;
	}
}

void Scenes::reset() {
	for (Mix& m : scene)
		m = Mix();
	last = -1.f;
	left = 0.f;
	moving = false;
}

Mix Scenes::at(float position) const {
	position = clamp(position, 0.f, (float) (SCENES - 1));
	int first = (int) position;
	if (first >= SCENES - 1)
		return scene[SCENES - 1];
	float share = position - (float) first;
	if (share <= 0.f)
		return scene[first];
	Mix m;
	for (int i = 0; i < STRIPS; i++)
		for (int k = 0; k < SCENE_VALUES; k++)
			m.v[i][k] = scene[first].v[i][k] + share * (scene[first + 1].v[i][k] - scene[first].v[i][k]);
	return m;
}

bool Scenes::follow(float position, float glide, float dt, Mix& now) {
	position = clamp(position, 0.f, (float) (SCENES - 1));
	if (last < 0.f) {
		last = position; // where it was when the patch was opened: nothing moves
		return false;
	}
	if (std::fabs(position - last) > 1e-3f) { // a thousandth of a scene: a steady voltage is not taken for a moving one
		last = position;
		target = at(position);
		if (!moving)
			shadow = now;
		left = glide > 0.f ? glide : 0.f;
		moving = true;
	}
	if (!moving)
		return false;
	bool there = left <= dt;
	float share = there ? 1.f : dt / left;
	left -= dt;
	for (int i = 0; i < STRIPS; i++) {
		for (int k = 0; k < SCENE_VALUES; k++) {
			shadow.v[i][k] = there ? target.v[i][k] : shadow.v[i][k] + share * (target.v[i][k] - shadow.v[i][k]);
			now.v[i][k] = shadow.v[i][k];
		}
		now.v[i][V_MUTE] = shadow.v[i][V_MUTE] >= 0.5f ? 1.f : 0.f;
	}
	if (there)
		moving = false;
	return true;
}

} // namespace blandan
