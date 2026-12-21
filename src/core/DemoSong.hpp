// Movements — the demo arrangement shown in the panel mockup.
// 32 bars of 4/4: Intro 8, Verse 8, Chorus 8, Break 4, Outro 4.
#pragma once
#include "Song.hpp"

namespace mv {

inline Song makeDemoSong() {
	Song song;
	const int BAR = song.barTicks();

	const char* names[PANEL_LANES] = {"VOL", "FILT", "DRUM", "BASS", "SWCH", "FILL", "SEND", "PAN"};
	const LaneKind kinds[PANEL_LANES] = {
		LaneKind::CV, LaneKind::CV, LaneKind::Gate, LaneKind::Gate,
		LaneKind::Gate, LaneKind::Gate, LaneKind::CV, LaneKind::CV};
	for (int i = 0; i < PANEL_LANES; i++) {
		song.lanes[i].name = names[i];
		song.lanes[i].kind = kinds[i];
	}
	song.lanes[7].min = -5.f;
	song.lanes[7].max = 5.f;
	song.lanes[7].rest = 0.5f;

	struct Make {
		static Event set(int lane, float value) {
			Event e;
			e.lane = lane;
			e.type = EventType::Set;
			e.to = value;
			return e;
		}
		static Event ramp(int lane, float from, float to, float curve, bool sCurve) {
			Event e;
			e.lane = lane;
			e.type = EventType::Ramp;
			e.length = WHOLE_LENGTH;
			e.from = from;
			e.to = to;
			e.curve = curve;
			e.sCurve = sCurve;
			return e;
		}
		static Event gate(int lane, int start, int length) {
			Event e;
			e.lane = lane;
			e.type = EventType::Gate;
			e.start = start;
			e.length = length;
			return e;
		}
		static Event trigger(int lane, int start) {
			Event e;
			e.lane = lane;
			e.type = EventType::Trigger;
			e.start = start;
			return e;
		}
	};

	Part intro;
	intro.name = "INTRO";
	intro.colour = 0;
	intro.bars = 8;
	intro.events.push_back(Make::ramp(0, 0.f, 0.8f, 0.5f, false)); // fade in
	intro.events.push_back(Make::set(1, 0.3f));
	intro.events.push_back(Make::gate(3, 4 * BAR, WHOLE_LENGTH));  // bass in at bar 5
	intro.events.push_back(Make::trigger(4, 0));
	intro.events.push_back(Make::set(7, 0.5f));

	Part verse;
	verse.name = "VERSE";
	verse.colour = 1;
	verse.bars = 8;
	verse.events.push_back(Make::set(1, 0.5f));
	verse.events.push_back(Make::gate(2, 0, WHOLE_LENGTH));
	verse.events.push_back(Make::gate(3, 0, WHOLE_LENGTH));
	verse.events.push_back(Make::trigger(4, 0));
	verse.events.push_back(Make::set(7, 0.2f));

	Part chorus;
	chorus.name = "CHORUS";
	chorus.colour = 2;
	chorus.bars = 8;
	chorus.events.push_back(Make::set(1, 0.8f));
	chorus.events.push_back(Make::gate(2, 0, WHOLE_LENGTH));
	chorus.events.push_back(Make::gate(3, 0, WHOLE_LENGTH));
	chorus.events.push_back(Make::trigger(4, 0));
	{
		Event wave;
		wave.lane = 6;
		wave.type = EventType::Wave;
		wave.length = WHOLE_LENGTH;
		wave.shape = WaveShape::Triangle;
		wave.cycles = 4.f;
		wave.from = 0.f;
		wave.to = 1.f;
		chorus.events.push_back(wave);
	}
	chorus.events.push_back(Make::set(7, 0.9f));

	Part brk;
	brk.name = "BREAK";
	brk.colour = 3;
	brk.bars = 4;
	brk.events.push_back(Make::set(0, 0.4f));
	brk.events.push_back(Make::ramp(1, 0.2f, 1.f, 0.f, true)); // riser
	brk.events.push_back(Make::gate(3, 0, WHOLE_LENGTH));
	brk.events.push_back(Make::trigger(4, 0));
	brk.events.push_back(Make::set(6, 0.f));
	brk.events.push_back(Make::set(7, 0.5f));

	Part outro;
	outro.name = "OUT";
	outro.colour = 4;
	outro.bars = 4;
	outro.events.push_back(Make::ramp(0, 0.8f, 0.f, 0.f, false)); // fade out
	outro.events.push_back(Make::set(1, 0.4f));
	outro.events.push_back(Make::gate(2, 0, 2 * BAR));
	outro.events.push_back(Make::trigger(4, 0));

	song.parts.push_back(intro);
	song.parts.push_back(verse);
	song.parts.push_back(chorus);
	song.parts.push_back(brk);
	song.parts.push_back(outro);
	for (int i = 0; i < 5; i++) {
		Section s;
		s.part = i;
		s.repeats = 1;
		song.sections.push_back(s);
	}

	// A fill trigger at bar 4 and every 4 bars after, whatever the part.
	Event fill = Make::trigger(5, 3 * BAR);
	fill.repeatBars = 4;
	song.songEvents.push_back(fill);

	return song;
}

} // namespace mv
