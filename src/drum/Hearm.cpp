// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Hearm.hpp"
#include <algorithm>

namespace hearm {

namespace {

const float PI = 3.14159265358979f;
const float TWO_PI = 6.28318530717959f;
const float ATTACK_SECONDS = 0.001f;
const float SILENT = 1e-4f; // -80 dB: the hit is over

// The six squares of the hat, as multiples of the lowest (the TR-808 cymbal's tuning).
const float HAT_RATIO[6] = {1.f, 1.4827f, 1.8003f, 2.5460f, 2.6303f, 3.8967f};
// The snare's second drum mode, and the metal voice's second pair.
const float SNARE_MODE = 1.59f;
const float METAL_PAIR = 1.483f;

float clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }

// The factor that takes a level down by 60 dB over `seconds`.
float fallPerSample(float seconds, float sampleRate) {
	return std::exp(-6.9078f / (std::max(seconds, 1e-4f) * sampleRate));
}

float wrap(float phase) {
	return phase - std::floor(phase);
}

// Bends over smoothly and never passes 1: what keeps a fed-back effect from running away.
float soft(float x) {
	x = x < -3.f ? -3.f : (x > 3.f ? 3.f : x);
	return x * (27.f + x * x) / (27.f + 9.f * x * x);
}

// Smooths the corners of a square so it does not alias.
float blep(float t, float dt) {
	if (t < dt) {
		t /= dt;
		return t + t - t * t - 1.f;
	}
	if (t > 1.f - dt) {
		t = (t - 1.f) / dt;
		return t * t + t + t + 1.f;
	}
	return 0.f;
}

float square(float phase, float dt) {
	if (dt >= 0.5f)
		return 0.f;
	return (phase < 0.5f ? 1.f : -1.f) + blep(phase, dt) - blep(wrap(phase + 0.5f), dt);
}

} // namespace

const char* voiceName(int kind) {
	static const char* const names[NUM_VOICES] = {"Kick", "Snare", "Hat", "Metal"};
	return kind >= 0 && kind < NUM_VOICES ? names[kind] : "";
}

const char* controlName(int kind, int control) {
	static const char* const names[NUM_VOICES][3] = {
		{"Bend", "Snap", "Shape"},
		{"Noise", "Tone", "Clap"},
		{"Warp", "Filter", "Reso"},
		{"Ratio", "FM", "Ring"},
	};
	return kind >= 0 && kind < NUM_VOICES && control >= 0 && control < 3 ? names[kind][control] : "";
}

float baseHz(int kind) {
	static const float hz[NUM_VOICES] = {50.f, 180.f, 205.3f, 330.f};
	return kind >= 0 && kind < NUM_VOICES ? hz[kind] : 0.f;
}

float decaySeconds(int kind, float decay) {
	static const float lo[NUM_VOICES] = {0.05f, 0.03f, 0.015f, 0.03f};
	static const float hi[NUM_VOICES] = {4.f, 3.f, 3.f, 6.f};
	if (kind < 0 || kind >= NUM_VOICES)
		return 0.f;
	return lo[kind] * std::pow(hi[kind] / lo[kind], clamp01(decay));
}

float kickBendOctaves(float bend) { return 5.f * clamp01(bend); }
float kickSnapSeconds(float snap) { return 0.008f * std::pow(100.f, clamp01(snap)); }
float snareToneHz(float tone) { return 300.f * std::pow(32.f, clamp01(tone)); }
float hatFilterHz(float filter) { return 200.f * std::pow(60.f, clamp01(filter)); }
float metalRatio(float ratio) { return 0.5f * std::pow(16.f, clamp01(ratio)); }
float rustRate(float rust) { return 32000.f * std::pow(2.f, -6.5f * clamp01(rust)); }
float rustBits(float rust) { return 14.f - 9.f * clamp01(rust); }
float ageHz(float age) { return 20000.f * std::pow(1500.f / 20000.f, clamp01(age)); }
float levelVolts(float level) {
	level = clamp01(level);
	return 8.f * level * level;
}

// ---------------------------------------------------------------- filter

void Svf::set(float hz, float q, float sampleRate) {
	if (hz == setHz && q == setQ && sampleRate == setRate)
		return;
	setHz = hz;
	setQ = q;
	setRate = sampleRate;
	float f = std::min(std::max(hz, 10.f), 0.45f * sampleRate);
	g = std::tan(PI * f / sampleRate);
	k = 1.f / std::max(q, 0.3f);
	a1 = 1.f / (1.f + g * (g + k));
	a2 = g * a1;
	a3 = g * a2;
}

void Svf::process(float x) {
	float v3 = x - ic2;
	float v1 = a1 * ic1 + a2 * v3;
	float v2 = ic2 + a2 * ic1 + a3 * v3;
	ic1 = 2.f * v1 - ic1;
	ic2 = 2.f * v2 - ic2;
	low = v2;
	band = v1;
	high = x - k * v1 - v2;
}

// ---------------------------------------------------------------- damage

float Damage::overdrive(float x, float drive) {
	if (drive <= 0.f)
		return x;
	drive = clamp01(drive);
	// Lopsided, like an input stage pushed past what it was built for: one
	// side flattens sooner than the other.
	float gain = 1.f + 30.f * drive * drive;
	float lean = std::tanh(0.2f * drive);
	float shaped = (std::tanh(gain * x + 0.2f * drive) - lean) / (1.f + lean);
	float wet = std::min(1.f, drive * 8.f); // the first eighth of the knob fades it in
	return x + wet * (shaped - x);
}

void Damage::reset() {
	hold = 0.f;
	phase = 1.f;
	if (!used)
		return;
	used = false;
	for (float& v : line)
		v = 0.f;
	for (int i = 0; i < 4; i++)
		was[i] = gave[i] = 0.f;
	fed = 0.f;
	at = 0;
	dull[0] = dull[1] = loud = 0.f;
}

float Damage::read(float samples) const {
	float back = std::min(std::max(samples, 1.f), (float) (LINE - 2));
	int whole = (int) back;
	float part = back - whole;
	const float a = line[(at - whole) & (LINE - 1)], b = line[(at - whole - 1) & (LINE - 1)];
	return a + part * (b - a);
}

const char* effectName(int effect) {
	static const char* const names[NUM_EFFECTS] = {"Rust", "Chorus", "Flange", "Phase", "Age"};
	return effect >= 0 && effect < NUM_EFFECTS ? names[effect] : "";
}

float Damage::process(float x, float drive, float rust, float sampleRate, int effect) {
	x = overdrive(x, drive);
	if (rust <= 0.f) {
		phase = 1.f;
		hold = x;
		return x;
	}
	if (effect == AGE) {
		const float a = clamp01(rust);
		if (rust != agedAt || sampleRate != agedRate) {
			agedAt = rust;
			agedRate = sampleRate;
			dullKeep = std::exp(-TWO_PI * std::min(ageHz(a), 0.45f * sampleRate) / sampleRate);
			loudUp = 1.f - std::exp(-1.f / (0.002f * sampleRate));
			loudDown = 1.f - std::exp(-1.f / (0.08f * sampleRate));
		}
		// The tape: a soft ceiling, which the sound leans on harder as the knob goes up.
		// (With the knob barely up the ceiling is hardly there, and the sound passes as it came.)
		const float push = std::max(0.02f, 2.f * a);
		const float taped = std::tanh(push * x) / std::tanh(push);
		// Its speed wavers, slowly and with a quicker flutter on top: the whole
		// sound goes through a short delay whose length moves. The tape runs
		// only while there is sound on it, so each hit meets the waver somewhere new.
		drift += 1.f / sampleRate;
		if (drift > 1000.f)
			drift -= 1000.f;
		const float waver = 0.003f * std::sin(TWO_PI * 1.1f * drift) + 0.0003f * std::sin(TWO_PI * 7.3f * drift);
		line[at] = taped;
		float y = read(a * (0.004f + waver) * sampleRate);
		at = (at + 1) & (LINE - 1);
		used = true;
		// the top comes off
		dull[0] = y + dullKeep * (dull[0] - y);
		dull[1] = dull[0] + dullKeep * (dull[1] - dull[0]);
		// and hiss, which comes up with the sound and dies with it
		const float size = std::fabs(x);
		loud += (size - loud) * (size > loud ? loudUp : loudDown);
		hiss = hiss * 1664525u + 1013904223u;
		const float noise = (hiss >> 8) * (2.f / 16777216.f) - 1.f;
		return dull[1] + 0.08f * a * std::min(1.f, 3.f * loud) * noise;
	}
	if (effect != RUSTS) {
		const float a = clamp01(rust);
		// Where the sweep has got to. Worked out every so often and ramped
		// between, so that nothing steps.
		if (count <= 0) {
			float want[2] = {tap[0], tap[1]}, wantTurn = turn;
			if (effect == CHORUS) {
				// two short delays wandering a few milliseconds apart
				want[0] = (0.012f + 0.004f * a * std::sin(TWO_PI * 0.8f * sweep)) * sampleRate;
				want[1] = (0.017f + 0.005f * a * std::sin(TWO_PI * 1.3f * sweep + 2.1f)) * sampleRate;
			}
			else if (effect == FLANGE) {
				// one very short delay, from nearly nothing out and back
				want[0] = (0.0004f + (0.001f + 0.0036f * a) * (0.5f - 0.5f * std::cos(TWO_PI * 1.1f * sweep))) * sampleRate;
			}
			else {
				// the stages' turning point, from 250 Hz up as far as four octaves
				float hz = 250.f * std::pow(2.f, (1.f + 3.f * a) * (0.5f - 0.5f * std::cos(TWO_PI * 0.7f * sweep)));
				float t = std::tan(PI * std::min(hz, 0.45f * sampleRate) / sampleRate);
				wantTurn = (t - 1.f) / (t + 1.f);
			}
			if (!used) { // nothing to ramp from
				tap[0] = want[0];
				tap[1] = want[1];
				turn = wantTurn;
			}
			for (int i = 0; i < 2; i++)
				tapStep[i] = (want[i] - tap[i]) / EVERY;
			turnStep = (wantTurn - turn) / EVERY;
			count = EVERY;
		}
		count--;
		tap[0] += tapStep[0];
		tap[1] += tapStep[1];
		turn += turnStep;
		sweep += 1.f / sampleRate;
		used = true;
		float wet;
		if (effect == CHORUS) {
			wet = 0.5f * (read(tap[0]) + read(tap[1]));
			line[at] = x;
		}
		else if (effect == FLANGE) {
			wet = read(tap[0]);
			line[at] = soft(x + 0.75f * a * wet);
		}
		else {
			float y = soft(x + 0.7f * a * fed);
			for (int i = 0; i < 4; i++) {
				float out = turn * y + was[i] - turn * gave[i];
				was[i] = y;
				gave[i] = out;
				y = out;
			}
			fed = wet = soft(y); // four stages can throw a peak well past what went in
			line[at] = 0.f;
		}
		at = (at + 1) & (LINE - 1);
		// The dry sound stays whole and the effect comes up beside it; the sum is brought back within the voice's level.
		return (x + a * wet) / (1.f + 0.5f * a);
	}
	// A sampler played far below its rate: each value is held with nothing
	// smoothing the steps, and kept to a few bits.
	phase += rustRate(rust) / sampleRate;
	if (phase >= 1.f) {
		phase -= std::floor(phase);
		float steps = std::pow(2.f, rustBits(rust) - 1.f);
		hold = std::floor(x * steps + 0.5f) / steps;
	}
	return hold;
}

// ---------------------------------------------------------------- voice

void Voice::reset() {
	env = bodyEnv = bend = 0.f;
	rising = false;
	accent = 1.f;
	age = 0.f;
	clapGap = 0.f;
	for (float& p : phase)
		p = 0.f;
	held = holdPhase = 0.f;
	filter.reset();
	filter2.reset();
	inFilter.reset();
	inFilter2.reset();
	clickFilter.reset();
	filtering = false;
	clickEnv = 0.f;
	holding = choking = false;
	raw = tail = 0.f;
	damage.reset();
}

void Voice::choke() {
	if (rising || env > 0.f)
		choking = true;
}

float fmCycles(float fm) { return 2.f * clamp01(fm) * clamp01(fm); }
float voiceFilterHz(float filter) { return 60.f * std::pow(20000.f / 60.f, clamp01(filter)); }
float clickSeconds(float click) { return 0.005f * std::pow(30.f, clamp01(click)); }

void Voice::trigger(float acc, const Settings& s) {
	accent = clamp01(acc);
	rising = true;
	choking = false;
	holding = s.hold; // until the trigger is seen to be low
	tail = 0.f;
	clickEnv = 1.f;
	clickCount = 0;
	damage.restart();
	age = 0.f;
	bend = 1.f;
	bodyEnv = 1.f;
	// Every hit starts its oscillators from the same place, so hits match.
	if (kind == KICK || kind == SNARE || kind == METAL)
		for (float& p : phase)
			p = 0.f;
	clapGap = 0.f;
	if (kind == SNARE && s.c > 0.02f)
		clapGap = 0.004f + 0.022f * clamp01(s.c);
}

float Voice::source(const Settings& s, float sampleRate, const Feed& f) {
	const float dt = 1.f / sampleRate;
	// FM: a neighbour's sound pushes every oscillator's phase forward and back by `pm` cycles.
	const float pm = s.fm > 0.f ? fmCycles(s.fm) * std::min(std::max(f.bend, -1.5f), 1.5f) : 0.f;
	const float tune = std::pow(2.f, s.tune);
	const float in = f.plugged ? f.in : 0.f;
	switch (kind) {
		case KICK: {
			bend *= fallPerSample(kickSnapSeconds(s.b), sampleRate);
			float hz = baseHz(KICK) * tune * std::pow(2.f, kickBendOctaves(s.a) * bend);
			phase[0] = wrap(phase[0] + std::min(hz * dt, 0.5f));
			float x = std::sin(TWO_PI * (phase[0] + pm));
			float c = clamp01(s.c);
			if (c > 0.f) {
				float gain = 1.f + 30.f * c * c;
				x = std::tanh(gain * x) / std::tanh(gain);
			}
			if (!s.own)
				x = 0.f;
			return (x + in) * env;
		}
		case SNARE: {
			float a = clamp01(s.a), c = clamp01(s.c);
			// The body: two drum modes with a short drop in pitch, gone sooner than the noise.
			bend *= fallPerSample(0.03f, sampleRate);
			bodyEnv *= fallPerSample(0.6f * decaySeconds(SNARE, s.decay), sampleRate);
			float hz = baseHz(SNARE) * tune * std::pow(2.f, 0.6f * bend);
			phase[0] = wrap(phase[0] + std::min(hz * dt, 0.5f));
			phase[1] = wrap(phase[1] + std::min(hz * SNARE_MODE * dt, 0.5f));
			float body = (0.65f * std::sin(TWO_PI * (phase[0] + pm)) + 0.35f * std::sin(TWO_PI * (phase[1] + pm))) * bodyEnv;
			// The noise: a band around TONE, with some of what lies above it.
			filter.set(snareToneHz(s.b), 0.8f, sampleRate);
			filter2.set(snareToneHz(s.b), 0.8f, sampleRate);
			filter.process(rng.bipolar());
			filter2.process(filter.band);
			float noise = 2.6f * filter2.band;
			// CLAP: three short bursts before the hit proper.
			float burst = 1.f;
			if (clapGap > 0.f && age < 3.f * clapGap)
				burst = std::exp(-std::fmod(age, clapGap) / (0.3f * clapGap));
			noise *= burst;
			// The noise follows the hit's envelope; the body has its own, and shares only the attack.
			float out = (1.f - a) * (1.f - 0.8f * c) * body * (rising ? env : 1.f) + a * noise * env;
			if (!s.own)
				out = 0.f;
			if (f.plugged) {
				// A sound from outside goes through the same band as the noise, at a level NOISE does not set.
				inFilter.set(snareToneHz(s.b), 0.8f, sampleRate);
				inFilter2.set(snareToneHz(s.b), 0.8f, sampleRate);
				inFilter.process(in);
				inFilter2.process(inFilter.band);
				out += 1.56f * inFilter2.band * burst * env; // two bands of this width pass their centre at 0.64
			}
			return out;
		}
		case HAT: {
			float a = clamp01(s.a);
			float low = baseHz(HAT) * tune;
			float cluster = 0.f;
			for (int i = 0; i < 6; i++) {
				float step = low * HAT_RATIO[i] * dt;
				phase[i] = wrap(phase[i] + std::min(step, 0.5f));
				cluster += square(pm != 0.f ? wrap(phase[i] + pm) : phase[i], step);
			}
			cluster *= 0.33f;
			// Noise that is only renewed so many times a second: tuned low, it turns coarse and pitched.
			holdPhase += 60.f * low * dt;
			if (holdPhase >= 1.f) {
				holdPhase -= std::floor(holdPhase);
				held = rng.bipolar();
			}
			float x = std::cos(0.5f * PI * a) * held + std::sin(0.5f * PI * a) * cluster;
			if (!s.own)
				x = 0.f;
			x += in;
			float q = 0.6f + 14.f * clamp01(s.c) * clamp01(s.c);
			filter.set(hatFilterHz(s.b), q, sampleRate);
			filter.process(x);
			// Resonance rings louder than what feeds it; hold it to a sane size.
			return std::tanh(1.6f * filter.high) * env;
		}
		case METAL: {
			float hz = baseHz(METAL) * tune;
			float ratio = metalRatio(s.a);
			float fm = clamp01(s.b), ring = clamp01(s.c);
			// The second oscillator bends the first most at the strike, less as it dies away.
			float index = 9.f * fm * fm * (0.25f + 0.75f * env);
			float out = 0.f;
			for (int pair = 0; pair < 2; pair++) {
				float carrier = hz * (pair ? METAL_PAIR : 1.f);
				float modulator = carrier * ratio * (pair ? 1.07f : 1.f);
				float* p = &phase[2 * pair];
				p[0] = wrap(p[0] + std::min(carrier * dt, 0.5f));
				p[1] = wrap(p[1] + std::min(modulator * dt, 0.5f));
				float b = std::sin(TWO_PI * p[1]);
				float a = std::sin(TWO_PI * (p[0] + pm) + index * b);
				out += (pair ? 0.6f : 1.f) * ((1.f - ring) * a + ring * a * b);
			}
			out *= 1.f / 1.6f;
			if (!s.own)
				out = 0.f;
			return (out + in) * env;
		}
	}
	return 0.f;
}

float Voice::process(const Settings& s, float sampleRate, const Feed& f) {
	if (!sounding()) {
		damage.reset();
		raw = 0.f;
		return 0.f;
	}
	const float dt = 1.f / sampleRate;
	if (!(s.hold && f.gate))
		holding = false;
	// Half of the accent (in dB) lands before the damage and half after, so a
	// soft hit is both cleaner and quieter, however hard the voice is driven.
	float half = std::sqrt(accent);
	float x = 0.f;
	if (rising || env > 0.f) {
		if (choking) {
			if (sampleRate != shutRate) {
				shutRate = sampleRate;
				shut = std::pow(SILENT, dt / CHOKE_SECONDS);
			}
			rising = false;
			env *= shut;
			bodyEnv *= shut;
		}
		else if (rising) {
			env += dt / ATTACK_SECONDS;
			if (env >= 1.f) {
				env = 1.f;
				rising = false;
			}
		}
		else if (holding) {
			// HOLD: it stays up until the trigger lets go
		}
		else if (!(kind == SNARE && clapGap > 0.f && age < 3.f * clapGap)) { // a clap holds until its bursts are done
			if (s.decay != setDecay || sampleRate != setRate) {
				setDecay = s.decay;
				setRate = sampleRate;
				fall = fallPerSample(decaySeconds(kind, s.decay), sampleRate);
			}
			env *= fall;
		}
		if (!rising && env < SILENT) {
			// the hit is over; an effect with a memory rings on a little
			env = 0.f;
			choking = holding = false;
			filter.reset();
			filter2.reset();
			inFilter.reset();
			inFilter2.reset();
			clickFilter.reset();
			filtering = false;
			tail = s.rust > 0.f ? Damage::tail(s.effect) : 0.f;
			if (tail <= 0.f) {
				damage.reset();
				raw = 0.f;
				return 0.f;
			}
		}
		else {
			x = source(s, sampleRate, f) * half;
			age += dt;
			// FILTER and CLICK: a low-pass that the hit throws open, and that falls back to where it rests.
			if (s.filter < 1.f) {
				if (s.click != setClick || sampleRate != clickRate) {
					setClick = s.click;
					clickRate = sampleRate;
					clickFall = std::pow(0.1f, dt / clickSeconds(s.click));
				}
				clickEnv *= clickFall;
				if (clickCount <= 0) {
					clickCount = 8;
					float open = clamp01(s.click) * clickEnv * (0.5f + 0.5f * accent);
					clickFilter.set(voiceFilterHz(s.filter + (1.f - s.filter) * open), 1.1f, sampleRate);
				}
				clickCount--;
				clickFilter.process(x);
				x = clickFilter.low;
				filtering = true;
			}
			else if (filtering) {
				clickFilter.reset();
				filtering = false;
			}
		}
	}
	else {
		tail -= dt;
		if (tail <= 0.f || s.rust <= 0.f || s.effect == RUSTS) {
			tail = 0.f;
			damage.reset();
			raw = 0.f;
			return 0.f;
		}
	}
	raw = x;
	x = damage.process(x, s.drive, s.rust, sampleRate, s.effect);
	return levelVolts(s.level) * half * x;
}

// ---------------------------------------------------------------- the random loop

const char* targetName(int kind, int target) {
	switch (target) {
	case TO_TUNE: return "Tune";
	case TO_DECAY: return "Decay";
	case TO_A: return controlName(kind, 0);
	case TO_B: return controlName(kind, 1);
	case TO_C: return controlName(kind, 2);
	case TO_DRIVE: return "Drive";
	case TO_RUST: return "Rust";
	case TO_LEVEL: return "Level";
	default: return "";
	}
}

int loopLength(int choice) {
	static const int lengths[NUM_LOOP_LENGTHS] = {0, 2, 3, 4, 5, 6, 7, 8, 10, 12, 16, 24, 32};
	return lengths[choice < 0 ? 0 : (choice >= NUM_LOOP_LENGTHS ? NUM_LOOP_LENGTHS - 1 : choice)];
}

void Loop::scramble() {
	for (int i = 0; i < MAX_STEPS; i++) {
		value[i] = rng.bipolar();
		chance[i] = rng.unipolar();
	}
}

bool Loop::hit(int steps, float skip) {
	steps = steps < 0 ? 0 : (steps > MAX_STEPS ? MAX_STEPS : steps);
	if (steps == 0) {
		if (length > 0)
			scramble();
		position = (position + 1) % MAX_STEPS;
		value[position] = rng.bipolar();
		chance[position] = rng.unipolar();
	}
	else {
		for (int i = steps; i < length; i++) {
			value[i] = rng.bipolar();
			chance[i] = rng.unipolar();
		}
		position = (position + 1) % steps;
	}
	length = steps;
	if (chance[position] < skip)
		return false;
	held = value[position];
	return true;
}

Settings pushed(const Settings& s, int target, float amount, float value) {
	amount = clamp01(amount);
	if (amount <= 0.f)
		return s;
	Settings out = s;
	float push = amount * std::min(std::max(value, -1.f), 1.f);
	switch (target) {
	case TO_TUNE: out.tune = s.tune + 2.f * amount * push; break; // finer near the bottom of the knob
	case TO_DECAY: out.decay = clamp01(s.decay + push); break;
	case TO_A: out.a = clamp01(s.a + push); break;
	case TO_B: out.b = clamp01(s.b + push); break;
	case TO_C: out.c = clamp01(s.c + push); break;
	case TO_DRIVE: out.drive = clamp01(s.drive + push); break;
	case TO_RUST: out.rust = clamp01(s.rust + push); break;
	case TO_LEVEL: out.level = clamp01(s.level + push); break;
	default: break;
	}
	return out;
}

// ---------------------------------------------------------------- ducking

float duckSeconds(float recover) { return 0.02f * std::pow(100.f, clamp01(recover)); }

void Duck::hit(float accent) {
	target = clamp01(accent);
	rising = env < target;
}

float Duck::process(float depth, float seconds, float sampleRate) {
	if (rising) {
		// two milliseconds down, so the push itself does not click
		env += 1.f / (0.002f * sampleRate);
		if (env >= target) {
			env = target;
			rising = false;
		}
	}
	else if (env > 0.f) {
		if (seconds != setSeconds || sampleRate != setRate) {
			setSeconds = seconds;
			setRate = sampleRate;
			fall = std::exp(-2.302585f / (std::max(seconds, 1e-3f) * sampleRate)); // to a tenth over `seconds`
		}
		env *= fall;
		if (env < SILENT)
			env = 0.f;
	}
	return 1.f - clamp01(depth) * env;
}

// ---------------------------------------------------------------- faults

float sagCost(int kind) {
	static const float cost[NUM_VOICES] = {0.35f, 0.25f, 0.12f, 0.2f};
	return kind >= 0 && kind < NUM_VOICES ? cost[kind] : 0.f;
}

void Sag::hit(int kind, float accent) {
	drawn = 1.f - (1.f - drawn) * (1.f - sagCost(kind) * clamp01(accent));
}

void Sag::draw(float share) {
	drawn = 1.f - (1.f - drawn) * (1.f - clamp01(share));
}

float Sag::process(float amount, float sampleRate) {
	if (sampleRate != setRate) {
		setRate = sampleRate;
		keep = std::exp(-1.f / (0.4f * sampleRate));         // the supply fills with a time constant of 0.4 s
		slew = 1.f - std::exp(-1.f / (0.004f * sampleRate)); // and a draw is felt over a few milliseconds
	}
	drawn *= keep;
	if (drawn < SILENT)
		drawn = 0.f;
	felt += (drawn - felt) * slew;
	if (drawn == 0.f && felt < SILENT)
		felt = 0.f;
	return clamp01(amount) * clamp01(felt);
}

Settings sagged(const Settings& s, float droop) {
	if (droop <= 0.f)
		return s;
	Settings out = s;
	out.tune = s.tune - droop;
	out.decay = clamp01(s.decay - 0.33f * droop);
	return out;
}

float sagGain(float droop) { return 1.f - 0.6f * clamp01(droop); }

bool Misfire::hit(float amount, float& now) {
	pending = false; // a hit still being kept gives way to the new one
	now = 1.f;
	if (amount <= 0.f || rng.unipolar() >= amount)
		return true;
	switch ((rng.next() >> 8) % 3u) {
		case 0: // late, by 5 to 45 ms
			pending = true;
			wait = 0.005f + 0.04f * rng.unipolar();
			strength = 1.f;
			return false;
		case 1: // twice: a softer hit 20 to 70 ms behind
			pending = true;
			wait = 0.02f + 0.05f * rng.unipolar();
			strength = 0.35f + 0.45f * rng.unipolar();
			return true;
		default: // weak
			now = 0.15f + 0.45f * rng.unipolar();
			return true;
	}
}

bool Misfire::process(float dt, float& then) {
	if (!pending)
		return false;
	wait -= dt;
	if (wait > 0.f)
		return false;
	pending = false;
	then = strength;
	return true;
}

float dropoutEvery(float amount) {
	float a = std::max(clamp01(amount), 0.02f);
	return 0.05f / (a * a); // 50 ms apart at full, 0.2 s at half, seconds apart low down
}

float Dropout::process(float amount, float sampleRate) {
	if (amount <= 0.f) {
		reset();
		return 1.f;
	}
	amount = clamp01(amount);
	const float dt = 1.f / sampleRate;
	bool changed = false;
	if (!open) {
		// The wait is counted in shares of the usual one, so turning the knob is felt at once.
		if (left < 0.f)
			left = -std::log(1.f - rng.unipolar());
		left -= dt / dropoutEvery(amount);
		if (left <= 0.f) {
			open = true;
			left = 0.008f + 0.1f * rng.unipolar() * (0.3f + 0.7f * amount); // 8 ms to 108 ms at full
			changed = true;
		}
	}
	else {
		left -= dt;
		if (left <= 0.f) {
			open = false;
			left = -1.f;
			changed = true;
		}
	}
	if (changed) {
		chatter = 0.001f + 0.004f * rng.unipolar();
		flick = 0.f;
	}
	if (chatter > 0.f) {
		chatter -= dt;
		flick -= dt;
		if (flick <= 0.f) {
			touching = (rng.next() >> 16) & 1u;
			flick = 0.0001f + 0.0005f * rng.unipolar();
		}
		if (chatter <= 0.f)
			touching = !open;
	}
	else
		touching = !open;
	return touching ? 1.f : 0.f;
}

// ---------------------------------------------------------------- the sequencer

int patternFromVolts(float volts) {
	int p = (int) std::floor(volts * NUM_PATTERNS / 10.f);
	return p < 0 ? 0 : (p >= NUM_PATTERNS ? NUM_PATTERNS - 1 : p);
}

void Sequencer::clearAll() {
	for (int p = 0; p < NUM_PATTERNS; p++)
		clear(p);
}

void Sequencer::clear(int p) {
	if (p < 0 || p >= NUM_PATTERNS)
		return;
	for (int k = 0; k < NUM_VOICES; k++)
		for (int i = 0; i < NUM_STEPS; i++) {
			on[p][k][i] = false;
			hits[p][k][i] = 1;
		}
}

void Sequencer::copy(int from, int to) {
	if (from < 0 || from >= NUM_PATTERNS || to < 0 || to >= NUM_PATTERNS || from == to)
		return;
	for (int k = 0; k < NUM_VOICES; k++)
		for (int i = 0; i < NUM_STEPS; i++) {
			on[to][k][i] = on[from][k][i];
			hits[to][k][i] = hits[from][k][i];
		}
}

// Turns the first `length` of a lane's steps round by `by` places: what was at step i is at step i + by.
static void turn(bool* on, unsigned char* hits, int length, int by) {
	if (length < 2 || length > NUM_STEPS)
		return;
	by = ((by % length) + length) % length;
	if (by == 0)
		return;
	bool wasOn[NUM_STEPS];
	unsigned char wasHits[NUM_STEPS];
	for (int i = 0; i < length; i++) {
		wasOn[i] = on[i];
		wasHits[i] = hits[i];
	}
	for (int i = 0; i < length; i++) {
		on[(i + by) % length] = wasOn[i];
		hits[(i + by) % length] = wasHits[i];
	}
}

void Sequencer::shift(int p, int by) {
	if (p < 0 || p >= NUM_PATTERNS)
		return;
	for (int k = 0; k < NUM_VOICES; k++)
		turn(on[p][k], hits[p][k], length[k], by);
}

bool Sequencer::isEmpty(int p) const {
	if (p < 0 || p >= NUM_PATTERNS)
		return false;
	for (int k = 0; k < NUM_VOICES; k++)
		for (int i = 0; i < NUM_STEPS; i++)
			if (on[p][k][i])
				return false;
	return true;
}

int Sequencer::nextEmpty(int from) const {
	if (from < 0 || from >= NUM_PATTERNS)
		return -1;
	for (int n = 1; n < NUM_PATTERNS; n++) {
		int p = (from + n) % NUM_PATTERNS;
		if (isEmpty(p))
			return p;
	}
	return -1;
}

void Sequencer::toggle(int lane, int s) {
	if (lane < 0 || lane >= NUM_VOICES || s < 0 || s >= NUM_STEPS)
		return;
	on[shown()][lane][s] = !on[shown()][lane][s];
}

void Sequencer::setHits(int lane, int s, int n) {
	if (lane < 0 || lane >= NUM_VOICES || s < 0 || s >= NUM_STEPS)
		return;
	n = n < 1 ? 1 : (n > MOST_HITS ? MOST_HITS : n);
	hits[shown()][lane][s] = (unsigned char) n;
	if (n > 1)
		on[shown()][lane][s] = true;
}

int Sequencer::hitsAt(int lane, int s) const {
	if (lane < 0 || lane >= NUM_VOICES || s < 0 || s >= NUM_STEPS)
		return 1;
	return hits[shown()][lane][s];
}

void Sequencer::restart() {
	step = -1;
	count = -1;
	for (int k = 0; k < NUM_VOICES; k++) {
		laneStep[k] = -1;
		skipNext[k] = false;
		struck[k] = -1;
	}
	pattern = 0;
	queued = -1; // and nothing is left waiting its turn
}

void Sequencer::setLength(int lane, int steps) {
	if (lane >= 0 && lane < NUM_VOICES)
		length[lane] = steps < 1 ? 1 : (steps > NUM_STEPS ? NUM_STEPS : steps);
}

void Sequencer::setDivide(int lane, int by) {
	if (lane >= 0 && lane < NUM_VOICES)
		divide[lane] = by < 1 ? 1 : (by > MOST_DIVIDE ? MOST_DIVIDE : by);
}

int Sequencer::upcoming() const {
	const bool first = step < 0 || step == NUM_STEPS - 1; // the next clock starts a pattern
	if (chain)
		return step == NUM_STEPS - 1 ? (pattern + 1) % NUM_PATTERNS : pattern;
	return queued >= 0 && (first || !waitForEnd) ? queued : pattern;
}

int Sequencer::record(int lane, bool later) {
	if (lane < 0 || lane >= NUM_VOICES)
		return -1;
	const int d = divide[lane];
	// The lane's steps are d clocks long. Counting in half clocks, the hit
	// falls in the half that began at 2 * count (+ 1 if later), and the lane
	// step nearest the middle of that half is the one it belongs to.
	const int now = count < 0 ? -1 : count / d;
	const int nearest = count < 0 ? 0 : (2 * count + (later ? 1 : 0) + d) / (2 * d);
	const int s = nearest % length[lane];
	if (nearest > now) {
		// It belongs to a step still to come, which must not then play it again.
		const bool atNext = (count + 1) % d == 0;
		on[atNext ? upcoming() : pattern][lane][s] = true;
		skipNext[lane] = true;
	}
	else
		on[pattern][lane][s] = true;
	return s;
}

void Sequencer::setChain(bool to) {
	if (to == chain)
		return;
	if (to)
		view = pattern;
	else
		pattern = view;
	queued = -1;
	chain = to;
}

void Sequencer::choose(int p) {
	p = p < 0 ? 0 : (p >= NUM_PATTERNS ? NUM_PATTERNS - 1 : p);
	if (chain) {
		view = p;
		return;
	}
	// Mid-pattern it can be made to wait; before the first step or on the last there is nothing to wait for.
	if (p != pattern && waitForEnd && step >= 0 && step < NUM_STEPS - 1) {
		queued = p;
		return;
	}
	pattern = p;
	queued = -1;
}

unsigned Sequencer::clock() {
	bool ended = step == NUM_STEPS - 1;
	step = (step + 1) % NUM_STEPS;
	count = (count + 1) % ROUND;
	if (chain) {
		if (ended)
			pattern = (pattern + 1) % NUM_PATTERNS;
	}
	else if (queued >= 0 && (step == 0 || !waitForEnd)) {
		pattern = queued;
		queued = -1;
	}
	unsigned plays = 0;
	for (int k = 0; k < NUM_VOICES; k++) {
		struck[k] = -1;
		if (count % divide[k])
			continue; // not this lane's clock
		laneStep[k] = (count / divide[k]) % length[k];
		const bool heard = skipNext[k]; // played by hand a moment ago
		skipNext[k] = false;
		struck[k] = 0;
		if (on[pattern][k][laneStep[k]] && !heard) {
			plays |= 1u << k;
			struck[k] = hits[pattern][k][laneStep[k]];
		}
	}
	return plays;
}

// ---- a lane on its own

void Lane::clearAll() {
	for (int p = 0; p < NUM_PATTERNS; p++)
		clear(p);
}

void Lane::clear(int p) {
	if (p < 0 || p >= NUM_PATTERNS)
		return;
	for (int i = 0; i < NUM_STEPS; i++) {
		on[p][i] = false;
		hits[p][i] = 1;
	}
}

void Lane::copy(int from, int to) {
	if (from < 0 || from >= NUM_PATTERNS || to < 0 || to >= NUM_PATTERNS || from == to)
		return;
	for (int i = 0; i < NUM_STEPS; i++) {
		on[to][i] = on[from][i];
		hits[to][i] = hits[from][i];
	}
}

void Lane::plain(int p) {
	if (p < 0 || p >= NUM_PATTERNS)
		return;
	for (int i = 0; i < NUM_STEPS; i++)
		hits[p][i] = 1;
}

void Lane::shift(int p, int by) {
	if (p < 0 || p >= NUM_PATTERNS)
		return;
	turn(on[p], hits[p], length, by);
}

bool Lane::isEmpty(int p) const {
	if (p < 0 || p >= NUM_PATTERNS)
		return false;
	for (int i = 0; i < NUM_STEPS; i++)
		if (on[p][i])
			return false;
	return true;
}

void Lane::toggle(int p, int s) {
	if (p < 0 || p >= NUM_PATTERNS || s < 0 || s >= NUM_STEPS)
		return;
	on[p][s] = !on[p][s];
}

void Lane::setHits(int p, int s, int n) {
	if (p < 0 || p >= NUM_PATTERNS || s < 0 || s >= NUM_STEPS)
		return;
	n = n < 1 ? 1 : (n > Sequencer::MOST_HITS ? Sequencer::MOST_HITS : n);
	hits[p][s] = (unsigned char) n;
	if (n > 1)
		on[p][s] = true;
}

int Lane::hitsAt(int p, int s) const {
	if (p < 0 || p >= NUM_PATTERNS || s < 0 || s >= NUM_STEPS)
		return 1;
	return hits[p][s];
}

void Lane::setLength(int steps) { length = steps < 1 ? 1 : (steps > NUM_STEPS ? NUM_STEPS : steps); }
void Lane::setDivide(int by) { divide = by < 1 ? 1 : (by > Sequencer::MOST_DIVIDE ? Sequencer::MOST_DIVIDE : by); }

int Lane::clock(int count, int pattern) {
	if (count < 0 || pattern < 0 || pattern >= NUM_PATTERNS || count % divide)
		return -1;
	laneStep = (count / divide) % length;
	const bool heard = skipNext;
	skipNext = false;
	return on[pattern][laneStep] && !heard ? hits[pattern][laneStep] : 0;
}

int Lane::record(int count, int pattern, int upcoming, bool later) {
	if (pattern < 0 || pattern >= NUM_PATTERNS || upcoming < 0 || upcoming >= NUM_PATTERNS)
		return -1;
	const int d = divide;
	const int now = count < 0 ? -1 : count / d;
	const int nearest = count < 0 ? 0 : (2 * count + (later ? 1 : 0) + d) / (2 * d);
	const int s = nearest % length;
	if (nearest > now) {
		const bool atNext = (count + 1) % d == 0;
		on[atNext ? upcoming : pattern][s] = true;
		skipNext = true;
	}
	else
		on[pattern][s] = true;
	return s;
}

float stepSeconds(float period, int divide, bool second, float amount) {
	if (period <= 0.f)
		return 0.f;
	divide = divide < 1 ? 1 : divide;
	const float late = 0.5f * clamp01(amount) * period; // how far a second step is held back
	const bool nextSecond = (divide % 2) ? !second : second;
	return divide * period + (nextSecond ? late : 0.f) - (second ? late : 0.f);
}

void Ratchets::reset() {
	for (int k = 0; k < NUM_VOICES; k++) {
		left[k] = 0;
		wait[k] = gap[k] = 0.f;
	}
}

void Ratchets::start(int lane, int hits, float seconds) {
	if (lane < 0 || lane >= NUM_VOICES)
		return;
	left[lane] = 0;
	if (hits < 2 || seconds <= 0.f)
		return;
	const int room = (int) (seconds / LEAST_GAP);
	if (hits > room)
		hits = room;
	if (hits < 2)
		return;
	left[lane] = hits - 1;
	gap[lane] = wait[lane] = seconds / hits;
}

unsigned Ratchets::process(float dt) {
	unsigned due = 0;
	for (int k = 0; k < NUM_VOICES; k++) {
		if (left[k] <= 0)
			continue;
		wait[k] -= dt;
		if (wait[k] > 0.f)
			continue;
		due |= 1u << k;
		left[k]--;
		wait[k] += gap[k];
	}
	return due;
}

float swingPercent(float amount) { return 50.f + 25.f * clamp01(amount); }

bool nearerNext(float since, float period, bool first, float amount) {
	if (period <= 0.f)
		return false;
	const float share = swingPercent(amount) / 100.f;
	return since > period * (first ? share : 1.f - share); // half of the two steps' time, shared as the swing shares it
}

void Swing::mark() {
	if (!seen) {
		seen = true;
		since = 0.f;
		return;
	}
	// A step within a millisecond of the last is the same clock pulse counted
	// again (a clock module starting sends clock, reset and run together).
	if (since < 1e-3f)
		return;
	// A wait far longer than the last one is the clock having stopped, not a
	// new tempo: keep the old time for now. If it really is slower, the next
	// wait says so.
	if (period > 0.f && !afterGap && since > 2.5f * period)
		afterGap = true;
	else {
		period = since;
		afterGap = false;
	}
	since = 0.f;
}

bool Swing::hold(bool second, float amount) {
	amount = clamp01(amount);
	if (!second || amount <= 0.f || period <= 0.f)
		return false;
	pending = true;
	wait = 0.5f * amount * period;
	return true;
}

bool Swing::flush() {
	bool was = pending;
	pending = false;
	return was;
}

bool Swing::process(float dt) {
	if (since < 100.f)
		since += dt;
	if (!pending)
		return false;
	wait -= dt;
	if (wait > 0.f)
		return false;
	pending = false;
	return true;
}

// ---------------------------------------------------------------- mix

void panGains(float pan, float& left, float& right) {
	float angle = 0.25f * PI * (std::min(std::max(pan, -1.f), 1.f) + 1.f);
	left = 1.41421356f * std::cos(angle);
	right = 1.41421356f * std::sin(angle);
}

float bandCentreHz(float filter) { return 20.f * std::pow(2.f, 10.f * clamp01(filter)); }
float bandOctaves(float width) { return 0.5f * std::pow(24.f, clamp01(width)); }

float BandPass::process(float x, float filter, float width, float sampleRate) {
	filter = clamp01(filter);
	width = clamp01(width);
	if (filter != setFilter || width != setWidth) {
		setFilter = filter;
		setWidth = width;
		float centre = bandCentreHz(filter), spread = std::pow(2.f, 0.5f * bandOctaves(width));
		lowHz = centre / spread;
		highHz = centre * spread;
		q = 0.707f + 1.2f * (1.f - width) * (1.f - width);
		// The resonance lifts the middle of the band; this brings it back to about what went in.
		level = 1.f / (1.f + 0.6f * (q * q - 0.5f));
	}
	// It runs even while everything passes, so that narrowing it later starts from where the sound is.
	highPass.set(lowHz, q, sampleRate);
	highPass.process(x);
	lowPass.set(highHz, q, sampleRate);
	lowPass.process(highPass.high);
	if (width >= 1.f)
		return x;
	float wet = level * lowPass.low;
	float dry = width > 0.9f ? (width - 0.9f) * 10.f : 0.f;
	return wet + dry * (x - wet);
}

float overload(float volts, float amount) {
	amount = clamp01(amount);
	if (amount > 0.f) {
		float gain = 1.f + 14.f * amount * amount;
		float crushed = 6.f * std::tanh(gain * volts / 6.f);
		volts += amount * (crushed - volts);
	}
	// Straight up to 7 V, then leaning towards a ceiling of 10 V.
	float size = std::fabs(volts);
	if (size > 7.f)
		volts = (volts < 0.f ? -1.f : 1.f) * (7.f + 3.f * std::tanh((size - 7.f) / 3.f));
	return volts;
}

} // namespace hearm
