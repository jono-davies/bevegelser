// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for Folm's engine (src/folm/): the hand that plays a chord. No Rack
// code. Build and run with `make -C test folm`.
#include "../src/folm/Folm.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <string>
#include <vector>

using namespace folm;

static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}

static std::string f(const char* format, double a = 0, double b = 0, double c = 0, double d = 0, double e = 0) {
	char text[400];
	std::snprintf(text, sizeof text, format, a, b, c, d, e);
	return text;
}

// A player, what it is given, and what it has done.
struct Bench {
	struct Strike {
		long at;
		int channel;
		float volts, vel;
	};
	struct Fall {
		long at;
		int channel;
	};
	Player p;
	Input in;
	Output out;
	float sr = 48000.f;
	long now = 0;
	bool wasGate[NOTES] = {};
	std::vector<Strike> strikes;
	std::vector<Fall> falls;
	long trigs = 0;
	bool bad = false;
	struct Turn {
		long at;
		int turn;
		float volts;
	};
	std::vector<Turn> turns; // each note as it took its turn
	long turnsAstray = 0;    // samples on which the turns and TRIG did not agree

	// A plain hand: nothing strays, no finger has a habit, loudness does not
	// bend time, so that a roll is only a roll.
	Bench() {
		in.fingers = 0.f;
		in.loose = 0.f;
		in.touch = 0.f;
		in.voice = 0.f;
		in.span = 0.f;
		in.force = 1.f;
		in.length = 0.f;
	}
	void notes(std::initializer_list<float> semis) {
		in.channels = (int) semis.size();
		int i = 0;
		for (float s : semis)
			in.volts[i++] = s / 12.f;
	}
	void gate(bool on) {
		in.gateChannels = 1;
		in.gate[0] = on;
	}
	void spanTo(float seconds) { in.span = std::cbrt(seconds); }
	void run(long samples) {
		for (long s = 0; s < samples; s++) {
			p.process(in, 1.f / sr, out);
			if (out.trig)
				trigs++;
			bool any = false;
			for (int k = 0; k < NOTES; k++) {
				if (out.inTurn[k]) {
					turns.push_back({now, k, out.turnVolts[k]});
					any = true;
				}
				if (!std::isfinite(out.turnVolts[k]))
					bad = true;
			}
			turnsAstray += any != out.trig;
			for (int v = 0; v < NOTES; v++) {
				if (out.gate[v] && !wasGate[v])
					strikes.push_back({now, v, out.volts[v], out.vel[v]});
				if (!out.gate[v] && wasGate[v])
					falls.push_back({now, v});
				wasGate[v] = out.gate[v];
				if (!std::isfinite(out.volts[v]) || !std::isfinite(out.vel[v]) || out.vel[v] < 0.f || out.vel[v] > 1.f)
					bad = true;
			}
			if (!std::isfinite(out.hand) || out.hand < 0.f || out.hand > 1.f)
				bad = true;
			now++;
		}
	}
	void seconds(double s) { run((long) std::lround(s * sr)); }
	// Press, hold for so long, let go, and wait.
	void play(double held = 0.5, double after = 0.5) {
		gate(true);
		seconds(held);
		gate(false);
		seconds(after);
	}
	void forget() {
		strikes.clear();
		falls.clear();
		turns.clear();
		trigs = 0;
	}
	int sounding() const {
		int n = 0;
		for (int v = 0; v < NOTES; v++)
			n += out.gate[v] ? 1 : 0;
		return n;
	}
	// The strikes by pitch, lowest first.
	std::vector<Strike> byPitch() const {
		std::vector<Strike> s = strikes;
		std::stable_sort(s.begin(), s.end(), [](const Strike& a, const Strike& b) { return a.volts < b.volts; });
		return s;
	}
	std::string times() const {
		std::string s;
		for (const Strike& k : strikes)
			s += f(" %.0f@%.1f", std::round(k.volts * 12.0), (k.at) * 1000.0 / sr);
		return s;
	}
};

static const long WAIT = 48; // the 1 ms the notes are waited for, at 48 kHz
static bool near(long a, long b, long by = 1) { return std::labs(a - b) <= by; }

TEST(laws) {
	check(spanSeconds(0.f) == 0.f && std::fabs(spanSeconds(1.f) - 1.f) < 1e-6 && spanSeconds(0.58f) < 0.2f && spanSeconds(0.5f) == 0.125f,
		f("SPAN is nothing to a second, most of the knob under 200 ms (%.3f s at 0.58)", spanSeconds(0.58f)));
	check(std::fabs(lengthSeconds(0.f) - 0.01f) < 1e-6 && std::fabs(lengthSeconds(1.f) - 4.f) < 1e-3, f("LENGTH is 10 ms to 4 s (%.3f, %.3f)", lengthSeconds(0.f), lengthSeconds(1.f)));
	check(std::fabs(travelSeconds(1.f) - 0.025f) < 0.0005f && std::fabs(travelSeconds(0.f) - 0.160f) < 1e-6 && travelSeconds(0.5f) < travelSeconds(0.25f),
		f("a piano's key: %.1f ms at the hardest, %.1f ms at the softest", 1000 * travelSeconds(1.f), 1000 * travelSeconds(0.f)));
	check(touchSeconds(1.f, 1.f) == 0.f && std::fabs(touchSeconds(0.f, 1.f) - 0.135f) < 0.001f && touchSeconds(0.3f, 0.f) == 0.f && std::fabs(touchSeconds(0.3f, 0.5f) - 0.5f * touchSeconds(0.3f, 1.f)) < 1e-6,
		f("TOUCH: the hardest note waits for nothing, the softest %.0f ms, and half of TOUCH is half of it", 1000 * touchSeconds(0.f, 1.f)));
	check(bassSeconds(0.f) == 0.f && std::fabs(bassSeconds(1.f) - 0.2f) < 1e-6 && std::fabs(bassSeconds(-1.f) + 0.2f) < 1e-6 && std::fabs(bassSeconds(0.5f) - 0.05f) < 1e-6, "BASS is up to 200 ms either way");
	check(curvePower(0.f) == 1.f && curvePower(-1.f) < 0.4f && curvePower(1.f) > 2.5f, "CURVE: even in the middle");
	check(spanSeconds(NAN) == 0.f && std::isfinite(lengthSeconds(NAN)) && std::isfinite(travelSeconds(NAN)) && std::isfinite(curvePower(NAN)) && bassSeconds(NAN) == 0.f, "and nonsense is taken for nothing");
}

TEST(chord_notes) {
	int s[NOTES];
	int n = chordNotes(4, 5, s); // Triad
	check(n == 5 && s[0] == -12 && s[1] == 0 && s[2] == 7 && s[3] == 16 && s[4] == 19, "the triad is its five notes, lowest first");
	n = chordNotes(4, 8, s);
	check(n == 8 && s[5] == 28 && s[6] == 31 && s[7] == 40, f("past its five a chord goes on upward in octaves (%.0f %.0f %.0f)", s[5], s[6], s[7]));
	n = chordNotes(0, 6, s); // Octaves: -12 0 0 12 24
	check(n == 6 && s[0] == -12 && s[1] == 0 && s[2] == 12 && s[3] == 24 && s[4] == 36 && s[5] == 48, "no note is there twice: octaves are six octaves");
	n = chordNotes(8, 3, s); // Unison
	check(n == 3 && s[0] == 0 && s[1] == 12 && s[2] == 24, "and unison is the root and its octaves");
	n = chordNotes(5, 2, s); // Seventh: 0 7 11 16 19
	check(n == 2 && s[0] == 0 && s[1] == 7 && chordNotes(99, 0, s) == 1 && chordNotes(-3, 99, s) == NOTES, "fewer notes are the lowest of it; and the list and the count are held to what there is");
	bool rising = true;
	for (int c = 0; c < draen::NUM_PRESETS; c++) {
		n = chordNotes(c, NOTES, s);
		for (int i = 1; i < n; i++)
			rising = rising && s[i] > s[i - 1];
		rising = rising && n == NOTES;
	}
	check(rising, "every chord in the list gives eight notes, each higher than the last");
}

TEST(roll) {
	Bench b;
	b.notes({0, 4, 7, 12, 16});
	b.spanTo(0.2f);
	b.play();
	bool even = b.strikes.size() == 5;
	for (size_t k = 0; k < b.strikes.size() && even; k++)
		even = near(b.strikes[k].at, WAIT + 2400 * (long) k) && b.strikes[k].channel == (int) k && std::fabs(b.strikes[k].volts - b.in.volts[k]) < 1e-6 && b.strikes[k].vel == 1.f;
	check(even, "RISE: five notes over 200 ms are 50 ms apart, lowest first, each on a channel of its own at full force:" + b.times());
	check(b.trigs == 5 && b.falls.size() == 5 && b.sounding() == 0, "a trigger for each note, and every gate falls");

	b.forget();
	b.in.direction = FALL;
	b.play();
	bool falling = b.strikes.size() == 5;
	for (size_t k = 0; k + 1 < b.strikes.size(); k++)
		falling = falling && b.strikes[k].volts > b.strikes[k + 1].volts && near(b.strikes[k + 1].at - b.strikes[k].at, 2400);
	check(falling, "FALL: highest first:" + b.times());

	b.forget();
	b.in.direction = INWARD;
	b.play();
	bool inward = b.strikes.size() == 5;
	static const float in_[5] = {0, 16, 4, 12, 7}, out_[5] = {7, 12, 4, 16, 0};
	for (size_t k = 0; k < b.strikes.size() && inward; k++)
		inward = std::fabs(b.strikes[k].volts * 12.f - in_[k]) < 1e-4;
	check(inward, "IN: the lowest, the highest, and so inward:" + b.times());
	b.forget();
	b.in.direction = OUTWARD;
	b.play();
	bool outward = b.strikes.size() == 5;
	for (size_t k = 0; k < b.strikes.size() && outward; k++)
		outward = std::fabs(b.strikes[k].volts * 12.f - out_[k]) < 1e-4;
	check(outward, "OUT: from the middle:" + b.times());

	b.forget();
	b.in.direction = PLAYED;
	b.notes({7, 0, 16, 4, 12});
	b.play();
	bool asPlayed = b.strikes.size() == 5;
	static const float played_[5] = {7, 0, 16, 4, 12};
	for (size_t k = 0; k < b.strikes.size() && asPlayed; k++)
		asPlayed = std::fabs(b.strikes[k].volts * 12.f - played_[k]) < 1e-4;
	check(asPlayed, "PLAYED: in the order of the channels:" + b.times());

	Bench a;
	a.notes({0, 4, 7});
	a.spanTo(0.1f);
	a.in.direction = ALT;
	a.play();
	a.play();
	a.play();
	check(a.strikes.size() == 9 && a.strikes[0].volts < a.strikes[2].volts && a.strikes[3].volts > a.strikes[5].volts && a.strikes[6].volts < a.strikes[8].volts,
		"ALT: up, then down, then up");
}

TEST(curve) {
	long gaps[3][4];
	const float curves[3] = {-1.f, 0.f, 1.f};
	bool whole = true;
	for (int c = 0; c < 3; c++) {
		Bench b;
		b.notes({0, 4, 7, 12, 16});
		b.spanTo(0.4f);
		b.in.curve = curves[c];
		b.play(1.0);
		whole = whole && b.strikes.size() == 5 && near(b.strikes[0].at, WAIT) && near(b.strikes[4].at, WAIT + 19200);
		for (int k = 0; k < 4 && b.strikes.size() == 5; k++)
			gaps[c][k] = b.strikes[k + 1].at - b.strikes[k].at;
	}
	check(whole, "whatever CURVE, the first note is at the start of the roll and the last at its end");
	check(gaps[0][0] > gaps[0][1] && gaps[0][1] > gaps[0][2] && gaps[0][2] > gaps[0][3], f("to the left the roll gathers speed (%.0f %.0f %.0f %.0f samples)", gaps[0][0], gaps[0][1], gaps[0][2], gaps[0][3]));
	check(gaps[2][0] < gaps[2][1] && gaps[2][1] < gaps[2][2] && gaps[2][2] < gaps[2][3], f("to the right it settles (%.0f %.0f %.0f %.0f)", gaps[2][0], gaps[2][1], gaps[2][2], gaps[2][3]));
}

TEST(on_the_gate) {
	Bench b;
	b.notes({0, 4, 7, 11});
	b.play();
	bool at = b.strikes.size() == 4;
	for (const auto& k : b.strikes)
		at = at && k.at == WAIT;
	check(at, "with SPAN at nothing the notes sound together, a millisecond after the gate:" + b.times());
	// the pitch can come a little after the gate, as it does from a sequencer
	Bench late;
	late.notes({0, 4, 7});
	late.gate(true);
	late.run(3);
	late.notes({2, 5, 9});
	late.seconds(0.2);
	check(late.strikes.size() == 3 && std::fabs(late.strikes[0].volts * 12.f - 2.f) < 1e-4 && std::fabs(late.strikes[2].volts * 12.f - 9.f) < 1e-4,
		"notes that arrive three samples after the gate are the ones played");
	Bench none;
	none.notes({0, 4, 7});
	none.seconds(0.5);
	check(none.strikes.empty() && none.out.hand == 0.f, "and nothing is played with no gate");
}

TEST(touch) {
	Bench b;
	b.notes({0, 4, 7, 12});
	b.in.touch = 1.f;
	b.in.voice = 1.f;
	b.in.force = 0.6f;
	b.play();
	auto s = b.byPitch();
	const double lead = s.size() == 4 ? (s[0].at - s[3].at) / 48.0 : 0;
	check(s.size() == 4 && s[3].at < s[0].at && s[0].at == s[1].at && s[1].at == s[2].at && lead > 19.0 && lead < 24.0,
		f("the top note brought out sounds %.1f ms before the rest, who sound together", lead));
	check(s.size() == 4 && std::fabs(s[3].vel - 0.6f) < 1e-5 && std::fabs(s[0].vel - 0.33f) < 1e-5, "and is as loud as FORCE says, the rest 45% softer");
	check(s.size() == 4 && near(s[3].at, WAIT + std::lround(touchSeconds(0.6f, 1.f) * 48000)), "it is late itself by what its own loudness costs");

	Bench low;
	low.notes({0, 4, 7, 12});
	low.in.touch = 1.f;
	low.in.voice = -1.f;
	low.in.force = 0.6f;
	low.play();
	s = low.byPitch();
	check(s.size() == 4 && s[0].at < s[1].at && s[1].at == s[3].at && std::fabs(s[0].vel - 0.6f) < 1e-5, "VOICE to the left brings out the lowest");

	Bench flat;
	flat.notes({0, 4, 7, 12});
	flat.in.voice = 1.f;
	flat.in.force = 0.6f;
	flat.play();
	s = flat.byPitch();
	check(s.size() == 4 && s[0].at == s[3].at && s[3].vel > s[0].vel, "with TOUCH at nothing loudness does not bend time");

	long first[2];
	const float forces[2] = {1.f, 0.3f};
	for (int k = 0; k < 2; k++) {
		Bench c;
		c.notes({0, 4, 7});
		c.in.touch = 1.f;
		c.in.force = forces[k];
		c.play();
		first[k] = c.strikes.empty() ? -1 : c.strikes[0].at;
	}
	check(first[0] == WAIT && near(first[1], WAIT + std::lround(touchSeconds(0.3f, 1.f) * 48000)), f("a chord played softly is later than one played hard (%.1f ms)", (first[1] - first[0]) / 48.0));

	Bench v;
	v.notes({0, 4, 7});
	v.in.velChannels = 3;
	v.in.vel[0] = 0.5f;
	v.in.vel[1] = 1.f;
	v.in.vel[2] = 0.25f;
	v.in.force = 0.8f;
	v.play();
	s = v.byPitch();
	check(s.size() == 3 && std::fabs(s[0].vel - 0.4f) < 1e-5 && std::fabs(s[1].vel - 0.8f) < 1e-5 && std::fabs(s[2].vel - 0.2f) < 1e-5, "VEL, a channel for each note, is how hard each is played, under FORCE");
}

TEST(swell_and_bass) {
	Bench up;
	up.notes({0, 4, 7, 12, 16});
	up.spanTo(0.1f);
	up.in.swell = 1.f;
	up.play();
	bool rising = up.strikes.size() == 5;
	for (size_t k = 0; k + 1 < up.strikes.size(); k++)
		rising = rising && up.strikes[k].vel < up.strikes[k + 1].vel;
	check(rising && std::fabs(up.strikes[0].vel - 0.5f) < 1e-5 && up.strikes[4].vel == 1.f, "SWELL to the right: louder to the last note, the first at half");
	Bench down;
	down.notes({0, 4, 7, 12, 16});
	down.spanTo(0.1f);
	down.in.swell = -1.f;
	down.play();
	check(down.strikes.size() == 5 && down.strikes[0].vel == 1.f && std::fabs(down.strikes[4].vel - 0.5f) < 1e-5, "to the left: softer from the first");

	Bench b;
	b.notes({-12, 4, 7, 12});
	b.spanTo(0.06f);
	b.in.bass = 0.5f;
	b.play();
	auto s = b.byPitch();
	check(s.size() == 4 && s[0].at == WAIT && near(s[1].at, WAIT + 2400) && near(s[2].at, WAIT + 2400 + 1440) && near(s[3].at, WAIT + 2400 + 2880),
		"BASS to the right: the lowest note, then 50 ms, then the rest rolled among themselves:" + b.times());
	Bench after;
	after.notes({-12, 4, 7, 12});
	after.spanTo(0.06f);
	after.in.bass = -0.5f;
	after.play();
	s = after.byPitch();
	check(s.size() == 4 && s[1].at == WAIT && near(s[3].at, WAIT + 2880) && near(s[0].at, WAIT + 2400), "to the left: the rest, and the lowest 50 ms after they begin:" + after.times());
}

TEST(fingers) {
	int fg[NOTES];
	const float close3[3] = {0.f, 4 / 12.f, 7 / 12.f};
	fingersFor(close3, 3, fg);
	check(fg[0] == 5 && fg[1] == 7 && fg[2] == 9, "three notes within reach: thumb, middle and little finger of the right hand");
	const float five[5] = {0.f, 2 / 12.f, 4 / 12.f, 5 / 12.f, 7 / 12.f};
	fingersFor(five, 5, fg);
	check(fg[0] == 5 && fg[1] == 6 && fg[2] == 7 && fg[3] == 8 && fg[4] == 9, "five: a finger each");
	const float wide[5] = {-2.f, 0.f, 4 / 12.f, 7 / 12.f, 1.f};
	fingersFor(wide, 5, fg);
	check(fg[0] == 0 && fg[1] == 5 && fg[2] == 6 && fg[3] == 7 && fg[4] == 9, "a bass far below the rest is the left hand's little finger, and the rest the right hand");
	const float eight[8] = {-2.f, -1.5f, -1.f, -0.75f, 0.f, 0.25f, 0.5f, 1.f};
	fingersFor(eight, 8, fg);
	check(fg[0] == 0 && fg[1] == 2 && fg[2] == 3 && fg[3] == 4 && fg[4] == 5 && fg[5] == 6 && fg[6] == 7 && fg[7] == 9, "eight notes: four to a hand, parted at the widest gap");
	const float six[6] = {0.f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f};
	fingersFor(six, 6, fg);
	bool hands = true;
	for (int i = 0; i < 6; i++)
		hands = hands && (i < 3 ? fg[i] < 5 : fg[i] >= 5);
	check(hands, "six evenly apart: three to a hand");

	const Habits a = habitsOf(7), again = habitsOf(7), other = habitsOf(8);
	bool same = true, differs = false, within = true;
	float quickest = 1.f;
	for (int s = 0; s < FINGERS; s++) {
		same = same && a.late[s] == again.late[s] && a.strong[s] == again.strong[s] && a.steady[s] == again.steady[s] && a.lift[s] == again.lift[s];
		differs = differs || a.late[s] != other.late[s];
		within = within && a.late[s] >= 0.f && a.late[s] <= 0.008f && a.strong[s] > -0.2f && a.strong[s] < 0.05f && a.steady[s] > 0.8f && a.lift[s] >= 0.f && a.lift[s] <= 0.010f;
		quickest = std::min(quickest, a.late[s]);
	}
	check(same && differs && within && quickest == 0.f, "the same number is the same hand, another number another; no finger is more than 8 ms late or a fifth weak");
	double little = 0, thumb = 0;
	for (uint32_t seed = 1; seed <= 200; seed++) {
		const Habits h = habitsOf(seed);
		little += h.strong[0] + h.strong[9];
		thumb += h.strong[4] + h.strong[5];
	}
	check(little / 400 < thumb / 400 - 0.1, f("the little fingers are the weaker (%.3f against %.3f)", little / 400, thumb / 400));

	Bench b;
	b.p.setPlayer(7);
	b.notes({0, 2, 4, 5, 7});
	b.in.fingers = 1.f;
	b.in.length = 0.f;
	b.play();
	auto s = b.byPitch();
	bool late = s.size() == 5;
	for (size_t k = 0; k < s.size() && late; k++)
		late = near(s[k].at, WAIT + std::lround(a.late[5 + k] * 48000)) && std::fabs(s[k].vel - (1.f + a.strong[5 + k] < 1.f ? 1.f + a.strong[5 + k] : 1.f)) < 1e-5;
	check(late, "with FINGERS up each note is as late and as strong as its finger is:" + b.times());
	Bench c;
	c.p.setPlayer(7);
	c.notes({0, 2, 4, 5, 7});
	c.in.fingers = 1.f;
	c.play();
	Bench d;
	d.p.setPlayer(8);
	d.notes({0, 2, 4, 5, 7});
	d.in.fingers = 1.f;
	d.play();
	bool repeat = c.strikes.size() == b.strikes.size() && d.strikes.size() == 5, changed = false;
	for (size_t k = 0; k < b.strikes.size() && repeat; k++) {
		repeat = c.strikes[k].at == b.strikes[k].at && c.strikes[k].channel == b.strikes[k].channel && c.strikes[k].vel == b.strikes[k].vel;
		changed = changed || d.byPitch()[k].at != s[k].at;
	}
	check(repeat && changed, "the same player plays it the same again, and another player otherwise");
}

TEST(single_lines) {
	Bench b;
	b.in.chord = -1;
	b.in.channels = 1;
	std::vector<int> fingers;
	std::vector<long> at;
	const float line[9] = {0, 2, 4, 5, 7, 5, 4, 2, 0};
	for (int k = 0; k < 9; k++) {
		b.in.volts[0] = line[k] / 12.f;
		b.forget();
		const long start = b.now;
		b.play(0.1, 0.1);
		fingers.push_back(b.p.played.finger[0]);
		at.push_back(b.strikes.size() == 1 ? b.strikes[0].at - start : -1);
	}
	// starts on the middle finger, walks up to the little finger, the thumb
	// passes under, and back down
	check(fingers == std::vector<int>({7, 8, 9, 5, 6, 5, 7, 6, 5}), f("a single line walks the fingers: %.0f %.0f %.0f, the thumb under (%.0f), and a finger over it coming down (%.0f)", fingers[0], fingers[1], fingers[2], fingers[3], fingers[6]));
	bool onGate = true;
	for (long t : at)
		onGate = onGate && t == WAIT;
	check(onGate, "a plain hand plays each on its gate");
	check(b.strikes.size() == 1 && b.p.played.count == 1, "one note at a time");

	Bench u;
	u.p.setPlayer(3);
	u.in.chord = -1;
	u.in.channels = 1;
	u.in.fingers = 1.f;
	const Habits h = habitsOf(3);
	std::vector<long> when;
	for (int k = 0; k < 4; k++) {
		u.in.volts[0] = line[k] / 12.f;
		u.forget();
		const long start = u.now;
		u.play(0.1, 0.1);
		when.push_back(u.strikes.size() == 1 ? u.strikes[0].at - start : -1);
	}
	check(near(when[0], WAIT + std::lround(h.late[7] * 48000)) && near(when[3], WAIT + std::lround((h.late[5] + 0.010f) * 48000)),
		f("with FINGERS up each is late by its finger, and the note the thumb passes under for by 10 ms more (%.1f ms)", (when[3] - WAIT) / 48.0));

	Bench soft;
	soft.in.chord = -1;
	soft.in.channels = 1;
	soft.in.touch = 1.f;
	soft.in.velChannels = 1;
	soft.in.vel[0] = 1.f;
	soft.play(0.1, 0.1);
	soft.in.vel[0] = 0.25f;
	soft.in.volts[0] = 0.5f;
	const long start = soft.now;
	soft.play(0.1, 0.1);
	check(soft.strikes.size() == 2 && soft.strikes[0].at == WAIT && near(soft.strikes[1].at - start, WAIT + std::lround(touchSeconds(0.25f, 1.f) * 48000)) && std::fabs(soft.strikes[1].vel - 0.25f) < 1e-5,
		f("in a line a soft note is later than a hard one (%.1f ms)", (soft.strikes.size() == 2 ? soft.strikes[1].at - start - WAIT : 0) / 48.0));

	Bench round;
	round.in.chord = -1;
	round.in.channels = 1;
	std::vector<int> channels;
	for (int k = 0; k < 10; k++) {
		round.in.volts[0] = k / 12.f;
		round.play(0.05, 0.05);
	}
	bool turn = round.strikes.size() == 10;
	for (size_t k = 0; k < round.strikes.size(); k++)
		turn = turn && round.strikes[k].channel == (int) (k % 8);
	check(turn, "the notes of a line take the channels in turn, so that each rings on while the next sounds");
}

TEST(wander) {
	Bench b;
	b.notes({0, 4, 7, 12});
	b.in.loose = 1.f;
	b.in.length = 0.f;
	std::vector<double> late, loud;
	bool never = true;
	for (int k = 0; k < 500; k++) {
		b.forget();
		const long start = b.now;
		b.play(0.1, 0.1);
		if (b.strikes.size() != 4) {
			never = false;
			break;
		}
		auto s = b.byPitch();
		for (const auto& x : s)
			never = never && x.at - start >= WAIT;
		late.push_back((s[0].at - start - WAIT) / 48.0);
		loud.push_back(s[0].vel);
	}
	check(never && late.size() == 500, "with LOOSE all the way up no note is ever before its gate");
	auto mean = [](const std::vector<double>& x) {
		double m = 0;
		for (double v : x)
			m += v;
		return m / x.size();
	};
	auto spread = [&](const std::vector<double>& x) {
		const double m = mean(x);
		double s = 0;
		for (double v : x)
			s += (v - m) * (v - m);
		return std::sqrt(s / x.size());
	};
	auto alike = [&](const std::vector<double>& x, size_t lag) {
		const double m = mean(x);
		double top = 0, under = 0;
		for (size_t i = 0; i < x.size(); i++) {
			under += (x[i] - m) * (x[i] - m);
			if (i + lag < x.size())
				top += (x[i] - m) * (x[i + lag] - m);
		}
		return under > 0 ? top / under : 0;
	};
	const double sd = spread(late), next = alike(late, 1), far = alike(late, 40);
	check(sd > 5.0 && sd < 16.0 && mean(late) > 10.0 && mean(late) < 30.0, f("a note strays by about 10 ms (%.1f ms, about %.1f ms late on the whole)", sd, mean(late)));
	check(next > 0.55 && std::fabs(far) < 0.3, f("and slowly: one chord is like the last (%.2f) and not like one forty chords ago (%.2f)", next, far));
	const double louds = spread(loud), nextLoud = alike(loud, 1);
	check(louds > 0.03 && louds < 0.2 && nextLoud > 0.4 && mean(loud) > 0.7, f("its loudness strays the same way (by %.3f, alike %.2f)", louds, nextLoud));

	Bench still;
	still.notes({0, 4, 7, 12});
	std::vector<long> each;
	for (int k = 0; k < 20; k++) {
		still.forget();
		const long start = still.now;
		still.play(0.1, 0.1);
		each.push_back(still.strikes.size() == 4 ? still.strikes[3].at - start : -1);
	}
	check(*std::min_element(each.begin(), each.end()) == WAIT && *std::max_element(each.begin(), each.end()) == WAIT, "with LOOSE at nothing every chord is the same");

	// a roll strays as a whole too
	Bench r;
	r.notes({0, 4, 7, 12});
	r.spanTo(0.2f);
	r.in.loose = 1.f;
	std::vector<double> took;
	for (int k = 0; k < 200; k++) {
		r.forget();
		r.play(0.5, 0.1);
		if (r.strikes.size() == 4)
			took.push_back((r.strikes[3].at - r.strikes[0].at) / 48.0);
	}
	check(took.size() == 200 && spread(took) > 10.0 && mean(took) > 150.0 && mean(took) < 250.0, f("a roll of 200 ms is sometimes quicker and sometimes slower (%.0f ms, by %.0f)", mean(took), spread(took)));
}

TEST(length_and_triggers) {
	Bench b;
	b.notes({0, 4, 7});
	b.spanTo(0.1f);
	b.in.length = 0.4f;
	const long least = std::lround(lengthSeconds(0.4f) * 48000);
	b.gate(true);
	b.run(10);
	b.gate(false);
	b.seconds(1.0);
	bool whole = b.strikes.size() == 3 && b.falls.size() == 3;
	for (size_t k = 0; k < b.strikes.size() && whole; k++)
		whole = b.falls[k].at - b.strikes[k].at == least && b.falls[k].channel == b.strikes[k].channel;
	check(whole && near(b.strikes[2].at, WAIT + 4800), f("a trigger of ten samples plays the whole roll, and each note sounds for LENGTH (%.0f ms)", least / 48.0));

	Bench tiny;
	tiny.notes({0, 4, 7});
	tiny.gate(true);
	tiny.run(1);
	tiny.gate(false);
	tiny.seconds(0.5);
	check(tiny.strikes.size() == 3 && tiny.falls.size() == 3, "one sample is trigger enough");

	Bench held;
	held.notes({0, 4, 7});
	held.in.length = 0.4f;
	held.gate(true);
	held.seconds(1.0);
	const int during = held.sounding();
	const long let = held.now;
	held.gate(false);
	held.seconds(0.5);
	bool together = held.falls.size() == 3;
	for (const auto& k : held.falls)
		together = together && k.at == let;
	check(during == 3 && together, "a gate held longer holds the notes, and a plain hand lets them go as it falls");

	Bench ragged;
	ragged.p.setPlayer(11);
	ragged.notes({0, 4, 7, 12});
	ragged.in.fingers = 1.f;
	ragged.in.loose = 1.f;
	ragged.gate(true);
	ragged.seconds(0.5);
	const long go = ragged.now;
	ragged.gate(false);
	ragged.seconds(0.5);
	long soonest = 1L << 40, latest = 0;
	for (const auto& k : ragged.falls) {
		soonest = std::min(soonest, k.at - go);
		latest = std::max(latest, k.at - go);
	}
	check(ragged.falls.size() == 4 && soonest >= 0 && latest > soonest && latest <= 1920 + 1, f("with FINGERS and LOOSE up the notes are let go raggedly, none more than 40 ms after (%.1f to %.1f ms)", soonest / 48.0, latest / 48.0));
}

TEST(tie_and_change) {
	// a change of notes under a held gate is a new chord
	Bench b;
	b.notes({0, 4, 7});
	b.gate(true);
	b.seconds(0.3);
	b.forget();
	b.notes({0, 5, 9});
	b.seconds(0.3);
	check(b.strikes.size() == 3 && b.falls.size() == 3 && b.sounding() == 3, "with the gate held, a change of notes plays the new chord and lets the old one go");
	b.gate(false);
	b.seconds(0.3);
	check(b.sounding() == 0, "and it is let go with the gate");

	Bench t;
	t.notes({0, 4, 7});
	t.in.tie = true;
	t.gate(true);
	t.seconds(0.3);
	const int kept = t.strikes[0].channel;
	t.forget();
	t.notes({0, 5, 9});
	t.seconds(0.3);
	bool restruck = false, fell = false;
	for (const auto& k : t.strikes)
		restruck = restruck || std::fabs(k.volts) < 1e-4;
	for (const auto& k : t.falls)
		fell = fell || k.channel == kept;
	check(t.strikes.size() == 2 && !restruck && !fell && t.falls.size() == 2 && t.sounding() == 3 && t.out.gate[kept] && t.p.played.tied[0] && !t.p.played.tied[1],
		"TIE: the note that is in both chords is held and not struck again; the other two change");
	t.gate(false);
	t.seconds(0.3);
	check(t.sounding() == 0, "and the tied note is let go with the rest");

	// a slide is not a run of notes
	Bench g;
	g.notes({0, 4, 7});
	g.gate(true);
	g.seconds(0.2);
	g.forget();
	for (int k = 1; k <= 4800; k++) {
		g.in.volts[2] = (7.f + 2.f * k / 4800.f) / 12.f;
		g.run(1);
	}
	const size_t during = g.strikes.size();
	g.seconds(0.2);
	check(during == 0 && g.strikes.size() == 3, "a note that slides is played when it comes to rest, once");

	// the same chord again is played again, tie or no
	Bench r;
	r.notes({0, 4, 7});
	r.in.tie = true;
	r.in.length = 0.8f;
	r.play(0.05, 0.05);
	r.forget();
	r.play(0.05, 0.05);
	check(r.strikes.size() == 3, "the same chord played again while it still sounds is played again, whatever TIE says");
	// across a gap in the gate, while the old notes still sound
	Bench a;
	a.notes({0, 4, 7});
	a.in.tie = true;
	a.in.length = 0.8f;
	a.play(0.05, 0.05);
	a.forget();
	a.notes({0, 5, 9});
	a.play(0.05, 0.05);
	check(a.strikes.size() == 2 && a.sounding() >= 3, "and across a gap in the gate a note still sounding is tied");
}

TEST(pedal) {
	Bench b;
	b.notes({0, 4, 7});
	b.in.pedal = true;
	b.play(0.1, 1.0);
	check(b.sounding() == 3 && b.falls.empty(), "under the pedal nothing is let go");
	b.in.pedal = false;
	b.seconds(0.1);
	check(b.sounding() == 0 && b.falls.size() == 3, "and it all goes when the pedal lifts");

	// struck again under the pedal with no channel to spare: the gate drops first
	Bench d;
	d.notes({0, 4, 7});
	d.in.outChannels = 3;
	d.in.pedal = true;
	d.play(0.1, 0.2);
	d.forget();
	d.play(0.1, 0.2);
	bool dipped = d.strikes.size() == 3 && d.falls.size() == 3;
	for (size_t k = 0; k < d.strikes.size() && dipped; k++)
		dipped = d.strikes[k].at - d.falls[k].at == 96;
	check(dipped && d.sounding() == 3, "a note struck again while it sounds has its gate dropped for 2 ms first");
}

TEST(channels) {
	Bench one;
	one.notes({0, 4, 7});
	one.spanTo(0.1f);
	one.in.outChannels = 1;
	one.play();
	bool all = one.strikes.size() == 3;
	for (size_t k = 0; k < one.strikes.size(); k++)
		all = all && one.strikes[k].channel == 0 && std::fabs(one.strikes[k].volts - one.in.volts[k]) < 1e-6;
	check(all && one.falls.size() == 3 && near(one.strikes[1].at, WAIT + 2400 + 96, 2), "with one channel the chord is played on it, a note at a time:" + one.times());

	// the tails of the last chord ring on where there is room
	Bench b;
	b.notes({0, 4, 7});
	b.in.length = 0.7f;
	b.play(0.05, 0.05);
	b.notes({2, 5, 9});
	b.play(0.05, 0.05);
	bool apart = b.strikes.size() == 6;
	for (size_t k = 0; k < b.strikes.size() && apart; k++)
		apart = b.strikes[k].channel == (int) k;
	check(apart && b.sounding() == 6, "a new chord takes the channels that are silent, and the last one rings on");
	Bench full;
	full.notes({0, 2, 4, 5, 7, 9, 11, 12});
	full.play(0.1, 0.3);
	full.in.outChannels = 99;
	full.play(0.1, 0.3);
	const size_t sixteen = full.strikes.size();
	full.in.outChannels = -4;
	full.spanTo(0.2f);
	full.play(0.5, 0.3);
	bool onOne = full.strikes.size() == 24;
	for (size_t k = 16; k < full.strikes.size(); k++)
		onOne = onOne && full.strikes[k].channel == 0;
	check(sixteen == 16 && onOne && !full.bad && full.sounding() == 0, "eight notes fill the eight channels, and a silly count of channels is held to what there is");
}

TEST(own_gates) {
	Bench b;
	b.notes({0, 4, 7, 12});
	b.spanTo(0.1f);
	b.in.gateChannels = 4;
	b.in.gate[2] = true;
	b.seconds(0.2);
	check(b.strikes.size() == 1 && std::fabs(b.strikes[0].volts - 7 / 12.f) < 1e-6 && b.strikes[0].at == WAIT && b.p.played.count == 1, "with a gate for each note, a gate plays its own note and no other");
	b.forget();
	const long start = b.now;
	b.in.gate[0] = b.in.gate[3] = true;
	b.seconds(0.3);
	check(b.strikes.size() == 2 && b.strikes[0].at - start == WAIT && near(b.strikes[1].at - start, WAIT + 4800) && b.sounding() == 3, "two gates that rise together are a chord, and are rolled");
	b.in.gate[2] = false;
	b.seconds(0.1);
	check(b.sounding() == 2, "and each is let go by its own gate");
	b.forget();
	b.in.gate[1] = true;
	b.run(240);
	b.in.gate[2] = true;
	b.seconds(0.2);
	check(b.strikes.size() == 2 && b.strikes[1].at - b.strikes[0].at == 240, "gates 5 ms apart are two notes, each on its own gate");
}

TEST(built_chords) {
	Bench b;
	b.in.channels = 1;
	b.in.volts[0] = 2 / 12.f;
	b.in.chord = 4; // Triad
	b.in.notes = 5;
	b.spanTo(0.1f);
	b.play();
	auto s = b.byPitch();
	static const float major[5] = {-10, 2, 9, 18, 21};
	bool right = s.size() == 5;
	for (size_t k = 0; k < s.size() && right; k++)
		right = std::fabs(s[k].volts * 12.f - major[k]) < 1e-3;
	check(right, "from one note at V/OCT, the triad over it:" + b.times());

	b.forget();
	b.in.scale = draen::SCALE_MAJOR;
	b.in.inKey = true;
	b.play();
	s = b.byPitch();
	check(s.size() == 5 && std::fabs(s[3].volts * 12.f - 17.f) < 1e-3, "IN KEY: over D in C major the third is a minor one:" + b.times());

	b.forget();
	b.in.inKey = false;
	b.in.scale = draen::SCALE_OFF;
	b.in.notes = 8;
	b.play();
	check(b.strikes.size() == 8, "NOTES at eight plays eight");
	b.forget();
	b.in.notes = 2;
	b.play();
	check(b.strikes.size() == 2, "and at two, two");

	// turning to another chord with the gate held plays it
	Bench c;
	c.in.channels = 1;
	c.in.chord = 4;
	c.gate(true);
	c.seconds(0.2);
	c.forget();
	c.in.chord = 9; // Minor
	c.seconds(0.2);
	check(c.strikes.size() == 5 && c.sounding() == 5, "another chord chosen under a held gate is played");

	// more than one channel: the notes are as they come, held to the scale
	Bench q;
	q.notes({0.4f, 3.6f, 7.2f});
	q.in.chord = 4;
	q.in.scale = draen::SCALE_MAJOR;
	q.play();
	s = q.byPitch();
	check(s.size() == 3 && std::fabs(s[0].volts) < 1e-4 && std::fabs(s[1].volts * 12.f - 4.f) < 1e-3 && std::fabs(s[2].volts * 12.f - 7.f) < 1e-3, "with a chord at V/OCT, CHORD does nothing and SCALE holds each note");
}

TEST(strum) {
	long took[2];
	const float forces[2] = {1.f, 0.2f};
	for (int k = 0; k < 2; k++) {
		Bench b;
		b.notes({0, 4, 7, 12, 16, 19});
		b.in.mode = STRUM;
		b.spanTo(0.05f);
		b.in.touch = 1.f;
		b.in.force = forces[k];
		b.play();
		took[k] = b.strikes.size() == 6 ? b.strikes[5].at - b.strikes[0].at : -1;
	}
	check(near(took[0], std::lround(0.6 * 2400), 2) && near(took[1], std::lround(1.32 * 2400), 2), f("STRUM: a hard stroke crosses in six tenths of SPAN (%.1f ms) and a soft one takes longer (%.1f ms)", took[0] / 48.0, took[1] / 48.0));

	Bench e;
	e.notes({0, 4, 7, 12, 16, 19});
	e.in.mode = STRUM;
	e.spanTo(0.05f);
	e.in.touch = 1.f;
	e.in.voice = 1.f;
	e.in.force = 0.6f;
	e.play();
	bool evenly = e.strikes.size() == 6;
	for (size_t k = 0; k + 2 < e.strikes.size() && evenly; k++)
		evenly = near(e.strikes[k + 1].at - e.strikes[k].at, e.strikes[k + 2].at - e.strikes[k + 1].at) && e.strikes[k].volts < e.strikes[k + 1].volts;
	check(evenly && e.strikes[0].at == WAIT, "and TOUCH bends the stroke, not each string: they stay evenly apart");

	// the back stroke
	Bench b;
	b.notes({0, 4, 7, 12, 16, 19});
	b.in.mode = STRUM;
	b.spanTo(0.05f);
	b.in.backAmount = 0.5f;
	b.in.force = 0.8f;
	b.in.back = true;
	b.seconds(0.3);
	b.in.back = false;
	b.seconds(0.3);
	bool back = b.strikes.size() == 4;
	for (size_t k = 0; k < b.strikes.size() && back; k++)
		back = std::fabs(b.strikes[k].vel - 0.6f) < 1e-5 && b.strikes[k].volts >= 7 / 12.f - 1e-5 && (k == 0 || b.strikes[k].volts < b.strikes[k - 1].volts);
	check(back && b.p.played.back, "a gate at BACK is a stroke the other way: highest first, lighter, and catching only the upper four of six:" + b.times());
	b.forget();
	b.in.backAmount = 0.f;
	b.in.back = true;
	b.seconds(0.3);
	b.in.back = false;
	b.seconds(0.3);
	check(b.strikes.size() == 6 && std::fabs(b.strikes[0].vel - 0.8f) < 1e-5 && b.strikes[0].volts > b.strikes[5].volts, "with BACK at nothing it is as full as the stroke forward");
	b.forget();
	b.in.backAmount = 1.f;
	b.in.back = true;
	b.seconds(0.3);
	b.in.back = false;
	b.seconds(0.3);
	check(b.strikes.size() == 2 && std::fabs(b.strikes[0].vel - 0.4f) < 1e-5, "and all the way up it is two notes at half the force");

	Bench alt;
	alt.notes({0, 4, 7, 12, 16, 19});
	alt.in.mode = STRUM;
	alt.in.direction = ALT;
	alt.spanTo(0.05f);
	alt.in.backAmount = 0.5f;
	alt.play(0.2, 0.2);
	const size_t down = alt.strikes.size();
	alt.play(0.2, 0.2);
	check(down == 6 && alt.strikes.size() == 10 && alt.strikes[6].volts > alt.strikes[9].volts && alt.strikes[6].vel < alt.strikes[0].vel, "ALT: down strokes and back strokes by turns");

	// in HAND a gate at BACK only turns the roll round
	Bench h;
	h.notes({0, 4, 7, 12});
	h.spanTo(0.05f);
	h.in.back = true;
	h.seconds(0.3);
	check(h.strikes.size() == 4 && h.strikes[0].volts > h.strikes[3].volts && h.strikes[0].vel == 1.f, "in HAND, BACK plays every note the other way at full force");
	h.in.back = false;
	h.seconds(0.2);
	check(h.sounding() == 0, "and lets them go when it falls");
}

// The notes of a roll, each at the output for its turn.
static std::string turnsOf(const Bench& b) {
	std::string t;
	for (const Bench::Turn& x : b.turns)
		t += (t.empty() ? "" : " ") + std::to_string(x.turn + 1) + ":" + std::to_string((int) std::lround(x.volts * 12.f));
	return t;
}

TEST(in_turn) {
	Bench b;
	b.notes({0, 4, 7, 11});
	b.spanTo(0.15f);
	b.play();
	bool ordered = b.turns.size() == 4;
	for (size_t i = 1; ordered && i < b.turns.size(); i++)
		ordered = b.turns[i].at > b.turns[i - 1].at;
	check(turnsOf(b) == "1:0 2:4 3:7 4:11" && ordered && b.turnsAstray == 0, "a rising roll: the first note struck has the first turn, and so on up, each at the sample TRIG fires: " + turnsOf(b));
	b.forget();
	b.in.direction = FALL;
	b.play();
	check(turnsOf(b) == "1:11 2:7 3:4 4:0", "a falling roll: the highest note has the first turn: " + turnsOf(b));
	b.forget();
	b.notes({2, 5});
	b.play();
	check(turnsOf(b) == "1:5 2:2" && std::lround(b.out.turnVolts[2] * 12.f) == 4 && std::lround(b.out.turnVolts[3] * 12.f) == 0, "a chord of fewer notes leaves the later turns holding the pitches they had: " + turnsOf(b));
	// all at once: the turns are still the roll's order
	Bench once;
	once.notes({0, 4, 7, 11});
	once.in.direction = FALL;
	once.play();
	const bool together = once.turns.size() == 4 && once.turns[0].at == once.turns[3].at;
	std::sort(once.turns.begin(), once.turns.end(), [](const Bench::Turn& a, const Bench::Turn& c) { return a.turn < c.turn; });
	check(together && turnsOf(once) == "1:11 2:7 3:4 4:0", "with SPAN at nothing every note is struck at once, and each still has the turn the roll would give it: " + turnsOf(once));
	for (int d = 0; d < NUM_DIRECTIONS; d++) {
		Bench way;
		way.notes({0, 4, 7, 11, 14});
		way.in.direction = d;
		way.spanTo(0.2f);
		way.play();
		static const char* const want[NUM_DIRECTIONS] = {"1:0 2:4 3:7 4:11 5:14", "1:14 2:11 3:7 4:4 5:0", "1:0 2:4 3:7 4:11 5:14", "1:0 2:14 3:4 4:11 5:7", "1:7 2:11 3:4 4:14 5:0", "1:0 2:4 3:7 4:11 5:14"};
		check(turnsOf(way) == want[d], std::string(directionName(d)) + ": " + turnsOf(way));
	}
	// the bass apart, a back stroke, and a strum that misses strings
	Bench bass;
	bass.notes({0, 4, 7, 11});
	bass.in.direction = FALL;
	bass.in.bass = 1.f;
	bass.spanTo(0.1f);
	bass.play();
	check(turnsOf(bass) == "1:0 2:11 3:7 4:4", "the bass sent ahead has the first turn: " + turnsOf(bass));
	Bench back;
	back.notes({0, 4, 7, 11});
	back.in.mode = STRUM;
	back.in.backAmount = 1.f;
	back.spanTo(0.1f);
	back.in.back = true;
	back.seconds(0.5);
	back.in.back = false;
	back.seconds(0.5);
	check(turnsOf(back) == "1:11 2:7", "a back stroke that catches two strings: the higher has the first turn and nothing has the third: " + turnsOf(back));
	// a single line: every note is the first of its own roll
	Bench line;
	for (float semi : {0.f, 2.f, 4.f}) {
		line.notes({semi});
		line.play(0.1, 0.1);
	}
	check(turnsOf(line) == "1:0 1:2 1:4", "a single line: each note has the first turn: " + turnsOf(line));
	// TIE: only the notes that are struck have turns
	Bench tie;
	tie.in.tie = true;
	tie.in.length = 1.f;
	tie.notes({0, 4, 7});
	tie.spanTo(0.05f);
	tie.play(0.3, 0.05);
	tie.forget();
	tie.notes({0, 4, 9});
	tie.play(0.3, 0.05);
	check(turnsOf(tie) == "1:9" && tie.trigs == 1, "with TIE on, the one note that changes is the one struck, and has the first turn: " + turnsOf(tie));
	// loudness bending time: the turns follow when the notes are struck
	Bench bent;
	bent.notes({0, 4, 7});
	bent.in.touch = 1.f;
	bent.in.voice = 1.f;
	bent.in.force = 0.6f;
	bent.play();
	bool inOrder = bent.turns.size() == 3 && bent.turns[0].turn == 0 && bent.turns[1].turn == 1 && bent.turns[2].turn == 2 && bent.turns[0].at <= bent.turns[1].at && bent.turns[1].at <= bent.turns[2].at;
	check(inOrder && std::lround(bent.turns[0].volts * 12.f) == 7, "with TOUCH and VOICE up the note brought out is struck first, and so has the first turn: " + turnsOf(bent));
	Bench clear;
	clear.notes({0, 4, 7});
	clear.play();
	clear.p.reset();
	clear.run(1);
	check(clear.out.turnVolts[0] == 0.f && clear.out.turnVolts[2] == 0.f && !clear.out.inTurn[0], "reset: every turn's pitch is 0 V again");
}

TEST(hand_and_screen) {
	Bench b;
	b.notes({0, 4, 7, 12, 16});
	b.spanTo(0.2f);
	b.gate(true);
	b.run(WAIT + 1);
	const float begun = b.out.hand;
	b.run(4800);
	const float half = b.out.hand;
	b.run(4800);
	const float done = b.out.hand;
	b.seconds(0.3);
	check(begun < 0.01f && std::fabs(half - 0.5f) < 0.01f && done > 0.99f && b.out.hand == 1.f, f("HAND follows the roll: %.2f half way, then all the way", half));
	const Played& p = b.p.played;
	check(p.count == 5 && p.serial == 1 && std::fabs(p.took - 0.2f) < 1e-4 && p.at[0] == 0.f && std::fabs(p.at[2] - 0.1f) < 1e-4 && p.loud[4] == 1.f && std::fabs(p.volts[4] - 16 / 12.f) < 1e-6 && !p.back,
		"the screen is given the chord as it was played: each note's time, loudness and pitch");
	float semis[NOTES];
	for (int i = 0; i < p.count; i++)
		semis[i] = p.volts[i] * 12.f;
	check(draen::chordName(semis, p.count) == "C", "and its name can be read from them");
}

TEST(sample_rates) {
	const float rates[4] = {44100.f, 48000.f, 96000.f, 192000.f};
	double when[4][4];
	bool ok = true;
	for (int r = 0; r < 4; r++) {
		Bench b;
		b.sr = rates[r];
		b.p.setPlayer(5);
		b.notes({0, 4, 7, 12});
		b.spanTo(0.15f);
		b.in.touch = 1.f;
		b.in.voice = 1.f;
		b.in.force = 0.7f;
		b.in.fingers = 1.f;
		b.in.loose = 1.f;
		b.in.bass = 0.4f;
		b.play();
		auto s = b.byPitch();
		ok = ok && s.size() == 4 && !b.bad && b.sounding() == 0;
		for (size_t k = 0; k < s.size() && k < 4; k++)
			when[r][k] = s[k].at / (double) rates[r];
	}
	double worst = 0;
	for (int r = 0; r < 4; r++)
		for (int k = 0; k < 4; k++)
			worst = std::max(worst, std::fabs(when[r][k] - when[1][k]));
	check(ok && worst < 0.00005, f("the same chord is played at the same times at 44.1, 48, 96 and 192 kHz (within %.0f millionths of a second)", worst * 1e6));
}

TEST(nothing_goes_wrong) {
	Bench b;
	uint32_t state = 12345;
	auto next = [&]() {
		state = state * 1664525u + 1013904223u;
		return (float) (state >> 8) / 16777216.f;
	};
	for (int round = 0; round < 400; round++) {
		b.sr = round % 7 == 0 ? 22050.f : (round % 5 == 0 ? 192000.f : 48000.f);
		b.in.channels = (int) (next() * 20) - 2;
		b.in.gateChannels = (int) (next() * 20) - 2;
		b.in.velChannels = (int) (next() * 20) - 2;
		for (int i = 0; i < NOTES; i++) {
			b.in.volts[i] = next() < 0.05f ? NAN : (next() < 0.05f ? 1e30f : 12.f * (next() - 0.5f));
			b.in.gate[i] = next() < 0.5f;
			b.in.vel[i] = next() < 0.05f ? NAN : 3.f * next() - 1.f;
		}
		b.in.back = next() < 0.3f;
		b.in.pedal = next() < 0.2f;
		b.in.mode = (int) (next() * 4) - 1;
		b.in.direction = (int) (next() * 10) - 2;
		b.in.span = next() < 0.05f ? NAN : 2.f * next() - 0.5f;
		b.in.curve = 4.f * next() - 2.f;
		b.in.bass = 4.f * next() - 2.f;
		b.in.force = next() < 0.05f ? NAN : 2.f * next() - 0.5f;
		b.in.voice = 4.f * next() - 2.f;
		b.in.swell = 4.f * next() - 2.f;
		b.in.touch = 2.f * next() - 0.5f;
		b.in.fingers = 2.f * next() - 0.5f;
		b.in.loose = 2.f * next() - 0.5f;
		b.in.backAmount = 2.f * next() - 0.5f;
		b.in.length = next() < 0.05f ? NAN : 0.6f * next();
		b.in.tie = next() < 0.5f;
		b.in.outChannels = (int) (next() * 14) - 3;
		b.in.chord = (int) (next() * 30) - 5;
		b.in.notes = (int) (next() * 14) - 3;
		b.in.scale = (int) (next() * 14) - 2;
		b.in.root = (int) (next() * 16) - 2;
		b.in.inKey = next() < 0.5f;
		if (round % 50 == 0)
			b.p.setPlayer((uint32_t) (next() * 4e9f));
		b.run(200 + (long) (next() * 3000));
	}
	check(!b.bad && b.strikes.size() > 300, f("four hundred rounds of nonsense: every pitch finite and every loudness from 0 to 1 (%.0f notes)", (double) b.strikes.size()));
	b.in = Input();
	b.sr = 48000.f;
	b.seconds(6.0);
	check(b.sounding() == 0 && b.strikes.size() == b.falls.size(), "and with everything taken away every gate has fallen");

	Bench z;
	z.notes({0, 4, 7});
	z.gate(true);
	for (int k = 0; k < 4800; k++)
		z.p.process(z.in, k % 2 ? 0.f : NAN, z.out);
	check(std::isfinite(z.out.hand), "a sample time of nothing or of nonsense is taken for 48 kHz");
}

TEST(cost) {
	Bench b;
	b.notes({0, 2, 4, 5, 7, 9, 11, 12});
	b.spanTo(0.1f);
	b.in.fingers = b.in.loose = b.in.touch = 1.f;
	b.in.scale = draen::SCALE_MAJOR;
	const auto t0 = std::chrono::steady_clock::now();
	for (int k = 0; k < 100; k++) {
		b.gate(true);
		b.run(4800);
		b.gate(false);
		b.run(4800);
	}
	const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / 960000.0;
	std::printf("  eight notes in a scale: %.0f ns a sample, %.2f%% of one core at 48 kHz\n", ns, ns * 48000 / 1e7);
	check(ns < 5000.0 && b.strikes.size() == 800, "it costs little");
}

int main() {
	RUN(laws);
	RUN(chord_notes);
	RUN(roll);
	RUN(curve);
	RUN(on_the_gate);
	RUN(touch);
	RUN(swell_and_bass);
	RUN(fingers);
	RUN(single_lines);
	RUN(wander);
	RUN(length_and_triggers);
	RUN(tie_and_change);
	RUN(pedal);
	RUN(channels);
	RUN(own_gates);
	RUN(built_chords);
	RUN(strum);
	RUN(in_turn);
	RUN(hand_and_screen);
	RUN(sample_rates);
	RUN(nothing_goes_wrong);
	RUN(cost);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
