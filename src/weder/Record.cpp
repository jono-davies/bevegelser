// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Record.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numeric>

namespace weder {

namespace {
const double PI = 3.14159265358979323846;
inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }

// days from 1 January 1970 (the usual civil reckoning), to be moved to 1772
long civil(int y, int m, int d) {
	y -= m <= 2;
	const long era = (y >= 0 ? y : y - 399) / 400;
	const unsigned yoe = (unsigned) (y - era * 400);
	const unsigned doy = (153u * (unsigned) (m + (m > 2 ? -3 : 9)) + 2u) / 5u + (unsigned) d - 1u;
	const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
	return era * 146097L + (long) doe - 719468L;
}
const long EPOCH = -72318L; // 1 January 1772, counted from 1 January 1970
} // namespace

long dayIndex(int year, int month, int day) { return civil(year, month, day) - EPOCH; }

Date dateOf(long index) {
	long z = index + EPOCH + 719468L;
	const long era = (z >= 0 ? z : z - 146096) / 146097;
	const unsigned doe = (unsigned) (z - era * 146097);
	const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
	const long y = (long) yoe + era * 400;
	const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
	const unsigned mp = (5u * doy + 2u) / 153u;
	Date date;
	date.day = (int) (doy - (153u * mp + 2u) / 5u + 1u);
	date.month = (int) (mp < 10u ? mp + 3u : mp - 9u);
	date.year = (int) (y + (date.month <= 2));
	return date;
}

bool leapYear(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

int dayOfYear(const Date& date) { return (int) (dayIndex(date.year, date.month, date.day) - dayIndex(date.year, 1, 1)) + 1; }

float scatter(uint64_t a, uint64_t b, uint64_t c) {
	uint64_t x = a * 0x9E3779B97F4A7C15ull + b * 0xC2B2AE3D27D4EB4Full + c * 0x165667B19E3779F9ull + 0x27D4EB2F165667C5ull;
	x ^= x >> 30;
	x *= 0xBF58476D1CE4E5B9ull;
	x ^= x >> 27;
	x *= 0x94D049BB133111EBull;
	x ^= x >> 31;
	return (float) (x >> 40) * (1.f / 16777216.f);
}

float bumps(double x, uint64_t seed) {
	const double whole = std::floor(x);
	const float f = (float) (x - whole);
	const uint64_t k = (uint64_t) (int64_t) whole;
	const float a = scatter(k, seed, 1), b = scatter(k + 1, seed, 1);
	return a + (b - a) * f * f * (3.f - 2.f * f);
}

float Record::season(int d) const {
	const double th = 2.0 * PI * (double) (d - 1) / 365.25;
	return seasonFit[0] + seasonFit[1] * (float) std::cos(th) + seasonFit[2] * (float) std::sin(th) + seasonFit[3] * (float) std::cos(2.0 * th) + seasonFit[4] * (float) std::sin(2.0 * th);
}

bool Record::load(const char* path) {
	loaded = false;
	std::FILE* f = std::fopen(path, "rb");
	if (!f)
		return false;
	std::fseek(f, 0, SEEK_END);
	const long size = std::ftell(f);
	std::fseek(f, 0, SEEK_SET);
	std::vector<unsigned char> blob;
	bool ok = size >= 32 && size < (64L << 20);
	if (ok) {
		blob.resize((size_t) size);
		ok = std::fread(blob.data(), 1, (size_t) size, f) == (size_t) size;
	}
	std::fclose(f);
	if (!ok || std::memcmp(blob.data(), "WEDR", 4) != 0)
		return false;
	auto word = [&](size_t at) { return (int32_t) ((uint32_t) blob[at] | (uint32_t) blob[at + 1] << 8 | (uint32_t) blob[at + 2] << 16 | (uint32_t) blob[at + 3] << 24); };
	if (word(4) != 1)
		return false;
	const long meanFirst = word(8), meanCount = word(12), swingFrom = word(16), swingCount = word(20), rainFrom = word(24), rainCount = word(28);
	if (meanFirst != 0 || meanCount < 366 || swingCount < 0 || rainCount < 0 || swingFrom < 0 || rainFrom < 0)
		return false;
	if ((long) blob.size() != 32 + 2 * (meanCount + 2 * swingCount + rainCount))
		return false;
	size_t at = 32;
	auto small = [&]() {
		const int16_t v = (int16_t) ((uint16_t) blob[at] | (uint16_t) blob[at + 1] << 8);
		at += 2;
		return v;
	};
	std::vector<float> means((size_t) meanCount), lows((size_t) swingCount), highs((size_t) swingCount), rains((size_t) rainCount);
	for (float& v : means)
		v = 0.1f * small();
	for (float& v : lows)
		v = 0.1f * small();
	for (float& v : highs)
		v = 0.1f * small();
	for (float& v : rains)
		v = 0.01f * (uint16_t) small();
	return take(means, swingFrom, lows, highs, rainFrom, rains);
}

bool Record::take(const std::vector<float>& means, long swingFrom, const std::vector<float>& lows, const std::vector<float>& highs, long rainFrom, const std::vector<float>& rains) {
	loaded = false;
	if (means.size() < 366 || lows.size() != highs.size())
		return false;
	// the last year that is whole in everything there is
	long whole = (long) means.size();
	if (!lows.empty())
		whole = std::min(whole, swingFrom + (long) lows.size());
	if (!rains.empty())
		whole = std::min(whole, rainFrom + (long) rains.size());
	Date end = dateOf(whole - 1);
	lastYear = (end.month == 12 && end.day == 31) ? end.year : end.year - 1;
	days = dayIndex(lastYear + 1, 1, 1);
	if (days < 366)
		return false;
	swingFirst = lows.empty() ? days : std::min(swingFrom, days);
	rainFirst = rains.empty() ? days : std::min(rainFrom, days);
	const size_t n = (size_t) days;
	mean.assign(means.begin(), means.begin() + (long) n);
	low.assign(n, 0.f);
	high.assign(n, 0.f);
	rain.assign(n, 0.f);
	for (long i = swingFirst; i < days; i++) {
		low[(size_t) i] = lows[(size_t) (i - swingFrom)];
		high[(size_t) i] = highs[(size_t) (i - swingFrom)];
	}
	for (long i = rainFirst; i < days; i++)
		rain[(size_t) i] = rains[(size_t) (i - rainFrom)];
	month.resize(n);
	yearDay.resize(n);
	{
		Date d = dateOf(0);
		int yd = dayOfYear(d);
		static const int LENGTHS[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
		for (size_t i = 0; i < n; i++) {
			month[i] = (unsigned char) d.month;
			yearDay[i] = (unsigned short) yd;
			const int length = LENGTHS[d.month - 1] + (d.month == 2 && leapYear(d.year) ? 1 : 0);
			if (++d.day > length) {
				d.day = 1;
				if (++d.month > 12) {
					d.month = 1;
					d.year++;
					yd = 0;
				}
			}
			yd++;
		}
	}
	reckon();
	loaded = true;
	return true;
}

void Record::reckon() {
	const size_t n = (size_t) days;
	auto at = [&](long i) { return (size_t) wrap(i); };

	// when the sun rises, by the day of the year
	for (int d = 0; d <= 366; d++) {
		const double decl = -23.44 * PI / 180.0 * std::cos(2.0 * PI * ((double) d + 10.0) / 365.25);
		double c = -std::tan((double) LATITUDE * PI / 180.0) * std::tan(decl);
		c = c < -1.0 ? -1.0 : (c > 1.0 ? 1.0 : c);
		sunrise[d] = (float) (0.5 - std::acos(c) / (2.0 * PI));
	}

	// the usual mean of each day of the year: a year's wave and its double, fitted to the whole record
	{
		double sum[5] = {0, 0, 0, 0, 0};
		for (size_t i = 0; i < n; i++) {
			const double th = 2.0 * PI * (double) (yearDay[i] - 1) / 365.25, v = mean[i];
			sum[0] += v;
			sum[1] += v * std::cos(th);
			sum[2] += v * std::sin(th);
			sum[3] += v * std::cos(2.0 * th);
			sum[4] += v * std::sin(2.0 * th);
		}
		seasonFit[0] = (float) (sum[0] / (double) n);
		for (int k = 1; k < 5; k++)
			seasonFit[k] = (float) (2.0 * sum[k] / (double) n);
	}

	// the usual swing of each month, from the years that have one
	{
		double sum[12] = {}, count[12] = {};
		for (long i = swingFirst; i < days; i++) {
			sum[month[(size_t) i] - 1] += high[(size_t) i] - low[(size_t) i];
			count[month[(size_t) i] - 1] += 1.0;
		}
		static const float GUESS[12] = {5.f, 5.6f, 6.9f, 8.f, 8.8f, 8.8f, 8.5f, 8.2f, 7.7f, 6.6f, 5.5f, 4.9f};
		for (int m = 0; m < 12; m++)
			usualSwing[m] = count[m] > 0.0 ? (float) (sum[m] / count[m]) : GUESS[m];
	}

	// Rain for the days that have none on record. Each day gets a mark for
	// how wet it is likely to be: spells that last about a week, a part of its
	// own, a lean toward the wet end of the year, and, where the day's swing
	// is on record, a hint from that (a small swing is cloud). Then the days
	// are put in the order of their marks and given the real rain's own
	// figures in that order, so the rain that is made is spread as the rain
	// on record is.
	if (rainFirst > 0) {
		std::vector<float> real(rain.begin() + rainFirst, rain.end());
		if (real.empty()) {
			// no rain on record at all: the country's usual spread, roughly
			static const float SPREAD[9] = {0.f, 0.05f, 0.2f, 0.5f, 1.1f, 2.f, 3.6f, 9.8f, 30.f};
			real.assign(SPREAD, SPREAD + 9);
		}
		std::sort(real.begin(), real.end());
		const size_t made = (size_t) rainFirst;
		std::vector<float> mark(made);
		for (size_t i = 0; i < made; i++) {
			const float spell = 0.65f * bumps((double) i / 6.0, 21) + 0.35f * bumps((double) i / 2.5, 22);
			const float lean = 0.06f * (float) std::cos(2.0 * PI * ((double) yearDay[i] - 330.0) / 365.25);
			float hint = 0.f;
			if ((long) i >= swingFirst)
				hint = 0.3f * clampf((high[i] - low[i]) / usualSwing[month[i] - 1] - 1.f, -0.6f, 1.f);
			mark[i] = 0.55f * spell + 0.45f * scatter(i, 11) + lean - hint;
		}
		std::vector<uint32_t> order(made);
		std::iota(order.begin(), order.end(), 0u);
		std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return mark[a] < mark[b] || (mark[a] == mark[b] && a < b); });
		for (size_t r = 0; r < made; r++) {
			const double share = made > 1 ? (double) r / (double) (made - 1) : 0.5;
			rain[order[r]] = real[(size_t) (share * (double) (real.size() - 1) + 0.5)];
		}
	}

	// how wet three days are, how unsettled that is, and the spells
	wet.resize(n);
	settled.resize(n);
	std::vector<float> three(n);
	for (size_t i = 0; i < n; i++) {
		three[i] = (std::log1p(rain[at((long) i - 1)]) + std::log1p(rain[i]) + std::log1p(rain[at((long) i + 1)])) / 3.f;
		wet[i] = clampf((three[i] - 0.25f) / 1.5f, 0.f, 1.f);
	}
	{
		bool fair = true;
		// begin from how the record ends, since it is played round
		for (size_t i = n > 60 ? n - 60 : 0; i < n; i++)
			fair = three[i] > UNSETTLED_OVER ? false : (three[i] < SETTLED_UNDER ? true : fair);
		for (size_t i = 0; i < n; i++) {
			fair = three[i] > UNSETTLED_OVER ? false : (three[i] < SETTLED_UNDER ? true : fair);
			settled[i] = fair ? 1 : 0;
		}
	}

	// the swing of the days that have none: the month's usual, a little less in unsettled weather
	for (long i = 0; i < swingFirst; i++) {
		const float swing = usualSwing[month[(size_t) i] - 1] * (1.12f - 0.3f * wet[(size_t) i]);
		low[(size_t) i] = mean[(size_t) i] - 0.5f * swing;
		high[(size_t) i] = mean[(size_t) i] + 0.5f * swing;
	}

	// The glass at noon. High through a settled spell and low through an
	// unsettled one, lower the wetter it is. It looks a day ahead, as a real
	// glass does in its way: it starts down before the rain comes.
	glass.resize(n);
	for (size_t i = 0; i < n; i++) {
		const float ahead = 0.5f * (wet[i] + wet[at((long) i + 1)]);
		float p = 1016.f + 34.f * (0.42f - ahead);
		p -= 0.55f * std::min(rain[i], 25.f) + 0.4f * std::min(rain[at((long) i + 1)], 25.f);
		p += 9.f * (bumps((double) i / 3.0, 31) - 0.5f);
		glass[i] = p;
	}

	// The wind at noon. Its strength: more in unsettled weather, more the
	// faster the glass is moving, more in winter. Where it is from: by how
	// warm the day is for its season, and turning as rain passes.
	west.resize(n);
	south.resize(n);
	for (size_t i = 0; i < n; i++) {
		const double th = 2.0 * PI * ((double) yearDay[i] - 15.0) / 365.25;
		const float winter = 0.5f + 0.5f * (float) std::cos(th), summer = 1.f - winter;
		const float moving = 0.5f * std::fabs(glass[at((long) i + 1)] - glass[at((long) i - 1)]);
		float strength = (0.82f + 0.36f * winter) * (1.f + 3.7f * wet[i]) + 0.2f * moving + 0.09f * std::min(rain[i], 25.f) + 1.6f * (bumps((double) i / 2.0, 32) - 0.5f);
		strength = std::max(0.3f, strength);
		const float warm = clampf((mean[i] - season(yearDay[i])) / 4.f, -2.5f, 2.5f);
		float x = 0.42f, y = 0.2f;                 // the wind the country mostly has, from west-south-west
		x += warm * winter * 1.2f;                 // a mild winter's day from the south-west, a bitter one from the north-east
		y += warm * winter * 0.7f;
		x += warm * summer * -0.85f;               // a hot summer's day from the south and east, a cool one from the north-west
		y += warm * summer * 1.1f;
		x += 1.2f * (bumps((double) i / 3.5, 34) - 0.5f); // and a wander of its own, which the record cannot give
		y += 1.2f * (bumps((double) i / 3.5, 35) - 0.5f);
		const float coming = clampf((rain[at((long) i + 1)] - rain[i]) / 8.f, 0.f, 1.f);
		const float gone = clampf((rain[at((long) i - 1)] - rain[i]) / 8.f, 0.f, 1.f);
		x += -0.2f * coming + 0.6f * gone;         // round to the south ahead of rain, to the north-west behind it
		y += 0.8f * coming - 0.7f * gone;
		float length = std::sqrt(x * x + y * y);
		if (length < 0.25f) {
			// no lean either way: light airs, from where the day's number says
			const float turn = 2.f * (float) PI * scatter(i, 33);
			x = std::cos(turn);
			y = std::sin(turn);
			length = 1.f;
			strength *= 0.5f;
		}
		west[i] = strength * x / length;
		south[i] = strength * y / length;
	}
}

int Record::turnsAYear(long from, long to) const {
	long turns = 0;
	for (long i = from + 1; i < to; i++)
		turns += settled[(size_t) i] != settled[(size_t) (i - 1)];
	return (int) ((double) turns / ((double) (to - from) / 365.25) + 0.5);
}

} // namespace weder
