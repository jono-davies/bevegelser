// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Lining.hpp"
#include <algorithm>
#include <cmath>

namespace salm {

namespace {

const float SAME = 0.03f; // volts: pitches nearer than this are one note

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float classOf(float pitch) {
	float c = pitch - std::floor(pitch);
	return c >= 1.f ? 0.f : c;
}
// How far apart two pitch classes are, round the octave.
float apart(float a, float b) {
	float d = std::fabs(a - b);
	return d > 0.5f ? 1.f - d : d;
}

} // namespace

float Line::seconds() const {
	float s = 0.f;
	for (int i = 0; i < count; i++)
		s += notes[i].length;
	return s;
}

// ---------------------------------------------------------------- the scale

void Scale::add(float pitch) {
	const float c = classOf(pitch);
	for (int i = 0; i < count; i++)
		if (apart(classes[i], c) < SAME) {
			uses[i]++;
			return;
		}
	if (count < MOST) {
		classes[count] = c;
		uses[count] = 1;
		count++;
	}
}

void Scale::add(const Line& line) {
	for (int i = 0; i < line.count; i++)
		add(line.notes[i].pitch);
}

void Scale::add(const Tune& tune) {
	for (int l = 0; l < tune.count; l++)
		add(tune.lines[l]);
}

bool Scale::has(float pitch) const {
	const float c = classOf(pitch);
	for (int i = 0; i < count; i++)
		if (apart(classes[i], c) < SAME)
			return true;
	return false;
}

bool Scale::usable(int i) const {
	if (uses[i] >= 2)
		return true;
	int strong = 0;
	for (int k = 0; k < count; k++)
		strong += uses[k] >= 2 ? 1 : 0;
	return strong < 3;
}

bool Scale::above(float pitch, float& note) const {
	float best = 1e9f;
	const float octave = std::floor(pitch);
	for (int i = 0; i < count; i++) {
		if (!usable(i))
			continue;
		for (int o = -1; o <= 1; o++) {
			const float cand = classes[i] + octave + o;
			if (cand > pitch + SAME && cand < best)
				best = cand;
		}
	}
	if (best - pitch > REACH)
		return false;
	note = best;
	return true;
}

bool Scale::below(float pitch, float& note) const {
	float best = -1e9f;
	const float octave = std::floor(pitch);
	for (int i = 0; i < count; i++) {
		if (!usable(i))
			continue;
		for (int o = -1; o <= 1; o++) {
			const float cand = classes[i] + octave + o;
			if (cand < pitch - SAME && cand > best)
				best = cand;
		}
	}
	if (pitch - best > REACH)
		return false;
	note = best;
	return true;
}

int Scale::between(float from, float to, float* notes, int most) const {
	const float lo = std::min(from, to), hi = std::max(from, to);
	float found[64];
	int n = 0;
	for (int o = (int) std::floor(lo) - 1; o <= (int) std::floor(hi) + 1; o++)
		for (int i = 0; i < count; i++) {
			if (!usable(i))
				continue;
			const float cand = classes[i] + o;
			if (cand > lo + SAME && cand < hi - SAME && n < 64)
				found[n++] = cand;
		}
	std::sort(found, found + n);
	if (to < from)
		std::reverse(found, found + n);
	const int take = std::min(n, most);
	for (int i = 0; i < take; i++)
		notes[i] = found[n - take + i];
	return take;
}

// ---------------------------------------------------------------- the ear

void Ear::reset() {
	open = high = full = false;
	since = low = moved = 0.f;
	noteOn = lineDone = false;
	line.count = 0;
}

void Ear::begin(float volts) {
	if (!open) {
		line.count = 0;
		open = true;
		full = false;
	}
	else if (line.count > 0 && !full) {
		Note& last = line.notes[line.count - 1];
		last.length = clampf(since, LEAST_NOTE, MOST_NOTE);
		last.sounded = std::min(last.sounded, last.length);
	}
	if (line.count < MAX_NOTES) {
		Note& n = line.notes[line.count++];
		n.pitch = volts;
		n.length = n.sounded = 0.f;
		since = 0.f;
	}
	else
		full = true;
	low = moved = 0.f;
	pitch = volts;
	noteOn = true;
}

void Ear::finish() {
	if (line.count > 0 && !full) {
		Note& last = line.notes[line.count - 1];
		if (high)
			last.sounded = since;
		last.sounded = clampf(last.sounded, LEAST_NOTE, MOST_NOTE);
		last.length = last.sounded;
	}
	open = false;
	lineDone = line.count > 0;
}

void Ear::process(float volts, bool gate, bool end, float rest, float dt) {
	noteOn = lineDone = false;
	if (gate && !high)
		begin(volts);
	else if (gate && open && !full) {
		Note& n = line.notes[line.count - 1];
		if (since < 0.002f) {
			// a pitch that lands a moment after its gate is the note's pitch
			n.pitch = volts;
			pitch = volts;
		}
		else if (std::fabs(volts - n.pitch) > 0.04f) {
			// a pitch that moves and stays while the gate is held is the next note
			moved += dt;
			if (moved > 0.002f) {
				n.sounded = since;
				begin(volts);
			}
		}
		else
			moved = 0.f;
	}
	else if (!gate && high && open && !full)
		line.notes[line.count - 1].sounded = since;
	high = gate;
	if (open) {
		since += dt;
		if (!gate) {
			low += dt;
			if (low > rest)
				finish();
		}
		if (end && open)
			finish();
	}
}

// ---------------------------------------------------------------- a singing

void makePlan(Plan& plan, const Line& line, const Scale& scale, const Character& who,
              float stretch, float drift, float grace, Rng& rng, bool plain) {
	plan.count = 0;
	plan.at = 0;
	plan.notes = line.count;
	plan.doneSent = false;
	auto seg = [&](float at, float pitch, int note, int kind) {
		if (plan.count >= MAX_SEGS)
			return;
		// never out of order, and never two in one moment
		if (plan.count > 0 && at < plan.segs[plan.count - 1].at + 0.01f)
			at = plan.segs[plan.count - 1].at + 0.01f;
		Seg& s = plan.segs[plan.count++];
		s.at = at;
		s.pitch = pitch;
		s.note = (short) note;
		s.grace = (signed char) kind;
	};
	const float pace = stretch * (1.f + (plain ? 0.f : drift * who.pace));
	float t = 0.f;
	for (int i = 0; i < line.count; i++) {
		const Note& n = line.notes[i];
		const bool last = i == line.count - 1;
		float length = n.length * pace;
		if (!plain)
			length *= 1.f + 0.5f * drift * rng.bipolar();
		length = std::max(length, 0.12f);
		plan.vowel[i] = n.vowel;
		float begins = t;  // where the note's own pitch begins
		float graced = 0.f; // how long a grace before it takes
		float nb = 0.f;
		if (!plain) {
			const float r = rng.uniform();
			const float cut = grace * 0.9f * who.habit[CUT], lean = grace * 0.7f * who.habit[LEAN];
			if (r < cut && scale.above(n.pitch, nb)) {
				// cut: into the note from the note above
				graced = std::min(0.04f + 0.05f * rng.uniform(), 0.4f * length);
				seg(t, nb, i, 1);
			}
			else if (r >= cut && r < cut + lean) {
				if (rng.uniform() < 0.5f && scale.below(n.pitch, nb)) {
					// lean: up into the note from the note below
					graced = std::min(length * (0.15f + 0.15f * rng.uniform()), 0.6f);
					seg(t, nb, i, -1);
				}
				else if (i > 0) {
					// or there early, and waiting
					const float early = std::min(0.2f * (t - plan.noteAt[i - 1]), 0.5f);
					begins = t - early * rng.uniform();
				}
			}
		}
		plan.noteAt[i] = std::min(begins, t);
		seg(begins + graced, n.pitch, i, 0);
		float free = t + graced + 0.05f; // nothing else before this
		const float body = length - graced;
		if (!plain && !last && body >= 0.8f && rng.uniform() < grace * 0.8f * who.habit[TURN]) {
			// turn: to the note beside it and back, part way through a long note. Not on
			// a line's last note, which is where they gather and is held plain.
			const bool up = rng.uniform() < 0.6f;
			bool ok = up ? scale.above(n.pitch, nb) : scale.below(n.pitch, nb);
			int kind = up ? 1 : -1;
			if (!ok) {
				ok = up ? scale.below(n.pitch, nb) : scale.above(n.pitch, nb);
				kind = -kind;
			}
			if (ok) {
				const float at = t + graced + body * (0.4f + 0.2f * rng.uniform());
				const float lasts = 0.08f + 0.14f * rng.uniform();
				seg(at, nb, i, kind);
				seg(at + lasts, n.pitch, i, 0);
				free = at + lasts + 0.08f;
			}
		}
		if (!plain && !last && rng.uniform() < grace * who.habit[PASS]) {
			// pass: through the notes that lie between this one and the next
			float through[3];
			const float to = line.notes[i + 1].pitch;
			const int m = scale.between(n.pitch, to, through, 3);
			if (m > 0) {
				float lasts = std::min(0.45f * body, m * (0.18f + 0.12f * rng.uniform()));
				float at = std::max(t + length - lasts, free);
				if (at < t + length - 0.05f) {
					const float each = (t + length - at) / m;
					for (int j = 0; j < m; j++)
						seg(at + j * each, through[j], i, to > n.pitch ? -1 : 1);
				}
			}
		}
		if (last) {
			plan.lastAt = begins + graced;
			plan.total = t + length;
		}
		t += length;
	}
	if (line.count == 0)
		plan.lastAt = plan.total = 0.f;
}

// ---------------------------------------------------------------- the psalm

Lining::Lining() {
	rng.seed(0x9e3779b9u);
	for (int v = 0; v < PARTS; v++)
		lastFall[v] = -10.;
	drawCharacters();
}

void Lining::setRate(float sampleRate) { dt = 1.f / std::max(sampleRate, 100.f); }

void Lining::drawCharacters() {
	// The four paces run from the quickest to the slowest and the four entries
	// from first to last; who gets which is dealt out.
	float paces[PARTS] = {-1.f, -0.35f, 0.35f, 1.f}, entries[PARTS] = {0.f, 0.33f, 0.67f, 1.f};
	for (int i = PARTS - 1; i > 0; i--) {
		std::swap(paces[i], paces[rng.next() % (i + 1)]);
		std::swap(entries[i], entries[rng.next() % (i + 1)]);
	}
	for (int v = 0; v < PARTS; v++) {
		who[v].pace = clampf(paces[v] + 0.15f * rng.bipolar(), -1.f, 1.f);
		who[v].entry = entries[v];
		for (int k = 0; k < ORNAMENTS; k++)
			who[v].habit[k] = 0.25f + 0.75f * rng.uniform();
		who[v].level = 0.85f + 0.15f * rng.uniform();
	}
}

void Lining::tuneChanged() {
	scale.clear();
	scale.add(tune);
}

void Lining::keep(const Line& line) {
	if (tune.count >= MAX_LINES || line.count == 0)
		return;
	Line& kept = tune.lines[tune.count++];
	kept = line;
	for (int i = 0; i < kept.count; i++)
		kept.notes[i].vowel = (1 + rng.next() % VOWELS) / (float) VOWELS;
	tuneChanged();
	shown = kept;
	shownIndex = tune.count - 1;
}

void Lining::stopNow() {
	giving = false;
	pre.valid = false;
	for (int v = 0; v < PARTS; v++) {
		cur[v].valid = next[v].valid = false;
		lastFall[v] = now;
	}
	active = stopping = false;
	nextAt = -1.;
}

void Lining::reset() {
	stopNow();
	ear.reset();
	now = 0.;
	for (int v = 0; v < PARTS; v++)
		lastFall[v] = -10.;
	wasLearn = wasSing = clearOnNote = heard = false;
	shownIndex = -1;
	shown.count = 0;
}

void Lining::answer(const Line& line, int index, double givenEnd, const Controls& c, bool opening, int openingLine) {
	const float stretch = clampf(c.stretch, 1.f, 8.f), drift = clampf(c.drift, 0.f, 0.4f), grace = clampf(c.grace, 0.f, 1.f);
	const float spread = std::max(2.f * drift * 2.5f, 0.05f); // seconds between the first part in and the last
	double base = now;
	if (opening) {
		for (int v = 0; v < PARTS; v++)
			base = std::max(base, lastFall[v] + BREATH);
		Character plainOne;
		makePlan(pre, line, scale, plainOne, stretch, 0.f, 0.f, rng, true);
		pre.start = pre.enter = base;
		pre.line = index;
		pre.valid = true;
	}
	double gathered = givenEnd;
	if (opening)
		gathered = base + pre.lastAt;
	for (int v = 0; v < PARTS; v++) {
		Plan& p = next[v];
		makePlan(p, line, scale, who[v], stretch, drift, grace, rng);
		p.line = index;
		if (opening) {
			// In the opening the parts sing in the precentor's time. For the very first
			// line they come in one at a time as it goes, and where he has got to.
			p.start = base;
			p.enter = base + (openingLine == 0 ? (0.15f + 0.6f * who[v].entry) * pre.lastAt : who[v].entry * spread);
		}
		else {
			const float join = clampf(c.join, 0.f, 1.f);
			float offset;
			if (join < 0.5f)
				offset = AFTER * (1.f - 2.f * join);
			else {
				// under his last notes: as far back as his last three, or three fifths of the line
				float back = 0.f;
				for (int i = std::max(0, line.count - 3); i < line.count; i++)
					back += line.notes[i].length;
				offset = -(2.f * join - 1.f) * std::min(back, 0.6f * line.seconds());
			}
			p.enter = std::max(givenEnd + offset + who[v].entry * spread, now + 0.02);
			p.start = p.enter;
		}
		if (p.enter < lastFall[v] + BREATH) {
			const double late = lastFall[v] + BREATH - p.enter;
			p.enter += late;
			if (!opening)
				p.start += late;
		}
		gathered = std::max(gathered, std::max(p.start + p.lastAt, p.enter + 0.2));
	}
	const double lineFall = gathered + std::max(clampf(c.hold, 0.f, 6.f), 0.25f);
	for (int v = 0; v < PARTS; v++) {
		Plan& p = next[v];
		p.gathered = gathered;
		p.lineFall = lineFall;
		p.fall = lineFall + 0.12 * who[v].entry;
		p.valid = true;
		lastFall[v] = p.fall;
	}
	if (opening) {
		pre.gathered = gathered;
		pre.lineFall = pre.fall = lineFall;
	}
	if (active && !stopping) {
		// PRESS: from a pause after the gates fall, to as soon as all are on the last note.
		double at = lineFall + PAUSE + (gathered - (lineFall + PAUSE)) * clampf(c.press, 0.f, 1.f);
		at = std::max(at, givenEnd + 0.2);
		if (opening)
			at = std::max(at, lineFall + BREATH); // he was singing too, and breathes
		nextAt = at;
	}
	else
		nextAt = -1.;
}

void Lining::beginLine(const Controls& c) {
	const Line& line = tune.lines[lineIx];
	const bool opening = c.opening && verseNo == 0 && lineIx < 2;
	if (lineIx == 0) {
		verseFlag = true;
		versesBegun++;
	}
	shown = line;
	shownIndex = lineIx;
	if (opening)
		answer(line, lineIx, now, c, true, lineIx);
	else {
		giving = true;
		giveStart = now;
		given = line;
		giveNote = 0;
		giveNoteAt = 0.f;
		pre.valid = false;
		answer(line, lineIx, now + line.seconds(), c, false, 0);
	}
	lineIx = (lineIx + 1) % tune.count;
	if (lineIx == 0)
		verseNo++;
}

void Lining::process(const Controls& c, Output& out) {
	now += dt;
	out = Output();
	if (c.fresh)
		drawCharacters();
	if (c.learn && !wasLearn)
		clearOnNote = true;
	wasLearn = c.learn;

	// ---- what is played in, unless the psalm is being sung
	if (!active) {
		ear.process(c.pitch, c.gate, c.end, clampf(c.rest, 0.05f, 10.f), dt);
		if (ear.noteOn) {
			heard = true;
			if (c.learn && clearOnNote) {
				tune.clear();
				scale.clear();
				clearOnNote = false;
			}
		}
		if (ear.lineDone) {
			if (c.learn)
				keep(ear.line);
			else {
				// played in to be answered: graced from the tune's notes and its own
				tuneChanged();
				scale.add(ear.line);
				Line line = ear.line;
				for (int i = 0; i < line.count; i++)
					line.notes[i].vowel = (1 + rng.next() % VOWELS) / (float) VOWELS;
				shown = line;
				shownIndex = -1;
				answer(line, -1, now, c, false, 0);
			}
		}
	}
	else
		ear.idle(c.gate);

	// ---- SING
	const bool want = c.sing && !c.learn && tune.count > 0;
	if (want && !wasSing) {
		tuneChanged();
		active = true;
		stopping = false;
		lineIx = verseNo = versesBegun = 0;
		nextAt = now;
	}
	else if (!want && wasSing && active) {
		stopping = true; // the line in hand is the last
		nextAt = -1.;
	}
	wasSing = want;
	if (c.reset) {
		stopNow();
		if (want) {
			active = true;
			lineIx = verseNo = versesBegun = 0;
			nextAt = now + BREATH;
		}
	}
	if (active && !stopping && nextAt >= 0. && now >= nextAt)
		beginLine(c);
	if (verseFlag) {
		out.verse = true;
		verseFlag = false;
	}

	// ---- the precentor
	bool preOn = false;
	if (giving) {
		const float local = (float) (now - giveStart);
		while (giveNote < given.count && local >= giveNoteAt + given.notes[giveNote].length) {
			giveNoteAt += given.notes[giveNote].length;
			giveNote++;
		}
		if (giveNote >= given.count)
			giving = false;
		else {
			const Note& n = given.notes[giveNote];
			prePitch = n.pitch;
			out.preGate = local - giveNoteAt < n.sounded;
			out.preWhere = (giveNote + clampf((local - giveNoteAt) / std::max(n.length, 1e-3f), 0.f, 1.f)) / given.count;
			vowelOut = n.vowel;
			preOn = true;
		}
	}
	else if (pre.valid) {
		if (now >= pre.fall)
			pre.valid = false;
		else {
			const float local = (float) (now - pre.start);
			while (pre.at + 1 < pre.count && pre.segs[pre.at + 1].at <= local)
				pre.at++;
			const Seg& s = pre.segs[pre.at];
			prePitch = s.pitch;
			out.preGate = true;
			const float from = pre.noteAt[s.note], to = s.note + 1 < pre.notes ? pre.noteAt[s.note + 1] : pre.total;
			out.preWhere = (s.note + clampf((local - from) / std::max(to - from, 1e-3f), 0.f, 1.f)) / std::max(pre.notes, 1);
			preOn = true;
		}
	}
	else if (!active && heard) {
		// not singing: what is played in is passed on
		prePitch = ear.pitch;
		out.preGate = c.gate;
	}
	out.prePitch = prePitch;
	out.preOn = preOn;

	// ---- the parts
	int on = 0, noteOf[PARTS];
	float vowelOf[PARTS];
	bool allGathered = true, busy = giving || pre.valid;
	for (int v = 0; v < PARTS; v++) {
		if (next[v].valid && now >= next[v].enter) {
			cur[v] = next[v];
			next[v].valid = false;
		}
		busy = busy || next[v].valid;
		Plan& p = cur[v];
		bool sings = false;
		if (p.valid) {
			busy = true;
			const float local = (float) (now - p.start);
			while (p.at + 1 < p.count && p.segs[p.at + 1].at <= local)
				p.at++;
			if (!p.doneSent && now >= p.lineFall) {
				p.doneSent = true;
				if (v == 0)
					out.done = true;
			}
			if (now >= p.fall)
				p.valid = false;
			else if (now >= p.enter && p.count > 0) {
				sings = true;
				const Seg& s = p.segs[p.at];
				partPitch[v] = s.pitch;
				const float from = p.noteAt[s.note], to = s.note + 1 < p.notes ? p.noteAt[s.note + 1] : p.total;
				out.partWhere[v] = p.line == shownIndex
					? (s.note + clampf((local - from) / std::max(to - from, 1e-3f), 0.f, 1.f)) / std::max(p.notes, 1)
					: 1.f; // still on the last note of the line before
				out.partGrace[v] = s.grace;
				// it comes in under the others and grows
				out.partGate[v] = 10.f * who[v].level * (0.55f + 0.45f * clampf((float) (now - p.enter) / 1.5f, 0.f, 1.f));
				noteOf[on] = s.note;
				vowelOf[on] = p.vowel[s.note];
				on++;
				allGathered = allGathered && now >= p.gathered;
			}
		}
		out.partOn[v] = sings;
		out.partPitch[v] = partPitch[v] - (v < c.low ? 1.f : 0.f);
	}
	if (on > 0) {
		// the vowel of the note most of them are on: the middle one's
		for (int i = 1; i < on; i++)
			for (int j = i; j > 0 && noteOf[j] < noteOf[j - 1]; j--) {
				std::swap(noteOf[j], noteOf[j - 1]);
				std::swap(vowelOf[j], vowelOf[j - 1]);
			}
		if (!preOn || on >= 2)
			vowelOut = vowelOf[on / 2];
	}
	out.vowel = 10.f * vowelOut;
	out.line = on > 0;
	if (active && stopping && !busy)
		active = stopping = false;

	out.lineIndex = shownIndex;
	out.verseCount = versesBegun;
	out.state = c.learn ? LEARNING : (giving ? GIVING : (on > 0 && allGathered ? GATHERED : (on > 0 || pre.valid ? SINGING : IDLE)));
}

// ---------------------------------------------------------------- the tunes that come with it

namespace {

// FRENCH, from the Scottish Psalter of 1615 (in England it is called DUNDEE):
// common metre, its four lines in semitones from the keynote.
const int FRENCH_NOTES[4][8] = {
	{0, 4, 5, 7, 0, 2, 4, 5},
	{4, 2, 0, 0, -1, 0, 99, 99},
	{7, 12, 11, 9, 7, 7, 6, 7},
	{4, 2, 0, 0, -1, 0, 99, 99},
};

} // namespace

int builtInCount() { return 1; }

const char* builtInName(int which) { return which == 0 ? "French (Scottish Psalter, 1615)" : ""; }

bool builtIn(int which, Tune& tune) {
	if (which != 0)
		return false;
	Rng words;
	words.seed(1615u);
	tune.clear();
	for (int l = 0; l < 4; l++) {
		Line& line = tune.lines[tune.count++];
		line.count = 0;
		for (int i = 0; i < 8 && FRENCH_NOTES[l][i] != 99; i++) {
			Note& n = line.notes[line.count++];
			n.pitch = FRENCH_NOTES[l][i] / 12.f;
			n.length = 0.5f;
			n.sounded = 0.42f;
			n.vowel = (1 + words.next() % VOWELS) / (float) VOWELS;
		}
		// each line ends on a note twice as long
		line.notes[line.count - 1].length = line.notes[line.count - 1].sounded = 1.f;
	}
	return true;
}

} // namespace salm
