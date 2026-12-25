// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Bede.hpp"
#include <algorithm>
#include <cmath>

namespace bede {

namespace {

const double PI = 3.14159265358979323846;
// The mean moon: a new one every so many days, counted from the new moon of
// 6 January 2000, 18:14 by Greenwich, as a Julian day.
const double SYNODIC = 29.530588853;
const double MOON_EPOCH = 2451550.26;
const double JARROW = 54.98; // degrees north
// The shortest and longest days there, by hoursOfLight.
const float LEAST_LIGHT = 6.90f, MOST_LIGHT = 17.10f;

int wrap(int value, int by) {
	if (by <= 0)
		return 0;
	value %= by;
	return value < 0 ? value + by : value;
}

} // namespace

// ---------------------------------------------------------------- days

long dayNumber(Date date) {
	const long year = std::max(1, std::min(9999, date.year));
	const long month = std::max(1, std::min(12, date.month));
	const long day = std::max(1, std::min(31, date.day));
	const long a = (14 - month) / 12;
	const long y = year + 4800 - a;
	const long m = month + 12 * a - 3;
	return day + (153 * m + 2) / 5 + 365 * y + y / 4 - y / 100 + y / 400 - 32045;
}

Date dateOf(long number) {
	const long a = number + 32044;
	const long b = (4 * a + 3) / 146097;
	const long c = a - 146097 * b / 4;
	const long d = (4 * c + 3) / 1461;
	const long e = c - 1461 * d / 4;
	const long m = (5 * e + 2) / 153;
	Date date;
	date.day = (int) (e - (153 * m + 2) / 5 + 1);
	date.month = (int) (m + 3 - 12 * (m / 10));
	date.year = (int) (100 * b + d - 4800 + m / 10);
	return date;
}

long firstDay() {
	Date d;
	d.year = 1600;
	d.month = 1;
	d.day = 1;
	return dayNumber(d);
}
long lastDay() {
	Date d;
	d.year = 2399;
	d.month = 12;
	d.day = 31;
	return dayNumber(d);
}

// ---------------------------------------------------------------- the moon

long moonBegins(long lunation) {
	// A day number is its noon, so a day runs from half a day before it.
	return (long) std::floor(MOON_EPOCH + (double) lunation * SYNODIC + 0.5);
}

long lunationOf(long number) {
	long l = (long) std::floor(((double) number + 0.5 - MOON_EPOCH) / SYNODIC);
	while (moonBegins(l + 1) <= number)
		l++;
	while (moonBegins(l) > number)
		l--;
	return l;
}

long yearBegins(int year) {
	Date solstice;
	solstice.year = year - 1;
	solstice.month = 12;
	solstice.day = 21;
	const long turn = dayNumber(solstice);
	long l = lunationOf(turn);
	while (moonBegins(l) <= turn)
		l++;
	return l;
}

// ---------------------------------------------------------------- the sun

float hoursOfLight(long number) {
	Date d = dateOf(number);
	Date first;
	first.year = d.year;
	const long ofYear = number - dayNumber(first) + 1;
	// How far the sun stands from the equator, by the day of the year; and
	// from that how long it is over the horizon at Jarrow.
	const double lean = -23.44 * std::cos(2.0 * PI * ((double) ofYear + 10.0) / 365.2425);
	double x = -std::tan(JARROW * PI / 180.0) * std::tan(lean * PI / 180.0);
	x = std::max(-1.0, std::min(1.0, x));
	return (float) (24.0 / PI * std::acos(x));
}

// ---------------------------------------------------------------- the day

int customOf(int monthId) {
	switch (monthId) {
		case AERRA_GEOLA: return TURN_BACK;
		case AEFTERRA_GEOLA: return TURN_ON;
		case THRIMILCE: return THRICE;
		case WEODMONATH: return GROW;
		case BLOTMONATH: return CULL;
		case AERRA_LITHA:
		case THRILITHA:
		case AEFTERA_LITHA: return CALM;
		default: return PLAIN;
	}
}

Day reckon(long number) {
	number = std::max(firstDay(), std::min(lastDay(), number));
	Day day;
	day.number = number;
	day.date = dateOf(number);
	day.feria = (int) ((number + 1) % 7) + 1;

	const long l = lunationOf(number);
	day.moonDay = (int) (number - moonBegins(l)) + 1;
	day.moonLength = (int) (moonBegins(l + 1) - moonBegins(l));

	int year = day.date.year + 1;
	while (yearBegins(year) > l)
		year--;
	day.year = year;
	day.moons = (int) (yearBegins(year + 1) - yearBegins(year));
	day.month = (int) (l - yearBegins(year)) + 1;
	// A year of twelve goes from Ærra Liða straight to Æftera Liða.
	day.monthId = (day.moons >= 13 || day.month <= 6) ? day.month - 1 : day.month;
	day.monthId = std::max(0, std::min(NUM_MONTHS - 1, day.monthId));
	day.golden = year % 19 + 1;

	day.lightExact = hoursOfLight(number);
	day.light = (int) std::floor(day.lightExact + 0.5f);
	day.custom = customOf(day.monthId);
	return day;
}

const char* monthName(int monthId) {
	static const char* const names[NUM_MONTHS] = {
		"ÆFTERRA GEOLA", "SOLMONAÐ", "HREÐMONAÐ", "EOSTURMONAÐ", "ÞRIMILCE", "ÆRRA LIÐA", "ÞRILIÐA",
		"ÆFTERA LIÐA", "WEODMONAÐ", "HALIGMONAÐ", "WINTERFYLLEÐ", "BLOTMONAÐ", "ÆRRA GEOLA",
	};
	return names[std::max(0, std::min(NUM_MONTHS - 1, monthId))];
}
const char* weekdayName(int feria) {
	static const char* const names[7] = {"SUNNANDÆG", "MONANDÆG", "TIWESDÆG", "WODNESDÆG", "ÞUNRESDÆG", "FRIGEDÆG", "SÆTERNESDÆG"};
	return names[std::max(1, std::min(7, feria)) - 1];
}
const char* customName(int custom) {
	static const char* const names[NUM_CUSTOMS] = {"PLAIN", "CALM", "TURN", "TURN", "THRICE", "GROW", "CULL"};
	return names[std::max(0, std::min(NUM_CUSTOMS - 1, custom))];
}
const char* laneName(int lane) {
	static const char* const names[LANES] = {"DAY", "WEEK", "MOON", "YEAR"};
	return names[std::max(0, std::min(LANES - 1, lane))];
}
std::string roman(int number) {
	static const struct { int worth; const char* mark; } marks[] = {
		{1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"}, {50, "L"}, {40, "XL"}, {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"},
	};
	std::string s;
	number = std::max(0, std::min(3999, number));
	for (const auto& m : marks)
		while (number >= m.worth) {
			s += m.mark;
			number -= m.worth;
		}
	return s;
}

float moonLight(const Day& day) {
	const float through = (float) (day.moonDay - 1) / (float) std::max(1, day.moonLength);
	return std::max(0.f, std::min(1.f, 1.f - std::fabs(2.f * through - 1.f)));
}
float sunLight(const Day& day) {
	return std::max(0.f, std::min(1.f, (day.lightExact - LEAST_LIGHT) / (MOST_LIGHT - LEAST_LIGHT)));
}

// ---------------------------------------------------------------- wheels

Wheel wheelFor(const Day& day, int lane) {
	Wheel w;
	switch (lane) {
		case DAY:
			// the hours, as many of them hits as are light; turned by the week
			w.steps = 24;
			w.hits = day.light;
			w.turn = day.feria - 1;
			break;
		case WEEK:
			// the days, as many hits as the day's number; turned by the moon
			w.steps = 7;
			w.hits = day.feria;
			w.turn = day.moonDay - 1;
			break;
		case MOON:
			// this moon's days, as full as the moon is; turned by the month,
			// and read from today's place in it, so that the waning moon is
			// not the waxing one over again
			w.steps = day.moonLength;
			w.hits = std::min(day.moonDay - 1, day.moonLength + 1 - day.moonDay);
			w.turn = (day.month - 1) + (day.moonDay - 1);
			break;
		default:
			// this year's moons, as many hits as the year has light; turned
			// by the cycle of nineteen
			w.steps = day.moons;
			w.hits = std::min(day.month, day.moons + 1 - day.month);
			w.turn = day.golden - 1;
			break;
	}
	w.steps = std::max(1, std::min(MAX_STEPS, w.steps));
	w.hits = std::max(0, std::min(w.steps, w.hits));
	w.turn = wrap(w.turn, w.steps);
	return w;
}

bool hitAt(const Wheel& wheel, int step) {
	const int n = std::max(1, std::min(MAX_STEPS, wheel.steps));
	const int k = std::max(0, std::min(n, wheel.hits));
	// The evenest spread: the first hit on the first step.
	return (wrap(step + wheel.turn, n) * k) % n < k;
}

namespace {

// How many hits GROW lets in: half as many again, and one at least, while
// there is room. A silent wheel stays silent.
int growth(const Wheel& w) {
	if (w.hits <= 0)
		return 0;
	return std::max(0, std::min(std::max(1, w.hits / 2), w.steps - w.hits));
}

// A hit in the middle of the widest gap, the earliest such gap; the later
// of two middles.
void grow(bool* bits, int n) {
	int best = 0, bestAt = -1;
	for (int i = 0; i < n; i++) {
		// a gap begins at an empty step that follows a hit
		if (bits[i] || !bits[wrap(i - 1, n)])
			continue;
		int length = 0;
		while (length < n && !bits[wrap(i + length, n)])
			length++;
		if (length > best) {
			best = length;
			bestAt = i;
		}
	}
	if (bestAt >= 0)
		bits[wrap(bestAt + best / 2, n)] = true;
}

} // namespace

int passesOf(const Wheel& wheel, int custom, int lane) {
	(void) lane;
	switch (custom) {
		case TURN_BACK:
		case TURN_ON: return std::max(1, wheel.steps);
		case GROW: return growth(wheel) + 1;
		case CULL: return std::max(1, wheel.hits);
		default: return 1;
	}
}

void readWheel(const Wheel& wheel, int custom, int lane, int pass, bool* bits) {
	Wheel w = wheel;
	w.steps = std::max(1, std::min(MAX_STEPS, w.steps));
	w.hits = std::max(0, std::min(w.steps, w.hits));
	pass = wrap(pass, passesOf(w, custom, lane));
	// TURN: a step further each pass, back before the solstice and on after it.
	if (custom == TURN_ON)
		w.turn += pass;
	if (custom == TURN_BACK)
		w.turn -= pass;
	w.turn = wrap(w.turn, w.steps);
	for (int i = 0; i < MAX_STEPS; i++)
		bits[i] = i < w.steps && hitAt(w, i);
	if (custom == GROW)
		for (int g = 0; g < pass; g++)
			grow(bits, w.steps);
	if (custom == CULL) {
		// the last first, and never the last one left
		int gone = 0;
		for (int i = w.steps - 1; i >= 0 && gone < pass; i--)
			if (bits[i]) {
				bits[i] = false;
				gone++;
			}
	}
}

// ---------------------------------------------------------------- playing

Player::Player() {
	Date d;
	wanted = reckon(d);
	for (int l = 0; l < LANES; l++)
		adopt(l);
}

void Player::adopt(int l) {
	LaneState& s = lane[l];
	s.day = wanted;
	s.wheel = wheelFor(s.day, l);
	s.pending = false;
	s.pass = 0;
	if (s.at >= s.wheel.steps)
		s.at = 0;
	readWheel(s.wheel, s.day.custom, l, s.pass, s.bits);
}

void Player::setDay(const Day& day) {
	wanted = day;
	for (int l = 0; l < LANES; l++) {
		if (lane[l].at == 0)
			adopt(l);
		else
			lane[l].pending = true;
	}
}

void Player::reset() {
	for (int l = 0; l < LANES; l++) {
		LaneState& s = lane[l];
		s.at = 0;
		s.on = false;
		s.sounding = -1;
		adopt(l);
	}
}

void Player::play(int l) {
	LaneState& s = lane[l];
	s.on = s.bits[s.at];
	s.sounding = s.at;
	if (++s.at >= s.wheel.steps) {
		s.at = 0;
		if (s.pending)
			adopt(l);
		else {
			s.pass = wrap(s.pass + 1, passesOf(s.wheel, s.day.custom, l));
			readWheel(s.wheel, s.day.custom, l, s.pass, s.bits);
		}
	}
}

void Player::process(const Input& in, float sampleTime, Output& out) {
	if (!(sampleTime > 0.f) || !(sampleTime < 1.f))
		sampleTime = 1.f / 48000.f;
	// A clock pulse that came no more than a millisecond before a reset
	// belongs to it: it is the first step's.
	const long guard = (long) (0.001f / sampleTime + 0.5f);
	const long longest = (long) (10.f / sampleTime);
	if (in.reset) {
		reset();
		for (int l = 0; l < LANES; l++)
			if (lane[l].clockWas && in.clock[l] && lane[l].sinceRise <= guard)
				play(l);
	}
	int high = 0;
	for (int l = 0; l < LANES; l++) {
		LaneState& s = lane[l];
		if (in.clock[l] && !s.clockWas) {
			s.period = s.sinceRise < longest ? s.sinceRise + 1 : 0;
			s.sinceRise = 0;
			play(l);
		}
		else if (s.sinceRise < (1L << 40))
			s.sinceRise++;
		s.clockWas = in.clock[l];

		bool gate = s.on && in.clock[l];
		// THRICE: three short ones in the step, timed from the clock.
		if (l == DAY && s.day.custom == THRICE && s.on && s.period >= 6 && s.sounding >= 0) {
			const long sixth = s.period / 6;
			gate = s.sinceRise < s.period && sixth > 0 && (s.sinceRise / sixth) % 2 == 0 && s.sinceRise / sixth < 6;
		}
		out.gate[l] = gate;
		high += gate ? 1 : 0;
	}
	out.any = high >= 1;
	out.meet = high >= 2;
}

} // namespace bede
