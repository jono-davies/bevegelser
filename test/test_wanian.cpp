// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for Wanian's engine (src/wanian/): the supply, the lanes' marks, the
// breaker and the triggers. No Rack code. Build and run with
// `make -C test wanian`.
#include "../src/wanian/Wanian.hpp"
#include "check.hpp"
#include <cmath>
#include <string>

using namespace wanian;

static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}

static std::string f(const char* format, double a = 0, double b = 0, double c = 0, double d = 0) {
	char text[400];
	std::snprintf(text, sizeof text, format, a, b, c, d);
	return text;
}

// A module's worth of engine, with a count of what each lane's first channel did.
struct Bench {
	Starver s;
	Controls c;
	Input in;
	Output out;
	float rate = 48000.f;
	long passed[LANES] = {}, dropped[LANES] = {};
	long wrong = 0;  // samples at which OUT and DROPPED were not, between them, the input
	long backs = 0, trippedSamples = 0, trips = 0;
	bool wasPass[LANES] = {}, wasDropped[LANES] = {}, wasTripped = false;

	Bench() {
		s.seed(12345);
		for (int l = 0; l < LANES; l++)
			in.channels[l] = 1;
	}
	void step() {
		s.process(c, in, rate, out);
		for (int l = 0; l < LANES; l++) {
			for (int ch = 0; ch < in.channels[l]; ch++)
				wrong += (out.pass[l][ch] != (in.gate[l][ch] && !out.dropped[l][ch])) || (out.pass[l][ch] && out.dropped[l][ch]) || ((out.pass[l][ch] || out.dropped[l][ch]) != in.gate[l][ch]);
			if (in.channels[l] < 1)
				continue;
			passed[l] += out.pass[l][0] && !wasPass[l];
			dropped[l] += out.dropped[l][0] && !wasDropped[l];
			wasPass[l] = out.pass[l][0];
			wasDropped[l] = out.dropped[l][0];
		}
		backs += out.back;
		trippedSamples += out.tripped;
		trips += out.tripped && !wasTripped;
		wasTripped = out.tripped;
	}
	void run(double seconds) {
		const long n = std::lround(seconds * rate);
		for (long i = 0; i < n; i++)
			step();
	}
	void samples(long n) {
		for (long i = 0; i < n; i++)
			step();
	}
	void mix(float volts) {
		in.left = in.right = volts;
		c.listening = true;
	}
	// a trigger at one lane, or (lane -1) at all four at once
	void trig(int lane = -1, long high = 48, long low = 48) {
		for (int l = 0; l < LANES; l++)
			in.gate[l][0] = lane < 0 || lane == l;
		samples(high);
		for (int l = 0; l < LANES; l++)
			in.gate[l][0] = false;
		samples(low);
	}
	void forget() {
		for (int l = 0; l < LANES; l++)
			passed[l] = dropped[l] = 0;
		wrong = backs = trippedSamples = trips = 0;
	}
	double share(int l) const { return (double) dropped[l] / (double) std::max(1L, passed[l] + dropped[l]); }
};

TEST(marks) {
	bool same = true, spread = true;
	static const float full[LANES] = {0.8f, 0.6f, 0.4f, 0.2f};
	for (int l = 0; l < LANES; l++) {
		same = same && mark(l, 0.f) == 0.5f;
		spread = spread && std::fabs(mark(l, 1.f) - full[l]) < 1e-6f;
	}
	check(same, "with RANK at nothing every lane's mark is the middle");
	check(spread, "with RANK full the marks are 0.8, 0.6, 0.4 and 0.2: the last lane goes first");
	float lo, hi;
	span(1, 1.f, 0.f, lo, hi);
	check(lo == hi && std::fabs(lo - 0.6f) < 1e-6f, "with CHANCE at nothing a lane's ramp is its mark and nothing else");
	span(0, 0.f, 1.f, lo, hi);
	check(lo == 0.f && hi == 1.f, "with CHANCE full and RANK at nothing the ramp is the whole of the supply");
	span(3, 1.f, 1.f, lo, hi);
	check(lo == 0.f && std::fabs(hi - 0.7f) < 1e-6f, "a ramp is kept inside the supply (lane 4, both full: 0 to 0.7)");

	bool none = true, all = true, rising = true, ordered = true, even = true, hard = true;
	for (int r = 0; r <= 10; r++)
		for (int ch = 0; ch <= 10; ch++) {
			const float rank = r / 10.f, chance = ch / 10.f;
			for (int l = 0; l < LANES; l++) {
				none = none && dropShare(l, 0.f, rank, chance) == 0.f;
				all = all && dropShare(l, 1.f, rank, chance) == 1.f;
				float before = 0.f;
				for (int d = 0; d <= 200; d++) {
					const float share = dropShare(l, d / 200.f, rank, chance);
					rising = rising && share >= before && share >= 0.f && share <= 1.f;
					before = share;
					if (l > 0)
						ordered = ordered && share >= dropShare(l - 1, d / 200.f, rank, chance);
					if (ch == 0)
						hard = hard && (share == 0.f || share == 1.f);
					if (r == 0 && ch == 10)
						even = even && std::fabs(share - d / 200.f) < 1e-6f;
				}
			}
		}
	check(none, "nothing is dropped from a full supply, whatever the knobs");
	check(all, "nothing passes an empty one");
	check(rising, "a lower supply never drops less");
	check(ordered, "a later lane never drops less than the one before it");
	check(hard, "with CHANCE at nothing a lane drops all or none");
	check(even, "with CHANCE full and RANK at nothing the share dropped is the droop itself");
	check(dropShare(0, NAN, 0.5f, 0.5f) == 0.f && dropShare(9, 0.5f, 0.f, 0.f) == 1.f && dropShare(-3, 0.49f, 0.f, 0.f) == 0.f, "a droop that is not a number drops nothing, and a lane out of range is the nearest");
}

TEST(times) {
	check(std::fabs(recoverSeconds(0.f) - 0.25f) < 1e-6f && std::fabs(recoverSeconds(0.5f) - 2.f) < 1e-5f && std::fabs(recoverSeconds(1.f) - 16.f) < 1e-4f, "RECOVER is 0.25 s to 16 s, 2 s at the middle");
	check(tripSeconds(0.f) == 0.f && tripSeconds(0.001f) > 0.25f && std::fabs(tripSeconds(0.5f) - 2.f) < 1e-5f && std::fabs(tripSeconds(1.f) - 16.f) < 1e-4f, "TRIP is off at nothing, and otherwise 0.25 s to 16 s");
	check(asked(1.f, 0.f, false) == 0.f && asked(1.f, 0.5f, false) == 1.f && std::fabs(asked(0.25f, 0.5f, false) - 0.25f) < 1e-6f && asked(0.25f, 1.f, false) == 1.f && asked(3.f, 1.f, false) == 1.f,
		"SAG at the middle: a mix at 5 V asks for all of the supply; full, one at 1.25 V does; at nothing, none");
	check(std::fabs(asked(0.f, 0.6f, true) - 0.6f) < 1e-6f && asked(0.5f, 0.6f, true) == 0.f && std::fabs(asked(0.25f, 1.f, true) - 0.5f) < 1e-6f && asked(0.f, 0.f, true) == 0.f,
		"turned round: silence asks for as much as SAG says, and a mix at 2.5 V for nothing");
}

TEST(sag_at_nothing) {
	Bench b;
	b.c.sag = 0.f;
	b.c.chance = 1.f;
	b.c.rank = 1.f;
	b.c.trip = 1.f;
	b.mix(5.f);
	b.run(1.0);
	float lowest = 1.f;
	for (int i = 0; i < 2000; i++) {
		b.trig();
		lowest = std::min(lowest, b.out.supply);
	}
	check(b.dropped[0] + b.dropped[1] + b.dropped[2] + b.dropped[3] == 0 && b.passed[0] == 2000 && b.passed[3] == 2000, "with SAG at nothing every trigger passes, however loud the mix");
	check(lowest == 1.f && b.trips == 0, "and the supply stays full and never trips");
	b.c.quiet = true;
	b.forget();
	b.mix(0.f);
	for (int i = 0; i < 500; i++)
		b.trig();
	check(b.dropped[0] + b.dropped[3] == 0 && b.out.supply == 1.f, "turned round, the same");
}

TEST(the_supply) {
	static const float rates[3] = {44100.f, 48000.f, 96000.f};
	for (float rate : rates) {
		Bench b;
		b.rate = rate;
		b.c.sag = 0.5f;
		b.mix(5.f);
		b.run(0.2);
		const float fifth = b.s.droop();
		check(fifth > 0.59f && fifth < 0.64f, f("at %g Hz a mix that asks for everything has the supply 0.63 down after a fifth of a second (%.3f)", rate, fifth));
		b.c.sag = 0.25f; // asks for a quarter
		b.run(14.0);
		const float settled = b.s.droop();
		check(std::fabs(settled - 0.25f) < 0.002f && std::fabs(b.out.supply - 0.75f) < 0.002f, f("at %g Hz a mix at 5 V with SAG a quarter up holds the supply a quarter down (%.4f; it is given out as %.4f)", rate, settled, b.out.supply));
		b.mix(0.f);
		b.run(1.5); // the loudness has died away
		const float from = b.s.droop();
		b.run(2.0);
		const float to = b.s.droop();
		check(std::fabs(to / from - std::exp(-1.f)) < 0.01f, f("at %g Hz, in silence, it fills with RECOVER's 2 s (%.4f of what was missing is left after 2 s, for 0.3679)", rate, to / from));
	}
	Bench quick;
	quick.c.sag = 0.25f;
	quick.c.recover = 0.f;
	quick.mix(5.f);
	quick.run(3.0);
	quick.mix(0.f);
	quick.run(1.0);
	const float nearly = quick.s.droop();
	quick.run(5.0);
	check(nearly < 0.02f && quick.s.droop() == 0.f && quick.out.supply == 1.f, f("with RECOVER at its least it is all but full a second into silence (%.4f down), and exactly full soon after", nearly));
	Bench slow;
	slow.c.sag = 0.25f;
	slow.c.recover = 1.f;
	slow.mix(5.f);
	slow.run(3.0);
	slow.mix(0.f);
	slow.run(1.5);
	const float from = slow.s.droop();
	slow.run(16.0);
	check(std::fabs(slow.s.droop() / from - std::exp(-1.f)) < 0.01f, f("and at its most it takes 16 s (%.4f left)", slow.s.droop() / from));
	// one side is enough, and the louder side is the one heard
	Bench side;
	side.c.sag = 0.5f;
	side.c.listening = true;
	side.in.left = 0.f;
	side.in.right = -2.5f;
	side.run(3.0);
	check(std::fabs(side.s.droop() - 0.5f) < 0.002f, f("the louder side is what is heard, whichever way it swings (%.4f from -2.5 V on the right alone)", side.s.droop()));
	// a sine is heard at about its peak
	Bench sine;
	sine.c.sag = 0.5f;
	sine.c.listening = true;
	for (long i = 0; i < 3 * 48000; i++) {
		sine.in.left = sine.in.right = 2.5f * (float) std::sin(2.0 * M_PI * 220.0 * i / 48000.0);
		sine.step();
	}
	check(sine.s.droop() > 0.44f && sine.s.droop() < 0.5f, f("a 220 Hz sine of 2.5 V is heard at nearly its peak (%.3f)", sine.s.droop()));
}

TEST(the_share_dropped) {
	Bench b;
	b.c.sag = 0.5f;
	b.c.chance = 1.f;
	b.c.rank = 0.f;
	b.mix(2.5f);
	b.run(4.0);
	check(std::fabs(b.s.droop() - 0.5f) < 0.001f, "a mix at 2.5 V with SAG at the middle holds the supply half down");
	b.forget();
	for (int i = 0; i < 4000; i++)
		b.trig();
	bool half = true;
	for (int l = 0; l < LANES; l++)
		half = half && std::fabs(b.share(l) - 0.5) < 0.04;
	check(half, f("there, with CHANCE full and RANK at nothing, about half of every lane's triggers go (%.3f %.3f %.3f %.3f)", b.share(0), b.share(1), b.share(2), b.share(3)));
	check(std::fabs(b.s.droop() - 0.5f) < 0.001f, "and with a mix to listen to, the triggers themselves draw nothing");
	b.c.rank = 1.f;
	b.forget();
	for (int i = 0; i < 4000; i++)
		b.trig();
	static const double want[LANES] = {0.2 / 0.7, 0.4 / 0.9, 0.5 / 0.9, 0.5 / 0.7};
	bool ranked = true;
	for (int l = 0; l < LANES; l++)
		ranked = ranked && std::fabs(b.share(l) - want[l]) < 0.04;
	check(ranked, f("with RANK full the first lane loses fewest and the last most (%.3f %.3f %.3f %.3f, for 0.286 0.444 0.556 0.714)", b.share(0), b.share(1), b.share(2), b.share(3)));
	check(b.wrong == 0, "and OUT and DROPPED are, between them, the input at every sample");
}

TEST(no_dice) {
	Bench b;
	b.c.sag = 0.5f;
	b.c.chance = 0.f;
	b.c.rank = 1.f;
	b.mix(2.5f);
	b.run(4.0);
	b.forget();
	const uint32_t before = b.s.rng.s;
	for (int i = 0; i < 1000; i++)
		b.trig();
	check(b.dropped[0] == 0 && b.dropped[1] == 0 && b.passed[2] == 0 && b.passed[3] == 0 && b.passed[0] == 1000 && b.dropped[3] == 1000,
		"with CHANCE at nothing and the supply half down, lanes 1 and 2 pass everything and lanes 3 and 4 nothing");
	check(b.s.rng.s == before, "and no dice are thrown");
	b.mix(1.f); // asks for a fifth: just at lane 4's mark
	b.run(6.0);
	b.forget();
	for (int i = 0; i < 200; i++)
		b.trig();
	check(b.passed[2] == 200 && b.passed[1] == 200, f("as the mix quietens the lanes come back, the last last (the supply %.3f down: lane 3 is back)", b.s.droop()));
}

TEST(whole_gates) {
	Bench b;
	b.c.sag = 0.6f;
	b.c.chance = 1.f;
	b.c.rank = 0.5f;
	b.c.recover = 0.f;
	b.c.listening = true;
	long gates = 0;
	// long gates over a mix that comes and goes, so the supply moves under them
	for (long i = 0; i < 60L * 48000; i++) {
		b.in.left = b.in.right = (i / 14400) % 2 ? 5.f : 0.f;
		for (int l = 0; l < LANES; l++) {
			const long period = 9000 + 1700 * l, at = i % period;
			const bool high = at < period * 2 / 3;
			gates += high && !b.in.gate[l][0];
			b.in.gate[l][0] = high;
		}
		b.step();
	}
	long edges = 0, some = 0;
	for (int l = 0; l < LANES; l++) {
		edges += b.passed[l] + b.dropped[l];
		some += b.passed[l] > 10 && b.dropped[l] > 10;
	}
	check(b.wrong == 0, "with long gates over a mix that comes and goes, OUT and DROPPED are the input at every sample");
	check(edges == gates && some == LANES, f("and no gate is cut or changed part way: %g gates in, %g out, each whole at one output or the other", (double) gates, (double) edges));
}

TEST(keep) {
	Bench b;
	b.c.sag = 0.5f;
	b.c.chance = 0.f;
	b.c.rank = 0.f;
	b.mix(4.f);
	b.run(4.0);
	b.forget();
	for (int i = 0; i < 100; i++)
		b.trig();
	const bool allGo = b.passed[0] + b.passed[1] + b.passed[2] + b.passed[3] == 0;
	b.in.keep = true;
	b.forget();
	for (int i = 0; i < 100; i++)
		b.trig();
	check(allGo && b.dropped[0] + b.dropped[1] + b.dropped[2] + b.dropped[3] == 0 && b.passed[3] == 100, "with the supply too low for any of them, KEEP lets every trigger through");
	// a gate that began before KEEP stays as it was decided
	b.in.keep = false;
	b.in.gate[0][0] = true;
	b.samples(10);
	b.in.keep = true;
	b.samples(10);
	check(b.out.dropped[0][0] && !b.out.pass[0][0], "a gate already dropped is not picked up when KEEP comes");
	b.in.gate[0][0] = false;
	b.samples(10);
}

TEST(refill) {
	Bench b;
	b.c.sag = 0.5f;
	b.mix(2.5f);
	b.run(4.0);
	b.in.refill = true;
	b.step();
	b.in.refill = false;
	check(b.s.droop() < 0.01f && b.backs == 0, f("REFILL fills the supply at once (%.4f down the sample after), with no BACK", b.s.droop()));
	b.samples(480);
	check(b.out.supply > 0.9f, "and it is given out as full within ten milliseconds");
	b.run(3.0);
	check(std::fabs(b.s.droop() - 0.5f) < 0.002f, "the same mix then draws it down again");
}

TEST(trip) {
	Bench b;
	b.c.sag = 0.5f;
	b.c.chance = 0.f;
	b.c.rank = 1.f;
	b.c.trip = 0.5f; // 2 s
	b.mix(5.f);
	long before = 0;
	while (!b.out.tripped && before < 96000) {
		b.step();
		before++;
	}
	check(b.out.tripped && before > 0.55 * 48000 && before < 0.7 * 48000, f("a mix that asks for everything trips the breaker in about 0.6 s (%.3f s)", before / 48000.0));
	check(b.s.tripLeft() > 0.99f, "and the time left starts whole");
	b.forget();
	b.wasTripped = true;
	long out = 0, dropped = 0;
	bool leftFalls = true;
	float leftWas = 1.f;
	while (b.out.tripped && out < 200000) {
		if (out % 4800 == 0) {
			for (int l = 0; l < LANES; l++)
				b.in.gate[l][0] = true;
		}
		if (out % 4800 == 100) {
			for (int l = 0; l < LANES; l++)
				b.in.gate[l][0] = false;
		}
		b.step();
		leftFalls = leftFalls && b.s.tripLeft() <= leftWas;
		leftWas = b.s.tripLeft();
		out++;
	}
	dropped = b.dropped[0] + b.dropped[1] + b.dropped[2] + b.dropped[3];
	check(std::labs(out - 96000) <= 2, f("it stays out for TRIP's 2 s (%.4f s)", out / 48000.0));
	check(b.passed[0] + b.passed[1] + b.passed[2] + b.passed[3] == 0 && dropped >= 76 && b.wrong == 0, "while it is out every trigger is dropped, the first lane's too, and comes out of DROPPED");
	check(leftFalls && leftWas == 0.f, "the time left runs down to nothing");
	check(b.backs == 1 && b.out.back && b.s.droop() < 0.01f, "it comes back full, with BACK for the one sample");
	b.step();
	check(!b.out.back, "and BACK is one sample long");
	for (int l = 0; l < LANES; l++)
		b.in.gate[l][0] = false;
	b.forget();
	b.run(10.0);
	check(b.trips >= 3 && b.trips <= 4 && b.backs >= 3, f("under the same mix it trips again and again (%g times in 10 s)", (double) b.trips));

	// the supply as it is given out
	Bench v;
	v.c.sag = 0.5f;
	v.c.trip = 1.f;
	v.mix(5.f);
	v.run(1.0);
	check(v.out.tripped && v.out.supply < 0.001f && v.s.droop() == 1.f, "while tripped the supply is given out as empty");

	// REFILL brings it back
	v.forget();
	v.in.refill = true;
	v.step();
	v.in.refill = false;
	check(!v.out.tripped && v.backs == 1 && v.s.droop() < 0.01f, "REFILL ends a trip at once, with BACK");
	// and so does turning TRIP to nothing
	v.run(1.0);
	const bool again = v.out.tripped;
	v.forget();
	v.c.trip = 0.f;
	v.step();
	check(again && !v.out.tripped && v.backs == 1, "turning TRIP to nothing ends a trip too");
	v.forget();
	v.run(5.0);
	check(v.trips == 0 && v.s.droop() > 0.99f, "and with TRIP at nothing the supply can lie empty without tripping");
	// a shorter TRIP shortens a trip under way
	Bench s;
	s.c.sag = 0.5f;
	s.c.trip = 1.f;
	s.mix(5.f);
	s.run(1.0);
	s.c.trip = 0.001f;
	s.forget();
	s.run(0.3);
	check(s.backs == 1, "turning TRIP down shortens a trip that is under way");
	// KEEP beats a trip
	Bench k;
	k.c.sag = 0.5f;
	k.c.trip = 1.f;
	k.mix(5.f);
	k.run(1.0);
	k.in.keep = true;
	k.forget();
	for (int i = 0; i < 50; i++)
		k.trig();
	check(k.out.tripped && k.passed[0] == 50 && k.passed[3] == 50 && k.dropped[0] + k.dropped[3] == 0, "KEEP lets everything through a trip");
}

TEST(quiet) {
	Bench b;
	b.c.quiet = true;
	b.c.sag = 0.6f;
	b.c.recover = 0.f;
	b.mix(0.f);
	b.run(3.0);
	check(std::fabs(b.s.droop() - 0.6f) < 0.002f, f("turned round, silence draws the supply as far as SAG says (%.4f for 0.6)", b.s.droop()));
	b.mix(2.5f);
	b.run(5.0);
	check(b.s.droop() == 0.f, "and a mix at 2.5 V leaves it full");
	b.mix(1.25f);
	b.run(3.0);
	check(std::fabs(b.s.droop() - 0.3f) < 0.002f, f("half as loud, half as far (%.4f)", b.s.droop()));
	b.c.chance = 0.f;
	b.c.rank = 1.f;
	b.forget();
	for (int i = 0; i < 100; i++)
		b.trig();
	check(b.dropped[3] == 100 && b.passed[2] == 100 && b.passed[0] == 100, "so in the quiet the last lane goes and the others stay");
	Bench alone;
	alone.c.quiet = true;
	alone.c.sag = 0.5f;
	alone.c.chance = 1.f;
	alone.c.rank = 0.f;
	alone.run(3.0);
	for (int i = 0; i < 4000; i++)
		alone.trig(0);
	check(std::fabs(alone.s.droop() - 0.5f) < 0.002f && std::fabs(alone.share(0) - 0.5) < 0.04, f("turned round with no mix at all, a steady share goes (%.3f with SAG at the middle)", alone.share(0)));
}

TEST(no_mix) {
	Bench b;
	b.c.sag = 1.f;
	b.c.chance = 1.f;
	b.c.rank = 0.f;
	b.trig(0, 48, 0);
	check(b.passed[0] == 1 && std::fabs(b.s.droop() - 0.3f) < 0.001f, f("with no mix, a trigger that passes takes 0.3 of what is left at SAG full (%.4f)", b.s.droop()));
	b.in.gate[0][0] = true;
	b.samples(2);
	b.in.gate[0][0] = false;
	Bench busy, sparse;
	for (Bench* x : {&busy, &sparse}) {
		x->c.sag = 1.f;
		x->c.chance = 1.f;
		x->c.rank = 0.f;
	}
	for (int i = 0; i < 1600; i++)
		busy.trig(0, 48, 2952); // sixteen a second
	for (int i = 0; i < 200; i++)
		sparse.trig(0, 48, 47952); // one a second
	check(busy.share(0) > sparse.share(0) + 0.2 && busy.share(0) < 0.95, f("a busy lane starves itself and a sparse one much less (%.3f of sixteen a second go, %.3f of one a second)", busy.share(0), sparse.share(0)));
	Bench rare;
	rare.c.sag = 1.f;
	rare.c.chance = 1.f;
	rare.c.rank = 0.f;
	rare.c.recover = 0.f;
	for (int i = 0; i < 50; i++)
		rare.trig(0, 48, 4 * 48000);
	check(rare.dropped[0] == 0, "one every four seconds, with RECOVER at its least, is never dropped");
	Bench off;
	off.c.sag = 0.f;
	off.c.chance = 1.f;
	for (int i = 0; i < 2000; i++)
		off.trig(-1, 24, 24);
	check(off.dropped[0] + off.dropped[1] + off.dropped[2] + off.dropped[3] == 0 && off.s.droop() == 0.f, "and with SAG at nothing nothing is taken");
	// dropped triggers take nothing
	Bench d;
	d.c.sag = 1.f;
	d.c.chance = 0.f;
	d.c.rank = 0.f;
	d.c.recover = 1.f;
	for (int i = 0; i < 400; i++)
		d.trig(0, 24, 24);
	check(d.passed[0] > 0 && d.dropped[0] > 0 && d.s.droop() < 0.72f, f("a dropped trigger takes nothing, so the supply never goes far past the mark (%.3f, with %g passed of 400)", d.s.droop(), (double) d.passed[0]));
	// and it can trip
	Bench t;
	t.c.sag = 1.f;
	t.c.chance = 0.f;
	t.c.rank = 1.f;
	t.c.trip = 0.5f;
	t.in.keep = true;
	for (int i = 0; i < 40; i++)
		t.trig(-1, 24, 24);
	check(t.trips == 1 && t.out.tripped, "triggers kept coming by KEEP can trip the breaker themselves");
}

TEST(channels) {
	Bench b;
	b.c.sag = 0.5f;
	b.c.chance = 1.f;
	b.c.rank = 0.f;
	b.mix(2.5f);
	b.in.channels[0] = 5;
	b.run(4.0);
	long passed[5] = {}, unlike = 0;
	for (int i = 0; i < 2000; i++) {
		for (int ch = 0; ch < 5; ch++)
			b.in.gate[0][ch] = true;
		b.step();
		bool first = b.out.pass[0][0], differs = false;
		for (int ch = 0; ch < 5; ch++) {
			passed[ch] += b.out.pass[0][ch];
			differs = differs || b.out.pass[0][ch] != first;
		}
		unlike += differs;
		b.samples(20);
		for (int ch = 0; ch < 5; ch++)
			b.in.gate[0][ch] = false;
		b.samples(20);
	}
	bool each = true;
	for (int ch = 0; ch < 5; ch++)
		each = each && passed[ch] > 900 && passed[ch] < 1100;
	check(each && unlike > 1500 && b.wrong == 0, f("the channels of a lane are decided apart: about half of each passes, and in %g of 2000 chords they differ", (double) unlike));
	// a channel that goes away and comes back is new
	b.c.chance = 0.f; // all dropped at a half... the mark is a half: dropped
	b.in.gate[0][4] = true;
	b.samples(4);
	b.in.channels[0] = 2;
	b.samples(4);
	b.in.channels[0] = 5;
	b.in.keep = true;
	b.samples(4);
	check(b.out.pass[0][4] && !b.out.dropped[0][4], "a channel taken away and given back is decided afresh");
	b.in.channels[0] = 99;
	b.in.channels[1] = -4;
	b.samples(4);
	check(b.s.had[0] == MAX_CHANNELS && b.s.had[1] == 0, "more channels than there are, or fewer than none, do no harm");
}

TEST(seeds) {
	std::string heard[3];
	for (int k = 0; k < 3; k++) {
		Bench b;
		b.s.seed(k == 2 ? 8 : 7);
		b.c.sag = 0.5f;
		b.c.chance = 1.f;
		b.mix(2.5f);
		b.run(4.0);
		for (int i = 0; i < 200; i++) {
			const long had = b.passed[0];
			b.trig(0);
			heard[k] += b.passed[0] > had ? 'x' : '.';
		}
	}
	check(heard[0] == heard[1], "the same seed and the same mix drop the same triggers");
	check(heard[0] != heard[2], "another seed drops others");
	Starver a, c;
	check(a.rng.s == c.rng.s && a.rng.s != 0, "an engine nobody has seeded still has dice");
	Rng zero;
	zero.seed(0);
	check(zero.s != 0 && zero.unipolar() < 1.f, "and a seed of nothing is given one");
}

TEST(reset) {
	Bench b;
	b.c.sag = 0.5f;
	b.c.trip = 1.f;
	b.mix(5.f);
	b.in.gate[2][0] = true;
	b.run(1.0);
	const bool was = b.out.tripped;
	b.s.reset();
	check(was && !b.s.tripped && b.s.droop() == 0.f && b.s.loud == 0.0 && !b.s.was[2][0], "a reset leaves it full, not tripped, having heard nothing");
}

TEST(nothing_goes_wrong) {
	Bench b;
	Rng r;
	r.seed(99);
	static const float odd[8] = {0.f, 1.f, -1.f, 2.f, NAN, INFINITY, -INFINITY, 0.5f};
	static const float rates[6] = {48000.f, 44100.f, 192000.f, 0.f, NAN, -5.f};
	bool sound = true;
	for (int round = 0; round < 3000; round++) {
		b.c.sag = r.next() % 4 ? r.unipolar() : odd[r.next() % 8];
		b.c.recover = r.next() % 4 ? r.unipolar() : odd[r.next() % 8];
		b.c.chance = r.next() % 4 ? r.unipolar() : odd[r.next() % 8];
		b.c.rank = r.next() % 4 ? r.unipolar() : odd[r.next() % 8];
		b.c.trip = r.next() % 4 ? r.unipolar() : odd[r.next() % 8];
		b.c.quiet = r.next() % 2;
		b.c.listening = r.next() % 2;
		b.rate = rates[r.next() % 6];
		b.in.keep = r.next() % 5 == 0;
		for (int l = 0; l < LANES; l++)
			b.in.channels[l] = (int) (r.next() % 20) - 2;
		for (int i = 0; i < 120; i++) {
			b.in.left = r.next() % 6 ? 20.f * (r.unipolar() - 0.5f) : 1e30f * odd[r.next() % 8];
			b.in.right = r.next() % 6 ? 20.f * (r.unipolar() - 0.5f) : odd[r.next() % 8];
			b.in.refill = r.next() % 200 == 0;
			for (int l = 0; l < LANES; l++)
				for (int ch = 0; ch < MAX_CHANNELS; ch++)
					if (r.next() % 16 == 0)
						b.in.gate[l][ch] = !b.in.gate[l][ch];
			b.s.process(b.c, b.in, b.rate, b.out);
			sound = sound && std::isfinite(b.out.supply) && b.out.supply >= 0.f && b.out.supply <= 1.f && std::isfinite(b.s.drawn) && b.s.drawn >= 0.f && b.s.drawn <= 1.f && std::isfinite(b.s.loud);
			for (int l = 0; l < LANES; l++)
				for (int ch = 0; ch < b.s.had[l]; ch++)
					sound = sound && !(b.out.pass[l][ch] && b.out.dropped[l][ch]) && ((b.out.pass[l][ch] || b.out.dropped[l][ch]) == b.in.gate[l][ch]);
		}
	}
	check(sound, "knobs, a mix and a sample rate that are not numbers, with every lane's gates going at random: the supply stays between full and empty, and OUT and DROPPED stay the input");
}

int main() {
	RUN(marks);
	RUN(times);
	RUN(sag_at_nothing);
	RUN(the_supply);
	RUN(the_share_dropped);
	RUN(no_dice);
	RUN(whole_gates);
	RUN(keep);
	RUN(refill);
	RUN(trip);
	RUN(quiet);
	RUN(no_mix);
	RUN(channels);
	RUN(seeds);
	RUN(reset);
	RUN(nothing_goes_wrong);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
