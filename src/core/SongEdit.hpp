// Movements — editing helpers shared by the UI. No Rack dependencies.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "Song.hpp"

namespace mv {

// Where an event sits inside its scope, in ticks from the scope start.
// end == start for point events (trigger, set).
struct EventSpan {
	int64_t start = 0;
	int64_t end = 0;
};

inline bool isPointEvent(EventType t) {
	return t == EventType::Trigger || t == EventType::Set;
}

inline int64_t songTicks(const Song& s) {
	int64_t total = 0;
	for (size_t i = 0; i < s.sections.size(); i++) {
		const Section& sec = s.sections[i];
		if (sec.part < 0 || sec.part >= (int) s.parts.size())
			continue;
		total += s.partTicks(s.parts[sec.part]) * std::max(1, sec.repeats);
	}
	return total;
}

inline int64_t sectionStartTick(const Song& s, int index) {
	int64_t total = 0;
	for (int i = 0; i < index && i < (int) s.sections.size(); i++) {
		const Section& sec = s.sections[i];
		if (sec.part < 0 || sec.part >= (int) s.parts.size())
			continue;
		total += s.partTicks(s.parts[sec.part]) * std::max(1, sec.repeats);
	}
	return total;
}

// A part's length is kept in quarters of a bar, from one quarter to 64 bars.
const int MAX_PART_QUARTERS = 64 * 4;

inline int partQuarters(const Part& p) {
	int division = p.division == 2 || p.division == 4 ? p.division : 1;
	return std::max(1, p.bars) * 4 / division;
}

inline void setPartQuarters(Part& p, int quarters) {
	quarters = std::max(1, std::min(MAX_PART_QUARTERS, quarters));
	if (quarters % 4 == 0) {
		p.bars = quarters / 4;
		p.division = 1;
	}
	else if (quarters % 2 == 0) {
		p.bars = quarters / 2;
		p.division = 2;
	}
	else {
		p.bars = quarters;
		p.division = 4;
	}
}

// "1/4 bar", "1/2 bar", "1 bar", "1 1/2 bars", "8 bars".
inline std::string formatBars(int64_t quarters) {
	static const char* const parts[4] = {"", "1/4", "1/2", "3/4"};
	int64_t whole = quarters / 4;
	int rest = (int) (quarters % 4);
	if (whole == 0)
		return std::string(rest ? parts[rest] : "0") + " bar";
	if (rest == 0)
		return std::to_string(whole) + (whole == 1 ? " bar" : " bars");
	return std::to_string(whole) + " " + parts[rest] + " bars";
}

// The same as a number to type over: "0.25", "0.5", "1.5", "8".
inline std::string barsAsNumber(int quarters) {
	static const char* const parts[4] = {"", ".25", ".5", ".75"};
	return std::to_string(quarters / 4) + parts[quarters % 4];
}

// Reads a length in bars as typed: "8", "0.5", ".25", "1/2", "1 1/2". The
// answer is in quarters of a bar, to the nearest. False if it can't be read.
inline bool parseBars(const std::string& text, int& quarters) {
	int whole = 0, over = 0, under = 0;
	char extra = 0;
	double bars = -1.0;
	if (std::sscanf(text.c_str(), " %d %d / %d %c", &whole, &over, &under, &extra) == 3 && under > 0 && whole >= 0 && over >= 0)
		bars = whole + (double) over / under;
	else if (std::sscanf(text.c_str(), " %d / %d %c", &over, &under, &extra) == 2 && under > 0 && over >= 0)
		bars = (double) over / under;
	else {
		char* end = nullptr;
		double v = std::strtod(text.c_str(), &end);
		while (end && (*end == ' ' || *end == '\t'))
			end++;
		if (end && end != text.c_str() && *end == 0)
			bars = v;
	}
	if (!(bars > 0.0) || bars > 1e6)
		return false;
	quarters = std::max(1, std::min(MAX_PART_QUARTERS, (int) std::floor(bars * 4.0 + 0.5)));
	return true;
}

// First occurrence of the event in a scope of scopeLen ticks.
// Returns false if it falls outside the scope (and so is not played).
inline bool eventSpan(const Event& e, int64_t scopeLen, EventSpan& out) {
	int64_t start = e.anchor == Anchor::End ? scopeLen - e.start : e.start;
	if (start < 0 || start >= scopeLen)
		return false;
	out.start = start;
	if (isPointEvent(e.type))
		out.end = start;
	else if (e.length < 0)
		out.end = scopeLen;
	else
		out.end = start + e.length;
	return true;
}

inline int64_t snapTick(double tick, int grid) {
	if (grid <= 1)
		return (int64_t) std::floor(tick + 0.5);
	return (int64_t) std::floor(tick / grid + 0.5) * grid;
}

// Place the event so that it starts `start` ticks into the scope, keeping its anchor.
inline void setEventStart(Event& e, int64_t start, int64_t scopeLen) {
	if (start < 0)
		start = 0;
	if (start > scopeLen - 1)
		start = scopeLen - 1;
	e.start = (int) (e.anchor == Anchor::End ? scopeLen - start : start);
}

// Set both ends. A whole-length event becomes a fixed-length one.
inline void setEventSpan(Event& e, int64_t start, int64_t end, int64_t scopeLen) {
	setEventStart(e, start, scopeLen);
	if (!isPointEvent(e.type))
		e.length = (int) std::max<int64_t>(1, end - start);
}

inline Event defaultEvent(LaneKind kind, int lane, int64_t start, int barTicks) {
	Event e;
	e.lane = lane;
	e.start = (int) start;
	e.length = barTicks;
	if (kind == LaneKind::Gate) {
		e.type = EventType::Gate;
	}
	else {
		e.type = EventType::Ramp;
		e.from = previousValue();
		e.to = 1.f;
	}
	return e;
}

// Change an event's type, keeping what carries over and filling in sensible values.
inline void setEventType(Event& e, EventType type, int barTicks) {
	bool wasPoint = isPointEvent(e.type);
	e.type = type;
	if (wasPoint && !isPointEvent(type) && e.length >= 0 && e.length < 1)
		e.length = barTicks;
	if (type == EventType::Wave && std::isnan(e.from))
		e.from = 0.f;
}

// ---------------------------------------------------------------- cells
// The module's editing model: every part holds exactly one event per lane,
// covering the whole part. It is one of four things:
//   Hold    (EventType::Set)     the lane sits at `to` for the whole section
//   Ramp    (EventType::Ramp)    slides from `from` to `to` over the section
//   Trigger (EventType::Trigger) a pulse as the section starts; `from` between pulses
//   Random  (EventType::Random)  a new value between `from` and `to` on the clock
enum class CellType { Hold, Ramp, Trigger, Random };

inline float clampNorm(float v) {
	if (!(v > 0.f))
		return 0.f; // also turns -0 and NaN into a plain 0
	return v > 1.f ? 1.f : v;
}

// Where 0 V sits in a lane's range, normalised (clamped into the range).
inline float zeroNorm(const Lane& l) {
	float range = l.max - l.min;
	return range != 0.f ? clampNorm((0.f - l.min) / range) : 0.f;
}

inline CellType cellType(const Event& e) {
	if (e.type == EventType::Ramp)
		return CellType::Ramp;
	if (e.type == EventType::Trigger)
		return CellType::Trigger;
	if (e.type == EventType::Random)
		return CellType::Random;
	return CellType::Hold;
}

// ---- ramp shapes, by the names synthesists use
enum class CurveKind { Linear, Exponential, Logarithmic, SCurve };
static const int NUM_CURVE_KINDS = 4;

inline CurveKind curveKind(const Event& e) {
	if (e.sCurve)
		return CurveKind::SCurve;
	if (e.curve > 0.f)
		return CurveKind::Exponential;
	if (e.curve < 0.f)
		return CurveKind::Logarithmic;
	return CurveKind::Linear;
}
inline const char* curveKindName(CurveKind k) {
	static const char* const names[] = {"Linear", "Exponential", "Logarithmic", "S-curve"};
	return names[(int) k];
}
// What each one does, for menus.
inline const char* curveKindNote(CurveKind k) {
	static const char* const notes[] = {"steady", "slow start, fast finish", "fast start, slow finish", "slow at both ends"};
	return notes[(int) k];
}
// Choose a shape by name. Exponential and Logarithmic keep how steep the ramp
// already was, or start at the middle setting.
inline void setCurveKind(Event& e, CurveKind k) {
	float amount = std::fabs(e.curve);
	if (!(amount >= 0.05f))
		amount = 0.5f;
	e.sCurve = k == CurveKind::SCurve;
	e.curve = k == CurveKind::Exponential ? amount : (k == CurveKind::Logarithmic ? -amount : 0.f);
}
// "Linear", "Exponential 50%", "Logarithmic 80%", "S-curve"
inline std::string curveText(const Event& e) {
	CurveKind k = curveKind(e);
	std::string out = curveKindName(k);
	if (k == CurveKind::Exponential || k == CurveKind::Logarithmic)
		out += " " + std::to_string((int) std::lround(std::fabs(e.curve) * 100.f)) + "%";
	return out;
}

// ---- random cells
static const int RANDOM_EVERY_CHOICES[] = {1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64};
static const int NUM_RANDOM_EVERY_CHOICES = 12;

inline const char* quantiseName(Quantise q) {
	static const char* const names[] = {"Off", "Semitones", "Major scale", "Minor scale", "Major pentatonic", "Minor pentatonic",
	                                    "Octaves and fifths", "Octaves"};
	int i = (int) q;
	return names[i < 0 || i >= NUM_QUANTISE ? 0 : i];
}
// "every clock pulse", "every 4 clock pulses"
inline std::string randomEveryText(int every) {
	return every <= 1 ? "every clock pulse" : "every " + std::to_string(every) + " clock pulses";
}
// The same as a note length where it is one, given the song's clock rate:
// "1/16 note", "1/4 note", "1 bar". Empty if it is not a simple one.
inline std::string randomEveryNote(const Song& s, int every) {
	if (s.ppqn <= 0 || every < 1)
		return "";
	int ticks = every * TICKS_PER_QUARTER / s.ppqn;
	if (ticks * s.ppqn != every * TICKS_PER_QUARTER)
		return "";
	int bar = TICKS_PER_QUARTER * 4 * s.beatsPerBar / (s.beatUnit > 0 ? s.beatUnit : 4);
	if (bar > 0 && ticks % bar == 0)
		return ticks == bar ? "1 bar" : std::to_string(ticks / bar) + " bars";
	int whole = TICKS_PER_QUARTER * 4;
	for (int d = 1; d <= 32; d *= 2)
		if (ticks * d == whole)
			return "1/" + std::to_string(d) + " note";
	for (int d = 2; d <= 16; d *= 2)
		if (ticks * d * 2 == whole * 3)
			return "dotted 1/" + std::to_string(d) + " note";
	return "";
}

inline void setCellHold(Event& e, float value) {
	e.type = EventType::Set;
	e.from = e.to = clampNorm(value);
}

inline Event defaultCell(const Lane& l, int lane) {
	Event e;
	e.lane = lane;
	e.start = 0;
	e.length = WHOLE_LENGTH;
	e.curve = 0.f;
	setCellHold(e, zeroNorm(l));
	return e;
}

// Change what a cell does, carrying its value over where that makes sense.
inline void setCellType(Event& e, CellType type, const Lane& l) {
	CellType cur = cellType(e);
	if (cur == type)
		return;
	float value = (cur == CellType::Trigger || cur == CellType::Random) ? zeroNorm(l) : clampNorm(e.to);
	switch (type) {
		case CellType::Hold:
			setCellHold(e, value);
			break;
		case CellType::Ramp:
			e.type = EventType::Ramp;
			e.from = value;
			e.to = value < 0.5f ? 1.f : 0.f;
			e.curve = 0.f;
			e.sCurve = false;
			break;
		case CellType::Trigger:
			e.type = EventType::Trigger;
			e.from = zeroNorm(l);
			e.to = 1.f;
			break;
		case CellType::Random:
			// The whole of the lane's range, a new value on every clock pulse.
			e.type = EventType::Random;
			e.from = 0.f;
			e.to = 1.f;
			e.randomEvery = 1;
			e.randomSmooth = false;
			e.quantise = Quantise::Off;
			e.randomRepeat = false;
			break;
	}
}

// The one value a cell leaves its lane at as its section ends, and the one it
// begins on, normalised. NaN where there is no one value: a random cell.
// A trigger's is where the lane rests between pulses.
inline float cellEndValue(const Event& e) {
	switch (cellType(e)) {
		case CellType::Hold:
		case CellType::Ramp:
			return e.to == e.to ? clampNorm(e.to) : NAN;
		case CellType::Trigger:
			return e.from == e.from ? clampNorm(e.from) : NAN;
		default:
			return NAN;
	}
}
inline float cellStartValue(const Event& e) {
	switch (cellType(e)) {
		case CellType::Hold:
			return e.to == e.to ? clampNorm(e.to) : NAN;
		case CellType::Ramp:
		case CellType::Trigger:
			return e.from == e.from ? clampNorm(e.from) : NAN;
		default:
			return NAN;
	}
}

// Make a cell a ramp that joins what is either side of it. `before` is the
// value the section before ends on and `after` the one the section after
// begins on (see cellNeighbours); NaN for either means there is none.
//   It starts where the section before ends. With no section before, or one
//   that ends on no one value, it starts from the cell's own value, as
//   setCellType has it.
//   It ends where the section after begins, if that is a voltage (not 0 V)
//   and not the one it starts on. Otherwise it comes back to 0 V from
//   whatever it starts on, and from 0 V it goes up to the top of the range.
// A cell that is a ramp already is left as it is.
inline void setCellRampBetween(Event& e, const Lane& l, float before, float after) {
	CellType cur = cellType(e);
	if (cur == CellType::Ramp)
		return;
	const float eps = 1e-4f;
	const float zero = zeroNorm(l);
	const float own = (cur == CellType::Trigger || cur == CellType::Random) ? zero : clampNorm(e.to);
	const float from = before == before ? clampNorm(before) : own;
	float to;
	if (after == after && std::fabs(clampNorm(after) - zero) > eps && std::fabs(clampNorm(after) - from) > eps)
		to = clampNorm(after);
	else if (std::fabs(from - zero) > eps)
		to = zero;
	else
		to = zero < 1.f - eps ? 1.f : 0.f; // where 0 V is the top of the range, down to the bottom
	e.type = EventType::Ramp;
	e.from = from;
	e.to = to;
	e.curve = 0.f;
	e.sCurve = false;
}

inline const Event* findCell(const Part& p, int lane) {
	for (size_t i = 0; i < p.events.size(); i++) {
		if (p.events[i].lane == lane)
			return &p.events[i];
	}
	return NULL;
}

// The cell for a lane in a part (a copy; the default if the part has none).
inline Event cellValue(const Song& s, int part, int lane) {
	if (part >= 0 && part < (int) s.parts.size()) {
		const Event* e = findCell(s.parts[part], lane);
		if (e)
			return *e;
	}
	return defaultCell(s.lanes[lane < 0 || lane >= NUM_LANES ? 0 : lane], lane);
}

// What a lane is at either side of a section: the value the section before
// ends on and the one the section after begins on. NaN where there is no
// such section (the first has none before it, the last none after), or its
// cell has no one value.
inline void cellNeighbours(const Song& s, int section, int lane, float& before, float& after) {
	before = after = NAN;
	const int count = (int) s.sections.size();
	if (section < 0 || section >= count || lane < 0 || lane >= NUM_LANES)
		return;
	if (section > 0) {
		const int part = s.sections[section - 1].part;
		if (part >= 0 && part < (int) s.parts.size())
			before = cellEndValue(cellValue(s, part, lane));
	}
	if (section + 1 < count) {
		const int part = s.sections[section + 1].part;
		if (part >= 0 && part < (int) s.parts.size())
			after = cellStartValue(cellValue(s, part, lane));
	}
}

// The cell for a lane in a part, created if missing. `part` must be valid.
inline Event& cellRef(Song& s, int part, int lane) {
	Part& p = s.parts[part];
	for (size_t i = 0; i < p.events.size(); i++) {
		if (p.events[i].lane == lane)
			return p.events[i];
	}
	p.events.push_back(defaultCell(s.lanes[lane], lane));
	return p.events.back();
}

// Give a part its full set of cells (keeps any it already has).
inline void fillCells(Song& s, int part) {
	for (int lane = 0; lane < NUM_LANES; lane++)
		cellRef(s, part, lane);
}

// Change a lane's voltage range, keeping every cell at the same voltage where it still fits.
inline void setLaneRange(Song& s, int lane, float min, float max) {
	Lane& l = s.lanes[lane];
	float oldMin = l.min, oldRange = l.max - l.min;
	float range = max - min;
	l.min = min;
	l.max = max;
	l.rest = zeroNorm(l);
	for (size_t p = 0; p < s.parts.size(); p++) {
		for (size_t i = 0; i < s.parts[p].events.size(); i++) {
			Event& e = s.parts[p].events[i];
			if (e.lane != lane)
				continue;
			float* values[2] = {&e.from, &e.to};
			for (int k = 0; k < 2; k++) {
				if (std::isnan(*values[k]))
					continue;
				float volts = oldMin + *values[k] * oldRange;
				*values[k] = range != 0.f ? clampNorm((volts - min) / range) : 0.f;
			}
			if (e.type == EventType::Trigger)
				e.to = 1.f;
		}
	}
}

// Bring any song into the cell model: one whole-section event per lane per part,
// every lane a CV lane, nothing song-wide. Songs saved by earlier versions keep
// the first thing each lane did in each part; the rest is dropped.
inline void normaliseSong(Song& s) {
	LaneKind oldKind[NUM_LANES];
	bool inverted[NUM_LANES];
	for (int i = 0; i < NUM_LANES; i++) {
		Lane& l = s.lanes[i];
		oldKind[i] = l.kind;
		inverted[i] = l.kind == LaneKind::Gate && l.invert;
		if (l.kind == LaneKind::Gate) {
			l.kind = LaneKind::CV;
			l.min = 0.f;
			l.max = l.gateLevel > 0.f ? l.gateLevel : 10.f;
		}
		l.invert = false;
		l.rest = zeroNorm(l);
	}
	for (size_t p = 0; p < s.parts.size(); p++) {
		Part& part = s.parts[p];
		std::vector<Event> cells;
		for (int lane = 0; lane < NUM_LANES; lane++) {
			const Lane& l = s.lanes[lane];
			const Event* pick = NULL;
			for (size_t i = 0; i < part.events.size(); i++) {
				const Event& e = part.events[i];
				if (e.lane != lane)
					continue;
				bool trig = e.type == EventType::Trigger || e.type == EventType::Burst;
				if (kindOf(e.type) != oldKind[lane] && !(trig && oldKind[lane] == LaneKind::CV))
					continue;
				if (!pick || (e.anchor == Anchor::Start && (pick->anchor != Anchor::Start || e.start < pick->start)))
					pick = &e;
			}
			Event c = defaultCell(l, lane);
			if (pick) {
				switch (pick->type) {
					case EventType::Gate:
						setCellHold(c, inverted[lane] ? 0.f : 1.f);
						break;
					case EventType::Trigger:
					case EventType::Burst:
						setCellType(c, CellType::Trigger, l);
						break;
					case EventType::Set:
						setCellHold(c, pick->to);
						break;
					case EventType::Random: {
						c.type = EventType::Random;
						float a = std::isnan(pick->from) ? 0.f : clampNorm(pick->from), b = clampNorm(pick->to);
						c.from = std::min(a, b);
						c.to = std::max(a, b);
						c.randomEvery = std::max(1, std::min(MAX_RANDOM_EVERY, pick->randomEvery));
						c.randomSmooth = pick->randomSmooth;
						c.quantise = (int) pick->quantise < 0 || (int) pick->quantise >= NUM_QUANTISE ? Quantise::Off : pick->quantise;
						c.randomRepeat = pick->randomRepeat;
					} break;
					case EventType::Ramp:
					case EventType::Wave:
						c.type = EventType::Ramp;
						c.from = std::isnan(pick->from) ? zeroNorm(l) : clampNorm(pick->from);
						c.to = clampNorm(pick->to);
						c.curve = pick->type == EventType::Ramp ? std::max(-1.f, std::min(1.f, pick->curve)) : 0.f;
						c.sCurve = pick->type == EventType::Ramp && pick->sCurve;
						break;
				}
			}
			cells.push_back(c);
		}
		part.events.swap(cells);
	}
	s.songEvents.clear();
}

// A to Z, then AA, AB ... as the columns of a spreadsheet are lettered.
inline std::string partLetter(int index) {
	if (index < 0)
		index = 0;
	std::string out;
	do {
		out.insert(out.begin(), char('A' + index % 26));
		index = index / 26 - 1;
	} while (index >= 0);
	return out;
}

// "A" or "A INTRO": the letter, plus the name if the part has been given one.
inline std::string partLabel(const Song& s, int part, const char* gap = " ") {
	std::string out = partLetter(part);
	if (part >= 0 && part < (int) s.parts.size() && !s.parts[part].name.empty())
		out += gap + s.parts[part].name;
	return out;
}

inline int addPart(Song& s, int bars = 4, int division = 1) {
	if ((int) s.parts.size() >= MAX_PARTS)
		return -1;
	Part p;
	p.bars = bars;
	p.division = division;
	p.colour = (int) s.parts.size() % 8;
	s.parts.push_back(p); // no name: the letter is enough until the user gives one
	fillCells(s, (int) s.parts.size() - 1);
	return (int) s.parts.size() - 1;
}

inline int duplicatePart(Song& s, int index) {
	if (index < 0 || index >= (int) s.parts.size() || (int) s.parts.size() >= MAX_PARTS)
		return -1;
	Part p = s.parts[index];
	p.colour = (int) s.parts.size() % 8;
	s.parts.push_back(p);
	return (int) s.parts.size() - 1;
}

// Remove a part, the sections that play it, and fix up the remaining indices.
inline bool removePart(Song& s, int index) {
	if (index < 0 || index >= (int) s.parts.size())
		return false;
	s.parts.erase(s.parts.begin() + index);
	std::vector<Section> kept;
	for (size_t i = 0; i < s.sections.size(); i++) {
		Section sec = s.sections[i];
		if (sec.part == index)
			continue;
		if (sec.part > index)
			sec.part--;
		kept.push_back(sec);
	}
	s.sections.swap(kept);
	return true;
}

inline bool insertSection(Song& s, int at, int part, int repeats = 1) {
	if ((int) s.sections.size() >= MAX_SECTIONS || part < 0 || part >= (int) s.parts.size())
		return false;
	at = std::max(0, std::min(at, (int) s.sections.size()));
	Section sec;
	sec.part = part;
	sec.repeats = repeats;
	s.sections.insert(s.sections.begin() + at, sec);
	return true;
}

// Keep letters tidy after sections are added, removed or moved.
// While no part has been given a name, letters simply run A, B, C... from left
// to right: parts are reordered by where they first appear in the song, and
// parts no section plays are dropped. Once any part has a name, nothing is
// re-lettered (a new part just takes the next unused letter).
// Returns true if anything changed.
inline bool relabelParts(Song& s) {
	for (size_t i = 0; i < s.parts.size(); i++) {
		if (!s.parts[i].name.empty())
			return false;
	}
	if (s.sections.empty())
		return false;
	std::vector<int> newIndex(s.parts.size(), -1);
	std::vector<Part> ordered;
	for (size_t i = 0; i < s.sections.size(); i++) {
		int p = s.sections[i].part;
		if (p < 0 || p >= (int) s.parts.size())
			continue;
		if (newIndex[p] < 0) {
			newIndex[p] = (int) ordered.size();
			ordered.push_back(s.parts[p]);
		}
	}
	bool changed = ordered.size() != s.parts.size();
	for (size_t i = 0; i < newIndex.size() && !changed; i++)
		changed = newIndex[i] != (int) i;
	if (!changed)
		return false;
	for (size_t i = 0; i < s.sections.size(); i++) {
		int p = s.sections[i].part;
		if (p >= 0 && p < (int) newIndex.size())
			s.sections[i].part = newIndex[p];
	}
	s.parts.swap(ordered);
	return true;
}

// Copy what every lane does in part `from` into the part played by `section`.
// A one-time copy: the two stay independent, and the section keeps its own
// letter, name, length and colour. If the section shares its part with other
// sections, it is given its own part first so that they are not changed.
inline bool copySettingsToSection(Song& s, int from, int section) {
	if (section < 0 || section >= (int) s.sections.size() || from < 0 || from >= (int) s.parts.size())
		return false;
	int to = s.sections[section].part;
	if (to < 0 || to >= (int) s.parts.size() || to == from)
		return false;
	int uses = 0;
	for (size_t i = 0; i < s.sections.size(); i++)
		uses += s.sections[i].part == to ? 1 : 0;
	if (uses > 1) {
		int p = duplicatePart(s, to);
		if (p < 0)
			return false;
		s.sections[section].part = p;
		to = p;
	}
	s.parts[to].events = s.parts[from].events;
	fillCells(s, to);
	return true;
}

// Insert a section with a letter of its own (blank, all lanes at 0 V).
// Returns the new part's index before any re-lettering, or -1.
inline int insertNewSection(Song& s, int at, int bars, int division = 1) {
	if ((int) s.sections.size() >= MAX_SECTIONS)
		return -1;
	if ((int) s.parts.size() >= MAX_PARTS)
		relabelParts(s); // drops letters nothing plays, if that is allowed
	// A free colour, so the new section doesn't look like a neighbour.
	bool used[8] = {};
	for (size_t i = 0; i < s.parts.size(); i++)
		used[s.parts[i].colour & 7] = true;
	int p = addPart(s, bars, division);
	if (p < 0)
		return -1;
	for (int c = 0; c < 8; c++) {
		if (!used[c]) {
			s.parts[p].colour = c;
			break;
		}
	}
	insertSection(s, at, p);
	return p;
}

inline bool moveSection(Song& s, int from, int to) {
	int n = (int) s.sections.size();
	if (from < 0 || from >= n)
		return false;
	to = std::max(0, std::min(to, n - 1));
	if (from == to)
		return false;
	Section sec = s.sections[from];
	s.sections.erase(s.sections.begin() + from);
	s.sections.insert(s.sections.begin() + to, sec);
	return true;
}

// "5.3" style position (bar.beat, both from 1) for a tick.
// "1:04", or "1:02:03" from an hour up.
inline std::string formatDuration(double seconds) {
	if (!(seconds >= 0.0))
		seconds = 0.0;
	long total = (long) (seconds + 0.5);
	char buf[32];
	if (total >= 3600)
		std::snprintf(buf, sizeof(buf), "%ld:%02ld:%02ld", total / 3600, (total / 60) % 60, total % 60);
	else
		std::snprintf(buf, sizeof(buf), "%ld:%02ld", total / 60, total % 60);
	return buf;
}

inline std::string formatBarBeat(int64_t tick, const Song& s) {
	int bar = s.barTicks();
	int beat = bar / std::max(1, s.beatsPerBar);
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%d.%d", (int) (tick / bar) + 1, (int) ((tick % bar) / beat) + 1);
	return buf;
}

// Parse "5" or "5.3" into ticks. Returns -1 if it can't be read.
inline int64_t parseBarBeat(const std::string& text, const Song& s) {
	int b = 0, bt = 1;
	int n = std::sscanf(text.c_str(), "%d.%d", &b, &bt);
	if (n < 1 || b < 1)
		return -1;
	if (n < 2 || bt < 1)
		bt = 1;
	int bar = s.barTicks();
	int beat = bar / std::max(1, s.beatsPerBar);
	return (int64_t) (b - 1) * bar + (int64_t) (bt - 1) * beat;
}

} // namespace mv
