// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "HearmVoices.hpp"
#include <algorithm>
#include <cstring>

namespace hearm {

namespace {

const float PI = 3.14159265358979f;
const float TWO_PI = 6.28318530717959f;
const float SILENT = 1e-4f; // -80 dB: the hit is over

float clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }
float mix(float a, float b, float t) { return a + (b - a) * t; }

// The factor that takes a level down by 60 dB over `seconds`.
float fallPerSample(float seconds, float sampleRate) {
	return std::exp(-6.9078f / (std::max(seconds, 1e-4f) * sampleRate));
}

float wrap(float phase) { return phase - std::floor(phase); }

// Bends over smoothly and never passes 1.
float soft(float x) {
	x = x < -3.f ? -3.f : (x > 3.f ? 3.f : x);
	return x * (27.f + x * x) / (27.f + 9.f * x * x);
}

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

// What brings a band-pass struck by a single sample up to about full size.
float struckGain(float hz, float sampleRate) {
	return 1.f / std::max(0.01f, std::tan(PI * std::min(hz, 0.45f * sampleRate) / sampleRate));
}

// MOTOR's wheel: how weak each of its sixteen teeth is. The same wheel every time.
const float TEETH[16] = {0.62f, 0.08f, 0.91f, 0.33f, 0.47f, 0.02f, 0.78f, 0.55f, 0.19f, 0.97f, 0.40f, 0.11f, 0.85f, 0.27f, 0.70f, 0.05f};

// A free bar: the modes of a bar held nowhere go as the squares of 3.0112, 5, 7, 9...
const float BAR[STRUCK_MODES] = {1.f, 2.757f, 5.404f, 8.933f, 13.345f, 18.638f, 24.814f, 31.873f};
// A skin: the first eight modes of a round membrane.
const float SKIN[STRUCK_MODES] = {1.f, 1.5933f, 2.1355f, 2.2954f, 2.6531f, 2.9173f, 3.1555f, 3.5001f};

// A plate: a sheet 1.3 times as long as it is wide, held at its edges. Its
// modes go as m squared plus n squared over 1.3 squared; the lowest eight.
void plate(float* ratios) {
	float all[16];
	int n = 0;
	for (int a = 1; a <= 4; a++)
		for (int b = 1; b <= 4; b++)
			all[n++] = a * a + b * b / (1.3f * 1.3f);
	std::sort(all, all + n);
	for (int i = 0; i < STRUCK_MODES; i++)
		ratios[i] = all[i] / all[0];
}

} // namespace

// ---------------------------------------------------------------- what each voice is

const char* extraName(int kind) {
	static const char* const names[NUM_EXTRAS] = {"Struck", "Grit", "Arc", "Motor", "Box", "Dust", "Thud", "Sample"};
	return kind >= 0 && kind < NUM_EXTRAS ? names[kind] : "";
}

const char* extraControl(int kind, int control) {
	static const char* const names[NUM_EXTRAS][3] = {
		{"Stuff", "Shape", "Blow"},
		{"Thick", "Grain", "Fall"},
		{"Buzz", "Spark", "Flick"},
		{"Run", "Air", "Teeth"},
		{"Kind", "Tone", "Body"},
		{"Ring", "Dust", "Open"},
		{"Far", "Room", "Weight"},
		{"Start", "Span", "Drop"},
	};
	return kind >= 0 && kind < NUM_EXTRAS && control >= 0 && control < 3 ? names[kind][control] : "";
}

const char* extraControlSays(int kind, int control) {
	static const char* const says[NUM_EXTRAS][3] = {
		{"What it is made of: wood, through glass, to metal",
		 "Where its modes lie: a bar, through a skin, to a plate",
		 "What it is hit with: felt to a hammer. Past the middle the blow bends it"},
		{"How many grains: 3 to about 400",
		 "What each grain is: a click, through a tick of noise, to a ping",
		 "How they are spread: thinning from the start, even, or gathering towards the end"},
		{"The hum's edge: a sine, through a rectifier's rasp, to a hard buzz",
		 "Crackle: how many sparks jump, and how loud",
		 "The arc catching and letting go: steady at nothing, a ragged stutter at full"},
		{"Which way its speed goes: runs down to the left, holds in the middle, spins up to the right",
		 "What each pulse is: a hard tick, through a dull knock, to a breath of air",
		 "How ragged it is: some pulses weak and some missed, the same ones each time round"},
		{"Rim, clave, cowbell, tambourine, guiro or maracas",
		 "Where its filter sits: dull to bright",
		 "How much is the ringing part and how much the click at its front"},
		{"A bare click, through a tick, to a ping at TUNE",
		 "The bed of crackle and hiss under it: none, to thick",
		 "What a hit does to the bed: left of the middle the bed ducks under it, right of it only the hit lets the bed through"},
		{"Distance: near has a knock and some top; far is slow, dull and late",
		 "The space it is in: none, to a large hard room",
		 "A knock on a door, through a dropped crate, to something felt more than heard"},
		{"Where in the file the hit begins",
		 "How much of the file from there is played",
		 "The speed falls through the hit, as a tape does when it is stopped"},
	};
	return kind >= 0 && kind < NUM_EXTRAS && control >= 0 && control < 3 ? says[kind][control] : "";
}

int boxKind(float a) {
	int k = (int) std::floor(clamp01(a) * NUM_BOX);
	return k >= NUM_BOX ? NUM_BOX - 1 : k;
}

const char* boxName(int box) {
	static const char* const names[NUM_BOX] = {"Rim", "Clave", "Cowbell", "Tambourine", "Guiro", "Maracas"};
	return box >= 0 && box < NUM_BOX ? names[box] : "";
}

float extraBaseHz(int kind, float a) {
	static const float hz[NUM_EXTRAS] = {110.f, 1200.f, 50.f, 40.f, 0.f, 2000.f, 45.f, 0.f};
	static const float boxHz[NUM_BOX] = {455.f, 2500.f, 540.f, 8500.f, 2800.f, 4500.f};
	if (kind == BOX)
		return boxHz[boxKind(a)];
	return kind >= 0 && kind < NUM_EXTRAS ? hz[kind] : 0.f;
}

float extraTuneSpan(int kind) {
	return kind == MOTOR ? 1.660964f : 1.f; // two volts either way are a tenth and ten times: 4 to 400
}

float extraDecaySeconds(int kind, float decay) {
	static const float lo[NUM_EXTRAS] = {0.04f, 0.01f, 0.02f, 0.03f, 0.01f, 0.002f, 0.06f, 0.01f};
	static const float hi[NUM_EXTRAS] = {12.f, 6.f, 5.f, 8.f, 2.f, 1.5f, 6.f, 30.f};
	if (kind < 0 || kind >= NUM_EXTRAS)
		return 0.f;
	return lo[kind] * std::pow(hi[kind] / lo[kind], clamp01(decay));
}

float extraSagCost(int kind) {
	static const float cost[NUM_EXTRAS] = {0.25f, 0.15f, 0.3f, 0.3f, 0.1f, 0.05f, 0.35f, 0.2f};
	return kind >= 0 && kind < NUM_EXTRAS ? cost[kind] : 0.f;
}

int extraEffect(int kind) {
	return kind == BOX || kind == DUST || kind == THUD || kind == SAMPLE ? AGE : RUSTS;
}

const float* extraRest(int kind) {
	static const float rest[NUM_EXTRAS][4] = {
		{0.50f, 0.70f, 0.00f, 0.50f},
		{0.45f, 0.50f, 0.30f, 0.20f},
		{0.40f, 0.60f, 0.40f, 0.30f},
		{0.50f, 0.25f, 0.10f, 0.20f},
		{0.30f, 0.42f, 0.70f, 0.60f},
		{0.30f, 0.30f, 0.40f, 0.50f},
		{0.50f, 0.50f, 0.30f, 0.60f},
		{1.00f, 0.00f, 1.00f, 0.00f},
	};
	return rest[kind >= 0 && kind < NUM_EXTRAS ? kind : 0];
}

void struckRatios(float shape, float* ratios) {
	shape = clamp01(shape);
	float sheet[STRUCK_MODES];
	plate(sheet);
	for (int i = 0; i < STRUCK_MODES; i++) {
		const float from = shape < 0.5f ? BAR[i] : SKIN[i], to = shape < 0.5f ? SKIN[i] : sheet[i];
		const float t = shape < 0.5f ? 2.f * shape : 2.f * shape - 1.f;
		ratios[i] = from * std::pow(to / from, t);
	}
}

int gritGrains(float thick) {
	int n = (int) std::floor(3.f * std::pow(400.f / 3.f, clamp01(thick)) + 0.5f);
	return n < 3 ? 3 : (n > 400 ? 400 : n);
}

float motorSpeed(float run, float part) {
	const float d = 2.f * clamp01(run) - 1.f;
	part = clamp01(part);
	const float v = d < 0.f ? 1.f + d * part : (1.f - d) + d * part;
	return v * v;
}

float thudDelay(float far) {
	far = clamp01(far);
	return 0.06f * far * far;
}

// ---------------------------------------------------------------- the voice

ExtraVoice::ExtraVoice() {
	linesUsed = true;
	reset();
}

void ExtraVoice::clearLines() {
	if (!linesUsed)
		return;
	std::memset(lineA, 0, sizeof lineA);
	std::memset(lineB, 0, sizeof lineB);
	std::memset(lineC, 0, sizeof lineC);
	std::memset(lineD, 0, sizeof lineD);
	atA = atB = atD = 0;
	damp[0] = damp[1] = 0.f;
	linesUsed = false;
}

void ExtraVoice::reset() {
	active = fresh = rising = choking = false;
	age = 0.f;
	accent = half = 1.f;
	env = glow = tail = 0.f;
	shut = 1.f;
	setDecay = setRate = setA = -1.f;
	for (int i = 0; i < STRUCK_MODES; i++) {
		phase[i] = amp[i] = keep[i] = 0.f;
		ratio[i] = 1.f;
	}
	bendEnv = bloomEnv = clickEnv = 0.f;
	for (int i = 0; i < 8; i++) {
		filters[i].reset();
		burstLeft[i] = 0;
		burstAmp[i] = 0.f;
		burstNoise[i] = false;
	}
	for (float& w : when)
		w = 0.f;
	grains = nextGrain = pool = 0;
	gate = gateWant = 1.f;
	gateLeft = 0.f;
	tooth = box = strikes = 0;
	strikeWait = airEnv = hitEnv = hissLow = dropEnv = knockEnv = 0.f;
	bodyOver = false;
	pos = endPos = 0.0;
	clearLines();
	damage.reset();
}

void ExtraVoice::choke() {
	if (active)
		choking = true;
}

void ExtraVoice::rates(float sampleRate) {
	if (sampleRate == coefRate)
		return;
	coefRate = sampleRate;
	fall1 = fallPerSample(0.0015f, sampleRate);
	fall3 = fallPerSample(0.003f, sampleRate);
	fall4 = fallPerSample(0.004f, sampleRate);
	fall12 = fallPerSample(0.012f, sampleRate);
	fall40 = fallPerSample(0.04f, sampleRate);
	fall60 = fallPerSample(0.06f, sampleRate);
	bloomFall = std::exp(-1.f / (0.03f * sampleRate));
	gateSlew = 1.f - std::exp(-1.f / (0.0004f * sampleRate));
	hissCoef = 1.f - std::exp(-TWO_PI * 6000.f / sampleRate);
	glowFall = fallPerSample(0.4f, sampleRate);
}

void ExtraVoice::fallFor(const Settings& s, float sampleRate) {
	if (s.decay == setDecay && sampleRate == setRate)
		return;
	setDecay = s.decay;
	setRate = sampleRate;
	float seconds = extraDecaySeconds(kind, s.decay);
	if (kind == DUST)
		seconds = std::max(seconds, 0.08f); // how long a hit holds the bed open, or down
	fall = fallPerSample(seconds, sampleRate);
}

void ExtraVoice::trigger(float acc, const Settings& s) {
	accent = clamp01(acc);
	half = std::sqrt(accent);
	active = fresh = true;
	choking = false;
	shut = 1.f;
	tail = 0.f;
	age = 0.f;
	glow = accent;
	damage.restart();
	env = 0.f;
	rising = true;
	clickEnv = 1.f;
	setDecay = -1.f; // what follows from DECAY is worked out again
	const float c = clamp01(s.c);
	switch (kind) {
		case STRUCK: {
			struckRatios(s.b, ratio);
			const float hard = std::max(0.f, 2.f * c - 1.f);
			// Felt hardly starts the higher modes; a hammer starts them all.
			const float slope = c < 0.5f ? 2.5f - 3.4f * c : 0.8f - (c - 0.5f);
			bloom = 3.f * hard * hard * accent;
			bendOct = (5.f / 12.f) * hard * hard * accent;
			float total = 0.f;
			for (int i = 0; i < STRUCK_MODES; i++) {
				// where it is struck favours some modes over others
				amp[i] = std::pow(ratio[i], -slope) * (0.35f + 0.65f * std::fabs(std::sin(PI * 0.37f * (i + 1))));
				phase[i] = 0.f;
				total += amp[i] * (i >= 3 ? 1.f + bloom : 1.f);
			}
			norm = 1.5f / total;
			bendEnv = bloomEnv = 1.f;
			clickAmt = 0.35f * c;
			break;
		}
		case GRIT: {
			grains = gritGrains(s.a);
			span = extraDecaySeconds(GRIT, s.decay);
			fallWay = c;
			for (int i = 0; i < grains; i++) {
				const float u = rng.unipolar();
				when[i] = c <= 0.5f ? span * std::pow(u, 1.f + 4.f * (1.f - 2.f * c))
				                    : span * (1.f - std::pow(u, 1.f + 4.f * (2.f * c - 1.f)));
			}
			when[0] = 0.f; // the hit is on time, however the rest fall
			std::sort(when, when + grains);
			nextGrain = pool = 0;
			const float g = clamp01(s.b);
			grainQ = 0.7f + 40.f * g * g;
			const float lowest = std::max(30.f, extraBaseHz(GRIT) * std::pow(2.f, s.tune - 0.6f));
			endAt = span + std::min(1.5f, 2.2f * grainQ / lowest) + 0.01f;
			for (int i = 0; i < 8; i++)
				burstLeft[i] = 0;
			break;
		}
		case ARC:
			phase[0] = 0.f;
			gate = gateWant = 1.f;
			gateLeft = 0.f;
			pool = 0;
			burstLeft[0] = burstLeft[1] = 0;
			break;
		case MOTOR:
			phase[0] = 1.f; // the first pulse is on the trigger, even from a standstill
			tooth = 15;
			airEnv = 0.f;
			break;
		case BOX:
			box = boxKind(s.a);
			phase[0] = box == GUIRO ? 1.f : 0.f;
			phase[1] = 0.f;
			strikes = box == TAMBOURINE ? 2 : 0;
			strikeWait = 0.012f;
			break;
		case DUST:
			hitEnv = accent;
			break;
		case THUD:
			phase[0] = 0.f;
			dropEnv = knockEnv = 1.f;
			bodyOver = false;
			break;
		case SAMPLE: {
			if (!sample || frames < 4 || fileRate <= 0.f) {
				active = false;
				break;
			}
			const double last = (double) (frames - 1);
			const double start = std::floor(clamp01(s.a) * 0.98 * last);
			const float b = clamp01(s.b);
			const double length = std::max(32.0, (last - start) * (0.002 + 0.998 * b * b));
			pos = start;
			endPos = std::min(last, start + length);
			playSeconds = (float) ((endPos - start) / fileRate);
			env = 1.f;
			rising = false;
			break;
		}
	}
}

// STRUCK: eight modes, each a sine dying at its own rate.
float ExtraVoice::struck(const Settings& s, float sampleRate) {
	const float dt = 1.f / sampleRate;
	if (s.decay != setDecay || s.a != setA || sampleRate != setRate) {
		setDecay = s.decay;
		setA = s.a;
		setRate = sampleRate;
		const float lowest = extraDecaySeconds(STRUCK, s.decay);
		// Wood loses its higher modes within milliseconds; in metal they ring nearly as long as the lowest.
		const float slope = 2.f - 1.85f * clamp01(s.a);
		for (int i = 0; i < STRUCK_MODES; i++)
			keep[i] = fallPerSample(std::max(0.003f, lowest * std::pow(ratio[i], -slope)), sampleRate);
		bendFall = std::exp(-dt / std::min(std::max(0.15f * lowest, 0.02f), 0.5f));
	}
	bendEnv *= bendFall;
	bloomEnv *= bloomFall;
	clickEnv *= fall3;
	const float pitch = extraBaseHz(STRUCK) * std::pow(2.f, s.tune + bendOct * bendEnv);
	const float more = 1.f + bloom * (1.f - bloomEnv); // the low modes' strength going up into the high ones
	float sum = 0.f;
	bool alive = false;
	for (int i = 0; i < STRUCK_MODES; i++) {
		const float hz = pitch * ratio[i];
		if (hz < 0.45f * sampleRate) {
			phase[i] = wrap(phase[i] + hz * dt);
			sum += amp[i] * (i >= 3 ? more : 1.f) * std::sin(TWO_PI * phase[i]);
		}
		amp[i] *= keep[i];
		if (amp[i] > 2e-5f)
			alive = true;
	}
	if (!alive)
		active = false;
	return soft(norm * sum + clickAmt * clickEnv * rng.bipolar());
}

// GRIT: many grains, scattered through the hit.
float ExtraVoice::grit(const Settings& s, float sampleRate) {
	const float g = clamp01(s.b);
	while (nextGrain < grains && when[nextGrain] <= age) {
		const float part = span > 0.f ? when[nextGrain] / span : 0.f;
		float size = 0.35f + 0.65f * rng.unipolar();
		size *= fallWay <= 0.5f ? 1.f - 0.8f * (1.f - 2.f * fallWay) * part : 1.f - 0.8f * (2.f * fallWay - 1.f) * (1.f - part);
		const int p = pool++ & 7;
		const float hz = std::min(std::max(extraBaseHz(GRIT) * std::pow(2.f, s.tune + 0.6f * rng.bipolar()), 30.f), 0.4f * sampleRate);
		filters[p].set(hz, grainQ, sampleRate);
		// A click and a ping are one sample into the filter; a tick, between them, is a few milliseconds of noise.
		const int length = 1 + (int) (sampleRate * 0.0025f * (1.f - std::fabs(2.f * g - 1.f)));
		burstLeft[p] = length;
		burstNoise[p] = length > 1;
		burstAmp[p] = size * 0.8f * struckGain(hz, sampleRate) / std::sqrt((float) length);
		nextGrain++;
	}
	float sum = 0.f;
	for (int p = 0; p < 8; p++) {
		float in = 0.f;
		if (burstLeft[p] > 0) {
			in = burstAmp[p] * (burstNoise[p] ? rng.bipolar() : 1.f);
			burstLeft[p]--;
		}
		filters[p].process(in);
		sum += filters[p].band;
	}
	if (nextGrain >= grains && age > endAt)
		active = false;
	return soft(0.7f * sum);
}

// ARC: mains hum, with sparks on it, catching and letting go.
float ExtraVoice::arc(const Settings& s, float sampleRate) {
	const float dt = 1.f / sampleRate;
	fallFor(s, sampleRate);
	const float a = clamp01(s.a), b = clamp01(s.b), c = clamp01(s.c);
	if (rising) {
		env += dt / 0.001f;
		if (env >= 1.f) {
			env = 1.f;
			rising = false;
		}
	}
	else
		env *= fall;
	if (!rising && env < SILENT) {
		active = false;
		return 0.f;
	}
	phase[0] = wrap(phase[0] + extraBaseHz(ARC) * std::pow(2.f, s.tune) * dt);
	const float sine = std::sin(TWO_PI * phase[0]), size = std::fabs(sine);
	// A rectifier folds the hum over, which puts it an octave up; a hard buzz is only the tops of the folded hum, as narrow spikes.
	const float folded = (size - 0.6366f) * 1.9f;
	const float spike = (std::max(0.f, size - 0.9f) * 10.f - 0.19f) * 1.6f;
	const float hum = a < 0.5f ? mix(sine, folded, 2.f * a) : mix(folded, spike, 2.f * a - 1.f);
	// FLICK: the arc lets go and catches again, by dice.
	bool caught = false;
	if (c > 0.01f) {
		gateLeft -= dt;
		if (gateLeft <= 0.f) {
			if (!fresh) {
				gateWant = gateWant > 0.5f ? 0.f : 1.f;
				caught = gateWant > 0.5f;
			}
			const float usual = 0.25f * std::pow(0.04f, c) * (gateWant > 0.5f ? 1.f : 0.3f + c);
			gateLeft = 0.002f - std::log(1.f - 0.999f * rng.unipolar()) * usual;
		}
	}
	else
		gateWant = 1.f;
	gate += (gateWant - gate) * gateSlew;
	// SPARK: each a click with a short ring high up. They jump where the hum is at its height.
	float sparks = 0.f;
	if (b > 0.f) {
		const float rate = 2.f + 3000.f * b * b * b;
		float jump = 0.f;
		if (caught)
			jump = 1.f;
		else if (gateWant > 0.5f && rng.unipolar() < rate * dt * 2.667f * size * size * size * size)
			jump = 0.3f + 0.7f * rng.unipolar();
		if (jump > 0.f) {
			const int p = pool++ & 1;
			const float hz = std::min(3000.f * std::pow(2.7f, rng.unipolar()), 0.4f * sampleRate);
			filters[p].set(hz, 5.f, sampleRate);
			burstAmp[p] = jump * struckGain(hz, sampleRate);
			burstLeft[p] = 1;
		}
		for (int p = 0; p < 2; p++) {
			float in = 0.f;
			if (burstLeft[p] > 0) {
				in = burstAmp[p];
				burstLeft[p] = 0;
			}
			filters[p].process(in);
			sparks += filters[p].band;
		}
	}
	return soft(1.25f * env * (gate * hum * (1.f - 0.4f * b) + 1.3f * b * sparks));
}

// MOTOR: a train of pulses whose rate moves through the hit.
float ExtraVoice::motor(const Settings& s, float sampleRate) {
	const float dt = 1.f / sampleRate;
	const float length = extraDecaySeconds(MOTOR, s.decay);
	const float part = std::min(1.f, age / length);
	const float b = clamp01(s.b), c = clamp01(s.c);
	const float rate = extraBaseHz(MOTOR) * std::pow(2.f, s.tune) * motorSpeed(s.a, part);
	float size = 0.f;
	if (part < 1.f) {
		phase[0] += rate * dt;
		if (phase[0] >= 1.f) {
			phase[0] -= std::floor(phase[0]);
			tooth = (tooth + 1) & 15;
			// TEETH: some are weak and some are gone, the same ones each time round.
			size = clamp01(1.f - 2.f * c * TEETH[tooth]) * std::min(1.f, (1.f - part) / 0.08f);
		}
	}
	const float tick = std::max(0.f, 1.f - 2.f * b), knock = 1.f - std::fabs(2.f * b - 1.f), air = std::max(0.f, 2.f * b - 1.f);
	float sum = 0.f;
	if (tick > 0.f) {
		filters[0].set(2500.f, 1.2f, sampleRate);
		filters[0].process(size * struckGain(2500.f, sampleRate));
		sum += tick * filters[0].band;
	}
	if (knock > 0.f) {
		filters[1].set(170.f, 5.f, sampleRate);
		filters[1].process(size * 0.9f * struckGain(170.f, sampleRate));
		sum += knock * filters[1].band;
	}
	if (air > 0.f) {
		// a breath for each pulse, which lasts a share of the time to the next
		if (size > 0.f)
			airEnv = size;
		airEnv *= std::max(0.f, 1.f - 5.f * std::max(rate, 6.f) * dt);
		filters[2].set(1500.f, 0.8f, sampleRate);
		filters[2].process(rng.bipolar() * airEnv);
		sum += air * 1.6f * filters[2].band;
	}
	if (age > length + 0.06f)
		active = false;
	return soft(sum);
}

// BOX: six small sounds, each made the simple way.
float ExtraVoice::boxSound(const Settings& s, float sampleRate) {
	const float dt = 1.f / sampleRate;
	fallFor(s, sampleRate);
	const float length = extraDecaySeconds(BOX, s.decay);
	const float pitch = std::pow(2.f, s.tune), c = clamp01(s.c), b = clamp01(s.b);
	if (rising) {
		env += dt / (box == MARACAS ? 0.012f : 0.0005f); // maracas have a soft front
		if (env >= 1.f) {
			env = 1.f;
			rising = false;
		}
	}
	else
		env *= fall;
	clickEnv *= box == MARACAS ? fall4 : fall1;
	float ring = 0.f, click = 0.f;
	switch (box) {
		case RIM:
			phase[0] = wrap(phase[0] + 455.f * pitch * dt);
			phase[1] = wrap(phase[1] + 1667.f * pitch * dt);
			ring = (0.6f * std::sin(TWO_PI * phase[0]) + 0.4f * std::sin(TWO_PI * phase[1])) * env;
			click = rng.bipolar() * clickEnv;
			break;
		case CLAVE:
			phase[0] = wrap(phase[0] + 2500.f * pitch * dt);
			ring = std::sin(TWO_PI * phase[0]) * env;
			click = 0.6f * rng.bipolar() * clickEnv;
			break;
		case COWBELL: {
			const float d0 = 540.f * pitch * dt, d1 = 800.f * pitch * dt;
			phase[0] = wrap(phase[0] + d0);
			phase[1] = wrap(phase[1] + d1);
			const float both = 0.5f * (square(phase[0], d0) + square(phase[1], d1));
			filters[0].set(std::min(2640.f * pitch, 0.4f * sampleRate), 1.3f, sampleRate);
			filters[0].process(both);
			ring = 1.6f * filters[0].band * env;
			click = both * clickEnv;
			break;
		}
		case TAMBOURINE: {
			// the jingles are struck three times close together, each dying quickly until the last
			if (strikes > 0) {
				if (!rising)
					env *= fall40;
				strikeWait -= dt;
				if (strikeWait <= 0.f) {
					strikes--;
					strikeWait = 0.012f;
					env = strikes > 0 ? 0.85f : 1.f;
					rising = false;
					clickEnv = 0.8f;
				}
			}
			filters[0].set(5200.f, 0.7f, sampleRate);
			filters[0].process(rng.bipolar());
			const float bright = filters[0].high;
			filters[1].set(std::min(8500.f * pitch, 0.42f * sampleRate), 6.f, sampleRate);
			filters[1].process(bright);
			filters[2].set(std::min(11300.f * pitch, 0.44f * sampleRate), 6.f, sampleRate);
			filters[2].process(bright);
			const float jingle = 0.4f * bright + 0.5f * (filters[1].band + filters[2].band);
			ring = jingle * env;
			click = jingle * clickEnv;
			break;
		}
		case GUIRO: {
			// a scrape: a run of ticks that speeds up, over the sound's length
			const float whole = std::max(length, 0.04f), part = age / whole;
			float in = 0.f;
			if (part < 1.f) {
				phase[0] += (25.f + 140.f * part * std::sqrt(part)) * dt;
				if (phase[0] >= 1.f) {
					phase[0] -= std::floor(phase[0]);
					in = (0.5f + 0.5f * rng.unipolar()) * (0.45f + 0.55f * part);
				}
			}
			const float hz = std::min(2800.f * pitch, 0.4f * sampleRate);
			filters[0].set(hz, 2.5f, sampleRate);
			filters[0].process(in * struckGain(hz, sampleRate));
			ring = filters[0].band;
			if (age > whole + 0.03f)
				active = false;
			break;
		}
		default: { // MARACAS
			filters[0].set(std::min(4500.f * pitch, 0.4f * sampleRate), 0.7f, sampleRate);
			filters[0].process(rng.bipolar());
			ring = 0.8f * filters[0].high * env;
			click = 0.8f * filters[0].high * clickEnv;
		}
	}
	float x = 2.5f * (1.f - c) * click + (0.1f + 0.9f * c) * ring;
	if (b < 0.98f) {
		// TONE: a low-pass, from just over the sound's own pitch up to the top
		const float dull = std::min(std::max(1.2f * extraBaseHz(BOX, (box + 0.5f) / NUM_BOX) * pitch, 700.f), 12000.f);
		filters[7].set(dull * std::pow(18000.f / dull, b), 0.707f, sampleRate);
		filters[7].process(x);
		x = filters[7].low;
	}
	if (box != GUIRO && !rising && env < SILENT && strikes == 0)
		active = false;
	return soft(x);
}

// DUST: a click through a filter that can ring, and a bed of crackle and hiss that the hits move.
float ExtraVoice::dust(const Settings& s, float sampleRate, bool bedOn) {
	const float dt = 1.f / sampleRate;
	fallFor(s, sampleRate);
	float out = 0.f;
	if (active) {
		const float a = clamp01(s.a);
		const float hz = std::min(std::max(extraBaseHz(DUST) * std::pow(2.f, s.tune), 40.f), 0.4f * sampleRate);
		// DECAY is how long it could ring; RING is how much of that it is let.
		const float longest = PI * hz * extraDecaySeconds(DUST, s.decay) / 6.9078f;
		const float q = 0.5f + (std::min(std::max(longest, 0.5f), 600.f) - 0.5f) * a * a;
		filters[0].set(hz, q, sampleRate);
		if (fresh)
			endAt = 2.2f * q / hz + 0.004f;
		filters[0].process(fresh ? accent * (1.f + 1.2f * (1.f - a)) * struckGain(hz, sampleRate) : 0.f);
		out = shut * soft(filters[0].band);
		if (age > endAt) {
			active = false;
			filters[0].reset();
		}
	}
	hitEnv *= fall;
	if (bedOn) {
		const float b = clamp01(s.b), c = clamp01(s.c);
		// crackle: pops, by dice, mostly small
		if (rng.unipolar() < 3.f * std::pow(25.f, b) * dt) {
			const int p = 1 + pool++ % 3;
			const float hz = std::min(800.f * std::pow(8.f, rng.unipolar()), 0.4f * sampleRate);
			const float u = rng.unipolar();
			filters[p].set(hz, 1.f, sampleRate);
			burstAmp[p] = (0.05f + u * u * u) * struckGain(hz, sampleRate);
			burstLeft[p] = 1;
		}
		float pops = 0.f;
		for (int p = 1; p <= 3; p++) {
			float in = 0.f;
			if (burstLeft[p] > 0) {
				in = burstAmp[p];
				burstLeft[p] = 0;
			}
			filters[p].process(in);
			pops += filters[p].band;
		}
		hissLow += (rng.bipolar() - hissLow) * hissCoef;
		const float bedSound = soft(b * (0.15f + 0.85f * b) * (0.9f * pops + 0.12f * hissLow));
		// OPEN: left of the middle a hit pushes the bed down; right of it only a hit lets the bed through.
		const float d = 2.f * c - 1.f, held = std::min(1.f, 1.5f * hitEnv);
		out += bedSound * (d < 0.f ? 1.f + d * held : (1.f - d) + d * held);
		return soft(out); // the click and the bed together stay within the voice's level
	}
	return out;
}

// THUD: a low boom, and what distance and a room do to it.
float ExtraVoice::thud(const Settings& s, float sampleRate) {
	const float dt = 1.f / sampleRate;
	fallFor(s, sampleRate);
	const float far = clamp01(s.a), room = clamp01(s.b), weight = clamp01(s.c);
	if (rising) {
		env += dt / (0.001f * std::pow(60.f, far)); // a far blow has a slow front
		if (env >= 1.f) {
			env = 1.f;
			rising = false;
		}
	}
	else
		env *= fall;
	const bool sounding = rising || env >= SILENT;
	dropEnv *= fall60;
	knockEnv *= fall12;
	float dry = 0.f;
	if (sounding) {
		const float hz = extraBaseHz(THUD) * std::pow(2.f, s.tune + 1.3f * (1.f - weight) - 0.4f);
		phase[0] = wrap(phase[0] + hz * (1.f + 0.8f * (1.f - far) * dropEnv) * dt);
		filters[0].set(500.f * std::pow(2.f, 0.5f * s.tune), 1.5f, sampleRate);
		filters[0].process(rng.bipolar() * knockEnv);
		const float knock = 7.f * (1.f - far) * (1.f - 0.7f * weight) * filters[0].band;
		dry = env * ((0.55f + 0.45f * weight) * std::sin(TWO_PI * phase[0]) + knock);
	}
	// distance takes the top off
	filters[1].set(12000.f * std::pow(150.f / 12000.f, far), 0.707f, sampleRate);
	filters[1].process(dry);
	dry = filters[1].low;
	// and makes it late
	linesUsed = true;
	lineA[atA] = dry;
	const int late = std::min(LINE_A / 2, (int) (thudDelay(far) * sampleRate));
	const float arrived = lineA[(atA - late) & (LINE_A - 1)];
	float wet = 0.f;
	const float feed = 0.55f + 0.38f * room;
	if (room > 0.005f) {
		// a few early echoes off the walls, then a short tail
		static const float TAP[4] = {0.011f, 0.017f, 0.023f, 0.031f}, GAIN[4] = {0.5f, -0.4f, 0.3f, -0.25f};
		const float size = 0.6f + 0.8f * room;
		float early = 0.f;
		for (int i = 0; i < 4; i++)
			early += GAIN[i] * lineA[(atA - late - std::min(LINE_A / 2 - 1, (int) (TAP[i] * size * sampleRate))) & (LINE_A - 1)];
		const int nb = std::min(LINE_B - 2, (int) (0.0297f * sampleRate)), nc = std::min(LINE_B - 2, (int) (0.0371f * sampleRate));
		const int nd = std::min(LINE_D - 2, (int) (0.005f * sampleRate));
		const float rb = lineB[(atB - nb) & (LINE_B - 1)], rc = lineC[(atB - nc) & (LINE_B - 1)];
		damp[0] += (rb - damp[0]) * 0.35f;
		damp[1] += (rc - damp[1]) * 0.35f;
		lineB[atB] = arrived + feed * damp[0];
		lineC[atB] = arrived + feed * damp[1];
		const float rd = lineD[(atD - nd) & (LINE_D - 1)];
		const float in = rb + rc + 0.6f * rd;
		lineD[atD] = in;
		wet = 0.5f * early + 0.3f * (rd - 0.6f * in);
		atB = (atB + 1) & (LINE_B - 1);
		atD = (atD + 1) & (LINE_D - 1);
	}
	atA = (atA + 1) & (LINE_A - 1);
	// It lasts as long as the boom, its lateness and the room's tail.
	if (!sounding) {
		if (!bodyOver) {
			bodyOver = true;
			gateLeft = thudDelay(far) + (room > 0.005f ? std::min(3.f, 0.111f / -std::log10(feed)) + 0.05f : 0.f);
		}
		gateLeft -= dt;
		if (gateLeft <= 0.f)
			active = false;
	}
	return soft(arrived + 1.4f * room * wet);
}

// SAMPLE: one sound from a file.
float ExtraVoice::played(const Settings& s, float sampleRate) {
	if (!sample || frames < 4) {
		active = false;
		return 0.f;
	}
	const float c = clamp01(s.c), pitch = std::pow(2.f, s.tune);
	const float usual = playSeconds / pitch; // how long it takes at an even speed
	float speed = fileRate / sampleRate * pitch;
	float fade = std::min(1.f, (age + 1.f / sampleRate) / 0.001f);
	if (c > 0.01f) {
		// DROP: the speed falls away, to a stop at the end when the knob is at full
		speed *= std::max(0.f, 1.f - c * std::min(1.f, age / usual));
		fade = std::min(fade, (usual - age) / 0.004f);
	}
	fade = std::min(fade, (float) ((endPos - pos) / (fileRate * 0.002)));
	if (pos >= endPos - 1.0 || fade <= 0.f) {
		active = false;
		return 0.f;
	}
	const size_t i = (size_t) pos, last = frames - 1;
	const float t = (float) (pos - (double) i);
	const float before = sample[i > 0 ? i - 1 : 0], here = sample[i], next = sample[std::min(i + 1, last)], after = sample[std::min(i + 2, last)];
	const float c1 = 0.5f * (next - before), c2 = before - 2.5f * here + 2.f * next - 0.5f * after, c3 = 0.5f * (after - before) + 1.5f * (here - next);
	const float y = ((c3 * t + c2) * t + c1) * t + here;
	pos += speed;
	if (s.decay < 0.98f) { // at the top it is not faded at all
		fallFor(s, sampleRate);
		env *= fall;
		if (env < SILENT)
			active = false;
	}
	return y * env * fade;
}

float ExtraVoice::process(const Settings& s, float sampleRate) {
	const bool bedOn = kind == DUST && bed && s.b > 0.f;
	if (!active && !bedOn && tail <= 0.f) {
		damage.reset();
		glow = 0.f;
		return 0.f;
	}
	const float dt = 1.f / sampleRate;
	rates(sampleRate);
	glow *= glowFall;
	float x = 0.f;
	if (active || bedOn) {
		const bool was = active;
		if (choking) {
			if (sampleRate != shutRate) {
				shutRate = sampleRate;
				shutStep = std::pow(SILENT, dt / CHOKE_SECONDS);
			}
			shut *= shutStep;
			if (shut < SILENT) {
				active = choking = false;
				shut = 1.f;
			}
		}
		if (kind == DUST)
			x = dust(s, sampleRate, bedOn); // the choke shuts its click, not its bed
		else if (active) {
			switch (kind) {
				case STRUCK: x = struck(s, sampleRate); break;
				case GRIT: x = grit(s, sampleRate); break;
				case ARC: x = arc(s, sampleRate); break;
				case MOTOR: x = motor(s, sampleRate); break;
				case BOX: x = boxSound(s, sampleRate); break;
				case THUD: x = thud(s, sampleRate); break;
				default: x = played(s, sampleRate);
			}
			x *= shut * half;
		}
		fresh = false;
		age += dt;
		if (was && !active) {
			// the hit is over; an effect with a memory rings on a little
			choking = false;
			shut = 1.f;
			if (kind != DUST)
				for (int i = 0; i < 8; i++)
					filters[i].reset();
			tail = s.rust > 0.f ? Damage::tail(s.effect) : 0.f;
			if (tail <= 0.f && !bedOn) {
				damage.reset();
				return 0.f;
			}
		}
	}
	else {
		tail -= dt;
		if (tail <= 0.f || s.rust <= 0.f || s.effect == RUSTS) {
			tail = 0.f;
			damage.reset();
			return 0.f;
		}
	}
	x = damage.process(x, s.drive, s.rust, sampleRate, s.effect);
	// Half of the accent (in dB) lands before the damage and half after. DUST's click took all of its accent going in.
	return levelVolts(s.level) * (kind == DUST ? 1.f : half) * x;
}

} // namespace hearm
