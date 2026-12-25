// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Bede: the day's rhythms, reckoned from the calendar. No Rack code here.
//
// Two parts. The reckoning: from a civil date, the day of the week, the day
// of the moon, the month of the old English year as Bede gives it, the
// year's place in the cycle of nineteen, and the hours of light at Jarrow.
// The wheels: four rings of steps, one for each of the calendar's cycles,
// with their hits spread evenly, each turned by the cycle above it, and
// read in the manner of the month. There is nothing random in any of it.
#pragma once
#include <string>

namespace bede {

enum Lane { DAY, WEEK, MOON, YEAR, LANES };
const int MAX_STEPS = 30;

// The months, in the order of a year of thirteen. A year of twelve has no
// THRILITHA.
enum MonthId {
	AEFTERRA_GEOLA, SOLMONATH, HRETHMONATH, EOSTURMONATH, THRIMILCE, AERRA_LITHA, THRILITHA,
	AEFTERA_LITHA, WEODMONATH, HALIGMONATH, WINTERFYLLETH, BLOTMONATH, AERRA_GEOLA,
	NUM_MONTHS
};
// The manner the wheels are read in, which the month names.
enum Custom { PLAIN, CALM, TURN_BACK, TURN_ON, THRICE, GROW, CULL, NUM_CUSTOMS };

struct Date {
	int year = 2000, month = 1, day = 1;
};
// A date as a count of days (the Julian day number at noon), and back. A
// date that is not one (the 31st of February) is the day it would run on to.
long dayNumber(Date date);
Date dateOf(long number);
// The days the reckoning is kept to: 1 January 1600 to 31 December 2399.
long firstDay();
long lastDay();

// What the calendar has to say about a day.
struct Day {
	Date date;
	long number = 0;
	int feria = 1;        // the day of the week, 1 Sunday to 7 Saturday
	int moonDay = 1;      // 1 on the day of the new moon
	int moonLength = 30;  // 30, a full moon; 29, a hollow one
	int month = 1;        // 1 to moons
	int moons = 12;       // 12, or 13 in a year with a third Litha
	int monthId = AEFTERRA_GEOLA;
	int year = 2000;      // the number of the January the year begins in or just before
	int golden = 1;       // 1 to 19
	int light = 12;       // the hours of light at Jarrow, 7 to 17
	float lightExact = 12.f;
	int custom = PLAIN;
};
Day reckon(long number);
inline Day reckon(Date date) { return reckon(dayNumber(date)); }

// The day the mean new moon of a lunation falls on, by Greenwich, and the
// lunation a day is in. Lunation 0 is that of 6 January 2000.
long moonBegins(long lunation);
long lunationOf(long number);
// The lunation that is the first month of a year: the first to begin after
// 21 December of the year before.
long yearBegins(int year);
float hoursOfLight(long number);
int customOf(int monthId);

const char* monthName(int monthId);
const char* weekdayName(int feria);
const char* customName(int custom);
const char* laneName(int lane);
std::string roman(int number);

// A wheel: so many steps, so many of them hits, read from so many steps on.
struct Wheel {
	int steps = 1, hits = 0, turn = 0;
};
Wheel wheelFor(const Day& day, int lane);
// Whether a step is a hit, the wheel read plainly. Steps count from nothing.
bool hitAt(const Wheel& wheel, int step);
// How many passes a custom takes to come back to where it began.
int passesOf(const Wheel& wheel, int custom, int lane);
// The wheel as it is read on a pass, in the manner of a custom: MAX_STEPS
// places, the first `steps` of them used.
void readWheel(const Wheel& wheel, int custom, int lane, int pass, bool* bits);

// The day as two levels, 0 to 1: the moon from new to full, and the light
// from midwinter to midsummer.
float moonLight(const Day& day);
float sunLight(const Day& day);

struct Input {
	bool clock[LANES] = {}; // each lane's clock, high or low
	bool reset = false;     // true for the one sample it is asked for
};
struct Output {
	bool gate[LANES] = {};
	bool any = false;  // any lane's gate
	bool meet = false; // two or more at once
};

struct Player {
	struct LaneState {
		Day day;
		Wheel wheel;
		bool bits[MAX_STEPS] = {};
		int at = 0;        // the step the next pulse plays
		int pass = 0;
		int sounding = -1; // the step last played, for the screen
		bool on = false;   // whether that step was a hit
		bool clockWas = false;
		bool pending = false;
		long sinceRise = 1L << 40;
		long period = 0;   // samples between the clock's last two pulses
	};
	LaneState lane[LANES];
	Day wanted;

	Player();
	// The day to play. A wheel takes it up when it is next at its first
	// step, so that no pattern is cut short.
	void setDay(const Day& day);
	// Every wheel takes up the day at once, at its first step.
	void reset();
	void process(const Input& in, float sampleTime, Output& out);

private:
	void adopt(int l);
	void play(int l);
};

} // namespace bede
