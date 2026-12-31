// JSON round-trip tests. Needs jansson (from the Rack SDK).
#include <cstdlib>
#include <cstring>
#include <string>
#include "check.hpp"
#include "Compiled.hpp"
#include "DemoSong.hpp"
#include "DefaultSong.hpp"
#include "SongJson.hpp"

using namespace mv;

static std::string dump(json_t* j) {
	char* s = json_dumps(j, JSON_SORT_KEYS | JSON_INDENT(1));
	std::string out = s ? s : "";
	std::free(s);
	return out;
}

TEST(round_trip) {
	Song song = makeDemoSong();
	song.endMode = EndMode::LoopSong;
	song.beatsPerBar = 3;
	song.lanes[2].invert = true;
	song.lanes[0].slew = 0.25f;
	// One of everything unusual.
	Event e;
	e.lane = 1;
	e.type = EventType::Ramp;
	e.from = previousValue();
	e.anchor = Anchor::End;
	e.start = 96;
	e.length = WHOLE_LENGTH;
	e.pass = PassCond::EveryNth;
	e.passN = 3;
	song.parts[1].events.push_back(e);
	Event b;
	b.lane = 5;
	b.type = EventType::Burst;
	b.burstCount = 7;
	b.repeatBars = 2;
	song.songEvents.push_back(b);
	Event w;
	w.lane = 6;
	w.type = EventType::Wave;
	w.shape = WaveShape::Random;
	w.cycles = 3.5f;
	w.phase = 0.25f;
	song.parts[0].events.push_back(w);

	json_t* j1 = songToJson(song);
	Song loaded;
	CHECK(songFromJson(j1, loaded));
	json_t* j2 = songToJson(loaded);
	CHECK(dump(j1) == dump(j2));
	CHECK(dump(j1).size() > 1000);

	CHECK_EQ(loaded.parts.size(), 5);
	CHECK_EQ(loaded.sections.size(), 5);
	CHECK(loaded.lanes[0].name == "VOL");
	CHECK(loaded.lanes[2].kind == LaneKind::Gate);
	CHECK(loaded.endMode == EndMode::LoopSong);
	CHECK(std::isnan(loaded.parts[1].events.back().from));
	CHECK(loaded.parts[1].events.back().anchor == Anchor::End);
	CHECK(loaded.songEvents.back().burstCount == 7);

	// The loaded song plays identically.
	std::shared_ptr<const CompiledSong> a = compile(song), c = compile(loaded);
	CHECK_EQ(a->total, c->total);
	bool same = true;
	for (int lane = 0; lane < NUM_LANES; lane++) {
		for (int64_t t = 0; t < a->total; t += 37) {
			if (a->cvAt(lane, (double) t) != c->cvAt(lane, (double) t))
				same = false;
			if (a->gateAt(lane, (double) t) != c->gateAt(lane, (double) t))
				same = false;
		}
		if (a->lanes[lane].triggers != c->lanes[lane].triggers)
			same = false;
	}
	CHECK(same);

	json_decref(j1);
	json_decref(j2);
}

// Loading runs the cell converter. A song already in cell form must come back unchanged.
// Sections shorter than a bar are saved with how the bar is divided, and
// whole bars are saved as they always were.
TEST(sixty_four_sections_round_trip) {
	Song song = makeDefaultSong();
	while ((int) song.sections.size() < MAX_SECTIONS)
		CHECK(insertNewSection(song, (int) song.sections.size(), 2) >= 0);
	CHECK_EQ((int) song.parts.size(), 64);
	setCellHold(cellRef(song, 63, 3), 0.6f);
	setCellHold(cellRef(song, 17, 1), 0.2f);
	json_t* j = songToJson(song);
	Song back;
	CHECK(songFromJson(j, back));
	json_t* again = songToJson(back);
	CHECK(dump(j) == dump(again));
	json_decref(j);
	json_decref(again);
	CHECK_EQ((int) back.parts.size(), 64);
	CHECK_EQ((int) back.sections.size(), 64);
	CHECK_EQ(back.sections[63].part, 63);
	CHECK_NEAR(cellValue(back, 63, 3).to, 0.6f, 1e-6);
	CHECK_NEAR(cellValue(back, 17, 1).to, 0.2f, 1e-6);
}

TEST(short_sections_round_trip) {
	Song song = makeDemoSong();
	song.parts[0].bars = 1;
	song.parts[0].division = 4;
	song.parts[1].bars = 3;
	song.parts[1].division = 2;
	json_t* j = songToJson(song);
	json_t* parts = json_object_get(j, "parts");
	CHECK_EQ(json_integer_value(json_object_get(json_array_get(parts, 0), "division")), 4);
	CHECK_EQ(json_integer_value(json_object_get(json_array_get(parts, 0), "bars")), 1);
	CHECK(json_object_get(json_array_get(parts, 2), "division") == NULL);
	Song back;
	CHECK(songFromJson(j, back));
	json_decref(j);
	CHECK_EQ(back.parts[0].bars, 1);
	CHECK_EQ(back.parts[0].division, 4);
	CHECK_EQ(back.parts[1].bars, 3);
	CHECK_EQ(back.parts[1].division, 2);
	CHECK_EQ(back.parts[2].division, 1);
	CHECK_EQ(back.parts[2].bars, song.parts[2].bars);

	json_error_t err;
	json_t* odd = json_loads("{\"parts\": [{\"bars\": 200, \"division\": 4}, {\"bars\": 200, \"division\": 3}, {\"bars\": 2, \"division\": \"x\"}]}", 0, &err);
	CHECK(odd != NULL);
	Song s;
	CHECK(songFromJson(odd, s));
	json_decref(odd);
	CHECK_EQ(s.parts.size(), 3);
	CHECK_EQ(s.parts[0].division, 4);
	CHECK_EQ(s.parts[0].bars, 200);  // 50 bars, in quarters
	CHECK_EQ(s.parts[1].division, 1); // no such division: whole bars
	CHECK_EQ(s.parts[1].bars, 64);
	CHECK_EQ(s.parts[2].division, 1);
	CHECK_EQ(s.parts[2].bars, 2);
}

TEST(cell_song_round_trip) {
	Song song = makeExampleSong();
	setCellHold(cellRef(song, 3, 5), 1.f);
	json_t* j = songToJson(song);
	std::string before = dump(j);
	Song loaded;
	CHECK(songFromJson(j, loaded));
	json_decref(j);
	normaliseSong(loaded);
	json_t* j2 = songToJson(loaded);
	std::string after = dump(j2);
	json_decref(j2);
	CHECK(before == after);
	if (before != after) {
		size_t i = 0;
		while (i < before.size() && i < after.size() && before[i] == after[i])
			i++;
		size_t from = i > 200 ? i - 200 : 0;
		std::printf("--- before:\n%s\n--- after:\n%s\n", before.substr(from, 320).c_str(), after.substr(from, 320).c_str());
	}

	Song blank = makeDefaultSong();
	json_t* j3 = songToJson(blank);
	Song loaded2;
	CHECK(songFromJson(j3, loaded2));
	normaliseSong(loaded2);
	json_t* j4 = songToJson(loaded2);
	CHECK(dump(j3) == dump(j4));
	json_decref(j3);
	json_decref(j4);
}

TEST(random_cells_round_trip) {
	Song song = makeDefaultSong();
	Event& e = song.parts[1].events[3];
	e.type = EventType::Random;
	e.from = 0.2f;
	e.to = 0.7f;
	e.randomEvery = 12;
	e.randomSmooth = true;
	e.quantise = Quantise::MinorPentatonic;
	e.randomRepeat = true;
	json_t* j = songToJson(song);
	Song back;
	CHECK(songFromJson(j, back));
	const Event& b = back.parts[1].events[3];
	CHECK(b.type == EventType::Random);
	CHECK_NEAR(b.from, 0.2, 1e-6);
	CHECK_NEAR(b.to, 0.7, 1e-6);
	CHECK_EQ(b.randomEvery, 12);
	CHECK(b.randomSmooth && b.randomRepeat);
	CHECK(b.quantise == Quantise::MinorPentatonic);
	json_t* j2 = songToJson(back);
	CHECK(dump(j) == dump(j2));
	// A song saved before random cells existed has none of these fields.
	CHECK(back.parts[0].events[0].randomEvery == 1 && back.parts[0].events[0].quantise == Quantise::Off);
	// Nonsense in a file is brought into range, not trusted.
	json_t* ev = json_array_get(json_object_get(json_array_get(json_object_get(j, "parts"), 1), "events"), 3);
	json_object_set_new(ev, "every", json_integer(100000));
	json_object_set_new(ev, "quantise", json_string("tritones"));
	Song odd;
	CHECK(songFromJson(j, odd));
	CHECK_EQ(odd.parts[1].events[3].randomEvery, MAX_RANDOM_EVERY);
	CHECK(odd.parts[1].events[3].quantise == Quantise::Off);
	json_decref(j);
	json_decref(j2);
}

TEST(eight_lane_songs_still_load) {
	// A song saved before expanders existed: 8 lanes, 8 cells per part.
	Song song = makeExampleSong();
	json_t* j = songToJson(song);
	json_t* lanes = json_object_get(j, "lanes");
	while (json_array_size(lanes) > 8)
		json_array_remove(lanes, json_array_size(lanes) - 1);
	size_t pi;
	json_t* part;
	json_array_foreach(json_object_get(j, "parts"), pi, part) {
		json_t* events = json_object_get(part, "events");
		for (size_t k = json_array_size(events); k-- > 0;) {
			if (json_integer_value(json_object_get(json_array_get(events, k), "lane")) >= 8)
				json_array_remove(events, k);
		}
		CHECK_EQ((int) json_array_size(events), 8);
	}
	Song loaded;
	CHECK(songFromJson(j, loaded));
	json_decref(j);
	normaliseSong(loaded);
	CHECK(loaded.lanes[0].name == "VOL");
	CHECK(loaded.lanes[8].name == "9");
	CHECK(loaded.lanes[8].kind == LaneKind::CV);
	CHECK_EQ((int) loaded.parts[0].events.size(), NUM_LANES);
	std::shared_ptr<const CompiledSong> a = compile(song), c = compile(loaded);
	bool same = a->total == c->total;
	for (int lane = 0; lane < NUM_LANES && same; lane++) {
		for (int64_t t = 0; t < a->total; t += 53)
			same = same && a->cvAt(lane, (double) t) == c->cvAt(lane, (double) t);
	}
	CHECK(same);

	// Expander lanes survive save and load.
	setCellHold(cellRef(song, 2, 20), 0.5f);
	song.lanes[20].name = "FX";
	json_t* j2 = songToJson(song);
	Song again;
	CHECK(songFromJson(j2, again));
	json_decref(j2);
	normaliseSong(again);
	CHECK(again.lanes[20].name == "FX");
	CHECK_EQ(cellValue(again, 2, 20).to, 0.5f);
}

TEST(bad_input) {
	Song s;
	CHECK(!songFromJson(NULL, s));
	json_t* arr = json_array();
	CHECK(!songFromJson(arr, s));
	json_decref(arr);

	// Wrong types and out-of-range values fall back to safe defaults.
	json_error_t err;
	json_t* j = json_loads(
		"{\"beatsPerBar\": 99, \"beatUnit\": 5, \"ppqn\": 7, \"endMode\": \"nope\","
		" \"lanes\": [{\"kind\": 3, \"name\": 12}, \"x\"],"
		" \"parts\": [{\"bars\": 0, \"events\": [{\"lane\": 40, \"type\": \"zzz\", \"length\": -9}, 5]}],"
		" \"sections\": [{\"part\": 0, \"repeats\": 1000}, {\"part\": 9}],"
		" \"songEvents\": \"no\"}",
		0, &err);
	CHECK(j != NULL);
	CHECK(songFromJson(j, s));
	CHECK_EQ(s.beatsPerBar, 16);
	CHECK_EQ(s.beatUnit, 4);
	CHECK_EQ(s.ppqn, 4);
	CHECK(s.endMode == EndMode::Stop);
	CHECK(s.lanes[0].kind == LaneKind::CV);
	CHECK_EQ(s.parts.size(), 1);
	CHECK_EQ(s.parts[0].bars, 1);
	CHECK_EQ(s.parts[0].events.size(), 1);
	CHECK_EQ(s.parts[0].events[0].lane, NUM_LANES - 1);
	CHECK_EQ(s.parts[0].events[0].length, WHOLE_LENGTH);
	CHECK_EQ(s.sections.size(), 1); // the one pointing at a missing part is dropped
	CHECK_EQ(s.sections[0].repeats, 32);
	CHECK(s.songEvents.empty());
	CHECK(compile(s)->total > 0);
	json_decref(j);
}

TEST(play_state_json) {
	PlayState st;
	st.pos = 1234.5;
	st.running = true;
	st.started = true;
	json_t* j = playStateToJson(st);
	PlayState back;
	playStateFromJson(j, back);
	CHECK_EQ(back.pos, 1234.5);
	CHECK(back.running && back.started);
	json_decref(j);
}

int main() {
	RUN(round_trip);
	RUN(sixty_four_sections_round_trip);
	RUN(short_sections_round_trip);
	RUN(cell_song_round_trip);
	RUN(random_cells_round_trip);
	RUN(eight_lane_songs_still_load);
	RUN(bad_input);
	RUN(play_state_json);
	return report();
}
