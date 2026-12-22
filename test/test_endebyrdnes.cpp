// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
// Tests for Endebyrdnes's sequencer (src/seq).
#include "../src/seq/Endebyrdnes.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
using namespace endeb;

static int checks = 0, failures = 0;
static void check(bool ok, const char* what) {
	checks++;
	if (!ok) {
		failures++;
		std::printf("FAIL  %s\n", what);
	}
}
static bool near(float a, float b, float tol = 1e-4f) { return std::fabs(a - b) <= tol; }

static const float SR = 48000.f;
static void run(Player& p, float seconds) {
	for (int i = 0; i < (int) (seconds * SR); i++)
		p.process(1.f / SR);
}
// The order of steps over some clocks.
static std::string order(int length, int mode, int clocks, uint32_t seed = 1) {
	Step steps[MAX_STEPS];
	Player p;
	p.rng.seed(seed);
	std::string s;
	for (int i = 0; i < clocks; i++) {
		p.clock(steps, length, mode, SCALE_CHROMATIC, 0, 0.5f);
		s += (char) ('a' + p.current);
	}
	return s;
}

int main() {
	// ---- scales
	check(inScale(48, SCALE_MAJOR, 0) && !inScale(49, SCALE_MAJOR, 0) && inScale(49, SCALE_MAJOR, 1), "scales: C is in C major, C# is not, but it is in C# major");
	check(snapToScale(49, SCALE_MAJOR, 0) == 48 && snapToScale(54, SCALE_MAJOR, 0) == 53 && snapToScale(51, SCALE_MAJOR, 0) == 50,
	      "notes outside the scale go to the nearest inside, the lower on a tie");
	bool all = true;
	for (int sc = 0; sc < NUM_SCALES; sc++)
		for (int root = 0; root < 12; root++)
			for (int n = 0; n < 108; n++) {
				int q = snapToScale(n, sc, root);
				all = all && inScale(q, sc, root) && std::abs(q - n) <= 3 && snapToScale(q, sc, root) == q;
			}
	check(all, "every scale and root: lands in the scale within three semitones and stays there");
	check(snapToScale(61, SCALE_CHROMATIC, 5) == 61, "chromatic changes nothing");
	check(near(noteVolts(48), 0.f) && near(noteVolts(60), 1.f) && near(noteVolts(41), -7.f / 12.f), "C4 is 0 V, one volt per octave");

	// ---- order of play
	check(order(4, MODE_FORWARD, 9) == "abcdabcda", "forward: first to last, round again");
	check(order(4, MODE_REVERSE, 9) == "dcbadcbad", "reverse: last to first");
	check(order(4, MODE_PINGPONG, 10) == "abcdcbabcd", "ping-pong: there and back without repeating the ends");
	check(order(1, MODE_PINGPONG, 3) == "aaa" && order(2, MODE_PINGPONG, 4) == "abab", "ping-pong with one or two steps");
	{
		std::string r = order(8, MODE_RANDOM, 400);
		int count[8] = {};
		for (char c : r) count[c - 'a']++;
		bool spread = true;
		for (int c : count) spread = spread && c > 20;
		check(spread && order(8, MODE_RANDOM, 400, 2) != r, "random: every step gets its turn, differently each time");
		std::string w = order(8, MODE_WALK, 400);
		bool stepwise = w[0] == 'a';
		bool ups = false, downs = false;
		for (size_t i = 1; i < w.size(); i++) {
			int d = (w[i] - w[i - 1] + 8) % 8;
			stepwise = stepwise && (d == 1 || d == 7);
			ups = ups || d == 1;
			downs = downs || d == 7;
		}
		check(stepwise && ups && downs, "random walk: always to a neighbouring step, either way, wrapping at the ends");
	}
	{
		// shortening the sequence while it plays
		Step steps[MAX_STEPS];
		Player p;
		for (int i = 0; i < 7; i++) p.clock(steps, 16, MODE_FORWARD, 0, 0, 0.5f);
		check(p.current == 6, "(seven clocks in, it is on step 7)");
		p.clock(steps, 4, MODE_FORWARD, 0, 0, 0.5f);
		check(p.current == 0, "shortened past where it is, forward starts again from the first step");
		p.reset();
		check(p.current == -1, "a reset puts it back as it began at once: no step is the current one");
		p.clock(steps, 4, MODE_FORWARD, 0, 0, 0.5f);
		check(p.current == 0, "after a reset the next clock plays the first step");
		p.clock(steps, 4, MODE_FORWARD, 0, 0, 0.5f);
		p.reset();
		p.clock(steps, 4, MODE_REVERSE, 0, 0, 0.5f);
		check(p.current == 3, "in reverse, a reset goes to the last step");
	}

	// ---- what a step puts out
	{
		Step steps[MAX_STEPS];
		steps[0].active = true; steps[0].note = 60; steps[0].vel = 0.5f;
		steps[2].active = true; steps[2].note = 49; steps[2].vel = 1.f; steps[2].gate = 0.5f;
		Player p;
		// a clock every 0.25 s, GATE knob at 50%
		p.clock(steps, 4, MODE_FORWARD, SCALE_MAJOR, 0, 0.5f);
		check(p.gate && p.trigger() && near(p.pitch, 1.f) && near(p.vel, 5.f), "a step plays: gate and trigger up, its pitch and velocity at the outputs");
		run(p, 0.0015f);
		check(p.gate && !p.trigger(), "the trigger lasts a millisecond");
		run(p, 0.2485f);
		p.clock(steps, 4, MODE_FORWARD, SCALE_MAJOR, 0, 0.5f); // step 2: a rest
		check(!p.gate && !p.trigger() && near(p.pitch, 1.f) && near(p.vel, 5.f), "a rest: no gate or trigger, pitch and velocity stay where they were");
		run(p, 0.25f);
		p.clock(steps, 4, MODE_FORWARD, SCALE_MAJOR, 0, 0.5f); // step 3
		check(p.gate && near(p.pitch, 0.f) && near(p.vel, 10.f), "the next note: C# is pulled into C major");
		// gate length: period 0.25 s x knob 0.5 x the step's 0.5 = 62.5 ms
		run(p, 0.060f);
		bool stillUp = p.gate;
		run(p, 0.005f);
		check(stillUp && !p.gate, "GATE: the knob's share of the clock, times the step's own share");
		p.clock(steps, 4, MODE_FORWARD, SCALE_CHROMATIC, 0, 0.5f);
		run(p, 0.25f);
		p.clock(steps, 4, MODE_FORWARD, SCALE_CHROMATIC, 0, 0.5f);
		p.clock(steps, 4, MODE_FORWARD, SCALE_CHROMATIC, 0, 0.5f);
		p.clock(steps, 4, MODE_FORWARD, SCALE_CHROMATIC, 0, 0.5f);
		check(near(p.pitch, 1.f / 12.f), "with the scale chromatic the same step plays its own C#");
	}
	{
		// full-length gates tie
		Step steps[MAX_STEPS];
		steps[0].active = steps[1].active = true;
		steps[3].active = true; steps[3].gate = 0.5f;
		Player p;
		p.clock(steps, 4, MODE_FORWARD, 0, 0, 1.f);
		run(p, 0.2f);
		check(p.gate, "GATE at full: the gate is still up when the next clock comes");
		p.clock(steps, 4, MODE_FORWARD, 0, 0, 1.f);
		check(p.gate && p.trigger(), "into another note it stays up (tied), and the trigger still fires");
		run(p, 0.2f);
		p.clock(steps, 4, MODE_FORWARD, 0, 0, 1.f); // rest
		check(!p.gate, "into a rest it drops");
		run(p, 0.2f);
		p.clock(steps, 4, MODE_FORWARD, 0, 0, 1.f); // step 4, half length
		run(p, 0.15f);
		check(!p.gate, "a step with a shorter gate of its own is not tied");
		Player q;
		q.clock(steps, 4, MODE_FORWARD, 0, 0, 1.f);
		run(q, 0.2f);
		q.clock(steps, 4, MODE_FORWARD, 0, 0, 1.f);
		run(q, 2.f);
		check(!q.gate, "the clock stops on a tied note: the gate lets go");
		Player r;
		r.clock(steps, 4, MODE_FORWARD, 0, 0, 0.f);
		check(r.gate, "GATE at zero still gives a gate");
		run(r, 0.002f);
		check(!r.gate, "of one millisecond");
	}
	{
		// probability
		Step steps[MAX_STEPS];
		steps[0].active = true; steps[0].prob = 0.25f;
		Player p;
		int played = 0;
		for (int i = 0; i < 4000; i++) {
			p.clock(steps, 1, MODE_FORWARD, 0, 0, 0.5f);
			if (p.trigger()) played++;
			run(p, 0.002f);
		}
		check(played > 850 && played < 1150, "PROB at 25%: the step plays about one time in four");
		steps[0].prob = 0.f;
		played = 0;
		for (int i = 0; i < 200; i++) { p.clock(steps, 1, MODE_FORWARD, 0, 0, 0.5f); if (p.trigger()) played++; run(p, 0.002f); }
		check(played == 0, "at zero, never");
		steps[0].prob = 1.f;
		played = 0;
		for (int i = 0; i < 200; i++) { p.clock(steps, 1, MODE_FORWARD, 0, 0, 0.5f); if (p.trigger()) played++; run(p, 0.002f); }
		check(played == 200, "at full, always");
	}
	// ---- ratchets
	{
		Step steps[MAX_STEPS];
		steps[0].active = steps[1].active = true;
		steps[1].ratchet = 4;
		Player p;
		// Counts gates and triggers starting over `seconds`, and notes when each trigger began.
		struct Count { int gates, trigs; std::vector<float> at; bool gateAtEnd; };
		auto watch = [&](float seconds) {
			Count c = {0, 0, {}, false};
			bool g = p.gate, t = p.trigger();
			if (g) c.gates++;
			if (t) { c.trigs++; c.at.push_back(0.f); }
			for (int i = 0; i < (int) (seconds * SR); i++) {
				p.process(1.f / SR);
				if (p.gate && !g) c.gates++;
				if (p.trigger() && !t) { c.trigs++; c.at.push_back((i + 1) / SR); }
				g = p.gate;
				t = p.trigger();
			}
			c.gateAtEnd = p.gate;
			return c;
		};
		p.clock(steps, 2, MODE_FORWARD, 0, 0, 0.5f);
		run(p, 0.1f);
		p.clock(steps, 2, MODE_FORWARD, 0, 0, 0.5f); // step 2, four ratchets, clocks 0.1 s apart
		Count c = watch(0.0999f);
		check(c.gates == 4 && c.trigs == 4, "a step with four ratchets gives four gates and four triggers");
		check(c.at.size() == 4 && near(c.at[1], 0.025f, 0.0005f) && near(c.at[2], 0.05f, 0.0005f) && near(c.at[3], 0.075f, 0.0005f),
		      "the ratchets are evenly spaced across the step");
		check(!c.gateAtEnd, "at half length the last ratchet's gate is down before the next clock");
		run(p, 0.0001f);
		p.clock(steps, 2, MODE_FORWARD, 0, 0, 0.5f);
		c = watch(0.0999f);
		check(c.gates == 1 && c.trigs == 1, "the next step, with no ratchets, sounds once");
		run(p, 0.0001f);
		p.clock(steps, 2, MODE_FORWARD, 0, 0, 1.f); // ratchets at full length
		c = watch(0.0999f);
		check(c.gates == 4 && c.trigs == 4 && c.gateAtEnd && p.held, "at full length the ratchets still sound apart, and the last holds into the next step");
		run(p, 0.0001f);
		p.clock(steps, 2, MODE_FORWARD, 0, 0, 0.5f);
		run(p, 0.1f);
		p.clock(steps, 2, MODE_FORWARD, 0, 0, 0.5f); // ratchets again, but the next clock comes early
		run(p, 0.03f);
		p.clock(steps, 2, MODE_FORWARD, 0, 0, 0.5f);
		c = watch(0.2f);
		check(c.trigs == 1, "a clock that comes early cuts the ratchets short");
		steps[1].ratchet = 99;
		steps[1].prob = 0.f;
		p.clock(steps, 2, MODE_FORWARD, 0, 0, 0.5f);
		c = watch(0.1f);
		check(c.trigs == 0, "a step that does not play has no ratchets either");
	}

	// ---- more scales
	{
		bool rooted = true, sized = true, distinct = true, named = true;
		for (int a = 0; a < NUM_SCALES; a++) {
			int n = 0;
			for (int i = 0; i < 12; i++)
				n += inScale(i, a, 0);
			rooted = rooted && inScale(0, a, 0);
			sized = sized && n >= 5;
			named = named && scaleName(a)[0] && scaleShort(a)[0] && std::string(scaleShort(a)).size() <= 9;
			for (int b = a + 1; b < NUM_SCALES; b++) {
				bool same = true;
				for (int i = 0; i < 12; i++)
					same = same && inScale(i, a, 0) == inScale(i, b, 0);
				distinct = distinct && !same && std::string(scaleName(a)) != scaleName(b);
			}
		}
		check(NUM_SCALES == 36 && rooted && sized && named, "36 scales, each with its root, at least five notes, and names that fit the panel");
		check(distinct, "no two scales are the same");
		check(SCALE_WHOLE_TONE == 11 && SCALE_MINOR_PENTATONIC == 9, "the first twelve scales keep their places, so saved patches keep their scale");
		auto notes = [](int scale) { std::string s; for (int i = 0; i < 12; i++) if (inScale(i, scale, 0)) s += (char) (i < 10 ? '0' + i : 'a' + i - 10); return s; };
		check(notes(SCALE_HIRAJOSHI) == "02378" && notes(SCALE_DOUBLE_HARMONIC) == "014578b" && notes(SCALE_ENIGMATIC) == "01468ab" && notes(SCALE_DIMINISHED_HW) == "0134679a",
		      "Hirajoshi, double harmonic, enigmatic and half-whole diminished have the right notes");
	}
	// ---- ratchet probability: the chance that a step ratchets at all
	{
		Step steps[MAX_STEPS];
		steps[0].active = true;
		steps[0].ratchet = 4;
		int ratcheted = 0, single = 0, other = 0;
		auto play = [&](float chance, int rounds) {
			steps[0].ratchetProb = chance;
			ratcheted = single = other = 0;
			Player p;
			p.rng.seed(7);
			p.clock(steps, 1, MODE_FORWARD, 0, 0, 0.5f);
			run(p, 0.1f);
			for (int r = 0; r < rounds; r++) {
				p.clock(steps, 1, MODE_FORWARD, 0, 0, 0.5f);
				int trigs = 0;
				bool t = false;
				for (int i = 0; i < 4800; i++) {
					if (p.trigger() && !t) trigs++;
					t = p.trigger();
					p.process(1.f / SR);
				}
				if (trigs == 4) ratcheted++;
				else if (trigs == 1) single++;
				else other++;
			}
		};
		play(1.f, 100);
		check(ratcheted == 100, "ratchet probability at full: the step always ratchets");
		play(0.f, 100);
		check(single == 100, "at zero it always sounds as a single note");
		play(0.5f, 400);
		check(other == 0 && ratcheted > 160 && ratcheted < 240, "at half, about half the time it ratchets in full and otherwise it is one note, never in between");
		steps[0].ratchetProb = 0.f;
		Player p;
		p.clock(steps, 1, MODE_FORWARD, 0, 0, 1.f);
		check(p.held && p.gate, "a ratchet that does not happen leaves an ordinary note, tied at full length");
	}

	// ---- clock division and multiplication
	{
		// Steps per clock pulse over some pulses 0.1 s apart, as a string of counts.
		auto steps = [](int rate, int pulses, std::vector<float>* times = NULL) {
			ClockScaler s;
			std::string out;
			float now = 0.f;
			for (int p = 0; p < pulses; p++) {
				int n = 0;
				if (s.clock(rate)) { n++; if (times) times->push_back(now); }
				for (int i = 0; i < 4800; i++) {
					now += 1.f / SR;
					if (s.process(1.f / SR)) { n++; if (times) times->push_back(now); }
				}
				out += (char) ('0' + n);
			}
			return out;
		};
		check(steps(RATE_STRAIGHT, 6) == "111111", "at x1 every clock is a step");
		check(steps(RATE_STRAIGHT - 1, 6) == "101010" && steps(RATE_STRAIGHT - 3, 9) == "100010001", "divided by 2 and by 4, starting on the first clock");
		check(steps(0, 33) == std::string("1000000000000000") + "1000000000000000" + "1", "divided by 16");
		check(steps(RATE_STRAIGHT + 1, 5) == "12222" && steps(RATE_STRAIGHT + 3, 4) == "1444", "multiplied by 2 and by 4, once the time between clocks is known");
		check(steps(NUM_RATES - 1, 3) == std::string("1") + (char) ('0' + 16) + (char) ('0' + 16), "multiplied by 16");
		std::vector<float> at;
		steps(RATE_STRAIGHT + 2, 3, &at); // x3
		check(at.size() == 7 && near(at[2] - at[1], 0.1f / 3.f, 0.0005f) && near(at[3] - at[2], 0.1f / 3.f, 0.0005f) && near(at[4] - at[3], 0.1f / 3.f, 0.0005f),
		      "multiplied steps are evenly spaced, and run evenly into the next clock");
		ClockScaler s;
		s.clock(1); // divided by 8
		s.clock(1);
		s.reset();
		check(s.clock(1), "after a reset the next clock steps, whatever the division");
		check(!s.clock(1) && !s.clock(RATE_STRAIGHT - 1) && s.clock(RATE_STRAIGHT - 1), "changing the division part-way does not leave it waiting longer than the new one");
		check(std::string(rateName(RATE_STRAIGHT)) == "\xc3\x97" "1" && rateRatio(0) == -16 && rateRatio(NUM_RATES - 1) == 16 && rateRatio(99) == 16, "the rates run from a sixteenth to sixteen times");
	}

	// ---- noticing that the clock has stopped and started again
	{
		ClockScaler s;
		check(s.stalled() && s.justStarted(), "before any clock it counts as stopped");
		for (int k = 0; k < 4; k++) {
			s.clock(RATE_STRAIGHT);
			for (int i = 0; i < 4800; i++) s.process(1.f / SR);
		}
		check(!s.stalled() && !s.justStarted(), "a clock ticking steadily is neither stopped nor just started");
		for (int i = 0; i < 4800 * 3; i++) s.process(1.f / SR);
		check(s.stalled(), "no pulse for more than two and a half periods: stopped");
		s.clock(RATE_STRAIGHT);
		for (int i = 0; i < 480; i++) s.process(1.f / SR);
		check(!s.stalled() && s.justStarted() && near(s.period, 0.1f, 0.001f), "its first pulse back: just started, and the stop was not taken for a slow clock");
		for (int i = 0; i < 4320; i++) s.process(1.f / SR);
		s.clock(RATE_STRAIGHT);
		for (int i = 0; i < 4800; i++) s.process(1.f / SR);
		check(!s.justStarted(), "150 ms on it is ticking steadily again");

		// A slow clock: slower than the half second that counts as stopped before anything is known.
		for (int samples : {28800, 48000, 72000, 144000}) {
			ClockScaler slow;
			std::string name = "a clock every " + std::to_string(samples / 48000.f).substr(0, 3) + " s: ";
			slow.clock(RATE_STRAIGHT);
			for (int i = 0; i < samples; i++) slow.process(1.f / SR);
			slow.clock(RATE_STRAIGHT);
			const float want = samples / SR, tol = 0.005f * want; // time is counted in single precision, a sample at a time
			check(near(slow.period, want, tol), (name + "its time is known from the second pulse").c_str());
			bool ticking = true;
			for (int k = 0; k < 3; k++) {
				for (int i = 0; i < samples; i++) {
					slow.process(1.f / SR);
					ticking = ticking && !slow.stalled();
				}
				slow.clock(RATE_STRAIGHT);
			}
			check(ticking && near(slow.period, want, tol), (name + "it is never taken for stopped between pulses").c_str());
			for (int i = 0; i < 9600; i++) slow.process(1.f / SR);
			check(!slow.justStarted(), (name + "nor for just started").c_str());
			// multiplied by 2, the extra step falls halfway
			for (int i = 0; i < samples - 9600; i++) slow.process(1.f / SR);
			int extra = 0, at = -1;
			slow.clock(RATE_STRAIGHT + 1);
			for (int i = 0; i < samples; i++)
				if (slow.process(1.f / SR)) { extra++; at = i; }
			check(extra == 1 && std::abs(at - samples / 2) < 0.005f * samples, (name + "multiplied by 2, the second step falls halfway").c_str());
		}
		// The clock slows to a third of its speed: taken for a stop once, then learnt.
		ClockScaler drop;
		for (int k = 0; k < 4; k++) {
			drop.clock(RATE_STRAIGHT);
			for (int i = 0; i < 4800; i++) drop.process(1.f / SR);
		}
		for (int i = 0; i < 9600; i++) drop.process(1.f / SR);
		drop.clock(RATE_STRAIGHT);
		check(near(drop.period, 0.1f, 0.001f), "a wait three times as long is taken for a stop the first time");
		for (int i = 0; i < 14400; i++) drop.process(1.f / SR);
		drop.clock(RATE_STRAIGHT);
		check(near(drop.period, 0.3f, 0.001f), "the same wait again: the clock is simply slower");
		for (int i = 0; i < 13000; i++) drop.process(1.f / SR);
		check(!drop.stalled(), "and it is no longer taken for stopped");
		// Stopped for a long time and started again at the old speed: the stop is never learnt.
		ClockScaler stop;
		for (int k = 0; k < 4; k++) {
			stop.clock(RATE_STRAIGHT);
			for (int i = 0; i < 4800; i++) stop.process(1.f / SR);
		}
		for (int i = 0; i < 5 * 48000; i++) stop.process(1.f / SR);
		stop.clock(RATE_STRAIGHT);
		for (int i = 0; i < 4800; i++) stop.process(1.f / SR);
		stop.clock(RATE_STRAIGHT);
		check(near(stop.period, 0.1f, 0.001f) && !stop.stalled(), "a stop of five seconds and a start at the old speed leaves the time as it was");
	}

	// ---- accumulators
	{
		Step st;
		st.note = 50;
		check(stepNote(st, 0) == 50 && stepNote(st, 5) == 50, "a step with no accumulator notes always plays its own");
		check(toggleAcc(st, 55) && toggleAcc(st, 52) && toggleAcc(st, 57) && !toggleAcc(st, 50) && st.accCount == 3, "notes are added to a step's accumulator; its own note cannot be");
		std::string s;
		for (int p = 0; p < 9; p++) s += (char) ('A' + stepNote(st, p) - 50);
		check(s == "ACFHACFHA", "each pass plays the next note up, whatever order they were chosen in, then back to the step's own");
		Step down;
		down.note = 60;
		toggleAcc(down, 53); toggleAcc(down, 58); toggleAcc(down, 55);
		s.clear();
		for (int p = 0; p < 5; p++) s += (char) ('A' + 60 - stepNote(down, p));
		check(s == "ACFHA", "notes chosen below go downwards");
		toggleAcc(st, 48); toggleAcc(st, 45);
		s.clear();
		for (int p = 0; p < 7; p++) s += (char) ('A' + stepNote(st, p) - 45);
		check(s == "FHKMDAF", "with notes both sides: up through those above, then down through those below, then back");
		check(toggleAcc(st, 52) && st.accCount == 4 && stepNote(st, 1) == 55, "choosing a note again takes it out");
		Step full;
		bool room = true;
		for (int i = 1; i <= MAX_ACC; i++) room = room && toggleAcc(full, NOTE_C4 + i);
		check(room && !toggleAcc(full, NOTE_C4 + 40) && full.accCount == MAX_ACC, "a step holds 16 accumulator notes and no more");

		Step steps[MAX_STEPS];
		steps[0].active = steps[1].active = true;
		steps[0].note = 48;
		toggleAcc(steps[0], 50); toggleAcc(steps[0], 52);
		steps[1].note = 60;
		Player p;
		s.clear();
		for (int i = 0; i < 8; i++) {
			p.clock(steps, 2, MODE_FORWARD, SCALE_CHROMATIC, 0, 0.5f);
			s += (char) ('a' + (int) std::round(p.pitch * 12.f));
		}
		check(s == "amcmemam", "played: step one climbs a note each time round while step two stays put");
		p.reset();
		p.clock(steps, 2, MODE_FORWARD, SCALE_CHROMATIC, 0, 0.5f);
		check(near(p.pitch, 0.f), "a reset puts the accumulators back to the first note");
		steps[0].prob = 0.f;
		p.reset();
		for (int i = 0; i < 4; i++) p.clock(steps, 2, MODE_FORWARD, SCALE_CHROMATIC, 0, 0.5f);
		steps[0].prob = 1.f;
		p.clock(steps, 2, MODE_FORWARD, SCALE_CHROMATIC, 0, 0.5f);
		check(near(p.pitch, 4.f / 12.f), "a pass on which the step does not sound still counts");
		p.reset();
		p.clock(steps, 2, MODE_FORWARD, SCALE_MAJOR, 1, 0.5f);
		p.clock(steps, 2, MODE_FORWARD, SCALE_MAJOR, 1, 0.5f);
		p.clock(steps, 2, MODE_FORWARD, SCALE_MAJOR, 1, 0.5f);
		check(near(p.pitch, 1.f / 12.f), "accumulator notes are held to the scale like any other (D in C# major plays C#)");
	}
	// ---- ratchets on every Nth pass
	{
		Step steps[MAX_STEPS];
		steps[0].active = true;
		steps[0].ratchet = 3;
		auto pattern = [&](int every, int rounds) {
			steps[0].ratchetEvery = every;
			Player p;
			std::string s;
			p.clock(steps, 1, MODE_FORWARD, 0, 0, 0.5f);
			run(p, 0.1f);
			p.reset();
			for (int r = 0; r < rounds; r++) {
				p.clock(steps, 1, MODE_FORWARD, 0, 0, 0.5f);
				int trigs = 0;
				bool t = false;
				for (int i = 0; i < 4800; i++) {
					if (p.trigger() && !t) trigs++;
					t = p.trigger();
					p.process(1.f / SR);
				}
				s += (char) ('0' + trigs);
			}
			return s;
		};
		check(pattern(1, 4) == "3333", "ratchet every pass");
		check(pattern(2, 6) == "131313", "every 2nd pass: plain, then ratcheted");
		check(pattern(4, 8) == "11131113", "every 4th pass");
		steps[0].ratchetProb = 0.f;
		check(pattern(2, 4) == "1111", "ratchet probability still applies on the passes that would ratchet");
	}

	// ---- moving notes onto a scale
	{
		Step st;
		st.note = 49; // C#
		toggleAcc(st, 51); toggleAcc(st, 52); toggleAcc(st, 54); toggleAcc(st, 48);
		snapStep(st, SCALE_MAJOR, 0);
		// C# to C; D# to D; E stays; F# to F; C lands on the step's own note and goes
		check(st.note == 48 && st.accCount == 3 && stepNote(st, 1) == 50 && stepNote(st, 2) == 52 && stepNote(st, 3) == 53,
		      "a step moved onto a scale: its note and accumulator notes move, and one that lands on another is dropped");
		Step same = st;
		snapStep(same, SCALE_MAJOR, 0);
		check(same.note == st.note && same.accCount == st.accCount, "notes already in the scale stay where they are");
		snapStep(st, SCALE_CHROMATIC, 0);
		check(st.note == 48 && st.accCount == 3, "chromatic moves nothing");
	}

	// ---- the grid's rows are the scale's notes
	{
		std::string s;
		for (int r = 0; r < 12; r++) s += std::to_string(scaleNoteAt(r, 4, SCALE_MINOR_PENTATONIC, 0)) + " ";
		check(s == "48 51 53 55 58 60 63 65 67 70 72 75 ", "C minor pentatonic from C4: twelve rows climb through nearly two and a half octaves");
		check(scaleNoteAt(0, 4, SCALE_CHROMATIC, 0) == 48 && scaleNoteAt(11, 4, SCALE_CHROMATIC, 0) == 59, "chromatic from C: the twelve semitones, as before");
		check(scaleNoteAt(0, 3, SCALE_MAJOR, 2) == 38 && scaleNoteAt(7, 3, SCALE_MAJOR, 2) == 50 && scaleNoteAt(2, 3, SCALE_MAJOR, 2) == 42, "D major starts on D, with its F# on the third row");
		bool round = true, climbs = true;
		for (int sc = 0; sc < NUM_SCALES; sc++)
			for (int root = 0; root < 12; root += 5)
				for (int r = -9; r < 30; r++) {
					int n = scaleNoteAt(r, 4, sc, root);
					round = round && inScale(n, sc, root) && scaleRow(n, 4, sc, root) == r;
					climbs = climbs && scaleNoteAt(r + 1, 4, sc, root) > n;
				}
		check(round, "every row of every scale is a note of it, and the note's row is that row (below and above the view too)");
		check(climbs, "rows always climb");
		check(scaleRow(47, 4, SCALE_MAJOR, 0) == -1 && scaleRow(72, 4, SCALE_MAJOR, 0) == 14 && scaleRow(49, 4, SCALE_MAJOR, 0) == 0, "notes out of view have rows off the grid; a note off the scale has its nearest note's row");
		check(scaleNoteAt(11, MAX_OCTAVE, SCALE_CHROMATIC, 11) <= MAX_NOTE, "the highest row there can be is within the note range");
	}

	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
