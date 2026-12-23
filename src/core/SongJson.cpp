#include "SongJson.hpp"
#include <cmath>
#include <cstring>

namespace mv {

namespace {

const char* const KIND_NAMES[] = {"cv", "gate"};
const char* const TYPE_NAMES[] = {"gate", "trigger", "burst", "set", "ramp", "wave", "random"};
const char* const ANCHOR_NAMES[] = {"start", "end"};
const char* const PASS_NAMES[] = {"always", "first", "last", "everyNth", "notFirst"};
const char* const SHAPE_NAMES[] = {"sine", "triangle", "saw", "square", "random"};
const char* const QUANTISE_NAMES[] = {"off", "semitones", "major", "minor", "majorPentatonic", "minorPentatonic", "fifths", "octaves"};
const char* const END_NAMES[] = {"stop", "loopSong", "loopLast"};

template <size_t N>
int findName(const char* const (&names)[N], const json_t* j, int fallback) {
	const char* s = json_string_value(j);
	if (!s)
		return fallback;
	for (size_t i = 0; i < N; i++) {
		if (std::strcmp(names[i], s) == 0)
			return (int) i;
	}
	return fallback;
}

int getInt(const json_t* obj, const char* key, int fallback) {
	const json_t* j = json_object_get(obj, key);
	return json_is_number(j) ? (int) json_number_value(j) : fallback;
}
float getFloat(const json_t* obj, const char* key, float fallback) {
	const json_t* j = json_object_get(obj, key);
	return json_is_number(j) ? (float) json_number_value(j) : fallback;
}
bool getBool(const json_t* obj, const char* key, bool fallback) {
	const json_t* j = json_object_get(obj, key);
	return json_is_boolean(j) ? json_is_true(j) : fallback;
}
std::string getString(const json_t* obj, const char* key, const std::string& fallback) {
	const char* s = json_string_value(json_object_get(obj, key));
	return s ? std::string(s) : fallback;
}
int clampInt(int x, int lo, int hi) {
	return x < lo ? lo : (x > hi ? hi : x);
}

json_t* eventToJson(const Event& e) {
	json_t* j = json_object();
	json_object_set_new(j, "lane", json_integer(e.lane));
	json_object_set_new(j, "type", json_string(TYPE_NAMES[(int) e.type]));
	json_object_set_new(j, "start", json_integer(e.start));
	json_object_set_new(j, "length", json_integer(e.length));
	json_object_set_new(j, "anchor", json_string(ANCHOR_NAMES[(int) e.anchor]));
	// null means "previous"
	json_object_set_new(j, "from", std::isnan(e.from) ? json_null() : json_real(e.from));
	json_object_set_new(j, "to", json_real(e.to));
	json_object_set_new(j, "curve", json_real(e.curve));
	json_object_set_new(j, "sCurve", json_boolean(e.sCurve));
	json_object_set_new(j, "shape", json_string(SHAPE_NAMES[(int) e.shape]));
	json_object_set_new(j, "cycles", json_real(e.cycles));
	json_object_set_new(j, "phase", json_real(e.phase));
	if (e.type == EventType::Random) {
		json_object_set_new(j, "every", json_integer(e.randomEvery));
		json_object_set_new(j, "smooth", json_boolean(e.randomSmooth));
		json_object_set_new(j, "quantise", json_string(QUANTISE_NAMES[(int) e.quantise]));
		json_object_set_new(j, "repeat", json_boolean(e.randomRepeat));
	}
	json_object_set_new(j, "count", json_integer(e.burstCount));
	json_object_set_new(j, "repeatBars", json_integer(e.repeatBars));
	json_object_set_new(j, "pass", json_string(PASS_NAMES[(int) e.pass]));
	json_object_set_new(j, "passN", json_integer(e.passN));
	return j;
}

Event eventFromJson(const json_t* j) {
	Event e;
	e.lane = clampInt(getInt(j, "lane", 0), 0, NUM_LANES - 1);
	e.type = (EventType) findName(TYPE_NAMES, json_object_get(j, "type"), (int) e.type);
	e.start = getInt(j, "start", e.start);
	if (e.start < 0)
		e.start = 0;
	e.length = getInt(j, "length", e.length);
	if (e.length < 0)
		e.length = WHOLE_LENGTH;
	e.anchor = (Anchor) findName(ANCHOR_NAMES, json_object_get(j, "anchor"), (int) e.anchor);
	const json_t* from = json_object_get(j, "from");
	e.from = json_is_null(from) ? previousValue() : (json_is_number(from) ? (float) json_number_value(from) : e.from);
	e.to = getFloat(j, "to", e.to);
	e.curve = getFloat(j, "curve", e.curve);
	e.sCurve = getBool(j, "sCurve", e.sCurve);
	e.shape = (WaveShape) findName(SHAPE_NAMES, json_object_get(j, "shape"), (int) e.shape);
	e.cycles = getFloat(j, "cycles", e.cycles);
	e.phase = getFloat(j, "phase", e.phase);
	e.randomEvery = clampInt(getInt(j, "every", e.randomEvery), 1, MAX_RANDOM_EVERY);
	e.randomSmooth = getBool(j, "smooth", e.randomSmooth);
	e.quantise = (Quantise) findName(QUANTISE_NAMES, json_object_get(j, "quantise"), (int) e.quantise);
	e.randomRepeat = getBool(j, "repeat", e.randomRepeat);
	e.burstCount = clampInt(getInt(j, "count", e.burstCount), 1, 64);
	e.repeatBars = clampInt(getInt(j, "repeatBars", e.repeatBars), 0, 4096);
	e.pass = (PassCond) findName(PASS_NAMES, json_object_get(j, "pass"), (int) e.pass);
	e.passN = clampInt(getInt(j, "passN", e.passN), 1, 64);
	return e;
}

json_t* eventsToJson(const std::vector<Event>& events) {
	json_t* arr = json_array();
	for (size_t i = 0; i < events.size(); i++)
		json_array_append_new(arr, eventToJson(events[i]));
	return arr;
}

void eventsFromJson(const json_t* arr, std::vector<Event>& events) {
	events.clear();
	size_t i;
	json_t* j;
	json_array_foreach(arr, i, j) {
		if (json_is_object(j))
			events.push_back(eventFromJson(j));
	}
}

} // namespace

json_t* songToJson(const Song& song) {
	json_t* root = json_object();
	json_object_set_new(root, "version", json_integer(SONG_JSON_VERSION));
	json_object_set_new(root, "beatsPerBar", json_integer(song.beatsPerBar));
	json_object_set_new(root, "beatUnit", json_integer(song.beatUnit));
	json_object_set_new(root, "ppqn", json_integer(song.ppqn));
	json_object_set_new(root, "endMode", json_string(END_NAMES[(int) song.endMode]));

	json_t* lanes = json_array();
	for (int i = 0; i < NUM_LANES; i++) {
		const Lane& l = song.lanes[i];
		json_t* j = json_object();
		json_object_set_new(j, "kind", json_string(KIND_NAMES[(int) l.kind]));
		json_object_set_new(j, "name", json_string(l.name.c_str()));
		json_object_set_new(j, "min", json_real(l.min));
		json_object_set_new(j, "max", json_real(l.max));
		json_object_set_new(j, "rest", json_real(l.rest));
		json_object_set_new(j, "slew", json_real(l.slew));
		json_object_set_new(j, "gateLevel", json_real(l.gateLevel));
		json_object_set_new(j, "invert", json_boolean(l.invert));
		json_object_set_new(j, "mute", json_boolean(l.mute));
		json_array_append_new(lanes, j);
	}
	json_object_set_new(root, "lanes", lanes);

	json_t* parts = json_array();
	for (size_t i = 0; i < song.parts.size(); i++) {
		const Part& p = song.parts[i];
		json_t* j = json_object();
		json_object_set_new(j, "name", json_string(p.name.c_str()));
		json_object_set_new(j, "colour", json_integer(p.colour));
		json_object_set_new(j, "bars", json_integer(p.bars));
		if (p.division == 2 || p.division == 4) // halves or quarters of a bar; left out for whole bars, as before
			json_object_set_new(j, "division", json_integer(p.division));
		json_object_set_new(j, "events", eventsToJson(p.events));
		json_array_append_new(parts, j);
	}
	json_object_set_new(root, "parts", parts);

	json_t* sections = json_array();
	for (size_t i = 0; i < song.sections.size(); i++) {
		json_t* j = json_object();
		json_object_set_new(j, "part", json_integer(song.sections[i].part));
		json_object_set_new(j, "repeats", json_integer(song.sections[i].repeats));
		json_array_append_new(sections, j);
	}
	json_object_set_new(root, "sections", sections);

	json_object_set_new(root, "songEvents", eventsToJson(song.songEvents));
	return root;
}

bool songFromJson(const json_t* root, Song& song) {
	if (!json_is_object(root))
		return false;
	song = Song();
	// Only version 1 exists so far; migrate here when the format changes.

	song.beatsPerBar = clampInt(getInt(root, "beatsPerBar", song.beatsPerBar), 1, 16);
	song.beatUnit = getInt(root, "beatUnit", song.beatUnit) == 8 ? 8 : 4;
	int ppqn = getInt(root, "ppqn", song.ppqn);
	song.ppqn = (ppqn >= 1 && TICKS_PER_QUARTER % ppqn == 0) ? ppqn : 4;
	song.endMode = (EndMode) findName(END_NAMES, json_object_get(root, "endMode"), (int) song.endMode);

	size_t i;
	json_t* j;
	json_array_foreach(json_object_get(root, "lanes"), i, j) {
		if (i >= (size_t) NUM_LANES || !json_is_object(j))
			continue;
		Lane& l = song.lanes[i];
		l.kind = (LaneKind) findName(KIND_NAMES, json_object_get(j, "kind"), (int) l.kind);
		l.name = getString(j, "name", l.name);
		l.min = getFloat(j, "min", l.min);
		l.max = getFloat(j, "max", l.max);
		l.rest = getFloat(j, "rest", l.rest);
		l.slew = getFloat(j, "slew", l.slew);
		l.gateLevel = getFloat(j, "gateLevel", l.gateLevel);
		l.invert = getBool(j, "invert", l.invert);
		l.mute = getBool(j, "mute", l.mute);
	}

	json_array_foreach(json_object_get(root, "parts"), i, j) {
		if (song.parts.size() >= (size_t) MAX_PARTS || !json_is_object(j))
			continue;
		Part p;
		p.name = getString(j, "name", p.name);
		p.colour = getInt(j, "colour", p.colour);
		p.division = getInt(j, "division", 1);
		if (p.division != 2 && p.division != 4)
			p.division = 1;
		p.bars = clampInt(getInt(j, "bars", p.bars), 1, 64 * p.division);
		eventsFromJson(json_object_get(j, "events"), p.events);
		song.parts.push_back(p);
	}

	json_array_foreach(json_object_get(root, "sections"), i, j) {
		if (song.sections.size() >= (size_t) MAX_SECTIONS || !json_is_object(j))
			continue;
		Section s;
		s.part = getInt(j, "part", 0);
		s.repeats = clampInt(getInt(j, "repeats", 1), 1, 32);
		if (s.part >= 0 && s.part < (int) song.parts.size())
			song.sections.push_back(s);
	}

	eventsFromJson(json_object_get(root, "songEvents"), song.songEvents);
	return true;
}

json_t* playStateToJson(const PlayState& s) {
	json_t* j = json_object();
	json_object_set_new(j, "pos", json_real(s.pos));
	json_object_set_new(j, "running", json_boolean(s.running));
	json_object_set_new(j, "started", json_boolean(s.started));
	return j;
}

void playStateFromJson(const json_t* root, PlayState& s) {
	if (!json_is_object(root))
		return;
	const json_t* pos = json_object_get(root, "pos");
	if (json_is_number(pos))
		s.pos = json_number_value(pos);
	s.running = getBool(root, "running", s.running);
	s.started = getBool(root, "started", s.started);
}

} // namespace mv
