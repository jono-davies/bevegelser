// Movements — the songs a module starts with. No Rack dependencies.
#pragma once
#include "SongEdit.hpp"

namespace mv {

// A blank arrangement: lanes numbered from 1 at 0-10 V (8 per module), and five 8-bar sections
// A to E, every lane flat at 0 V.
inline Song makeDefaultSong() {
	Song s;
	for (int i = 0; i < NUM_LANES; i++) {
		s.lanes[i] = Lane();
		s.lanes[i].kind = LaneKind::CV;
		s.lanes[i].name = std::to_string(i + 1);
	}
	for (int i = 0; i < 5; i++) {
		int p = addPart(s, 8);
		insertSection(s, i, p);
	}
	return s;
}

// A worked example, also shown in the module browser.
inline Song makeExampleSong() {
	Song s = makeDefaultSong();
	static const char* const names[PANEL_LANES] = {"VOL", "FILT", "DRUM", "BASS", "SWCH", "FILL", "SEND", "PAN"};
	for (int i = 0; i < PANEL_LANES; i++)
		s.lanes[i].name = names[i];
	setLaneRange(s, 7, -5.f, 5.f);

	static const char* const partNames[5] = {"INTRO", "VERSE", "CHORUS", "BREAK", "OUT"};
	static const int bars[5] = {8, 8, 8, 4, 4};
	for (int p = 0; p < 5; p++) {
		s.parts[p].name = partNames[p];
		s.parts[p].bars = bars[p];
	}
	s.sections[1].repeats = 2;

	struct Local {
		static void hold(Song& s, int part, int lane, float v) { setCellHold(cellRef(s, part, lane), v); }
		static void trig(Song& s, int part, int lane) { setCellType(cellRef(s, part, lane), CellType::Trigger, s.lanes[lane]); }
		static void ramp(Song& s, int part, int lane, float from, float to, float curve, bool sCurve) {
			Event& e = cellRef(s, part, lane);
			e.type = EventType::Ramp;
			e.from = from;
			e.to = to;
			e.curve = curve;
			e.sCurve = sCurve;
		}
	};
	// Intro: volume fades in, bass only.
	Local::ramp(s, 0, 0, 0.f, 0.8f, 0.5f, false);
	Local::hold(s, 0, 1, 0.2f);
	Local::hold(s, 0, 3, 1.f);
	Local::trig(s, 0, 4);
	// Verse: drums in.
	Local::hold(s, 1, 0, 0.8f);
	Local::hold(s, 1, 1, 0.3f);
	Local::hold(s, 1, 2, 1.f);
	Local::hold(s, 1, 3, 1.f);
	Local::trig(s, 1, 4);
	Local::hold(s, 1, 6, 0.2f);
	Local::hold(s, 1, 7, 0.3f);
	// Chorus: filter open, more send.
	Local::hold(s, 2, 0, 0.8f);
	Local::hold(s, 2, 1, 0.7f);
	Local::hold(s, 2, 2, 1.f);
	Local::hold(s, 2, 3, 1.f);
	Local::trig(s, 2, 4);
	Local::trig(s, 2, 5);
	Local::hold(s, 2, 6, 0.55f);
	Local::hold(s, 2, 7, 0.75f);
	// Break: drums out, filter sweeps up.
	Local::hold(s, 3, 0, 0.45f);
	Local::ramp(s, 3, 1, 0.15f, 0.9f, 0.f, true);
	Local::hold(s, 3, 3, 1.f);
	Local::trig(s, 3, 4);
	Local::ramp(s, 3, 6, 0.55f, 0.f, 0.f, false);
	// Out: fade away.
	Local::ramp(s, 4, 0, 0.8f, 0.f, 0.f, false);
	Local::hold(s, 4, 1, 0.3f);
	Local::hold(s, 4, 2, 1.f);
	Local::trig(s, 4, 4);
	Local::trig(s, 4, 5);
	return s;
}

} // namespace mv
