// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Pìob's engine, checked by numbers: that the nine notes are where the pipes'
// scale puts them, that the chanter never stops while there is air, that notes
// are parted by gracing and by nothing else, that the bag's pressure pulls the
// four reeds apart, and that the drones beat when a slide is off.
#include "../src/piob/Pipes.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <string>
#include <vector>

using namespace piob;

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

static const int WRITTEN[NOTES] = {-2, 0, 2, 4, 5, 7, 9, 10, 12}; // semitones from low A

struct Rig {
	Pipes p;
	Controls c;
	Output o;
	float rate;
	bool keep = true;
	std::vector<float> chanter, tenor1, tenor2, bass, lowA, pressure, hz[REEDS];
	std::vector<signed char> sounding, melody, ornament;
	std::vector<char> gracing, note, cut, choke, on[REEDS];
	explicit Rig(float r = 48000.f) : rate(r) {
		p.setRate(r);
		p.rng.seed(777u);
		c.gatePatched = true;
	}
	int size() const { return (int) chanter.size(); }
	void step() {
		p.process(c, o);
		if (!keep)
			return;
		chanter.push_back(o.chanter);
		tenor1.push_back(o.tenor[0]);
		tenor2.push_back(o.tenor[1]);
		bass.push_back(o.bass);
		lowA.push_back(o.lowA);
		pressure.push_back(o.pressure);
		sounding.push_back((signed char) o.sounding);
		melody.push_back((signed char) o.melody);
		ornament.push_back((signed char) o.ornament);
		gracing.push_back(o.gracing);
		note.push_back(o.note);
		cut.push_back(o.cut);
		choke.push_back(o.choke);
		for (int r = 0; r < REEDS; r++) {
			on[r].push_back(o.on[r]);
			hz[r].push_back(o.hz[r]);
		}
	}
	void run(float seconds) {
		const long n = std::lround((double) seconds * rate);
		for (long i = 0; i < n; i++)
			step();
	}
	void clear() {
		chanter.clear(); tenor1.clear(); tenor2.clear(); bass.clear(); lowA.clear(); pressure.clear();
		sounding.clear(); melody.clear(); ornament.clear(); gracing.clear(); note.clear(); cut.clear(); choke.clear();
		for (int r = 0; r < REEDS; r++) {
			on[r].clear();
			hz[r].clear();
		}
	}
	// PLAY on, and wait until the pipes have settled
	void strikeIn() {
		c.play = true;
		keep = false;
		run(8.f);
		keep = true;
	}
	void write(int note) { c.pitch = LOW_A_VOLTS + WRITTEN[note] / 12.f; }
	// a note struck: the gate up for `on` seconds and down for `off`
	void play(int note, float on_, float off) {
		write(note);
		c.gate = true;
		run(on_);
		c.gate = false;
		run(off);
	}
	int count(const std::vector<char>& flags, int from = 0) const {
		int n = 0;
		for (int i = from; i < (int) flags.size(); i++)
			n += flags[i] ? 1 : 0;
		return n;
	}
};

static float rms(const std::vector<float>& x, int from, int to) {
	double sum = 0.;
	for (int i = from; i < to; i++)
		sum += (double) x[i] * x[i];
	return (float) std::sqrt(sum / std::max(1, to - from));
}
static float peak(const std::vector<float>& x) {
	float most = 0.f;
	for (float v : x)
		most = std::max(most, std::fabs(v));
	return most;
}
static float cents(double a, double b) { return (float) (1200. * std::log2(a / b)); }

// The pitch of a steady tone near `about` Hz, from where it best matches itself some periods on.
static double pitchOf(const std::vector<float>& x, int from, int to, double about, double rate) {
	// take the top off first, so that the match is a broad hill and not a spike
	std::vector<double> y(to - from);
	double a = 0., b = 0.;
	const double k = 1. - std::exp(-2. * 3.14159265358979 * 1200. / rate);
	for (int i = from; i < to; i++) {
		a += (x[i] - a) * k;
		b += (a - b) * k;
		y[i - from] = b;
	}
	const int n = (int) y.size();
	const int periods = std::max(1, (int) (2000. * about / rate));
	const double lag0 = periods * rate / about;
	const int centre = (int) std::lround(lag0);
	double best = -1e30;
	int bestLag = centre;
	std::vector<double> match(9);
	for (int d = -4; d <= 4; d++) {
		const int lag = centre + d;
		double s = 0.;
		for (int i = 0; i + lag < n; i++)
			s += y[i] * y[i + lag];
		s /= (n - lag);
		match[d + 4] = s;
		if (s > best) {
			best = s;
			bestLag = lag;
		}
	}
	const int i = bestLag - centre + 4;
	double fine = 0.;
	if (i > 0 && i < 8) {
		const double l = match[i - 1], m = match[i], r = match[i + 1];
		fine = 0.5 * (l - r) / (l - 2. * m + r);
	}
	return periods * rate / (bestLag + fine);
}

// ---------------------------------------------------------------- the scale

TEST(the_nine_notes) {
	// cents from low A, as the pages read give them
	const float now[NOTES] = {-231.2f, 0.f, 203.9f, 386.3f, 498.0f, 702.0f, 884.4f, 968.8f, 1185.f};
	const float old[NOTES] = {-203.9f, 0.f, 203.9f, 386.3f, 519.6f, 702.0f, 884.4f, 1017.6f, 1185.f};
	bool okNow = true, okOld = true, okEqual = true;
	for (int n = 0; n < NOTES; n++) {
		okNow = okNow && std::fabs(cents(ratio(n, NOW), 1.) - now[n]) < 0.1f;
		okOld = okOld && std::fabs(cents(ratio(n, OLD), 1.) - old[n]) < 0.1f;
		okEqual = okEqual && std::fabs(cents(ratio(n, EQUAL), 1.) - 100.f * WRITTEN[n]) < 0.01f;
	}
	check(okNow, "NOW: each note is at today's ratio to low A (7/8, 9/8, 5/4, 4/3, 3/2, 5/3, 7/4), the high A 15 cents flat");
	check(okOld, "OLD: low G at 8/9, D at 27/20 and high G at 9/5; the rest the same");
	check(okEqual, "EQUAL: the nine notes in equal temperament");
	check(std::fabs(ratio(HIGH_G, NOW) * 4. - 7.) < 1e-9, "today's high G is the seventh harmonic of the bass drone");
}

TEST(any_pitch_is_one_of_the_nine) {
	bool own = true;
	for (int n = 0; n < NOTES; n++)
		own = own && nearestNote(LOW_A_VOLTS + WRITTEN[n] / 12.f) == n;
	check(own, "each of the nine written notes, from the G above middle C to the A an octave over, is itself");
	check(nearestNote(LOW_A_VOLTS + 3 / 12.f) == C && nearestNote(LOW_A_VOLTS + 8 / 12.f) == F,
	      "a C natural plays the chanter's C and an F natural its F");
	check(nearestNote(LOW_A_VOLTS + 1 / 12.f) == B && nearestNote(LOW_A_VOLTS + 6 / 12.f) == E && nearestNote(LOW_A_VOLTS + 11 / 12.f) == HIGH_A
	      && nearestNote(LOW_A_VOLTS - 1 / 12.f) == LOW_A,
	      "a note half way between two goes to the upper");
	check(nearestNote(LOW_A_VOLTS - 1.f) == LOW_A && nearestNote(LOW_A_VOLTS + 2.f) == HIGH_A && nearestNote(LOW_A_VOLTS - 1.f - 2 / 12.f) == LOW_G
	      && nearestNote(LOW_A_VOLTS + 1.f + 4 / 12.f) == C && nearestNote(LOW_A_VOLTS - 2.f + 7 / 12.f) == E,
	      "a note outside the chanter's range comes into it by octaves");
	bool in = true;
	for (float v = -11.f; v <= 11.f; v += 0.013f) {
		const int n = nearestNote(v);
		in = in && n >= 0 && n < NOTES;
	}
	check(in && nearestNote(NAN) == LOW_A && nearestNote(INFINITY) >= 0, "whatever comes in, one of the nine comes out");
}

// ---------------------------------------------------------------- the rule

static std::vector<int> notesOf(const Movement& m) {
	std::vector<int> v;
	for (int i = 0; i < m.count; i++)
		v.push_back(m.steps[i].note);
	return v;
}

TEST(the_ornaments) {
	const float cut = 0.044f;
	bool turn = false;
	// those a piping teacher's pages give, note for note
	Movement m = choose(LOW_A, B, true, 0.5f, cut, turn);
	check(m.kind == DOUBLING && notesOf(m) == std::vector<int>({HIGH_G, B, D}), "a doubling on B: a G gracenote, B, a D gracenote (and then B)");
	m = choose(LOW_A, C, true, 0.5f, cut, turn);
	check(m.kind == DOUBLING && notesOf(m) == std::vector<int>({HIGH_G, C, D}), "a doubling on C: a G gracenote, C, a D gracenote");
	m = choose(LOW_A, D, true, 0.9f, cut, turn);
	check(m.kind == THROW && notesOf(m) == std::vector<int>({LOW_G, D, C}), "a throw on D: low G, a D gracenote down to C (and then D)");
	turn = false;
	m = choose(LOW_A, E, true, 0.9f, cut, turn);
	check(m.kind == GRIP && notesOf(m) == std::vector<int>({LOW_G, D, LOW_G}), "a grip: two low Gs with a D gracenote between");
	check(m.steps[1].seconds < m.steps[0].seconds, "the D gracenote in it is the shortest note");
	turn = false;
	m = choose(LOW_A, C, true, 0.9f, cut, turn);
	check(m.kind == TAORLUATH && notesOf(m) == std::vector<int>({LOW_G, D, LOW_G, E}), "a taorluath: a grip, and an E gracenote");
	// those from memory
	turn = false;
	m = choose(D, C, true, 0.9f, cut, turn);
	check(m.kind == TAORLUATH && m.steps[1].note == B, "from D the little note of a grip is a B");
	m = choose(C, LOW_A, true, 0.9f, cut, turn);
	check(m.kind == BIRL && notesOf(m) == std::vector<int>({LOW_A, LOW_G, LOW_A, LOW_G}), "a birl: low A with low G tapped twice");
	m = choose(LOW_A, E, true, 0.5f, cut, turn);
	check(notesOf(m) == std::vector<int>({HIGH_G, E, F}), "a doubling on E takes an F gracenote, since D is under it");
	m = choose(HIGH_G, C, true, 0.5f, cut, turn);
	check(m.kind == HALF_DOUBLING && notesOf(m) == std::vector<int>({C, D}), "from high G a doubling has no G gracenote: it would not be heard");
	m = choose(E, E, false, 0.3f, cut, turn);
	check(m.kind == STRIKE && notesOf(m) == std::vector<int>({LOW_A}), "an E played twice is parted by a strike to low A");
	m = choose(B, C, false, 0.3f, cut, turn);
	check(m.kind == GRACE_D && notesOf(m) == std::vector<int>({D}), "B to C, unaccented: a D gracenote");
	m = choose(B, D, false, 0.3f, cut, turn);
	check(m.kind == GRACE_E, "B to D: an E gracenote, since a D gracenote would not be heard on D");
	m = choose(B, C, true, 0.3f, cut, turn);
	check(m.kind == GRACE_G && notesOf(m) == std::vector<int>({HIGH_G}), "accented: a G gracenote");
	m = choose(E, HIGH_G, true, 0.3f, cut, turn);
	check(m.kind == GRACE_A, "to high G the gracenote is the high A");

	// every case there is
	bool valid = true, parted = true, above = true, allowed = true, none = true, lengths = true;
	const float graces[7] = {0.f, 0.05f, 0.25f, 0.5f, 0.75f, 0.9f, 1.f};
	int seen[ORNAMENTS] = {};
	for (int from = 0; from < NOTES; from++)
		for (int to = 0; to < NOTES; to++)
			for (int accented = 0; accented < 2; accented++)
				for (float grace : graces)
					for (int t = 0; t < 2; t++) {
						bool flip = t;
						const Movement mv = choose(from, to, accented, grace, cut, flip);
						seen[mv.kind]++;
						valid = valid && mv.count <= 6 && mv.kind >= 0 && mv.kind < ORNAMENTS && (mv.kind == PLAIN) == (mv.count == 0);
						bool differs = false;
						for (int i = 0; i < mv.count; i++) {
							valid = valid && mv.steps[i].note >= 0 && mv.steps[i].note < NOTES;
							lengths = lengths && mv.steps[i].seconds > 0.5f * cut && mv.steps[i].seconds <= cut + 1e-6f;
							differs = differs || mv.steps[i].note != to;
						}
						if (grace < 0.02f)
							none = none && mv.count == 0;
						else if (from == to)
							parted = parted && differs;
						if (mv.kind >= GRACE_G && mv.kind <= GRACE_A)
							above = above && mv.count == 1 && mv.steps[0].note > std::max(from, to);
						if (mv.kind == THROW)
							allowed = allowed && to == D && from != D;
						if (mv.kind == BIRL)
							allowed = allowed && to == LOW_A;
						if (mv.kind == TAORLUATH)
							allowed = allowed && to >= B && to < E;
						if (mv.kind >= THROW)
							allowed = allowed && accented && grace >= 0.7f;
						if (mv.kind == DOUBLING || mv.kind == HALF_DOUBLING)
							allowed = allowed && grace >= 0.4f;
						if (mv.kind == STRIKE)
							allowed = allowed && mv.steps[mv.count - 1].note < to;
					}
	check(valid, "every ornament is one of the set, of six notes or fewer, each a note of the chanter");
	check(none, "with GRACE at nothing there is no gracing at all");
	check(parted, "with any GRACE at all a note played twice is parted from itself by some other note");
	check(above, "a single gracenote is always above both the note left and the note come to");
	check(allowed, "throws only onto D, birls only onto low A, taorluaths only under E; the heavy ones only on accented notes with GRACE high");
	check(lengths, "every note of an ornament is CUT long, or the little one a little over half of it");
	bool all = true;
	for (int k = 0; k < ORNAMENTS; k++)
		all = all && seen[k] > 0;
	check(all, "every kind of ornament turns up somewhere");
	check(std::string(ornamentName(TAORLUATH)) == "TAORLUATH" && std::string(noteName(HIGH_A)) == "HIGH A" && std::string(ornamentName(99)).empty(), "they have their names");
}

// ---------------------------------------------------------------- the chanter

TEST(each_note_is_where_the_scale_puts_it) {
	Rig r;
	r.c.grace = 0.f;
	r.strikeIn();
	double lowA = 0.;
	float worst = 0.f, level[NOTES];
	for (int scale = 0; scale < SCALES; scale++) {
		r.c.scale = scale;
		for (int k = 0; k < NOTES; k++) {
			const int n = (k + 1) % NOTES; // low A first
			r.clear();
			r.play(n, 0.1f, 0.5f);
			const double hz = pitchOf(r.chanter, r.size() / 3, r.size(), 440. * ratio(n, scale), r.rate);
			if (n == LOW_A)
				lowA = hz;
			worst = std::max(worst, std::fabs(cents(hz / lowA, ratio(n, scale))));
			if (scale == NOW)
				level[n] = rms(r.chanter, r.size() / 3, r.size());
			check(std::fabs(cents(r.hz[CHANTER].back(), 440. * ratio(n, scale))) < 0.01f, f("scale %d, %s: the chanter is asked for the right pitch", scale, noteName(n)));
		}
		if (scale == NOW)
			check(std::fabs(cents(lowA, 440.)) < 1.f, f("low A is at 440 Hz as it comes (%.2f Hz)", lowA));
	}
	std::printf("  (the furthest a note's measured pitch is from its ratio, over three scales: %.2f cents)\n", worst);
	check(worst < 1.5f, "and what comes out, measured, is at that ratio to low A within a cent and a half");
	float least = 1e9f, most = 0.f;
	for (int n = 0; n < NOTES; n++) {
		least = std::min(least, level[n]);
		most = std::max(most, level[n]);
	}
	std::printf("  (the nine notes are between %.3f and %.3f V rms; the chanter's peak is %.2f V)\n", least, most, peak(r.chanter));
	check(20.f * std::log10(most / least) < 0.2f, "one loudness: all nine notes are the same level");
}

TEST(tune_moves_everything) {
	Rig r;
	r.c.grace = 0.f;
	r.c.tune = 12.f;
	r.strikeIn();
	r.run(0.2f);
	check(std::fabs(r.o.hz[CHANTER] - 880.f) < 0.1f && std::fabs(r.o.hz[TENOR1] - 440.f) < 0.05f && std::fabs(r.o.hz[BASS] - 220.f) < 0.05f,
	      "TUNE up an octave: low A at 880 Hz, the tenors at 440 and the bass at 220");
	check(std::fabs(r.o.lowA - std::log2(880.f / C4)) < 1e-4f, "and LOW A says so, at 1 V/oct");
	r.c.tune = 12.f * std::log2(476.f / 440.f);
	r.run(0.2f);
	check(std::fabs(r.o.hz[CHANTER] - 476.f) < 0.05f, "TUNE and FINE at 1.36 semitones: today's pipes, low A at 476 Hz");
}

TEST(it_cannot_stop) {
	Rig r;
	r.c.grace = 0.3f;
	r.strikeIn();
	r.clear();
	Rng dice;
	dice.seed(31u);
	for (int i = 0; i < 80; i++)
		r.play((int) (dice.next() % NOTES), 0.02f + 0.2f * dice.uniform(), 0.3f * dice.uniform());
	r.c.gate = false;
	r.run(3.f); // and then the gate stays down
	float least = 1e9f;
	const int window = (int) (0.02f * r.rate);
	for (int i = 0; i + window <= r.size(); i += window)
		least = std::min(least, rms(r.chanter, i, i + window));
	bool on = true;
	for (int i = 0; i < r.size(); i++)
		on = on && r.on[CHANTER][i];
	std::printf("  (the quietest fiftieth of a second of the chanter in %.0f s of gates going up and down: %.2f V rms)\n", r.size() / r.rate, least);
	check(on && least > 1.2f, "with PLAY on the chanter never falls silent, whatever GATE does");
	check(r.melody.back() == r.sounding.back() && !r.gracing.back(), "three seconds after the last gate fell it is still on the last note");
}

TEST(notes_are_parted_by_gracing) {
	// GRACE at nothing: a note played again is not heard as one
	Rig plain, again;
	for (Rig* r : {&plain, &again}) {
		r->c.grace = 0.f;
		r->write(C);
		r->strikeIn();
		r->clear();
	}
	plain.c.gate = true;
	plain.run(2.f);
	for (int i = 0; i < 8; i++)
		again.play(C, 0.15f, 0.1f);
	check(again.count(again.note) == 8 && plain.count(plain.note) == 1, "(eight notes were played in one, and one in the other)");
	check(plain.chanter == again.chanter, "with GRACE at nothing a note played eight times is, to the sample, one long note");

	// with GRACE up, each is parted by a gracenote CUT long
	Rig r;
	r.c.grace = 0.3f;
	r.c.cut = 0.05f;
	r.c.accentPatched = true; // and no accent
	r.write(C);
	r.strikeIn();
	r.clear();
	for (int i = 0; i < 8; i++)
		r.play(C, 0.15f, 0.1f);
	int runs = 0, shortest = 1 << 30, longest = 0, length = 0;
	bool low = true;
	for (int i = 0; i < r.size(); i++) {
		if (r.sounding[i] != C) {
			length++;
			low = low && r.sounding[i] == LOW_G;
		}
		else if (length) {
			runs++;
			shortest = std::min(shortest, length);
			longest = std::max(longest, length);
			length = 0;
		}
	}
	check(runs == 8 && low, "with GRACE up each of the eight is parted from the last by a strike to low G");
	check(std::abs(shortest - (int) (0.05f * r.rate)) <= 2 && std::abs(longest - (int) (0.05f * r.rate)) <= 2,
	      f("and each strike is CUT long (%.1f to %.1f ms for 50)", 1000.f * shortest / r.rate, 1000.f * longest / r.rate));
	check(r.count(r.cut) == 8 && r.count(r.note) == 8, "NOTE fires at each note and CUT at each gracenote");
	check(plain.chanter != r.chanter, "and it is heard: the sound is not the long note's");
	// the pitch really goes there
	const int from = 0;
	int start = -1;
	for (int i = from; i < r.size() && start < 0; i++)
		if (r.sounding[i] == LOW_G)
			start = i;
	const int mid = start + (int) (0.03f * r.rate);
	check(std::fabs(cents(r.hz[CHANTER][mid], 440. * 7. / 8.)) < 1.f, "thirty milliseconds into a strike the chanter is on low G");
	check(std::fabs(cents(r.hz[CHANTER][start + (int) (0.003f * r.rate)], 440. * 7. / 8.)) < 5.f, "it is there within three milliseconds: a finger, not a slide");
}

TEST(a_tune_is_graced_by_the_rule) {
	for (float grace : {0.3f, 0.55f, 0.95f}) {
		Rig r;
		r.c.grace = grace;
		r.strikeIn();
		r.clear();
		Rng dice;
		dice.seed(5u);
		int kinds[ORNAMENTS] = {};
		for (int i = 0; i < 300; i++) {
			const int before = r.size();
			r.play((int) (dice.next() % NOTES), 0.3f, i % 3 ? 0.f : 0.05f);
			kinds[(int) r.ornament[before + (int) (0.01f * r.rate)]]++;
		}
		bool notes = true, settles = true;
		for (int i = 0; i < r.size(); i++)
			notes = notes && r.sounding[i] >= 0 && r.sounding[i] < NOTES;
		// by the end of each note the chanter is on the note asked for
		for (int i = 1; i < r.size(); i++)
			if (r.note[i])
				settles = settles && r.sounding[i - 1] == r.melody[i - 1];
		check(notes && settles, f("GRACE %.2f: three hundred notes, each graced and then settled on; nothing off the chanter", grace));
		std::string list;
		for (int k = 1; k < ORNAMENTS; k++)
			if (kinds[k])
				list += f("%s%d %s", list.empty() ? "" : ", ", kinds[k], ornamentName(k));
		std::printf("  (GRACE %.2f: %d plain, %s)\n", grace, kinds[PLAIN], list.c_str());
		if (grace < 0.4f)
			check(kinds[DOUBLING] + kinds[THROW] + kinds[GRIP] + kinds[TAORLUATH] + kinds[BIRL] == 0 && kinds[GRACE_G] > 0 && kinds[GRACE_D] > 0, "low: single gracenotes and strikes only");
		else if (grace < 0.7f)
			check(kinds[DOUBLING] > 0 && kinds[THROW] + kinds[GRIP] + kinds[TAORLUATH] + kinds[BIRL] == 0, "middle: doublings on the accented notes");
		else
			check(kinds[THROW] > 0 && kinds[GRIP] > 0 && kinds[TAORLUATH] > 0 && kinds[BIRL] > 0 && kinds[DOUBLING] > 0, "high: throws, grips, taorluaths and birls as well");
	}
}

TEST(accent_and_a_held_gate) {
	// ACCENT patched: it decides
	Rig r;
	r.c.grace = 0.5f;
	r.c.accentPatched = true;
	r.strikeIn();
	r.clear();
	r.c.accent = true;
	r.play(B, 0.3f, 0.1f);
	const int first = r.ornament.back();
	r.c.accent = false;
	r.play(C, 0.3f, 0.1f);
	check(first == DOUBLING && r.ornament.back() == GRACE_D, "with ACCENT patched, a note with it high gets the doubling and one with it low a gracenote");
	// nothing at ACCENT: a note struck after a gap is accented, a change of pitch under a held gate is not
	Rig s;
	s.c.grace = 0.5f;
	s.strikeIn();
	s.clear();
	s.play(B, 0.3f, 0.1f);
	const int struck = s.ornament.back();
	s.write(C);
	s.c.gate = true;
	s.run(0.3f);
	const int afterGap = s.ornament.back();
	s.write(E);
	s.run(0.3f);
	check(struck == DOUBLING && afterGap == DOUBLING && s.ornament.back() != DOUBLING && s.melody.back() == E && s.count(s.note) == 3,
	      "with nothing at ACCENT a struck note is accented, and a pitch that moves under a held gate is a note without");
	// no gate cable at all: a change of pitch is a note
	Rig n;
	n.c.gatePatched = false;
	n.strikeIn();
	n.clear();
	n.write(D);
	n.run(0.2f);
	n.write(F);
	n.run(0.2f);
	n.run(0.2f);
	check(n.count(n.note) == 2 && n.melody.back() == F, "with no cable at GATE each change of pitch is a note");
	// a pitch that lands a sample after its gate
	Rig late;
	late.c.grace = 0.f;
	late.strikeIn();
	late.clear();
	late.write(LOW_A);
	late.c.gate = true;
	late.step();
	late.write(E);
	late.run(0.1f);
	check(late.count(late.note) == 1 && late.melody.back() == E, "a pitch that lands a sample after its gate is that note's pitch, not a second note");
}

TEST(the_hand) {
	Rig clean, loose;
	loose.c.hand = 0.f;
	std::vector<int> lengths[2];
	int stray[2] = {0, 0};
	int which = 0;
	for (Rig* r : {&clean, &loose}) {
		r->c.grace = 0.3f;
		r->c.accentPatched = true;
		r->strikeIn();
		r->clear();
		Rng dice;
		dice.seed(9u);
		int last = LOW_A;
		for (int i = 0; i < 200; i++) {
			int n = (int) (dice.next() % NOTES);
			const int before = r->size();
			r->play(n, 0.25f, 0.01f);
			// how long before it settled, and whether a note sounded that the rule did not ask for
			bool turn = false;
			const Movement m = choose(last, n, false, 0.3f, 0.044f, turn);
			int run = 0, steps = 0;
			for (int k = before; k < r->size(); k++) {
				run += r->gracing[k] ? 1 : 0;
				steps += r->cut[k] ? 1 : 0;
			}
			if (m.count == 1)
				lengths[which].push_back(run);
			stray[which] += steps > m.count ? 1 : 0;
			last = n;
		}
		which++;
	}
	int least[2], most[2];
	for (int w = 0; w < 2; w++) {
		least[w] = *std::min_element(lengths[w].begin(), lengths[w].end());
		most[w] = *std::max_element(lengths[w].begin(), lengths[w].end());
	}
	std::printf("  (a gracenote with HAND at full: %.1f to %.1f ms; at nothing: %.1f to %.1f ms, and %d false notes in 200 changes)\n",
	            least[0] / 48.f, most[0] / 48.f, least[1] / 48.f, most[1] / 48.f, stray[1]);
	check(most[0] - least[0] <= 2 && stray[0] == 0, "HAND at full: every gracenote is the same length and no false note sounds");
	check(most[1] > least[1] + (int) (0.02f * 48000.f) && stray[1] > 40 && stray[1] < 160, "HAND at nothing: gracenotes of all lengths, and a false note at about half the changes");
}

// ---------------------------------------------------------------- the bag

TEST(strike_in_and_cut_off) {
	Rig r;
	r.c.play = true;
	r.run(6.f);
	int first[REEDS];
	for (int k = 0; k < REEDS; k++) {
		first[k] = -1;
		for (int i = 0; i < r.size() && first[k] < 0; i++)
			if (r.on[k][i])
				first[k] = i;
	}
	std::printf("  (strike in: the drones sound %.2f s after PLAY and the chanter %.2f s after it)\n", first[TENOR1] / r.rate, first[CHANTER] / r.rate);
	check(first[TENOR1] > 0 && first[BASS] == first[TENOR1] && first[CHANTER] > first[TENOR1] + (int) (0.5f * r.rate), "strike in: the drones sound first and the chanter more than half a second after");
	check(first[CHANTER] < (int) (1.6f * r.rate), "and all of it within a second and a half or so");
	check(r.hz[TENOR1][first[TENOR1]] < 0.95f * 220.f && std::fabs(r.hz[TENOR1].back() - 220.f) < 0.01f,
	      f("a drone starts flat and comes up to its note (%.1f Hz to %.1f Hz)", r.hz[TENOR1][first[TENOR1]], r.hz[TENOR1].back()));
	check(std::fabs(r.pressure.back() - 1.f) < 1e-3f && !r.choke.back() && r.choke[first[TENOR1] + 100], "the pressure settles on the mark; CHOKE was high while there was air and no chanter");
	check(rms(r.chanter, 0, first[CHANTER]) == 0.f && rms(r.tenor1, 0, first[TENOR1]) == 0.f, "before a reed sounds there is nothing of it at all");
	const int from = r.size();
	r.c.play = false;
	r.run(6.f);
	int last[REEDS];
	for (int k = 0; k < REEDS; k++) {
		last[k] = from;
		for (int i = from; i < r.size(); i++)
			if (r.on[k][i])
				last[k] = i;
	}
	std::printf("  (cut off: the chanter stops %.2f s after PLAY goes off and the drones %.2f s after it)\n", (last[CHANTER] - from) / r.rate, (last[TENOR1] - from) / r.rate);
	check(last[CHANTER] < last[TENOR1] - (int) (0.3f * r.rate) && last[TENOR1] < from + (int) (1.5f * r.rate), "cut off: the chanter stops first, and the drones after it");
	check(r.hz[BASS][last[BASS]] < 0.95f * 110.f, "the drones sag as they go");
	check(rms(r.chanter, r.size() - 4800, r.size()) < 1e-4f && rms(r.bass, r.size() - 4800, r.size()) < 1e-4f && r.pressure.back() < 0.01f, "and then it is silent");
	check(std::fabs(r.lowA.back() - 0.75f) < 1e-4f && std::fabs(r.lowA.front() - 0.75f) < 1e-4f,
	      "with the chanter silent LOW A says where it will be on the mark: 0.75 V, 440 Hz");
}

TEST(the_pressure_is_the_tuning) {
	Rig r;
	r.c.grace = 0.f;
	r.strikeIn();
	r.run(0.5f);
	check(std::fabs(r.o.hz[CHANTER] - 440.f) < 0.01f && std::fabs(r.o.hz[TENOR1] - 220.f) < 0.005f && std::fabs(r.o.hz[TENOR2] - 220.f) < 0.005f
	      && std::fabs(r.o.hz[BASS] - 110.f) < 0.003f,
	      "on the mark the tenors are an octave under low A and the bass two, dead on");
	// leaned on: a tenth of the mark under
	r.c.pressure = -0.5f;
	r.run(1.f);
	float moved[REEDS];
	const float home[REEDS] = {440.f, 220.f, 220.f, 110.f};
	for (int k = 0; k < REEDS; k++)
		moved[k] = cents(r.o.hz[k], home[k]);
	std::printf("  (a tenth under the mark: chanter %+.1f, tenors %+.1f and %+.1f, bass %+.1f cents)\n", moved[CHANTER], moved[TENOR1], moved[TENOR2], moved[BASS]);
	check(std::fabs(r.o.pressure - 0.9f) < 1e-3f, "half a volt at PRESSURE is a tenth of the mark");
	check(moved[CHANTER] < -5.f && moved[TENOR1] > 1.f && moved[BASS] > moved[TENOR2] && moved[TENOR2] > moved[TENOR1],
	      "under the mark the chanter is flat and the drones sharp, each by its own amount, the bass the most of the drones");
	check(std::fabs(cents(std::exp2(r.o.lowA) * C4, r.o.hz[CHANTER])) < 0.5f, "LOW A follows the chanter down");
	// choke
	r.c.pressure = -1.5f;
	r.run(1.f);
	check(!r.o.on[CHANTER] && r.o.on[TENOR1] && r.o.on[BASS] && r.o.choke, "three tenths under the mark the chanter chokes and the drones go on; CHOKE is high");
	r.clear();
	r.run(0.5f);
	check(rms(r.chanter, 0, r.size()) < 1e-4f && rms(r.bass, 0, r.size()) > 0.2f, "nothing from the chanter, and the drones sounding");
	r.c.pressure = 0.f;
	r.run(1.f);
	check(r.o.on[CHANTER] && !r.o.choke, "let go, it comes back");
	// overblown
	r.c.pressure = 1.4f;
	r.run(1.f);
	check(r.o.on[CHANTER] && r.o.on[TENOR1] && !r.o.on[BASS] && r.o.hz[CHANTER] > 444.f, "overblown by 28%, the bass drone shuts off and the chanter goes on, sharp");
	r.c.pressure = 1.7f;
	r.run(1.f);
	check(r.o.on[CHANTER] && !r.o.on[TENOR1] && !r.o.on[TENOR2] && !r.o.on[BASS], "by a third, the tenors too");
	r.c.pressure = 0.f;
	r.run(1.f);
	check(r.o.on[TENOR1] && r.o.on[BASS], "they come back when it is let down");
	// the jack alone can blow
	Rig blown;
	blown.c.pressure = 5.f;
	blown.run(1.f);
	check(blown.o.on[CHANTER] && blown.o.on[BASS] && std::fabs(blown.o.pressure - 1.f) < 1e-2f, "5 V at PRESSURE with PLAY off fills the bag to the mark");
}

TEST(the_arm) {
	Rig r;
	r.c.grace = 0.f;
	r.c.steady = 0.f;
	r.strikeIn();
	r.clear();
	r.run(60.f);
	float least = 9.f, most = 0.f, flat = 0.f, sharp = 0.f;
	int chokes = 0;
	for (int i = 0; i < r.size(); i++) {
		least = std::min(least, r.pressure[i]);
		most = std::max(most, r.pressure[i]);
		const float c = cents(r.hz[CHANTER][i], 440.);
		flat = std::min(flat, c);
		sharp = std::max(sharp, c);
		chokes += i > 0 && r.choke[i] && !r.choke[i - 1] ? 1 : 0;
	}
	std::printf("  (STEADY at nothing, a minute: pressure %.2f to %.2f of the mark, the chanter %+.0f to %+.0f cents, %d chokes)\n", least, most, flat, sharp, chokes);
	check(least < 0.85f && most > 1.15f && flat < -8.f && sharp > 8.f, "with STEADY at nothing the pressure swells and sinks with the breath, and the chanter goes flat and sharp with it");
	// the breath comes round
	int rises = 0;
	for (int i = 1; i < r.size(); i++)
		rises += r.pressure[i] > 1.f && r.pressure[i - 1] <= 1.f ? 1 : 0;
	check(rises >= 12 && rises <= 18, f("about fourteen breaths in a minute (%d)", rises));
	Rig s;
	s.c.grace = 0.f;
	s.strikeIn();
	s.clear();
	s.run(20.f);
	bool still = true;
	for (int i = 0; i < s.size(); i++)
		still = still && std::fabs(s.pressure[i] - 1.f) < 1e-3f && std::fabs(s.hz[CHANTER][i] - 440.f) < 0.02f;
	check(still, "with STEADY at full the pressure stays on the mark and nothing moves");
}

// ---------------------------------------------------------------- the drones

TEST(the_slides_and_the_beats) {
	Rig r;
	r.c.chanter = 0.f;
	r.c.slide[0] = 10.f;
	r.strikeIn();
	r.clear();
	r.run(10.f);
	const float gapHz = r.o.hz[TENOR1] - r.o.hz[TENOR2];
	check(std::fabs(cents(r.o.hz[TENOR1], 220.) - 10.f) < 0.01f && std::fabs(r.o.hz[TENOR2] - 220.f) < 0.005f, "a slide at 10 cents puts that drone 10 cents sharp and leaves the others");
	// the two tenors together swell and fade at the difference of their pitches
	std::vector<float> both(r.size());
	for (int i = 0; i < r.size(); i++)
		both[i] = r.tenor1[i] + r.tenor2[i];
	const int window = (int) (0.05f * r.rate);
	std::vector<float> level;
	for (int i = 0; i + window <= r.size(); i += window)
		level.push_back(rms(both, i, i + window));
	float least = 1e9f, most = 0.f;
	for (float v : level) {
		least = std::min(least, v);
		most = std::max(most, v);
	}
	const float middle = 0.5f * (least + most);
	int swells = 0;
	for (size_t i = 1; i < level.size(); i++)
		swells += level[i] > middle && level[i - 1] <= middle ? 1 : 0;
	std::printf("  (two tenors 10 cents apart: %.2f Hz between them; together they swell %d times in 10 s, from %.2f to %.2f V rms)\n", gapHz, swells, least, most);
	check(std::abs(swells - (int) std::lround(gapHz * 10.f)) <= 1 && most > 1.5f * least, "they beat at the rate the cents say");
	// dead on, they do not
	Rig s;
	s.c.chanter = 0.f;
	s.strikeIn();
	s.clear();
	s.run(5.f);
	std::vector<float> sum(s.size());
	for (int i = 0; i < s.size(); i++)
		sum[i] = s.tenor1[i] + s.tenor2[i];
	std::vector<float> flat;
	for (int i = 0; i + window <= s.size(); i += window)
		flat.push_back(rms(sum, i, i + window));
	check(*std::max_element(flat.begin(), flat.end()) < 1.01f * *std::min_element(flat.begin(), flat.end()), "with the slides in the middle they do not beat");
	check(rms(s.chanter, 0, s.size()) == 0.f, "and with CHANTER at nothing there are drones alone");
	// levels and tone
	const float bassLevel = rms(s.bass, 0, s.size()), tenorLevel = rms(s.tenor1, 0, s.size());
	std::printf("  (as they come a tenor is %.2f V rms and the bass %.2f V rms; the bass peaks at %.2f V)\n", tenorLevel, bassLevel, peak(s.bass));
	check(pitchOf(s.bass, 0, s.size(), 110., s.rate) > 109.9 && pitchOf(s.bass, 0, s.size(), 110., s.rate) < 110.1
	      && std::fabs(pitchOf(s.tenor1, 0, s.size(), 220., s.rate) - 220.) < 0.2, "measured, the bass is at 110 Hz and a tenor at 220");
	Rig off;
	off.c.tenors = 0.f;
	off.c.bass = 0.f;
	off.strikeIn();
	off.clear();
	off.run(1.f);
	check(rms(off.tenor1, 0, off.size()) == 0.f && rms(off.bass, 0, off.size()) == 0.f && rms(off.chanter, 0, off.size()) > 1.f, "with both levels at nothing it is a chanter alone");
}

TEST(the_drone_and_reed_knobs) {
	// how much of a wave is in its even harmonics, and how much above 2 kHz
	auto measure = [](const std::vector<float>& x, double f0, double rate, float& even, float& top) {
		double evenSum = 0., all = 0., high = 0.;
		for (int k = 1; k * f0 < 0.45 * rate && k <= 60; k++) {
			double re = 0., im = 0.;
			const double w = 2. * 3.14159265358979 * k * f0 / rate;
			const int n = (int) (std::floor(x.size() * f0 / rate) * rate / f0); // whole periods
			for (int i = 0; i < n; i++) {
				re += x[i] * std::cos(w * i);
				im += x[i] * std::sin(w * i);
			}
			const double power = re * re + im * im;
			all += power;
			if (k % 2 == 0)
				evenSum += power;
			if (k * f0 > 2000.)
				high += power;
		}
		even = (float) (evenSum / all);
		top = (float) (high / all);
	};
	float even[2], top[2], level[2];
	for (int i = 0; i < 2; i++) {
		Rig r;
		r.c.drone = (float) i;
		r.strikeIn();
		r.clear();
		r.run(1.f);
		measure(r.bass, 110., r.rate, even[i], top[i]);
		level[i] = rms(r.bass, 0, r.size());
	}
	std::printf("  (the bass drone, hollow: %.0f%% of it in even harmonics and %.1f%% over 2 kHz; buzzing: %.0f%% and %.1f%%)\n",
	            100.f * even[0], 100.f * top[0], 100.f * even[1], 100.f * top[1]);
	check(even[1] > 3.f * even[0] && top[1] > 3.f * top[0], "DRONE goes from hollow, the odd harmonics leading, to a buzz with all of them");
	check(std::fabs(20.f * std::log10(level[1] / level[0])) < 0.2f, "at the same loudness");
	float reedTop[2], reedLevel[2], brightTop[2];
	for (int i = 0; i < 2; i++) {
		Rig r;
		r.c.grace = 0.f;
		r.c.reed = (float) i;
		r.strikeIn();
		r.clear();
		r.run(1.f);
		float e;
		measure(r.chanter, 440., r.rate, e, reedTop[i]);
		reedLevel[i] = rms(r.chanter, 0, r.size());
		Rig b;
		b.c.grace = 0.f;
		b.c.bright = (float) i;
		b.strikeIn();
		b.clear();
		b.run(1.f);
		measure(b.chanter, 440., b.rate, e, brightTop[i]);
	}
	std::printf("  (the chanter's low A over 2 kHz: REED mild %.0f%%, hard %.0f%%; BRIGHT down %.0f%%, up %.0f%%)\n",
	            100.f * reedTop[0], 100.f * reedTop[1], 100.f * brightTop[0], 100.f * brightTop[1]);
	check(reedTop[1] > 2.f * reedTop[0] && brightTop[1] > 1.5f * brightTop[0], "REED and BRIGHT each move the chanter's weight up into its harmonics");
	check(std::fabs(20.f * std::log10(reedLevel[1] / reedLevel[0])) < 0.2f, "and neither makes it louder");
}

TEST(warming) {
	Rig r(2000.f); // the engine keeps time in seconds: a low rate runs five minutes quickly
	r.c.grace = 0.f;
	r.c.warm = 1.f;
	r.keep = false;
	r.c.play = true;
	r.run(1.5f); // the chanter has just come in
	const float cold = (float) std::log2(440. / C4);
	r.run(12.f); // and the bag has settled on its mark
	const float drone = r.o.hz[TENOR1];
	r.run(300.f);
	const float up = 1200.f * (r.o.lowA - cold);
	std::printf("  (WARM at full: after five minutes the chanter is %.1f cents up)\n", up);
	check(up > 27.f && up <= 30.f, "with WARM at full the chanter climbs nearly 30 cents in five minutes, and LOW A with it");
	check(std::fabs(r.o.hz[TENOR1] - drone) < 1e-3f, "the drones stay where they were");
	check(std::fabs(cents(r.o.hz[CHANTER], 440.) - up) < 0.5f, "(the chanter itself is that far up)");
	r.c.play = false;
	r.run(300.f);
	check(1200.f * (r.o.lowA - cold) < 0.3f * up, "and it cools while PLAY is off");
	Rig n(2000.f);
	n.c.grace = 0.f;
	n.keep = false;
	n.c.play = true;
	n.run(300.f);
	check(std::fabs(n.o.hz[CHANTER] - 440.f) < 0.01f, "with WARM at nothing, as it comes, nothing drifts");
}

// ---------------------------------------------------------------- the whole

TEST(the_mix) {
	Rig r;
	r.strikeIn();
	r.run(0.5f);
	float l, rr, m, x;
	r.o.mix(true, l, rr);
	r.o.mix(false, m, x);
	check(m == x && std::fabs((l + rr) - 2.f * m) < 1e-4f, "in stereo the two sides add up to twice the mono");
	Output one;
	one.tenor[0] = 1.f;
	one.mix(true, l, rr);
	check(l == 1.5f && rr == 0.5f, "a tenor is to one side, and a quarter as strong on the other");
	Output loud;
	loud.chanter = 40.f;
	loud.mix(false, m, x);
	check(m <= 10.f && m > 9.5f, "nothing goes over 10 V");
	// the peak, with everything up
	Rig full;
	full.c.tenors = full.c.bass = 1.f;
	full.c.grace = 0.9f;
	full.strikeIn();
	full.clear();
	Rng dice;
	dice.seed(3u);
	float most = 0.f;
	for (int i = 0; i < 60; i++) {
		full.c.pitch = LOW_A_VOLTS + WRITTEN[dice.next() % NOTES] / 12.f;
		full.c.gate = true;
		for (int k = 0; k < 6000; k++) {
			full.p.process(full.c, full.o);
			full.o.mix(false, m, x);
			most = std::max(most, std::fabs(m));
		}
		full.c.gate = false;
		full.p.process(full.c, full.o);
	}
	std::printf("  (everything at full, in mono: the peak is %.1f V)\n", most);
	check(most < 10.f && most > 4.f, "with every level at full the mix peaks under 10 V");
}

TEST(whatever_comes_in) {
	for (float rate : {22050.f, 44100.f, 96000.f, 192000.f}) {
		Rig r(rate);
		r.keep = false;
		Rng dice;
		dice.seed(4242u);
		bool finite = true;
		float most = 0.f;
		for (int n = 0; n < 300; n++) {
			Controls& c = r.c;
			c.pitch = -12.f + 24.f * dice.uniform();
			c.gate = dice.uniform() < 0.5f;
			c.gatePatched = dice.uniform() < 0.8f;
			c.accent = dice.uniform() < 0.5f;
			c.accentPatched = dice.uniform() < 0.5f;
			c.play = dice.uniform() < 0.8f;
			c.pressure = dice.uniform() < 0.5f ? 0.f : -12.f + 24.f * dice.uniform();
			c.tune = -14.f + 28.f * dice.uniform();
			c.scale = (int) (dice.next() % 5) - 1;
			c.reed = -0.5f + 2.f * dice.uniform();
			c.bright = -0.5f + 2.f * dice.uniform();
			c.chanter = -0.5f + 2.f * dice.uniform();
			c.grace = -0.5f + 2.f * dice.uniform();
			c.cut = -0.1f + 0.3f * dice.uniform();
			c.hand = -0.5f + 2.f * dice.uniform();
			c.steady = -0.5f + 2.f * dice.uniform();
			c.warm = -0.5f + 2.f * dice.uniform();
			for (int d = 0; d < 3; d++)
				c.slide[d] = -150.f + 300.f * dice.uniform();
			c.tenors = -0.5f + 2.f * dice.uniform();
			c.bass = -0.5f + 2.f * dice.uniform();
			c.drone = -0.5f + 2.f * dice.uniform();
			for (int i = 0; i < (int) (0.03f * rate); i++) {
				r.step();
				float l, rr;
				r.o.mix(true, l, rr);
				finite = finite && std::isfinite(l) && std::isfinite(rr) && std::isfinite(r.o.lowA) && std::isfinite(r.o.pressure)
				         && r.o.sounding >= 0 && r.o.sounding < NOTES && r.o.pressure >= 0.f && r.o.pressure <= 2.f;
				most = std::max(most, std::max(std::fabs(l), std::fabs(rr)));
			}
		}
		check(finite && most <= 10.f, f("at %.0f Hz, every control thrown about: every output a number, none over 10 V (%.1f V)", rate, most));
	}
	// at a low rate the top harmonics are left out, not folded back: the level is still the one loudness
	Rig low(22050.f), high(96000.f);
	float level[2];
	int which = 0;
	for (Rig* r : {&low, &high}) {
		r->c.grace = 0.f;
		r->c.reed = 1.f;
		r->write(HIGH_A);
		r->strikeIn();
		r->clear();
		r->run(0.5f);
		level[which++] = rms(r->chanter, 0, r->size());
	}
	check(std::fabs(20.f * std::log10(level[0] / level[1])) < 0.2f, "a high A at 22 kHz and at 96 kHz is the same loudness: harmonics over the top are left out");
}

TEST(what_it_costs) {
	Pipes p;
	p.setRate(48000.f);
	Controls c;
	c.play = true;
	c.gatePatched = true;
	c.grace = 0.9f;
	Output o;
	for (int i = 0; i < 48000 * 3; i++)
		p.process(c, o);
	const auto start = std::chrono::steady_clock::now();
	float sink = 0.f;
	for (int i = 0; i < 48000 * 20; i++) {
		if (i % 12000 == 0) {
			c.pitch = LOW_A_VOLTS + WRITTEN[(i / 12000) % NOTES] / 12.f;
			c.gate = true;
		}
		else if (i % 12000 == 9000)
			c.gate = false;
		p.process(c, o);
		sink += o.chanter + o.bass + o.tenor[0];
	}
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (twenty seconds of all four reeds at 48 kHz: %.2f%% of one core; sum %.1f)\n", 100. * seconds / 20., sink);
	check(seconds / 20. < 0.05, "it costs under 5% of a core");
}

int main() {
	RUN(the_nine_notes);
	RUN(any_pitch_is_one_of_the_nine);
	RUN(the_ornaments);
	RUN(each_note_is_where_the_scale_puts_it);
	RUN(tune_moves_everything);
	RUN(it_cannot_stop);
	RUN(notes_are_parted_by_gracing);
	RUN(a_tune_is_graced_by_the_rule);
	RUN(accent_and_a_held_gate);
	RUN(the_hand);
	RUN(strike_in_and_cut_off);
	RUN(the_pressure_is_the_tuning);
	RUN(the_arm);
	RUN(the_slides_and_the_beats);
	RUN(the_drone_and_reed_knobs);
	RUN(warming);
	RUN(the_mix);
	RUN(whatever_comes_in);
	RUN(what_it_costs);
	std::printf("piob: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
