// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Weder's record: the Met Office's daily figures for England (the mean
// temperature of each day from 1772, the lowest and highest from 1878, the
// rain from 1931), read from the table that tools/build-weder.py packs, and
// what is reckoned from them for every day: where rain is not on record, a
// rain that is made; whether the weather is settled; the glass; the wind.
// No Rack code. Nothing here is left to chance: what is made is worked out
// from the number of the day.
#pragma once
#include <cstdint>
#include <vector>

namespace weder {

const int FIRST_YEAR = 1772;
const float LATITUDE = 52.5f; // degrees north: central England

struct Date {
	int year = FIRST_YEAR, month = 1, day = 1;
};
// A date as a count of days from 1 January 1772, which is 0, and back. A
// date that is not one (the 31st of February) is the day it would run on to.
long dayIndex(int year, int month, int day);
Date dateOf(long index);
bool leapYear(int year);
int dayOfYear(const Date& date); // 1 to 366

// Arithmetic that scatters: the same numbers in give the same number out,
// from 0 up to but not 1, and near numbers in give unlike numbers out.
float scatter(uint64_t a, uint64_t b = 0, uint64_t c = 0);
// Smooth bumps through scattered heights, 0 to 1: `x` counts the knots.
float bumps(double x, uint64_t seed);

// How wet three days are, as the mean of log(1 + mm): over this the weather
// is unsettled, and it stays so until it is under the other.
const float UNSETTLED_OVER = 0.95f, SETTLED_UNDER = 0.55f;

struct Record {
	bool loaded = false;
	long days = 0;       // the days that can be played: 1 January 1772 to the end of lastYear
	int lastYear = FIRST_YEAR;
	long swingFirst = 0; // the first day whose lowest and highest are on record
	long rainFirst = 0;  // and whose rain is

	// For every day that can be played. Where a figure is not on record it is reckoned or made.
	std::vector<float> mean, low, high; // degrees C
	std::vector<float> rain;            // mm
	std::vector<float> wet;             // how unsettled, 0 to 1, from the rain of three days
	std::vector<float> glass;           // mb at noon, reckoned
	std::vector<float> west, south;     // the wind at noon in its two parts, reckoned: strength is their length
	std::vector<unsigned char> settled; // 1 in a settled spell
	std::vector<unsigned char> month;   // 1 to 12
	std::vector<unsigned short> yearDay; // 1 to 366
	float usualSwing[12] = {};          // highest less lowest, by month
	float sunrise[367] = {};            // as a share of the day, by day of the year
	float seasonFit[5] = {};

	// Read the table. False, and nothing loaded, if it is not there or not right.
	bool load(const char* path);
	// The same from figures in hand (for tests): the mean from day 0, the rest from the days given.
	bool take(const std::vector<float>& means, long swingFrom, const std::vector<float>& lows, const std::vector<float>& highs, long rainFrom, const std::vector<float>& rains);

	long wrap(long day) const {
		day %= days;
		return day < 0 ? day + days : day;
	}
	bool hasSwing(long day) const { return wrap(day) >= swingFirst; }
	bool hasRain(long day) const { return wrap(day) >= rainFirst; }
	// The mean a day of the year usually has, over the whole record.
	float season(int dayOfTheYear) const;
	int turnsAYear(long from, long to) const; // how often the weather turns, for tests

private:
	void reckon();
};

} // namespace weder
