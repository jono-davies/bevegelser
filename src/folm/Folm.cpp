// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Folm.hpp"
#include <algorithm>

namespace folm {

static inline float finite(float x, float otherwise) { return std::isfinite(x) ? x : otherwise; }
static inline float unit(float x) { return std::max(0.f, std::min(1.f, finite(x, 0.f))); }
static inline float signedUnit(float x) { return std::max(-1.f, std::min(1.f, finite(x, 0.f))); }

const char* modeName(int mode) { return mode == STRUM ? "STRUM" : "HAND"; }

const char* directionName(int direction) {
	static const char* const names[NUM_DIRECTIONS] = {"RISE", "FALL", "ALT", "IN", "OUT", "PLAYED"};
	return names[std::max(0, std::min((int) NUM_DIRECTIONS - 1, direction))];
}

// ---------------------------------------------------------------- laws

float spanSeconds(float knob) {
	knob = unit(knob);
	return knob * knob * knob;
}

float lengthSeconds(float knob) { return 0.01f * std::pow(400.f, unit(knob)); }

float bassSeconds(float knob) {
	knob = signedUnit(knob);
	return (knob < 0.f ? -0.2f : 0.2f) * knob * knob;
}

float curvePower(float curve) { return std::pow(2.f, 1.5f * signedUnit(curve)); }

// The softest note is a hammer at 1 m/s and the hardest one at 5 m/s; the
// key's time is 160 ms at the first and 25 ms at the second.
float travelSeconds(float loudness) { return 0.160f * std::pow(1.f + 4.f * unit(loudness), -1.153f); }

float touchSeconds(float loudness, float touch) { return unit(touch) * (travelSeconds(loudness) - travelSeconds(1.f)); }

int chordNotes(int chord, int count, int* semis) {
	chord = std::max(0, std::min(draen::NUM_PRESETS - 1, chord));
	count = std::max(1, std::min((int) NOTES, count));
	int own[draen::SAWS];
	for (int i = 0; i < draen::SAWS; i++)
		own[i] = draen::PRESETS[chord].semis[i];
	std::sort(own, own + draen::SAWS);
	const int distinct = (int) (std::unique(own, own + draen::SAWS) - own);
	int n = 0;
	for (int i = 0; i < distinct && n < count; i++)
		semis[n++] = own[i];
	for (int octave = 1; n < count && octave < 16; octave++)
		for (int i = 0; i < distinct && n < count; i++)
			if (own[i] + 12 * octave > semis[n - 1])
				semis[n++] = own[i] + 12 * octave;
	return n;
}

static inline uint32_t step(uint32_t& state) {
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	return state;
}
static inline float uniformOf(uint32_t& state) { return (float) (step(state) >> 8) * (1.f / 16777216.f); }
static inline uint32_t stirred(uint32_t seed, uint32_t with) {
	uint32_t state = (seed ^ with) * 2654435761u;
	state = state ? state : 1u;
	for (int i = 0; i < 8; i++)
		step(state);
	return state ? state : 1u;
}

Habits habitsOf(uint32_t player) {
	// By the finger, thumb to little finger. That the ring and little
	// fingers are the weaker and the less steady is as any pianist finds;
	// the sizes are not measured from anyone.
	static const float STRONG[5] = {0.f, -0.03f, 0.f, -0.12f, -0.15f};
	static const float STEADY[5] = {1.f, 1.f, 1.f, 1.4f, 1.5f};
	static const float LATE[5] = {0.f, 0.f, 0.f, 0.002f, 0.001f};
	Habits h;
	uint32_t state = stirred(player, 0x68616e64u);
	for (int hand = 0; hand < 2; hand++) {
		for (int f = 1; f <= 5; f++) {
			const int slot = hand == 0 ? 5 - f : 4 + f;
			h.late[slot] = LATE[f - 1] + 0.006f * uniformOf(state);
			h.strong[slot] = STRONG[f - 1] + 0.08f * (uniformOf(state) - 0.5f);
			h.steady[slot] = STEADY[f - 1] * (0.85f + 0.3f * uniformOf(state));
			h.lift[slot] = 0.010f * uniformOf(state);
		}
	}
	float quickest = h.late[0];
	for (int s = 1; s < FINGERS; s++)
		quickest = std::min(quickest, h.late[s]);
	for (int s = 0; s < FINGERS; s++)
		h.late[s] -= quickest;
	return h;
}

void fingersFor(const float* volts, int count, int* finger) {
	// The fingers a hand puts on a chord of so many notes, thumb as 1.
	static const int ON[5][5] = {{1}, {1, 5}, {1, 3, 5}, {1, 2, 3, 5}, {1, 2, 3, 4, 5}};
	count = std::max(0, std::min((int) NOTES, count));
	auto right = [&](int from, int m) {
		for (int j = 0; j < m; j++)
			finger[from + j] = m == 1 ? 9 : 4 + ON[m - 1][j];
	};
	auto left = [&](int from, int m) {
		for (int j = 0; j < m; j++)
			finger[from + j] = m == 1 ? 0 : 5 - ON[m - 1][m - 1 - j];
	};
	if (count <= 0)
		return;
	if (count <= 5 && volts[count - 1] - volts[0] <= 16.f / 12.f + 1e-4f) {
		for (int j = 0; j < count; j++)
			finger[j] = 4 + ON[count - 1][j];
		return;
	}
	int part = -1;
	float widest = -1.f;
	for (int s = std::max(1, count - 5); s <= std::min(5, count - 1); s++) {
		const float gap = volts[s] - volts[s - 1];
		const bool nearer = std::abs(2 * s - count) < std::abs(2 * part - count);
		if (gap > widest + 1e-4f || (std::fabs(gap - widest) <= 1e-4f && nearer)) {
			widest = gap;
			part = s;
		}
	}
	left(0, part);
	right(part, count - part);
}

// ---------------------------------------------------------------- the player

float Player::uniform() { return uniformOf(rng); }

// Near enough to a bell curve, and it cannot throw a wild one.
float Player::normal() { return (uniform() + uniform() + uniform() + uniform() - 2.f) * 1.7320508f; }

void Player::reset() {
	for (int v = 0; v < NOTES; v++) {
		voice[v] = Voice();
		voice[v].silent = 100000000L - v; // the first notes take the channels in order
		event[v] = Event();
		noteVoice[v] = -1;
		was[v] = pending[v] = false;
		struck[v] = seen[v] = 0.f;
		still[v] = 0;
		turnVolts[v] = 0.f;
	}
	backWas = backPending = pedalWas = false;
	gatherLeft = -1;
	flip = false;
	walkFinger = 3;
	walkVolts = 0.f;
	walked = false;
	handAt = handSpan = 0.0;
	played = Played();
	setPlayer(player);
}

void Player::setPlayer(uint32_t seed) {
	player = seed ? seed : 1u;
	habits = habitsOf(player);
	rng = stirred(player, 0x77616e64u);
	for (int f = 0; f < FINGERS; f++) {
		strayTime[f] = normal();
		strayLoud[f] = normal();
	}
	straySpan = normal();
	strayForce = normal();
}

void Player::release(int i) {
	if (event[i].live)
		event[i].letGo = true;
	const int v = noteVoice[i];
	if (v < 0 || voice[v].owner != i)
		return;
	Voice& x = voice[v];
	if (x.arming)
		x.nextLetGo = true;
	else if (x.gate && !x.letGo) {
		x.letGo = true;
		x.liftLeft = x.lift;
	}
}

// The channel for a new note: one that is silent, the longest silent first;
// failing that one that has been let go, then one still held, the oldest
// first. One with a note already on its way is the last to be taken.
int Player::pick(int channels) const {
	channels = std::max(1, std::min((int) NOTES, channels));
	int best = 0;
	double least = 0.0;
	for (int v = 0; v < channels; v++) {
		const Voice& x = voice[v];
		int coming = x.arming ? 1 : 0;
		for (int i = 0; i < NOTES; i++)
			if (event[i].live && event[i].voice == v)
				coming++;
		double score = 4e9 * coming;
		if (!x.gate && !x.arming)
			score -= (double) std::min(x.silent, 1000000000L);
		else
			score += (x.letGo ? 1e9 : 2e9) - (double) std::min(x.since, 900000000L);
		if (v == 0 || score < least) {
			least = score;
			best = v;
		}
	}
	return best;
}

void Player::plan(const Input& in, const float* want, const bool* high, const float* velIn, int n, bool together, float dt) {
	const bool back = backPending;
	backPending = false;

	// The chord: with one gate for all, every note; with a gate each, the
	// notes that came together.
	int notes[NOTES], m = 0;
	for (int i = 0; i < NOTES; i++) {
		const bool inChord = i < n && ((together || back) ? (high[i] || pending[i]) : pending[i]);
		pending[i] = false;
		if (inChord)
			notes[m++] = i;
	}
	if (m == 0)
		return;

	// What these notes had is let go, and anything still to come for them
	// is dropped.
	for (int j = 0; j < m; j++) {
		const int i = notes[j];
		event[i].live = false;
		const int v = noteVoice[i];
		if (v >= 0 && voice[v].owner == i) {
			Voice& x = voice[v];
			if (x.arming)
				x.nextLetGo = true;
			else if (x.gate && !x.letGo) {
				x.letGo = true;
				x.liftLeft = x.lift;
			}
		}
		noteVoice[i] = -1;
		struck[i] = want[i];
	}

	// lowest first
	std::stable_sort(notes, notes + m, [&](int a, int b) { return want[a] < want[b]; });
	float sorted[NOTES];
	for (int r = 0; r < m; r++)
		sorted[r] = want[notes[r]];

	// fingers; in a single line they walk
	int finger[NOTES];
	bool under = false;
	if (m == 1) {
		int f = 3;
		if (walked) {
			f = walkFinger;
			if (sorted[0] > walkVolts + 0.5f * NEW_NOTE)
				f++;
			else if (sorted[0] < walkVolts - 0.5f * NEW_NOTE)
				f--;
		}
		if (f > 5) { // the thumb passes under
			f = 1;
			under = true;
		}
		else if (f < 1) { // a finger passes over the thumb
			f = 3;
			under = true;
		}
		walkFinger = f;
		walkVolts = sorted[0];
		walked = true;
		finger[0] = 4 + f;
	}
	else {
		fingersFor(sorted, m, finger);
		walked = false;
	}

	// which way
	int direction = std::max(0, std::min((int) NUM_DIRECTIONS - 1, in.direction));
	const bool backward = back != (direction == ALT && flip);
	if (direction == ALT) {
		if (m >= 2)
			flip = !flip;
		direction = RISE;
	}
	const bool strum = in.mode == STRUM;
	const float backAmount = unit(in.backAmount);

	// STRUM: the back stroke catches only the upper notes
	int first = 0;
	if (strum && backward && m > 2)
		first = std::min(m - 2, (int) std::floor(backAmount * (m - 2) + 0.5f));
	const int sounding = m - first;

	// the lowest note apart from the rest
	const float lead = bassSeconds(in.bass);
	const bool apart = std::fabs(lead) > 1e-4f && sounding >= 2 && first == 0;
	const int from = first + (apart ? 1 : 0); // the roll is the ranks from here up
	const int rolled = m - from;

	// each rolled note's place in the roll
	int place[NOTES] = {};
	if (direction == INWARD || direction == OUTWARD) {
		int low = 0, top = rolled - 1;
		for (int k = 0; k < rolled; k++) {
			const int rank = (k % 2 == 0) ? low++ : top--;
			place[rank] = direction == INWARD ? k : rolled - 1 - k;
		}
	}
	else if (direction == PLAYED) {
		for (int a = 0; a < rolled; a++) {
			int before = 0;
			for (int b = 0; b < rolled; b++)
				if (notes[from + b] < notes[from + a])
					before++;
			place[a] = before;
		}
	}
	else {
		for (int a = 0; a < rolled; a++)
			place[a] = direction == FALL ? rolled - 1 - a : a;
	}
	if (backward)
		for (int a = 0; a < rolled; a++)
			place[a] = rolled - 1 - place[a];

	// the wander moves on: mostly what it was, a little new
	const float KEEP = 0.9f, NEW = 0.43589f;
	for (int f = 0; f < FINGERS; f++) {
		strayTime[f] = KEEP * strayTime[f] + NEW * normal();
		strayLoud[f] = KEEP * strayLoud[f] + NEW * normal();
	}
	straySpan = KEEP * straySpan + NEW * normal();
	strayForce = KEEP * strayForce + NEW * normal();

	const float loose = unit(in.loose), fing = unit(in.fingers), touch = unit(in.touch);
	const float force = unit(unit(in.force) * std::max(0.2f, 1.f + 0.15f * loose * strayForce));
	float span = spanSeconds(in.span) * std::max(0.3f, 1.f + 0.2f * loose * straySpan);
	if (strum) // a hard stroke is a quick one
		span *= std::max(0.3f, 1.f + touch * (0.5f - 0.9f * force));
	const float power = curvePower(in.curve);
	const float voice01 = signedUnit(in.voice), swell = signedUnit(in.swell);
	const float light = (strum && backward) ? 1.f - 0.5f * backAmount : 1.f;
	// How far a note strays in time: on strings, never so far that they
	// change places.
	float strays = 0.012f;
	if (strum)
		strays = std::min(strays, 0.4f * span / (float) std::max(1, rolled - 1));

	float at[NOTES] = {}, loud[NOTES] = {}, lifts[NOTES] = {};
	for (int r = first; r < m; r++) {
		const int i = notes[r];
		const int f = finger[r];
		const bool isBass = apart && r == first;
		float along = 0.f; // 0 the first of the roll, 1 the last
		if (isBass)
			along = lead > 0.f ? 0.f : 1.f;
		else if (rolled > 1)
			along = (float) place[r - from] / (float) (rolled - 1);
		float weight = 1.f;
		if (voice01 > 0.f && r != m - 1)
			weight -= 0.45f * voice01;
		if (voice01 < 0.f && r != first)
			weight += 0.45f * voice01;
		const float swelled = swell >= 0.f ? 1.f - 0.5f * swell * (1.f - along) : 1.f + 0.5f * swell * along;
		float u = force * velIn[i] * weight * swelled * light;
		u *= 1.f + fing * habits.strong[f];
		u *= 1.f + 0.125f * loose * habits.steady[f] * (0.8f * strayLoud[f] + 0.3f * normal());
		u = std::max(0.02f, std::min(1.f, u));
		float t;
		if (isBass)
			t = lead > 0.f ? 0.f : -lead;
		else
			t = span * std::pow(along, power) + (apart && lead > 0.f ? lead : 0.f);
		if (!strum)
			t += touchSeconds(u, touch);
		t += fing * habits.late[f];
		if (under)
			t += 0.010f * fing;
		const float stray = 0.8f * strayTime[f] + 0.3f * normal();
		t += std::max(0.f, loose * strays * (1.667f + habits.steady[f] * stray));
		at[r] = t;
		loud[r] = u;
		lifts[r] = std::min(0.040f, fing * habits.lift[f] + 0.030f * loose * std::fabs(0.8f * strayTime[f] + 0.3f * normal()));
	}

	// TIE: a note still sounding from the chord before is not struck again,
	// unless that would be every note, when the chord is played again.
	const int channels = std::max(1, std::min((int) NOTES, in.outChannels));
	int held[NOTES];
	bool taken[NOTES] = {};
	int ties = 0;
	for (int r = first; r < m; r++) {
		held[r] = -1;
		if (!in.tie)
			continue;
		for (int v = 0; v < channels; v++) {
			const Voice& x = voice[v];
			if (taken[v] || !x.gate || x.arming || !x.letGo || std::fabs(x.volts - sorted[r]) >= NEW_NOTE)
				continue;
			held[r] = v;
			taken[v] = true;
			ties++;
			break;
		}
	}
	if (ties == sounding)
		for (int r = first; r < m; r++)
			held[r] = -1;

	// The order the notes will be struck in: by when, and where two are
	// struck together, by their places in the roll. A tied note has no turn.
	int turn[NOTES] = {};
	for (int r = first; r < m; r++) {
		if (held[r] >= 0)
			continue;
		const int mine = (apart && r == first) ? (lead > 0.f ? -1 : rolled) : place[r - from];
		for (int q = first; q < m; q++) {
			if (q == r || held[q] >= 0)
				continue;
			const int theirs = (apart && q == first) ? (lead > 0.f ? -1 : rolled) : place[q - from];
			if (at[q] < at[r] || (at[q] == at[r] && theirs < mine))
				turn[r]++;
		}
	}

	played.count = sounding;
	played.took = 0.f;
	played.back = backward;
	played.serial++;
	for (int r = first; r < m; r++) {
		const int i = notes[r], shown = r - first;
		played.volts[shown] = sorted[r];
		played.finger[shown] = finger[r];
		played.at[shown] = at[r];
		played.tied[shown] = held[r] >= 0;
		if (held[r] >= 0) {
			Voice& x = voice[held[r]];
			x.owner = i;
			x.letGo = !high[i];
			noteVoice[i] = held[r];
			played.loud[shown] = x.vel;
			continue;
		}
		const int v = pick(channels);
		Event& e = event[i];
		e.live = true;
		e.in = std::lround(at[r] / dt);
		e.voice = v;
		e.volts = sorted[r];
		e.vel = loud[r];
		e.lift = (int) std::lround(lifts[r] / dt);
		e.letGo = !high[i];
		e.turn = turn[r];
		noteVoice[i] = v;
		played.loud[shown] = loud[r];
		played.took = std::max(played.took, at[r]);
	}
	handAt = 0.0;
	handSpan = played.took;
}

void Player::process(const Input& in, float dt, Output& out) {
	if (!std::isfinite(dt) || dt <= 0.f)
		dt = 1.f / 48000.f;

	// the notes that are wanted
	float want[NOTES] = {}, velIn[NOTES];
	bool high[NOTES];
	int n = 0;
	const bool built = in.channels < 2;
	if (built) {
		const float root = draen::quantise(std::max(-10.f, std::min(10.f, finite(in.volts[0], 0.f))), in.scale, in.root);
		if (in.chord < 0) {
			n = 1;
			want[0] = root;
		}
		else {
			int semis[NOTES];
			n = chordNotes(in.chord, in.notes, semis);
			for (int i = 0; i < n; i++)
				want[i] = root + (float) (in.inKey ? draen::keyed(semis[i], root, in.scale, in.root) : semis[i]) / 12.f;
		}
	}
	else {
		n = std::min(in.channels, (int) NOTES);
		for (int i = 0; i < n; i++)
			want[i] = draen::quantise(std::max(-10.f, std::min(10.f, finite(in.volts[i], 0.f))), in.scale, in.root);
	}
	const bool together = built || in.gateChannels < 2;
	for (int i = 0; i < NOTES; i++) {
		const bool own = together ? (in.gateChannels >= 1 && in.gate[0]) : (i < in.gateChannels && in.gate[i]);
		high[i] = i < n && (own || in.back);
		velIn[i] = 1.f;
		if (in.velChannels >= 1)
			velIn[i] = unit(in.vel[(built || in.velChannels == 1) ? 0 : std::min(i, std::min((int) NOTES, in.velChannels) - 1)]);
	}

	// What is new: a gate that has risen, or a note that has moved under a
	// gate still held and come to rest.
	const long gather = std::max(1L, std::lround(GATHER / dt));
	bool moved = false;
	for (int i = 0; i < NOTES; i++) {
		if (high[i] && !was[i]) {
			pending[i] = true;
			still[i] = 0;
			if (gatherLeft < 0)
				gatherLeft = gather;
		}
		else if (!high[i] && was[i])
			release(i);
		else if (high[i] && !pending[i]) {
			still[i] = std::fabs(want[i] - seen[i]) < 2e-6f ? still[i] + 1 : 0; // a note on its way is not yet a note
			if (std::fabs(want[i] - struck[i]) > NEW_NOTE && still[i] >= gather) {
				pending[i] = true;
				moved = true;
			}
		}
		seen[i] = want[i];
		was[i] = high[i];
	}
	if (in.back && !backWas) {
		for (int i = 0; i < n; i++)
			pending[i] = true;
		backPending = true;
		if (gatherLeft < 0)
			gatherLeft = gather;
	}
	backWas = in.back;
	if (moved && gatherLeft < 0)
		gatherLeft = 0;
	if (gatherLeft == 0) {
		gatherLeft = -1;
		plan(in, want, high, velIn, n, together, dt);
	}
	else if (gatherLeft > 0)
		gatherLeft--;

	// the notes whose time has come
	const int dip = (int) std::max(1L, std::lround(DIP / dt));
	for (int i = 0; i < NOTES; i++) {
		Event& e = event[i];
		if (!e.live)
			continue;
		if (e.in > 0) {
			e.in--;
			continue;
		}
		e.live = false;
		Voice& x = voice[e.voice];
		const int had = x.owner;
		if (had >= 0 && had != i && noteVoice[had] == e.voice && !(event[had].live && event[had].voice == e.voice))
			noteVoice[had] = -1; // taken from the note that had it
		x.owner = i;
		x.nextVolts = e.volts;
		x.nextVel = e.vel;
		x.nextLift = e.lift;
		x.nextLetGo = e.letGo;
		x.nextTurn = std::max(0, std::min((int) NOTES - 1, e.turn));
		x.arming = true;
		x.dipLeft = x.gate ? dip : 0; // still sounding: the gate drops first, so that it sounds again
		x.gate = false;
	}

	const bool pedalLifted = pedalWas && !in.pedal;
	pedalWas = in.pedal;
	const long least = std::lround(lengthSeconds(in.length) / dt);
	out.trig = false;
	for (int k = 0; k < NOTES; k++)
		out.inTurn[k] = false;
	for (int v = 0; v < NOTES; v++) {
		Voice& x = voice[v];
		if (pedalLifted && x.gate && x.letGo)
			x.liftLeft = std::max(x.liftLeft, x.lift); // and under the pedal they are let go as raggedly
		if (x.arming) {
			if (x.dipLeft > 0)
				x.dipLeft--;
			else {
				x.arming = false;
				x.volts = x.nextVolts;
				x.vel = x.nextVel;
				x.lift = x.nextLift;
				x.letGo = x.nextLetGo;
				x.liftLeft = 0;
				x.gate = true;
				x.since = 0;
				out.trig = true;
				out.inTurn[x.nextTurn] = true;
				turnVolts[x.nextTurn] = x.volts;
			}
		}
		else if (x.gate) {
			x.since++;
			if (x.letGo && !in.pedal) {
				if (x.liftLeft > 0)
					x.liftLeft--;
				else if (x.since >= least) {
					x.gate = false;
					x.silent = 0;
				}
			}
		}
		else if (x.silent < 1000000000L)
			x.silent++;
		out.volts[v] = x.volts;
		out.gate[v] = x.gate;
		out.vel[v] = x.vel;
	}

	for (int k = 0; k < NOTES; k++)
		out.turnVolts[k] = turnVolts[k];

	handAt += dt;
	out.hand = played.serial == 0 ? 0.f : (handSpan <= 0.0 ? 1.f : (float) std::min(1.0, handAt / handSpan));
}

} // namespace folm
