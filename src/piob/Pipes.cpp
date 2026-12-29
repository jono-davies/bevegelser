// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Pipes.hpp"
#include <algorithm>
#include <cmath>

namespace piob {

namespace {

const float PI = 3.14159265358979f;
const int SEMIS[NOTES] = {-2, 0, 2, 4, 5, 7, 9, 10, 12};
const float SETTLE = 0.0015f; // a pitch is read this long after its gate, or after it moves
const float HIGH_A_FLAT = 15.f; // cents

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

// A reed's wave is a sum of harmonics. Each has a place in the cycle of its own, fixed, so
// that the wave is not one tall spike: PHASE[k] is that place, and LOGK[k] is log(k + 1).
struct Tables {
	float cosPhase[DRONE_PARTIALS], sinPhase[DRONE_PARTIALS], logK[DRONE_PARTIALS];
	Tables() {
		for (int k = 0; k < DRONE_PARTIALS; k++) {
			const float phase = 0.11f * PI * (float) k * (float) (k + 1);
			cosPhase[k] = std::cos(phase);
			sinPhase[k] = std::sin(phase);
			logK[k] = std::log((float) (k + 1));
		}
	}
};
const Tables TABLES;

// The harmonics of a reed on a tube, for a note at f0: a slope from the reed, peaks from the
// tube that stay where they are whatever the note, and all of it brought to one loudness.
struct Tube {
	float slope;       // each harmonic is its number to the power of minus this
	float even;        // what is left of the even harmonics
	int peaks;
	float at[3], height[3], width[3];
	float top;         // above this it falls away
};

void shape(float f0, float nyquist, int partials, const Tube& t, float rms, float* a, float* b, int& count) {
	float amp[DRONE_PARTIALS];
	float sum = 0.f;
	count = 0;
	for (int k = 0; k < partials; k++) {
		const float f = f0 * (float) (k + 1);
		amp[k] = 0.f;
		if (f >= nyquist || !(f0 > 0.f))
			continue;
		float x = std::exp(-t.slope * TABLES.logK[k]);
		if (k % 2 == 1)
			x *= t.even;
		float lift = 1.f;
		for (int i = 0; i < t.peaks; i++) {
			const float d = (f - t.at[i]) / t.width[i];
			lift += t.height[i] / (1.f + d * d);
		}
		const float r = f / t.top;
		x *= lift / (1.f + r * r * r * r);
		amp[k] = x;
		sum += x * x;
		count = k + 1;
	}
	const float scale = sum > 0.f ? rms * std::sqrt(2.f / sum) : 0.f;
	for (int k = 0; k < partials; k++) {
		a[k] = amp[k] * scale * TABLES.cosPhase[k];
		b[k] = amp[k] * scale * TABLES.sinPhase[k];
	}
}

} // namespace

int nearestNote(float volts) {
	if (!std::isfinite(volts))
		return LOW_A;
	float s = (clampf(volts, -12.f, 12.f) - LOW_A_VOLTS) * 12.f;
	while (s > 12.5f)
		s -= 12.f;
	while (s < -2.5f)
		s += 12.f;
	int best = 0;
	float least = 1e9f;
	for (int i = 0; i < NOTES; i++) {
		const float d = std::fabs(s - (float) SEMIS[i]);
		if (d <= least + 1e-3f) { // half way between two goes to the upper
			least = d;
			best = i;
		}
	}
	return best;
}

double ratio(int note, int scale) {
	static const double now[NOTES] = {7. / 8., 1., 9. / 8., 5. / 4., 4. / 3., 3. / 2., 5. / 3., 7. / 4., 2.};
	static const double old[NOTES] = {8. / 9., 1., 9. / 8., 5. / 4., 27. / 20., 3. / 2., 5. / 3., 9. / 5., 2.};
	note = note < 0 ? 0 : (note >= NOTES ? NOTES - 1 : note);
	if (scale == EQUAL)
		return std::exp2((double) SEMIS[note] / 12.);
	const double r = scale == OLD ? old[note] : now[note];
	return note == HIGH_A ? r * std::exp2(-(double) HIGH_A_FLAT / 1200.) : r;
}

const char* noteName(int note) {
	static const char* const names[NOTES] = {"LOW G", "LOW A", "B", "C", "D", "E", "F", "HIGH G", "HIGH A"};
	return note >= 0 && note < NOTES ? names[note] : "";
}

const char* ornamentName(int kind) {
	static const char* const names[ORNAMENTS] = {
		"", "G GRACENOTE", "D GRACENOTE", "E GRACENOTE", "HIGH A GRACENOTE", "STRIKE",
		"DOUBLING", "HALF DOUBLING", "THROW", "GRIP", "TAORLUATH", "BIRL"};
	return kind >= 0 && kind < ORNAMENTS ? names[kind] : "";
}

namespace {

// The note a strike touches: the one a finger falls to, under the note.
const int STRIKE_TO[NOTES] = {-1, LOW_G, LOW_G, LOW_G, LOW_G, LOW_A, E, F, HIGH_G};

void strikeOn(Movement& m, int from, int to, float cut) {
	if (STRIKE_TO[to] < 0)
		return; // nothing under low G
	m.kind = STRIKE;
	if (from != to)
		m.add(to, cut); // land on it, then touch
	m.add(STRIKE_TO[to], cut);
}

// One gracenote. It has to be above both the note left and the note come to, or it is not heard.
void single(Movement& m, int from, int to, bool accented, float cut) {
	const int over = std::max(from, to);
	static const int light[4] = {D, E, HIGH_G, HIGH_A};
	static const int heavy[2] = {HIGH_G, HIGH_A};
	static const int kinds[NOTES] = {0, 0, 0, 0, GRACE_D, GRACE_E, 0, GRACE_G, GRACE_A};
	const int* tries = accented ? heavy : light;
	const int n = accented ? 2 : 4;
	for (int i = 0; i < n; i++)
		if (tries[i] > over) {
			m.kind = kinds[tries[i]];
			m.add(tries[i], cut);
			return;
		}
	strikeOn(m, from, to, cut); // from or to high A: nothing is above it
}

void doubling(Movement& m, int from, int to, float cut) {
	m.kind = DOUBLING;
	if (to == HIGH_A) {
		if (from != HIGH_A)
			m.add(HIGH_A, cut);
		m.add(HIGH_G, cut);
		return;
	}
	if (to == HIGH_G) {
		if (from != HIGH_A)
			m.add(HIGH_A, cut);
		m.add(HIGH_G, cut);
		m.add(F, cut);
		return;
	}
	const int second = to <= C ? D : to + 1;
	if (from >= HIGH_G)
		m.kind = HALF_DOUBLING; // a G gracenote from high G or high A would not be heard
	else
		m.add(HIGH_G, cut);
	m.add(to, cut);
	m.add(second, cut);
}

void grip(Movement& m, int from, float cut) {
	m.kind = GRIP;
	if (from != LOW_G)
		m.add(LOW_G, cut);
	m.add(from == D ? B : D, 0.6f * cut); // from D the little note is a B
	m.add(LOW_G, cut);
}

} // namespace

Movement choose(int from, int to, bool accented, float grace, float cut, bool& turn) {
	Movement m;
	from = std::max(0, std::min(NOTES - 1, from));
	to = std::max(0, std::min(NOTES - 1, to));
	if (!(grace >= 0.02f))
		return m;
	const bool same = from == to;
	const int weight = grace < 0.4f ? 0 : (grace < 0.7f ? 1 : 2);

	// what an unaccented note gets, unless GRACE is high enough for more
	auto lightly = [&]() {
		if (same && to != LOW_G)
			strikeOn(m, from, to, cut);
		else
			single(m, from, to, false, cut);
	};

	if (!accented) {
		if (weight == 0 && !same && grace < 0.2f)
			return m; // a plain change of note
		if (weight == 2 && grace >= 0.85f)
			doubling(m, from, to, cut);
		else
			lightly();
		return m;
	}
	if (weight == 0) {
		single(m, from, to, true, cut);
		return m;
	}
	if (weight == 1) {
		doubling(m, from, to, cut);
		return m;
	}
	// the heavy movements, where the notes allow them
	if (to == D && from != D) {
		m.kind = THROW;
		if (from != LOW_G)
			m.add(LOW_G, cut);
		m.add(D, 0.6f * cut);
		m.add(C, cut);
		return m;
	}
	if (to == LOW_A) {
		m.kind = BIRL;
		if (from != LOW_A)
			m.add(LOW_A, cut);
		m.add(LOW_G, cut);
		m.add(LOW_A, cut);
		m.add(LOW_G, cut);
		return m;
	}
	if (to >= B && to <= F) {
		turn = !turn;
		if (!turn) {
			doubling(m, from, to, cut);
			return m;
		}
		grip(m, from, cut);
		if (to < E) {
			m.kind = TAORLUATH; // a grip, and an E gracenote
			m.add(E, 0.6f * cut);
		}
		return m;
	}
	doubling(m, from, to, cut); // low G, high G, high A
	return m;
}

void Output::mix(bool stereo, float& left, float& right) const {
	auto rail = [](float x) {
		const float mag = std::fabs(x);
		if (mag <= 8.f)
			return x;
		const float over = 8.f + 2.f * std::tanh((mag - 8.f) * 0.5f);
		return x < 0.f ? -over : over;
	};
	const float middle = chanter + bass;
	if (stereo) {
		left = rail(middle + 1.5f * tenor[0] + 0.5f * tenor[1]);
		right = rail(middle + 0.5f * tenor[0] + 1.5f * tenor[1]);
	}
	else
		left = right = rail(middle + tenor[0] + tenor[1]);
}

Pipes::Pipes() { reset(); }

void Pipes::setRate(float r) {
	rate = r > 1000.f ? r : 1000.f;
	dt = 1.f / rate;
}

void Pipes::reset() {
	started = wasGate = pending = everStruck = false;
	settle = lowFor = gap = candidateFor = 0.f;
	held = candidate = melody = sounding = LOW_A;
	ornament = PLAIN;
	queued = at = 0;
	left = 0.f;
	turn = false;
	fill = lean = wander = warmth = breath = 0.;
	pressure = wanderTo = wanderFor = 0.f;
	logHz = 0.;
	logSet = false;
	clock = 0;
	shapedNote = -1;
	for (int r = 0; r < REEDS; r++) {
		on[r] = shut[r] = false;
		gain[r] = 0.f;
		phase[r] = 0.37 * r; // no two reeds begin at the same place in their wave
		live[r] = want[r] = shrink[r] = 0;
		for (int k = 0; k < DRONE_PARTIALS; k++)
			cur[r][0][k] = cur[r][1][k] = to[r][0][k] = to[r][1][k] = 0.f;
	}
}

// A note of the tune begins: choose what parts it from the last, and give it to the fingers.
void Pipes::strike(int note, bool accented, const Controls& c) {
	const float cut = clampf(c.cut, 0.015f, 0.12f);
	const Movement m = choose(melody, note, accented, c.grace, cut, turn);
	const float loose = 1.f - clampf(c.hand, 0.f, 1.f);
	queued = 0;
	if (loose > 0.f) {
		// Fingers that do not move as one: for an instant a note that is neither sounds.
		if (note != melody && rng.uniform() < 0.5f * loose) {
			const int lo = std::min(note, melody), hi = std::max(note, melody);
			int between = hi - lo >= 2 ? (lo + hi) / 2 : (hi < NOTES - 1 ? hi + 1 : lo - 1);
			between = std::max(0, std::min(NOTES - 1, between));
			queue[queued].note = between;
			queue[queued].seconds = 0.008f + 0.017f * rng.uniform();
			queued++;
		}
	}
	for (int i = 0; i < m.count; i++) {
		queue[queued] = m.steps[i];
		if (loose > 0.f)
			queue[queued].seconds = std::max(0.008f, m.steps[i].seconds * (1.f + 0.6f * loose * rng.bipolar()));
		queued++;
	}
	ornament = m.kind;
	melody = note;
	at = 0;
	if (queued > 0) {
		sounding = queue[0].note;
		left = queue[0].seconds;
	}
	else
		sounding = note;
}

void Pipes::shapeChanter(float hz, const Controls& c) {
	// A narrow pulse from the double reed, and three peaks from the bore. By guess: no measured
	// spectrum was found.
	const float reed = clampf(c.reed, 0.f, 1.f);
	const float lift = std::exp2(clampf(c.bright, 0.f, 1.f) - 0.5f);
	Tube t;
	t.slope = 1.5f - reed;
	t.even = 1.f;
	t.peaks = 3;
	t.at[0] = 1100.f * lift;
	t.at[1] = 2500.f * lift;
	t.at[2] = 4200.f * lift;
	t.height[0] = 2.5f;
	t.height[1] = 2.f;
	t.height[2] = 1.f;
	t.width[0] = 250.f * lift;
	t.width[1] = 400.f * lift;
	t.width[2] = 600.f * lift;
	t.top = 9000.f * lift;
	int count = 0;
	shape(hz, 0.45f * rate, CHANTER_PARTIALS, t, 1.6f, to[CHANTER][0], to[CHANTER][1], count);
	want[CHANTER] = count;
}

void Pipes::shapeDrone(int reed, float hz, const Controls& c) {
	// A single reed on a straight bore: the odd harmonics lead when it is hollow, and all of
	// them are there when it buzzes. By guess too.
	const float drone = clampf(c.drone, 0.f, 1.f);
	Tube t;
	t.slope = 1.4f - 0.8f * drone;
	t.even = 0.25f + 0.75f * drone;
	t.peaks = 2;
	t.at[0] = 450.f;
	t.at[1] = 1400.f;
	t.height[0] = 1.5f;
	t.height[1] = 1.f;
	t.width[0] = 200.f;
	t.width[1] = 400.f;
	t.top = 6000.f;
	int count = 0;
	shape(hz, 0.45f * rate, DRONE_PARTIALS, t, reed == BASS ? 1.05f : 0.8f, to[reed][0], to[reed][1], count);
	want[reed] = count;
}

// One sample of a reed: its harmonics turned round together, each moving to where it is wanted.
float Pipes::sing(int r, float hz, float smooth) {
	phase[r] += (double) hz * (double) dt;
	phase[r] -= std::floor(phase[r]);
	if (want[r] >= live[r]) {
		live[r] = want[r];
		shrink[r] = 0;
	}
	else if (++shrink[r] > (int) (0.03f * rate)) { // the ones no longer wanted have died away
		for (int k = want[r]; k < live[r]; k++)
			cur[r][0][k] = cur[r][1][k] = 0.f;
		live[r] = want[r];
		shrink[r] = 0;
	}
	const float angle = 2.f * PI * (float) phase[r];
	const float c1 = std::cos(angle), s1 = std::sin(angle);
	float co = 1.f, si = 0.f, sum = 0.f;
	float* a = cur[r][0];
	float* b = cur[r][1];
	const float* ta = to[r][0];
	const float* tb = to[r][1];
	const int n = live[r];
	for (int k = 0; k < n; k++) {
		const float next = co * c1 - si * s1;
		si = si * c1 + co * s1;
		co = next;
		a[k] += (ta[k] - a[k]) * smooth;
		b[k] += (tb[k] - b[k]) * smooth;
		sum += a[k] * si + b[k] * co;
	}
	return sum;
}

void Pipes::process(const Controls& c, Output& out) {
	out.note = out.cut = false;

	// ---- the tune: when a note begins
	const int reading = nearestNote(c.pitch);
	const bool gate = c.gatePatched ? c.gate : true;
	if (!started) {
		started = true;
		held = candidate = melody = sounding = reading;
		wasGate = gate;
		lowFor = gate ? 0.f : 1.f;
	}
	if (gate && !wasGate) {
		pending = true;
		settle = SETTLE;
		gap = lowFor;
	}
	if (gate) {
		lowFor = 0.f;
		if (pending) {
			settle -= dt;
			if (settle <= 0.f) {
				pending = false;
				// With nothing at ACCENT, a note struck after the gate was down is the accented one.
				const bool accented = c.accentPatched ? c.accent : gap >= 0.005f;
				strike(reading, accented, c);
				held = candidate = reading;
				out.note = true;
				everStruck = true;
			}
		}
		else if (reading != held) {
			// a pitch that moves while the gate is held is a note too, once it has stayed a moment
			if (reading != candidate) {
				candidate = reading;
				candidateFor = 0.f;
			}
			candidateFor += dt;
			if (candidateFor >= SETTLE) {
				strike(reading, c.accentPatched ? c.accent : false, c);
				held = reading;
				out.note = true;
			}
		}
		else
			candidate = held;
	}
	else {
		lowFor += dt;
		pending = false;
	}
	wasGate = gate;

	// ---- the fingers
	if (at < queued) {
		if (out.note)
			out.cut = true; // the first of them began with the note
		left -= dt;
		if (left <= 0.f) {
			at++;
			if (at < queued) {
				sounding = queue[at].note;
				left += queue[at].seconds;
				out.cut = true;
			}
			else
				sounding = melody;
		}
	}

	// ---- the bag
	const float steady = clampf(c.steady, 0.f, 1.f);
	const double goal = c.play ? 1. : 0.;
	fill += (goal - fill) * -std::expm1(-(double) dt / (goal > fill ? FILL : EMPTY));
	breath += (double) dt / (double) BREATH;
	breath -= std::floor(breath);
	// blown in for the first part of the round, and sinking while the piper breathes
	const float b = breath < 0.64 ? -std::cos(PI * (float) breath / 0.64f) : std::cos(PI * ((float) breath - 0.64f) / 0.36f);
	wanderFor -= dt;
	if (wanderFor <= 0.f) {
		wanderFor = 0.7f;
		wanderTo = steady < 1.f ? rng.bipolar() : 0.f;
	}
	wander += (wanderTo - wander) * -std::expm1(-(double) dt / 0.6);
	const float loose = 1.f - steady;
	// what is patched in leans on the bag, which gives a little before it passes it on
	lean += (clampf(c.pressure, -10.f, 10.f) * 0.2 - lean) * -std::expm1(-(double) dt / 0.03);
	pressure = clampf((float) (fill * (MARK + loose * (0.2 * b + 0.08 * wander)) + lean), 0.f, 2.f);

	// ---- which reeds sound
	for (int r = 0; r < REEDS; r++) {
		if (r == CHANTER) {
			if (pressure > CHANTER_IN)
				on[r] = true;
			else if (pressure < CHOKE_LINE)
				on[r] = false;
		}
		else {
			if (pressure > (r == BASS ? BASS_SHUT : TENORS_SHUT))
				shut[r] = true;
			else if (pressure < DRONES_BACK)
				shut[r] = false;
			if (pressure > DRONES_IN)
				on[r] = true;
			else if (pressure < DRONES_OUT)
				on[r] = false;
		}
		const bool sounds = on[r] && !shut[r];
		const float time = r == CHANTER ? (sounds ? 0.025f : 0.04f) : (sounds ? 0.15f : 0.12f);
		gain[r] += ((sounds ? 1.f : 0.f) - gain[r]) * (1.f - std::exp(-dt / time));
	}

	// ---- the chanter warms as it is played
	if (on[CHANTER])
		warmth += (1. - warmth) * (double) dt / WARM_TIME;
	else
		warmth -= warmth * (double) dt / COOL_TIME;
	const float warmCents = clampf(c.warm, 0.f, 1.f) * WARM_CENTS * (float) warmth;

	// ---- where each reed is
	const float lowA = 440.f * std::exp2(clampf(c.tune, -36.f, 36.f) / 12.f);
	const float off = clampf(pressure - MARK, -0.5f, 0.6f);
	const float chanterCents = warmCents + LEAN[CHANTER] * off;
	const float chanterA = lowA * std::exp2(chanterCents / 1200.f);
	const int scale = c.scale < 0 ? 0 : (c.scale >= SCALES ? SCALES - 1 : c.scale);
	const float chanterHz = chanterA * (float) ratio(sounding, scale);
	// a finger opens a hole in under a millisecond: the note steps, it does not slide
	const double wantLog = std::log2((double) chanterHz);
	if (!logSet) {
		logHz = wantLog;
		logSet = true;
	}
	logHz += (wantLog - logHz) * -std::expm1(-(double) dt / 0.0006);
	float hz[REEDS];
	hz[CHANTER] = (float) std::exp2(logHz);
	// well under the mark a drone is flat and groans up to its note, or down from it
	const float low = std::max(0.f, 0.7f - pressure);
	const float groan = 900.f * low * low;
	for (int d = 0; d < 3; d++) {
		const int r = TENOR1 + d;
		const float cents = clampf(c.slide[d], -100.f, 100.f) + LEAN[r] * off - groan;
		hz[r] = lowA * (r == BASS ? 0.25f : 0.5f) * std::exp2(cents / 1200.f);
	}

	// ---- their harmonics
	if (sounding != shapedNote || (clock & 15) == 0) {
		shapeChanter(chanterHz, c);
		shapedNote = sounding;
	}
	if ((clock & 63) == 0)
		for (int r = TENOR1; r < REEDS; r++)
			shapeDrone(r, hz[r], c);
	clock++;

	const float quick = 1.f - std::exp(-dt / 0.0006f), slow = 1.f - std::exp(-dt / 0.005f);
	float voice[REEDS];
	for (int r = 0; r < REEDS; r++) {
		if (gain[r] < 1e-5f && !(on[r] && !shut[r])) {
			voice[r] = 0.f;
			phase[r] += (double) hz[r] * (double) dt;
			phase[r] -= std::floor(phase[r]);
			continue;
		}
		voice[r] = gain[r] * sing(r, hz[r], r == CHANTER ? quick : slow);
	}

	out.chanter = clampf(c.chanter, 0.f, 1.f) * voice[CHANTER];
	const float tenors = clampf(c.tenors, 0.f, 1.f);
	out.tenor[0] = tenors * voice[TENOR1];
	out.tenor[1] = tenors * voice[TENOR2];
	out.bass = clampf(c.bass, 0.f, 1.f) * voice[BASS];
	// While the chanter is silent the pressure is not pulling at it: LOW A says where it will be on the mark.
	out.lowA = std::log2((on[CHANTER] ? chanterA : lowA * std::exp2(warmCents / 1200.f)) / C4);
	out.pressure = pressure;
	out.choke = pressure >= DRONES_OUT && !on[CHANTER];
	out.melody = melody;
	out.sounding = sounding;
	out.ornament = ornament;
	out.gracing = at < queued;
	out.warmCents = warmCents;
	for (int r = 0; r < REEDS; r++) {
		out.on[r] = on[r] && !shut[r];
		out.hz[r] = hz[r];
	}
}

} // namespace piob
