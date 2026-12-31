// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Weder's weather: the sky at any moment of the record (`Sky`), and the
// thing that moves through it and gives the outputs (`Weather`). The sky is
// a function of the time and nothing else: the record's figures joined
// smoothly, and inside each day the gusts, showers, drops and thunder that
// are made to fit, placed by arithmetic on the day's number. So a moment is
// the same every time it is visited. No Rack code.
#pragma once
#include "Record.hpp"

namespace weder {

const float DAY_LEAST = 0.1f, DAY_MOST = 600.f; // seconds a day can last, by the knob
const float DAY_LONGEST = 86400.f;              // and by any means: a true day
const float TEMP_LOW = -6.f, TEMP_HIGH = 29.f;  // degrees C at 0 V and 10 V
const float GLASS_LOW = 985.f, GLASS_HIGH = 1035.f; // mb at 0 V and 10 V
const float GALE_OVER = 8.5f, GALE_UNDER = 8.f;  // the wind's speed, as WIND gives it
const float DRY_UNDER = 0.5f;                    // mm in a day: under this no rain falls
const float DROPS_LEAST = 1.f, DROPS_MOST = 30.f; // a second, in drizzle and in a downpour
const float THUNDER_HIGH = 19.f, THUNDER_RAIN = 4.f; // a thundery day: its highest over this, its rain over this
const float AFTERNOON = 0.625f;                  // when the day is warmest, as a share of it
const int STRIKES_MOST = 40;
const int RUMBLES = 4;

float dayLengthOf(float knob);   // 0..1 to seconds, 0.1 s to 10 min
float rainScale(float storm);    // STORM 0..1: none, as recorded at the middle, four times
float windScale(float storm);
float thunderOver(float storm);  // the highest temperature a thundery day needs
float pressed(float volts);      // 0 to 10 V, straight from 1 to 9 and pressed in beyond
const char* beaufort(float speed); // the wind's name, by its speed as WIND gives it

struct Sky {
	const Record* record = nullptr;

	// `t` is in days from 1 January 1772, any size: the record goes round.
	float temp(double t) const;                // degrees C
	float glass(double t) const;               // mb
	void wind(double t, float storm, float& west, float& south) const; // the day's wind, with no gusts
	float unsettled(double t) const;           // 0 to 1
	float rainOfDay(double t, float storm) const; // mm a day, hereabouts in time
	float rain(double t, float storm) const;   // how hard it is raining now, 0 (not) to 1
	float sun(double t) const;                 // the sun's height, 0 at night to 1 at noon on midsummer's day
	float light(double t, float storm) const;  // the sun dimmed by cloud, 0 to 1
	bool settled(double t) const;              // the spell, turning at an hour of its own each day
	bool thundery(long day, float storm) const;
	float stormHour(long day) const;           // when a thundery day's storm is overhead, as a share of the day
	// Gusts, about -2 to 2: `which` 0 for the speed, 1 for the turning. `seconds` is how long a day lasts.
	float gust(double t, float seconds, int which) const;
	// The wind with its gusts on it: `gust` 0 none, 0.5 natural, 1 twice natural.
	void gusted(double t, float storm, float gust, float seconds, float& west, float& south) const;
};

struct Controls {
	double start = 0.0;      // the place: days from 1 January 1772
	float dayLength = 4.f;   // seconds
	bool run = true;
	int span = 0;            // days before it goes back to the start; 0 is never
	float gust = 0.5f;       // 0 none, 0.5 natural, 1 twice natural
	float storm = 0.5f;      // 0 dry, 0.5 as recorded, 1 heavy
	int pulsesToADay = 0;    // over 0 when a clock is leading: time waits for each pulse
};

struct Output {
	float temp = 0.f, light = 0.f, glass = 0.f, wind = 0.f, west = 0.f, south = 0.f, thunder = 0.f; // volts
	bool drop = false, flash = false, change = false, newDay = false; // true for the one sample
	bool raining = false, gale = false, frost = false;
	float far = 0.f; // how far off the stroke that flashed is, 0 to 1
	// for the screen
	float degrees = 0.f, millibars = 1013.f, speed = 0.f, from = 0.f, falling = 0.f;
	bool fair = true;
	double time = 0.0;
};

struct Weather {
	Sky sky;
	float rate = 48000.f;
	double pos = 0.0; // days since the start

	void setRecord(const Record* record) { sky.record = record; }
	void setRate(float sampleRate);
	void reset();              // back to the start, at the very next sample; a new day begins there
	void pulse(int toADay);    // a clock's pulse
	void process(const Controls& c, Output& out);
	double timeNow() const { return time; }

private:
	struct Rumble {
		bool on = false;
		float wait = 0.f, age = 0.f, lasts = 1.f, size = 0.f;
		uint64_t seed = 0;
	};
	int every = 8, count = 0;
	double time = 0.0, anchor = 0.0;
	bool placed = false, clocked = false, begun = false;
	long day = -1;
	bool fair = true, gale = false;
	// drops
	long cell = -1, cellsADay = 0;
	bool dropWaits = false;
	double dropAt = 0.0;
	// thunder
	long stormDay = -1;
	float stormSet = -1.f, stormLength = -1.f;
	int strikes = 0, nextStrike = 0;
	float strikeAt[STRIKES_MOST] = {}, strikeFar[STRIKES_MOST] = {};
	Rumble rumble[RUMBLES];
	Output held;
	float was[7] = {}, goes[7] = {}; // the voltages that are led from one look to the next

	void look(const Controls& c, bool jumped, bool round);
	void storms(const Controls& c, long today, double share);
};

} // namespace weder
