// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Síð's round, checked by counting: that whatever the plan, every move that is
// allowed is made once and once only and the round ends where it began; how
// long a round is; what REACH, FIRST, WAY, PHRASE, HOME and REPEATS do to it;
// every run of three; the scales; and what it costs to make one.
#include "../src/sith/Round.hpp"
#include "check.hpp"
#include <chrono>
#include <cstdarg>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>

using namespace sith;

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

static Round g_round;

// What a plan comes to once its figures are held within bounds, as make() holds them.
static Plan held(Plan p) {
	auto clampi = [](int a, int lo, int hi) { return a < lo ? lo : (a > hi ? hi : a); };
	p.count = clampi(p.count, 2, MOST_NOTES);
	p.home = clampi(p.home, 0, p.count - 1);
	p.depth = p.depth == 3 ? 3 : 2;
	p.reach = p.depth == 3 ? p.count - 1 : clampi(p.reach, 1, p.count - 1);
	return p;
}
static bool allowed(const Plan& p, int a, int b) { return a == b ? p.repeats : std::abs(a - b) <= p.reach; }
// How many notes a whole round of this plan has.
static int wanted(const Plan& asked) {
	const Plan p = held(asked);
	int n = 0;
	for (int a = 0; a < p.count; a++)
		for (int b = 0; b < p.count; b++) {
			if (!allowed(p, a, b))
				continue;
			if (p.depth == 2)
				n++;
			else
				for (int c = 0; c < p.count; c++)
					n += allowed(p, b, c);
		}
	return n;
}
// Is every allowed move (or run of three) there once and once only, going round, from home?
static bool whole(const Plan& asked, const Round& r) {
	const Plan p = held(asked);
	const int k = p.count;
	if (r.length != wanted(asked) || r.length < 1 || r.note[0] != p.home)
		return false;
	std::map<int, int> seen;
	for (int i = 0; i < r.length; i++) {
		const int a = r.note[i], b = r.note[(i + 1) % r.length], c = r.note[(i + 2) % r.length];
		if (a >= k || !allowed(p, a, b))
			return false;
		seen[p.depth == 2 ? a * k + b : (a * k + b) * k + c]++;
	}
	if ((int) seen.size() != r.length)
		return false;
	for (auto& s : seen)
		if (s.second != 1)
			return false;
	return true;
}
static Plan plan(int count, int reach, int phrase = 6) {
	Plan p;
	p.count = count;
	p.reach = reach;
	p.phrase = phrase;
	return p;
}
// The lengths of the phrases: the notes from each home up to the next.
static std::vector<int> phrases(const Plan& p, const Round& r) {
	std::vector<int> out;
	for (int i = 0; i < r.length; i++) {
		if (r.note[i] == held(p).home && !(i > 0 && r.note[i - 1] == r.note[i]))
			out.push_back(0);
		if (!out.empty())
			out.back()++;
	}
	return out;
}
static std::string spelled(const Round& r) {
	static const char* const names = "CDEFGABcdefg";
	std::string s;
	for (int i = 0; i < r.length; i++)
		s += names[r.note[i]];
	return s;
}

TEST(every_move_once) {
	int plans = 0, bad = 0;
	for (int count = 2; count <= MOST_NOTES; count++)
		for (int home = 0; home < count; home++)
			for (int reach = 1; reach < count; reach++)
				for (int first = 1; first < count; first += (count > 6 ? 2 : 1))
					for (int phrase : {0, 2, 5, 9, 16})
						for (int flags = 0; flags < 4; flags++) {
							Plan p = plan(count, reach, phrase);
							p.home = home;
							p.first = first;
							p.downFirst = flags & 1;
							p.repeats = flags & 2;
							make(p, g_round);
							plans++;
							if (!whole(p, g_round) && bad++ < 5)
								std::printf("  not whole: count %d home %d reach %d first %d phrase %d flags %d, %d notes\n", count, home, reach, first, phrase, flags, g_round.length);
						}
	check(bad == 0, f("every move that is allowed is made once and once only, from home and round to it, in each of %d plans (%d were not)", plans, bad));
	std::printf("  (%d plans)\n", plans);
}

TEST(how_long_a_round_is) {
	static const int seven[6] = {12, 22, 30, 36, 40, 42};
	for (int reach = 1; reach <= 6; reach++) {
		make(plan(7, reach), g_round);
		CHECK_EQ(g_round.length, seven[reach - 1]);
	}
	make(plan(5, 4), g_round);
	CHECK_EQ(g_round.length, 20);
	make(plan(12, 11), g_round);
	CHECK_EQ(g_round.length, 132);
	make(plan(2, 1), g_round);
	CHECK_EQ(g_round.length, 2);
	Plan p = plan(5, 4);
	p.repeats = true;
	make(p, g_round);
	CHECK_EQ(g_round.length, 25);
	p = plan(7, 6);
	p.repeats = true;
	make(p, g_round);
	CHECK_EQ(g_round.length, 49);
}

TEST(reach) {
	make(plan(7, 1), g_round);
	check(spelled(g_round) == "CDEFGABAGFED", "REACH at 1 is the scale up and down (" + spelled(g_round) + ")");
	// the widest move in a round is the reach, and a wider reach has a smaller share of steps
	double was = 2.;
	for (int reach = 1; reach <= 6; reach++) {
		const Plan p = plan(7, reach);
		make(p, g_round);
		int widest = 0, steps = 0;
		for (int i = 0; i < g_round.length; i++) {
			const int size = std::abs(g_round.note[i] - g_round.note[(i + 1) % g_round.length]);
			widest = std::max(widest, size);
			steps += size == 1;
		}
		const double share = (double) steps / g_round.length;
		check(widest == reach && share < was, f("REACH %d: the widest move is %d notes and steps are %.0f%% of it", reach, widest, 100. * share));
		was = share;
	}
	// past the number of notes it is every move
	Plan over = plan(5, 11);
	make(over, g_round);
	check(g_round.length == 20 && whole(over, g_round), "REACH past the number of notes is every move");
}

TEST(first) {
	for (int first = 1; first <= 6; first++) {
		Plan p = plan(7, 6);
		p.first = first;
		make(p, g_round);
		check(g_round.note[1] == first && whole(p, g_round), f("FIRST %d: the round opens with a move of %d notes (to %d)", first, first, g_round.note[1]));
	}
	// a FIRST wider than REACH opens with the widest there is
	Plan p = plan(7, 2);
	p.first = 5;
	make(p, g_round);
	check(g_round.note[1] == 2 && whole(p, g_round), "FIRST past REACH opens with the widest move REACH allows");
	// and the size spent first is the commonest in the opening of the round
	p = plan(7, 6);
	p.first = 4;
	p.phrase = 0;
	make(p, g_round);
	int fourths = 0, steps = 0;
	for (int i = 0; i < 10; i++) {
		const int size = std::abs(g_round.note[i] - g_round.note[i + 1]);
		fourths += size == 4 || size == 3 || size == 5;
		steps += size == 1;
	}
	check(fourths > steps, f("with FIRST at 4 the round's opening is of moves about that size (%d of them to %d steps)", fourths, steps));
}

TEST(way) {
	Plan p = plan(7, 6);
	p.home = 3;
	make(p, g_round);
	check(g_round.note[1] == 4, "WAY up: from a home in the middle the first move is up");
	p.downFirst = true;
	make(p, g_round);
	check(g_round.note[1] == 2 && whole(p, g_round), "WAY down: it is down");
}

TEST(home) {
	for (int home = 0; home < 7; home++) {
		Plan p = plan(7, 2);
		p.home = home;
		make(p, g_round);
		int into = 0;
		for (int i = 0; i < g_round.length; i++)
			into += g_round.note[i] == home;
		const int ways = (home >= 2 ? 2 : home) + (home <= 4 ? 2 : 6 - home);
		check(g_round.note[0] == home && into == ways && whole(p, g_round), f("HOME %d: the round starts there and comes home %d times, once by each way in", home + 1, into));
	}
}

TEST(phrase) {
	// Every move between seven notes: six ways home, so six phrases whatever PHRASE says. What PHRASE
	// changes is how even they are.
	std::vector<int> never, six;
	Plan p = plan(7, 6, 0);
	make(p, g_round);
	never = phrases(p, g_round);
	p.phrase = 6;
	make(p, g_round);
	six = phrases(p, g_round);
	auto most = [](const std::vector<int>& v) { int m = 0; for (int x : v) m = std::max(m, x); return m; };
	auto least = [](const std::vector<int>& v) { int m = 999; for (int x : v) m = std::min(m, x); return m; };
	std::printf("  (PHRASE 0: longest %d, shortest %d; PHRASE 6: longest %d, shortest %d, first %d)\n", most(never), least(never), most(six), least(six), six[0]);
	check(never.size() == 6 && six.size() == 6, "six ways home, so six phrases");
	check(most(never) >= 15 && least(never) == 2, f("PHRASE at nothing: one long phrase and stubs of two notes (longest %d, shortest %d)", most(never), least(never)));
	check(most(six) <= 12 && least(six) >= 4 && six[0] == 6, f("PHRASE at 6: the first phrase is six notes and none is a stub (longest %d, shortest %d)", most(six), least(six)));
	// the first phrase is as long as PHRASE says, where the note it has reached has a way home to spend
	for (int n = 3; n <= 7; n++) {
		p.phrase = n;
		make(p, g_round);
		const int first = phrases(p, g_round)[0];
		check(first >= n && first <= n + 1, f("PHRASE %d: the first phrase is %d notes", n, first));
	}
	// a PHRASE longer than the round is as good as never turning
	p.phrase = 16;
	p.reach = 2;
	make(p, g_round);
	check(whole(p, g_round), "a PHRASE longer than there are notes to spend still gives a whole round");
}

TEST(repeats) {
	Plan p = plan(7, 2);
	p.repeats = true;
	make(p, g_round);
	int same = 0;
	for (int i = 0; i < g_round.length; i++)
		same += g_round.note[i] == g_round.note[(i + 1) % g_round.length];
	check(g_round.length == 29 && same == 7 && whole(p, g_round), f("REPEATS: each of seven notes is played twice running once, 29 notes in all (%d, %d)", same, g_round.length));
	p.repeats = false;
	make(p, g_round);
	same = 0;
	for (int i = 0; i < g_round.length; i++)
		same += g_round.note[i] == g_round.note[(i + 1) % g_round.length];
	check(same == 0, "without it no note is played twice running");
}

TEST(threes) {
	int plans = 0, bad = 0;
	for (int count = 2; count <= MOST_NOTES; count++)
		for (int home = 0; home < count; home += (count > 5 ? count - 1 : 1))
			for (int first = 1; first < count; first += 3)
				for (int flags = 0; flags < 4; flags++) {
					Plan p = plan(count, 1);
					p.depth = 3;
					p.home = home;
					p.first = first;
					p.downFirst = flags & 1;
					p.repeats = flags & 2;
					make(p, g_round);
					plans++;
					const int want = p.repeats ? count * count * count : count * (count - 1) * (count - 1);
					if ((!whole(p, g_round) || g_round.length != want) && bad++ < 5)
						std::printf("  not whole: count %d home %d first %d flags %d, %d notes\n", count, home, first, flags, g_round.length);
				}
	check(bad == 0, f("every run of three notes once and once only, in each of %d plans (%d were not)", plans, bad));
	std::printf("  (%d plans of threes)\n", plans);
	Plan p = plan(7, 1);
	p.depth = 3;
	make(p, g_round);
	CHECK_EQ(g_round.length, 252);
	p.repeats = true;
	make(p, g_round);
	CHECK_EQ(g_round.length, 343);
	p = plan(MOST_NOTES, 1);
	p.depth = 3;
	p.repeats = true;
	make(p, g_round);
	CHECK_EQ(g_round.length, MOST_STEPS);
	check(whole(p, g_round), "the longest round there is, 1728 notes, is whole");
	// REACH is not read
	Plan a = plan(7, 1), b = plan(7, 6);
	a.depth = b.depth = 3;
	static Round other;
	make(a, g_round);
	make(b, other);
	bool same = g_round.length == other.length;
	for (int i = 0; same && i < other.length; i++)
		same = g_round.note[i] == other.note[i];
	check(same, "with runs of three, REACH is not read");
}

TEST(figures_out_of_bounds) {
	for (int count : {-3, 0, 1, 13, 99})
		for (int home : {-2, 0, 50})
			for (int reach : {-1, 0, 40})
				for (int first : {-7, 0, 40})
					for (int depth : {0, 2, 3, 9}) {
						Plan p;
						p.count = count;
						p.home = home;
						p.reach = reach;
						p.first = first;
						p.phrase = -4;
						p.depth = depth;
						make(p, g_round);
						check(whole(p, g_round), f("count %d, home %d, reach %d, first %d, depth %d: held within bounds, and whole", count, home, reach, first, depth));
					}
}

TEST(the_same_every_time) {
	static Round a, b;
	Plan p = plan(9, 4);
	p.home = 3;
	p.first = 2;
	make(p, a);
	make(plan(5, 2), b);
	make(p, b);
	bool same = a.length == b.length;
	for (int i = 0; same && i < a.length; i++)
		same = a.note[i] == b.note[i];
	check(same, "the same plan gives the same round, whatever was made before");
	Plan q = p;
	check(p == q, "a plan is equal to its copy");
	q.phrase = 5;
	check(!(p == q), "and not to one with another PHRASE");
}

TEST(scales) {
	CHECK_EQ(scaleNote(0, 0), 0);
	CHECK_EQ(scaleNote(0, 4), 7);
	CHECK_EQ(scaleNote(0, 7), 12);
	CHECK_EQ(scaleNote(0, 11), 19);
	CHECK_EQ(scaleNote(0, -1), -1);
	CHECK_EQ(scaleNote(0, -7), -12);
	CHECK_EQ(scaleNote(0, -8), -13);
	CHECK_EQ(scaleNote(1, 2), 3);
	CHECK_EQ(scaleNote(3, 5), 12);
	CHECK_EQ(scaleNote(3, -1), -3);
	CHECK_EQ(scaleNote(7, 4), 12);
	CHECK_EQ(scaleNote(8, -4), -12);
	for (int s = 0; s < SCALES; s++) {
		bool rising = true;
		for (int i = -12; i < 12; i++)
			rising = rising && scaleNote(s, i + 1) > scaleNote(s, i) && scaleNote(s, i + 1) - scaleNote(s, i) <= 5;
		check(rising && scaleName(s)[0] != 0, f("%s rises note by note, under the root as over it", scaleName(s)));
	}
	check(std::string(scaleName(-5)) == scaleName(0) && std::string(scaleName(99)) == scaleName(SCALES - 1), "a scale out of bounds is the nearest there is");
}

TEST(what_it_costs) {
	Plan p = plan(MOST_NOTES, 11);
	p.depth = 3;
	p.repeats = true;
	const auto t0 = std::chrono::steady_clock::now();
	int sink = 0;
	for (int i = 0; i < 200; i++) {
		p.first = 1 + i % 11;
		make(p, g_round);
		sink += g_round.note[100];
	}
	const double each = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 200.;
	std::printf("  (the longest round is made in %.3f ms; %d)\n", 1000. * each, sink);
	check(each < 0.002, f("the longest round is made in under 2 ms (%.3f ms)", 1000. * each));
	p = plan(7, 2);
	const auto t1 = std::chrono::steady_clock::now();
	for (int i = 0; i < 2000; i++) {
		p.first = 1 + i % 2;
		make(p, g_round);
		sink += g_round.note[5];
	}
	const double small = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count() / 2000.;
	std::printf("  (a round as it comes in %.4f ms; %d)\n", 1000. * small, sink);
	check(small < 0.0001, f("a round as it comes is made in under a tenth of a millisecond (%.4f ms)", 1000. * small));
}

int main() {
	RUN(every_move_once);
	RUN(how_long_a_round_is);
	RUN(reach);
	RUN(first);
	RUN(way);
	RUN(home);
	RUN(phrase);
	RUN(repeats);
	RUN(threes);
	RUN(figures_out_of_bounds);
	RUN(the_same_every_time);
	RUN(scales);
	RUN(what_it_costs);
	std::printf("sith: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
