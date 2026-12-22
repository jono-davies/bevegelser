// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Guthan.hpp"
#include <algorithm>

namespace guthan {

static const float PI = 3.14159265358979f;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---------------------------------------------------------------- quantiser

static const bool SCALES[NUM_SCALES][12] = {
	{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, // off (not used)
	{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, // chromatic
	{1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1}, // major
	{1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0}, // natural minor
	{1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 0, 1}, // harmonic minor
	{1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1, 0}, // dorian
	{1, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0}, // phrygian
	{1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0}, // major pentatonic
	{1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0}, // minor pentatonic
};

const char* scaleName(int scale) {
	static const char* const names[NUM_SCALES] = {"Off", "Chromatic", "Major", "Minor", "Harmonic minor", "Dorian",
	                                              "Phrygian", "Major pentatonic", "Minor pentatonic"};
	return scale >= 0 && scale < NUM_SCALES ? names[scale] : "";
}

const char* noteName(int note) {
	static const char* const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	return names[((note % 12) + 12) % 12];
}

float quantise(float volts, int scale, int root) {
	if (scale <= SCALE_OFF || scale >= NUM_SCALES || !std::isfinite(volts))
		return volts;
	float semis = volts * 12.f;
	int nearest = (int) std::floor(semis + 0.5f);
	// Look outwards from the nearest semitone; on a tie the lower note wins.
	for (int d = 0; d <= 6; d++) {
		int below = nearest - d, above = nearest + d;
		bool belowOk = SCALES[scale][(((below - root) % 12) + 12) % 12];
		bool aboveOk = SCALES[scale][(((above - root) % 12) + 12) % 12];
		if (belowOk && aboveOk)
			return (std::fabs(semis - below) <= std::fabs(above - semis) + 1e-3f ? below : above) / 12.f;
		if (belowOk)
			return below / 12.f;
		if (aboveOk)
			return above / 12.f;
	}
	return nearest / 12.f;
}

// ---------------------------------------------------------------- noise

const char* noiseName(int colour) {
	static const char* const names[NUM_NOISE] = {"White", "Pink", "Red", "Violet", "Blue", "Gray", "Black"};
	return colour >= 0 && colour < NUM_NOISE ? names[colour] : "";
}

float Rng::normal() {
	// Twelve evenly spread numbers added together are very nearly bell-shaped.
	float sum = 0.f;
	for (int i = 0; i < 12; i++)
		sum += uniform();
	return sum - 6.f;
}

float NoiseSource::pink() {
	// Rows that change half as often as the one before: row k changes when
	// bit k of the counter flips from 0 to 1.
	pinkCount++;
	uint32_t c = pinkCount;
	int row = 0;
	while (row < 7 && !(c & 1u)) {
		c >>= 1;
		row++;
	}
	float fresh = rng.normal();
	pinkSum += fresh - pinkRows[row];
	pinkRows[row] = fresh;
	return (pinkSum + rng.normal()) * (1.f / 3.f); // nine sources: spread 3
}

float NoiseSource::next(int colour, float sampleRate) {
	const float LEVEL = 3.5355f; // 5 V / sqrt(2)
	switch (colour) {
		case NOISE_BLACK:
			return rng.uniform() * 10.f - 5.f;
		case NOISE_PINK:
			return pink() * LEVEL;
		case NOISE_RED: {
			// White through two gentle low-passes at 20 Hz, brought back up to level.
			float a = 1.f - std::exp(-2.f * PI * 20.f / sampleRate);
			red1 += a * (rng.normal() - red1);
			red2 += a * (red1 - red2);
			return clampf(red2 * std::sqrt(sampleRate / 31.4f) * LEVEL, -12.f, 12.f);
		}
		case NOISE_VIOLET: {
			float w = rng.normal();
			float v = (w - lastWhite) * 0.70711f;
			lastWhite = w;
			return v * LEVEL;
		}
		case NOISE_BLUE: {
			float p = pink();
			float v = (p - lastPink) * 1.02f;
			lastPink = p;
			return v * LEVEL;
		}
		case NOISE_GRAY: {
			// Equal loudness, roughly: the ear hears lows and extreme highs
			// less well, so both are lifted. An approximation, not a standard curve.
			float w = rng.normal();
			float aLow = 1.f - std::exp(-2.f * PI * 250.f / sampleRate);
			float aHigh = 1.f - std::exp(-2.f * PI * 7000.f / sampleRate);
			grayLow += aLow * (w - grayLow);
			grayHigh += aHigh * (w - grayHigh);
			return (0.3f * w + 5.f * grayLow + 0.6f * (w - grayHigh)) * LEVEL;
		}
		default:
			return rng.normal() * LEVEL;
	}
}

// ---------------------------------------------------------------- LFOs

const float LFO_FREE_HZ[NUM_LFOS][3] = {
	{0.05f, 0.3f, 2.f},
	{0.2f, 1.5f, 6.f},
	{0.13f, 1.1f, 5.f},
};
// Cycles per clock pulse. Below 1 these are one cycle per so many pulses.
const float LFO_SYNC_RATIO[NUM_LFOS][3] = {
	{1.f / 16.f, 1.f / 4.f, 1.f},
	{1.f / 4.f, 1.f, 3.f},
	{1.f / 3.f, 1.f, 4.f},
};

void Lfos::reset() {
	*this = Lfos();
}

float Lfos::rate(int lfo, int speed) const {
	speed = speed < 0 ? 0 : (speed > 2 ? 2 : speed);
	if (locked && period > 0.f)
		return LFO_SYNC_RATIO[lfo][speed] / period;
	return LFO_FREE_HZ[lfo][speed];
}

void Lfos::process(float dt, const int speed[NUM_LFOS], bool sync, bool clockConnected, float clockVolts) {
	bool edge = false;
	if (clockConnected) {
		if (!clockHigh && clockVolts >= 1.f) {
			clockHigh = true;
			edge = true;
		}
		else if (clockHigh && clockVolts <= 0.5f)
			clockHigh = false;
		sinceEdge += dt;
		if (edge) {
			if (haveLast && sinceEdge > 0.0005f && sinceEdge < 20.f)
				period = sinceEdge;
			haveLast = true;
			sinceEdge = 0.f;
			pulses++;
		}
		// The clock has stopped: three pulses missed, or nothing for 20 seconds.
		if (period > 0.f && sinceEdge > std::max(3.f * period, 0.05f)) {
			period = 0.f;
			haveLast = false;
		}
		if (sinceEdge > 20.f)
			haveLast = false;
	}
	else {
		clockHigh = false;
		haveLast = false;
		period = 0.f;
		sinceEdge = 0.f;
	}
	bool nowLocked = sync && clockConnected && period > 0.f;
	if (nowLocked && !locked)
		pulses = 0; // start counting bars from the pulse that locked it
	locked = nowLocked;

	for (int i = 0; i < NUM_LFOS; i++) {
		if (speed[i] < 0) {
			// Off: it adds nothing, and starts from the bottom when switched on.
			phase[i] = i == 1 ? 0.0 : 0.75;
			value[i] = 0.f;
			continue;
		}
		int sp = speed[i] > 2 ? 2 : speed[i];
		if (locked && edge) {
			// Keep it in step: a cycle begins exactly on a pulse.
			float ratio = LFO_SYNC_RATIO[i][sp];
			if (ratio >= 1.f)
				phase[i] = 0.f;
			else {
				uint32_t every = (uint32_t) std::floor(1.f / ratio + 0.5f);
				uint32_t at = every ? pulses % every : 0;
				phase[i] = (double) at / (double) (every ? every : 1);
			}
		}
		else {
			phase[i] += (double) rate(i, sp) * (double) dt;
			phase[i] -= std::floor(phase[i]);
		}
		float p = (float) phase[i];
		if (i == 1) // triangle
			value[i] = p < 0.5f ? 2.f * p : 2.f - 2.f * p;
		else        // sine, starting from its middle and rising
			value[i] = 0.5f + 0.5f * std::sin(2.f * PI * p);
	}
}

// ---------------------------------------------------------------- voice

static float shape(int which, float p) {
	switch (which) {
		case 0: return std::sin(2.f * PI * p);
		case 1: return p < 0.25f ? 4.f * p : (p < 0.75f ? 2.f - 4.f * p : 4.f * p - 4.f);
		case 2: return 2.f * p - 1.f;
		default: return p < 0.5f ? 1.f : -1.f;
	}
}

float wavetable(float phase, float position) {
	float at = clampf(position, 0.f, 1.f) * 3.f;
	int a = (int) at;
	if (a > 2)
		a = 2;
	float f = at - (float) a;
	float va = shape(a, phase);
	return f > 0.f ? va + (shape(a + 1, phase) - va) * f : va;
}

float decaySeconds(float decay) {
	return 0.005f * std::pow(260.f, clampf(decay, 0.f, 1.f)); // 5 ms to 1.3 s
}

float attackSeconds(float attack) {
	return 0.001f * std::pow(1000.f, clampf(attack, 0.f, 1.f));
}

// A low-pass for bringing the fast oscillator signal down to the output rate.
static const float* firTable() {
	static float table[FIR_TAPS];
	static bool made = false;
	if (!made) {
		float cutoff = 0.45f / OVERSAMPLE; // of the fast rate
		float sum = 0.f;
		for (int i = 0; i < FIR_TAPS; i++) {
			float x = (float) i - (FIR_TAPS - 1) * 0.5f;
			float sinc = std::sin(2.f * PI * cutoff * x) / (PI * x);
			float t = (float) i / (FIR_TAPS - 1);
			float window = 0.42f - 0.5f * std::cos(2.f * PI * t) + 0.08f * std::cos(4.f * PI * t);
			table[i] = sinc * window;
			sum += table[i];
		}
		for (int i = 0; i < FIR_TAPS; i++)
			table[i] /= sum;
		made = true;
	}
	return table;
}

void Voice::reset() {
	Rng keep = noise.rng, keepRight = noiseRight.rng;
	*this = Voice();
	noise.rng = keep;
	noiseRight.rng = keepRight;
}

float Voice::process(const VoiceInput& in, float sampleRate) {
	float out[2];
	run(in, sampleRate, false, 0.f, 0.f, out);
	return out[0];
}

void Voice::processStereo(const VoiceInput& in, float sampleRate, float spread, float pan, float& left, float& right) {
	float out[2];
	run(in, sampleRate, true, clampf(spread, 0.f, 1.f), clampf(pan, -1.f, 1.f), out);
	left = out[0];
	right = out[1];
}

// How much of something placed at `pan` (-1 to 1) reaches each side. In the
// middle both are 1, so nothing changes level when there is no spread.
static void panGains(float pan, float& left, float& right) {
	if (pan == 0.f) {
		left = right = 1.f; // exactly, so no spread is exactly mono
		return;
	}
	float angle = (clampf(pan, -1.f, 1.f) + 1.f) * PI * 0.25f;
	left = std::cos(angle) * 1.41421356f;
	right = std::sin(angle) * 1.41421356f;
}

void Voice::run(const VoiceInput& in, float sampleRate, bool stereo, float spread, float pan, float out[2]) {
	const float* h = firTable();
	float fast = sampleRate * OVERSAMPLE;
	int sides = stereo ? 2 : 1;
	// How far apart things are placed at full spread.
	const float WT_PAN = -0.7f, SAW_PAN = 0.7f, POSITION_APART = 0.06f, CUTOFF_APART = 0.15f;
	float wtGain[2] = {1.f, 1.f}, sawGain[2] = {1.f, 1.f}, position[2] = {in.position, in.position};
	if (stereo) {
		panGains(WT_PAN * spread, wtGain[0], wtGain[1]);
		panGains(SAW_PAN * spread, sawGain[0], sawGain[1]);
		position[0] = in.position - POSITION_APART * spread;
		position[1] = in.position + POSITION_APART * spread;
	}

	// ---- oscillators, at the fast rate
	float masterHz = clampf(FREQ_C4 * std::pow(2.f, clampf(in.pitch, -10.f, 10.f)), 0.01f, 20000.f);
	float wtHz = in.wtRatio ? masterHz * clampf(in.wtRatioValue, 0.25f, 32.f)
	                        : FREQ_C4 * std::pow(2.f, clampf(in.wtPitch, -10.f, 10.f));
	wtHz = clampf(wtHz, 0.01f, 0.45f * fast);
	float dm = masterHz / fast, dw = wtHz / fast;
	const float LEVEL_WT = 1.f, LEVEL_SAW = 0.7576f;
	bool samePosition = !stereo || spread <= 0.f;
	for (int k = 0; k < OVERSAMPLE; k++) {
		masterPhase += dm;
		wtPhase += dw;
		if (masterPhase >= 1.f) {
			masterPhase -= 1.f;
			// Hard sync: the wavetable starts again where the master did.
			wtPhase = masterPhase / dm * dw;
		}
		wtPhase -= std::floor(wtPhase);
		float saw = LEVEL_SAW * (2.f * masterPhase - 1.f);
		float wt0 = LEVEL_WT * wavetable(wtPhase, position[0]);
		side[0].fir[firAt] = wt0 * wtGain[0] + saw * sawGain[0];
		if (stereo) {
			float wt1 = samePosition ? wt0 : LEVEL_WT * wavetable(wtPhase, position[1]);
			side[1].fir[firAt] = wt1 * wtGain[1] + saw * sawGain[1];
		}
		firAt = (firAt + 1) % FIR_TAPS;
	}

	// ---- noise
	float noiseLevel = clampf(in.noiseLevel, 0.f, 1.f);
	float hiss[2] = {0.f, 0.f};
	if (noiseLevel > 0.f) {
		hiss[0] = noise.next(in.noise, sampleRate);
		if (stereo) {
			// With spread the right ear hears more and more of its own noise.
			float other = noiseRight.next(in.noise, sampleRate);
			float angle = spread * PI * 0.5f;
			hiss[1] = std::cos(angle) * hiss[0] + std::sin(angle) * other;
		}
	}

	// ---- gate: a ping lifts it, then it falls, fast at first and slower in
	// the tail. One envelope for both sides.
	float dt = 1.f / sampleRate;
	if (in.gateOpen) {
		rising = false;
		env += (1.f - env) * std::min(1.f, dt / 0.005f);
	}
	else if (rising) {
		env += dt / attackSeconds(in.attack);
		if (env >= 1.f) {
			env = 1.f;
			rising = false;
		}
	}
	else {
		float fastPart = decaySeconds(in.decay);
		float tau = fastPart * (4.f - 3.f * env);
		env -= env * std::min(1.f, dt / tau);
		if (env < 1e-5f)
			env = 0.f;
	}
	float gateHz = clampf(140.f * std::pow(110.f, env), 20.f, 0.45f * sampleRate);
	float gateA = 1.f - std::exp(-2.f * PI * gateHz / sampleRate);

	float drive = clampf(in.drive, 0.f, 1.f);
	float gain = std::pow(1.f + drive, 5.f);
	float res = clampf(in.resonance, 0.f, 1.f);
	float k = 10.f * res * res;
	if (k > 6.f)
		k = 6.f;
	float placeGain[2] = {1.f, 1.f};
	if (stereo)
		panGains(pan, placeGain[0], placeGain[1]);

	bool broken = false;
	for (int n = 0; n < sides; n++) {
		Side& sd = side[n];
		float osc = 0.f;
		for (int i = 0, j = firAt; i < FIR_TAPS; i++) {
			osc += h[i] * sd.fir[j];
			j = j + 1 == FIR_TAPS ? 0 : j + 1;
		}
		float mix = osc * 5.f + noiseLevel * hiss[n]; // volts

		// ---- filter: four low-pass stages in a loop, overdriven at the input
		float cutoff = in.cutoff + (stereo ? (n == 0 ? -CUTOFF_APART : CUTOFF_APART) * spread : 0.f);
		float cutoffHz = clampf(FREQ_C4 * std::pow(2.f, clampf(cutoff, -8.f, 8.f)), 10.f, 0.45f * sampleRate);
		float g = std::tan(PI * cutoffHz / sampleRate);
		float G = g / (1.f + g);
		float G2 = G * G, G4 = G2 * G2;
		float b = 1.f - G; // what each stage's memory contributes to its output
		float S = b * (G2 * G * sd.s[0] + G2 * sd.s[1] + G * sd.s[2] + sd.s[3]);
		float x = mix * 0.2f * gain;
		float u = std::tanh((x - k * S) / (1.f + k * G4));
		for (int i = 0; i < 4; i++) {
			float v = (u - sd.s[i]) * G;
			float y = v + sd.s[i];
			sd.s[i] = y + v;
			u = y;
		}
		float filtered = u * 5.f;

		// ---- the gate's low-pass closes as it falls
		sd.g1 += gateA * (filtered - sd.g1);
		sd.g2 += gateA * (sd.g1 - sd.g2);
		const float BLEED = 0.18f; // a little of the unfiltered sound when wide open
		out[n] = env * (sd.g2 + BLEED * env * env * (filtered - sd.g2)) * placeGain[n];
		broken = broken || !std::isfinite(out[n]);
	}
	if (!stereo)
		out[1] = out[0];
	if (broken) {
		reset();
		out[0] = out[1] = 0.f;
	}
}

} // namespace guthan
