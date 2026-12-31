// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
// Tests for the Weder Expander's engine (src/weder/Outdoors, Birds). `test_outdoors -v` also prints how loud each layer is.
#include "../src/weder/Outdoors.hpp"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace weder;

static int checks = 0, failures = 0;
static void check(bool ok, const std::string& what) {
	checks++;
	if (!ok) {
		failures++;
		std::printf("FAIL  %s\n", what.c_str());
	}
}
static std::string string_f(const char* format, ...) {
	char text[512];
	va_list args;
	va_start(args, format);
	std::vsnprintf(text, sizeof text, format, args);
	va_end(args);
	return text;
}
static bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }
static float rms(const std::vector<float>& x) {
	double s = 0;
	for (float v : x)
		s += (double) v * v;
	return x.empty() ? 0.f : (float) std::sqrt(s / (double) x.size());
}
static float peak(const std::vector<float>& x) {
	float p = 0;
	for (float v : x)
		p = std::max(p, std::fabs(v));
	return p;
}
// how much of a pitch is in it
static float tone(const std::vector<float>& x, float hz, float rate) {
	const double w = 2.0 * 3.14159265358979 * hz / rate;
	double re = 0, im = 0;
	for (size_t i = 0; i < x.size(); i++) {
		re += x[i] * std::cos(w * (double) i);
		im += x[i] * std::sin(w * (double) i);
	}
	return (float) (std::sqrt(re * re + im * im) / (double) std::max<size_t>(1, x.size()));
}
// how bright: crossings of nothing a second
static float crossings(const std::vector<float>& x, float rate) {
	int n = 0;
	for (size_t i = 1; i < x.size(); i++)
		if ((x[i - 1] < 0.f) != (x[i] < 0.f))
			n++;
	return (float) n * rate / (float) std::max<size_t>(1, x.size());
}
static bool sound(const std::vector<float>& x) {
	for (float v : x)
		if (!(v == v) || std::fabs(v) > 12.001f)
			return false;
	return true;
}

static Air air(float wind, float rain = 0.f, float degrees = 12.f, float day = 190.f, float hour = 12.f, float light = 0.7f) {
	Air a;
	a.wind = wind;
	a.rain = rain;
	a.degrees = degrees;
	a.day = day;
	a.hour = hour;
	a.light = light;
	return a;
}
struct Run {
	std::vector<float> left, right, layer[NUM_LAYERS];
	int songs = 0, breaks = 0;
	uint32_t birds = 0;
	float songHz = 0.f, env = 0.f, snow = 0.f;
};
// Plays a place for `seconds`, keeping what comes after `skip` seconds.
static Run play(Outdoors& o, const Air& a, const Knobs& k, float seconds, float skip = 0.f, const bool* inMix = nullptr) {
	Run r;
	Heard h;
	const int n = (int) (seconds * o.rate), from = (int) (skip * o.rate);
	for (int i = 0; i < n; i++) {
		o.process(a, k, inMix, h);
		if (h.song) {
			r.songs++;
			r.songHz = h.songHz;
		}
		r.breaks += h.broke;
		r.birds |= h.birds;
		if (i < from)
			continue;
		r.left.push_back(h.left);
		r.right.push_back(h.right);
		for (int j = 0; j < NUM_LAYERS; j++)
			r.layer[j].push_back(h.layerLeft[j]);
	}
	r.env = h.env;
	r.snow = h.snow;
	return r;
}
static Run place(const Air& a, const Knobs& k, float seconds, float skip = 0.f, uint64_t seed = 7, float rate = 48000.f) {
	Outdoors o;
	o.setRate(rate);
	o.seed(seed);
	return play(o, a, k, seconds, skip);
}

static void testTables() {
	check(std::string(placeName(MACHAIR)) == "MACHAIR" && std::string(placeName(WOOD)) == "WOOD", "the places have their names");
	check(std::string(layerName(L_THUNDER)) == "THUNDER" && std::string(groundName(POOL)) == "WATER", "the layers and grounds have their names");
	check(treeOfPlace(WOOD) == OAK && treeOfPlace(MOOR) == HEATHER && treeOfPlace(MACHAIR) == GRASS, "each place has its trees or ground");
	check(groundOfPlace(WOOD, 1.f) == LEAF && groundOfPlace(WOOD, 0.f) == EARTH && groundOfPlace(GARDEN, 1.f) == SLATE && groundOfPlace(SHORE, 0.f) == POOL, "rain falls on what the place has, and in a wood on leaves only while there are leaves");
	check(waterOfPlace(WOOD) == BURN && waterOfPlace(SHORE) == SHINGLE && waterOfPlace(MACHAIR) == SAND && waterOfPlace(GARDEN) == DRIP, "each place has its water");
	check(leavesOn(15.f) == 0.f && leavesOn(350.f) == 0.f && leavesOn(190.f) == 1.f, "no leaves in January or late December, full leaf in July");
	check(leavesOn(110.f) > 0.05f && leavesOn(110.f) < 0.95f && leavesOn(320.f) > 0.05f && leavesOn(320.f) < 0.95f, "leaves opening in April and falling in November");
	check(leavesDry(190.f) == 0.f && leavesDry(290.f) == 1.f, "leaves are dry in October and not in July");
	float rise, set;
	sunTimes(172.f, rise, set);
	check(near(set - rise, 16.7f, 0.5f) && near(0.5f * (rise + set), 12.f, 0.01f), string_f("midsummer's day is about 16.7 hours long, about noon (%.2f)", set - rise));
	sunTimes(355.f, rise, set);
	check(near(set - rise, 7.6f, 0.5f), string_f("midwinter's day is about 7.6 hours long (%.2f)", set - rise));
	sunTimes(80.f, rise, set);
	check(near(set - rise, 12.f, 0.4f), "at the equinox day and night are even");
}

static void testQuiet() {
	Knobs k;
	// a still, dry January noon in a field with the water and birds turned off
	k.place = FIELD;
	k.layer[L_WATER] = 0.f;
	k.layer[L_BIRDS] = 0.f;
	Run r = place(air(0.f, 0.f, 4.f, 15.f), k, 3.f);
	check(rms(r.left) < 1e-4f, string_f("no wind, no rain, no thunder, no insects: nothing (%.6f V)", rms(r.left)));
	for (int j : {L_WIND, L_TREES, L_RAIN, L_THUNDER, L_INSECTS})
		check(rms(r.layer[j]) < 1e-4f, string_f("%s is silent in a still, dry January", layerName(j)));
	check(r.env < 0.01f, "ENV is at nothing in silence");
	// every layer at LEVEL nothing
	Knobs off;
	for (float& v : off.layer)
		v = 0.f;
	r = place(air(15.f, 0.8f), off, 2.f);
	check(peak(r.left) == 0.f && peak(r.right) == 0.f, "every LEVEL at nothing is silence");
	Knobs low;
	low.level = 0.f;
	r = place(air(15.f, 0.8f), low, 2.f);
	check(peak(r.left) == 0.f && rms(r.layer[L_WIND]) > 0.1f, "the place's LEVEL at nothing silences left and right, and not the layers' own jacks");
}

static void testCorners() {
	int bad = 0, runs = 0;
	for (float rate : {44100.f, 96000.f})
		for (int p = 0; p < NUM_PLACES; p++)
			for (int corner = 0; corner < 4; corner++) {
				Knobs k;
				k.place = p;
				const bool hi = corner & 1;
				k.open = hi ? 1.f : 0.f;
				k.far = hi ? 0.f : 1.f;
				k.flow = hi ? 1.f : 0.f;
				k.birds = hi ? 12.f : 1.f;
				k.insects = hi ? 1.f : 0.f;
				k.tune = hi ? 1.f : -1.f;
				k.tree = (p + corner) % NUM_TREES;
				k.ground = (p + corner) % NUM_GROUNDS;
				k.water = (p + corner) % NUM_WATERS;
				for (float& v : k.layer)
					v = 1.f;
				k.level = 1.f;
				Air a = air(corner & 2 ? 30.f : 0.f, corner & 2 ? 1.f : 0.f, corner == 3 ? -5.f : 28.f, corner & 2 ? 300.f : 180.f, hi ? 5.f : 14.f);
				a.wetDays = corner & 2 ? 60.f : 0.f;
				a.hardFrost = corner == 3;
				Outdoors o;
				o.setRate(rate);
				o.seed(100 + runs);
				Heard h;
				bool ok = true;
				for (int i = 0; i < (int) (1.5f * rate); i++) {
					a.strike = i == 1000;
					a.strikeFar = 0.1f;
					a.thunder = corner & 2 ? 1.f : 0.f;
					a.drop = i % 2000 == 0;
					o.process(a, k, nullptr, h);
					ok = ok && h.left == h.left && h.right == h.right && std::fabs(h.left) <= 12.001f && std::fabs(h.right) <= 12.001f && h.env >= 0.f && h.env <= 10.f;
					for (int j = 0; j < NUM_LAYERS; j++)
						ok = ok && h.layerLeft[j] == h.layerLeft[j] && std::fabs(h.layerLeft[j]) <= 12.001f && std::fabs(h.layerRight[j]) <= 12.001f;
				}
				runs++;
				bad += !ok;
			}
	check(bad == 0, string_f("every place at the corners of its knobs and weather, at 44.1 and 96 kHz: finite and inside 12 V (%d of %d not)", bad, runs));
}

static void testWind() {
	Knobs k;
	k.open = 0.6f;
	Run a = place(air(4.f), k, 4.f, 1.f), b = place(air(16.f), k, 4.f, 1.f);
	const float ratio = rms(b.layer[L_WIND]) / std::max(1e-9f, rms(a.layer[L_WIND]));
	check(ratio > 5.f && ratio < 12.f, string_f("four times the wind is about eight times the rush (%.1f)", ratio));
	check(crossings(b.layer[L_WIND], 48000.f) > 1.3f * crossings(a.layer[L_WIND], 48000.f), "a stronger wind is a higher rush");
	check(place(air(0.f), k, 1.f).layer[L_WIND].size() && rms(place(air(0.f), k, 1.f).layer[L_WIND]) < 1e-5f, "no wind, no sound of it");
	// a whistle at a fifth of the speed over the thickness: 3 mm at 10 m/s is 667 Hz
	k.open = 1.f;
	Run w = place(air(10.f), k, 6.f, 1.f);
	const float at = tone(w.layer[L_WIND], 667.f, 48000.f), under = tone(w.layer[L_WIND], 560.f, 48000.f), over = tone(w.layer[L_WIND], 790.f, 48000.f);
	check(at > 1.6f * under && at > 1.6f * over, string_f("a 3 mm wire whistles near 667 Hz in 10 m/s (%.4f against %.4f and %.4f)", at, under, over));
	k.tune = 1.f;
	Run w2 = place(air(10.f), k, 6.f, 1.f);
	check(tone(w2.layer[L_WIND], 1333.f, 48000.f) > 1.6f * tone(w2.layer[L_WIND], 1120.f, 48000.f), "TUNE an octave up puts the whistle an octave up");
	k.tune = 0.f;
	k.open = 0.f;
	Run lee = place(air(10.f), k, 4.f, 1.f);
	check(rms(lee.layer[L_WIND]) < 0.6f * rms(w.layer[L_WIND]) && crossings(lee.layer[L_WIND], 48000.f) < crossings(w.layer[L_WIND], 48000.f), "in the lee it is quieter and duller than out on the top");
	// buffets only over force 6
	Wind one;
	one.setRate(48000.f);
	one.control(air(8.f), k, 16);
	const float calm = one.buffet;
	k.open = 1.f;
	one.control(air(18.f), k, 16);
	check(calm == 0.f && one.buffet > 0.f, "buffets come in over force 6 and not under");
	Run r44 = place(air(10.f), k, 3.f, 1.f, 7, 44100.f), r96 = place(air(10.f), k, 3.f, 1.f, 7, 96000.f);
	check(near(rms(r44.layer[L_WIND]) / rms(r96.layer[L_WIND]), 1.f, 0.3f), string_f("the wind is as loud at 44.1 as at 96 kHz (%.2f)", rms(r44.layer[L_WIND]) / rms(r96.layer[L_WIND])));
}

static void testTrees() {
	Knobs k;
	k.tree = OAK;
	Trees t;
	t.setRate(48000.f);
	t.control(air(1.5f), k, 16);
	const float under = t.stand[0].tapChance;
	t.control(air(3.f), k, 16);
	const float over = t.stand[0].tapChance;
	check(under == 0.f && over > 0.f, "leaves begin to rustle at force 2 and not under it");
	t.control(air(8.f, 0.f, 4.f, 15.f), k, 16);
	check(t.stand[0].tapChance == 0.f, "an oak has no leaves to rustle in January");
	t.control(air(8.f), k, 16);
	const float eight = t.stand[0].tapChance;
	t.control(air(14.f), k, 16);
	check(t.stand[0].tapChance > 3.f * eight, "the leaves' taps climb steeply with the wind");
	Run july = place(air(8.f), k, 3.f, 0.5f), october = place(air(8.f, 0.f, 12.f, 290.f), k, 3.f, 0.5f), january = place(air(8.f, 0.f, 4.f, 15.f), k, 3.f, 0.5f);
	check(rms(october.layer[L_TREES]) > 1.2f * rms(july.layer[L_TREES]), "dry leaves in October are louder than July's");
	check(rms(january.layer[L_TREES]) < rms(july.layer[L_TREES]) && rms(january.layer[L_TREES]) > 0.f, "in January an oak is its twigs and nothing else");
	k.tree = BIRCH;
	Run birch = place(air(8.f), k, 3.f, 0.5f);
	check(crossings(birch.layer[L_TREES], 48000.f) > 1.2f * crossings(july.layer[L_TREES], 48000.f), "a birch's small leaves are brighter than an oak's");
	k.tree = PINE;
	Run pineJuly = place(air(8.f), k, 2.f, 0.5f), pineJanuary = place(air(8.f, 0.f, 12.f, 15.f), k, 2.f, 0.5f);
	check(pineJuly.layer[L_TREES] == pineJanuary.layer[L_TREES], "a pine is the same in January as in July");
	// a needle of 1 mm sighs near 1 kHz in 5 m/s; a twig of 5 mm murmurs near 200 Hz
	Run sigh = place(air(5.f), k, 4.f, 0.5f);
	k.tree = OAK;
	Run murmur = place(air(5.f, 0.f, 4.f, 15.f), k, 4.f, 0.5f);
	check(crossings(sigh.layer[L_TREES], 48000.f) > 1.8f * crossings(murmur.layer[L_TREES], 48000.f), string_f("needles sigh higher than bare twigs murmur (%.0f against %.0f crossings a second)", crossings(sigh.layer[L_TREES], 48000.f), crossings(murmur.layer[L_TREES], 48000.f)));
	for (int kind : {REED, HEATHER, GRASS}) {
		k.tree = kind;
		Run r = place(air(8.f, 0.f, 4.f, 15.f), k, 2.f, 0.5f);
		check(rms(r.layer[L_TREES]) > 0.005f, string_f("%s is heard all year", treeName(kind)));
	}
	// boughs
	k.tree = OAK;
	t.control(air(9.f), k, 16);
	const float noCreak = t.creakChance;
	t.control(air(14.f), k, 16);
	const float creak = t.creakChance;
	k.tree = GRASS;
	t.control(air(14.f), k, 16);
	check(noCreak == 0.f && creak > 0.f && t.creakChance == 0.f, "boughs creak over force 6, and grass has none");
	k.tree = OAK;
	Trees gale, breeze;
	gale.setRate(48000.f);
	breeze.setRate(48000.f);
	gale.rng.seed(3);
	breeze.rng.seed(3);
	int broke = 0, brokeBreeze = 0;
	bool fine = true;
	for (int i = 0; i < 48000 * 300; i++) {
		if (i % 16 == 0) {
			gale.control(air(20.f), k, 16);
			breeze.control(air(15.f), k, 16);
		}
		float l = 0.f, r = 0.f;
		gale.process(l, r);
		fine = fine && l == l && std::fabs(l) < 40.f;
		broke += gale.broke;
		breeze.process(l, r);
		brokeBreeze += breeze.broke;
	}
	check(broke >= 2 && broke <= 20 && brokeBreeze == 0 && fine, string_f("in a gale a bough breaks now and then, and never under one (%d in five minutes)", broke));
	// as the place has it
	Knobs wood;
	Trees w;
	w.setRate(48000.f);
	w.control(air(8.f), wood, 16);
	check(w.stand[0].kind == OAK && w.stand[1].kind == BIRCH && w.stand[1].share > 0.f, "a wood is oak with birch at its edge");
	wood.place = MOOR;
	w.control(air(8.f), wood, 16);
	check(w.stand[0].kind == HEATHER && w.stand[1].share == 0.f, "a moor is heather");
}

static void testRain() {
	Knobs k;
	k.ground = EARTH;
	Run dry = place(air(2.f, 0.f), k, 2.f), light = place(air(2.f, 0.1f), k, 4.f, 1.f), heavy = place(air(2.f, 0.9f), k, 4.f, 1.f);
	check(rms(dry.layer[L_RAIN]) == 0.f, "no rain, no sound of it");
	check(rms(heavy.layer[L_RAIN]) > 3.f * rms(light.layer[L_RAIN]) && rms(light.layer[L_RAIN]) > 0.005f, string_f("heavy rain is much louder than light (%.3f against %.3f V)", rms(heavy.layer[L_RAIN]), rms(light.layer[L_RAIN])));
	Rain r;
	r.setRate(48000.f);
	r.control(air(0.f, 0.05f), k, 16);
	const float few = (r.midChance + r.nearChance) * 48000.f;
	r.control(air(0.f, 1.f), k, 16);
	const float many = (r.midChance + r.nearChance) * 48000.f;
	check(few > 4.f && few < 30.f && many > 300.f, string_f("a few drops a second in drizzle, hundreds made in a downpour (%.0f and %.0f)", few, many));
	// one of Weder's drops is a drop heard
	{
		Rain a, b;
		a.setRate(48000.f);
		b.setRate(48000.f);
		a.rng.seed(5);
		b.rng.seed(5);
		Air wet = air(0.f, 0.02f);
		a.control(wet, k, 16);
		b.control(wet, k, 16);
		float most = 0.f;
		for (int i = 0; i < 4800; i++) {
			float la = 0.f, ra = 0.f, lb = 0.f, rb = 0.f;
			Air now = wet;
			now.drop = i == 100;
			a.process(now, la, ra);
			b.process(wet, lb, rb);
			if (i < 100)
				check(la == lb || i > 0, "");
			most = std::max(most, std::fabs(la - lb));
		}
		checks -= 99; // one check, not a hundred
		check(most > 0.05f, string_f("each of Weder's drops is a drop heard (%.3f)", most));
		Air none = air(0.f, 0.f);
		Rain c;
		c.setRate(48000.f);
		c.control(none, k, 16);
		none.drop = true;
		float l = 0.f, rr = 0.f;
		c.process(none, l, rr);
		none.drop = false;
		float sum = 0.f;
		for (int i = 0; i < 2000; i++) {
			l = rr = 0.f;
			c.process(none, l, rr);
			sum += std::fabs(l);
		}
		check(sum == 0.f, "and none when it is not raining");
	}
	// what it falls on
	k.ground = TIN;
	Run tin = place(air(0.f, 0.6f), k, 4.f, 1.f);
	k.ground = EARTH;
	Run earth = place(air(0.f, 0.6f), k, 4.f, 1.f);
	check(tone(tin.layer[L_RAIN], 430.f, 48000.f) > 4.f * tone(earth.layer[L_RAIN], 430.f, 48000.f) * rms(tin.layer[L_RAIN]) / rms(earth.layer[L_RAIN]) * 0.25f && tone(tin.layer[L_RAIN], 1130.f, 48000.f) > 3.f * tone(tin.layer[L_RAIN], 800.f, 48000.f), "tin rings at its own pitches");
	k.ground = GLASS;
	Run glass = place(air(0.f, 0.6f), k, 4.f, 1.f);
	check(crossings(glass.layer[L_RAIN], 48000.f) > 1.5f * crossings(earth.layer[L_RAIN], 48000.f), "glass is brighter than earth");
	{
		Rain pool, slate;
		pool.setRate(48000.f);
		slate.setRate(48000.f);
		Knobs kp, ks;
		kp.ground = POOL;
		ks.ground = SLATE;
		Air wet = air(0.f, 0.8f);
		int bubbles = 0, none = 0;
		for (int i = 0; i < 48000; i++) {
			if (i % 16 == 0) {
				pool.control(wet, kp, 16);
				slate.control(wet, ks, 16);
			}
			float l = 0.f, rr = 0.f;
			pool.process(wet, l, rr);
			slate.process(wet, l, rr);
			bubbles = std::max(bubbles, pool.bubbles.sounding());
			none = std::max(none, slate.bubbles.sounding());
		}
		check(bubbles > 0 && none == 0, "drops on water leave bubbles, and on slate none");
	}
	{
		// a bubble a millimetre in radius rings near 3.3 kHz and rises as it dies
		Bubbles b;
		b.rate = 48000.f;
		b.add(3260.f, 0.02f, 1.f, 0.f, 0.2f);
		std::vector<float> x;
		for (int i = 0; i < 2400; i++) {
			float l = 0.f, r2 = 0.f;
			b.process(l, r2);
			x.push_back(l);
		}
		std::vector<float> first(x.begin(), x.begin() + 480), later(x.begin() + 1440, x.begin() + 1920);
		const float hz = 0.5f * crossings(first, 48000.f), hz2 = 0.5f * crossings(later, 48000.f);
		check(near(hz, 3300.f, 150.f) && hz2 > hz * 1.03f && peak(later) < 0.3f * peak(first), string_f("a bubble rings at its pitch, rises and dies (%.0f then %.0f Hz)", hz, hz2));
	}
	// snow, sleet, hail, and the drips after
	k.ground = EARTH;
	Run snow = place(air(0.f, 0.6f, 0.f), k, 30.f, 1.f), sleet = place(air(0.f, 0.6f, 2.f), k, 4.f, 1.f), rain = place(air(0.f, 0.6f, 8.f), k, 4.f, 1.f);
	check(rms(snow.layer[L_RAIN]) == 0.f && snow.snow > 0.9f, string_f("under 1 C it snows: no drops, and the place is hushed (%.2f)", snow.snow));
	check(rms(sleet.layer[L_RAIN]) > 0.1f * rms(rain.layer[L_RAIN]) && rms(sleet.layer[L_RAIN]) < 0.8f * rms(rain.layer[L_RAIN]) && rain.snow < 0.01f, "at 2 C it is sleet, between the two, and at 8 C nothing is hushed");
	{
		Knobs kw;
		kw.place = WOOD;
		kw.layer[L_BIRDS] = 0.f;
		Outdoors a, b;
		a.seed(9);
		b.seed(9);
		Run cold = play(a, air(3.f, 0.5f, 0.f), kw, 40.f, 30.f), warm = play(b, air(3.f, 0.f, 0.f), kw, 40.f, 30.f);
		check(crossings(cold.layer[L_WATER], 48000.f) < 0.85f * crossings(warm.layer[L_WATER], 48000.f), "falling snow takes the top off the rest of the place");
	}
	r.control(air(0.f, 0.7f, 15.f), k, 16);
	check(!r.hail, "no hail without thunder");
	Air storm = air(0.f, 0.7f, 15.f);
	storm.thunder = 0.5f;
	r.control(storm, k, 16);
	check(r.hail, "hail in a thunderstorm's heavy rain");
	{
		Rain d;
		d.setRate(48000.f);
		for (int i = 0; i < 48000 * 20 / 16; i++)
			d.control(air(0.f, 0.5f), k, 16);
		check(d.wet > 0.95f && d.dripChance == 0.f, "while it rains the place gets wet, and nothing drips yet");
		d.control(air(0.f, 0.f), k, 16);
		const float first = d.dripChance * 48000.f;
		for (int i = 0; i < 48000 * 120 / 16; i++)
			d.control(air(0.f, 0.f), k, 16);
		const float later = d.dripChance * 48000.f;
		check(first > 3.f && later < 0.1f * first && later >= 0.f, string_f("after rain it drips on, slowing over two minutes (%.1f then %.2f a second)", first, later));
	}
}

static void testThunder() {
	Knobs k;
	Run none = place(air(2.f), k, 2.f);
	check(rms(none.layer[L_THUNDER]) == 0.f, "no thunder, no sound of it");
	Outdoors o;
	o.seed(4);
	Heard h;
	std::vector<float> during, after, shapes, outs;
	Air a = air(0.f);
	for (int i = 0; i < 48000 * 6; i++) {
		const float sec = (float) i / 48000.f;
		a.thunder = sec < 3.f ? 0.5f + 0.5f * std::sin(sec * 3.f) : 0.f;
		o.process(a, k, nullptr, h);
		(sec < 3.f ? during : (sec > 3.5f ? after : outs)).push_back(h.layerLeft[L_THUNDER]);
	}
	check(rms(during) > 0.2f && rms(after) < 0.02f * rms(during), string_f("the rumble follows Weder's shape, and stops when it does (%.2f V then %.4f)", rms(during), rms(after)));
	check(crossings(during, 48000.f) < 500.f, "the rumble is low");
	// a near strike cracks after Weder's own wait; a far one does not
	auto crackAfter = [&](float far, float knob, float from, float to) {
		Outdoors t;
		t.seed(4);
		Knobs kk;
		kk.far = knob;
		Air s = air(0.f);
		Heard hh;
		std::vector<float> x;
		for (int i = 0; i < 48000 * 4; i++) {
			s.strike = i == 10;
			s.strikeFar = far;
			t.process(s, kk, nullptr, hh);
			const float sec = (float) i / 48000.f;
			if (sec >= from && sec < to)
				x.push_back(hh.layerLeft[L_THUNDER]);
		}
		return rms(x);
	};
	check(crackAfter(0.1f, 0.5f, 0.4f, 0.6f) > 0.2f && crackAfter(0.1f, 0.5f, 0.f, 0.38f) == 0.f, "a near strike cracks, 0.4 s after the flash at a tenth of the way off");
	check(crackAfter(0.8f, 0.5f, 0.f, 4.f) == 0.f, "a far strike does not crack");
	check(crackAfter(0.2f, 1.f, 0.f, 4.f) == 0.f && crackAfter(0.5f, 0.f, 1.3f, 1.6f) > 0.1f, "FAR puts the storm twice as far or half as far as Weder says");
}

static void testWater() {
	Knobs k;
	k.water = BURN;
	Water w;
	w.setRate(48000.f);
	k.flow = 0.f;
	w.control(air(0.f), k, 0.f, 16);
	const float trickle = w.bubbleChance * 48000.f;
	k.flow = 1.f;
	w.control(air(0.f), k, 0.f, 16);
	const float spate = w.bubbleChance * 48000.f;
	check(near(trickle, 0.f, 0.01f) && spate > 1500.f && spate <= 3000.f, string_f("a burn: nothing at FLOW nothing, thousands of bubbles a second in spate (%.0f)", spate));
	k.flow = 0.3f;
	w.control(air(0.f), k, 0.f, 16);
	const float dryWeek = w.bubbleChance;
	Air wet = air(0.f);
	wet.wetDays = 25.f;
	w.control(wet, k, 0.f, 16);
	check(w.bubbleChance > 5.f * dryWeek, "three wet days swell it");
	Air frost = air(0.f, 0.f, -4.f);
	frost.hardFrost = true;
	for (int i = 0; i < 48000 * 150 / 16; i++)
		w.control(frost, k, 0.f, 16);
	check(w.bubbleChance < 0.02f * dryWeek && w.iceChance > 0.f, "a third day of hard frost stills it to the ticking of ice");
	k.flow = 0.6f;
	Run burn = place(air(0.f), k, 4.f, 1.f);
	check(rms(burn.layer[L_WATER]) > 0.1f && crossings(burn.layer[L_WATER], 48000.f) > 800.f, string_f("a burn is heard (%.2f V)", rms(burn.layer[L_WATER])));
	k.tune = 1.f;
	Run high = place(air(0.f), k, 4.f, 1.f);
	check(crossings(high.layer[L_WATER], 48000.f) > 1.3f * crossings(burn.layer[L_WATER], 48000.f), "TUNE lifts the bubbles");
	k.tune = 0.f;
	k.water = DRIP;
	Water tap;
	tap.setRate(48000.f);
	tap.control(air(0.f), k, 0.f, 16);
	const float drips = tap.dripChance * 48000.f;
	tap.control(air(0.f), k, 1.f, 16);
	check(drips > 0.3f && drips < 4.f && tap.dripChance * 48000.f > drips, string_f("a drip is a drop or two a second, more when the place is wet (%.1f)", drips));
	// the sea: a wave every 6 to 12 seconds, taller in a wind; pebbles on shingle and none on sand
	for (int kind : {SHINGLE, SAND}) {
		k.water = kind;
		Water sea;
		sea.setRate(48000.f);
		sea.rng.seed(11);
		std::vector<float> x;
		std::vector<float> periods;
		float last = 0.f, since = 0.f;
		for (int i = 0; i < 48000 * 60; i++) {
			if (i % 16 == 0)
				sea.control(air(8.f), k, 0.f, 16);
			float l = 0.f, r = 0.f;
			sea.process(l, r);
			x.push_back(l);
			since += 1.f / 48000.f;
			if (sea.wave < last) {
				periods.push_back(since);
				since = 0.f;
			}
			last = sea.wave;
		}
		bool ok = periods.size() >= 5;
		for (size_t i = 1; i < periods.size(); i++)
			ok = ok && periods[i] >= 5.99f && periods[i] <= 12.01f;
		check(ok, string_f("%s: a wave every 6 to 12 seconds (%zu in a minute)", waterName(kind), periods.size()));
		check(rms(x) > 0.02f && sound(x), string_f("%s is heard", waterName(kind)));
		if (kind == SHINGLE) {
			int ringing = 0;
			for (int c = 0; c < 2; c++)
				for (int j = 0; j < 6; j++)
					ringing += sea.pebble[c][j].g > 0.f;
			check(ringing == 12, "shingle has its pebbles");
		}
	}
	k.water = SHINGLE;
	Water calm, rough;
	calm.setRate(48000.f);
	rough.setRate(48000.f);
	calm.control(air(1.f), k, 0.f, 16);
	rough.control(air(18.f), k, 0.f, 16);
	check(rough.height > 2.f * calm.height, "the sea is taller in a wind");
	Knobs as;
	as.place = SHORE;
	Water pl;
	pl.setRate(48000.f);
	pl.control(air(0.f), as, 0.f, 16);
	check(pl.kind == SHINGLE, "the shore's water is the sea on shingle, unless the menu says otherwise");
}

static void testInsects() {
	Insects in;
	in.setRate(48000.f);
	Knobs k;
	k.place = GARDEN;
	k.insects = 1.f;
	auto bees = [&](const Air& a, int place = GARDEN) {
		k.place = place;
		in.control(a, k, 16);
		return in.bees;
	};
	check(bees(air(2.f, 0.f, 20.f, 190.f)) > 0.8f, "bees on a warm, dry July day in a garden");
	check(bees(air(2.f, 0.f, 20.f, 15.f)) == 0.f, "none in January");
	check(bees(air(2.f, 0.f, 9.f, 190.f)) == 0.f, "none under 12 C");
	check(bees(air(2.f, 0.3f, 20.f, 190.f)) == 0.f, "none in rain");
	check(bees(air(10.f, 0.f, 20.f, 190.f)) == 0.f, "none in a wind over force 4");
	check(bees(air(2.f, 0.f, 20.f, 190.f, 1.f, 0.f)) == 0.f, "none at night");
	check(bees(air(2.f, 0.f, 20.f, 190.f), SHORE) == 0.f, "none on the shore");
	k.place = FIELD;
	in.control(air(2.f, 0.f, 22.f, 200.f, 13.f, 0.9f), k, 16);
	const float warmPace = in.pace, warm = in.hoppers;
	in.control(air(2.f, 0.f, 15.5f, 200.f, 13.f, 0.9f), k, 16);
	check(warm > 0.8f && in.hoppers > 0.f && in.pace < 0.8f * warmPace, string_f("grasshoppers in a sunny July field, slower when it is cool (%.1f against %.1f scrapes a second)", in.pace, warmPace));
	in.control(air(2.f, 0.f, 22.f, 100.f, 13.f, 0.9f), k, 16);
	check(in.hoppers == 0.f, "no grasshoppers in April");
	k.place = MOOR;
	in.control(air(1.f, 0.f, 13.f, 190.f, 21.5f, 0.05f), k, 16);
	const float dusk = in.midges;
	in.control(air(1.f, 0.f, 13.f, 190.f, 13.f, 0.9f), k, 16);
	const float noon = in.midges;
	in.control(air(6.f, 0.f, 13.f, 190.f, 21.5f, 0.05f), k, 16);
	check(dusk > 0.8f && noon == 0.f && in.midges == 0.f, "midges on a still July dusk on the moor, and not at noon or in a breeze");
	k.place = GARDEN;
	in.control(air(1.f, 0.f, 13.f, 190.f, 21.5f, 0.05f), k, 16);
	check(in.midges == 0.f, "no midges in a garden");
	Knobs f;
	f.place = FIELD;
	f.insects = 1.f;
	Run summer = place(air(2.f, 0.f, 22.f, 200.f, 13.f, 0.9f), f, 40.f, 2.f), winter = place(air(2.f, 0.f, 5.f, 20.f, 13.f, 0.5f), f, 5.f);
	check(rms(summer.layer[L_INSECTS]) > 0.02f && rms(winter.layer[L_INSECTS]) == 0.f, string_f("insects are heard in summer and not in winter (%.3f V)", rms(summer.layer[L_INSECTS])));
	f.insects = 0.f;
	check(rms(place(air(2.f, 0.f, 22.f, 200.f, 13.f, 0.9f), f, 5.f).layer[L_INSECTS]) == 0.f, "MANY at nothing is none");
}

enum { BLACKBIRD, ROBIN, SONG_THRUSH, WREN, GREAT_TIT, CHIFFCHAFF, WOOD_PIGEON, CUCKOO, TAWNY_OWL, WOODPECKER, HOUSE_SPARROW, SWIFT, ROOK, YELLOWHAMMER, SKYLARK, CURLEW, LAPWING, RED_GROUSE, HERRING_GULL, OYSTERCATCHER, CORNCRAKE };

static void testWhoSings() {
	check(std::string(species(BLACKBIRD).name) == "BLACKBIRD" && std::string(species(CORNCRAKE).name) == "CORNCRAKE" && std::string(species(WOODPECKER).name) == "WOODPECKER", "twenty-one birds, in their order");
	float rise, set;
	sunTimes(130.f, rise, set);
	auto at = [&](int bird, float minutesFromSunrise, int placeOf = WOOD, float day = 130.f) {
		float r2, s2;
		sunTimes(day, r2, s2);
		return singsNow(bird, air(1.f, 0.f, 10.f, day, r2 + minutesFromSunrise / 60.f, 0.3f), placeOf);
	};
	// the dawn's order
	check(at(ROBIN, -70.f) > 0.3f && at(BLACKBIRD, -70.f) == 0.f && at(SONG_THRUSH, -70.f) == 0.f, "the robin is first, well before light");
	check(at(BLACKBIRD, -52.f) > 0.3f && at(SONG_THRUSH, -52.f) == 0.f, "then the blackbird");
	check(at(SONG_THRUSH, -40.f) > 0.3f && at(SONG_THRUSH, -47.f) < 0.01f, "the song thrush from about three quarters of an hour before sunrise");
	check(at(WREN, -32.f) > 0.3f && at(GREAT_TIT, -32.f) == 0.f && at(GREAT_TIT, -10.f) > 0.3f, "the wren early, the great tit later");
	check(at(HOUSE_SPARROW, 0.f, GARDEN) == 0.f && at(HOUSE_SPARROW, 25.f, GARDEN) > 0.3f, "the house sparrow not until after sunrise");
	check(at(BLACKBIRD, 30.f) > 0.9f && at(BLACKBIRD, 360.f) < 0.5f * at(BLACKBIRD, 30.f) && at(BLACKBIRD, 360.f) > 0.f, "the chorus is fullest at dawn and thinner by midday");
	const float duskAt = (set - rise) * 60.f;
	check(at(BLACKBIRD, duskAt - 20.f) > 0.7f && at(BLACKBIRD, duskAt + 90.f) == 0.f, "the blackbird sings again at dusk, and not in the dark");
	// night
	check(singsNow(TAWNY_OWL, air(1.f, 0.f, 5.f, 300.f, 23.5f, 0.f), WOOD) > 0.8f && singsNow(TAWNY_OWL, air(1.f, 0.f, 5.f, 300.f, 12.f, 0.5f), WOOD) == 0.f, "the tawny owl at night and not at noon");
	check(singsNow(CORNCRAKE, air(1.f, 0.f, 12.f, 160.f, 0.5f, 0.f), MACHAIR) > 0.8f, "the corncrake through a June night");
	check(singsNow(BLACKBIRD, air(1.f, 0.f, 12.f, 130.f, 1.f, 0.f), WOOD) == 0.f, "no blackbird at one in the morning");
	// months
	check(singsNow(CUCKOO, air(1.f, 0.f, 12.f, 140.f, 9.f), WOOD) > 0.3f && singsNow(CUCKOO, air(1.f, 0.f, 12.f, 15.f, 10.f), WOOD) == 0.f && singsNow(CUCKOO, air(1.f, 0.f, 12.f, 240.f, 9.f), WOOD) == 0.f, "the cuckoo in May, and not in January or September");
	check(singsNow(SWIFT, air(1.f, 0.f, 16.f, 180.f, 20.5f, 0.3f), GARDEN) > 0.5f && singsNow(SWIFT, air(1.f, 0.f, 8.f, 80.f, 18.f, 0.3f), GARDEN) == 0.f, "swifts on a June evening, and none in March");
	check(singsNow(ROBIN, air(1.f, 0.f, 3.f, 15.f, 8.5f, 0.2f), GARDEN) > 0.3f && singsNow(BLACKBIRD, air(1.f, 0.f, 3.f, 15.f, 8.5f, 0.2f), GARDEN) == 0.f, "the robin sings in January, when the blackbird does not");
	check(singsNow(CHIFFCHAFF, air(1.f, 0.f, 8.f, 40.f, 8.f), WOOD) == 0.f && singsNow(CHIFFCHAFF, air(1.f, 0.f, 10.f, 100.f, 7.f), WOOD) > 0.3f, "the chiffchaff comes in March");
	check(singsNow(CURLEW, air(1.f, 0.f, 10.f, 120.f, 9.f), MOOR) > singsNow(CURLEW, air(1.f, 0.f, 10.f, 350.f, 10.f), MOOR) && singsNow(CURLEW, air(1.f, 0.f, 10.f, 350.f, 10.f), SHORE) > singsNow(CURLEW, air(1.f, 0.f, 10.f, 120.f, 9.f), SHORE), "the curlew is the moor's in spring and the shore's in winter");
	// places
	int wrong = 0, homeless = 0;
	for (int b = 0; b < NUM_BIRDS; b++) {
		int homes = 0;
		for (int p = 0; p < NUM_PLACES; p++) {
			const bool lives = species(b).places >> p & 1;
			homes += lives;
			float most = 0.f;
			for (float day = 10.f; day < 365.f; day += 30.f)
				for (float hour = 0.5f; hour < 24.f; hour += 1.f)
					most = std::max(most, singsNow(b, air(1.f, 0.f, 12.f, day, hour, 0.3f), p));
			wrong += lives ? most < 0.5f : most > 0.f;
		}
		homeless += homes == 0;
	}
	check(wrong == 0 && homeless == 0, string_f("every bird is heard in its own places at some hour of the year, and nowhere else (%d wrong)", wrong));
	for (int p = 0; p < NUM_PLACES; p++) {
		int kinds = 0;
		for (int b = 0; b < NUM_BIRDS; b++)
			kinds += species(b).places >> p & 1;
		check(kinds >= 3, string_f("%s has at least three kinds of bird (%d)", placeName(p), kinds));
	}
	check(species(CORNCRAKE).places == 1u << MACHAIR && (species(SKYLARK).places >> MACHAIR & 1), "the corncrake is the machair's, and the skylark sings there too");
	// the weather
	const Air fine = air(1.f, 0.f, 12.f, 130.f, 6.f, 0.4f);
	Air drizzle = fine, pouring = fine, gale = fine;
	drizzle.rain = 0.2f;
	pouring.rain = 0.8f;
	gale.wind = 15.f;
	check(singsNow(GREAT_TIT, drizzle, WOOD) == 0.f && singsNow(SONG_THRUSH, drizzle, WOOD) > 0.3f * singsNow(SONG_THRUSH, fine, WOOD), "light rain silences the great tit and not the song thrush");
	bool silent = true;
	for (int b = 0; b < NUM_BIRDS; b++)
		for (int p = 0; p < NUM_PLACES; p++)
			silent = silent && singsNow(b, pouring, p) == 0.f && singsNow(b, gale, p) == 0.f;
	check(silent, "heavy rain and a wind over force 6 silence them all");
	// a day too short to follow
	Air quick = air(1.f, 0.f, 10.f, 100.f, 3.f, 0.f);
	quick.hoursHeard = false;
	check(singsNow(BLACKBIRD, quick, WOOD) > 0.1f && singsNow(TAWNY_OWL, quick, WOOD) > 0.05f, "when the hours go by too fast, the day's birds and the night's are both in the cast");
	Air other = quick;
	other.hour = 15.f;
	check(singsNow(BLACKBIRD, quick, WOOD) == singsNow(BLACKBIRD, other, WOOD), "and the hour makes no difference then");
}

static void testVerses() {
	Birds b;
	b.setRate(48000.f);
	b.seed(21);
	int outside = 0, disorder = 0, empty = 0, tooMany = 0;
	for (int kind = 0; kind < NUM_BIRDS; kind++) {
		const Species& sp = species(kind);
		for (int v = 0; v < 200; v++) {
			Birds::Singer& s = b.singer[1];
			s.kind = kind;
			s.lift = 1.f;
			if (v == 0)
				s.phrase = 0;
			b.write(s);
			empty += s.notes == 0 || !(s.verseLasts > 0.f);
			tooMany += s.notes > MOST_NOTES;
			for (int i = 0; i < s.notes; i++) {
				const Birds::Note& n = s.note[i];
				const bool twitter = kind == BLACKBIRD && n.from >= 3900.f;
				const float lo = sp.low * 0.8f, hi = sp.high * 1.3f;
				if (!twitter && kind != WOODPECKER && (n.from < lo || n.from > hi || n.to < lo * 0.8f || n.to > hi * 1.2f))
					outside++;
				if (!(n.lasts > 0.f) || (i > 0 && n.at < s.note[i - 1].at + s.note[i - 1].lasts - 1e-4f) || n.at + n.lasts > s.verseLasts)
					disorder++;
			}
		}
	}
	check(outside == 0, string_f("every note of every bird is inside its own span of pitch (%d outside)", outside));
	check(disorder == 0 && empty == 0 && tooMany == 0, "every verse has notes, in order, none over another");
	auto verse = [&](int kind) -> Birds::Singer& {
		Birds::Singer& s = b.singer[2];
		s.kind = kind;
		s.lift = 1.f;
		s.phrase = 0;
		b.write(s);
		return s;
	};
	{
		int repeats = 0;
		for (int v = 0; v < 50; v++) {
			Birds::Singer& s = verse(SONG_THRUSH);
			bool again = false;
			for (int i = 0; i < s.notes && !again; i++)
				for (int j = i + 1; j < s.notes && j <= i + 4; j++)
					if (s.note[i].from == s.note[j].from && s.note[i].lasts == s.note[j].lasts)
						again = true;
			repeats += again;
		}
		check(repeats == 50, "the song thrush says each phrase again");
		int same = 0;
		for (int v = 0; v < 50; v++) {
			Birds::Singer& s = verse(BLACKBIRD);
			for (int i = 0; i + 1 < s.notes; i++)
				for (int j = i + 1; j < s.notes; j++)
					if (s.note[i].from == s.note[j].from && s.note[i].to == s.note[j].to && s.note[i].lasts == s.note[j].lasts)
						same++;
		}
		check(same == 0, "the blackbird does not repeat");
	}
	{
		Birds::Singer& s = verse(GREAT_TIT);
		bool seesaw = s.notes >= 6;
		for (int i = 2; i < s.notes; i++)
			seesaw = seesaw && s.note[i].from == s.note[i - 2].from;
		check(seesaw && s.note[0].from != s.note[1].from, "the great tit swings between two notes");
		Birds::Singer& c = verse(CUCKOO);
		bool pairs = c.notes >= 10 && c.notes % 2 == 0;
		for (int i = 0; i + 1 < c.notes; i += 2)
			pairs = pairs && c.note[i].from > c.note[i + 1].from && c.note[i].from == c.note[0].from;
		const float third = 12.f * std::log2(c.note[0].from / c.note[1].from);
		check(pairs && third > 2.5f && third < 5.f, string_f("the cuckoo has two notes, the second lower by about a third (%.1f semitones)", third));
		Birds::Singer& p = verse(WOOD_PIGEON);
		check(p.notes % 5 == 1 && p.notes >= 16, string_f("the wood pigeon coos in fives and ends on one more (%d notes)", p.notes));
		Birds::Singer& w = verse(WREN);
		float lasts = w.verseLasts;
		check(w.notes >= 40 && (float) w.notes / lasts > 8.f, string_f("the wren is a fast burst (%.0f notes a second)", (float) w.notes / lasts));
		Birds::Singer& d = verse(WOODPECKER);
		check(d.notes >= 12 && d.verseLasts < 0.8f && d.note[d.notes - 1].amp < d.note[0].amp, string_f("the woodpecker's drum is a roll of under a second that fades (%.2f s)", d.verseLasts));
		Birds::Singer& o = verse(TAWNY_OWL);
		check(o.notes == 3 && o.note[2].trill > 0.f && o.note[0].lasts > 0.5f, "the tawny owl hoots, waits, and hoots with a quaver");
		Birds::Singer& g = verse(RED_GROUSE);
		check(g.note[g.notes - 1].at - g.note[g.notes - 2].at > 2.f * (g.note[1].at - g.note[0].at), "the red grouse's cackle slows");
		Birds::Singer& y = verse(YELLOWHAMMER);
		check(y.note[y.notes - 1].lasts > 4.f * y.note[0].lasts, "the yellowhammer ends its run on one long note");
		Birds::Singer& cr = verse(CORNCRAKE);
		check(cr.notes % 2 == 0 && cr.verseLasts > 10.f, string_f("the corncrake rasps in twos, on and on (%.0f s)", cr.verseLasts));
	}
}

static void testBirds() {
	Knobs k;
	k.place = WOOD;
	k.birds = 12.f;
	float rise, set;
	sunTimes(130.f, rise, set);
	const Air dawn = air(1.f, 0.f, 9.f, 130.f, rise + 0.3f, 0.3f);
	Run r = place(dawn, k, 60.f, 0.f, 31);
	int kinds = 0, strangers = 0;
	for (int b = 0; b < NUM_BIRDS; b++)
		if (r.birds >> b & 1) {
			kinds++;
			strangers += !(species(b).places & 1u << WOOD);
		}
	check(kinds >= 4 && strangers == 0 && rms(r.layer[L_BIRDS]) > 0.05f, string_f("a May dawn in a wood: several kinds sing, all of them the wood's (%d kinds, %.2f V)", kinds, rms(r.layer[L_BIRDS])));
	check(sound(r.layer[L_BIRDS]) && peak(r.layer[L_BIRDS]) < 8.f, string_f("and they stay inside their level (%.1f V at most)", peak(r.layer[L_BIRDS])));
	k.birds = 1.f;
	Run one = place(dawn, k, 60.f, 0.f, 31);
	check(rms(one.layer[L_BIRDS]) < 0.7f * rms(r.layer[L_BIRDS]) && rms(one.layer[L_BIRDS]) > 0.f, "one singer is less than twelve");
	check(one.songs > 3 && one.songHz > 300.f && one.songHz < 9000.f, string_f("SONG fires on the nearest bird's notes, and PITCH is its pitch (%d notes, %.0f Hz)", one.songs, one.songHz));
	k.tune = 1.f;
	Run up = place(dawn, k, 60.f, 0.f, 31);
	check(up.songs == one.songs && near(up.songHz / one.songHz, 2.f, 0.001f), "TUNE an octave up doubles every bird's pitch");
	k.tune = 0.f;
	k.birds = 12.f;
	Run gale = place(air(16.f, 0.f, 9.f, 130.f, rise + 0.3f, 0.3f), k, 30.f, 0.f, 31), night = place(air(1.f, 0.f, 9.f, 190.f, 1.f, 0.f), k, 30.f, 0.f, 31);
	check(rms(gale.layer[L_BIRDS]) == 0.f, "nothing sings in a gale");
	check((night.birds & ~(1u << TAWNY_OWL | 1u << ROBIN)) == 0u, "in a July night's wood, the owl or the robin or nobody");
	// HUSH
	Outdoors o;
	o.seed(31);
	Run before = play(o, dawn, k, 30.f);
	o.hushBirds();
	Run hushed = play(o, dawn, k, 4.f), back = play(o, dawn, k, 60.f);
	check(rms(before.layer[L_BIRDS]) > 0.05f && rms(hushed.layer[L_BIRDS]) < 1e-4f, string_f("HUSH: every bird falls silent at once (%.4f V)", rms(hushed.layer[L_BIRDS])));
	check(rms(back.layer[L_BIRDS]) > 0.03f, "and they come back");
	std::vector<float> early(back.layer[L_BIRDS].begin(), back.layer[L_BIRDS].begin() + 48000 * 15), late(back.layer[L_BIRDS].end() - 48000 * 15, back.layer[L_BIRDS].end());
	check(rms(late) > rms(early), "one by one, not all together");
	// the cast changes with the place
	uint32_t wood = r.birds;
	k.place = SHORE;
	Run shore = place(air(1.f, 0.f, 9.f, 130.f, 9.f, 0.5f), k, 60.f, 0.f, 31);
	check(shore.birds != 0u && (shore.birds & wood & ~(1u << ROOK)) == 0u, "the shore's birds are not the wood's");
	// a short day
	Air quick = air(1.f, 0.f, 9.f, 130.f, 2.f, 0.f);
	quick.hoursHeard = false;
	k.place = WOOD;
	Run blur = place(quick, k, 60.f, 0.f, 31);
	check(blur.birds != 0u, "with the hours not followed the wood still has its birds");
}

static void testMix() {
	Knobs k;
	k.place = WOOD;
	const Air a = air(9.f, 0.4f, 12.f, 190.f, 9.f, 0.4f);
	{
		Outdoors x, y;
		x.seed(5);
		y.seed(5);
		bool in[NUM_LAYERS];
		for (bool& b : in)
			b = true;
		in[L_WIND] = false;
		Heard hx, hy;
		float worst = 0.f, layer = 0.f;
		for (int i = 0; i < 48000; i++) {
			x.process(a, k, nullptr, hx);
			y.process(a, k, in, hy);
			worst = std::max(worst, std::fabs((hx.left - hy.left) - hx.layerLeft[L_WIND]));
			layer = std::max(layer, std::fabs(hy.layerLeft[L_WIND]));
		}
		check(worst < 1e-3f && layer > 0.1f, string_f("a layer taken out of the mix leaves left and right, and is still at its own jack (%.5f)", worst));
	}
	{
		Outdoors x, y, z;
		x.seed(5);
		y.seed(5);
		z.seed(6);
		Heard hx, hy, hz;
		bool same = true, differs = false;
		for (int i = 0; i < 48000; i++) {
			x.process(a, k, nullptr, hx);
			y.process(a, k, nullptr, hy);
			z.process(a, k, nullptr, hz);
			same = same && hx.left == hy.left && hx.right == hy.right;
			differs = differs || hx.left != hz.left;
		}
		check(same && differs, "chance: another seed is another day, and the same seed the same");
	}
	Knobs narrow = k;
	narrow.width = 0.f;
	Run mono = place(a, narrow, 1.f), wide = place(a, k, 1.f);
	bool one = true, two = false;
	for (size_t i = 0; i < mono.left.size(); i++) {
		one = one && std::fabs(mono.left[i] - mono.right[i]) < 1e-5f;
		two = two || std::fabs(wide.left[i] - wide.right[i]) > 0.01f;
	}
	check(one && two, "WIDTH at nothing is one point, and at full the two sides differ");
	Knobs half = k;
	half.level = 0.35f;
	Run quiet = place(a, half, 1.f);
	check(near(rms(quiet.left) / rms(wide.left), 0.25f, 0.02f), "LEVEL at half is a quarter of the size");
	Knobs noRain = k;
	noRain.layer[L_RAIN] = 0.f;
	check(rms(place(a, noRain, 1.f).layer[L_RAIN]) == 0.f, "a layer's LEVEL at nothing silences it");
	check(wide.env > 0.2f && wide.env <= 10.f, string_f("ENV follows how loud the place is (%.1f V)", wide.env));
	Run r44 = place(a, k, 4.f, 1.f, 5, 44100.f), r96 = place(a, k, 4.f, 1.f, 5, 96000.f);
	check(near(rms(r44.layer[L_RAIN]) / rms(r96.layer[L_RAIN]), 1.f, 0.35f) && near(rms(r44.layer[L_TREES]) / rms(r96.layer[L_TREES]), 1.f, 0.35f), string_f("rain and trees are as loud at 44.1 as at 96 kHz (%.2f, %.2f)", rms(r44.layer[L_RAIN]) / rms(r96.layer[L_RAIN]), rms(r44.layer[L_TREES]) / rms(r96.layer[L_TREES])));
}

static void loudness() {
	struct Case { const char* name; int place; Air a; };
	Air storm = air(7.f, 0.7f, 19.f, 200.f, 16.f, 0.2f);
	storm.thunder = 0.6f;
	Air wet = air(5.f, 0.f, 9.f, 110.f, 9.f, 0.5f);
	wet.wetDays = 22.f;
	const Case cases[] = {
		{"wood, May dawn", WOOD, air(2.f, 0.f, 9.f, 130.f, 5.f, 0.15f)},
		{"wood, breeze, July noon", WOOD, air(6.f, 0.f, 20.f, 190.f, 12.f, 0.8f)},
		{"wood, gale, October", WOOD, air(18.f, 0.f, 10.f, 290.f, 14.f, 0.4f)},
		{"wood, heavy rain, June", WOOD, air(5.f, 0.8f, 14.f, 160.f, 15.f, 0.3f)},
		{"garden, thunderstorm", GARDEN, storm},
		{"shore, fresh wind", SHORE, air(9.f, 0.f, 12.f, 100.f, 11.f, 0.6f)},
		{"moor, wet spell, April", MOOR, wet},
		{"field, hot July noon", FIELD, air(2.5f, 0.f, 23.f, 195.f, 13.f, 0.9f)},
		{"wood, January night", WOOD, air(2.f, 0.f, 3.f, 15.f, 23.f, 0.f)},
		{"machair, June dusk", MACHAIR, air(2.f, 0.f, 13.f, 170.f, 21.2f, 0.1f)},
	};
	for (const Case& c : cases) {
		Knobs k;
		k.place = c.place;
		k.birds = 8.f;
		Run r = place(c.a, k, 40.f, 3.f, 12345);
		std::printf("%-24s mix %4.2f V rms, %4.1f peak |", c.name, rms(r.left), peak(r.left));
		for (int j = 0; j < NUM_LAYERS; j++)
			std::printf(" %.3s %4.2f", layerName(j), rms(r.layer[j]));
		std::printf(" |");
		for (int b = 0; b < NUM_BIRDS; b++)
			if (r.birds >> b & 1)
				std::printf(" %s", species(b).name);
		std::printf("\n");
	}
}

int main(int argc, char** argv) {
	testTables();
	testQuiet();
	testCorners();
	testWind();
	testTrees();
	testRain();
	testThunder();
	testWater();
	testInsects();
	testWhoSings();
	testVerses();
	testBirds();
	testMix();
	if (argc > 1 && !std::strcmp(argv[1], "-v"))
		loudness();
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
