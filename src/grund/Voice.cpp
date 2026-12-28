// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Voice.hpp"
#include <cmath>

namespace grund {

namespace {

const double PI = 3.14159265358979323846;
const float CROSSFADE = 0.004f;  // seconds a restart takes
const float DUCK_FALL = 0.002f;  // seconds a duck takes to bite
const float LEAN = 0.4f;         // how much of the other saw is in each side

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float fin(float v, float otherwise) { return std::isfinite(v) ? v : otherwise; }
inline float smooth(float u) { return u <= 0.f ? 0.f : (u >= 1.f ? 1.f : u * u * (3.f - 2.f * u)); }
inline double wrap(double p) { return p - std::floor(p); }

// The correction that takes the corner off a saw's step, so that it does not alias.
inline double blep(double t, double dt) {
	if (t < dt) {
		const double x = t / dt;
		return x + x - x * x - 1.;
	}
	if (t > 1. - dt) {
		const double x = (t - 1.) / dt;
		return x * x + x + x + 1.;
	}
	return 0.;
}
inline double saw(double p, double dt) { return 2. * p - 1. - blep(p, dt); }

// Where the sub sits and how it is made up, for a note at a pitch.
struct Plan {
	int lo = 0, hi = 0;          // octaves up, the two being crossfaded
	float wa = 1.f, wb = 0.f;    // their weights
	float a1 = 1.f, a23 = 0.f;   // the note, and each of its second and third harmonics
};

float leanOf(float hz, float even) {
	if (even <= 0.f)
		return 1.f;
	const float x = clampf(std::log2(hz / 30.f) / std::log2(160.f / 30.f), 0.f, 1.f);
	return std::pow(10.f, even * 9.f * (0.5f - x) / 20.f);
}

Plan planOf(float hz, float floorHz, float imply, float even) {
	Plan p;
	// Under the floor the sub is an octave up; over the three semitones above it the two are
	// crossfaded, and the same again an octave further down.
	const float o = std::log2(floorHz / hz) + 0.25f;
	if (o > 0.f) {
		const int n = (int) std::floor(o);
		const float r = o - (float) n;
		if (r < 0.25f) {
			p.lo = n;
			p.hi = n + 1;
			const float w = r / 0.25f;
			p.wa = std::cos(w * (float) PI * 0.5f);
			p.wb = std::sin(w * (float) PI * 0.5f);
		}
		else
			p.lo = p.hi = n + 1;
		if (p.lo > 3) {
			p.lo = p.hi = 3;
			p.wa = 1.f;
			p.wb = 0.f;
		}
		else if (p.hi > 3)
			p.hi = 3;
	}
	p.wa *= leanOf(hz * (float) (1 << p.lo), even);
	p.wb *= leanOf(hz * (float) (1 << p.hi), even);
	const float i = clampf(imply, 0.f, 1.f);
	p.a1 = 1.f - i;
	p.a23 = 0.5f * i;
	return p;
}

inline float tone(double phase, const Plan& p) {
	const double w = 2. * PI * phase;
	return p.a1 * (float) std::sin(w) + p.a23 * (float) (std::sin(2. * w) + std::sin(3. * w));
}

inline float shapeOf(double phase, const Plan& p) {
	float v = p.wa * tone(phase * (double) (1 << p.lo), p);
	if (p.wb != 0.f)
		v += p.wb * tone(phase * (double) (1 << p.hi), p);
	return v;
}

// The modified Bessel function a Kaiser window is made from.
double bessel(double x) {
	double sum = 1., term = 1.;
	for (int k = 1; k < 40; k++) {
		term *= (x / (2. * k)) * (x / (2. * k));
		sum += term;
	}
	return sum;
}

} // namespace

float subShape(double phase, float hz, float floorHz, float imply, float even, float* soundsAt) {
	const Plan p = planOf(hz, floorHz, imply, even);
	if (soundsAt)
		*soundsAt = hz * (float) (1 << (p.wb > p.wa ? p.hi : p.lo));
	return shapeOf(phase, p);
}

Voice::Voice() {
	// The filter that brings the top down from four times the rate: everything under 0.42 of the
	// sample rate kept, everything over 0.58 of it some 65 dB down.
	const int mid = (TAPS - 1) / 2;
	const double beta = 6.2, cut = 0.5 / OVER;
	double sum = 0.;
	for (int n = 0; n < TAPS; n++) {
		const double m = n - mid;
		const double sinc = m == 0. ? cut : std::sin(PI * cut * m) / (PI * m);
		const double r = m / mid;
		const double w = bessel(beta * std::sqrt(1. - r * r)) / bessel(beta);
		taps[n] = (float) (sinc * w);
		sum += taps[n];
	}
	for (int n = 0; n < TAPS; n++)
		taps[n] = (float) (taps[n] / sum);
	reset();
}

void Voice::setRate(float sampleRate) {
	sr = sampleRate > 1000.f ? sampleRate : 48000.f;
	reset();
}

void Voice::reset() {
	have = gateWas = gliding = noteSlides = false;
	cur = goal = -2.f;
	glideRate = 0.f;
	accent = 1.f;
	sinceGate = 0;
	stage = fStage = 0;
	level = fLevel = 0.f;
	follower = 0.f;
	armed = kickPatchedWas = false;
	ducking = falling = false;
	duckW = duckFrom = 0.f;
	duckT = fallT = 0;
	for (int i = 0; i < SLOTS; i++)
		slots[i] = Slot();
	slots[0].state = 2;
	slots[0].g = 1.f;
	restartCount = 0;
	for (int c = 0; c < 2; c++) {
		for (int i = 0; i < 4; i++)
			hp1[c][i] = hp2[c][i] = Svf();
		pre1[c] = Svf();
		for (int i = 0; i < 2; i++)
			lp[c][i] = Svf();
		for (int i = 0; i < TAPS; i++)
			hist[c][i] = 0.f;
	}
	histAt = 0;
	for (int i = 0; i < LATENCY; i++)
		held[i] = 0.f;
	heldAt = 0;
}

// A new wave starts at a place in its cycle. Every wave already sounding fades from where it is,
// and the new one comes up as they go, so that what is heard is always one wave's worth.
void Voice::restart(double phase) {
	int use = -1;
	for (int i = 0; i < SLOTS; i++) {
		Slot& s = slots[i];
		if (s.state == 0) {
			if (use < 0)
				use = i;
			continue;
		}
		s.g0 = s.g;
		s.u = 0.f;
		s.state = 3;
	}
	if (use < 0) { // none free: the quietest gives way
		use = 0;
		for (int i = 1; i < SLOTS; i++)
			if (slots[i].g < slots[use].g)
				use = i;
	}
	Slot& n = slots[use];
	n.p1 = n.p2 = wrap(phase);
	n.g = n.g0 = n.u = 0.f;
	n.state = 1;
	restartCount++;
}

void Voice::startGlide(float target, float glide) {
	goal = target;
	if (glide < 0.0005f || target == cur) {
		cur = target;
		gliding = false;
	}
	else {
		glideRate = std::fabs(target - cur) / glide;
		gliding = true;
	}
}

void Voice::setCoef(Coef& c, double g, double k) {
	c.k = k;
	c.a1 = 1. / (1. + g * (g + k));
	c.a2 = g * c.a1;
	c.a3 = g * c.a2;
}

inline void Voice::tick(Svf& s, const Coef& c, double x, double& low, double& high) {
	const double v3 = x - s.b;
	const double v1 = c.a1 * s.a + c.a2 * v3;
	const double v2 = s.b + c.a2 * s.a + c.a3 * v3;
	s.a = 2. * v1 - s.a;
	s.b = 2. * v2 - s.b;
	low = v2;
	high = x - c.k * v1 - v2;
}

void Voice::process(const Controls& c, Output& o) {
	o.kicked = false;

	// The kick. A trigger or the kick's own sound: it is a kick when it rises past 1 V, and not
	// again until it has fallen under half a volt, which after a trigger takes 30 ms.
	bool kick = false;
	if (c.kickPatched) {
		const float v = std::fabs(fin(c.kick, 0.f));
		follower = std::fmax(std::fmin(v, 100.f), follower * std::exp(-1.f / (0.010f * sr)));
		if (!kickPatchedWas)
			armed = false;
		if (armed && follower >= 1.f) {
			kick = true;
			armed = false;
		}
		else if (follower < 0.5f)
			armed = true;
	}
	else {
		follower = 0.f;
		armed = false;
	}
	kickPatchedWas = c.kickPatched;

	// The note. Pitch is read while the gate is held and as it rises, so that a note dying away
	// keeps its pitch, and a slide has somewhere to slide from.
	const float target = clampf(fin(c.pitch, -2.f), -6.f, 4.f);
	const float glide = clampf(fin(c.glide, 0.f), 0.f, 10.f);
	if (!have) {
		cur = goal = target;
		have = true;
	}
	if (c.gate && !gateWas) {
		noteSlides = c.slide;
		sinceGate = 0;
		accent = clampf(fin(c.accent, 1.f), 0.f, 1.f);
		if (noteSlides)
			startGlide(target, glide);
		else {
			cur = goal = target;
			gliding = false;
			if (c.startAtNote)
				restart(0.);
		}
		stage = 1;
		fStage = 1;
	}
	else if (c.gate) {
		sinceGate++;
		if (target != goal) {
			// a pitch that comes a moment after its gate belongs to that gate
			if (noteSlides || c.slide || (float) sinceGate > 0.002f * sr)
				startGlide(target, glide);
			else {
				cur = goal = target;
				gliding = false;
			}
		}
	}
	else if (gateWas && stage != 0)
		stage = 4;
	gateWas = c.gate;
	if (gliding) {
		const float step = glideRate / sr;
		if (std::fabs(goal - cur) <= step) {
			cur = goal;
			gliding = false;
		}
		else
			cur += goal > cur ? step : -step;
	}

	if (kick) {
		o.kicked = true;
		ducking = true;
		duckT = 0;
		duckFrom = duckW;
		if (c.lock)
			restart((double) clampf(fin(c.phase, 0.f), -4.f, 4.f));
		falling = true;
		fallT = 0;
	}

	// The pitch, with the fall after a kick.
	float octaves = cur;
	if (falling) {
		const float u = (float) fallT / (clampf(c.fallTime, 0.001f, 10.f) * sr);
		if (u >= 1.f)
			falling = false;
		else
			octaves += clampf(fin(c.fall, 0.f), 0.f, 6.f) * (1.f - u) * (1.f - u);
		fallT++;
	}
	const float hz = clampf(C4 * std::exp2(octaves), 5.f, 0.1f * sr);
	o.hz = hz;

	// The duck: down in 2 ms from wherever it was, and back at RETURN's pace.
	if (ducking) {
		const float t = (float) duckT / sr;
		if (t < DUCK_FALL)
			duckW = duckFrom + (1.f - duckFrom) * (0.5f - 0.5f * std::cos((float) PI * t / DUCK_FALL));
		else {
			const float u = (t - DUCK_FALL) / clampf(c.ret, 0.001f, 30.f);
			if (u >= 1.f) {
				duckW = 0.f;
				ducking = false;
			}
			else
				duckW = 1.f - smooth(u);
		}
		duckT++;
	}
	const float duckGain = 1.f - clampf(fin(c.duck, 0.f), 0.f, 1.f) * duckW;
	o.room = duckGain;

	// The envelopes.
	switch (stage) {
		case 1:
			level += 1.f / (clampf(c.a, 0.0005f, 30.f) * sr);
			if (level >= 1.f) {
				level = 1.f;
				stage = 2;
			}
			break;
		case 2: {
			const float s = clampf(c.s, 0.f, 1.f);
			level = s + (level - s) * std::exp(-4.f / (clampf(c.d, 0.001f, 60.f) * sr));
			break;
		}
		case 4:
			level *= std::exp(-4.f / (clampf(c.r, 0.001f, 60.f) * sr));
			if (level < 1e-4f) {
				level = 0.f;
				stage = 0;
			}
			break;
		default:
			break;
	}
	if (fStage == 1) {
		fLevel += 1.f / (clampf(c.fAtt, 0.0005f, 30.f) * sr);
		if (fLevel >= 1.f) {
			fLevel = 1.f;
			fStage = 2;
		}
	}
	else if (fStage == 2) {
		fLevel *= std::exp(-4.f / (clampf(c.fDec, 0.001f, 60.f) * sr));
		if (fLevel < 1e-4f) {
			fLevel = 0.f;
			fStage = 0;
		}
	}
	o.env = level;
	o.fenv = fLevel;

	// The waves' loudnesses, as restarts crossfade.
	const float fade = 1.f / (CROSSFADE * sr);
	for (int i = 0; i < SLOTS; i++) {
		Slot& s = slots[i];
		if (s.state == 1) {
			s.u += fade;
			s.g = smooth(s.u);
			if (s.u >= 1.f) {
				s.g = 1.f;
				s.state = 2;
			}
		}
		else if (s.state == 3) {
			s.u += fade;
			s.g = s.g0 * (1.f - smooth(s.u));
			if (s.u >= 1.f) {
				s.g = 0.f;
				s.state = 0;
			}
		}
	}

	// The sub, from the place each wave is at.
	const Plan plan = planOf(hz, clampf(fin(c.floorHz, 30.f), 1.f, 400.f), fin(c.imply, 0.f), clampf(fin(c.even, 0.f), 0.f, 1.f));
	o.subHz = hz * (float) (1 << (plan.wb > plan.wa ? plan.hi : plan.lo));
	float sub = 0.f;
	for (int i = 0; i < SLOTS; i++)
		if (slots[i].state != 0)
			sub += slots[i].g * shapeOf(slots[i].p1, plan);

	// The top: two saws from the same places, four samples to one.
	const double rate4 = (double) sr * OVER;
	const double d1 = (double) hz / rate4;
	const float cents = clampf(fin(c.reese, 0.f), 0.f, 100.f);
	const double d2 = d1 * std::exp2((double) cents / 1200.);
	const double wave = clampf(fin(c.wave, 0.f), 0.f, 1.f);

	Coef hp[4], lo[2], soft;
	{
		static const double Q[4] = {0.50979558, 0.60134489, 0.89997622, 2.56291545}; // eight poles, as flat as can be
		const double fc = std::fmin((double) clampf(fin(c.split, 2.f), 1.f, 8.f) * hz, 0.2 * rate4);
		const double g = std::tan(PI * fc / rate4);
		for (int i = 0; i < 4; i++)
			setCoef(hp[i], g, 1. / Q[i]);
		const float hard = 0.4f + 0.6f * accent;
		const float up = clampf(fin(c.cutoff, 3.f), -6.f, 15.f) - 3.f + 6.f * clampf(fin(c.env, 0.f), 0.f, 1.f) * fLevel * hard;
		const double fl = std::fmin(std::fmax(8. * hz * std::exp2((double) up), 20.), std::fmin(20000., 0.45 * sr));
		const double gl = std::tan(PI * fl / rate4);
		const double res = clampf(fin(c.res, 0.f), 0.f, 1.f);
		setCoef(lo[0], gl, 1. / (0.7071 + res * res * 11.));
		setCoef(lo[1], gl, 1. / 0.7071);
		// The saws' steps are rounded off before the drive, far above what is heard of them, so
		// that the drive has no edge to fold into frequencies that were never there.
		setCoef(soft, std::tan(PI * std::fmin(10000., 0.2 * sr) / rate4), 1. / 0.7071);
	}

	const float drive = clampf(fin(c.drive, 0.f), 0.f, 1.f);
	const double into = 0.5 + 0.5 * accent;       // a harder note meets the drive harder
	const double pre = 1. + drive * drive * 39.;  // to 32 dB
	const double bias = 0.3 * drive;
	const double warmNorm = 1. / std::tanh(0.5 * pre), warmOff = std::tanh(bias);
	const double hardNorm = 1. / std::fmin(1., 0.5 * pre);
	const double folds = 1. + drive * 7.;
	const double foldNorm = 1. / std::sin(std::fmin(PI * 0.5, PI * 0.25 * folds));

	float top[2] = {0.f, 0.f};
	for (int k = 0; k < OVER; k++) {
		double s1 = 0., s2 = 0.;
		for (int i = 0; i < SLOTS; i++) {
			Slot& s = slots[i];
			if (s.state == 0)
				continue;
			double a = saw(s.p1, d1), b = saw(s.p2, d2);
			if (wave > 0.) {
				a -= wave * saw(wrap(s.p1 + 0.5), d1);
				b -= wave * saw(wrap(s.p2 + 0.5), d2);
			}
			s1 += s.g * a;
			s2 += s.g * b;
			s.p1 += d1;
			if (s.p1 >= 1.)
				s.p1 -= 1.;
			s.p2 += d2;
			if (s.p2 >= 1.)
				s.p2 -= 1.;
		}
		const double in[2] = {(s1 + LEAN * s2) / (1. + LEAN), (s2 + LEAN * s1) / (1. + LEAN)};
		for (int ch = 0; ch < 2; ch++) {
			double x = in[ch], low, high;
			for (int i = 0; i < 4; i++) { // the lows cut, before the drive
				tick(hp1[ch][i], hp[i], x, low, high);
				x = high;
			}
			tick(pre1[ch], soft, x, low, high);
			x = low * into;
			switch (c.kind) {
				case 1:
					x = std::fmax(-1., std::fmin(1., 0.5 * pre * x)) * hardNorm;
					break;
				case 2:
					x = std::sin(PI * 0.25 * folds * x) * foldNorm;
					break;
				default:
					x = (std::tanh(0.5 * pre * x + bias) - warmOff) * warmNorm;
					break;
			}
			for (int i = 0; i < 2; i++) {
				tick(lp[ch][i], lo[i], x, low, high);
				x = low;
			}
			// a ceiling, for a filter that rings: straight to a height of one, bent to one and a half
			const double mag = std::fabs(x);
			if (mag > 1.)
				x = (x < 0. ? -1. : 1.) * (1. + 0.5 * std::tanh((mag - 1.) * 2.));
			for (int i = 0; i < 4; i++) { // and the lows cut again, after everything
				tick(hp2[ch][i], hp[i], x, low, high);
				x = high;
			}
			hist[ch][histAt] = (float) x;
		}
		if (++histAt >= TAPS)
			histAt = 0;
		// Brought down with the filter's middle on the first of the four, so that the top is
		// exactly twelve samples behind.
		if (k == 0)
			for (int ch = 0; ch < 2; ch++) {
				float sum = 0.f;
				int at = histAt; // the oldest
				for (int n = 0; n < TAPS; n++) {
					sum += taps[n] * hist[ch][at];
					if (++at >= TAPS)
						at = 0;
				}
				top[ch] = sum;
			}
	}
	// With REESE at nothing the second saw comes back into step with the first.
	if (cents < 0.01f) {
		const double pull = 1. - std::exp(-1. / (0.05 * sr));
		for (int i = 0; i < SLOTS; i++) {
			Slot& s = slots[i];
			if (s.state == 0)
				continue;
			double diff = s.p1 - s.p2;
			diff -= std::floor(diff + 0.5);
			s.p2 = wrap(s.p2 + diff * pull);
		}
	}

	// The sub waits the twelve samples the top took to come down, so the two stay in step.
	const float subLate = held[heldAt];
	held[heldAt] = sub;
	if (++heldAt >= LATENCY)
		heldAt = 0;

	const float loud = level * (0.25f + 0.75f * accent);
	const float topDuck = c.duckSubOnly ? 1.f : duckGain;
	o.sub = subLate * SUB_VOLTS * clampf(fin(c.sub, 0.f), 0.f, 1.f) * loud * duckGain;
	const float topGain = TOP_VOLTS * clampf(fin(c.top, 0.f), 0.f, 1.f) * loud * topDuck;
	o.topL = top[0] * topGain;
	o.topR = top[1] * topGain;
	if (!std::isfinite(o.sub) || !std::isfinite(o.topL) || !std::isfinite(o.topR)) {
		const float keepRate = sr;
		reset();
		sr = keepRate;
		o.sub = o.topL = o.topR = 0.f;
	}
}

} // namespace grund
