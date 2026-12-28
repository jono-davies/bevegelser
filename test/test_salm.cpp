// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Salm's engine, checked by numbers: that a tune played in is kept as it was
// played, that the precentor gives each line out as taught, that the four
// parts sing every note of it in order, slower, apart and graced only with
// the tune's own notes, that they gather on the last note, and that the
// opening, the overlaps and the rest are as the manual says.
#include "../src/salm/Lining.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <string>
#include <vector>

using namespace salm;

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

static const float SR = 2000.f; // the engine keeps time in seconds, so a low rate tests it as well and faster

// The engine with its controls, and everything it put out, a sample at a time.
struct Rig {
	Lining l;
	Controls c;
	Output o;
	std::vector<float> pitch[PARTS], gate[PARTS], prePitch, vowel, where[PARTS];
	std::vector<signed char> grace[PARTS];
	std::vector<char> preGate, done, verse, line, state;
	explicit Rig(uint32_t seed = 12345u) {
		l.setRate(SR);
		l.rng.seed(seed);
		l.drawCharacters();
	}
	int size() const { return (int) done.size(); }
	float at(int sample) const { return sample / SR; }
	void step() {
		l.process(c, o);
		c.end = c.reset = c.fresh = false;
		for (int v = 0; v < PARTS; v++) {
			pitch[v].push_back(o.partPitch[v]);
			gate[v].push_back(o.partGate[v]);
			grace[v].push_back((signed char) o.partGrace[v]);
			where[v].push_back(o.partWhere[v]);
		}
		prePitch.push_back(o.prePitch);
		preGate.push_back(o.preGate);
		vowel.push_back(o.vowel);
		done.push_back(o.done);
		verse.push_back(o.verse);
		line.push_back(o.line);
		state.push_back((char) o.state);
	}
	void run(float seconds) {
		const int n = (int) std::lround(seconds * SR);
		for (int i = 0; i < n; i++)
			step();
	}
	// One note played in: `on` seconds of gate, then `off` of none.
	void play(float semitones, float on, float off) {
		c.pitch = semitones / 12.f;
		c.gate = true;
		run(on);
		c.gate = false;
		run(off);
	}
	void endLine() {
		c.end = true;
		step();
	}
	void french() {
		builtIn(0, l.tune);
		l.tuneChanged();
	}
	int count(const std::vector<char>& flags, int from = 0, int to = -1) const {
		int n = 0;
		for (int i = from; i < (to < 0 ? (int) flags.size() : to); i++)
			n += flags[i] ? 1 : 0;
		return n;
	}
	std::vector<int> where_(const std::vector<char>& flags) const {
		std::vector<int> at;
		for (int i = 0; i < (int) flags.size(); i++)
			if (flags[i])
				at.push_back(i);
		return at;
	}
};

// Where a gate goes up, and where it comes down.
template <typename T>
static std::vector<int> rises(const std::vector<T>& g) {
	std::vector<int> at;
	for (int i = 0; i < (int) g.size(); i++)
		if (g[i] > 0 && (i == 0 || !(g[i - 1] > 0)))
			at.push_back(i);
	return at;
}
template <typename T>
static std::vector<int> falls(const std::vector<T>& g) {
	std::vector<int> at;
	for (int i = 1; i < (int) g.size(); i++)
		if (!(g[i] > 0) && g[i - 1] > 0)
			at.push_back(i);
	return at;
}

static bool same(float a, float b) { return std::fabs(a - b) < 1e-4f; }

// A line of six notes a tone or more apart, none twice running, for counting notes by their pitches.
static const float SIX[6] = {0.f, 2.f, 4.f, 7.f, 9.f, 12.f};
static void teachSix(Rig& r) {
	r.c.learn = true;
	for (int i = 0; i < 6; i++)
		r.play(SIX[i], 0.25f, 0.25f);
	r.endLine();
	r.c.learn = false;
	r.run(0.1f);
}

// ---------------------------------------------------------------- at rest

TEST(at_rest) {
	Rig r;
	r.run(5.f);
	bool quiet = true;
	for (int i = 0; i < r.size(); i++) {
		quiet = quiet && !r.preGate[i] && !r.done[i] && !r.verse[i] && !r.line[i] && r.state[i] == IDLE;
		for (int v = 0; v < PARTS; v++)
			quiet = quiet && r.gate[v][i] == 0.f;
	}
	check(quiet, "with nothing played in, nothing goes out");
	r.c.sing = true;
	r.run(5.f);
	check(r.count(r.verse) == 0 && r.count(r.line) == 0 && !r.l.singing(), "SING with no tune taught does nothing");
}

// ---------------------------------------------------------------- the ear

TEST(the_tune_is_kept_as_played) {
	Rig r;
	r.c.learn = true;
	const float notes[4] = {0.f, 3.f, 5.f, 7.f};
	for (int i = 0; i < 4; i++)
		r.play(notes[i], 0.3f, 0.2f);
	check(r.l.linesKept() == 0, "a line is not kept until it ends");
	r.endLine();
	check(r.l.linesKept() == 1 && r.l.tune.lines[0].count == 4, "a trigger at END ends the line: four notes kept");
	const Line& a = r.l.tune.lines[0];
	bool pitches = true, lengths = true, sounded = true;
	for (int i = 0; i < 4; i++) {
		pitches = pitches && same(a.notes[i].pitch, notes[i] / 12.f);
		sounded = sounded && std::fabs(a.notes[i].sounded - 0.3f) < 0.002f;
		if (i < 3)
			lengths = lengths && std::fabs(a.notes[i].length - 0.5f) < 0.002f;
	}
	check(pitches, "each note's pitch is kept");
	check(lengths, "each note lasts from its start to the next one's (0.5 s)");
	check(sounded, "and how long its gate was up is kept too (0.3 s)");
	check(std::fabs(a.notes[3].length - 0.3f) < 0.002f, "the last note of a line lasts as long as it sounded");
	bool vowels = true;
	for (int i = 0; i < 4; i++) {
		const float five = a.notes[i].vowel * VOWELS;
		vowels = vowels && std::fabs(five - std::round(five)) < 1e-4f && five > 0.5f && five < VOWELS + 0.5f;
	}
	check(vowels, "each kept note is given one of the five vowels");

	// a rest ends a line
	r.c.rest = 0.8f;
	r.play(2.f, 0.3f, 0.2f);
	r.play(4.f, 0.3f, 0.7f);
	check(r.l.linesKept() == 1, "a silence shorter than REST does not end the line");
	r.run(0.2f);
	check(r.l.linesKept() == 2 && r.l.tune.lines[1].count == 2, "a silence longer than REST does");

	// a pitch that moves while the gate is held is the next note
	r.c.pitch = 0.f;
	r.c.gate = true;
	r.run(0.4f);
	r.c.pitch = 5.f / 12.f;
	r.run(0.4f);
	r.c.pitch = 7.f / 12.f;
	r.run(0.4f);
	r.c.gate = false;
	r.run(1.f);
	const Line& tied = r.l.tune.lines[2];
	check(r.l.linesKept() == 3 && tied.count == 3 && same(tied.notes[1].pitch, 5.f / 12.f) && std::fabs(tied.notes[0].length - 0.4f) < 0.005f,
	      "a pitch that moves while the gate is held is the next note");
	check(std::fabs(tied.notes[0].sounded - tied.notes[0].length) < 0.005f, "and the note before it sounded all the way to it");

	// a pitch that lands a moment after its gate
	r.c.pitch = 0.f;
	r.c.gate = true;
	r.step();
	r.c.pitch = 9.f / 12.f;
	r.run(0.3f);
	r.c.gate = false;
	r.run(1.f);
	check(r.l.linesKept() == 4 && r.l.tune.lines[3].count == 1 && same(r.l.tune.lines[3].notes[0].pitch, 9.f / 12.f),
	      "a pitch that lands a sample after its gate is the note's pitch, not a second note");

	// no more than eight lines, no more than thirty-two notes
	for (int n = 0; n < 6; n++) {
		r.play((float) n, 0.1f, 0.1f);
		r.endLine();
	}
	check(r.l.linesKept() == MAX_LINES, "eight lines are kept and no more");
	r.c.learn = false;
	r.run(0.1f);
	r.c.learn = true;
	r.run(0.1f);
	check(r.l.linesKept() == MAX_LINES, "turning LEARN on does not by itself forget the tune");
	for (int n = 0; n < 40; n++)
		r.play((float) (n % 12), 0.05f, 0.05f);
	r.endLine();
	check(r.l.linesKept() == 1, "the first note played with LEARN newly on forgets the tune that was there");
	check(r.l.tune.lines[0].count == MAX_NOTES, "thirty-two notes of a line are kept and no more");
	check(same(r.l.tune.lines[0].notes[MAX_NOTES - 1].pitch, 7.f / 12.f), "the thirty-two are the first thirty-two");
	check(r.count(r.line) == 0 && r.count(r.done) == 0, "nothing is answered while it is being taught");
	check(r.count(r.preGate) > 0, "what is played in is passed on at PRECENTOR while it is taught");
}

// ---------------------------------------------------------------- the scale

TEST(the_scale_is_the_tunes_own) {
	Rig r;
	r.french();
	const Scale& s = r.l.scale;
	const int degrees[8] = {0, 2, 4, 5, 6, 7, 9, 11};
	bool all = s.count == 8;
	for (int i = 0; i < 8; i++)
		all = all && s.has(degrees[i] / 12.f) && s.has(degrees[i] / 12.f - 2.f);
	check(all && !s.has(1.f / 12.f) && !s.has(10.f / 12.f), "the scale is the eight notes French has, in any octave, and no others");
	float n = 0.f;
	check(s.above(5.f / 12.f, n) && same(n, 7.f / 12.f), "a note the tune has only once (its raised fourth) is not used to grace");
	check(s.above(7.f / 12.f, n) && same(n, 11.f / 12.f), "nor its sixth, which it has once: above the fifth is the seventh");
	check(s.below(0.f, n) && same(n, -1.f / 12.f), "below the keynote is the seventh under it");
	check(s.above(11.f / 12.f, n) && same(n, 1.f), "above the seventh is the keynote, an octave up");
	float through[3];
	int m = s.between(0.f, 7.f / 12.f, through, 3);
	check(m == 3 && same(through[0], 2.f / 12.f) && same(through[1], 4.f / 12.f) && same(through[2], 5.f / 12.f),
	      "between the keynote and the fifth are the second, third and fourth, in that order going up");
	m = s.between(7.f / 12.f, 0.f, through, 2);
	check(m == 2 && same(through[0], 4.f / 12.f) && same(through[1], 2.f / 12.f), "going down, and asked for two: the two nearest where it is going");
	check(s.between(0.f, 2.f / 12.f, through, 3) == 0, "between two notes next to each other there is nothing");
	// one pitch, or two an octave and more apart: nothing within reach
	Scale one;
	one.add(0.f);
	one.add(1.f);
	check(!one.above(0.f, n) && !one.below(0.f, n), "a tune of one note has nothing to grace with");
	// a line played once uses all its notes
	Scale few;
	const float line[4] = {0.f, 2.f, 4.f, 7.f};
	for (int i = 0; i < 4; i++)
		few.add(line[i] / 12.f);
	check(few.above(0.f, n) && same(n, 2.f / 12.f), "where fewer than three notes are had twice, every note is used");
}

TEST(french_is_french) {
	Tune t;
	check(builtInCount() == 1 && builtIn(0, t) && !builtIn(1, t), "one tune comes with it");
	check(t.count == 4 && t.lines[0].count == 8 && t.lines[1].count == 6 && t.lines[2].count == 8 && t.lines[3].count == 6,
	      "French is four lines of eight, six, eight and six notes");
	// the opening the hymn-tune indexes give for it, as degrees of the scale: 13451 23432 11715
	const int index[15] = {1, 3, 4, 5, 1, 2, 3, 4, 3, 2, 1, 1, 7, 1, 5};
	const int semis[8] = {0, 0, 2, 4, 5, 7, 9, 11};
	bool ok = true;
	int k = 0;
	for (int l = 0; l < 3 && k < 15; l++)
		for (int i = 0; i < t.lines[l].count && k < 15; i++, k++) {
			int semi = (int) std::lround(t.lines[l].notes[i].pitch * 12.f);
			semi = ((semi % 12) + 12) % 12;
			ok = ok && semi == semis[index[k]];
		}
	check(ok, "its first fifteen notes are the ones the hymn-tune indexes give: 13451 23432 11715");
	float lowest = 9.f, highest = -9.f;
	for (int l = 0; l < 4; l++)
		for (int i = 0; i < t.lines[l].count; i++) {
			lowest = std::min(lowest, t.lines[l].notes[i].pitch);
			highest = std::max(highest, t.lines[l].notes[i].pitch);
		}
	check(same(lowest, -1.f / 12.f) && same(highest, 1.f), "it lies between the seventh under the keynote and the keynote above");
}

// ---------------------------------------------------------------- given out, and answered plainly

TEST(given_out_as_taught) {
	Rig r;
	teachSix(r);
	r.c.opening = false;
	r.c.sing = true;
	r.c.drift = 0.f;
	r.c.grace = 0.f;
	r.c.stretch = 3.f;
	r.c.join = 0.f;
	r.c.low = 0;
	const int from = r.size();
	r.run(28.f);
	// (what was played in to teach it was passed on too: leave that out)
	std::vector<int> up, down;
	for (int i : rises(r.preGate))
		if (i >= from)
			up.push_back(i);
	for (int i : falls(r.preGate))
		if (i >= from)
			down.push_back(i);
	bool six = up.size() >= 6 && down.size() >= 6;
	check(six && r.count(r.verse, from, from + 4) == 1, "SING starts the tune at once, with a trigger at VERSE");
	bool pitches = six, lengths = six, sounded = six;
	for (int i = 0; six && i < 6; i++) {
		pitches = pitches && same(r.prePitch[up[i] + 1], SIX[i] / 12.f);
		if (i < 5)
			lengths = lengths && std::abs((up[i + 1] - up[i]) - (int) (0.5f * SR)) <= 3;
		sounded = sounded && std::abs((down[i] - up[i]) - (int) (0.25f * SR)) <= 3;
	}
	check(pitches, "the precentor gives the line out with the notes it was taught");
	check(lengths, "each as long as it was played (0.5 s from note to note)");
	check(sounded, "with a gate as long as it was held (0.25 s)");

	// the answer, plain: the same line, three times as slow
	bool alike = true, slow = true, held = true;
	std::vector<int> enters;
	for (int v = 0; v < PARTS; v++) {
		std::vector<int> g = rises(r.gate[v]);
		held = held && g.size() == 2; // one for each of the two lines sung in 28 s
		if (g.empty())
			continue;
		enters.push_back(g[0]);
		// where the pitch changes after the gate rises
		std::vector<int> turns;
		for (int i = g[0] + 1; i < r.size() && r.gate[v][i] > 0.f && turns.size() < 5; i++)
			if (!same(r.pitch[v][i], r.pitch[v][i - 1]))
				turns.push_back(i);
		alike = alike && turns.size() == 5;
		for (int k = 0; alike && k < 5; k++) {
			alike = alike && same(r.pitch[v][turns[k]], SIX[k + 1] / 12.f);
			const int before = k == 0 ? g[0] : turns[k - 1];
			slow = slow && std::abs((turns[k] - before) - (int) (1.5f * SR)) <= 3;
		}
	}
	check(alike, "with DRIFT and GRACE at nothing every part sings the six notes, and only those");
	check(slow, "each note three times as long as it was taught, with STRETCH at 3 (1.5 s)");
	check(held, "a part's gate rises once for a line and stays up to its end");
	std::sort(enters.begin(), enters.end());
	const int givenEnd = up[0] + (int) ((2.5f + 0.25f) * SR);
	check(enters.size() == 4 && std::abs(enters[0] - (givenEnd + (int) (AFTER * SR))) <= 4,
	      f("with JOIN at nothing the first part comes in %.2f s after the precentor has finished (%.3f s)", AFTER, enters.empty() ? 0.f : (enters[0] - givenEnd) / SR));
	check(enters.size() == 4 && enters[3] - enters[0] <= (int) (0.06f * SR), "and with DRIFT at nothing the four come in within a twentieth of a second");
	std::vector<int> d = r.where_(r.done);
	check(d.size() >= 1 && r.count(r.line, d[0] - 2, d[0]) == 2, "DONE comes while the parts are still singing the last note");
	if (!d.empty()) {
		// gathered: 5 notes of 1.5 s after the last part came in, then HOLD
		const int expect = enters[3] + (int) ((7.5f + 1.5f) * SR);
		check(std::abs(d[0] - expect) <= 6, f("DONE is HOLD after the last part reaches the last note (%.3f s out)", (d[0] - expect) / SR));
		std::vector<int> second;
		for (int i = 6; i < (int) up.size(); i++)
			second.push_back(up[i]);
		check(!second.empty() && std::abs(second[0] - (d[0] + (int) (PAUSE * SR))) <= 4,
		      f("with PRESS at nothing the next line is given out %.1f s after DONE", PAUSE));
	}
}

// ---------------------------------------------------------------- graced, and apart

// Every line of `verses` verses of French sung with the opening off; returns the rig.
static void singFrench(Rig& r, float seconds) {
	r.french();
	r.c.opening = false;
	r.c.low = 0;
	r.c.sing = true;
	r.run(seconds);
}

TEST(graced_with_its_own_notes) {
	Rig r;
	r.c.grace = 1.f;
	r.c.drift = 0.2f;
	singFrench(r, 260.f);
	const int lines = r.count(r.done);
	check(lines >= 8, f("two verses and more are sung in 260 s (%d lines)", lines));
	bool once = true;
	for (int v = 0; v < PARTS; v++) {
		const int n = (int) rises(r.gate[v]).size();
		once = once && (n == lines || n == lines + 1);
	}
	check(once, "each part's gate rises once for each line, however it is graced");

	// every line: its notes in order, and nothing added that the tune does not have
	bool inOrder = true, own = true, near = true;
	int graces = 0, plainNotes = 0, kinds[3] = {0, 0, 0};
	for (int v = 0; v < PARTS; v++) {
		std::vector<int> up = rises(r.gate[v]), down = falls(r.gate[v]);
		for (size_t k = 0; k < down.size() && k < up.size(); k++) {
			const Line& line = r.l.tune.lines[k % 4];
			std::vector<float> want, got;
			for (int i = 0; i < line.count; i++)
				if (want.empty() || !same(want.back(), line.notes[i].pitch))
					want.push_back(line.notes[i].pitch);
			float main = 0.f;
			for (int i = up[k]; i < down[k]; i++) {
				const float p = r.pitch[v][i];
				if (r.grace[v][i] == 0) {
					main = p;
					if (got.empty() || !same(got.back(), p))
						got.push_back(p);
				}
				else if (i == up[k] || !same(p, r.pitch[v][i - 1]) || r.grace[v][i - 1] == 0) {
					graces++;
					kinds[r.grace[v][i] + 1]++;
					own = own && r.l.scale.has(p);
					(void) main;
				}
			}
			inOrder = inOrder && got == want;
			plainNotes += line.count;
		}
	}
	check(inOrder, "with GRACE at full every part still sings every note of every line, in order");
	check(own, "and every note it adds is one the tune has");
	check(graces > plainNotes / 2, f("at full there is an ornament to most notes (%d to %d notes)", graces, plainNotes));
	check(kinds[0] > 0 && kinds[2] > 0, f("some from above and some from below (%d and %d)", kinds[2], kinds[0]));
	(void) near;

	// at each DONE every part is on the line's last note, and its gate is up
	std::vector<int> d = r.where_(r.done);
	bool gathered = true;
	for (size_t k = 0; k < d.size(); k++) {
		const Line& line = r.l.tune.lines[k % 4];
		for (int v = 0; v < PARTS; v++)
			gathered = gathered && r.gate[v][d[k] - 1] > 0.f && r.grace[v][d[k] - 1] == 0
			           && same(r.pitch[v][d[k] - 1], line.notes[line.count - 1].pitch);
	}
	check(gathered, "when a line ends every part is on its last note");
	bool state = true;
	for (size_t k = 0; k < d.size(); k++)
		state = state && r.state[d[k] - 1] == GATHERED;
	check(state, "and the screen is told they are gathered");
}

TEST(grace_at_nothing_adds_nothing) {
	Rig r;
	r.c.grace = 0.f;
	r.c.drift = 0.3f;
	singFrench(r, 120.f);
	int graces = 0;
	for (int v = 0; v < PARTS; v++)
		for (int i = 0; i < r.size(); i++)
			graces += r.grace[v][i] != 0 ? 1 : 0;
	check(graces == 0, "with GRACE at nothing no part adds a note");
}

TEST(each_at_its_own_pace) {
	// when each part reaches the last note of each line
	auto arrivals = [](Rig& r, std::vector<std::vector<int> >& at) {
		at.assign(PARTS, std::vector<int>());
		for (int v = 0; v < PARTS; v++) {
			std::vector<int> up = rises(r.gate[v]), down = falls(r.gate[v]);
			for (size_t k = 0; k < down.size(); k++) {
				int i = down[k] - 1;
				const float last = r.pitch[v][i];
				while (i > up[k] && same(r.pitch[v][i - 1], last))
					i--;
				// French's second and fourth lines end keynote, seventh, keynote: the last change is the arrival
				at[v].push_back(i - up[k]);
			}
		}
	};
	Rig apart;
	apart.c.grace = 0.f;
	apart.c.drift = 0.4f;
	singFrench(apart, 200.f);
	std::vector<std::vector<int> > at;
	arrivals(apart, at);
	int slowest = 0, quickest = 0;
	for (int v = 1; v < PARTS; v++) {
		if (apart.l.who[v].pace > apart.l.who[slowest].pace)
			slowest = v;
		if (apart.l.who[v].pace < apart.l.who[quickest].pace)
			quickest = v;
	}
	bool always = !at[slowest].empty();
	float least = 1e9f, most = 0.f;
	for (size_t k = 0; k < at[slowest].size() && k < at[quickest].size(); k++) {
		always = always && at[slowest][k] > at[quickest][k];
		const float ratio = at[slowest][k] / (float) at[quickest][k];
		least = std::min(least, ratio);
		most = std::max(most, ratio);
	}
	check(always, "the slow one is the slow one in every line");
	std::printf("  (DRIFT at full: the slowest part takes %.2f to %.2f times as long as the quickest to reach a line's last note)\n", least, most);
	check(least > 1.4f && most < 3.2f, "with DRIFT at full the slowest takes about twice as long as the quickest");

	Rig together;
	together.c.grace = 0.f;
	together.c.drift = 0.f;
	singFrench(together, 200.f);
	arrivals(together, at);
	bool alike = !at[0].empty();
	for (size_t k = 0; k < at[0].size(); k++)
		for (int v = 1; v < PARTS; v++)
			alike = alike && k < at[v].size() && std::abs(at[v][k] - at[0][k]) <= 2;
	check(alike, "with DRIFT at nothing they keep one pace");

	// a part's pace wanders from note to note
	Rig wander;
	wander.c.grace = 0.f;
	wander.c.drift = 0.3f;
	teachSix(wander);
	wander.c.opening = false;
	wander.c.sing = true;
	wander.run(40.f);
	std::vector<int> up = rises(wander.gate[0]);
	std::vector<int> turns;
	for (int i = up[0] + 1; i < wander.size() && wander.gate[0][i] > 0.f; i++)
		if (!same(wander.pitch[0][i], wander.pitch[0][i - 1]))
			turns.push_back(i);
	int shortest = 1 << 30, longest = 0;
	for (size_t k = 1; k < turns.size(); k++) {
		shortest = std::min(shortest, turns[k] - turns[k - 1]);
		longest = std::max(longest, turns[k] - turns[k - 1]);
	}
	check(turns.size() == 5 && longest > shortest + (int) (0.02f * SR), "within a line a part's notes are not all one length");
}

TEST(a_new_singing_each_time) {
	Rig r;
	r.c.grace = 0.8f;
	singFrench(r, 200.f);
	// part 0's first line of the first verse and of the second
	std::vector<int> up = rises(r.gate[0]), down = falls(r.gate[0]);
	bool differs = false;
	if (up.size() > 4 && down.size() > 4) {
		const int n = std::min(down[0] - up[0], down[4] - up[4]);
		for (int i = 0; i < n; i++)
			differs = differs || !same(r.pitch[0][up[0] + i], r.pitch[0][up[4] + i]);
	}
	check(differs, "the same line is not sung the same way the second time round");
	Rig again;
	again.c.grace = 0.8f;
	singFrench(again, 200.f);
	bool same_ = true;
	for (int v = 0; v < PARTS; v++)
		same_ = same_ && r.pitch[v] == again.pitch[v] && r.gate[v] == again.gate[v];
	check(same_, "from the same seed the whole singing is the same (so the tests can be trusted)");
	Rig other(999u);
	other.c.grace = 0.8f;
	singFrench(other, 200.f);
	check(r.pitch[0] != other.pitch[0], "and from another seed it is another singing");
	// NEW
	Character before[PARTS];
	for (int v = 0; v < PARTS; v++)
		before[v] = r.l.who[v];
	r.c.fresh = true;
	r.step();
	bool changed = false;
	for (int v = 0; v < PARTS; v++)
		changed = changed || r.l.who[v].pace != before[v].pace || r.l.who[v].habit[0] != before[v].habit[0];
	check(changed, "NEW draws the four characters again");
	bool sorted = true;
	float paces[PARTS];
	for (int v = 0; v < PARTS; v++)
		paces[v] = r.l.who[v].pace;
	std::sort(paces, paces + PARTS);
	sorted = paces[0] < -0.6f && paces[3] > 0.6f;
	check(sorted, "there is always a quick one and a slow one");
}

// ---------------------------------------------------------------- octaves, levels, vowels

TEST(low_parts_and_levels) {
	for (int low = 0; low <= 2; low++) {
		Rig r;
		r.c.grace = 0.f;
		r.c.drift = 0.f;
		r.french();
		r.c.opening = false;
		r.c.low = low;
		r.c.sing = true;
		r.run(40.f);
		// a moment when all four are singing
		int i = 0;
		while (i < r.size() && !(r.gate[0][i] > 0 && r.gate[1][i] > 0 && r.gate[2][i] > 0 && r.gate[3][i] > 0))
			i++;
		i += (int) (0.2f * SR);
		bool ok = i < r.size();
		for (int v = 0; ok && v < PARTS; v++)
			ok = same(r.pitch[v][i], r.pitch[3][i] - (v < low ? 1.f : 0.f));
		check(ok, f("LOW at %d: that many parts, from the first, are exactly an octave under the rest", low));
	}
	Rig r;
	singFrench(r, 60.f);
	float least = 99.f, most = 0.f;
	bool grows = true;
	for (int v = 0; v < PARTS; v++) {
		std::vector<int> up = rises(r.gate[v]);
		for (int i = 0; i < r.size(); i++)
			if (r.gate[v][i] > 0.f) {
				least = std::min(least, r.gate[v][i]);
				most = std::max(most, r.gate[v][i]);
			}
		grows = grows && !up.empty() && r.gate[v][up[0] + (int) (2.f * SR)] > r.gate[v][up[0]] * 1.5f;
	}
	std::printf("  (a part's gate is between %.1f V and %.1f V)\n", least, most);
	check(least > 4.5f && most <= 10.f, "a part's gate is never under 4.5 V nor over 10 V while it sings");
	check(grows, "it comes in soft and is at its height a second and a half on");
	bool vowels = true;
	int changes = 0;
	for (int i = 1; i < r.size(); i++) {
		const float fifth = r.vowel[i] / 2.f;
		vowels = vowels && std::fabs(fifth - std::round(fifth)) < 1e-3f && r.vowel[i] >= 2.f - 1e-3f && r.vowel[i] <= 10.f + 1e-3f;
		changes += r.vowel[i] != r.vowel[i - 1] ? 1 : 0;
	}
	check(vowels, "VOWEL is always one of five steps, 2 V to 10 V");
	check(changes > 20, f("and it moves through the line as it is sung (%d changes in a minute)", changes));
}

// ---------------------------------------------------------------- the overlaps

TEST(join_and_press) {
	// JOIN at full: the parts come in under the precentor's last notes
	Rig r;
	r.c.join = 1.f;
	r.c.drift = 0.f;
	singFrench(r, 20.f);
	std::vector<int> pre = falls(r.preGate);
	int first = r.size();
	for (int v = 0; v < PARTS; v++) {
		std::vector<int> up = rises(r.gate[v]);
		if (!up.empty())
			first = std::min(first, up[0]);
	}
	// French's first line is given out in 4.5 s; its last three notes take 2 s
	check(pre.size() >= 8 && first < pre[7] && std::abs(first - (int) (2.5f * SR)) <= 6,
	      f("with JOIN at full the parts come in as he begins his last three notes (%.2f s into a line of 4.5 s)", first / SR));
	Rig mid;
	mid.c.join = 0.5f;
	mid.c.drift = 0.f;
	singFrench(mid, 20.f);
	first = mid.size();
	for (int v = 0; v < PARTS; v++) {
		std::vector<int> up = rises(mid.gate[v]);
		if (!up.empty())
			first = std::min(first, up[0]);
	}
	check(std::abs(first - (int) (4.5f * SR)) <= 6, "in the middle they come in as he ends");

	// PRESS at full: the next line is given out as soon as all are on the last note
	Rig p;
	p.c.press = 1.f;
	p.c.hold = 3.f;
	p.c.join = 0.f;
	singFrench(p, 80.f);
	std::vector<int> d = p.where_(p.done), up = rises(p.preGate);
	bool over = d.size() >= 2 && up.size() > 8;
	if (over)
		over = up[8] < d[0] && std::abs(up[8] - (d[0] - (int) (3.f * SR))) <= 6;
	check(over, "with PRESS at full the next line is given out HOLD before the gates fall: over the held last note");
	bool breath = true;
	for (int v = 0; v < PARTS; v++) {
		std::vector<int> g = rises(p.gate[v]), fl = falls(p.gate[v]);
		for (size_t k = 0; k + 1 < g.size() && k < fl.size(); k++)
			breath = breath && g[k + 1] - fl[k] >= (int) (BREATH * SR) - 2;
	}
	check(breath, f("however the knobs are set a part's gate is down for at least %.1f s between lines", BREATH));
	// everything overlapping at once
	Rig all;
	all.c.press = 1.f;
	all.c.join = 1.f;
	all.c.hold = 0.f;
	all.c.stretch = 1.f;
	singFrench(all, 120.f);
	breath = true;
	for (int v = 0; v < PARTS; v++) {
		std::vector<int> g = rises(all.gate[v]), fl = falls(all.gate[v]);
		for (size_t k = 0; k + 1 < g.size() && k < fl.size(); k++)
			breath = breath && g[k + 1] - fl[k] >= (int) (BREATH * SR) - 2;
	}
	const int lines = all.count(all.done);
	check(breath && lines > 8, f("with JOIN and PRESS at full, HOLD at nothing and STRETCH at 1 it still breathes between lines (%d lines in two minutes)", lines));
}

// ---------------------------------------------------------------- the opening

TEST(the_opening) {
	Rig r;
	r.c.grace = 0.f;
	r.french();
	r.c.opening = true;
	r.c.low = 0;
	r.c.sing = true;
	r.run(150.f);
	std::vector<int> d = r.where_(r.done), pre = rises(r.preGate), preDown = falls(r.preGate);
	check(d.size() >= 5, f("five lines and more in 150 s (%d)", (int) d.size()));
	// first line: one long gate from the precentor, at the parts' pace
	check(pre.size() > 2 && pre[0] <= 2 && preDown[0] >= d[0] - 2, "in the first line the precentor is not giving out: he sings it through with one gate, to the line's end");
	int firstTurn = 0;
	for (int i = 1; i < d[0]; i++)
		if (!same(r.prePitch[i], r.prePitch[i - 1])) {
			firstTurn = i;
			break;
		}
	check(std::abs(firstTurn - (int) (1.5f * SR)) <= 3, "at the pace the parts will sing it: STRETCH times as slow as taught");
	std::vector<int> enters;
	for (int v = 0; v < PARTS; v++)
		enters.push_back(rises(r.gate[v])[0]);
	std::sort(enters.begin(), enters.end());
	bool oneByOne = enters[0] > (int) (1.f * SR);
	for (int k = 1; k < PARTS; k++)
		oneByOne = oneByOne && enters[k] - enters[k - 1] > (int) (1.f * SR);
	check(oneByOne && enters[3] < d[0] - (int) (2.f * SR),
	      f("the parts join him one at a time as the first line goes (%.1f, %.1f, %.1f and %.1f s in)", enters[0] / SR, enters[1] / SR, enters[2] / SR, enters[3] / SR));
	// a part that joins late is where he is, not at the start
	int late = 0;
	for (int v = 1; v < PARTS; v++)
		if (rises(r.gate[v])[0] > rises(r.gate[late])[0])
			late = v;
	const int in = rises(r.gate[late])[0];
	check(r.where[late][in + 2] > 0.5f && r.where[late][in + 2] < 0.9f,
	      f("a part that joins late comes in where the tune has got to (%.0f%% of the way through the line)", 100.f * r.where[late][in + 2]));
	// second line: all together with him, still not given out
	check(pre.size() > 2 && pre[1] > d[0] && preDown.size() > 1 && preDown[1] >= d[1] - 2, "the second line too is sung through, not given out");
	int together = 0;
	for (int v = 0; v < PARTS; v++) {
		std::vector<int> up = rises(r.gate[v]);
		together += up.size() > 1 && std::abs(up[1] - pre[1]) < (int) (1.f * SR) ? 1 : 0;
	}
	check(together == PARTS, "and this time all four are with him from its start");
	// third line on: given out, at the pace taught
	check(pre.size() > 4 && pre[2] > d[1] && std::abs((pre[3] - pre[2]) - (int) (0.5f * SR)) <= 3,
	      "from the third line each line is given out first, as it was taught");
	// second verse: its first line is given out
	Rig two;
	two.c.grace = 0.f;
	two.french();
	two.c.sing = true;
	two.run(260.f);
	std::vector<int> v2 = two.where_(two.verse);
	std::vector<int> pre2 = rises(two.preGate);
	bool given = v2.size() >= 2;
	if (given) {
		std::vector<int> after;
		for (size_t i = 0; i < pre2.size(); i++)
			if (pre2[i] >= v2[1] - 2)
				after.push_back(pre2[i]);
		given = after.size() >= 2 && std::abs((after[1] - after[0]) - (int) (0.5f * SR)) <= 3;
	}
	check(given, "in the second verse every line is given out, the first too");
	// with the opening off, the very first line is given out
	Rig off;
	off.french();
	off.c.opening = false;
	off.c.sing = true;
	off.run(10.f);
	std::vector<int> p = rises(off.preGate);
	check(p.size() >= 8 && std::abs((p[1] - p[0]) - (int) (0.5f * SR)) <= 3, "with the opening off the first line is given out like any other");
}

// ---------------------------------------------------------------- live, and stopping

TEST(a_line_played_in_is_answered) {
	Rig r;
	r.c.low = 0;
	for (int i = 0; i < 6; i++)
		r.play(SIX[i], 0.25f, 0.25f);
	check(r.count(r.preGate) == (int) (6 * 0.25f * SR), "with LEARN and SING off, what is played in is passed on at PRECENTOR");
	check(r.count(r.line) == 0, "nothing is answered until the line ends");
	r.run(0.4f); // REST is 0.8 s: 0.25 + 0.4 has not passed it; this takes it past
	r.run(0.3f);
	r.run(30.f);
	check(r.count(r.done) == 1, "once it ends it is answered: one DONE");
	check(r.l.linesKept() == 0, "and it is not kept as a tune");
	bool sung = true;
	for (int v = 0; v < PARTS; v++)
		sung = sung && rises(r.gate[v]).size() == 1 && falls(r.gate[v]).size() == 1;
	check(sung, "all four parts sing it once");
	check(r.count(r.verse) == 0, "no VERSE: that is for a tune it was taught");
	// a second line while the first is being answered waits its turn
	Rig two;
	for (int n = 0; n < 2; n++) {
		for (int i = 0; i < 3; i++)
			two.play(SIX[i + n], 0.2f, 0.1f);
		two.endLine();
		two.run(0.5f);
	}
	two.run(40.f);
	bool breath = true;
	for (int v = 0; v < PARTS; v++) {
		std::vector<int> g = rises(two.gate[v]), fl = falls(two.gate[v]);
		breath = breath && g.size() == 2 && fl.size() == 2 && g[1] - fl[0] >= (int) (BREATH * SR) - 2;
	}
	check(breath && two.count(two.done) == 2, "a second line played in during the answer is sung after it, with a breath between");
}

TEST(stopping_and_starting_again) {
	Rig r;
	singFrench(r, 8.f); // the parts are part way through the first line
	check(r.o.line && r.l.singing(), "eight seconds in, the parts are singing the first line");
	r.c.sing = false;
	const int from = r.size();
	r.run(60.f);
	check(r.count(r.done, from) == 1 && !r.l.singing(), "SING off: the line in hand is sung to its end, and that is all");
	check(r.count(r.preGate, from + (int) (20.f * SR)) == 0, "the precentor gives out nothing more");
	r.c.sing = true;
	const int again = r.size();
	r.run(3.f);
	std::vector<int> p = rises(r.preGate);
	bool top = false;
	for (size_t i = 0; i < p.size(); i++)
		if (p[i] >= again) {
			top = same(r.prePitch[p[i] + 1], 0.f);
			break;
		}
	check(r.count(r.verse, again) == 1 && top, "SING on again starts from the first line");
	// RESET
	r.run(12.f);
	check(r.o.line, "and it is under way again");
	r.c.reset = true;
	r.step();
	bool down = !r.o.line && !r.o.preGate;
	const int mark = r.size();
	r.run(2.f);
	check(down, "RESET: every gate falls at once");
	check(r.count(r.verse, mark) == 1 && r.l.singing(), "and the tune begins again from its first line");
	// LEARN stops the singing too
	r.run(8.f);
	r.c.learn = true;
	const int learn = r.size();
	r.run(60.f);
	check(!r.l.singing() && r.count(r.done, learn) == 1, "turning LEARN on ends the singing after the line in hand");
	check(r.l.linesKept() == 4, "and the tune is still there until a note is played in");
}

// ---------------------------------------------------------------- whatever comes in

TEST(whatever_comes_in) {
	// one note; thirty-two; a note longer than a minute; a tune of one pitch
	{
		Rig r;
		r.c.learn = true;
		r.play(0.f, 0.3f, 0.1f);
		r.endLine();
		r.c.learn = false;
		r.c.sing = true;
		r.c.grace = 1.f;
		r.run(60.f);
		check(r.count(r.done) >= 3, f("a tune of one line of one note is sung round (%d times in a minute)", r.count(r.done)));
		int graces = 0;
		for (int v = 0; v < PARTS; v++)
			for (int i = 0; i < r.size(); i++)
				graces += r.grace[v][i] != 0 ? 1 : 0;
		check(graces == 0, "and with only one pitch to its name there is nothing to grace it with");
	}
	{
		Rig r;
		r.c.learn = true;
		for (int n = 0; n < 32; n++)
			r.play((float) ((n * 5) % 12), 0.1f, 0.05f);
		r.endLine();
		r.c.learn = false;
		r.c.sing = true;
		r.c.grace = 1.f;
		r.c.drift = 0.4f;
		r.c.stretch = 8.f;
		r.run(200.f);
		bool finite = true, order = true;
		for (int v = 0; v < PARTS; v++)
			for (int i = 0; i < r.size(); i++)
				finite = finite && std::isfinite(r.pitch[v][i]) && r.gate[v][i] >= 0.f && r.gate[v][i] <= 10.f;
		check(finite && r.count(r.done) >= 1, "thirty-two notes at STRETCH 8 with everything at full: sung to the end, all numbers");
		(void) order;
	}
	{
		Rig r;
		r.c.learn = true;
		r.c.pitch = 0.f;
		r.c.gate = true;
		r.run(70.f);
		r.c.gate = false;
		r.run(1.f);
		check(r.l.linesKept() == 1 && r.l.tune.lines[0].notes[0].length <= MOST_NOTE + 1e-3f, "a note held for seventy seconds is kept as a minute");
	}
	// every control thrown about, the gate and pitch too
	Rig r;
	r.french();
	Rng dice;
	dice.seed(4242u);
	bool finite = true;
	for (int n = 0; n < 3000; n++) {
		r.c.stretch = -2.f + 14.f * dice.uniform();
		r.c.drift = -0.5f + 1.5f * dice.uniform();
		r.c.grace = -1.f + 3.f * dice.uniform();
		r.c.join = -1.f + 3.f * dice.uniform();
		r.c.press = -1.f + 3.f * dice.uniform();
		r.c.hold = -2.f + 12.f * dice.uniform();
		r.c.rest = -1.f + 6.f * dice.uniform();
		r.c.low = (int) (dice.next() % 5) - 1;
		r.c.opening = dice.uniform() < 0.5f;
		r.c.sing = dice.uniform() < 0.8f;
		r.c.learn = dice.uniform() < 0.1f;
		r.c.gate = dice.uniform() < 0.5f;
		r.c.pitch = -12.f + 24.f * dice.uniform();
		r.c.end = dice.uniform() < 0.1f;
		r.c.reset = dice.uniform() < 0.02f;
		r.c.fresh = dice.uniform() < 0.05f;
		r.pitch[0].clear();
		for (int i = 0; i < 400; i++) {
			r.l.process(r.c, r.o);
			r.c.end = r.c.reset = r.c.fresh = false;
			for (int v = 0; v < PARTS; v++)
				finite = finite && std::isfinite(r.o.partPitch[v]) && r.o.partGate[v] >= 0.f && r.o.partGate[v] <= 10.f
				         && r.o.partWhere[v] >= 0.f && r.o.partWhere[v] <= 1.f;
			finite = finite && std::isfinite(r.o.prePitch) && r.o.vowel >= 0.f && r.o.vowel <= 10.001f && r.o.preWhere >= 0.f && r.o.preWhere <= 1.f;
		}
	}
	check(finite, "ten minutes of every control, gate and pitch thrown about: every output a number and in its range");
	check(r.l.linesKept() <= MAX_LINES, "and no more than eight lines kept");
}

TEST(what_it_costs) {
	Lining l;
	l.setRate(48000.f);
	builtIn(0, l.tune);
	l.tuneChanged();
	Controls c;
	c.sing = true;
	c.grace = 1.f;
	Output o;
	const auto start = std::chrono::steady_clock::now();
	float sink = 0.f;
	for (int i = 0; i < 48000 * 60; i++) {
		l.process(c, o);
		sink += o.partPitch[0] + o.partGate[3];
	}
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (a minute of singing at 48 kHz: %.3f%% of one core; sum %.1f)\n", 100. * seconds / 60., sink);
	check(seconds / 60. < 0.01, "it costs under 1% of a core");
}

int main() {
	RUN(at_rest);
	RUN(the_tune_is_kept_as_played);
	RUN(the_scale_is_the_tunes_own);
	RUN(french_is_french);
	RUN(given_out_as_taught);
	RUN(graced_with_its_own_notes);
	RUN(grace_at_nothing_adds_nothing);
	RUN(each_at_its_own_pace);
	RUN(a_new_singing_each_time);
	RUN(low_parts_and_levels);
	RUN(join_and_press);
	RUN(the_opening);
	RUN(a_line_played_in_is_answered);
	RUN(stopping_and_starting_again);
	RUN(whatever_comes_in);
	RUN(what_it_costs);
	std::printf("salm: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
