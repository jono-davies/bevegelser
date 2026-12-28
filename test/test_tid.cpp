// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tíd's time, checked by counting samples: that with nothing asked of it the
// player is on the click, that each knob moves it as far as it says, that no
// pulse is lost or doubled, that a player is the same from RESET every time,
// and what its timing comes to as a spectrum.
#include "../src/tid/Player.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <string>
#include <vector>

using namespace tid;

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

enum { CLICK = 5, RESET = 6, JACKS = 7 };

struct Rig {
	Player p;
	Controls c;
	Input in;
	Output o;
	double rate;
	long n = 0;
	std::vector<long> rise[JACKS], fall[JACKS];
	bool was[JACKS] = {};
	double every = 0.0, nextPulse = 0.0; // a patched clock: a pulse every so many samples
	std::vector<long> pulses;
	std::vector<double> offs;            // how far each beat fell, in beats, as the player has it
	long beatsSeen = 0;

	explicit Rig(double r = 48000.0) : rate(r) {
		p.setRate(r);
		c.follow = 0.5f;
	}
	bool level(int j) const { return j == CLICK ? o.click : (j == RESET ? o.reset : o.out[j]); }
	void step() {
		in.clock = false;
		if (every > 0.0 && (double) n >= nextPulse) {
			in.clock = true;
			pulses.push_back(n);
			nextPulse += every;
		}
		p.process(c, in, o);
		in.reset = false;
		for (int j = 0; j < JACKS; j++) {
			const bool up = level(j);
			if (up && !was[j])
				rise[j].push_back(n);
			if (!up && was[j])
				fall[j].push_back(n);
			was[j] = up;
		}
		if (p.beatsPlayed() != beatsSeen) {
			beatsSeen = p.beatsPlayed();
			offs.push_back(p.offBeats());
		}
		n++;
	}
	void run(long samples) {
		for (long i = 0; i < samples; i++)
			step();
	}
	void beats(int count) {
		const size_t want = rise[BEAT].size() + (size_t) count;
		for (long guard = 0; rise[BEAT].size() < want && guard < 400000000L; guard++)
			step();
	}
	void clock(double samples) {
		c.clocked = true;
		every = samples;
		nextPulse = (double) n;
	}
	void forget() {
		for (int j = 0; j < JACKS; j++) {
			rise[j].clear();
			fall[j].clear();
		}
		pulses.clear();
		offs.clear();
	}
	// how far a rise of one jack is from the nearest rise of another, in samples: under 0 is early
	long from(int j, size_t k, int other) const {
		long best = 1L << 40;
		for (long t : rise[other])
			if (std::labs(rise[j][k] - t) < std::labs(best))
				best = rise[j][k] - t;
		return best;
	}
	long gap(int j, size_t k) const { return rise[j][k] - rise[j][k - 1]; }
};

// With nothing asked of it, the player is on the click, and the bar is counted out evenly.
TEST(on_the_click) {
	const double rates[3] = {44100.0, 48000.0, 96000.0};
	const double tempos[6] = {120.0, 97.3, 133.333, 60.0, 300.0, 20.0};
	for (double rate : rates)
		for (double tempo : tempos) {
			Rig r(rate);
			r.c.tempo = tempo;
			const int count = tempo < 30.0 ? 6 : 48;
			r.run((long) (rate * 60.0 / tempo * count) + 10);
			bool on = r.rise[BEAT].size() == r.rise[CLICK].size() && (int) r.rise[BEAT].size() >= count;
			for (size_t k = 0; k < r.rise[BEAT].size() && k < r.rise[CLICK].size(); k++)
				on = on && r.rise[BEAT][k] == r.rise[CLICK][k];
			check(on, f("at %.0f Hz and %.3f beats a minute every beat is on the click, to the sample (%zu beats)", rate, tempo, r.rise[BEAT].size()));
			const double period = rate * 60.0 / tempo;
			bool even = true;
			for (size_t k = 0; k < r.rise[SIXTEENTH].size(); k++)
				even = even && std::fabs((double) r.rise[SIXTEENTH][k] - period * 0.25 * (double) k) <= 1.0;
			for (size_t k = 0; k < r.rise[TRIPLET].size(); k++)
				even = even && std::fabs((double) r.rise[TRIPLET][k] - period / 3.0 * (double) k) <= 1.0;
			for (size_t k = 0; k < r.rise[EIGHTH].size(); k++)
				even = even && std::fabs((double) r.rise[EIGHTH][k] - period * 0.5 * (double) k) <= 1.0;
			for (size_t k = 0; k < r.rise[BAR].size(); k++)
				even = even && std::fabs((double) r.rise[BAR][k] - period * 4.0 * (double) k) <= 1.0;
			const size_t b = r.rise[BEAT].size();
			even = even && r.rise[EIGHTH].size() >= 2 * b - 1 && r.rise[TRIPLET].size() >= 3 * b - 2 && r.rise[SIXTEENTH].size() >= 4 * b - 3 && r.rise[BAR].size() == (b + 3) / 4;
			check(even, f("and two, three and four to the beat fall evenly, a bar every four (%.0f Hz, %.3f)", rate, tempo));
		}
}

// Everything turned up, for an hour: nothing lost, nothing doubled, nothing run together.
TEST(counted_for_an_hour) {
	Rig r(12000.0);
	r.c.tempo = 240.0;
	r.c.follow = 0.3f;
	r.c.wander = r.c.loose = r.c.shape = r.c.swing = 1.f;
	r.c.lean = 1.f;
	r.c.feel = -0.7f;
	r.c.phrase = 2;
	const long hour = 12000L * 3600L;
	for (long i = 0; i < hour; i++) {
		if (i % 60000 == 0)
			r.in.loud = (float) ((i / 60000) % 5) * 2.5f;
		r.step();
	}
	const long b = r.p.fired(BEAT);
	check(b > 12000 && b < 20000, f("an hour at 240 with everything turned up: %ld beats", b));
	check(std::labs(r.p.fired(EIGHTH) - 2 * b) <= 1 && std::labs(r.p.fired(TRIPLET) - 3 * b) <= 2 && std::labs(r.p.fired(SIXTEENTH) - 4 * b) <= 3,
		f("two, three and four to every beat: %ld, %ld, %ld", r.p.fired(EIGHTH), r.p.fired(TRIPLET), r.p.fired(SIXTEENTH)));
	check(std::labs(r.p.fired(BAR) - (b + 3) / 4) <= 1, f("a bar to every four: %ld", r.p.fired(BAR)));
	bool apart = true;
	long least = 1L << 40;
	for (int j = 0; j < OUTS; j++) {
		apart = apart && (long) r.rise[j].size() == r.p.fired(j);
		for (size_t k = 1; k < r.rise[j].size(); k++)
			least = std::min(least, r.gap(j, k));
	}
	check(apart, "every pulse given is a rise at its jack: none ran into the one before");
	check(least >= 18, f("and no two of a jack's are closer than a millisecond and a half (%ld samples at 12 kHz)", least));
}

// FEEL: where it likes to sit.
TEST(feel) {
	const float feels[4] = {1.f, -1.f, 1.f / 3.f, -0.5f};
	for (float feel : feels) {
		Rig r;
		r.c.feel = feel;
		r.beats(40);
		r.run(12000); // (so that the click it is ahead of has fallen too)
		const long off = r.from(BEAT, r.rise[BEAT].size() - 1, CLICK);
		const double want = -(double) feel * 24000.0 / 8.0;
		check(std::fabs((double) off - want) <= 1.5, f("FEEL at %.2f: the beat settles %.1f ms %s the click (%ld samples, for %.0f)", feel, std::fabs(want) / 48.0, feel > 0.f ? "ahead of" : "behind", off, want));
		check(std::fabs(r.o.off - (float) (-feel * 1.25f)) < 0.01f, f("and OFF is %.3f V", r.o.off));
	}
}

// FOLLOW: how much of an error is taken off the next beat.
TEST(follow) {
	check(std::fabs(Player::followGain(0.f)) < 1e-9 && std::fabs(Player::followGain(5.f / 12.f) - 0.5) < 1e-6 && std::fabs(Player::followGain(0.5f) - 0.6) < 1e-6 && std::fabs(Player::followGain(5.f / 6.f) - 1.0) < 1e-6 && std::fabs(Player::followGain(1.f) - 1.6) < 1e-6,
		"FOLLOW: nothing at nothing, six tenths at half, all of it at five sixths, 1.6 at the top");
	struct Case { float knob; double share; } cases[3] = {{5.f / 12.f, 0.5}, {5.f / 6.f, 1.0}, {1.f, 1.6}};
	for (const Case& k : cases) {
		Rig r;
		r.c.follow = k.knob;
		r.beats(8);
		r.forget();
		r.c.feel = 1.f; // from on the click, to an eighth of a beat ahead: an error of 3,000 samples
		r.beats(6);
		bool ok = true;
		std::string got;
		for (int i = 1; i <= 4; i++) {
			const double want = -3000.0 * (1.0 - std::pow(1.0 - k.share, (double) i));
			const long off = r.from(BEAT, (size_t) i, CLICK);
			ok = ok && std::fabs((double) off - want) <= 2.0;
			got += f("%s%ld", i > 1 ? ", " : "", off);
		}
		check(ok, f("with %.1f of an error taken off each beat, 3,000 samples to go are gone as they should be (%s)", k.share, got.c_str()));
	}
	{
		// at full, held on the click whatever the tempo in its head does
		Rig r(12000.0);
		r.c.tempo = 300.0;
		r.c.follow = 5.f / 6.f;
		r.c.wander = 1.f;
		r.beats(3000);
		double most = 0.0;
		for (double o : r.offs)
			most = std::max(most, std::fabs(o));
		check(most <= 0.2 + 1e-6 && most > 0.05, f("FOLLOW full, WANDER full, 3,000 beats: never more than a fifth of a beat from the click (%.3f)", most));
	}
	{
		// deaf: free to leave, and not told when the click's tempo changes
		Rig r(12000.0);
		r.c.tempo = 300.0;
		r.c.follow = 0.f;
		r.c.wander = 1.f;
		r.beats(2000);
		const long apart = std::labs((long) r.rise[CLICK].size() - (long) r.rise[BEAT].size());
		check(apart >= 2, f("FOLLOW at nothing, WANDER full: after 2,000 beats it is %ld beats from the click", apart));
		Rig q;
		q.c.follow = 0.f;
		q.beats(4);
		q.c.tempo = 150.0;
		q.beats(8);
		check(q.gap(BEAT, q.rise[BEAT].size() - 1) == 24000 && q.gap(CLICK, q.rise[CLICK].size() - 1) == 19200, "and it does not hear the click change tempo");
		for (int way = -1; way <= 1; way += 2) {
			Rig s;
			s.c.follow = 0.f;
			s.c.feel = (float) way;
			s.beats(42);
			const double ratio = 24000.0 / (double) s.gap(BEAT, s.rise[BEAT].size() - 1);
			check(way > 0 ? ratio > 1.15 && ratio < 1.3 : ratio < 0.87 && ratio > 0.75, f("deaf, FEEL %s: after forty beats its tempo has crept to %.2f of what it was", way > 0 ? "ahead" : "behind", ratio));
		}
	}
}

// A change of the click's tempo is taken up over a few beats.
TEST(a_new_tempo) {
	for (int ext = 0; ext < 2; ext++) {
		Rig r;
		if (ext)
			r.clock(24000.0);
		r.beats(8);
		if (ext)
			r.every = 19200.0;
		else
			r.c.tempo = 150.0;
		r.forget();
		r.beats(24);
		r.run(12000);
		int caught = -1;
		for (size_t k = 0; k < r.rise[BEAT].size(); k++)
			if (std::labs(r.from(BEAT, k, CLICK)) >= 240)
				caught = (int) k;
		check(caught >= 1 && caught <= 8, f("the %s click goes from 120 to 150: the beat is within 5 ms of it again after %d beats", ext ? "patched" : "inner", caught + 1));
		check(std::labs(r.gap(BEAT, r.rise[BEAT].size() - 1) - 19200) <= 2, "and its beats are the new length");
	}
}

// LEAN: what loudness does.
TEST(lean) {
	for (int way = -1; way <= 1; way += 2) {
		Rig r;
		r.c.follow = 0.f;
		r.c.lean = (float) way;
		r.in.loud = 5.f;
		r.beats(12);
		const long gap = r.gap(BEAT, r.rise[BEAT].size() - 1);
		const double want = way > 0 ? 24000.0 / 1.25 : 24000.0 * 1.25;
		check(std::fabs((double) gap - want) <= 30.0, f("LEAN full %s, 5 V of sound, deaf: a beat is %ld samples (%.0f is a quarter %s)", way > 0 ? "right" : "left", gap, want, way > 0 ? "faster" : "slower"));
		check(std::fabs(r.o.tempo - (float) way * 0.3219f) < 0.005f, f("and TEMPO says so: %.3f V", r.o.tempo));
	}
	{
		Rig r;
		r.c.lean = 1.f;
		r.in.loud = 5.f;
		r.beats(40);
		r.run(12000);
		const long off = r.from(BEAT, r.rise[BEAT].size() - 1, CLICK);
		check(std::fabs((double) off + 8000.0) <= 40.0, f("held half way by FOLLOW, it gets a third of a beat ahead and stays there (%ld samples)", off));
		r.in.loud = 0.f;
		r.beats(40);
		check(std::labs(r.from(BEAT, r.rise[BEAT].size() - 1, CLICK)) <= 2, "and falls back onto the click when it is quiet");
	}
	{
		Rig r;
		r.c.lean = 1.f;
		r.beats(12);
		check(r.from(BEAT, r.rise[BEAT].size() - 1, CLICK) == 0, "with no sound, LEAN does nothing");
	}
}

// SHAPE: easing toward the end of the phrase.
TEST(shape) {
	Rig r;
	r.c.follow = 0.f;
	r.c.shape = 1.f;
	r.c.phrase = 1;
	r.beats(13);
	bool ok = true;
	const double want[4] = {24000.0 * std::pow(2.0, -0.37851 * 0.45455), 0.0, 24000.0 * std::pow(2.0, -0.37851 * 0.09091), 24000.0 * 1.3};
	std::string got;
	for (int k = 1; k <= 12; k++) {
		const long gap = r.gap(BEAT, (size_t) k);
		const int pos = (k - 1) % 4;
		ok = ok && std::fabs((double) gap - (pos == 1 ? want[0] : want[pos])) <= 3.0;
		if (k <= 4)
			got += f("%s%ld", k > 1 ? ", " : "", gap);
	}
	check(ok, f("SHAPE full on a phrase of one bar, deaf: the last beat is three tenths longer than the click's, the same each phrase (%s)", got.c_str()));
	Rig q;
	q.c.shape = 1.f;
	q.c.phrase = 4;
	q.beats(64);
	long least = 0, most = 0;
	for (size_t k = 16; k < q.rise[BEAT].size(); k++) {
		least = std::min(least, q.from(BEAT, k, CLICK));
		most = std::max(most, q.from(BEAT, k, CLICK));
	}
	check(most > 2000 && least < -500 && most < 12000, f("held half way, over four bars it falls behind toward the end and makes it up after (%ld to %ld samples)", least, most));
}

// SWING, and its straightening.
TEST(swing) {
	check(std::fabs(Player::swingAt(1.f, 120.0, true) - 0.75) < 1e-9 && std::fabs(Player::swingAt(0.f, 120.0, true) - 0.5) < 1e-9 && std::fabs(Player::swingAt(1.f, 210.0, true) - 0.625) < 1e-9 && std::fabs(Player::swingAt(1.f, 300.0, true) - 0.5) < 1e-9 && std::fabs(Player::swingAt(1.f, 300.0, false) - 0.75) < 1e-9 && std::fabs(Player::swingAt(1.f, 60.0, true) - 7.0 / 9.0) < 1e-9,
		"SWING full is three to one at 120, five to three at 210 and even at 300; plain, it is three to one at any tempo; never over three and a half to one");
	struct Case { double tempo; bool eases; double s; } cases[4] = {{120.0, true, 0.75}, {210.0, true, 0.625}, {300.0, true, 0.5}, {210.0, false, 0.75}};
	for (const Case& k : cases) {
		Rig r;
		r.c.tempo = k.tempo;
		r.c.swing = 1.f;
		r.c.swingEases = k.eases;
		r.beats(9);
		const double period = 48000.0 * 60.0 / k.tempo;
		bool ok = true;
		for (size_t b = 1; b + 1 < r.rise[BEAT].size(); b++) {
			const double at = (double) r.rise[BEAT][b];
			auto has = [&](int j, double where) {
				for (long t : r.rise[j])
					if (std::fabs((double) t - (at + where * period)) <= 1.5)
						return true;
				return false;
			};
			ok = ok && has(EIGHTH, k.s) && has(SIXTEENTH, 0.5 * k.s) && has(SIXTEENTH, k.s) && has(SIXTEENTH, 0.5 * (1.0 + k.s)) && has(TRIPLET, 1.0 / 3.0) && has(TRIPLET, 2.0 / 3.0);
		}
		check(ok, f("at %.0f, %s: the off-beat eighth at %.3f of the beat, the sixteenths with it, the triplets left even", k.tempo, k.eases ? "easing" : "plain", k.s));
	}
}

// LOOSE: the hand.
TEST(loose) {
	Rig r;
	r.c.tempo = 300.0;
	r.c.loose = 1.f;
	r.beats(2001);
	r.run(4000);
	long least = 0, most = 0;
	double sum = 0.0, sq = 0.0, lag = 0.0;
	std::vector<double> d;
	for (size_t k = 1; k + 1 < r.rise[BEAT].size(); k++)
		d.push_back((double) r.from(BEAT, k, CLICK));
	for (double x : d) {
		least = std::min(least, (long) x);
		most = std::max(most, (long) x);
		sum += x;
	}
	const double mean = sum / (double) d.size();
	for (size_t k = 0; k < d.size(); k++) {
		sq += (d[k] - mean) * (d[k] - mean);
		if (k)
			lag += (d[k] - mean) * (d[k - 1] - mean);
	}
	check(most <= 961 && least >= -961 && most > 300 && least < -300, f("LOOSE full: beats fall up to a tenth of a beat early and late, and no further (%ld to %ld samples of 9,600)", least, most));
	check(std::fabs(lag / sq) < 0.08, f("and what the hand got wrong is not carried on: one beat's error says nothing of the next (%.3f)", lag / sq));
	std::printf("  (LOOSE full at 300: beats spread %.1f ms about %.1f ms)\n", std::sqrt(sq / (double) d.size()) / 48.0, mean / 48.0);
	Rig q;
	q.c.loose = 1.f;
	q.c.pulseLength = 2;
	q.c.swing = 1.f;
	q.beats(200);
	bool down = true;
	for (int j = 0; j < OUTS; j++)
		down = down && (long) q.rise[j].size() == q.p.fired(j);
	check(down, "with pulses half a step long, each is down again before the next of its jack");
}

// A player is the same from RESET every time; another player is another.
TEST(the_same_every_time) {
	auto take = [](int player, bool fresh, uint32_t seed, bool again) {
		Rig r;
		r.c.tempo = 300.0;
		r.c.feel = 1.f / 3.f;
		r.c.wander = 0.2f;
		r.c.loose = 0.2f;
		r.c.player = player;
		r.c.newTake = fresh;
		r.c.take = seed;
		r.beats(40);
		if (again) {
			r.run(300); // (a pulse still up when RESET comes is not a new rise)
			const long at = r.n;
			r.in.reset = true;
			r.forget();
			r.beats(40);
			for (int j = 0; j < OUTS; j++)
				for (long& t : r.rise[j])
					t -= at;
		}
		std::vector<long> all;
		for (int j = 0; j < OUTS; j++)
			all.insert(all.end(), r.rise[j].begin(), r.rise[j].end());
		return all;
	};
	const std::vector<long> first = take(0, false, 1, false);
	check(first == take(0, false, 99, true) && first == take(0, false, 5, false), "player 1, forty beats: the same to the sample after RESET, and in another module");
	check(first != take(1, false, 1, false) && take(1, false, 1, false) != take(7, false, 1, false), "player 2 is another, and player 8 another again");
	check(take(0, true, 7, false) != take(0, true, 8, false) && take(0, true, 7, false) == take(0, true, 7, false) && take(0, true, 7, false) != first, "\"a new take each time\": each take is its own");
	Rig r;
	r.c.wander = 0.2f;
	r.c.loose = 0.2f;
	r.c.tempo = 300.0;
	r.beats(30);
	std::vector<long> a = r.rise[SIXTEENTH];
	r.c.run = false;
	r.run(1000);
	r.c.run = true;
	const long at = r.n;
	r.forget();
	r.beats(30);
	a.erase(a.begin()); // (the first, at the top, the rig sees only the second time)
	std::vector<long> b = r.rise[SIXTEENTH];
	b.erase(b.begin());
	for (long& t : b)
		t -= at;
	a.resize(std::min(a.size(), b.size()));
	b.resize(a.size());
	check(a == b && a.size() > 100, "and RUN off and on again is the same take from the top");
}

// A clock patched in.
TEST(a_patched_clock) {
	const int ppbs[3] = {1, 4, 24};
	for (int ppb : ppbs) {
		Rig r;
		r.c.pulses = ppb;
		r.c.clocked = true;
		r.run(1000);
		check(r.rise[BEAT].empty() && r.rise[CLICK].empty() && r.p.waiting() && r.rise[RESET].size() == 1, f("%d to the beat: with a cable and no pulses it waits, RESET given", ppb));
		r.clock(24000.0 / ppb);
		r.beats(33);
		bool on = r.rise[BEAT][0] == 1000 && r.rise[CLICK][0] == 1000;
		for (size_t k = 1; k < r.rise[BEAT].size(); k++)
			on = on && std::labs(r.rise[BEAT][k] - (1000 + 24000 * (long) k)) <= 1;
		check(on && r.rise[CLICK].size() == r.rise[BEAT].size(), f("%d to the beat: the first pulse is beat one, and every beat after is on the click's", ppb));
		const size_t b = r.rise[BEAT].size();
		check(r.rise[SIXTEENTH].size() >= 4 * b - 4 - (ppb == 1 ? 3 : 1) && r.rise[BAR].size() == (b + 3) / 4, f("%d to the beat: the sixteenths are laid out once two pulses have come (%zu for %zu beats)", ppb, r.rise[SIXTEENTH].size(), b));
	}
	{
		// it stops, and comes back
		Rig r;
		r.clock(24000.0);
		r.beats(6);
		r.every = 0.0;
		const size_t had = r.rise[BEAT].size();
		r.run(24000 * 3);
		check(r.p.waiting() && r.rise[BEAT].size() <= had + 2 && !r.o.out[BEAT] && !r.o.click && r.o.tempo == 0.f && r.o.off == 0.f, f("the clock stops: it plays what it expected (%zu more) and waits, every jack at nothing", r.rise[BEAT].size() - had));
		const long at = r.n + 500;
		r.every = 24000.0;
		r.nextPulse = (double) at;
		const size_t before = r.rise[BEAT].size();
		r.beats(8);
		bool on = r.rise[BEAT][before] == at;
		for (size_t k = before; k < r.rise[BEAT].size(); k++)
			on = on && std::labs(r.rise[BEAT][k] - (at + 24000 * (long) (k - before))) <= 1;
		check(on, "and when it starts again the next beat falls on its first pulse, and the rest follow");
		check(r.rise[BAR].size() == (r.rise[BEAT].size() + 3) / 4, "with the bar counted on from where it was");
	}
	{
		// carry on alone
		Rig r;
		r.c.carryOn = true;
		r.c.clocked = true;
		r.beats(4);
		check(r.gap(BEAT, 3) == 24000 && !r.p.waiting(), "\"carry on alone\": with a cable and no pulses it goes at TEMPO");
		r.clock(19200.0);
		r.beats(20);
		long least = 1L << 40, most = 0;
		for (size_t k = 4; k < r.rise[BEAT].size(); k++) {
			least = std::min(least, r.gap(BEAT, k));
			most = std::max(most, r.gap(BEAT, k));
		}
		const size_t last = r.rise[BEAT].size() - 1;
		long toPulse = 1L << 40;
		for (long t : r.pulses)
			if (std::labs(r.rise[BEAT][last] - t) < std::labs(toPulse))
				toPulse = r.rise[BEAT][last] - t;
		check(least > 9600 && most < 38400 && std::labs(toPulse) < 240 && r.p.external(), f("pulses come, at 150: it takes them up without a beat lost or doubled (beats of %ld to %ld samples) and is on them within twenty (%ld)", least, most, toPulse));
		r.every = 0.0;
		r.beats(30);
		check(!r.p.waiting() && !r.p.external() && std::labs(r.gap(BEAT, r.rise[BEAT].size() - 1) - 24000) <= 2, "they stop: it goes on alone, and is back at TEMPO");
	}
	{
		// a reset just after a pulse belongs with it
		Rig r;
		r.clock(24000.0);
		r.beats(5);
		r.step();
		while (!r.in.clock)
			r.step();
		r.run(9);
		r.in.reset = true;
		r.forget();
		const long at = r.n;
		r.beats(6);
		// (BEAT is still up from the pulse, which is beat one's own: BAR and the count say the bar began)
		check(r.rise[BAR][0] == at && r.rise[RESET][0] == at && std::labs(r.rise[BEAT][0] - (at - 10 + 24000)) <= 12 && std::labs(r.rise[BEAT][5] - (at - 10 + 6 * 24000)) <= 1 && r.rise[BAR].size() == 2 && r.rise[BAR][1] == r.rise[BEAT][3],
			f("a RESET ten samples after a pulse: that pulse is beat one, the bar begins at once, and the next beat is on the next pulse (%ld from it)", r.rise[BEAT][0] - (at - 10 + 24000)));
	}
	{
		// the cable comes out
		Rig r;
		r.clock(19200.0);
		r.beats(6);
		r.c.clocked = false;
		r.every = 0.0;
		r.beats(30);
		check(!r.p.waiting() && std::labs(r.gap(BEAT, r.rise[BEAT].size() - 1) - 24000) <= 2, "the cable comes out: it goes on to its own click, and comes to TEMPO");
	}
}

// RUN, RESET, and the lengths of the pulses.
TEST(run_and_reset) {
	Rig r;
	r.c.run = false;
	r.run(5000);
	bool quiet = true;
	for (int j = 0; j < JACKS; j++)
		quiet = quiet && r.rise[j].empty();
	check(quiet && r.o.tempo == 0.f && r.o.off == 0.f, "not running: every jack at nothing");
	r.c.run = true;
	r.run(30000);
	check(r.rise[RESET].size() == 1 && r.rise[RESET][0] == 5000 && r.fall[RESET][0] == 5048 && r.rise[BAR][0] == 5000 && r.rise[BEAT][0] == 5000 && r.rise[CLICK][0] == 5000 && r.rise[SIXTEENTH][0] == 5000, "RUN goes on: RESET for a millisecond, and the first beat of the bar at once at every jack");
	check(r.fall[BEAT][0] - r.rise[BEAT][0] == 48 && r.fall[CLICK][0] - r.rise[CLICK][0] == 48, "pulses a millisecond long");
	r.in.reset = true;
	const long at = r.n;
	r.forget();
	r.run(100000);
	check(r.rise[RESET].size() == 1 && r.rise[RESET][0] == at && r.rise[BAR][0] == at && r.rise[BEAT][1] == at + 24000 && r.p.bar() == 2, "RESET: the same, from the top");
	r.c.run = false;
	r.run(10);
	check(!r.o.out[BEAT] && !r.o.click && !r.o.reset, "RUN goes off: every jack falls at once");
	for (int mode = 1; mode <= 2; mode++) {
		Rig q;
		q.c.pulseLength = mode;
		q.run(24000 * 9);
		const long beat = q.fall[BEAT][1] - q.rise[BEAT][1], sixteenth = q.fall[SIXTEENTH][1] - q.rise[SIXTEENTH][1], bar = q.fall[BAR][0] - q.rise[BAR][0], click = q.fall[CLICK][1] - q.rise[CLICK][1];
		if (mode == 1)
			check(beat == 240 && sixteenth == 240 && bar == 240 && click == 240, "pulses of 5 ms");
		else
			check(std::labs(beat - 12000) <= 1 && std::labs(sixteenth - 3000) <= 1 && std::labs(bar - 48000) <= 1 && std::labs(click - 12000) <= 1, f("pulses half a step: BEAT high for half a beat, 16TH for an eighth of one, BAR for two beats (%ld, %ld, %ld)", beat, sixteenth, bar));
	}
	{
		Rig q;
		q.c.beats = 3;
		q.c.phrase = 2;
		q.beats(13);
		check(q.rise[BAR].size() == 5 && q.rise[BAR][1] == 72000 && q.p.phraseBeats() >= 0, "BEATS at three: a bar every three");
	}
}

static void fft(std::vector<double>& re, std::vector<double>& im) {
	const size_t n = re.size();
	for (size_t i = 1, j = 0; i < n; i++) {
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1)
			j ^= bit;
		j ^= bit;
		if (i < j) {
			std::swap(re[i], re[j]);
			std::swap(im[i], im[j]);
		}
	}
	for (size_t len = 2; len <= n; len <<= 1) {
		const double ang = -2.0 * 3.14159265358979323846 / (double) len;
		for (size_t i = 0; i < n; i += len)
			for (size_t k = 0; k < len / 2; k++) {
				const double wr = std::cos(ang * (double) k), wi = std::sin(ang * (double) k);
				const double xr = re[i + k + len / 2] * wr - im[i + k + len / 2] * wi, xi = re[i + k + len / 2] * wi + im[i + k + len / 2] * wr;
				re[i + k + len / 2] = re[i + k] - xr;
				im[i + k + len / 2] = im[i + k] - xi;
				re[i + k] += xr;
				im[i + k] += xi;
			}
	}
}

// What the beats' distances from the click come to as a spectrum, set down as it is found.
// Power in each octave of frequency (cycles a beat), and the slope from one octave to the next:
// a slope of 0 is flat, as plain chance is; -1 is 1/f.
TEST(the_spectrum) {
	struct Case { const char* name; float follow, feel, wander, loose; } cases[3] = {
		{"as it comes", 0.5f, 1.f / 3.f, 0.2f, 0.2f}, {"WANDER full, no LOOSE", 0.5f, 0.f, 1.f, 0.f}, {"LOOSE full, no WANDER", 0.5f, 0.f, 0.f, 1.f}};
	for (const Case& k : cases) {
		Rig r(2000.0);
		r.c.tempo = 300.0;
		r.c.follow = k.follow;
		r.c.feel = k.feel;
		r.c.wander = k.wander;
		r.c.loose = k.loose;
		const size_t seg = 8192, segs = 16;
		while (r.offs.size() < seg * segs + 64)
			r.step();
		std::vector<double> power(seg / 2, 0.0);
		for (size_t s = 0; s < segs; s++) {
			std::vector<double> re(seg), im(seg, 0.0);
			double mean = 0.0;
			for (size_t i = 0; i < seg; i++)
				mean += r.offs[64 + s * seg + i];
			mean /= (double) seg;
			for (size_t i = 0; i < seg; i++)
				re[i] = (r.offs[64 + s * seg + i] - mean) * (0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * (double) i / (double) seg));
			fft(re, im);
			for (size_t i = 1; i < seg / 2; i++)
				power[i] += re[i] * re[i] + im[i] * im[i];
		}
		// octaves: bins 2-3, 4-7, ... 2048-4095
		std::vector<double> oct;
		for (size_t lo = 2; lo < seg / 2; lo *= 2) {
			double sum = 0.0;
			for (size_t i = lo; i < 2 * lo && i < seg / 2; i++)
				sum += power[i];
			oct.push_back(std::log(sum / (double) lo) / std::log(2.0));
		}
		std::string slopes;
		bool finite = true;
		for (size_t i = 1; i < oct.size(); i++) {
			slopes += f("%s%.2f", i > 1 ? " " : "", oct[i] - oct[i - 1]);
			finite = finite && std::isfinite(oct[i]);
		}
		std::printf("  (%s: slope by octave, from 1 in 4,096 beats up to 1 in 2: %s)\n", k.name, slopes.c_str());
		const double low = (oct[3] - oct[0]) / 3.0;
		check(finite, std::string(k.name) + ": the spectrum is a number in every octave");
		check(std::fabs(low) < 0.45, f("%s: over the slowest octaves it is flat, not a power law that keeps rising (%.2f an octave)", k.name, low));
	}
}

// Whatever comes in, what goes out is a number, and nothing is lost count of.
TEST(whatever_comes_in) {
	Rig r;
	uint32_t s = 12345;
	auto rnd = [&]() {
		s = s * 1664525u + 1013904223u;
		return (float) (s >> 8) / 16777216.f;
	};
	bool finite = true;
	float most = 0.f;
	for (long i = 0; i < 48000L * 120; i++) {
		if (i % 3001 == 0) {
			r.c.tempo = 1.0 + 2000.0 * rnd() * rnd();
			r.c.follow = rnd() * 1.4f - 0.2f;
			r.c.feel = rnd() * 4.f - 2.f;
			r.c.wander = rnd() * 3.f - 1.f;
			r.c.loose = rnd() * 3.f - 1.f;
			r.c.lean = rnd() * 4.f - 2.f;
			r.c.shape = rnd() * 3.f - 1.f;
			r.c.swing = rnd() * 3.f - 1.f;
			r.c.phrase = (int) (rnd() * 40.f) - 4;
			r.c.beats = (int) (rnd() * 14.f) - 2;
			r.c.pulses = (int) (rnd() * 40.f) - 4;
			r.c.player = (int) (rnd() * 20.f) - 5;
			r.c.pulseLength = (int) (rnd() * 5.f) - 1;
			r.c.clocked = rnd() < 0.5f;
			r.c.carryOn = rnd() < 0.5f;
			r.c.newTake = rnd() < 0.5f;
			r.c.swingEases = rnd() < 0.5f;
			r.c.run = rnd() < 0.9f;
			r.every = rnd() < 0.3f ? 0.0 : 1.0 + 30000.0 * rnd() * rnd();
			r.nextPulse = (double) r.n;
			r.in.loud = rnd() < 0.1f ? NAN : (rnd() < 0.1f ? 1e30f : rnd() * 30.f - 5.f);
			if (rnd() < 0.2f)
				r.in.reset = true;
			if (rnd() < 0.05f)
				r.p.setRate(rnd() < 0.5f ? 44100.0 : 192000.0);
		}
		r.step();
		finite = finite && std::isfinite(r.o.tempo) && std::isfinite(r.o.off);
		most = std::max(most, std::max(std::fabs(r.o.tempo), std::fabs(r.o.off)));
	}
	check(finite && most <= 5.f, f("two minutes of everything at once: TEMPO and OFF are numbers within 5 V (%.2f)", most));
	Rig q;
	q.run(48000 * 4);
	check(q.rise[BEAT].size() == 8, "and a fresh one after it is as it should be");
}

TEST(what_it_costs) {
	Rig r;
	r.c.tempo = 300.0;
	r.c.wander = r.c.loose = r.c.swing = r.c.shape = 1.f;
	r.c.lean = 0.5f;
	r.in.loud = 3.f;
	const auto start = std::chrono::steady_clock::now();
	double sink = 0.0;
	for (int i = 0; i < 48000 * 20; i++) {
		r.p.process(r.c, r.in, r.o);
		sink += r.o.tempo + (r.o.out[BEAT] ? 1.0 : 0.0);
	}
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (300 beats a minute with everything turned up, at 48 kHz: %.3f%% of one core; sum %.0f)\n", 100.0 * seconds / 20.0, sink);
	check(seconds / 20.0 < 0.01, "it costs under 1% of a core");
}

int main() {
	RUN(on_the_click);
	RUN(counted_for_an_hour);
	RUN(feel);
	RUN(follow);
	RUN(a_new_tempo);
	RUN(lean);
	RUN(shape);
	RUN(swing);
	RUN(loose);
	RUN(the_same_every_time);
	RUN(a_patched_clock);
	RUN(run_and_reset);
	RUN(the_spectrum);
	RUN(whatever_comes_in);
	RUN(what_it_costs);
	std::printf("tid: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
