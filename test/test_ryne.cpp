// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Ryne's loop and voices, checked by numbers: that each loop is what it is
// said to be, that read at half the pace it is itself, that each DIVIDE makes
// of a voice what the manual's table says, and that the voices are the
// first voice's own line heard at their own pace.
#include "../src/ryne/Canon.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <set>
#include <string>
#include <vector>

using namespace ryne;

static std::string f(const char* format, ...) {
	char text[512];
	va_list args;
	va_start(args, format);
	std::vsnprintf(text, sizeof text, format, args);
	va_end(args);
	return text;
}
static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}

static const int WANT_LENGTH[LENGTHS] = {7, 15, 31, 63, 127, 255};
static const int WANT_FORMS[LENGTHS] = {2, 2, 6, 6, 18, 16};

// the least number of steps after which a line of p values repeats
template <typename F>
static int periodOf(int p, F line) {
	for (int q = 1; q <= p; q++) {
		if (p % q)
			continue;
		bool same = true;
		for (int i = 0; i < p && same; i++)
			same = line(i) == line(i + q);
		if (same)
			return q;
	}
	return p;
}
// by how many steps line b is line a late (b(i) == a(i - k)), or -1
template <typename A, typename B>
static int lateBy(int p, A a, B b) {
	for (int k = 0; k < p; k++) {
		bool same = true;
		for (int i = 0; i < p && same; i++)
			same = b(i) == a(i - k + p);
		if (same)
			return k;
	}
	return -1;
}

TEST(the_loops) {
	for (int w = 0; w < LENGTHS; w++) {
		const int P = lengthOf(w);
		int bits = 0;
		while ((1 << bits) - 1 < P)
			bits++;
		check(P == WANT_LENGTH[w] && formsOf(w) == WANT_FORMS[w], f("a register of %d bits: a loop of %d, and %d loops of that length", bits, P, formsOf(w)));
		bool once = true, halves = true, full = true;
		std::set<std::vector<int>> lines;
		for (int form = 0; form < formsOf(w); form++) {
			std::set<int> runs;
			int ones = 0;
			std::vector<int> line;
			for (int p = 0; p < P; p++) {
				int run = 0;
				for (int j = 0; j < bits; j++)
					run = 2 * run + bitAt(w, form, p + j);
				runs.insert(run);
				ones += bitAt(w, form, p);
				line.push_back(bitAt(w, form, p));
				halves = halves && bitAt(w, form, 2 * p) == bitAt(w, form, p) && noteAt(w, form, 2 * p) == noteAt(w, form, p);
				for (int D = 1; D <= 8; D++)
					halves = halves && hitAt(w, form, 2 * p, D) == hitAt(w, form, p, D);
			}
			once = once && (int) runs.size() == P && !runs.count(0) && ones == (P + 1) / 2;
			full = full && periodOf(P, [&](int i) { return bitAt(w, form, i); }) == P;
			// two loops are the same loop if one is the other begun elsewhere
			std::vector<int> least = line;
			for (int k = 1; k < P; k++) {
				std::vector<int> turned(line.begin() + k, line.end());
				turned.insert(turned.end(), line.begin(), line.begin() + k);
				least = std::min(least, turned);
			}
			lines.insert(least);
		}
		check(once && full, f("%d: in every form each run of %d steps but the empty one comes once, and there is a hit on %d of the %d", P, bits, (P + 1) / 2, P));
		check(halves, f("%d: in every form, every second step is every step, for the loop, for the note and for the hit at each density", P));
		check((int) lines.size() == formsOf(w), f("%d: its %d forms are %d different loops", P, formsOf(w), (int) lines.size()));
	}
}

TEST(notes_and_density) {
	const int wantNotes[LENGTHS] = {3, 4, 7, 8, 8, 8};
	for (int w = 0; w < LENGTHS; w++) {
		const int P = lengthOf(w);
		std::set<int> used;
		int count[8] = {};
		bool inside = true, range = true;
		int hits[9] = {};
		for (int p = 0; p < P; p++) {
			const int n = noteAt(w, 0, p);
			range = range && n >= 0 && n < LEVELS;
			used.insert(n);
			count[n]++;
			for (int D = 1; D <= 8; D++) {
				hits[D] += hitAt(w, 0, p, D);
				if (D > 1)
					inside = inside && (!hitAt(w, 0, p, D - 1) || hitAt(w, 0, p, D));
			}
			inside = inside && hitAt(w, 0, p, 4) == (bitAt(w, 0, p) == 1);
		}
		check(range && (int) used.size() == wantNotes[w], f("%d: %d different notes in it (%d %d %d %d %d %d %d %d of each)", P, (int) used.size(), count[0], count[1], count[2], count[3], count[4], count[5], count[6], count[7]));
		check(inside && hits[8] == P, f("%d: each thinner density is inside the fuller, half is the loop itself, and full is every step (hits: %d %d %d %d %d %d %d %d)", P, hits[1], hits[2], hits[3], hits[4], hits[5], hits[6], hits[7], hits[8]));
		bool moving = true;
		for (int D = 1; D <= 8; D++)
			moving = moving && hits[D] > 0;
		check(moving, f("%d: no density is silent", P));
	}
	{
		// the big loop uses its notes evenly, and its densities are even eighths
		int count[8] = {}, hits[9] = {};
		for (int p = 0; p < 255; p++) {
			count[noteAt(5, 0, p)]++;
			for (int D = 1; D <= 8; D++)
				hits[D] += hitAt(5, 0, p, D);
		}
		bool even = true;
		for (int n = 0; n < 8; n++)
			even = even && count[n] >= 31 && count[n] <= 32;
		for (int D = 1; D <= 8; D++)
			even = even && std::abs(hits[D] - 255 * D / 8) <= 1;
		check(even, "255: each of the eight notes on 31 or 32 steps, and each eighth of density within a hit of its share");
	}
	check(std::string(scaleName(3)) == "minor pentatonic" && std::fabs(noteVolts(3, 5) - 1.f) < 1e-6f && std::fabs(noteVolts(3, 7) - (1.f + 5.f / 12.f)) < 1e-6f && std::fabs(noteVolts(0, 7) - 1.f) < 1e-6f, "the eight notes go up the scale and on into the next octave");
	check(std::string(scaleName(EVEN_STEPS)) == "eight even steps" && noteVolts(EVEN_STEPS, 0) == 0.f && noteVolts(EVEN_STEPS, 7) == 8.75f, "the last scale is eight even steps of 1.25 V");
}

// What DIVIDE makes of a voice: the manual's table.
TEST(what_divide_makes) {
	// for each length: a letter for each DIVIDE from 1 to 16. s the same line, b backwards, h held, o another loop, and a number a kin of that length
	const char* want[LENGTHS] = {
		"s s b s b b h s s b s b b h s s",
		"s s 5 s 3 5 b s 5 3 b 5 b b h s",
		"s s o s o o o s o o o o o o b s",
		"s s 21 s o 21 9 s 7 o o 21 o 9 21 s",
		"s s o s o o o s o o o o o o o s",
		"s s 85 s 51 85 o s 85 51 o 85 o o 17 s",
	};
	for (int w = 0; w < LENGTHS; w++) {
		const int P = lengthOf(w);
		std::string got;
		bool truly = true;
		for (int form = 0; form < formsOf(w); form++)
			for (int from = 0; from < P; from++) {
				std::string row;
				for (int d = 1; d <= 16; d++) {
					const What is = whatIs(w, form, d, from);
					row += is.kind == SAME ? "s" : is.kind == BACKWARDS ? "b" : is.kind == HELD ? "h" : is.kind == OTHER ? "o" : std::to_string(is.period);
					if (d < 16)
						row += " ";
					// and it is so: the line a voice hears, listening every d steps from that place
					auto lead = [&](int i) { return noteAt(w, form, i + from) * 16 + (hitAt(w, form, i + from, 2) ? 8 : 0) + (hitAt(w, form, i + from, 6) ? 4 : 0) + bitAt(w, form, i + from); };
					auto read = [&](int i) { return lead(d * i); };
					truly = truly && periodOf(P, read) == is.period && is.round == (long) d * is.period;
					if (is.kind == SAME)
						truly = truly && lateBy(P, lead, read) >= 0;
					if (is.kind == BACKWARDS)
						truly = truly && lateBy(P, [&](int i) { return lead(P * 16 - i); }, read) >= 0;
					if (is.kind == OTHER || is.kind == KIN)
						truly = truly && lateBy(P, lead, read) < 0 && lateBy(P, [&](int i) { return lead(P * 16 - i); }, read) < 0;
				}
				if (form == 0 && from == 1)
					got = row;
			}
		check(got == want[w], f("%d: DIVIDE 1 to 16 gives %s", P, got.c_str()));
		check(truly, f("%d: and each is so in every form and from every START: the same line or the line backwards begun elsewhere, or a line of the period said", P));
	}
	check(whatIs(3, 0, 3, 0).round == 63 && whatIs(3, 0, 2, 0).round == 126, "at 63, a voice at 3 comes round with the loop in 63 clocks, and a voice at 2 in 126");
	{
		// from a few places a short kin is one note
		int held63 = 0, held15 = 0, held255 = 0;
		for (int from = 0; from < 63; from++)
			held63 += whatIs(3, 0, 9, from).kind == HELD;
		for (int from = 0; from < 15; from++)
			held15 += whatIs(1, 0, 5, from).kind == HELD;
		for (int from = 0; from < 255; from++)
			for (int d = 1; d <= 16; d++)
				held255 += whatIs(5, 0, d, from).kind == HELD;
		check(whatIs(3, 0, 9, 0).kind == HELD && held63 == 7 && whatIs(1, 0, 5, 0).kind == HELD && held15 == 3 && held255 == 0, f("the loop of 7 in the 63 is one held note from START 0 and from %d places in all; the loop of 3 in the 15 from %d; no kin of the 255 is", held63, held15));
	}
}

struct Rig {
	Canon c;
	Controls k;
	Output o;
	std::vector<int> gateOn; // samples each gate was high in the last clock
	Rig() { c.setRate(48000.f); }
	// a clock, and then so many samples
	void clock(int samples = 480) {
		gateOn.assign(VOICES + 3, 0);
		for (int i = 0; i < samples; i++) {
			c.process(k, i == 0, o);
			for (int v = 0; v < VOICES; v++)
				gateOn[v] += o.gate[v];
			gateOn[VOICES] += o.end;
			gateOn[VOICES + 1] += o.meet;
			gateOn[VOICES + 2] += o.differ;
		}
	}
};

// The voices are the first voice's line, heard at their own pace.
TEST(the_canon) {
	const float starts[3] = {0.f, 0.3f, 0.77f};
	for (int w = 0; w < LENGTHS; w++)
		for (float start : starts) {
			const int P = lengthOf(w);
			Rig r;
			r.k.length = w;
			r.k.start = start;
			r.k.form = formsOf(w) - 1;
			r.k.gateLength = 0;
			r.k.density[0] = r.k.density[1] = r.k.density[2] = r.k.density[3] = 5;
			std::vector<int> lead, half, quarter, leadHit, halfHit;
			bool together = true;
			for (int t = 0; t < 8 * P; t++) {
				r.clock(96);
				const int place = Canon::placeAt(r.k, 0, t);
				lead.push_back(noteAt(w, r.k.form, place) * 2 + hitAt(w, r.k.form, place, 5));
				leadHit.push_back(r.gateOn[0] > 0);
				if (t % 2 == 0) {
					const int p2 = Canon::placeAt(r.k, 1, t);
					half.push_back(noteAt(w, r.k.form, p2) * 2 + hitAt(w, r.k.form, p2, 5));
					halfHit.push_back(r.gateOn[1] > 0);
					// whenever the slow voice moves, it and the first agree
					together = together && (r.gateOn[1] > 0) == (r.gateOn[0] > 0) && (r.gateOn[1] == 0 || r.o.note[1] == r.o.note[0]);
				}
				else
					together = together && r.gateOn[1] == 0;
				if (t % 4 == 0) {
					const int p4 = Canon::placeAt(r.k, 2, t);
					quarter.push_back(noteAt(w, r.k.form, p4) * 2 + hitAt(w, r.k.form, p4, 5));
					together = together && (r.gateOn[2] > 0) == (r.gateOn[0] > 0);
				}
			}
			const int byHalf = lateBy(P, [&](int i) { return lead[(size_t) (i % P)]; }, [&](int i) { return half[(size_t) (i % P)]; });
			const int byQuarter = lateBy(P, [&](int i) { return lead[(size_t) (i % P)]; }, [&](int i) { return quarter[(size_t) (i % P)]; });
			const int gates = lateBy(P, [&](int i) { return leadHit[(size_t) (i % P)]; }, [&](int i) { return halfHit[(size_t) (i % P)]; });
			check(byHalf >= 0 && byQuarter >= 0 && gates >= 0 && together, f("%d from START %.2f: the voices at 2 and 4 play the first voice's line at a half and a quarter of the speed (as it was %d and %d steps before), and hit with it whenever they move", P, start, byHalf, byQuarter));
		}
	{
		// LAG: so many of the voice's own steps
		Rig r;
		r.k.divide[1] = 1;
		r.k.lag[1] = 5;
		r.k.divide[2] = 3;
		r.k.lag[2] = 2;
		bool late = true;
		for (int t = 0; t < 200; t++) {
			late = late && Canon::placeAt(r.k, 1, t) == Canon::placeAt(r.k, 0, t - 5 + 630) && Canon::placeAt(r.k, 2, t) == Canon::placeAt(r.k, 0, 3 * (t / 3) - 6 + 630);
			late = late && Canon::stepStart(r.k, 2, t) == 3 * (t / 3);
		}
		check(late, "LAG 5 on a voice at DIVIDE 1 is the first voice five clocks late; LAG 2 at DIVIDE 3 is two of its steps, six clocks");
	}
	{
		// DIFFER of a lagged pair is the line again
		for (int lag = 1; lag <= 16; lag += 5) {
			Rig r;
			r.k.divide[1] = 1;
			r.k.lag[1] = lag;
			r.k.gateLength = 0;
			std::vector<int> lead, differ;
			for (int t = 0; t < 126; t++) {
				r.clock(96);
				lead.push_back(r.gateOn[0] > 0);
				differ.push_back(r.gateOn[VOICES + 2] > 0);
			}
			const int by = lateBy(63, [&](int i) { return lead[(size_t) (i % 63)]; }, [&](int i) { return differ[(size_t) (i % 63)]; });
			check(by > 0 && by != lag, f("the second voice %d late at DIVIDE 1: DIFFER is the first voice's rhythm %d steps late, a third voice of the round", lag, by));
		}
	}
}

TEST(clock_and_reset) {
	Rig r;
	r.k.gateLength = 0;
	// nothing before the first clock
	for (int i = 0; i < 100; i++)
		r.c.process(r.k, false, r.o);
	check(!r.c.begun() && !r.o.gate[0] && !r.o.end && !r.o.sounded[0], "before a clock comes there is nothing at any output");
	r.clock();
	check(r.c.begun() && r.c.count() == 0 && r.gateOn[VOICES] == 0, "the first clock plays the place RESET went to, and is not the end of a loop");
	int ends = 0, at = -1;
	for (int t = 1; t <= 126; t++) {
		r.clock();
		if (r.gateOn[VOICES] > 0) {
			ends++;
			if (at < 0)
				at = t;
		}
	}
	check(ends == 2 && at == 63 && r.gateOn[VOICES] == 48, "END gives a 1 ms trigger each time the loop comes round, the first on the 63rd clock after the first");
	r.c.reset();
	r.clock();
	check(r.c.count() == 0 && Canon::placeAt(r.k, 0, 0) == 0, "RESET goes back to START");
	r.k.start = 0.5f;
	check(Canon::placeAt(r.k, 0, 0) == 31 && Canon::placeAt(r.k, 1, 0) == 31, "START half way round is step 31 of 63, for every voice");
	r.k.start = 1.5f;
	check(Canon::placeAt(r.k, 0, 0) == 31, "and a START past the end goes round again");
	{
		// BACK retraces
		Rig b;
		b.k.gateLength = 0;
		b.k.divide[3] = 5;
		b.k.lag[2] = 1;
		std::vector<std::vector<int>> forward;
		for (int t = 0; t <= 100; t++) {
			b.clock(96);
			std::vector<int> row;
			for (int v = 0; v < VOICES; v++)
				row.push_back(Canon::placeAt(b.k, v, b.c.count()));
			forward.push_back(row);
		}
		b.k.back = true;
		bool same = true;
		for (int t = 99; t >= -40; t--) {
			b.clock(96);
			same = same && b.c.count() == t;
			if (t >= 0)
				for (int v = 0; v < VOICES; v++)
					same = same && Canon::placeAt(b.k, v, b.c.count()) == forward[(size_t) t][(size_t) v];
		}
		check(same && b.c.count() == -40, "BACK: each clock is a step backwards, every voice reading again what it read at that count going forwards; and it goes back past where it began");
	}
}

TEST(gates) {
	// how long a gate is
	for (int mode = 0; mode < 3; mode++) {
		Rig r;
		r.k.gateLength = mode;
		r.k.density[0] = r.k.density[1] = 8; // every step a hit
		r.k.divide[1] = 4;
		r.clock(1000);
		r.clock(1000);
		r.clock(1000);
		r.clock(1000);
		const int first = r.gateOn[0];
		r.clock(1000); // count 4: the second voice begins a step
		const int four = r.gateOn[1];
		r.clock(1000);
		const int held = r.gateOn[1];
		if (mode == 0)
			check(first == 48 && four == 48 && held == 0, "gates as triggers: 1 ms at the start of each hit");
		if (mode == 1)
			check(first == 500 && four == 1000 && held == 1000, "gates of half the step: half a clock for a voice at DIVIDE 1, two clocks for a voice at 4");
		if (mode == 2)
			check(first == 1000 && four == 1000 && held == 1000, "gates of the whole step: hits in a row run together");
	}
	{
		Rig r;
		r.k.gateLength = 2;
		bool right = true;
		int hits = 0;
		for (int t = 0; t < 126; t++) {
			r.clock(200);
			const bool want = hitAt(3, 0, Canon::placeAt(r.k, 0, t), 4);
			right = right && r.gateOn[0] == (want ? 200 : 0) && (!want || r.o.note[0] == noteAt(3, 0, Canon::placeAt(r.k, 0, t)));
			hits += want;
		}
		check(right && hits == 64, "the first voice's gate is high through each step that is a hit and low through each that is not, and its note is that step's");
	}
	{
		// the note stays through steps that are not hits, and through RESET
		Rig r;
		r.k.density[0] = 2;
		bool kept = true;
		int last = -1;
		for (int t = 0; t < 126; t++) {
			r.clock(96);
			const int place = Canon::placeAt(r.k, 0, t);
			if (hitAt(3, 0, place, 2))
				last = noteAt(3, 0, place);
			kept = kept && (last < 0 ? !r.o.sounded[0] : (r.o.sounded[0] && r.o.note[0] == last));
		}
		r.c.reset();
		r.c.process(r.k, false, r.o);
		check(kept && r.o.note[0] == last && !r.o.gate[0], "a voice's note is that of its last hit: it does not move on a step that is no hit, nor at RESET");
	}
	{
		// MEET
		Rig r;
		r.k.gateLength = 0;
		bool right = true;
		int meets = 0;
		for (int t = 0; t < 63 * 12; t++) {
			r.clock(96);
			bool all = true;
			for (int v = 0; v < VOICES; v++)
				all = all && hitAt(3, 0, Canon::placeAt(r.k, v, t), 4);
			right = right && (r.gateOn[VOICES + 1] > 0) == all;
			meets += all;
		}
		check(right && meets > 0, f("MEET is high on the clocks where all four voices are on a hit: %d of %d as it comes", meets, 63 * 12));
	}
}

TEST(whatever_comes_in) {
	Rig r;
	uint32_t s = 2463534242u;
	auto rnd = [&]() {
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		return (float) (s >> 8) / 16777216.f;
	};
	bool ok = true;
	for (long i = 0; i < 400000; i++) {
		if (i % 97 == 0) {
			r.k.length = (int) (rnd() * 12.f) - 3;
			r.k.form = (int) (rnd() * 40.f) - 10;
			r.k.start = rnd() < 0.05f ? NAN : rnd() * 40.f - 20.f;
			for (int v = 0; v < VOICES; v++) {
				r.k.divide[v] = (int) (rnd() * 40.f) - 10;
				r.k.lag[v] = (int) (rnd() * 40.f) - 10;
				r.k.density[v] = (int) (rnd() * 20.f) - 5;
			}
			r.k.back = rnd() < 0.3f;
			r.k.gateLength = (int) (rnd() * 6.f) - 2;
			if (rnd() < 0.02f)
				r.c.reset();
		}
		r.c.process(r.k, rnd() < 0.3f, r.o);
		for (int v = 0; v < VOICES; v++) {
			ok = ok && r.o.note[v] >= 0 && r.o.note[v] < LEVELS;
			const int place = Canon::placeAt(r.k, v, r.c.count());
			ok = ok && place >= 0 && place < MOST;
		}
	}
	check(ok, "every control out of its range and a clock at any moment: every note is one of the eight and every place is in the loop");
}

TEST(what_it_costs) {
	Rig r;
	const auto start = std::chrono::steady_clock::now();
	int sink = 0;
	for (int i = 0; i < 48000 * 20; i++) {
		r.c.process(r.k, i % 100 == 0, r.o);
		sink += r.o.gate[0] + r.o.note[1];
	}
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (four voices clocked 480 times a second at 48 kHz: %.3f%% of one core; sum %d)\n", 100.0 * seconds / 20.0, sink);
	check(seconds / 20.0 < 0.01, "it costs under 1% of a core");
}

int main() {
	RUN(the_loops);
	RUN(notes_and_density);
	RUN(what_divide_makes);
	RUN(the_canon);
	RUN(clock_and_reset);
	RUN(gates);
	RUN(whatever_comes_in);
	RUN(what_it_costs);
	std::printf("ryne: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
