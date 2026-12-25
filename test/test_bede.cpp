// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for Bede's engine (src/bede/): the reckoning of a day and the four
// wheels. No Rack code. Build and run with `make -C test bede`.
#include "../src/bede/Bede.hpp"
#include "check.hpp"
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

using namespace bede;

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

static Date date(int year, int month, int day) {
	Date d;
	d.year = year;
	d.month = month;
	d.day = day;
	return d;
}

static std::string drawn(const Wheel& w, int custom = PLAIN, int lane = DAY, int pass = 0) {
	bool bits[MAX_STEPS];
	readWheel(w, custom, lane, pass, bits);
	std::string s;
	for (int i = 0; i < w.steps; i++)
		s += bits[i] ? 'x' : '.';
	return s;
}
static Wheel wheel(int steps, int hits, int turn = 0) {
	Wheel w;
	w.steps = steps;
	w.hits = hits;
	w.turn = turn;
	return w;
}
static int count(const std::string& s) {
	int n = 0;
	for (char c : s)
		n += c == 'x';
	return n;
}

TEST(days) {
	check(dayNumber(date(2000, 1, 1)) == 2451545 && dayNumber(date(2026, 12, 25)) == 2461400, "a date is its Julian day number");
	bool round = true;
	for (long n = firstDay(); n <= lastDay(); n += 97) {
		const Date d = dateOf(n);
		round = round && dayNumber(d) == n && d.month >= 1 && d.month <= 12 && d.day >= 1 && d.day <= 31;
	}
	const Date first = dateOf(firstDay()), last = dateOf(lastDay());
	check(round && first.year == 1600 && first.month == 1 && first.day == 1 && last.year == 2399 && last.month == 12 && last.day == 31,
		"and back again, for every day from 1600 to 2399");
	const Date leap = dateOf(dayNumber(date(2024, 2, 29))), none = dateOf(dayNumber(date(2023, 2, 31)));
	check(leap.month == 2 && leap.day == 29 && none.month == 3 && none.day == 3, "29 February 2024 is a day, and the 31st of February 2023 is 3 March");
	// the days of the week, 1 Sunday to 7 Saturday
	check(reckon(date(2000, 1, 1)).feria == 7 && reckon(date(1969, 7, 20)).feria == 1 && reckon(date(1900, 1, 1)).feria == 2 && reckon(date(2024, 2, 29)).feria == 5 && reckon(date(2026, 12, 25)).feria == 6,
		"1 January 2000 was a Saturday, 20 July 1969 a Sunday, 1 January 1900 a Monday, 29 February 2024 a Thursday, 25 December 2026 a Friday");
	bool week = true;
	for (long n = firstDay() + 1; n < firstDay() + 5000; n++)
		week = week && reckon(n).feria == reckon(n - 1).feria % 7 + 1;
	check(week, "and each day is the next of the seven");
}

TEST(the_moon) {
	// Eclipses of the sun are new moons nobody doubts. The mean moon is
	// never more than a day from the true one.
	static const int eclipses[][3] = {
		{1999, 8, 11}, {2000, 1, 6} /* the new moon counted from, no eclipse */, {2001, 6, 21}, {2006, 3, 29}, {2009, 7, 22}, {2012, 11, 13}, {2015, 3, 20},
		{2017, 8, 21}, {2019, 7, 2}, {2020, 12, 14}, {2021, 12, 4}, {2023, 10, 14}, {2024, 4, 8}, {2026, 8, 12}, {2027, 8, 2},
	};
	bool near = true;
	int onTheDay = 0;
	for (const auto& e : eclipses) {
		const Day d = reckon(date(e[0], e[1], e[2]));
		near = near && (d.moonDay <= 2 || d.moonDay == d.moonLength);
		onTheDay += d.moonDay == 1;
	}
	check(near && onTheDay >= 8, f("on fifteen days when the moon was new, the day of the moon is the first, or one either side (the first on %.0f)", onTheDay));

	bool lengths = true, counted = true;
	int full = 0, hollow = 0;
	const long from = lunationOf(dayNumber(date(1900, 1, 1))), to = lunationOf(dayNumber(date(2100, 1, 1)));
	for (long l = from; l < to; l++) {
		const long length = moonBegins(l + 1) - moonBegins(l);
		lengths = lengths && (length == 29 || length == 30);
		(length == 30 ? full : hollow)++;
		counted = counted && lunationOf(moonBegins(l)) == l && lunationOf(moonBegins(l + 1) - 1) == l;
	}
	check(lengths && counted && full > hollow && hollow > 1100, f("every moon is full (30 days) or hollow (29): %.0f and %.0f in two centuries", full, hollow));
	bool days = true;
	for (long n = dayNumber(date(2020, 1, 1)); n < dayNumber(date(2040, 1, 1)); n++) {
		const Day a = reckon(n), b = reckon(n + 1);
		days = days && a.moonDay >= 1 && a.moonDay <= a.moonLength && (b.moonDay == a.moonDay + 1 || (b.moonDay == 1 && a.moonDay == a.moonLength));
	}
	check(days, "the days of the moon run 1 to its length and begin again");
}

TEST(the_year) {
	bool sizes = true, solstice = true, order = true;
	int thirteens = 0;
	std::vector<int> which;
	for (int y = 1900; y <= 2100; y++) {
		const long moons = yearBegins(y + 1) - yearBegins(y);
		sizes = sizes && (moons == 12 || moons == 13);
		if (moons == 13) {
			thirteens++;
			if (y >= 2027 && y <= 2040)
				which.push_back(y);
		}
		// the solstice is in the last month, and the first begins after it
		const Day turn = reckon(date(y - 1, 12, 21));
		solstice = solstice && turn.monthId == AERRA_GEOLA && turn.month == turn.moons && turn.year == y - 1;
		const Day first = reckon(moonBegins(yearBegins(y)));
		order = order && first.month == 1 && first.monthId == AEFTERRA_GEOLA && first.year == y && first.moonDay == 1 && first.date.year >= y - 1
			&& ((first.date.month == 12 && first.date.day >= 22) || (first.date.month == 1 && first.date.day <= 20));
	}
	check(sizes && thirteens >= 73 && thirteens <= 75, f("every year has twelve moons or thirteen; %.0f of 201 have thirteen, as seven in nineteen would", thirteens));
	check(solstice, "21 December is always in Ærra Geola, the last month");
	check(order, "and the year begins with the next new moon, between 22 December and 20 January");
	check(which == std::vector<int>({2028, 2031, 2033, 2036, 2039}), "the next years of thirteen are 2028, 2031, 2033, 2036 and 2039");
	bool sevens = true;
	for (int a = 1900; a + 19 <= 2100; a++) {
		int n = 0;
		for (int y = a; y < a + 19; y++)
			n += yearBegins(y + 1) - yearBegins(y) == 13;
		sevens = sevens && n >= 6 && n <= 8;
	}
	check(sevens, "any nineteen years together have seven of them, give or take one");

	// the months in their order, with and without the third Litha
	bool twelve = true, thirteen = true;
	static const int common[12] = {AEFTERRA_GEOLA, SOLMONATH, HRETHMONATH, EOSTURMONATH, THRIMILCE, AERRA_LITHA, AEFTERA_LITHA, WEODMONATH, HALIGMONATH, WINTERFYLLETH, BLOTMONATH, AERRA_GEOLA};
	for (int m = 0; m < 12; m++) {
		const Day d = reckon(moonBegins(yearBegins(2026) + m) + 3);
		twelve = twelve && d.moons == 12 && d.month == m + 1 && d.monthId == common[m] && d.year == 2026;
	}
	for (int m = 0; m < 13; m++) {
		const Day d = reckon(moonBegins(yearBegins(2028) + m) + 3);
		thirteen = thirteen && d.moons == 13 && d.month == m + 1 && d.monthId == m && d.year == 2028;
	}
	check(twelve, "2026 has the twelve months in their order, Ærra Liða and then Æftera Liða");
	check(thirteen && reckon(moonBegins(yearBegins(2028) + 6)).monthId == THRILITHA, "2028 has thirteen, and Þriliða is the seventh");
	check(reckon(date(2026, 6, 21)).monthId == AERRA_LITHA && reckon(date(2028, 6, 21)).monthId == AERRA_LITHA && reckon(date(2026, 5, 1)).monthId == EOSTURMONATH && reckon(date(2026, 5, 25)).monthId == THRIMILCE,
		"midsummer is in Ærra Liða; in 2026, a year that begins late, May Day is still in Eosturmonað and the 25th is in Þrimilce");
	check(reckon(date(2026, 6, 1)).golden == 13 && reckon(date(2014, 6, 1)).golden == 1 && reckon(date(2032, 6, 1)).golden == 19 && reckon(date(2033, 6, 1)).golden == 1,
		"the golden number: 13 in 2026, 1 in 2014 and 2033, 19 in 2032");
	const Day late = reckon(date(2027, 12, 30));
	check(late.year == 2028 && late.month == 1 && late.golden == 2028 % 19 + 1, "a year that begins late in December takes the number of the January after");
}

TEST(the_light) {
	const Day winter = reckon(date(2026, 12, 21)), summer = reckon(date(2026, 6, 21)), spring = reckon(date(2026, 3, 20)), autumn = reckon(date(2026, 9, 23));
	check(winter.light == 7 && summer.light == 17 && spring.light == 12 && autumn.light == 12,
		f("at Jarrow: %.2f hours of light at midwinter, %.2f at midsummer, %.2f and %.2f at the equinoxes", winter.lightExact, summer.lightExact, spring.lightExact, autumn.lightExact));
	float least = 99.f, most = 0.f;
	for (long n = dayNumber(date(2026, 1, 1)); n < dayNumber(date(2030, 1, 1)); n++) {
		least = std::min(least, hoursOfLight(n));
		most = std::max(most, hoursOfLight(n));
	}
	check(std::fabs(least - 6.90f) < 0.02f && std::fabs(most - 17.10f) < 0.02f, f("never less than %.2f nor more than %.2f", least, most));
	check(sunLight(winter) < 0.01f && sunLight(summer) > 0.99f && std::fabs(sunLight(spring) - 0.5f) < 0.03f, "as a level: nothing at midwinter, all at midsummer, half at the equinox");
	const Day newMoon = reckon(moonBegins(lunationOf(dayNumber(date(2026, 12, 25))))), fullMoon = reckon(newMoon.number + 15), last = reckon(newMoon.number + newMoon.moonLength - 1);
	check(moonLight(newMoon) == 0.f && moonLight(fullMoon) > 0.93f && moonLight(last) < 0.1f && moonLight(last) > 0.f, "and the moon: nothing on the day it is new, all but all at the full, and little on its last day");
}

TEST(names) {
	check(std::string(monthName(AERRA_GEOLA)) == "ÆRRA GEOLA" && std::string(monthName(THRILITHA)) == "ÞRILIÐA" && std::string(monthName(WINTERFYLLETH)) == "WINTERFYLLEÐ" && std::string(monthName(99)) == "ÆRRA GEOLA" && std::string(monthName(-4)) == "ÆFTERRA GEOLA",
		"the months have their names");
	check(std::string(weekdayName(1)) == "SUNNANDÆG" && std::string(weekdayName(6)) == "FRIGEDÆG" && std::string(weekdayName(7)) == "SÆTERNESDÆG" && std::string(weekdayName(0)) == "SUNNANDÆG", "and the days");
	check(roman(13) == "XIII" && roman(19) == "XIX" && roman(4) == "IV" && roman(1) == "I" && roman(2026) == "MMXXVI" && roman(-3) == "", "numbers are written as Bede wrote them");
	check(customOf(AERRA_GEOLA) == TURN_BACK && customOf(AEFTERRA_GEOLA) == TURN_ON && customOf(THRIMILCE) == THRICE && customOf(WEODMONATH) == GROW && customOf(BLOTMONATH) == CULL
		&& customOf(AERRA_LITHA) == CALM && customOf(THRILITHA) == CALM && customOf(AEFTERA_LITHA) == CALM && customOf(SOLMONATH) == PLAIN && customOf(HRETHMONATH) == PLAIN
		&& customOf(EOSTURMONATH) == PLAIN && customOf(HALIGMONATH) == PLAIN && customOf(WINTERFYLLETH) == PLAIN,
		"each month has its custom, or none");
	check(std::string(customName(TURN_BACK)) == "TURN" && std::string(customName(GROW)) == "GROW" && std::string(laneName(MOON)) == "MOON", "and the customs and the lanes their names");
}

TEST(wheels) {
	// the evenest spread, the first hit on the first step
	check(drawn(wheel(8, 3)) == "x..x..x." && drawn(wheel(8, 5)) == "x.x.xx.x" && drawn(wheel(16, 4)) == "x...x...x...x..." && drawn(wheel(7, 6)) == "x.xxxxx" && drawn(wheel(12, 1)) == "x...........",
		"3 in 8 is " + drawn(wheel(8, 3)) + ", 5 in 8 " + drawn(wheel(8, 5)) + ", 6 in 7 " + drawn(wheel(7, 6)));
	bool counts = true, even = true, turns = true;
	for (int n = 1; n <= MAX_STEPS; n++) {
		for (int k = 0; k <= n; k++) {
			const std::string s = drawn(wheel(n, k));
			counts = counts && count(s) == k && (k == 0 || s[0] == 'x');
			// no two gaps between hits differ by more than a step
			int least = 99, most = 0, gap = 0, firstHit = -1;
			for (int i = 0; i < 2 * n && k > 0; i++) {
				if (s[i % n] == 'x') {
					if (firstHit >= 0) {
						least = std::min(least, gap);
						most = std::max(most, gap);
					}
					firstHit = i;
					gap = 0;
				}
				else
					gap++;
			}
			even = even && (k == 0 || most - least <= 1);
			for (int t = 0; t < n; t += 1 + n / 5) {
				const std::string turned = drawn(wheel(n, k, t));
				turns = turns && turned == s.substr(t) + s.substr(0, t);
			}
		}
	}
	check(counts, "a wheel of any size has exactly its hits, the first on the first step");
	check(even, "spread so that no gap is more than a step longer than another");
	check(turns && drawn(wheel(7, 6, 2)) == "xxxxxx." && drawn(wheel(7, 6, 9)) == "xxxxxx.", "and a turn reads it from so many steps on, round and round");
	bool silly = true;
	for (const Wheel& w : {wheel(0, 5), wheel(99, 200, -7), wheel(-3, -3, 1 << 30)}) {
		bool bits[MAX_STEPS];
		for (int custom = 0; custom < NUM_CUSTOMS; custom++)
			for (int pass : {-5, 0, 3, 1 << 30})
				readWheel(w, custom, DAY, pass, bits);
		silly = silly && passesOf(w, GROW, DAY) >= 1 && passesOf(w, CULL, DAY) >= 1 && passesOf(w, TURN_ON, DAY) >= 1;
	}
	check(silly, "a wheel that is no wheel is still read without harm");
}

TEST(the_days_wheels) {
	// 25 December 2026: a Friday, the 17th of a hollow moon, Ærra Geola
	const Day d = reckon(date(2026, 12, 25));
	check(d.feria == 6 && d.moonDay == 17 && d.moonLength == 29 && d.monthId == AERRA_GEOLA && d.month == 12 && d.moons == 12 && d.year == 2026 && d.golden == 13 && d.light == 7 && d.custom == TURN_BACK,
		f("25 December 2026: the %.0fth day of the week, the %.0fth of a moon of %.0f, month %.0f", d.feria, d.moonDay, d.moonLength, d.month));
	const Wheel day = wheelFor(d, DAY), week = wheelFor(d, WEEK), moon = wheelFor(d, MOON), year = wheelFor(d, YEAR);
	check(day.steps == 24 && day.hits == 7 && day.turn == 5 && week.steps == 7 && week.hits == 6 && week.turn == 2 && moon.steps == 29 && moon.hits == 13 && moon.turn == 27 && year.steps == 12 && year.hits == 1 && year.turn == 0,
		"its wheels: 7 in 24 turned 5, 6 in 7 turned 2, 13 in 29 turned 27, 1 in 12");
	check(drawn(week) == "xxxxxx." && drawn(year) == "x..........." && count(drawn(day)) == 7 && count(drawn(moon)) == 13, "WEEK is " + drawn(week) + " and DAY " + drawn(day));

	// midsummer 2028, a year of thirteen
	const Day s = reckon(date(2028, 6, 21));
	check(s.moons == 13 && wheelFor(s, YEAR).steps == 13 && wheelFor(s, YEAR).hits == 6 && wheelFor(s, DAY).hits == 17 && s.custom == CALM, "midsummer 2028: YEAR is thirteen steps, six of them hits, and DAY has seventeen in twenty-four");
	const Day third = reckon(moonBegins(yearBegins(2028) + 6) + 2);
	check(wheelFor(third, YEAR).hits == 7, "and in Þriliða seven");

	// through a moon: silent when new, fullest at the full
	const long l = lunationOf(dayNumber(date(2027, 3, 1)));
	bool fills = true;
	int most = 0;
	for (long n = moonBegins(l); n < moonBegins(l + 1); n++) {
		const Day m = reckon(n);
		const Wheel w = wheelFor(m, MOON);
		fills = fills && w.steps == m.moonLength && w.hits == std::min(m.moonDay - 1, m.moonLength + 1 - m.moonDay);
		most = std::max(most, w.hits);
	}
	check(fills && wheelFor(reckon(moonBegins(l)), MOON).hits == 0 && most == (moonBegins(l + 1) - moonBegins(l)) / 2, f("MOON has no hits on the day of the new moon and %.0f at the full", most));
	// through a week
	bool weeks = true;
	for (long n = dayNumber(date(2027, 3, 7)); n < dayNumber(date(2027, 3, 14)); n++) // a Sunday to a Saturday
		weeks = weeks && wheelFor(reckon(n), WEEK).hits == (int) (n - dayNumber(date(2027, 3, 7))) + 1;
	check(weeks && reckon(date(2027, 3, 7)).feria == 1, "WEEK has one hit on a Sunday and one more each day to seven on a Saturday");

	// every day is unlike the one before, and the same day is always the same
	bool differ = true, same = true;
	for (long n = dayNumber(date(2026, 1, 1)); n < dayNumber(date(2031, 1, 1)); n++) {
		std::string a, b, again;
		for (int lane = 0; lane < LANES; lane++) {
			a += drawn(wheelFor(reckon(n), lane)) + "|";
			b += drawn(wheelFor(reckon(n + 1), lane)) + "|";
			again += drawn(wheelFor(reckon(dateOf(n)), lane)) + "|";
		}
		differ = differ && a != b;
		same = same && a == again;
	}
	check(differ && same, "for five years no day has the four wheels of the day before; and a day is always itself");
	// no two days alike within a year, taking the four together
	std::vector<std::string> seen;
	bool unlike = true;
	for (long n = dayNumber(date(2027, 1, 1)); n < dayNumber(date(2028, 1, 1)); n++) {
		std::string a;
		for (int lane = 0; lane < LANES; lane++)
			a += drawn(wheelFor(reckon(n), lane)) + "|";
		for (const std::string& s2 : seen)
			unlike = unlike && s2 != a;
		seen.push_back(a);
	}
	check(unlike, "and through 2027 no two days are alike");
	// the waning moon is not the waxing one again: no two days of a moon have the same MOON
	bool waning = true;
	for (long lunation = lunationOf(dayNumber(date(2026, 1, 1))); lunation < lunationOf(dayNumber(date(2031, 1, 1))); lunation++) {
		std::vector<std::string> moons;
		for (long n = moonBegins(lunation) + 1; n < moonBegins(lunation + 1); n++) { // (not the first day, which is silent)
			const std::string s = drawn(wheelFor(reckon(n), MOON));
			for (const std::string& other : moons)
				waning = waning && other != s;
			moons.push_back(s);
		}
	}
	check(waning, "within a moon no two days have the same MOON, waxing or waning");
}

TEST(customs) {
	const Wheel w = wheel(8, 3, 0); // x..x..x.
	check(passesOf(w, PLAIN, DAY) == 1 && passesOf(w, CALM, DAY) == 1 && passesOf(w, THRICE, DAY) == 1 && drawn(w, CALM, DAY, 5) == "x..x..x." && drawn(w, THRICE, DAY, 5) == "x..x..x.",
		"PLAIN, CALM and THRICE leave the wheel as it is from pass to pass");
	// TURN
	check(passesOf(w, TURN_ON, DAY) == 8 && drawn(w, TURN_ON, DAY, 1) == "..x..x.x" && drawn(w, TURN_ON, DAY, 2) == ".x..x.x." && drawn(w, TURN_ON, DAY, 8) == "x..x..x.",
		"TURN on: a step further each pass (" + drawn(w, TURN_ON, DAY, 1) + ", " + drawn(w, TURN_ON, DAY, 2) + "), and round again after as many passes as steps");
	check(drawn(w, TURN_BACK, DAY, 1) == ".x..x..x" && drawn(w, TURN_BACK, DAY, 7) == drawn(w, TURN_ON, DAY, 1), "TURN back: the other way (" + drawn(w, TURN_BACK, DAY, 1) + ")");
	// GROW
	check(passesOf(w, GROW, DAY) == 2 && drawn(w, GROW, DAY, 0) == "x..x..x." && drawn(w, GROW, DAY, 1) == "x.xx..x." && drawn(w, GROW, DAY, 2) == "x..x..x.",
		"GROW: 3 in 8 gains one, in its first widest gap (" + drawn(w, GROW, DAY, 1) + "), and is cut back");
	const Wheel six = wheel(16, 6);
	check(passesOf(six, GROW, DAY) == 4 && count(drawn(six, GROW, DAY, 1)) == 7 && count(drawn(six, GROW, DAY, 3)) == 9 && drawn(six, GROW, DAY, 4) == drawn(six),
		"six in sixteen gains three, one a pass (" + drawn(six) + " to " + drawn(six, GROW, DAY, 3) + ")");
	bool kept = true;
	for (int p = 0; p < 4; p++)
		for (int i = 0; i < 16; i++)
			kept = kept && (drawn(six)[i] != 'x' || drawn(six, GROW, DAY, p)[i] == 'x');
	check(kept, "and its own hits stay where they are");
	check(passesOf(wheel(30, 0), GROW, MOON) == 1 && drawn(wheel(7, 0), GROW, MOON, 3) == "......." && passesOf(wheel(7, 7), GROW, WEEK) == 1 && passesOf(wheel(7, 6), GROW, WEEK) == 2 && drawn(wheel(7, 6), GROW, WEEK, 1) == "xxxxxxx",
		"a silent wheel stays silent, and a full one has no room");
	// CULL
	check(passesOf(w, CULL, DAY) == 3 && drawn(w, CULL, DAY, 1) == "x..x...." && drawn(w, CULL, DAY, 2) == "x......." && drawn(w, CULL, DAY, 3) == "x..x..x.",
		"CULL: the last hit goes first (" + drawn(w, CULL, DAY, 1) + "), down to one, and then all are back");
	check(passesOf(wheel(12, 1), CULL, YEAR) == 1 && drawn(wheel(12, 1), CULL, YEAR, 7) == "x..........." && passesOf(wheel(7, 0), CULL, WEEK) == 1, "a wheel of one hit keeps it");
}

// A player, its clocks, and what it has done.
struct Bench {
	Player p;
	Input in;
	Output out;
	float sr = 48000.f;
	std::string heard[LANES]; // a mark for each clock pulse: x a gate, . none
	long gateSamples[LANES] = {};
	long anySamples = 0, meetSamples = 0;
	int gateRises[LANES] = {};
	bool was[LANES] = {};

	void run(long samples) {
		for (long i = 0; i < samples; i++) {
			p.process(in, 1.f / sr, out);
			in.reset = false;
			for (int l = 0; l < LANES; l++) {
				gateSamples[l] += out.gate[l];
				gateRises[l] += out.gate[l] && !was[l];
				was[l] = out.gate[l];
			}
			anySamples += out.any;
			meetSamples += out.meet;
		}
	}
	// A pulse on some of the lanes' clocks: high for so long, low for so long.
	void pulse(unsigned lanes = 0xf, long high = 24, long low = 24) {
		for (int l = 0; l < LANES; l++)
			if (lanes & (1u << l))
				in.clock[l] = true;
		run(1);
		for (int l = 0; l < LANES; l++)
			if (lanes & (1u << l))
				heard[l] += out.gate[l] ? 'x' : '.';
		run(high - 1);
		for (int l = 0; l < LANES; l++)
			in.clock[l] = false;
		run(low);
	}
	void forget() {
		for (int l = 0; l < LANES; l++) {
			heard[l].clear();
			gateSamples[l] = 0;
			gateRises[l] = 0;
		}
		anySamples = meetSamples = 0;
	}
};

TEST(playing) {
	Bench b;
	const Day d = reckon(date(2027, 3, 22)); // Hreðmonað: plain
	b.p.setDay(d);
	check(d.custom == PLAIN, "22 March 2027 is in a plain month");
	for (int i = 0; i < 60; i++)
		b.pulse();
	bool right = true;
	for (int l = 0; l < LANES; l++) {
		const Wheel w = wheelFor(d, l);
		std::string want;
		for (int i = 0; i < 60; i++)
			want += drawn(w)[i % w.steps];
		right = right && b.heard[l] == want;
	}
	check(right, "sixty pulses on every clock: each lane plays its wheel, round and round (WEEK " + b.heard[WEEK].substr(0, 14) + ")");
	bool lengths = true;
	for (int l = 0; l < LANES; l++)
		lengths = lengths && b.gateSamples[l] == 24L * count(b.heard[l]) && b.gateRises[l] == count(b.heard[l]);
	check(lengths, "a gate is as long as the clock's own pulse");
	check(b.anySamples > 0 && b.meetSamples > 0 && b.meetSamples < b.anySamples, "ANY is up when any lane is, and MEET when two or more are");
	long any = 0, meet = 0;
	{
		Bench c;
		c.p.setDay(d);
		for (int i = 0; i < 60; i++) {
			c.in.clock[0] = c.in.clock[1] = c.in.clock[2] = c.in.clock[3] = true;
			c.run(1);
			int high = 0;
			for (int l = 0; l < LANES; l++)
				high += c.out.gate[l];
			any += (c.out.any == (high >= 1));
			meet += (c.out.meet == (high >= 2));
			c.in.clock[0] = c.in.clock[1] = c.in.clock[2] = c.in.clock[3] = false;
			c.run(1);
		}
	}
	check(any == 60 && meet == 60, "to the sample");

	// each lane on its own clock
	Bench own;
	own.p.setDay(d);
	for (int i = 0; i < 14; i++)
		own.pulse(1u << WEEK);
	check(own.heard[WEEK].size() == 14 && own.heard[DAY].empty() && own.p.lane[DAY].at == 0 && own.p.lane[WEEK].at == 0 && own.gateSamples[DAY] == 0, "a clock moves only its own wheel");
	// nothing without a clock
	Bench still;
	still.p.setDay(d);
	still.run(48000);
	check(still.anySamples == 0, "and with no clock nothing sounds");
}

TEST(reset) {
	Bench b;
	const Day d = reckon(date(2027, 3, 22));
	b.p.setDay(d);
	for (int i = 0; i < 5; i++)
		b.pulse();
	b.in.reset = true;
	b.run(10);
	b.forget();
	for (int i = 0; i < 7; i++)
		b.pulse();
	check(b.heard[WEEK] == drawn(wheelFor(d, WEEK)) && b.heard[DAY] == drawn(wheelFor(d, DAY)).substr(0, 7), "after RESET the next pulse is the first step");

	// a reset and a clock together, either a few samples first
	for (int order = 0; order < 3; order++) {
		Bench c;
		c.p.setDay(d);
		for (int i = 0; i < 5; i++)
			c.pulse();
		c.forget();
		if (order == 0) { // together
			c.in.reset = true;
			c.pulse();
		}
		else if (order == 1) { // the reset three samples before the clock
			c.in.reset = true;
			c.run(3);
			c.pulse();
		}
		else { // the clock three samples before the reset
			for (int l = 0; l < LANES; l++)
				c.in.clock[l] = true;
			c.run(3);
			c.in.reset = true;
			c.run(21);
			for (int l = 0; l < LANES; l++)
				c.in.clock[l] = false;
			c.run(24);
			for (int l = 0; l < LANES; l++)
				c.heard[l] = c.p.lane[l].on ? "x" : ".";
		}
		for (int i = 0; i < 6; i++)
			c.pulse();
		check(c.heard[WEEK] == drawn(wheelFor(d, WEEK)) && c.p.lane[WEEK].at == 0, f("a reset and a pulse within a millisecond are the first step, whichever comes first (%.0f)", order));
	}
}

TEST(a_new_day) {
	Bench b;
	const Day one = reckon(date(2027, 3, 22)), two = reckon(date(2027, 3, 23));
	b.p.setDay(one);
	for (int i = 0; i < 3; i++)
		b.pulse();
	b.p.setDay(two);
	check(b.p.lane[WEEK].pending && b.p.lane[WEEK].day.number == one.number, "a day that changes in the middle of a pass waits");
	for (int i = 0; i < 4; i++)
		b.pulse();
	check(b.heard[WEEK] == drawn(wheelFor(one, WEEK)) && !b.p.lane[WEEK].pending && b.p.lane[WEEK].day.number == two.number && b.p.lane[DAY].pending && b.p.lane[DAY].day.number == one.number,
		"WEEK plays the old day out to its end and takes up the new one; DAY, which is longer, has not yet");
	b.forget();
	for (int i = 0; i < 7; i++)
		b.pulse();
	check(b.heard[WEEK] == drawn(wheelFor(two, WEEK)), "and then plays the new day's");
	for (int i = 0; i < 24; i++)
		b.pulse();
	bool all = true;
	for (int l = 0; l < LANES; l++)
		all = all && (l == MOON || l == YEAR || b.p.lane[l].day.number == two.number);
	check(all && b.p.lane[DAY].day.number == two.number, "DAY has it after its twenty-four");
	// a wheel at its first step takes it at once; RESET gives it to all
	Bench c;
	c.p.setDay(one);
	c.p.setDay(two);
	check(c.p.lane[MOON].day.number == two.number && !c.p.lane[MOON].pending, "a wheel standing at its first step takes a new day at once");
	c.pulse();
	c.p.setDay(one);
	c.in.reset = true;
	c.run(4);
	bool given = true;
	for (int l = 0; l < LANES; l++)
		given = given && c.p.lane[l].day.number == one.number && !c.p.lane[l].pending && c.p.lane[l].at == 0;
	check(given, "and RESET gives it to every wheel");
}

TEST(customs_played) {
	// Ærra Geola: each wheel turns back a step each time it comes round
	Bench b;
	const Day yule = reckon(date(2026, 12, 25));
	b.p.setDay(yule);
	for (int i = 0; i < 21; i++)
		b.pulse(1u << WEEK);
	const Wheel w = wheelFor(yule, WEEK);
	check(b.heard[WEEK] == drawn(w, TURN_BACK, WEEK, 0) + drawn(w, TURN_BACK, WEEK, 1) + drawn(w, TURN_BACK, WEEK, 2), "in Ærra Geola WEEK is turned a step back each pass: " + b.heard[WEEK]);
	for (int i = 0; i < 7 * 5; i++)
		b.pulse(1u << WEEK);
	check(b.p.lane[WEEK].pass == 1, "and after seven passes it is back where it began");

	// Blotmonað: the cull
	Bench c;
	const Day blot = reckon(moonBegins(yearBegins(2026) + 10) + 10);
	c.p.setDay(blot);
	const Wheel cw = wheelFor(blot, WEEK);
	std::string want;
	for (int p = 0; p < passesOf(cw, CULL, WEEK) + 1; p++)
		want += drawn(cw, CULL, WEEK, p);
	for (size_t i = 0; i < want.size(); i++)
		c.pulse(1u << WEEK);
	check(blot.monthId == BLOTMONATH && c.heard[WEEK] == want, "in Blotmonað a wheel loses a hit a pass and then has them all again: " + c.heard[WEEK]);

	// Þrimilce: every hit of DAY is three
	Bench t;
	const Day milk = reckon(date(2026, 5, 25));
	t.p.setDay(milk);
	check(milk.custom == THRICE, "25 May 2026 is in Þrimilce");
	const Wheel dw = wheelFor(milk, DAY);
	for (int i = 0; i < 24; i++)
		t.pulse(0xf, 240, 240); // a clock every 480 samples
	t.forget();
	for (int i = 0; i < 24; i++)
		t.pulse(0xf, 240, 240);
	check(t.gateRises[DAY] == 3 * dw.hits && t.gateSamples[DAY] == 3L * 80 * dw.hits, f("each of DAY's %.0f hits is three short gates (%.0f in all), each a sixth of the step", dw.hits, t.gateRises[DAY]));
	check(t.gateRises[WEEK] == count(t.heard[WEEK]) && t.gateSamples[WEEK] == 240L * count(t.heard[WEEK]), "and the other lanes are as they were");
	// a Sunday in Þrimilce, when DAY's first step is a hit
	Bench first;
	const Day sunday = reckon(date(2026, 5, 31));
	first.p.setDay(sunday);
	first.pulse(0xf, 240, 240);
	check(sunday.custom == THRICE && sunday.feria == 1 && first.heard[DAY] == "x" && first.gateRises[DAY] == 1 && first.gateSamples[DAY] == 240, "before the clock's pace is known a hit is one gate, as long as the pulse");
}

TEST(nothing_goes_wrong) {
	Bench b;
	unsigned state = 2026;
	auto next = [&]() {
		state = state * 1664525u + 1013904223u;
		return (state >> 8) / 16777216.f;
	};
	bool fine = true;
	for (int round = 0; round < 3000; round++) {
		if (next() < 0.1f)
			b.p.setDay(reckon((long) (firstDay() - 1000 + next() * (lastDay() - firstDay() + 2000))));
		for (int l = 0; l < LANES; l++)
			b.in.clock[l] = next() < 0.5f;
		b.in.reset = next() < 0.02f;
		b.sr = next() < 0.5f ? 48000.f : 11025.f;
		b.run(1 + (long) (next() * 40));
		for (int l = 0; l < LANES; l++) {
			const Player::LaneState& s = b.p.lane[l];
			fine = fine && s.at >= 0 && s.at < s.wheel.steps && s.wheel.steps >= 1 && s.wheel.steps <= MAX_STEPS && s.wheel.hits >= 0 && s.wheel.hits <= s.wheel.steps && s.pass >= 0;
		}
	}
	check(fine, "three thousand rounds of clocks, resets and days from anywhere: every wheel is still a wheel");
	bool days = true;
	for (long n : {-1000000L, 0L, firstDay() - 1, lastDay() + 1, 99999999L}) {
		const Day d = reckon(n);
		days = days && d.number >= firstDay() && d.number <= lastDay() && d.feria >= 1 && d.feria <= 7 && d.moonDay >= 1 && d.moonDay <= 30 && d.light >= 7 && d.light <= 17;
	}
	check(days, "a day outside the reckoning is the nearest day inside it");
	Bench z;
	z.in.clock[0] = true;
	Output out;
	z.p.process(z.in, 0.f, out);
	z.p.process(z.in, NAN, out);
	check(true, "and a sample time of nothing does no harm");
}

int main() {
	RUN(days);
	RUN(the_moon);
	RUN(the_year);
	RUN(the_light);
	RUN(names);
	RUN(wheels);
	RUN(the_days_wheels);
	RUN(customs);
	RUN(playing);
	RUN(reset);
	RUN(a_new_day);
	RUN(customs_played);
	RUN(nothing_goes_wrong);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
