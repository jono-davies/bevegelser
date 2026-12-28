// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Ring.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace belhring {

namespace {

inline float clampf(float x, float a, float b) { return !(x > a) ? a : (x > b ? b : x); }

// One change from its figures, on so many bells. Places at the two ends may be left out, as ringers leave them.
bool readChange(const std::string& text, int stage, Change& out) {
	bool made[MOST] = {};
	if (text != "x") {
		if (text.empty())
			return false;
		for (char ch : text) {
			if (ch < '1' || ch > '0' + stage)
				return false;
			made[ch - '1'] = true;
		}
	}
	// the rest must pair off; try it as written, then with the front made, the back, and both
	for (int attempt = 0; attempt < 4; attempt++) {
		bool with[MOST];
		for (int i = 0; i < stage; i++)
			with[i] = made[i];
		if (attempt & 1)
			with[0] = true;
		if (attempt & 2)
			with[stage - 1] = true;
		uint8_t swaps = 0;
		bool fits = true;
		for (int i = 0; i < stage && fits;) {
			if (with[i])
				i++;
			else if (i + 1 < stage && !with[i + 1]) {
				swaps |= (uint8_t) (1 << i);
				i += 2;
			}
			else
				fits = false;
		}
		if (fits) {
			out.swaps = swaps;
			return true;
		}
		if (text == "x")
			break; // a cross is a cross: on an odd number of bells there is none
	}
	return false;
}

// A run of changes with no comma in it.
bool readRun(const std::string& text, int stage, std::vector<Change>& out) {
	std::string figures;
	auto flush = [&]() {
		if (figures.empty())
			return true;
		Change c;
		if (!readChange(figures, stage, c))
			return false;
		out.push_back(c);
		figures.clear();
		return true;
	};
	for (char ch : text) {
		if (ch == 'x') {
			if (!flush())
				return false;
			Change c;
			if (!readChange("x", stage, c))
				return false;
			out.push_back(c);
		}
		else if (ch == '.') {
			if (!flush())
				return false;
		}
		else
			figures += ch;
	}
	return flush();
}

struct Builtin {
	int stage;
	const char* name;
	const char* notation;
	const char* calls;
};

// The methods built in. Their notations are as ringers write them, and each is checked in the tests: that it
// comes round in the number of rows it should and brings up the lead head it should.
const Builtin BUILTINS[] = {
	{3, "Plain Hunt", "3.1", ""},
	{4, "Plain Hunt", "x14", ""},
	{4, "Plain Bob Minimus", "x14x14,12", ""},
	{5, "Plain Hunt", "5.1", ""},
	{5, "Plain Bob Doubles", "5.1.5.1.5,125", "0:145:123"},
	{5, "Grandsire Doubles", "3,1.5.1.5.1", "0:3.1:3.123"},
	{5, "Stedman Doubles", "3.1.5.3.1.3,1", "6::345;12::145"},
	{6, "Plain Hunt", "x16", ""},
	{6, "Plain Bob Minor", "x16x16x16,12", "0:14:1234"},
	{6, "Little Bob Minor", "x16x14,12", "0:14:1234"},
	{6, "St Clement's College Bob Minor", "x16x36x36,12", "0:14:1234"},
	{6, "Kent Treble Bob Minor", "34x34.16x12x16x12x16,16", "0:14:1234"},
	{6, "Oxford Treble Bob Minor", "x34x16x12x16x12x16,16", "0:14:1234"},
	{6, "Cambridge Surprise Minor", "x36x14x12x36x14x56,12", "0:14:1234"},
	{7, "Plain Hunt", "7.1", ""},
	{7, "Plain Bob Triples", "7.1.7.1.7.1.7,127", "0:147:12347"},
	{7, "Grandsire Triples", "3,1.7.1.7.1.7.1", "0:3.1:3.123"},
	{7, "Stedman Triples", "3.1.7.3.1.3,1", "3:5:567;9:5:567"},
	{8, "Plain Hunt", "x18", ""},
	{8, "Plain Bob Major", "x18x18x18x18,12", "0:14:1234"},
	{8, "Little Bob Major", "x18x14,12", "0:14:1234"},
	{8, "Double Norwich Court Bob Major", "x14x36x58x18,18", "0:16:1678"},
	{8, "Kent Treble Bob Major", "34x34.18x12x18x12x18x12x18,18", "0:14:1234"},
	{8, "Cambridge Surprise Major", "x38x14x1258x36x14x58x16x78,12", "0:14:1234"},
	{8, "Yorkshire Surprise Major", "x38x14x58x16x12x38x14x78,12", "0:14:1234"},
	{8, "Bristol Surprise Major", "x58x14.58x58.36.14x14.58x14x18,18", "0:14:1234"},
};
const int BUILTIN_COUNT = (int) (sizeof BUILTINS / sizeof BUILTINS[0]);

const Builtin* find(int stage, int index) {
	for (int i = 0; i < BUILTIN_COUNT; i++)
		if (BUILTINS[i].stage == stage && index-- == 0)
			return &BUILTINS[i];
	return NULL;
}

const int SCALE_LENGTH[SCALES] = {7, 7, 5, 5, 7, 6, 2};
const int SCALE_NOTES[SCALES][7] = {
	{0, 2, 4, 5, 7, 9, 11}, // major
	{0, 2, 3, 5, 7, 8, 10}, // minor
	{0, 2, 4, 7, 9},        // major pentatonic
	{0, 3, 5, 7, 10},       // minor pentatonic
	{0, 2, 3, 5, 7, 9, 10}, // Dorian
	{0, 2, 4, 6, 8, 10},    // whole tone
	{0, 7},                 // fifths and octaves
};

} // namespace

bool readNotation(const std::string& text, int stage, std::vector<Change>& out) {
	if (stage < 3 || stage > MOST)
		return false;
	// tidy it: no spaces, - and X as x, "le" as the comma some write it with
	std::string t;
	for (size_t i = 0; i < text.size(); i++) {
		char ch = (char) std::tolower((unsigned char) text[i]);
		if (ch == ' ' || ch == '\t' || ch == ':')
			continue;
		if (ch == '-')
			ch = 'x';
		if (ch == 'l' && i + 1 < text.size() && std::tolower((unsigned char) text[i + 1]) == 'e') {
			ch = ',';
			i++;
		}
		t += ch;
	}
	if (t.empty())
		return false;
	std::vector<Change> all;
	const bool halves = t.find(',') != std::string::npos || t.find('&') != std::string::npos;
	size_t from = 0;
	while (from <= t.size()) {
		size_t to = t.find(',', from);
		if (to == std::string::npos)
			to = t.size();
		std::string part = t.substr(from, to - from);
		bool back = halves; // each half is read forwards and then back, but for its last change
		if (!part.empty() && part[0] == '+') {
			back = false;
			part.erase(0, 1);
		}
		else if (!part.empty() && part[0] == '&')
			part.erase(0, 1);
		std::vector<Change> run;
		if (part.empty() || !readRun(part, stage, run) || run.empty())
			return false;
		all.insert(all.end(), run.begin(), run.end());
		if (back)
			for (int i = (int) run.size() - 2; i >= 0; i--)
				all.push_back(run[(size_t) i]);
		from = to + 1;
	}
	if (all.empty() || all.size() > 4096)
		return false;
	out = all;
	return true;
}

bool makeMethod(const std::string& name, int stage, const std::string& notation, const std::string& calls, Method& out) {
	Method made;
	made.name = name;
	made.stage = stage;
	if (!readNotation(notation, stage, made.lead))
		return false;
	size_t from = 0;
	while (from < calls.size()) {
		size_t to = calls.find(';', from);
		if (to == std::string::npos)
			to = calls.size();
		const std::string one = calls.substr(from, to - from);
		const size_t a = one.find(':'), b = a == std::string::npos ? a : one.find(':', a + 1);
		if (b == std::string::npos)
			return false;
		CallPoint point;
		point.at = std::atoi(one.substr(0, a).c_str());
		if (point.at <= 0)
			point.at = (int) made.lead.size();
		const std::string bob = one.substr(a + 1, b - a - 1), single = one.substr(b + 1);
		if (!bob.empty() && !readNotation(bob, stage, point.bob))
			return false;
		if (!single.empty() && !readNotation(single, stage, point.single))
			return false;
		if (point.at > (int) made.lead.size() || (int) point.bob.size() > point.at || (int) point.single.size() > point.at)
			return false;
		if (!point.bob.empty() || !point.single.empty())
			made.points.push_back(point);
		from = to + 1;
	}
	std::sort(made.points.begin(), made.points.end(), [](const CallPoint& x, const CallPoint& y) { return x.at < y.at; });
	out = made;
	return true;
}

bool makeTyped(const std::string& name, int stage, const std::string& notation, const std::string& bob, const std::string& single, Method& out) {
	auto bare = [](const std::string& s) {
		std::string t;
		for (char ch : s)
			if (ch != ' ' && ch != '\t' && ch != ':' && ch != ';')
				t += ch;
		return t;
	};
	const std::string b = bare(bob), s = bare(single);
	return makeMethod(name, stage, notation, b.empty() && s.empty() ? "" : "0:" + b + ":" + s, out);
}

int builtinCount(int stage) {
	int count = 0;
	for (int i = 0; i < BUILTIN_COUNT; i++)
		count += BUILTINS[i].stage == stage;
	return count;
}
const char* builtinName(int stage, int index) {
	const Builtin* b = find(stage, index);
	return b ? b->name : "";
}
const char* builtinNotation(int stage, int index) {
	const Builtin* b = find(stage, index);
	return b ? b->notation : "";
}
bool builtin(int stage, int index, Method& out) {
	const Builtin* b = find(stage, index);
	return b && makeMethod(b->name, b->stage, b->notation, b->calls, out);
}

const char* scaleName(int scale) {
	static const char* const NAMES[SCALES] = {"major", "minor", "major pentatonic", "minor pentatonic", "Dorian", "whole tone", "fifths and octaves"};
	return NAMES[std::max(0, std::min(SCALES - 1, scale))];
}
float scaleVolts(int scale, int degree) {
	scale = std::max(0, std::min(SCALES - 1, scale));
	degree = std::max(0, degree);
	const int length = SCALE_LENGTH[scale];
	return (float) (degree / length) + (float) SCALE_NOTES[scale][degree % length] / 12.f;
}
float paceOf(float knob) { return PACE_LEAST * std::pow(PACE_MOST / PACE_LEAST, clampf(knob, 0.f, 1.f)); }
long extentOf(int stage) {
	long e = 1;
	for (int i = 2; i <= stage; i++)
		e *= i;
	return e;
}

// ------------------------------------------------------------------ the ringer

Ringer::Ringer() {
	record.assign((size_t) (extentOf(MOST) / 8 + 1), 0);
	reset(6, false);
}

void Ringer::reset(int bells, bool cover) {
	bells = std::max(LEAST, std::min(MOST, bells));
	const int moved = cover ? bells - 1 : bells;
	if (moved != m || bells != n) {
		if (moved != m) { // the method was for another number of bells
			method = Method();
			hasPending = false;
			pendingName.clear();
		}
		n = bells;
		m = moved;
	}
	if (hasPending && pending.stage == m) {
		method = pending;
		hasPending = false;
		pendingName.clear();
	}
	for (int i = 0; i < MOST; i++)
		now[i] = (uint8_t) i;
	blow = 0;
	hand = false; // rounds is the head of the lead, a backstroke; the first change is made at handstroke
	rested = false;
	stood = true;
	leadPos = 0;
	leads = 0;
	changes = 0;
	lastRows = 0;
	leadFlag = true;
	roundFlag = false;
	armedCall = activeCall = 0;
	armedSwap = -1;
	callingAt = 0;
	histHead = histCount = 0;
	beginTouch();
	remember();
}

void Ringer::setMethod(const Method& made) {
	if (!made.valid() || made.stage != m)
		return;
	if (leadPos == 0 && activeCall == 0) {
		// at the head of a lead there is nothing to wait for
		method = made;
		hasPending = false;
		pendingName.clear();
		return;
	}
	pending = made;
	hasPending = true;
	pendingName = made.name;
}

void Ringer::setCalling(const std::string& calling) {
	std::string t;
	for (char ch : calling) {
		ch = (char) std::tolower((unsigned char) ch);
		if (ch == 'p' || ch == 'b' || ch == 's')
			t += ch;
		else if (ch == '-')
			t += 'b'; // as ringers write a bob
	}
	if (t != callingText) {
		callingText = t;
		callingAt = 0;
	}
}

void Ringer::call(int which) {
	if (which == 1 || which == 2)
		armedCall = which;
}

void Ringer::swap(int place) {
	if (stood && place >= 0 && place + 1 < n)
		armedSwap = place;
}

int Ringer::placeOf(int bell) const {
	for (int i = 0; i < n; i++)
		if (now[i] == bell)
			return i;
	return 0;
}

const uint8_t* Ringer::historyRow(int back) const {
	back = std::max(0, std::min(histCount - 1, back));
	return hist[((histHead - 1 - back) % HISTORY + HISTORY) % HISTORY];
}
bool Ringer::historyHand(int back) const {
	back = std::max(0, std::min(histCount - 1, back));
	return histHandFlag[((histHead - 1 - back) % HISTORY + HISTORY) % HISTORY];
}

void Ringer::remember() {
	for (int i = 0; i < MOST; i++)
		hist[histHead][i] = now[i];
	histHandFlag[histHead] = hand;
	histHead = (histHead + 1) % HISTORY;
	histCount = std::min(HISTORY, histCount + 1);
}

// Which row this is among all there can be, counted so that no two rows have the same number.
long Ringer::rank() const {
	long r = 0;
	for (int i = 0; i < n; i++) {
		int smaller = 0;
		for (int j = i + 1; j < n; j++)
			smaller += now[j] < now[i];
		r = r * (n - i) + smaller;
	}
	return r;
}

// The row it is in becomes where the ringing began: nothing has been rung, and it is true.
void Ringer::beginTouch() {
	std::fill(record.begin(), record.end(), 0);
	for (int i = 0; i < MOST; i++)
		home[i] = now[i];
	mark(rank());
	rungRows = 0;
	truth = true;
}

void Ringer::apply(Change c) {
	for (int i = 0; i + 1 < m; i++)
		if (c.swaps & (1 << i)) {
			std::swap(now[i], now[i + 1]);
			i++;
		}
}

void Ringer::startRow(bool go) {
	hand = !hand;
	leadFlag = roundFlag = false;
	stood = true;
	// A change can be made into a handstroke row when an even number have been made, and into a backstroke when
	// an odd number: so the method keeps its strokes however long the band has stood.
	if (go && hand == (changes % 2 == 0)) {
		if (leadPos == 0 && hasPending) {
			method = pending;
			hasPending = false;
			pendingName.clear();
		}
		if (method.valid() && method.stage == m) {
			stood = false;
			armedSwap = -1;
			if (activeCall && leadPos >= activeTo)
				activeCall = 0;
			// is this where a call has to be decided?
			if (!activeCall)
				for (const CallPoint& point : method.points) {
					const int longest = (int) std::max(point.bob.size(), point.single.size());
					if (leadPos != point.at - longest)
						continue;
					int which = armedCall;
					if (!callingText.empty()) {
						const char letter = callingText[callingAt % callingText.size()];
						callingAt = (callingAt + 1) % callingText.size();
						if (!which)
							which = letter == 'b' ? 1 : (letter == 's' ? 2 : 0);
					}
					armedCall = 0;
					const std::vector<Change>& put = which == 1 ? point.bob : point.single;
					if (which && !put.empty()) {
						activeCall = which;
						activeChanges = put;
						activeTo = point.at;
						activeFrom = point.at - (int) put.size();
					}
					break;
				}
			Change c = method.lead[(size_t) leadPos];
			if (activeCall && leadPos >= activeFrom && leadPos < activeTo)
				c = activeChanges[(size_t) (leadPos - activeFrom)];
			apply(c);
			leadPos++;
			changes++;
			if (activeCall && leadPos >= activeTo)
				activeCall = 0;
			if (leadPos >= (int) method.lead.size()) {
				leadPos = 0;
				leads++;
				leadFlag = true;
				if (method.points.empty())
					armedCall = 0; // a method with no calls cannot keep one waiting
			}
			// the record
			bool isHome = true;
			for (int i = 0; i < n; i++)
				isHome = isHome && now[i] == home[i];
			if (isHome) {
				lastRows = rungRows + 1;
				beginTouch();
				roundFlag = true;
			}
			else {
				const long r = rank();
				if (seen(r))
					truth = false;
				mark(r);
				rungRows++;
			}
		}
	}
	else if (!go && hand && armedSwap >= 0) {
		// a call change: the ringing begins again from the row it makes
		std::swap(now[armedSwap], now[armedSwap + 1]);
		armedSwap = -1;
		lastRows = 0;
		beginTouch();
	}
	remember();
}

Blow Ringer::next(bool go, bool gapOpen) {
	if (blow >= n) {
		// the row is rung: before a handstroke row, an open lead leaves one blow's rest
		if (gapOpen && !hand && !rested) {
			rested = true;
			Blow rest;
			rest.hand = hand;
			return rest;
		}
		rested = false;
		startRow(go);
		blow = 0;
	}
	Blow b;
	b.bell = now[blow];
	b.place = blow;
	b.rowStart = blow == 0;
	b.leadStart = b.rowStart && leadFlag;
	b.cameRound = b.rowStart && roundFlag;
	b.hand = hand;
	blow++;
	return b;
}

// ------------------------------------------------------------------ the band

Band::Band() {
	setRate(48000.f);
	reset(1);
}

void Band::setRate(float sampleRate) { rate = sampleRate >= 1000.f ? sampleRate : 48000.f; }

float Band::chance() {
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return (float) (rng >> 8) * (2.f / 16777216.f) - 1.f;
}

void Band::reset(uint32_t seed) {
	rng = seed ? seed : 0x9E3779B9u;
	for (int i = 0; i < MOST; i++)
		for (int s = 0; s < 2; s++)
			habit[i][s] = chance();
	ringer.reset(bells ? bells : 6, cover);
	phase = 1.f; // the first blow comes at once
	sincePulse = 0;
	pulsed = paced = false;
	isWaiting = false;
	gateLeft = gateLow = 0.f;
	tied = false;
	hand = false;
	for (int i = 0; i < MOST; i++)
		bellLeft[i] = 0.f;
	rowLeft = leadLeft = roundsLeft = 0.f;
	path = 0.f;
}

void Band::setMethod(const Method& made) {
	wanted = made;
	wantedNew = true;
}

float Band::noteOf(const Controls& c, int bell) const {
	const int n = ringer.bells();
	bell = std::max(0, std::min(n - 1, bell));
	const float add = c.voct == c.voct ? clampf(c.voct, -12.f, 12.f) : 0.f;
	if (c.ringChannels > 0) {
		// the cable's notes, the treble first; with fewer notes than bells they come round again an octave down
		const int channels = std::min(16, c.ringChannels);
		const float v = c.ring[bell % channels];
		return (v == v ? clampf(v, -12.f, 12.f) : 0.f) - (float) (bell / channels) + add;
	}
	return (c.tune == c.tune ? clampf(c.tune, -12.f, 12.f) : 0.f) + scaleVolts(c.scale, n - 1 - bell) + add;
}

void Band::strike(const Controls& c, const Blow& b, Output& out) {
	const float ms = 0.001f * rate;
	voct = noteOf(c, b.bell);
	const float length = clampf(c.gate, 0.f, 1.f);
	if (gateLeft > 0.f || tied) {
		// the gate is still up from the bell before: unless they are tied, it falls for a moment so this one is heard
		if (length < 0.995f)
			gateLow = ms;
	}
	tied = length >= 0.995f;
	// (until two pulses of a clock have come, how long a blow is is not known: a short gate)
	gateLeft = c.clocked && !paced ? 5.f * ms : std::max(ms, length * period);
	bellLeft[b.bell] = ms;
	if (b.rowStart) {
		rowLeft = ms;
		hand = b.hand;
		if (b.leadStart)
			leadLeft = ms;
		if (b.cameRound) {
			roundsLeft = ms;
			out.cameRound = true;
		}
	}
	out.struck = b.bell;
}

void Band::process(const Controls& c, const Input& in, Output& out) {
	out.cameRound = false;
	out.struck = -1;
	const int wantBells = std::max(LEAST, std::min(MOST, c.bells));
	if (wantBells != bells || c.cover != cover || in.reset) {
		bells = wantBells;
		cover = c.cover;
		ringer.reset(bells, cover);
		isWaiting = false;
		if (!c.clocked)
			phase = 1.f;
	}
	if (wantedNew && wanted.stage == ringer.stage()) {
		ringer.setMethod(wanted);
		wantedNew = false;
	}
	if (in.bob)
		ringer.call(1);
	if (in.single)
		ringer.call(2);
	if (in.swap && !c.go)
		ringer.swap(std::max(0, std::min(bells - 2, in.place)));

	// the clock: a pulse is a blow
	bool pulse = false;
	if (c.clocked) {
		pulse = in.clock;
		if (pulse) {
			if (pulsed && sincePulse > 1 && sincePulse < (long) (10.f * rate)) {
				period = (float) sincePulse;
				paced = true;
			}
			pulsed = true;
			sincePulse = 0;
		}
		phase = 0.f;
	}
	else {
		const float pace = clampf(c.pace == c.pace ? c.pace : 240.f, PACE_LEAST, PACE_MOST);
		period = rate * 60.f / pace;
		phase += 1.f / period;
		if (phase >= 1.f) {
			phase -= std::floor(phase);
			pulse = true;
		}
		pulsed = paced = false;
	}
	sincePulse++;

	if (pulse) {
		if (isWaiting) { // the blow before has not been struck yet: it is struck now, so none is lost
			strike(c, waiting, out);
			isWaiting = false;
		}
		const Blow b = ringer.next(c.go, c.gapOpen);
		if (b.bell >= 0) {
			// How late this blow is. With STRIKE up every blow is held back so that it can also be early: a ringer's
			// own habit at that stroke, and a little chance.
			// (Until two pulses of a clock have come, how long a blow is is not known, and each is struck on its pulse.)
			const float uneven = c.clocked && !paced ? 0.f : clampf(c.strike, 0.f, 1.f);
			const float middle = 0.25f * uneven * period;
			const float late = middle * (1.f + clampf(0.6f * habit[b.bell][b.hand ? 0 : 1] + 0.4f * chance(), -1.f, 1.f));
			if (uneven <= 0.f || late < 1.f)
				strike(c, b, out);
			else {
				waiting = b;
				isWaiting = true;
				waitLeft = late;
			}
		}
		else {
			// the rest of an open lead: nothing sounds through it
			gateLeft = 0.f;
			tied = false;
		}
	}
	else if (isWaiting) {
		waitLeft -= 1.f;
		if (waitLeft <= 0.f) {
			strike(c, waiting, out);
			isWaiting = false;
		}
	}

	// the place of the watched bell, in the row being rung
	{
		const int n = ringer.bells();
		const int watch = std::max(0, std::min(n - 1, c.watch));
		path = 10.f * (float) ringer.placeOf(watch) / (float) (n - 1);
	}

	out.voct = voct;
	out.path = path;
	out.gate = (gateLeft > 0.f || tied) && gateLow <= 0.f;
	out.row = rowLeft > 0.f;
	out.lead = leadLeft > 0.f;
	out.rounds = roundsLeft > 0.f;
	out.hand = hand;
	out.isTrue = ringer.isTrue();
	for (int i = 0; i < MOST; i++) {
		out.bell[i] = bellLeft[i] > 0.f;
		bellLeft[i] = std::max(0.f, bellLeft[i] - 1.f);
	}
	if (gateLow > 0.f)
		gateLow -= 1.f;
	else if (gateLeft > 0.f && !tied)
		gateLeft -= 1.f;
	rowLeft = std::max(0.f, rowLeft - 1.f);
	leadLeft = std::max(0.f, leadLeft - 1.f);
	roundsLeft = std::max(0.f, roundsLeft - 1.f);
}

} // namespace belhring
