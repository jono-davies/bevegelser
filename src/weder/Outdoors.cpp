// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Outdoors.hpp"
#include "Record.hpp"
#include <algorithm>

namespace weder {

namespace {
const float PI = 3.14159265f;
inline float sq(float x) { return x * x; }
// a window on the year, 0 outside `from` to `to` (days), with edges a fortnight wide
inline float within(float day, float from, float to) {
	return smoothf((day - from) / 14.f) * smoothf((to - day) / 14.f);
}
inline void panned(float pan, float& l, float& r) {
	const float p = clampf(0.5f + 0.5f * pan, 0.f, 1.f);
	l = std::sqrt(1.f - p);
	r = std::sqrt(p);
}
// how fast a value is led to another, for a look every `samples`
inline float led(int samples, float rate, float seconds) { return 1.f - std::exp(-(float) samples / (rate * seconds)); }
} // namespace

const char* placeName(int place) {
	static const char* const names[NUM_PLACES] = {"WOOD", "GARDEN", "FIELD", "MOOR", "SHORE", "MACHAIR"};
	return names[place >= 0 && place < NUM_PLACES ? place : 0];
}
const char* layerName(int layer) {
	static const char* const names[NUM_LAYERS] = {"WIND", "TREES", "RAIN", "THUNDER", "WATER", "BIRDS", "INSECTS"};
	return names[layer >= 0 && layer < NUM_LAYERS ? layer : 0];
}
const char* treeName(int kind) {
	static const char* const names[NUM_TREES] = {"AS THE PLACE", "OAK", "BIRCH", "PINE", "REED", "HEATHER", "GRASS"};
	return names[kind >= 0 && kind < NUM_TREES ? kind : 0];
}
const char* groundName(int ground) {
	static const char* const names[NUM_GROUNDS] = {"AS THE PLACE", "LEAF", "EARTH", "WATER", "SLATE", "TIN", "GLASS"};
	return names[ground >= 0 && ground < NUM_GROUNDS ? ground : 0];
}
const char* waterName(int kind) {
	static const char* const names[NUM_WATERS] = {"AS THE PLACE", "A BURN", "A DRIP", "THE SEA ON SHINGLE", "THE SEA ON SAND"};
	return names[kind >= 0 && kind < NUM_WATERS ? kind : 0];
}
int treeOfPlace(int place) {
	static const int kinds[NUM_PLACES] = {OAK, BIRCH, GRASS, HEATHER, GRASS, GRASS};
	return kinds[place >= 0 && place < NUM_PLACES ? place : 0];
}
int groundOfPlace(int place, float leaves) {
	switch (place) {
		case WOOD: return leaves > 0.5f ? LEAF : EARTH;
		case GARDEN: return SLATE;
		case SHORE: return POOL;
		case MACHAIR: return LEAF;
		default: return EARTH;
	}
}
int waterOfPlace(int place) {
	static const int kinds[NUM_PLACES] = {BURN, DRIP, DRIP, BURN, SHINGLE, SAND};
	return kinds[place >= 0 && place < NUM_PLACES ? place : 0];
}

float leavesOn(float day) {
	if (day < 91.f || day >= 335.f)
		return 0.f;
	if (day < 135.f)
		return smoothf((day - 91.f) / 44.f);
	if (day < 305.f)
		return 1.f;
	return 1.f - smoothf((day - 305.f) / 30.f);
}
float leavesDry(float day) {
	if (day < 274.f || day >= 335.f)
		return 0.f;
	return smoothf((day - 274.f) / 10.f);
}
void sunTimes(float day, float& rise, float& set) {
	const float decl = -23.44f * PI / 180.f * std::cos(2.f * PI * (day + 10.f) / 365.25f);
	const float lat = LATITUDE * PI / 180.f;
	const float c = clampf(-std::tan(lat) * std::tan(decl), -1.f, 1.f);
	const float half = std::acos(c) * 12.f / PI;
	rise = 12.f - half;
	set = 12.f + half;
}

// ---------------------------------------------------------------- bubbles

void Bubbles::add(float hz, float seconds, float amp, float pan, float rise) {
	for (One& o : b) {
		if (o.amp > 1e-4f)
			continue;
		o.phase = 0.f;
		o.hz = clampf(hz, 60.f, 0.4f * rate);
		o.fall = std::exp(-1.f / (seconds * rate));
		o.rise = std::pow(1.f + rise, 1.f / (3.f * seconds * rate));
		o.amp = amp;
		panned(pan, o.l, o.r);
		return;
	}
}
void Bubbles::process(float& l, float& r) {
	for (One& o : b) {
		if (o.amp <= 1e-4f)
			continue;
		o.phase += o.hz / rate;
		if (o.phase >= 1.f)
			o.phase -= 1.f;
		if (o.hz < 0.4f * rate)
			o.hz *= o.rise;
		const float s = sine(o.phase) * o.amp;
		o.amp *= o.fall;
		l += s * o.l;
		r += s * o.r;
	}
}
int Bubbles::sounding() const {
	int n = 0;
	for (const One& o : b)
		if (o.amp > 1e-4f)
			n++;
	return n;
}

// ---------------------------------------------------------------- the wind

void Wind::control(const Air& air, const Knobs& k, int samples) {
	const float v = clampf(air.wind, 0.f, 30.f);
	const float open = clampf(k.open, 0.f, 1.f);
	untilWob -= samples;
	if (untilWob <= 0) {
		wobTo = rng.bi();
		untilWob = (int) (rate * rng.range(0.4f, 1.6f));
	}
	wob += (wobTo - wob) * led(samples, rate, 0.5f);
	untilBuff -= samples;
	if (untilBuff <= 0) {
		buffTo = rng.uni();
		untilBuff = (int) (rate * rng.range(0.1f, 0.45f));
	}
	buff += (buffTo - buff) * led(samples, rate, 0.12f);

	const float f1 = (200.f + 600.f * std::min(1.f, v / 20.f)) * (1.f + 0.12f * wob);
	for (int c = 0; c < 2; c++) {
		a[c].set(f1, 1.1f, rate);
		b[c].set(2.3f * f1, 0.9f, rate);
		lee[c].set(400.f * std::pow(40.f, open), rate);
	}
	loud = std::min(1.3f, std::pow(v / 20.f, 1.5f));
	buffet = std::max(0.f, (v - 10.8f) / 10.f) * open * (0.3f + 0.7f * buff);
	low.set(60.f, 0.7f, rate);
	static const float thick[3] = {0.003f, 0.005f, 0.008f}, begins[3] = {4.f, 6.f, 8.f};
	const float tune = std::pow(2.f, k.tune);
	for (int i = 0; i < 3; i++) {
		whistle[i].set(clampf(0.2f * v / thick[i] * tune, 40.f, 9000.f), 30.f, rate);
		whistleGain[i] = open * smoothf((v - begins[i]) / 5.f) * std::min(1.2f, v / 14.f);
	}
}

void Wind::process(const Knobs& k, float& l, float& r) {
	const float n0 = rng.hiss(), n1 = rng.hiss();
	const float in[2] = {n0 + 0.6f * n1, n0 - 0.6f * n1};
	const float open = 0.45f + 0.55f * clampf(k.open, 0.f, 1.f);
	float wh = 0.f;
	for (int i = 0; i < 3; i++)
		wh += whistle[i].band(n0) * whistleGain[i];
	const float bf = low.low(rng.hiss()) * buffet * 9.f;
	float out[2];
	for (int c = 0; c < 2; c++) {
		const float rush = lee[c].low(a[c].band(in[c]) + 0.5f * b[c].band(in[c]));
		out[c] = rush * loud * open * 3.4f + bf + wh * (c ? 2.2f : 2.6f);
	}
	l += out[0];
	r += out[1];
}

// ---------------------------------------------------------------- the trees

namespace {
struct TreeFigures {
	float leafHz, tapsASecond, tapAmp, twigMm, twigGain;
	int leaves; // 0 none, 1 by the season, 2 all year
	bool boughs;
};
const TreeFigures TREE[NUM_TREES] = {
	{0.f, 0.f, 0.f, 1.f, 0.f, 0, false},
	{2600.f, 30.f, 1.0f, 5.0f, 0.6f, 1, true},   // OAK
	{5200.f, 45.f, 0.7f, 2.5f, 0.5f, 1, true},   // BIRCH
	{0.f, 0.f, 0.f, 1.0f, 1.4f, 0, true},        // PINE
	{1800.f, 12.f, 1.6f, 4.0f, 0.5f, 2, false},  // REED
	{0.f, 0.f, 0.f, 1.5f, 0.5f, 0, false},       // HEATHER
	{0.f, 0.f, 0.f, 2.0f, 0.7f, 0, false},       // GRASS
};
} // namespace

void Trees::control(const Air& air, const Knobs& k, int samples) {
	const float v = clampf(air.wind, 0.f, 30.f);
	int first = k.tree, second = -1;
	if (k.tree <= TREE_PLACE || k.tree >= NUM_TREES) {
		first = treeOfPlace(k.place);
		if (k.place == WOOD)
			second = BIRCH;
		else if (k.place == FIELD)
			second = OAK; // the hedge
	}
	stand[0].kind = first;
	stand[0].share = 1.f;
	stand[1].kind = second < 0 ? first : second;
	stand[1].share = second < 0 ? 0.f : 0.4f;
	shower = std::max(0.f, shower - (float) samples / (rate * 0.5f));
	static const float spread[4] = {0.6f, 0.85f, 1.2f, 1.7f};
	for (Stand& s : stand) {
		const TreeFigures& t = TREE[s.kind];
		const float leaves = t.leaves == 1 ? leavesOn(air.day) : (t.leaves == 2 ? 1.f : 0.f);
		const float dry = t.leaves == 1 ? leavesDry(air.day) : 0.f;
		const float hz = t.leafHz * (1.f + 0.3f * dry);
		if (t.leaves)
			for (int c = 0; c < 2; c++)
				for (int j = 0; j < 4; j++)
					s.leaf[c][j].set(hz * spread[j] * (c ? 1.06f : 1.f), 5.f, rate);
		float taps = leaves * t.tapsASecond * sq(std::max(0.f, v - 1.6f));
		if (t.boughs)
			taps += shower * 2500.f;
		s.tapChance = s.share * std::min(5000.f, taps) / rate;
		s.tapAmp = (t.leaves ? t.tapAmp : 1.f) * (1.f + 0.6f * dry);
		s.untilSwell -= samples;
		if (s.untilSwell <= 0) {
			s.swellTo = s.kind == GRASS ? rng.range(0.35f, 1.f) : rng.range(0.8f, 1.f);
			s.untilSwell = (int) (rate * rng.range(1.2f, 3.5f));
		}
		s.swell += (s.swellTo - s.swell) * led(samples, rate, 1.f);
		const float twigHz = clampf(0.2f * v / (t.twigMm * 0.001f), 60.f, 9000.f);
		for (int c = 0; c < 2; c++)
			s.twig[c].set(twigHz * (c ? 1.1f : 1.f), 0.8f, rate);
		s.twigGain = t.twigGain * sq(std::min(v, 26.f) / 20.f) * s.share * s.swell;
	}
	const bool boughs = TREE[first].boughs;
	creakChance = boughs && v > 10.8f ? (0.04f + 0.05f * (v - 10.8f)) / rate : 0.f;
	crackChance = boughs && v > 17.2f ? (1.f / 45.f) / rate : 0.f;
}

void Trees::process(float& l, float& r) {
	broke = false;
	float out[2] = {0.f, 0.f};
	for (Stand& s : stand) {
		if (s.share <= 0.f)
			continue;
		const bool leaves = TREE[s.kind].leaves != 0 || s.tapChance > 0.f;
		for (int c = 0; c < 2; c++) {
			if (s.tapChance > 0.f && rng.chance(s.tapChance)) {
				const float u = rng.uni();
				s.leaf[c][rng.pick(4)].kick(s.tapAmp * u * u * (rng.next() & 1 ? 1.f : -1.f));
			}
			if (leaves)
				for (int j = 0; j < 4; j++)
					out[c] += s.leaf[c][j].ring(0.f) * 0.3f;
			out[c] += s.twig[c].band(rng.hiss()) * s.twigGain * 1.7f;
		}
	}
	// a bough creaks
	if (creakLeft <= 0.f && creakChance > 0.f && rng.chance(creakChance)) {
		creakLasts = creakLeft = rng.range(0.3f, 1.2f);
		creakHz = rng.range(90.f, 260.f);
		creakBend = rng.range(-0.3f, 0.3f);
		creak[0].set(rng.range(350.f, 700.f), 6.f, rate);
		creak[1].set(rng.range(900.f, 1400.f), 5.f, rate);
		creakPhase = 0.f;
	}
	if (creakLeft > 0.f) {
		const float p = 1.f - creakLeft / creakLasts;
		creakLeft -= 1.f / rate;
		creakPhase += creakHz * (1.f + creakBend * p) / rate;
		if (creakPhase >= 1.f) {
			creakPhase -= 1.f + 0.1f * rng.bi();
			const float a = sq(std::sin(PI * p)) * rng.range(0.5f, 1.f);
			creak[0].kick(a * 0.5f);
			creak[1].kick(a * 0.25f);
		}
	}
	const float cr = creak[0].ring(0.f) + creak[1].ring(0.f);
	out[0] += cr * 0.8f;
	out[1] += cr * 0.5f;
	// a bough breaks
	if (crackChance > 0.f && crackLeft <= 0.f && rng.chance(crackChance)) {
		broke = true;
		crackLeft = 0.025f;
		thump.set(90.f, 6.f, rate);
		thump.kick(1.6f);
		shower = 1.f;
	}
	float ck = thump.ring(0.f);
	if (crackLeft > 0.f) {
		crackLeft -= 1.f / rate;
		ck += rng.bi() * 1.5f * (crackLeft / 0.025f);
	}
	l += out[0] + ck;
	r += out[1] + ck;
}

// ---------------------------------------------------------------- the rain

namespace {
struct GroundFigures {
	int taps;
	float hz[4], q[4], gain[4];
	float bedHz, bedQ, bedGain;
};
const GroundFigures GROUND[NUM_GROUNDS] = {
	{1, {900.f}, {2.f}, {1.f}, 3000.f, 0.7f, 1.f},
	{2, {900.f, 1700.f}, {2.f, 1.5f}, {1.f, 0.5f}, 3500.f, 0.7f, 1.f},                           // LEAF
	{2, {320.f, 700.f}, {1.5f, 1.2f}, {1.f, 0.4f}, 2000.f, 0.6f, 0.6f},                           // EARTH
	{1, {2600.f}, {1.2f}, {0.5f}, 5000.f, 0.6f, 0.9f},                                            // POOL
	{3, {3400.f, 230.f, 1200.f}, {4.f, 9.f, 3.f}, {1.f, 0.7f, 0.3f}, 4000.f, 0.7f, 0.8f},         // SLATE
	{4, {430.f, 1130.f, 2060.f, 3310.f}, {45.f, 40.f, 35.f, 30.f}, {0.8f, 0.6f, 0.5f, 0.4f}, 3000.f, 0.8f, 0.7f}, // TIN
	{2, {5600.f, 1900.f}, {5.f, 12.f}, {1.f, 0.35f}, 6000.f, 0.8f, 0.7f},                         // GLASS
};
} // namespace

void Rain::control(const Air& air, const Knobs& k, int samples) {
	const float dt = (float) samples / rate;
	ground = (k.ground <= GROUND_PLACE || k.ground >= NUM_GROUNDS) ? groundOfPlace(k.place, leavesOn(air.day)) : k.ground;
	const GroundFigures& g = GROUND[ground];
	taps = g.taps;
	for (int c = 0; c < 2; c++) {
		for (int j = 0; j < g.taps; j++)
			tap[c][j].set(g.hz[j] * (c ? 1.04f : 1.f), g.q[j], rate);
		bed[c].set(g.bedHz * (c ? 1.07f : 1.f), g.bedQ, rate);
		hard[c].set(c ? 3300.f : 3000.f, 3.f, rate);
	}
	for (int j = 0; j < 4; j++)
		tapGain[j] = j < g.taps ? g.gain[j] : 0.f;
	const float r = clampf(air.rain, 0.f, 1.f);
	snow = clampf((3.f - air.degrees) / 2.f, 0.f, 1.f);
	liquid = r * (1.f - snow);
	midChance = 400.f * std::pow(liquid, 1.3f) / rate;
	nearChance = liquid > 0.004f ? (3.f + 40.f * liquid) * (1.f - snow) / rate : 0.f;
	bedGain = g.bedGain * std::pow(liquid, 0.8f);
	if (r > 0.02f)
		wet = std::min(1.f, wet + dt / 15.f);
	else
		wet -= wet * dt / 40.f;
	dripChance = (r <= 0.02f && air.degrees > 1.f) ? 5.f * wet * wet / rate : 0.f;
	hush += (snow * std::min(1.f, 5.f * r) - hush) * led(samples, rate, 8.f);
	sinceThunder = air.thunder > 0.05f ? 0.f : sinceThunder + dt;
	hail = sinceThunder < 20.f && r > 0.55f && snow < 0.5f;
	tune = std::pow(2.f, k.tune);
}

void Rain::nearDrop(float amp, float pan) {
	float gl, gr;
	panned(pan, gl, gr);
	const int j = rng.pick(taps);
	tap[0][j].kick(amp * gl * tapGain[j]);
	tap[1][j].kick(amp * gr * tapGain[j]);
	if (taps > 1) {
		const int o = (j + 1) % taps;
		tap[0][o].kick(0.4f * amp * gl * tapGain[o]);
		tap[1][o].kick(0.4f * amp * gr * tapGain[o]);
	}
	if (ground == POOL) {
		const float mm = 0.4f + 2.6f * sq(rng.uni());
		const float hz = 3260.f / mm * tune;
		bubbles.add(hz, clampf(12.f / hz, 0.004f, 0.02f), 0.35f * amp, pan, 0.2f);
	}
	if (hail) {
		hard[0].kick(1.2f * amp * gl);
		hard[1].kick(1.2f * amp * gr);
		for (Bounce& b : bounce)
			if (b.amp <= 0.f) {
				b.wait = rng.range(0.05f, 0.09f);
				b.amp = 0.4f * amp;
				b.pan = pan;
				break;
			}
	}
}

void Rain::process(const Air& air, float& l, float& r) {
	if (air.drop && liquid > 0.002f)
		nearDrop(1.6f, 0.f);
	if (nearChance > 0.f && rng.chance(nearChance * (hail ? 3.f : 1.f)))
		nearDrop(rng.range(0.5f, 1.1f) * (hail ? 1.6f : 1.f), 0.9f * rng.bi());
	if (dripChance > 0.f && rng.chance(dripChance))
		nearDrop(rng.range(0.6f, 1.f), rng.bi());
	for (Bounce& b : bounce) {
		if (b.amp <= 0.f)
			continue;
		b.wait -= 1.f / rate;
		if (b.wait <= 0.f) {
			float gl, gr;
			panned(b.pan, gl, gr);
			hard[0].kick(b.amp * gl);
			hard[1].kick(b.amp * gr);
			b.amp = 0.f;
		}
	}
	float out[2];
	for (int c = 0; c < 2; c++) {
		if (midChance > 0.f && rng.chance(midChance)) {
			const float u = rng.uni();
			const int j = rng.pick(taps);
			tap[c][j].kick(0.6f * u * u * tapGain[j] * (rng.next() & 1 ? 1.f : -1.f));
		}
		float s = 0.f;
		for (int j = 0; j < taps; j++)
			s += tap[c][j].ring(0.f);
		out[c] = s * 0.55f + bed[c].band(rng.hiss()) * bedGain * 0.9f + hard[c].ring(0.f) * 0.25f;
	}
	bubbles.process(out[0], out[1]);
	l += out[0];
	r += out[1];
}

// ---------------------------------------------------------------- thunder

void Thunder::control(const Air& air, const Knobs& k, int samples) {
	(void) air;
	(void) k;
	untilRoll -= samples;
	if (untilRoll <= 0) {
		rollTo = rng.range(0.6f, 1.4f);
		untilRoll = (int) (rate * rng.range(0.08f, 0.25f));
	}
	roll += (rollTo - roll) * led(samples, rate, 0.05f);
	for (int c = 0; c < 2; c++) {
		lowpass[c].set((200.f - 140.f * far) * (c ? 1.1f : 1.f), 0.7f, rate);
		body[c].set(c ? 340.f : 300.f, 0.7f, rate);
		crackHigh[c].set(1500.f, rate);
	}
	tear[0].set(800.f, 1.f, rate);
	tear[1].set(2500.f, 1.f, rate);
	gain = 1.25f - 0.6f * far;
}

void Thunder::process(const Air& air, const Knobs& k, float& l, float& r) {
	const float dt = 1.f / rate;
	if (air.strike) {
		far = clampf(air.strikeFar * std::pow(2.f, 2.f * clampf(k.far, 0.f, 1.f) - 1.f), 0.f, 1.f);
		if (far < 0.35f)
			for (Crack& c : waiting)
				if (c.amp <= 0.f) {
					c.wait = 0.15f + 2.5f * air.strikeFar;
					c.amp = 1.f - far / 0.35f;
					break;
				}
	}
	for (Crack& c : waiting) {
		if (c.amp <= 0.f)
			continue;
		c.wait -= dt;
		if (c.wait <= 0.f) {
			crack = c.amp;
			tearing = 0.5f;
			tearAmp = c.amp;
			c.amp = 0.f;
		}
	}
	const float shape = clampf(air.thunder, 0.f, 1.f);
	const float n[2] = {rng.hiss(), rng.hiss()};
	float out[2];
	for (int c = 0; c < 2; c++)
		out[c] = lowpass[c].low(n[c]) * shape * roll * gain * 8.f + body[c].band(n[c]) * shape * (1.f - far) * 0.5f;
	if (crack > 1e-4f) {
		crack *= std::exp(-dt / 0.03f);
		out[0] += crackHigh[0].high(rng.bi()) * crack * 1.6f;
		out[1] += crackHigh[1].high(rng.bi()) * crack * 1.6f;
	}
	if (tearing > 0.f) {
		tearing -= dt;
		const float p = std::max(0.f, tearing / 0.5f);
		if (rng.chance((50.f + 700.f * p) * dt))
			tear[rng.pick(2)].kick(tearAmp * rng.uni() * p * 0.8f);
	}
	const float t = tear[0].ring(0.f) + tear[1].ring(0.f);
	l += out[0] + t;
	r += out[1] + t * 0.8f;
}

// ---------------------------------------------------------------- water

void Water::control(const Air& air, const Knobs& k, float wet, int samples) {
	const float dt = (float) samples / rate;
	kind = (k.water <= WATER_PLACE || k.water >= NUM_WATERS) ? waterOfPlace(k.place) : k.water;
	tune = std::pow(2.f, k.tune);
	const float knob = clampf(k.flow, 0.f, 1.f);
	const float fed = std::min(1.f, air.wetDays / 25.f);
	still += ((air.hardFrost ? 1.f : 0.f) - still) * (1.f - std::exp(-dt / (air.hardFrost ? 30.f : 10.f)));
	bubbleChance = dripChance = iceChance = 0.f;
	if (kind == BURN) {
		flow = clampf(knob + 0.5f * fed, 0.f, 1.3f) * (1.f - still);
		bubbleChance = flow > 0.01f ? std::min(3000.f, 20.f * std::pow(100.f, std::min(flow, 1.15f))) / rate : 0.f;
		iceChance = still * 0.3f / rate;
		for (int c = 0; c < 2; c++) {
			wash[c].set(c ? 1500.f : 1400.f, 0.6f, rate);
			roar[c].set(c ? 430.f : 400.f, 0.7f, rate);
		}
	}
	else if (kind == DRIP) {
		flow = clampf(0.7f * knob + 0.5f * wet + 0.3f * fed, 0.f, 1.f) * (1.f - still);
		dripChance = (1.f - still) * (0.3f + 3.5f * flow) / rate;
		iceChance = still * 0.15f / rate;
	}
	else {
		height = clampf(0.6f * knob + 0.8f * clampf(air.wind, 0.f, 26.f) / 20.f, 0.05f, 1.3f);
		static const float stones[6] = {1200.f, 1700.f, 2300.f, 2900.f, 3600.f, 4500.f};
		for (int c = 0; c < 2; c++) {
			roar[c].set(c ? 300.f : 280.f, 0.6f, rate);
			rush[c].set((500.f + 2500.f * rushGain) * (c ? 1.08f : 1.f), 0.8f, rate);
			hiss[c].set(kind == SAND ? 5000.f : 4000.f, 0.7f, rate);
			if (kind == SHINGLE)
				for (int j = 0; j < 6; j++)
					pebble[c][j].set(stones[j] * (c ? 1.05f : 1.f), 4.f, rate);
		}
	}
}

void Water::process(float& l, float& r) {
	const float dt = 1.f / rate;
	float out[2] = {0.f, 0.f};
	if (kind == BURN) {
		if (bubbleChance > 0.f && rng.chance(bubbleChance)) {
			const float u = std::pow(rng.uni(), 1.f + flow);
			const float hz = 400.f * std::pow(15.f, u) * tune;
			bubbles.add(hz, clampf(10.f / hz, 0.002f, 0.03f), (0.25f + 0.75f * sq(rng.uni())) * (1.f + 0.5f * (1.f - u)) * 0.3f, rng.bi(), rng.range(0.15f, 0.5f));
		}
		const float f2 = flow * flow;
		for (int c = 0; c < 2; c++) {
			const float n = rng.hiss();
			out[c] = wash[c].band(n) * f2 * 0.9f + roar[c].band(n) * f2 * flow * 0.9f;
		}
	}
	else if (kind == DRIP) {
		if (dripChance > 0.f && rng.chance(dripChance)) {
			const float hz = rng.range(600.f, 2500.f) * tune, pan = 0.7f * rng.bi();
			bubbles.add(hz, rng.range(0.03f, 0.08f), 0.5f, pan, 0.25f);
			int made = 0;
			for (Echo& e : echo)
				if (e.amp <= 0.f && made < 2) {
					e.wait = made ? 0.19f : 0.09f;
					e.hz = hz;
					e.amp = made ? 0.12f : 0.3f;
					e.pan = -pan;
					made++;
				}
		}
		for (Echo& e : echo) {
			if (e.amp <= 0.f)
				continue;
			e.wait -= dt;
			if (e.wait <= 0.f) {
				bubbles.add(e.hz, 0.05f, e.amp, e.pan, 0.25f);
				e.amp = 0.f;
			}
		}
	}
	else {
		wave += dt / period;
		if (wave >= 1.f) {
			wave -= 1.f;
			period = 6.f + 6.f * std::min(1.f, height) * rng.uni();
			lean = 0.5f * rng.bi();
		}
		const float p = wave;
		rushGain = p < 0.3f ? sq(std::sin(0.5f * PI * p / 0.3f)) : (p < 0.45f ? 1.f - (p - 0.3f) / 0.15f : 0.f);
		const float ramp = clampf((p - 0.3f) / 0.1f, 0.f, 1.f);
		const bool sand = kind == SAND;
		drag = ramp * (sand ? std::max(0.f, (0.95f - p) / 0.6f) : (p < 0.85f ? std::pow((0.85f - p) / 0.5f, 1.5f) : 0.f));
		drag = std::min(1.f, drag);
		for (int c = 0; c < 2; c++) {
			const float n = rng.hiss();
			const float side = 1.f + (c ? lean : -lean) * 0.6f;
			float s = roar[c].low(n) * height * 1.2f + rush[c].band(n) * rushGain * height * side * 1.6f;
			if (sand)
				s += hiss[c].band(n) * drag * height * 0.9f;
			else {
				if (drag > 0.f && rng.chance(3500.f * drag * std::min(1.f, height) * dt)) {
					const float u = rng.uni();
					pebble[c][rng.pick(6)].kick(u * u * height * 0.5f);
				}
				for (int j = 0; j < 6; j++)
					s += pebble[c][j].ring(0.f);
				s += hiss[c].band(n) * drag * height * 0.4f;
			}
			out[c] = s;
		}
	}
	if (iceChance > 0.f && rng.chance(iceChance)) {
		const int c = rng.pick(2);
		ice[c].set(rng.range(3000.f, 6000.f), 12.f, rate);
		ice[c].kick(rng.range(0.3f, 0.8f));
	}
	if (still > 0.01f) {
		out[0] += ice[0].ring(0.f);
		out[1] += ice[1].ring(0.f);
	}
	bubbles.process(out[0], out[1]);
	l += out[0];
	r += out[1];
}

// ---------------------------------------------------------------- insects

void Insects::control(const Air& air, const Knobs& k, int samples) {
	(void) samples;
	static const float beePlace[NUM_PLACES] = {0.4f, 1.f, 0.8f, 0.5f, 0.f, 0.9f};
	static const float hopperPlace[NUM_PLACES] = {0.f, 0.3f, 1.f, 0.7f, 0.3f, 0.8f};
	static const float midgePlace[NUM_PLACES] = {0.3f, 0.f, 0.f, 1.f, 0.f, 0.7f};
	const int place = k.place >= 0 && k.place < NUM_PLACES ? k.place : 0;
	const float many = clampf(k.insects, 0.f, 1.f);
	const float light = air.hoursHeard ? air.light : 0.5f;
	const float v = air.wind, t = air.degrees;
	const float dry = air.rain < 0.02f ? 1.f : 0.f;
	bees = many * beePlace[place] * within(air.day, 91.f, 273.f) * smoothf((t - 12.f) / 4.f) * smoothf((light - 0.1f) / 0.15f) * dry * smoothf((7.9f - v) / 2.f);
	beeChance = bees / (6.f * rate);
	hoppers = many * hopperPlace[place] * within(air.day, 152.f, 273.f) * smoothf((t - 14.f) / 3.f) * smoothf((light - 0.35f) / 0.2f) * dry;
	pace = 5.5f * clampf((t - 8.f) / 10.f, 0.5f, 1.2f);
	float dusky = 0.4f;
	if (air.hoursHeard) {
		const bool edge = air.light > 0.01f || (air.hour > 17.f && air.hour < 23.5f) || (air.hour > 3.f && air.hour < 7.f);
		dusky = (air.light < 0.35f && edge) ? 1.f : 0.f;
	}
	midges = many * midgePlace[place] * within(air.day, 152.f, 243.f) * smoothf((3.3f - v) / 1.5f) * smoothf((t - 9.f) / 3.f) * (air.rain < 0.3f ? 1.f : 0.f) * dusky;
	tune = std::pow(2.f, k.tune);
	for (int c = 0; c < 2; c++) {
		scrape[c].set(c ? 8200.f : 7500.f, 1.5f, rate);
		beeLow[c].set(2500.f, rate);
	}
}

void Insects::process(float& l, float& r) {
	const float dt = 1.f / rate;
	float out[2] = {0.f, 0.f};
	// bees going by
	if (beeChance > 0.f && rng.chance(beeChance))
		for (Bee& b : bee)
			if (!b.on) {
				b.on = true;
				b.age = 0.f;
				b.lasts = rng.range(2.f, 6.f);
				b.hz = (rng.chance(0.6f) ? 190.f : 230.f) * rng.range(0.92f, 1.08f) * tune;
				b.from = rng.next() & 1 ? 1.f : -1.f;
				b.to = rng.chance(0.7f) ? -b.from : b.from;
				break;
			}
	float bl = 0.f, br = 0.f;
	for (Bee& b : bee) {
		if (!b.on)
			continue;
		b.age += dt;
		const float p = b.age / b.lasts;
		if (p >= 1.f) {
			b.on = false;
			continue;
		}
		b.wobble += 25.f * dt;
		if (b.wobble >= 1.f)
			b.wobble -= 1.f;
		b.phase += b.hz * (1.f + 0.03f * std::cos(PI * p) + 0.01f * sine(b.wobble)) * dt;
		if (b.phase >= 1.f)
			b.phase -= 1.f;
		const float s = (2.f * b.phase - 1.f) * sq(std::sin(PI * p));
		float gl, gr;
		panned(b.from + (b.to - b.from) * p, gl, gr);
		bl += s * gl;
		br += s * gr;
	}
	out[0] += beeLow[0].low(bl) * 0.3f;
	out[1] += beeLow[1].low(br) * 0.3f;
	// grasshoppers
	const int singers = hoppers > 0.02f ? 1 + (int) (3.f * hoppers + 0.5f) : 0;
	float hl = 0.f, hr = 0.f;
	for (int i = 0; i < 4; i++) {
		Hopper& h = hopper[i];
		if (h.left > 0.f) {
			h.left -= dt;
			h.scrape += pace * dt;
			if (h.scrape >= 1.f)
				h.scrape -= 1.f;
			const float e = h.scrape < 0.6f ? sq(std::sin(PI * h.scrape / 0.6f)) : 0.f;
			const float a = e * (0.4f + 0.6f * (1.f - h.left / h.lasts)) * h.far;
			float gl, gr;
			panned(h.pan, gl, gr);
			hl += a * gl;
			hr += a * gr;
		}
		else if (i < singers) {
			h.wait -= dt;
			if (h.wait <= 0.f) {
				h.n = 8 + rng.pick(10);
				h.lasts = h.left = (float) h.n / pace;
				h.scrape = 0.f;
				h.wait = rng.range(5.f, 15.f) / (0.5f + hoppers);
				h.pan = 0.9f * rng.bi();
				h.far = rng.range(0.35f, 1.f);
			}
		}
	}
	if (hl > 0.f || hr > 0.f || singers) {
		out[0] += scrape[0].band(rng.hiss()) * hl * 0.8f;
		out[1] += scrape[1].band(rng.hiss()) * hr * 0.8f;
	}
	// midges
	if (midges > 0.005f || midge[0].amp > 1e-4f || midge[1].amp > 1e-4f || midge[2].amp > 1e-4f || midge[3].amp > 1e-4f) {
		static const float seats[4] = {-0.8f, 0.8f, -0.3f, 0.4f};
		for (int i = 0; i < 4; i++) {
			Midge& m = midge[i];
			if (--m.until <= 0) {
				m.hzTo = rng.range(600.f, 1000.f) * tune;
				m.ampTo = midges * sq(rng.uni());
				m.until = (int) (rate * rng.range(0.3f, 1.5f));
				m.pan = seats[i];
			}
			m.hz += (m.hzTo - m.hz) * 3.f * dt;
			m.amp += (m.ampTo - m.amp) * 2.5f * dt;
			m.phase += m.hz * dt;
			if (m.phase >= 1.f)
				m.phase -= 1.f;
			float p2 = 2.f * m.phase;
			if (p2 >= 1.f)
				p2 -= 1.f;
			const float s = (sine(m.phase) + 0.5f * sine(p2)) * m.amp * 0.12f;
			float gl, gr;
			panned(m.pan, gl, gr);
			out[0] += s * gl;
			out[1] += s * gr;
		}
	}
	l += out[0];
	r += out[1];
}

// ---------------------------------------------------------------- the whole place

void Outdoors::setRate(float sampleRate) {
	rate = sampleRate > 1000.f ? sampleRate : 48000.f;
	wind.setRate(rate);
	trees.setRate(rate);
	rain.setRate(rate);
	thunder.setRate(rate);
	water.setRate(rate);
	birds.setRate(rate);
	insects.setRate(rate);
	for (int i = 0; i < NUM_LAYERS; i++)
		for (int c = 0; c < 2; c++)
			hush[i][c].set(2500.f, rate);
	tick = 0;
}

void Outdoors::seed(uint64_t v) {
	wind.rng.seed(v * 7919u + 1u);
	trees.rng.seed(v * 104729u + 2u);
	rain.rng.seed(v * 1299709u + 3u);
	thunder.rng.seed(v * 15485863u + 4u);
	water.rng.seed(v * 32452843u + 5u);
	insects.rng.seed(v * 49979687u + 6u);
	birds.seed(v * 67867967u + 7u);
}

void Outdoors::reset() {
	const float r = rate;
	*this = Outdoors();
	setRate(r);
}

void Outdoors::process(const Air& air, const Knobs& k, const bool* inMix, Heard& out) {
	if (tick == 0) {
		wind.control(air, k, EVERY);
		trees.control(air, k, EVERY);
		rain.control(air, k, EVERY);
		thunder.control(air, k, EVERY);
		water.control(air, k, rain.wet, EVERY);
		insects.control(air, k, EVERY);
		birds.control(air, k, rain.hush, EVERY);
	}
	if (++tick >= EVERY)
		tick = 0;

	float l[NUM_LAYERS] = {}, r[NUM_LAYERS] = {};
	wind.process(k, l[L_WIND], r[L_WIND]);
	trees.process(l[L_TREES], r[L_TREES]);
	rain.process(air, l[L_RAIN], r[L_RAIN]);
	thunder.process(air, k, l[L_THUNDER], r[L_THUNDER]);
	water.process(l[L_WATER], r[L_WATER]);
	birds.process(l[L_BIRDS], r[L_BIRDS]);
	insects.process(l[L_INSECTS], r[L_INSECTS]);

	const float snow = rain.hush * 0.75f;
	const float width = clampf(k.width, 0.f, 1.f);
	float left = 0.f, right = 0.f;
	for (int i = 0; i < NUM_LAYERS; i++) {
		const float g = 5.f * sq(clampf(k.layer[i], 0.f, 1.f) / 0.7f);
		float a = l[i] * g, b = r[i] * g;
		// snow takes the top off everything
		const float la = hush[i][0].low(a), lb = hush[i][1].low(b);
		a += snow * (la - a);
		b += snow * (lb - b);
		const float mid = 0.5f * (a + b), side = 0.5f * (a - b) * width;
		a = mid + side;
		b = mid - side;
		// the limit of a jack
		a = clampf(a, -12.f, 12.f);
		b = clampf(b, -12.f, 12.f);
		out.layerLeft[i] = a;
		out.layerRight[i] = b;
		if (!inMix || inMix[i]) {
			left += a;
			right += b;
		}
	}
	const float master = sq(clampf(k.level, 0.f, 1.f) / 0.7f);
	out.left = clampf(left * master, -12.f, 12.f);
	out.right = clampf(right * master, -12.f, 12.f);
	const float peak = std::max(std::fabs(out.left), std::fabs(out.right));
	env += (peak - env) * (peak > env ? 1.f - std::exp(-1.f / (0.01f * rate)) : 1.f - std::exp(-1.f / (0.3f * rate)));
	out.env = std::min(10.f, 2.f * env);
	out.song = birds.note;
	out.songHz = birds.noteHz;
	out.broke = trees.broke;
	out.birds = birds.heard;
	out.snow = rain.hush;
}

} // namespace weder
