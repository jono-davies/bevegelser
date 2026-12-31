// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Weder's record and weather, checked by numbers against the Met Office's
// own figures and against what the manual says of each output.
#include "../src/weder/Record.hpp"
#include "../src/weder/Weather.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>

using namespace weder;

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
static float at(std::vector<float> v, double share) {
	std::sort(v.begin(), v.end());
	return v[(size_t) (share * (double) (v.size() - 1))];
}

static Record R;
static const char* TABLE = "../res/weder/weder.bin";

// a weather at a place, run by hand
struct Rig {
	Weather w;
	Controls c;
	Output o;
	Rig(float rate = 6000.f) {
		w.setRecord(&R);
		w.setRate(rate);
	}
	void at(int year, int month, int day) { c.start = (double) dayIndex(year, month, day); }
	void step() { w.process(c, o); }
};

// ------------------------------------------------------------------ dates

TEST(dates) {
	CHECK_EQ(dayIndex(1772, 1, 1), 0);
	CHECK_EQ(dayIndex(1772, 12, 31), 365); // 1772 was a leap year
	CHECK_EQ(dayIndex(1970, 1, 1), 72318);
	CHECK_EQ(dayIndex(2025, 12, 31) + 1, dayIndex(2026, 1, 1));
	CHECK(leapYear(1772) && !leapYear(1800) && !leapYear(1900) && leapYear(2000) && leapYear(2024) && !leapYear(2025));
	bool round = true;
	for (long i = 0; i < 95000; i++) {
		const Date d = dateOf(i);
		round = round && dayIndex(d.year, d.month, d.day) == i && d.month >= 1 && d.month <= 12 && d.day >= 1 && d.day <= 31;
	}
	check(round, "every day of the record is a date, and the date is that day");
	Date d = dateOf(dayIndex(1987, 10, 15));
	CHECK(d.year == 1987 && d.month == 10 && d.day == 15);
	// the 29th of February in a year without one is the 1st of March
	d = dateOf(dayIndex(1947, 2, 29));
	CHECK(d.month == 3 && d.day == 1);
	d.year = 2024;
	d.month = 12;
	d.day = 31;
	CHECK_EQ(dayOfYear(d), 366);
}

TEST(scattering) {
	bool in = true, same = true;
	double sum = 0.0;
	int low = 0;
	for (uint64_t i = 0; i < 100000; i++) {
		const float v = scatter(i, 7, 3);
		in = in && v >= 0.f && v < 1.f;
		same = same && v == scatter(i, 7, 3);
		sum += v;
		low += v < 0.1f;
	}
	check(in && same, "scattered numbers are from 0 up to 1, and the same each time");
	check(std::fabs(sum / 100000.0 - 0.5) < 0.01 && std::abs(low - 10000) < 400, f("and spread evenly (mean %.3f, %d of 100000 under a tenth)", sum / 100000.0, low));
	CHECK(scatter(1, 2, 3) != scatter(1, 3, 2) && scatter(5) != scatter(6));
	float worst = 0.f;
	for (int i = 0; i < 20000; i++)
		worst = std::max(worst, std::fabs(bumps(i * 0.001 + 0.001, 9) - bumps(i * 0.001, 9)));
	check(worst < 0.002f, f("bumps have no steps (worst %.4f in a thousandth of a knot)", worst));
}

// ------------------------------------------------------------------ the record

TEST(the_table_is_read) {
	CHECK(R.loaded);
	check(R.lastYear >= 2025 && R.days == dayIndex(R.lastYear + 1, 1, 1), f("the record plays to the end of its last whole year (%d)", R.lastYear));
	CHECK_EQ(R.swingFirst, dayIndex(1878, 1, 1));
	CHECK_EQ(R.rainFirst, dayIndex(1931, 1, 1));
	CHECK_NEAR(R.mean[(size_t) dayIndex(1838, 1, 20)], -11.9, 0.01);
	CHECK_NEAR(R.mean[(size_t) dayIndex(2022, 7, 19)], 28.1, 0.01);
	CHECK_NEAR(R.high[(size_t) dayIndex(2022, 7, 19)], 37.3, 0.01);
	CHECK_NEAR(R.rain[(size_t) dayIndex(1986, 8, 25)], 43.23, 0.006);
	CHECK_NEAR(R.rain[(size_t) dayIndex(1987, 10, 15)], 22.47, 0.006);
	CHECK_NEAR(R.mean[0], 3.2, 0.01);
	bool between = true;
	for (long i = R.swingFirst; i < R.days; i++)
		between = between && R.low[(size_t) i] <= R.mean[(size_t) i] + 0.06f && R.mean[(size_t) i] <= R.high[(size_t) i] + 0.06f;
	check(between, "where they are on record, the mean lies between the lowest and the highest");
	CHECK(R.hasSwing(dayIndex(1900, 1, 1)) && !R.hasSwing(dayIndex(1877, 12, 31)) && R.hasRain(dayIndex(1931, 1, 1)) && !R.hasRain(dayIndex(1930, 12, 31)));
	// the usual year
	check(R.season(15) > 2.f && R.season(15) < 5.f && R.season(200) > 14.5f && R.season(200) < 17.5f, f("the usual mean of mid January is %.1f and of mid July %.1f", R.season(15), R.season(200)));
	check(R.usualSwing[0] > 4.f && R.usualSwing[0] < 6.f && R.usualSwing[5] > 8.f && R.usualSwing[5] < 10.f, f("the usual swing of January is %.1f and of June %.1f", R.usualSwing[0], R.usualSwing[5]));
	check(std::fabs(R.sunrise[172] * 24.f - 3.7f) < 0.5f && std::fabs(R.sunrise[355] * 24.f - 8.1f) < 0.5f, f("the sun rises at %.1f h at midsummer and %.1f h at midwinter, by the sun", R.sunrise[172] * 24.f, R.sunrise[355] * 24.f));
}

TEST(a_table_that_is_not_one) {
	Record r;
	CHECK(!r.load("../res/weder/there-is-no-such-file.bin"));
	CHECK(!r.loaded);
	CHECK(!r.load("../res/weder/NOTICE.txt"));
	CHECK(!r.load("test_weder.cpp"));
	// one cut short
	std::FILE* in = std::fopen(TABLE, "rb");
	std::vector<unsigned char> blob(100000);
	const size_t got = in ? std::fread(blob.data(), 1, blob.size(), in) : 0;
	if (in)
		std::fclose(in);
	std::FILE* out = std::fopen("build/weder-short.bin", "wb");
	if (out) {
		std::fwrite(blob.data(), 1, got, out);
		std::fclose(out);
	}
	CHECK(!r.load("build/weder-short.bin"));
	CHECK(!r.loaded);
	// with none loaded, the weather gives nothing and does not fall over
	Weather w;
	w.setRecord(&r);
	w.setRate(48000.f);
	Controls c;
	Output o;
	o.temp = 3.f;
	for (int i = 0; i < 100; i++)
		w.process(c, o);
	CHECK(o.temp == 0.f && o.wind == 0.f && !o.drop && !o.raining);
	Weather none;
	none.process(c, o);
	CHECK(o.temp == 0.f);
}

TEST(figures_in_hand) {
	// a record of two years with no lowest, highest or rain at all
	std::vector<float> means(731, 10.f), nothing;
	Record r;
	CHECK(r.take(means, 0, nothing, nothing, 0, nothing));
	CHECK(r.loaded && r.lastYear == 1773 && r.days == 731);
	bool sane = true;
	for (long i = 0; i < r.days; i++)
		sane = sane && r.low[(size_t) i] < 10.f && r.high[(size_t) i] > 10.f && r.rain[(size_t) i] >= 0.f && r.glass[(size_t) i] > 940.f && r.glass[(size_t) i] < 1050.f;
	check(sane, "a record of the mean alone still has a swing, a rain and a glass made for it");
	std::vector<float> few(100, 10.f);
	CHECK(!r.take(few, 0, nothing, nothing, 0, nothing));
}

TEST(rain_is_made_where_there_is_none_on_record) {
	std::vector<float> real(R.rain.begin() + R.rainFirst, R.rain.end()), made(R.rain.begin(), R.rain.begin() + R.rainFirst);
	for (double share : {0.25, 0.5, 0.75, 0.95, 0.99}) {
		const float a = at(real, share), b = at(made, share);
		check(std::fabs(a - b) < 0.02f + 0.01f * a, f("made rain is spread as the rain on record: at %.0f%% the record has %.2f mm, the made %.2f", share * 100.0, a, b));
	}
	check(at(made, 1.0) == at(real, 1.0), "to its wettest day");
	// and comes in spells as the real does
	const int realTurns = R.turnsAYear(R.rainFirst, R.days), madeEarly = R.turnsAYear(0, R.swingFirst), madeLate = R.turnsAYear(R.swingFirst, R.rainFirst);
	check(realTurns >= 34 && realTurns <= 40, f("the weather on record turns %d times a year", realTurns));
	check(std::abs(madeEarly - realTurns) <= 9 && std::abs(madeLate - realTurns) <= 9, f("and the made weather %d (to 1877) and %d (1878 to 1930)", madeEarly, madeLate));
	long fairReal = 0, fairMade = 0;
	for (long i = 0; i < R.days; i++)
		(i < R.rainFirst ? fairMade : fairReal) += R.settled[(size_t) i];
	const double a = (double) fairReal / (double) (R.days - R.rainFirst), b = (double) fairMade / (double) R.rainFirst;
	check(a > 0.36 && a < 0.5 && std::fabs(a - b) < 0.1, f("settled on %.0f%% of days on record and %.0f%% of made days", a * 100.0, b * 100.0));
	// lag-one likeness of wet days
	auto runs = [&](long from, long to) {
		long both = 0, wet = 0;
		for (long i = from + 1; i < to; i++) {
			wet += R.rain[(size_t) i] > 1.f;
			both += R.rain[(size_t) i] > 1.f && R.rain[(size_t) (i - 1)] > 1.f;
		}
		return (double) both / (double) wet;
	};
	const double keepReal = runs(R.rainFirst, R.days), keepMade = runs(0, R.rainFirst);
	check(std::fabs(keepReal - keepMade) < 0.12, f("a wet day follows a wet day %.0f%% of the time on record, %.0f%% in the made rain", keepReal * 100.0, keepMade * 100.0));
	// where the swing is on record and the rain is not, a small swing leans wet
	long smallWet = 0, small = 0, bigWet = 0, big = 0;
	for (long i = R.swingFirst; i < R.rainFirst; i++) {
		const float s = (R.high[(size_t) i] - R.low[(size_t) i]) / R.usualSwing[R.month[(size_t) i] - 1];
		if (s < 0.6f) {
			small++;
			smallWet += R.rain[(size_t) i] > 1.f;
		}
		if (s > 1.3f) {
			big++;
			bigWet += R.rain[(size_t) i] > 1.f;
		}
	}
	check((double) smallWet / (double) small > (double) bigWet / (double) big + 0.1, f("from 1878 a day of small swing is made wet more often (%.0f%%) than one of wide swing (%.0f%%)", 100.0 * smallWet / small, 100.0 * bigWet / big));
	// the same every time
	Record again;
	CHECK(again.load(TABLE));
	check(again.rain == R.rain && again.glass == R.glass && again.west == R.west && again.settled == R.settled, "read again, what is made is the same to the last figure");
}

TEST(the_swing_before_1878) {
	bool mid = true;
	double sum = 0.0;
	for (long i = 0; i < R.swingFirst; i++) {
		mid = mid && std::fabs(0.5f * (R.low[(size_t) i] + R.high[(size_t) i]) - R.mean[(size_t) i]) < 1e-3f && R.high[(size_t) i] > R.low[(size_t) i] + 2.f;
		sum += R.high[(size_t) i] - R.low[(size_t) i];
	}
	check(mid, "before 1878 the lowest and highest are reckoned either side of the mean on record");
	check(sum / (double) R.swingFirst > 6.f && sum / (double) R.swingFirst < 8.f, f("by a swing like the later years' (%.1f on average)", sum / (double) R.swingFirst));
}

TEST(the_glass) {
	std::vector<float> all(R.glass.begin(), R.glass.end());
	const float p1 = at(all, 0.01), p50 = at(all, 0.5), p99 = at(all, 0.99);
	std::printf("  (the glass: 1%% %.0f, 5%% %.0f, median %.0f, 95%% %.0f, 99%% %.0f, least %.0f, most %.0f mb)\n", p1, at(all, 0.05), p50, at(all, 0.95), p99, at(all, 0.0), at(all, 1.0));
	check(p1 > 975.f && p1 < 1000.f && p50 > 1008.f && p50 < 1020.f && p99 > 1025.f && p99 < 1040.f, "the glass keeps to what a glass in England shows");
	double fair = 0.0, foul = 0.0, nf = 0.0, nu = 0.0, before = 0.0, nb = 0.0;
	for (long i = R.rainFirst + 2; i < R.days - 2; i++) {
		if (R.settled[(size_t) i]) {
			fair += R.glass[(size_t) i];
			nf += 1.0;
		}
		else {
			foul += R.glass[(size_t) i];
			nu += 1.0;
		}
		// two dry days, then a wet one tomorrow
		if (R.rain[(size_t) (i - 1)] < 0.5f && R.rain[(size_t) i] < 0.5f && R.rain[(size_t) (i + 1)] > 4.f) {
			before += R.glass[(size_t) i] - R.glass[(size_t) (i - 1)];
			nb += 1.0;
		}
	}
	check(fair / nf > foul / nu + 10.0, f("high in settled weather (%.0f mb) and low in unsettled (%.0f)", fair / nf, foul / nu));
	check(nb > 100.0 && before / nb < -3.0, f("and on a dry day with rain to come tomorrow it is already falling (%.1f mb on the day, over %.0f such days)", before / nb, nb));
	// the wettest days are the lowest
	CHECK(R.glass[(size_t) dayIndex(1986, 8, 25)] < 995.f);
}

TEST(the_wind) {
	std::vector<float> speed;
	double n = 0.0;
	long fromWest = 0, fromSouth = 0;
	for (long i = 0; i < R.days; i++) {
		speed.push_back(std::sqrt(R.west[(size_t) i] * R.west[(size_t) i] + R.south[(size_t) i] * R.south[(size_t) i]));
		n += 1.0;
		fromWest += R.west[(size_t) i] > 0.f;
		fromSouth += R.south[(size_t) i] > 0.f;
	}
	std::printf("  (the day's wind: 5%% %.1f, 25%% %.1f, median %.1f, 75%% %.1f, 95%% %.1f, 99%% %.1f, most %.1f; from the west half on %.0f%% of days, from the south half on %.0f%%)\n",
		at(speed, 0.05), at(speed, 0.25), at(speed, 0.5), at(speed, 0.75), at(speed, 0.95), at(speed, 0.99), at(speed, 1.0), 100.0 * fromWest / n, 100.0 * fromSouth / n);
	check(std::fabs(at(speed, 0.5) - 3.5f) < 0.5f, f("a middling day's wind is near 3.5 (%.2f)", at(speed, 0.5)));
	check(at(speed, 0.05) > 0.3f && at(speed, 0.05) < 2.f && at(speed, 0.95) > 5.5f && at(speed, 1.0) < 12.f, "from light airs to a gale");
	check((double) fromWest / n > 0.6 && (double) fromWest / n < 0.85, "it is from the west more often than not, as the country's is");
	// by the season and the warmth
	double mildX = 0, mildY = 0, mildN = 0, coldX = 0, coldY = 0, coldN = 0, hotX = 0, hotY = 0, hotN = 0, coolX = 0, coolY = 0, coolN = 0;
	double winterSpeed = 0, winterN = 0, summerSpeed = 0, summerN = 0, fairSpeed = 0, fairN = 0, foulSpeed = 0, foulN = 0;
	for (long i = 0; i < R.days; i++) {
		const int m = R.month[(size_t) i];
		const float warm = R.mean[(size_t) i] - R.season(R.yearDay[(size_t) i]);
		const float x = R.west[(size_t) i] / speed[(size_t) i], y = R.south[(size_t) i] / speed[(size_t) i];
		if (m == 12 || m <= 2) {
			winterSpeed += speed[(size_t) i];
			winterN += 1;
			if (warm > 4.f) { mildX += x; mildY += y; mildN += 1; }
			if (warm < -5.f) { coldX += x; coldY += y; coldN += 1; }
		}
		if (m >= 6 && m <= 8) {
			summerSpeed += speed[(size_t) i];
			summerN += 1;
			if (warm > 4.f) { hotX += x; hotY += y; hotN += 1; }
			if (warm < -3.f) { coolX += x; coolY += y; coolN += 1; }
		}
		if (R.settled[(size_t) i]) { fairSpeed += speed[(size_t) i]; fairN += 1; }
		else { foulSpeed += speed[(size_t) i]; foulN += 1; }
	}
	check(mildX / mildN > 0.5 && mildY / mildN > 0.2, f("a mild winter's day has it from the south-west (west %.2f, south %.2f)", mildX / mildN, mildY / mildN));
	check(coldX / coldN < -0.2 && coldY / coldN < 0.0, f("a bitter one from the north and east (west %.2f, south %.2f)", coldX / coldN, coldY / coldN));
	check(hotX / hotN < 0.2 && hotY / hotN > 0.5, f("a hot summer's day from the south, round to the east (west %.2f, south %.2f)", hotX / hotN, hotY / hotN));
	check(coolX / coolN > 0.5 && coolY / coolN < 0.0, f("a cool one from the north-west (west %.2f, south %.2f)", coolX / coolN, coolY / coolN));
	check(winterSpeed / winterN > 1.15 * summerSpeed / summerN, f("winter is windier (%.2f) than summer (%.2f)", winterSpeed / winterN, summerSpeed / summerN));
	check(foulSpeed / foulN > 1.4 * fairSpeed / fairN, f("and unsettled weather (%.2f) than settled (%.2f)", foulSpeed / foulN, fairSpeed / fairN));
	// round to the south before rain, the north-west after
	double beforeY = 0, beforeN = 0, afterX = 0, afterY = 0, afterN = 0, plainY = 0, plainN = 0;
	for (long i = R.rainFirst + 1; i < R.days - 1; i++) {
		const float x = R.west[(size_t) i] / speed[(size_t) i], y = R.south[(size_t) i] / speed[(size_t) i];
		plainY += y;
		plainN += 1;
		if (R.rain[(size_t) i] < 1.f && R.rain[(size_t) (i + 1)] > 8.f) { beforeY += y; beforeN += 1; }
		if (R.rain[(size_t) i] < 1.f && R.rain[(size_t) (i - 1)] > 8.f) { afterX += x; afterY += y; afterN += 1; }
	}
	check(beforeY / beforeN > plainY / plainN + 0.25, f("it goes round to the south ahead of rain (south %.2f, against %.2f on all days)", beforeY / beforeN, plainY / plainN));
	check(afterY / afterN < plainY / plainN - 0.25 && afterX / afterN > 0.5, f("and to the north-west behind it (west %.2f, south %.2f)", afterX / afterN, afterY / afterN));
	// the storm of October 1987 is a windy day by this reckoning, though no wind is on record
	const size_t storm = (size_t) dayIndex(1987, 10, 15);
	std::printf("  (15 October 1987 is reckoned at %.1f; 25 August 1986 at %.1f)\n", speed[storm], speed[(size_t) dayIndex(1986, 8, 25)]);
	CHECK(speed[storm] > at(speed, 0.9));
}

// ------------------------------------------------------------------ the sky

TEST(the_temperature_through_a_day) {
	Sky sky;
	sky.record = &R;
	const long day = dayIndex(1976, 7, 3);
	const float rise = R.sunrise[R.yearDay[(size_t) day]];
	CHECK_NEAR(sky.temp((double) day + rise), R.low[(size_t) day], 0.02);
	CHECK_NEAR(sky.temp((double) day + AFTERNOON), R.high[(size_t) day], 0.02);
	// coldest at dawn and warmest in the afternoon, on every day; and never a step
	bool held = true;
	float step = 0.f;
	for (long d = dayIndex(1900, 1, 1); d < dayIndex(1903, 1, 1); d++) {
		float least = 99.f, most = -99.f, last = sky.temp((double) d);
		for (int k = 1; k <= 480; k++) {
			const float v = sky.temp((double) d + k / 480.0);
			least = std::min(least, v);
			most = std::max(most, v);
			step = std::max(step, std::fabs(v - last));
			last = v;
		}
		held = held && most <= std::max(R.high[(size_t) d], std::max(R.high[(size_t) d - 1], R.low[(size_t) d + 1])) + 0.01f && least >= std::min(R.low[(size_t) d], std::min(R.low[(size_t) d + 1], R.high[(size_t) d - 1])) - 0.01f;
	}
	check(held, "through three years the curve never leaves the figures on record");
	check(step < 0.25f, f("and has no step in it, midnight included (most in three minutes of a day: %.3f degrees)", step));
	// the record goes round: the last day runs on into the first
	CHECK(std::fabs(sky.temp((double) R.days - 1e-6) - sky.temp(0.0)) < 0.01f);
	CHECK(sky.temp((double) R.days + 3.25) == sky.temp(3.25) && sky.temp(-1.0 + 0.3) == sky.temp((double) R.days - 0.7));
}

TEST(the_volts_are_pressed_in) {
	CHECK_EQ(pressed(5.f), 5.f);
	CHECK_EQ(pressed(1.f), 1.f);
	CHECK_EQ(pressed(9.f), 9.f);
	bool rising = true, in = true;
	for (float v = -60.f; v < 80.f; v += 0.01f) {
		rising = rising && pressed(v + 0.01f) >= pressed(v);
		in = in && pressed(v) >= 0.f && pressed(v) <= 10.f;
	}
	check(rising && in, "0 to 10 V whatever goes in, and never going back on itself");
	CHECK(pressed(0.f / 1.f) > 0.3f && pressed(10.f) < 9.7f && pressed(-1000.f) == 0.f && pressed(1000.f) == 10.f);
	float nan = std::nanf("");
	CHECK(pressed(nan) == 0.f);
}

TEST(rain_through_a_day) {
	Sky sky;
	sky.record = &R;
	// a dry day has none
	long dry = -1, wet = -1;
	for (long d = dayIndex(1976, 6, 1); d < dayIndex(1976, 9, 1) && dry < 0; d++)
		if (R.rain[(size_t) d - 1] < 0.3f && R.rain[(size_t) d] < 0.3f && R.rain[(size_t) d + 1] < 0.3f)
			dry = d;
	CHECK(dry > 0);
	bool none = true;
	for (int k = 0; k < 2000; k++)
		none = none && sky.rain((double) dry + k / 2000.0, 0.5f) == 0.f;
	check(none, "on a day with under half a millimetre, between two more, no rain falls");
	// how much of the day it rains, by how much fell
	double share[4] = {}, count[4] = {};
	static const float EDGE[5] = {0.7f, 1.5f, 4.f, 9.f, 60.f};
	double hardLight = 0, hardHeavy = 0, nLight = 0, nHeavy = 0;
	for (long d = R.rainFirst + 400; d < R.rainFirst + 400 + 3650; d++) {
		const float mm = R.rain[(size_t) d];
		int bin = -1;
		for (int b = 0; b < 4; b++)
			if (mm >= EDGE[b] && mm < EDGE[b + 1])
				bin = b;
		if (bin < 0 || R.high[(size_t) d] > THUNDER_HIGH)
			continue;
		for (int k = 0; k < 200; k++) {
			const float v = sky.rain((double) d + 0.25 + k / 400.0, 0.5f); // about noon, where the day's own figure holds
			share[bin] += v > 0.f;
			count[bin] += 1.0;
			if (v > 0.f && bin == 0) { hardLight += v; nLight += 1; }
			if (v > 0.f && bin == 3) { hardHeavy += v; nHeavy += 1; }
		}
	}
	for (int b = 0; b < 4; b++)
		share[b] /= count[b];
	std::printf("  (it rains for %.0f%%, %.0f%%, %.0f%% and %.0f%% of a day of about 1, 2.5, 6 and 13 mm; when it rains, at %.2f of full on the first and %.2f on the last)\n", share[0] * 100, share[1] * 100, share[2] * 100, share[3] * 100, hardLight / nLight, hardHeavy / nHeavy);
	check(share[0] > 0.08 && share[0] < 0.28, f("a day of about a millimetre rains for about a sixth of it (%.0f%%)", share[0] * 100));
	check(share[3] > 0.6 && share[3] < 0.95, f("a day of 9 mm and over for most of it (%.0f%%)", share[3] * 100));
	CHECK(share[0] < share[1] && share[1] < share[2] && share[2] < share[3]);
	check(hardHeavy / nHeavy > 1.5 * hardLight / nLight, "and harder on the wetter day");
	// 0 to 1, and no steps
	bool in = true;
	float step = 0.f, last = sky.rain((double) R.rainFirst + 500.0, 0.5f);
	wet = dayIndex(1987, 10, 15);
	for (int k = 1; k < 40000; k++) {
		const float v = sky.rain((double) wet - 1.0 + k / 10000.0, 0.5f);
		in = in && v >= 0.f && v <= 1.f;
		if (k > 1)
			step = std::max(step, std::fabs(v - last));
		last = v;
	}
	check(in && step < 0.12f, f("how hard it rains is from 0 to 1 and comes and goes without a step (most in a ten-thousandth of a day: %.3f)", step));
	// STORM
	CHECK_EQ(rainScale(0.f), 0.f);
	CHECK_EQ(rainScale(0.5f), 1.f);
	CHECK_EQ(rainScale(1.f), 4.f);
	bool noneAtAll = true;
	for (int k = 0; k < 4000; k++)
		noneAtAll = noneAtAll && sky.rain((double) wet - 2.0 + k / 1000.0, 0.f) == 0.f;
	check(noneAtAll, "with STORM at dry there is no rain even in October 1987");
	double asRecorded = 0, heavy = 0;
	for (long d = R.rainFirst; d < R.rainFirst + 365; d++)
		for (int k = 0; k < 50; k++) {
			asRecorded += sky.rain((double) d + k / 50.0, 0.5f) > 0.f;
			heavy += sky.rain((double) d + k / 50.0, 1.f) > 0.f;
		}
	check(heavy > 1.4 * asRecorded, f("at heavy it rains more of the time (%.0f%% of 1931, against %.0f%% as recorded)", heavy / 182.5, asRecorded / 182.5));
}

TEST(the_light) {
	Sky sky;
	sky.record = &R;
	const long june = dayIndex(1976, 6, 21), december = dayIndex(1976, 12, 21);
	CHECK(sky.sun((double) june) == 0.f && sky.sun((double) december + 0.3) == 0.f);
	CHECK_NEAR(sky.sun((double) june + 0.5), 1.0, 0.01);
	check(sky.sun((double) december + 0.5) > 0.2f && sky.sun((double) december + 0.5) < 0.35f, f("the midwinter noon sun is low (%.2f of midsummer's)", sky.sun((double) december + 0.5)));
	// day length
	int lit = 0;
	for (int k = 0; k < 1440; k++)
		lit += sky.sun((double) june + k / 1440.0) > 0.f;
	check(std::abs(lit - 1005) < 30, f("midsummer's day is %.1f hours long", lit / 60.0));
	bool in = true;
	double fair = 0, foul = 0, nf = 0, nu = 0;
	for (long d = R.rainFirst; d < R.rainFirst + 3650; d++) {
		const float v = sky.light((double) d + 0.5, 0.5f);
		in = in && v >= 0.f && v <= 1.f && sky.light((double) d + 0.02, 0.5f) == 0.f;
		if (R.month[(size_t) d] >= 5 && R.month[(size_t) d] <= 8) {
			if (R.settled[(size_t) d]) { fair += v; nf += 1; }
			else { foul += v; nu += 1; }
		}
	}
	check(in, "the light is from 0 to 1, and nothing at night");
	check(fair / nf > 1.25 * foul / nu, f("a settled summer noon is brighter (%.2f) than an unsettled one (%.2f)", fair / nf, foul / nu));
}

TEST(gusts) {
	Sky sky;
	sky.record = &R;
	const long day = dayIndex(1947, 3, 16);
	for (float seconds : {0.1f, 4.f, 60.f, 600.f}) {
		double sum = 0, square = 0;
		float least = 9.f, most = -9.f, step = 0.f, last = 0.f;
		const int N = 200000;
		for (int k = 0; k < N; k++) {
			const float v = sky.gust((double) day + 3.0 * k / N, seconds, 0);
			sum += v;
			square += v * v;
			least = std::min(least, v);
			most = std::max(most, v);
			if (k)
				step = std::max(step, std::fabs(v - last));
			last = v;
		}
		const double mean = sum / N, deviation = std::sqrt(square / N - mean * mean);
		std::printf("  (gusts with a day of %g s: mean %.2f, deviation %.2f, from %.2f to %.2f)\n", seconds, mean, deviation, least, most);
		check(std::fabs(mean) < 0.5 && deviation > 0.3 && deviation < 0.9 && least > -3.f && most < 3.f, f("gusts with a day of %g s lie about nothing, as far one way as the other", seconds));
		// no step, midnight included: the finest bump is a quarter of a second, a step of the sum is a small part of that
		const float finest = std::min(0.25f / seconds, 1.f / 8.f); // of a day
		check(step < 4.f * (3.f / N) / finest + 0.005f, f("and have no step in them at a day of %g s (most %.4f)", seconds, step));
	}
	// the same each time, and the turning is not the speed
	CHECK(sky.gust((double) day + 0.37, 4.f, 0) == sky.gust((double) day + 0.37, 4.f, 0));
	CHECK(sky.gust((double) day + 0.37, 4.f, 0) != sky.gust((double) day + 0.37, 4.f, 1));
	// rough at every scale: each band of quickness, twice the last, holds a like share less
	const float seconds = 600.f;
	const int N = 1 << 17; // over one day: 4.6 ms a step
	std::vector<float> v((size_t) N);
	for (int k = 0; k < N; k++)
		v[(size_t) k] = sky.gust((double) day + (double) k / N, seconds, 0);
	// the change over a lag, squared and averaged: grows with the lag where there is roughness at that scale
	double lagged[8];
	for (int j = 0; j < 8; j++) {
		const int lag = (int) (0.125 * (1 << j) / (seconds / N) + 0.5); // 0.125 s, 0.25 s ... 16 s
		double s = 0;
		for (int k = 0; k + lag < N; k++)
			s += (v[(size_t) (k + lag)] - v[(size_t) k]) * (v[(size_t) (k + lag)] - v[(size_t) k]);
		lagged[j] = s / (N - lag);
	}
	bool grows = true;
	for (int j = 2; j < 8; j++)
		grows = grows && lagged[j] > 1.15 * lagged[j - 1] && lagged[j] < 3.2 * lagged[j - 1];
	std::printf("  (the gusts' change over 0.125 s to 16 s, squared: %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f)\n", lagged[0], lagged[1], lagged[2], lagged[3], lagged[4], lagged[5], lagged[6], lagged[7]);
	check(grows, "the gusts are rough at every scale from a quarter of a second to sixteen, a steady step more at each doubling");
}

TEST(thundery_days) {
	Sky sky;
	sky.record = &R;
	long days = 0, most = 0, least = 999, summer = 0;
	for (int year = 1931; year <= R.lastYear; year++) {
		long n = 0;
		for (long d = dayIndex(year, 1, 1); d < dayIndex(year + 1, 1, 1); d++)
			if (sky.thundery(d, 0.5f)) {
				n++;
				summer += R.month[(size_t) d] >= 6 && R.month[(size_t) d] <= 8;
			}
		days += n;
		most = std::max(most, n);
		least = std::min(least, n);
	}
	const double aYear = (double) days / (double) (R.lastYear - 1930);
	check(aYear > 8.5 && aYear < 11.5 && least >= 1, f("as recorded there are %.1f thundery days a year from 1931, %ld in the least year and %ld in the most", aYear, least, most));
	check((double) summer / (double) days > 0.6, f("%.0f%% of them in June, July and August", 100.0 * summer / days));
	long heavy = 0, dry = 0;
	for (long d = dayIndex(1931, 1, 1); d < R.days; d++) {
		heavy += sky.thundery(d, 1.f);
		dry += sky.thundery(d, 0.f);
	}
	check(dry == 0 && heavy > 4 * days, f("none with STORM at dry, and %.0f a year at heavy", (double) heavy / (double) (R.lastYear - 1930)));
	bool hours = true;
	for (long d = 0; d < 5000; d++)
		hours = hours && sky.stormHour(d) >= 0.55f && sky.stormHour(d) <= 0.85f;
	check(hours, "the storm is overhead between one in the afternoon and eight at night");
}

// ------------------------------------------------------------------ moving through it

TEST(time_goes_at_the_length_of_the_day) {
	for (float rate : {6000.f, 44100.f, 48000.f, 96000.f, 192000.f}) {
		Rig g(rate);
		g.at(1947, 1, 1);
		g.c.dayLength = 2.f;
		g.c.gust = 0.f;
		int news = 0;
		long first = -1, second = -1;
		const long N = (long) (rate * 5.f);
		for (long i = 0; i < N; i++) {
			g.step();
			if (g.o.newDay) {
				news++;
				if (first < 0)
					first = i;
				else if (second < 0)
					second = i;
			}
		}
		check(news == 2 && std::labs(first - (long) (2.f * rate)) < (long) (rate / 500.f) && std::labs(second - first - (long) (2.f * rate)) < (long) (rate / 500.f), f("at %g Hz a day of 2 s is 2 s long (NEW DAY at %.4f s and %.4f s)", rate, first / rate, second / rate));
		check(std::fabs(g.w.pos - 2.5) < 0.002, f("and after 5 s it is 2.5 days on (%.4f)", g.w.pos));
	}
	CHECK_NEAR(dayLengthOf(0.f), 0.1, 1e-6);
	CHECK_NEAR(dayLengthOf(1.f), 600.0, 1e-3);
	CHECK_NEAR(dayLengthOf(0.424f), 4.0, 0.02);
}

TEST(run_and_reset_and_span) {
	Rig g;
	g.at(1947, 2, 1);
	g.c.dayLength = 0.5f;
	for (int i = 0; i < 6000; i++)
		g.step();
	CHECK_NEAR(g.w.pos, 2.0, 0.001);
	g.c.run = false;
	const float held = g.o.temp;
	bool still = true, quiet = true;
	for (int i = 0; i < 6000; i++) {
		g.step();
		still = still && g.o.temp == held;
		quiet = quiet && !g.o.newDay && !g.o.change;
	}
	check(still && quiet && std::fabs(g.w.pos - 2.0) < 0.001, "with RUN off the weather stands where it is");
	g.c.run = true;
	g.w.reset();
	g.step();
	check(g.w.pos < 0.001 && std::fabs(g.o.time - (double) dayIndex(1947, 2, 1)) < 0.001, "RESET goes back to the place");
	// SPAN: three days, over and over
	g.c.span = 3;
	g.w.reset();
	g.step();
	check(g.o.newDay, "and a new day begins there");
	std::vector<float> first, second;
	int news = 0;
	for (int i = 0; i < 18000; i++) {
		g.step();
		(i < 9000 ? first : second).push_back(g.o.temp);
		news += g.o.newDay;
	}
	check(g.w.pos < 3.0 && std::fabs(g.o.time - ((double) dayIndex(1947, 2, 1) + g.w.pos)) < 1e-6, "with SPAN at three days it never gets past them");
	float worst = 0.f;
	for (size_t i = 10; i < 8990; i++)
		worst = std::max(worst, std::fabs(first[i] - second[i + 0]));
	check(worst < 0.05f, f("and the second time round is the first again (worst difference %.4f V)", worst));
	check(news == 6, f("NEW DAY fires for every midnight, the one it goes back at too (%d in six days)", news));
	// a span of one day still has its midnights
	g.c.span = 1;
	g.w.reset();
	g.step();
	news = 0;
	for (int i = 0; i < 9000; i++) {
		g.step();
		news += g.o.newDay;
	}
	CHECK_EQ(news, 3);
}

TEST(the_record_goes_round) {
	Rig g;
	g.c.start = (double) R.days - 1.5;
	g.c.dayLength = 0.2f;
	bool sane = true, back = false;
	float step = 0.f, last = 0.f;
	for (int i = 0; i < 6000; i++) {
		g.step();
		sane = sane && g.o.temp >= 0.f && g.o.temp <= 10.f && g.o.time >= 0.0 && g.o.time < (double) R.days;
		back = back || g.o.time < 10.0;
		if (i)
			step = std::max(step, std::fabs(g.o.temp - last));
		last = g.o.temp;
	}
	check(sane && back, "past the last day of the record comes 1 January 1772");
	check(step < 0.2f, f("with no step in the temperature there (%.3f V)", step));
	// with SPAN at never, the count of days gone wraps at the record's length
	Rig h;
	h.c.dayLength = 0.1f;
	h.w.pos = (double) R.days - 0.5;
	for (int i = 0; i < 600; i++)
		h.step();
	CHECK(h.w.pos < 1.0);
	// a place given out of all reason
	Rig bad;
	bad.c.start = -1e7;
	bad.step();
	CHECK(bad.o.time >= 0.0 && bad.o.time < (double) R.days);
	bad.c.start = std::nan("");
	bad.step();
	CHECK(bad.o.time >= 0.0 && bad.o.time < (double) R.days && bad.o.temp == bad.o.temp);
}

TEST(the_slow_outputs) {
	// run the hot days of July 2022 and the cold of January 1838
	Rig g;
	g.at(2022, 7, 17);
	g.c.dayLength = 1.f;
	float most = 0.f;
	for (int i = 0; i < 6000 * 4; i++) {
		g.step();
		most = std::max(most, g.o.temp);
	}
	check(most > 9.6f && most <= 10.f, f("the hottest day on record presses TEMP in near 10 V (%.2f)", most));
	g.at(1838, 1, 18);
	g.w.reset();
	float least = 10.f;
	bool frost = true;
	for (int i = 0; i < 6000 * 4; i++) {
		g.step();
		least = std::min(least, g.o.temp);
		frost = frost && g.o.frost == (g.o.degrees < 0.f);
	}
	check(least < 0.4f && least >= 0.f, f("and the coldest near 0 V (%.2f)", least));
	check(frost, "FROST is high under freezing and not otherwise");
	// a degree is the same step of voltage across the middle
	CHECK_NEAR(pressed(10.f * (11.5f - TEMP_LOW) / (TEMP_HIGH - TEMP_LOW)), 5.0, 1e-4);
	// over a year: the spread of each
	Rig y(1000.f);
	y.at(1962, 3, 1);
	y.c.dayLength = 0.5f;
	std::vector<float> temp, glass, light, wind, west, south;
	int frosts = 0, changes = 0, news = 0, gales = 0, galeDays = 0;
	bool wasFrost = false, wasGale = false, galeToday = false, in = true;
	for (long i = 0; i < 500L * 365; i++) {
		y.step();
		in = in && y.o.temp >= 0.f && y.o.temp <= 10.f && y.o.glass >= 0.f && y.o.glass <= 10.f && y.o.light >= 0.f && y.o.light <= 10.f && y.o.wind >= 0.f && y.o.wind <= 10.f && std::fabs(y.o.west) <= 5.f && std::fabs(y.o.south) <= 5.f && y.o.thunder >= 0.f && y.o.thunder <= 10.f;
		if (i % 25 == 0) {
			temp.push_back(y.o.temp);
			glass.push_back(y.o.glass);
			light.push_back(y.o.light);
			wind.push_back(y.o.wind);
			west.push_back(y.o.west);
			south.push_back(y.o.south);
		}
		frosts += y.o.frost && !wasFrost;
		wasFrost = y.o.frost;
		changes += y.o.change;
		gales += y.o.gale && !wasGale;
		wasGale = y.o.gale;
		galeToday = galeToday || y.o.gale;
		if (y.o.newDay) {
			news++;
			galeDays += galeToday;
			galeToday = false;
		}
	}
	check(in, "over a year every voltage keeps to its range");
	std::printf("  (a year from March 1962, day 0.5 s: TEMP %.1f to %.1f V, median %.1f; GLASS %.1f to %.1f, median %.1f; LIGHT to %.1f; WIND median %.1f, 95%% %.1f, most %.1f; WEST %.1f to %.1f; SOUTH %.1f to %.1f)\n",
		at(temp, 0), at(temp, 1), at(temp, 0.5), at(glass, 0), at(glass, 1), at(glass, 0.5), at(light, 1), at(wind, 0.5), at(wind, 0.95), at(wind, 1), at(west, 0), at(west, 1), at(south, 0), at(south, 1));
	std::printf("  (in that year: %d frosts, %d turns of the weather, %d gales on %d days, %d midnights)\n", frosts, changes, gales, galeDays, news);
	check(at(temp, 0) < 1.2f && at(temp, 1) > 7.5f, "TEMP uses most of its range over a year with the winter of 1963 in it");
	check(at(glass, 0) < 2.f && at(glass, 1) > 8.f && std::fabs(at(glass, 0.5) - 6.f) < 1.5f, "GLASS uses most of its range");
	check(at(light, 1) > 8.f && at(light, 0.3) == 0.f, "LIGHT is dark at night and bright on a clear summer noon");
	check(at(west, 0) < -1.5f && at(west, 1) > 3.f && at(south, 0) < -1.5f && at(south, 1) > 2.5f, "WEST and SOUTH go both ways");
	CHECK_EQ(news, 365);
	check(frosts > 40 && frosts < 140, "a year with that winter in it has many frosts");
	check(std::abs(changes - R.turnsAYear(dayIndex(1962, 3, 1), dayIndex(1963, 3, 1))) <= 1, f("CHANGE fires once for each turn of the weather (%d)", changes));
	check(galeDays >= 5 && galeDays <= 110, f("GALE is high on some tens of days in a year (%d)", galeDays));
}

TEST(gales_by_the_year) {
	for (float seconds : {0.5f, 4.f, 30.f}) {
		int days[3] = {0, 0, 0};
		static const int YEARS[3] = {1800, 1921, 1990};
		for (int k = 0; k < 3; k++) {
			Rig g(1000.f);
			g.at(YEARS[k], 1, 1);
			g.c.dayLength = seconds;
			bool today = false;
			for (long i = 0; i < (long) (1000.f * seconds) * 365; i++) {
				g.step();
				today = today || g.o.gale;
				if (g.o.newDay) {
					days[k] += today;
					today = false;
				}
			}
		}
		std::printf("  (days with a gale, a day lasting %g s: %d in 1800, %d in 1921, %d in 1990)\n", seconds, days[0], days[1], days[2]);
		for (int k = 0; k < 3; k++)
			check(days[k] >= 8 && days[k] <= 90, f("some tens of days in %d have a gale, at %g s a day (%d)", YEARS[k], seconds, days[k]));
	}
}

TEST(change_turns_at_an_hour_of_its_own) {
	Rig g(1000.f);
	g.at(1950, 1, 1);
	g.c.dayLength = 0.25f;
	g.c.gust = 0.f;
	std::vector<float> hours;
	bool agrees = true, was = true;
	for (long i = 0; i < 250L * 730; i++) {
		g.step();
		if (g.o.change) {
			hours.push_back((float) (g.o.time - std::floor(g.o.time)));
			agrees = agrees && g.o.fair != was;
		}
		else if (i > 0)
			agrees = agrees && g.o.fair == was;
		was = g.o.fair;
	}
	check(agrees, "CHANGE fires when settled becomes unsettled or the other way, and at no other time");
	check(hours.size() > 50 && at(hours, 0.1) < 0.2f && at(hours, 0.9) > 0.65f, f("at all hours of the day (%zu turns in two years, a tenth of them before %.0f h and a tenth after %.0f h)", hours.size(), 24 * at(hours, 0.1), 24 * at(hours, 0.9)));
}

struct Count {
	int drops = 0, flashes = 0, rainingSamples = 0, dropsDry = 0;
	std::vector<long> dropAt, flashAt;
	std::vector<float> flashFar;
	float thunderMost = 0.f;
	long thunderFirst = -1;
};
static Count run(Rig& g, long samples) {
	Count n;
	for (long i = 0; i < samples; i++) {
		g.step();
		if (g.o.drop) {
			n.drops++;
			n.dropAt.push_back(i);
			n.dropsDry += !g.o.raining;
		}
		if (g.o.flash) {
			n.flashes++;
			n.flashAt.push_back(i);
			n.flashFar.push_back(g.o.far);
		}
		n.rainingSamples += g.o.raining;
		if (g.o.thunder > 0.5f && n.thunderFirst < 0)
			n.thunderFirst = i;
		n.thunderMost = std::max(n.thunderMost, g.o.thunder);
	}
	return n;
}

TEST(drops) {
	// a wet day at several lengths: drops come while it rains, between one and thirty a second
	for (float seconds : {0.5f, 4.f, 30.f, 120.f}) {
		Rig g;
		g.at(1987, 10, 15);
		g.c.dayLength = seconds;
		const Count n = run(g, (long) (6000.f * seconds));
		const double wetSeconds = n.rainingSamples / 6000.0, aSecond = n.drops / wetSeconds;
		std::printf("  (15 October 1987 at %g s a day: raining for %.0f%% of it, %d drops, %.1f a second while it rains)\n", seconds, 100.0 * wetSeconds / seconds, n.drops, aSecond);
		check(n.dropsDry == 0, "no drop falls when it is not raining");
		check(aSecond > 3.0 && aSecond <= 31.0, f("a wet day at %g s a day drops between drizzle and downpour (%.1f a second)", seconds, aSecond));
		long nearest = 1 << 30;
		for (size_t k = 1; k < n.dropAt.size(); k++)
			nearest = std::min(nearest, n.dropAt[k] - n.dropAt[k - 1]);
		check(n.drops < 2 || nearest >= 6, f("and no two closer than a millisecond (nearest %.1f ms)", nearest / 6.0));
	}
	// drizzle is slow
	Rig d;
	d.c.dayLength = 60.f;
	long light = -1;
	for (long day = R.rainFirst; day < R.rainFirst + 2000 && light < 0; day++)
		if (R.rain[(size_t) day] > 0.7f && R.rain[(size_t) day] < 1.1f && R.rain[(size_t) day - 1] > 0.6f && R.rain[(size_t) day + 1] > 0.6f && R.rain[(size_t) day + 1] < 1.2f && R.rain[(size_t) day - 1] < 1.2f && R.high[(size_t) day] < 18.f)
			light = day;
	CHECK(light > 0);
	d.c.start = (double) light;
	const Count few = run(d, 6000L * 60);
	const double rate = few.rainingSamples ? few.drops / (few.rainingSamples / 6000.0) : 0.0;
	check(few.rainingSamples > 0 && rate > 0.7 && rate < 9.0, f("a day of a millimetre drips (%.1f a second for the %.0f%% of the day it rains)", rate, few.rainingSamples / 3600.0));
	// the same at the same length, another at another
	Rig a, b, c;
	a.at(1987, 10, 15);
	b.at(1987, 10, 15);
	c.at(1987, 10, 15);
	a.c.dayLength = b.c.dayLength = 8.f;
	c.c.dayLength = 9.f;
	const Count na = run(a, 48000), nb = run(b, 48000), nc = run(c, 54000);
	check(na.drops > 50 && na.dropAt == nb.dropAt, "the same day at the same length has the same drops, to the sample");
	check(nc.dropAt != na.dropAt, "at another length it has others");
	// dry
	Rig dry;
	dry.at(1987, 10, 15);
	dry.c.dayLength = 4.f;
	dry.c.storm = 0.f;
	const Count none = run(dry, 24000);
	check(none.drops == 0 && none.rainingSamples == 0 && none.flashes == 0, "with STORM at dry there is no drop, no rain and no flash");
}

TEST(thunder) {
	Sky sky;
	sky.record = &R;
	long day = -1, plain = -1;
	for (long d = dayIndex(1975, 6, 1); d < dayIndex(1976, 1, 1) && day < 0; d++)
		if (sky.thundery(d, 0.5f) && !sky.thundery(d - 1, 0.5f) && !sky.thundery(d + 1, 0.5f))
			day = d;
	for (long d = dayIndex(1975, 6, 1); d < dayIndex(1976, 1, 1) && plain < 0; d++)
		if (!sky.thundery(d, 0.5f) && !sky.thundery(d - 1, 0.5f) && !sky.thundery(d + 1, 0.5f) && R.rain[(size_t) d] > 3.f)
			plain = d;
	CHECK(day > 0 && plain > 0);
	for (float seconds : {1.f, 4.f, 60.f, 600.f}) {
		Rig g;
		g.c.start = (double) day;
		g.c.dayLength = seconds;
		Count n = run(g, (long) (6000.f * seconds) - 2);
		g.c.run = false; // the day is over: stand still and let the thunder die
		const Count after = run(g, 6000L * 8);
		n.thunderMost = std::max(n.thunderMost, after.thunderMost);
		if (n.thunderFirst < 0 && after.thunderFirst >= 0)
			n.thunderFirst = (long) (6000.f * seconds) - 2 + after.thunderFirst;
		const float hour = sky.stormHour(day);
		bool inTheStorm = true;
		for (long at : n.flashAt)
			inTheStorm = inTheStorm && std::fabs(at / (6000.f * seconds) - hour) < 0.061f;
		std::printf("  (a thundery day at %g s: %d flashes, thunder to %.1f V, first heard %.2f s after the first flash)\n", seconds, n.flashes, n.thunderMost, (n.thunderFirst - n.flashAt[0]) / 6000.0);
		check(n.flashes >= 3 && n.flashes <= STRIKES_MOST && inTheStorm, f("a thundery day at %g s a day has its flashes while the storm is overhead (%d)", seconds, n.flashes));
		check(n.thunderFirst > n.flashAt[0] + 600 && n.thunderFirst < n.flashAt[0] + 6000 * 3, "the thunder comes after the flash, as it does");
		check(n.thunderMost > 3.f && n.thunderMost <= 10.f, "and is a rumble of some volts");
		check(after.flashes == 0 && g.o.thunder < 0.05f, "which has died away by eight seconds after the day");
	}
	Rig g;
	g.c.start = (double) plain;
	g.c.dayLength = 4.f;
	const Count n = run(g, 24000);
	check(n.flashes == 0 && n.thunderMost == 0.f, "a day that is only wet has neither");
	// rain while the storm is overhead
	const float overhead = sky.rain((double) day + sky.stormHour(day), 0.5f);
	check(overhead > 0.9f, f("it pours while the storm is overhead (%.2f of full)", overhead));
	// more flashes on a longer day, the same ones each time
	Rig a, b;
	a.c.start = b.c.start = (double) day;
	a.c.dayLength = b.c.dayLength = 120.f;
	const Count na = run(a, 6000L * 120), nb = run(b, 6000L * 120);
	check(na.flashes > 3 && na.flashAt == nb.flashAt, f("a day of two minutes has more (%d), the same each time", na.flashes));
}

TEST(a_true_day) {
	// a day can be as long as a day
	for (float rate : {6000.f, 48000.f}) {
		Rig g(rate);
		g.at(1947, 1, 1);
		g.c.dayLength = 86400.f;
		const long N = (long) (rate * 120.f);
		for (long i = 0; i < N; i++)
			g.step();
		check(std::fabs(g.w.pos * 86400.0 / 120.0 - 1.0) < 0.002, f("at %g Hz a day of 24 hours goes by at its pace (%.3f s of it in 120 s)", rate, g.w.pos * 86400.0));
		Rig h(rate);
		h.at(1947, 1, 1);
		h.c.dayLength = 400000.f;
		for (long i = 0; i < N; i++)
			h.step();
		check(std::fabs(h.w.pos - g.w.pos) < 1e-9, "and no day is longer than that");
	}
	// its storm has its flashes, each some way off, and its drops are still a few a second
	Sky sky;
	sky.record = &R;
	long day = -1;
	for (long d = dayIndex(1975, 6, 1); d < dayIndex(1976, 1, 1) && day < 0; d++)
		if (sky.thundery(d, 0.5f) && !sky.thundery(d - 1, 0.5f) && !sky.thundery(d + 1, 0.5f))
			day = d;
	CHECK(day > 0);
	const float rate = 1000.f;
	Rig g(rate);
	g.c.start = (double) day;
	g.c.dayLength = 86400.f;
	g.step();
	g.w.pos = (double) sky.stormHour(day) - 0.07;
	const Count n = run(g, (long) (rate * 86400.f * 0.14f));
	bool somewhere = n.flashFar.size() > 0, apart = false;
	for (float far : n.flashFar) {
		somewhere = somewhere && far >= 0.f && far <= 1.f;
		apart = apart || far != n.flashFar[0];
	}
	const float seconds = (float) n.rainingSamples / rate;
	std::printf("  (a thundery day at 24 hours: %d flashes, thunder to %.1f V, %d drops in %.0f s of rain)\n", n.flashes, n.thunderMost, n.drops, seconds);
	check(n.flashes >= 3 && n.flashes <= STRIKES_MOST && n.thunderMost > 3.f, f("a thundery day of 24 hours has its flashes and its thunder (%d)", n.flashes));
	check(somewhere && apart, "each stroke is some way off, 0 to 1, and not all the same way");
	check(seconds > 60.f && n.drops >= (int) (0.5f * DROPS_LEAST * seconds) && n.drops <= (int) (1.05f * DROPS_MOST * seconds), f("and its rain has between one drop and thirty a second (%.1f)", n.drops / std::max(1.f, seconds)));
	// and on a short day too
	Rig q;
	q.c.start = (double) day;
	q.c.dayLength = 4.f;
	const Count m = run(q, 6000L * 4);
	bool ranged = m.flashFar.size() > 0;
	for (float far : m.flashFar)
		ranged = ranged && far >= 0.f && far <= 1.f;
	check(ranged, "a stroke's distance is given on a day of 4 s as well");
}

TEST(gusts_and_storm_on_the_wind) {
	auto spread = [&](float gust, float storm, float& mean) {
		Rig g(1000.f);
		g.at(1990, 1, 20);
		g.c.dayLength = 2.f;
		g.c.gust = gust;
		g.c.storm = storm;
		double sum = 0, square = 0;
		const long N = 2000L * 90;
		// against the same wind with no gusts
		Rig calm(1000.f);
		calm.at(1990, 1, 20);
		calm.c.dayLength = 2.f;
		calm.c.gust = 0.f;
		calm.c.storm = storm;
		for (long i = 0; i < N; i++) {
			g.step();
			calm.step();
			const float d = g.o.speed - calm.o.speed;
			sum += g.o.speed;
			square += d * d;
		}
		mean = (float) (sum / N);
		return (float) std::sqrt(square / N);
	};
	float m0, m1, m2, ms, mh;
	const float none = spread(0.f, 0.5f, m0), natural = spread(0.5f, 0.5f, m1), twice = spread(1.f, 0.5f, m2);
	spread(0.f, 0.f, ms);
	spread(0.f, 1.f, mh);
	std::printf("  (ninety days from January 1990: mean wind %.2f, %.2f with gusts at natural, %.2f at twice; gusts about it %.2f at natural, %.2f at twice; mean %.2f with STORM at dry, %.2f at heavy)\n", m0, m1, m2, natural, twice, ms, mh);
	check(none == 0.f, "with GUST at none the wind is the day's alone");
	check(natural > 0.15f * m0 && natural < 0.55f * m0, f("at natural the gusts are a good part of the wind (%.0f%%)", 100.f * natural / m0));
	check(std::fabs(twice / natural - 2.f) < 0.3f, f("and at the top twice that (%.2f times)", twice / natural));
	check(std::fabs(m1 - m0) < 0.15f * m0, "gusts leave the mean wind about where it was");
	check(mh > 1.6f * ms && std::fabs(ms / m0 - 0.6f) < 0.03f && std::fabs(mh / m0 - 1.4f) < 0.05f, "STORM takes the wind from six tenths to fourteen tenths of what is reckoned");
	// the turning: WEST and SOUTH wander with gusts, and the speed is their length
	Rig g(1000.f);
	g.at(1990, 1, 20);
	g.c.dayLength = 20.f;
	bool length = true;
	for (long i = 0; i < 40000; i++) {
		g.step();
		const float l = std::sqrt(g.o.west * g.o.west + g.o.south * g.o.south) / 0.75f;
		const float bearing = std::atan2(-g.o.west, -g.o.south) * 57.29578f;
		if (g.o.speed < 5.f && g.o.speed > 0.05f)
			length = length && std::fabs(l - g.o.speed) < 0.05f && std::fabs(std::remainder(bearing - g.o.from, 360.f)) < 3.f;
	}
	check(length, "WEST and SOUTH are the wind in its two parts, and the screen's bearing is where it is from");
	CHECK(std::strcmp(beaufort(0.f), "CALM") == 0 && std::strcmp(beaufort(3.5f), "MODERATE BREEZE") == 0 && std::strcmp(beaufort(7.5f), "NEAR GALE") == 0 && std::strcmp(beaufort(8.6f), "GALE") == 0 && std::strcmp(beaufort(9.7f), "STORM") == 0);
}

TEST(a_clock_leads) {
	// 4 pulses to a day, a pulse every 0.25 s: a day is a second
	Rig g;
	g.at(1947, 5, 1);
	g.c.pulsesToADay = 4;
	g.c.dayLength = 1.f;
	int news = 0;
	for (long i = 0; i < 6000L * 6; i++) {
		if (i % 1500 == 0)
			g.w.pulse(4);
		g.step();
		news += g.o.newDay;
	}
	check(news >= 5 && news <= 6 && std::fabs(g.w.pos - 6.0) < 0.26, f("with a steady clock the days go by with its pulses (%d midnights in six days' pulses, at %.3f days)", news, g.w.pos));
	// the clock stops: the weather waits at the next share of the day
	for (long i = 0; i < 6000L * 3; i++)
		g.step();
	const double waited = g.w.pos;
	check(std::fabs(waited * 4.0 - std::floor(waited * 4.0 + 0.5)) < 1e-6 && waited < 6.3, f("when the clock stops it waits for the next pulse (at %.3f days)", waited));
	// a pulse puts it on the nearest share of a day
	g.w.pos = 10.27;
	g.w.pulse(4);
	CHECK_NEAR(g.w.pos, 10.25, 1e-9);
	g.w.pos = 10.2;
	g.w.pulse(1);
	CHECK_NEAR(g.w.pos, 10.0, 1e-9);
	// a clock that runs a little fast or slow of the day's length keeps the days with the pulses
	Rig h;
	h.at(1947, 5, 1);
	h.c.pulsesToADay = 2;
	h.c.dayLength = 1.1f; // the module would have measured 1.0
	news = 0;
	for (long i = 0; i < 6000L * 20; i++) {
		if (i % 3000 == 0)
			h.w.pulse(2);
		h.step();
		news += h.o.newDay;
	}
	check(std::abs(news - 20) <= 1, f("a day's length a tenth out still gives a day to every two pulses (%d in 20)", news));
}

TEST(nothing_fires_for_days_passed_over) {
	Rig g;
	g.at(1987, 10, 15);
	g.c.dayLength = 4.f;
	for (int i = 0; i < 3000; i++)
		g.step();
	// the place is moved by years, again and again
	int drops = 0, flashes = 0, changes = 0, news = 0;
	for (int k = 0; k < 400; k++) {
		g.c.start = (double) dayIndex(1800 + k % 200, 1 + k % 12, 1 + k % 28) + 0.6;
		g.step();
		drops += g.o.drop;
		flashes += g.o.flash;
		changes += g.o.change;
		news += g.o.newDay;
	}
	check(drops == 0 && flashes == 0 && changes == 0, f("moving the place fires no drop, flash or CHANGE (%d, %d, %d)", drops, flashes, changes));
	check(news >= 399, "and a NEW DAY for each new day it lands in");
	// the first day it finds itself in is not a new one
	Rig first;
	first.at(1900, 1, 1);
	first.step();
	CHECK(!first.o.newDay && !first.o.change && !first.o.drop);
}

TEST(what_it_costs) {
	Rig g(48000.f);
	g.at(1987, 10, 10);
	g.c.dayLength = 4.f;
	const long N = 48000L * 20;
	float sink = 0.f;
	const auto start = std::chrono::steady_clock::now();
	for (long i = 0; i < N; i++) {
		g.step();
		sink += g.o.wind;
	}
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (twenty seconds of weather at 48 kHz take %.1f ms: %.2f%% of one core; sum %.0f)\n", seconds * 1000.0, 100.0 * seconds / 20.0, sink);
	check(seconds / 20.0 < 0.03, "the weather costs under 3% of a core");
	Record r;
	const auto a = std::chrono::steady_clock::now();
	r.load(TABLE);
	const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count();
	std::printf("  (reading the table and reckoning from it takes %.0f ms)\n", took * 1000.0);
	check(took < 1.5, "the table is read and reckoned in under a second and a half");
}

int main() {
	if (!R.load(TABLE)) {
		std::printf("FAIL: %s could not be read (run python3 -I tools/build-weder.py from the repo's root)\n", TABLE);
		return 1;
	}
	RUN(dates);
	RUN(scattering);
	RUN(the_table_is_read);
	RUN(a_table_that_is_not_one);
	RUN(figures_in_hand);
	RUN(rain_is_made_where_there_is_none_on_record);
	RUN(the_swing_before_1878);
	RUN(the_glass);
	RUN(the_wind);
	RUN(the_temperature_through_a_day);
	RUN(the_volts_are_pressed_in);
	RUN(rain_through_a_day);
	RUN(the_light);
	RUN(gusts);
	RUN(thundery_days);
	RUN(time_goes_at_the_length_of_the_day);
	RUN(run_and_reset_and_span);
	RUN(the_record_goes_round);
	RUN(the_slow_outputs);
	RUN(gales_by_the_year);
	RUN(change_turns_at_an_hour_of_its_own);
	RUN(drops);
	RUN(thunder);
	RUN(a_true_day);
	RUN(gusts_and_storm_on_the_wind);
	RUN(a_clock_leads);
	RUN(nothing_fires_for_days_passed_over);
	RUN(what_it_costs);
	std::printf("weder: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
