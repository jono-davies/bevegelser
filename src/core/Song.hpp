// Movements — song data model. No Rack dependencies.
// This is the editable form of an arrangement. It is compiled (Compiled.hpp)
// into a flat timeline before the audio thread plays it.
#pragma once
#include <cmath>
#include <string>
#include <vector>

namespace mv {

// Lanes in a song. The main module plays the first 8; each expander adds 8 more.
static const int NUM_LANES = 32;
static const int PANEL_LANES = 8;   // lanes shown and output by one module
static const int MAX_EXPANDERS = (NUM_LANES / PANEL_LANES) - 1;
static const int TICKS_PER_QUARTER = 96;
static const int MAX_PARTS = 16;
static const int MAX_SECTIONS = 64;
static const int WHOLE_LENGTH = -1; // Event::length: stretch to the end of the scope

enum class LaneKind { CV, Gate };
enum class EventType { Gate, Trigger, Burst, Set, Ramp, Wave };
enum class Anchor { Start, End };
enum class PassCond { Always, First, Last, EveryNth, NotFirst };
enum class WaveShape { Sine, Triangle, Saw, Square, Random };
enum class EndMode { Stop, LoopSong, LoopLast };

inline bool isGateType(EventType t) {
	return t == EventType::Gate || t == EventType::Trigger || t == EventType::Burst;
}
inline LaneKind kindOf(EventType t) {
	return isGateType(t) ? LaneKind::Gate : LaneKind::CV;
}

struct Event {
	int lane = 0;
	EventType type = EventType::Gate;
	// Ticks from the start of the scope (Anchor::Start), or back from its end (Anchor::End).
	int start = 0;
	int length = TICKS_PER_QUARTER * 4; // ticks, or WHOLE_LENGTH
	Anchor anchor = Anchor::Start;

	// CV events. Values are normalised 0..1 and mapped through the lane range.
	// Ramp: from -> to. NaN `from` means "previous" (whatever the lane held just before).
	// Set: jumps to `to`. Wave: `from` is low, `to` is high.
	float from = 0.f;
	float to = 1.f;
	float curve = 0.f;   // -1 log .. 0 linear .. +1 exponential
	bool sCurve = false; // smoothstep instead of the curve family
	WaveShape shape = WaveShape::Triangle;
	float cycles = 1.f;
	float phase = 0.f;   // in cycles

	// Burst: number of evenly spaced triggers over `length`.
	int burstCount = 4;

	// Recur every N bars until the end of the scope (0 = once). Start-anchored events only.
	int repeatBars = 0;
	// Part-scoped events only: which passes of a repeated section the event plays on.
	PassCond pass = PassCond::Always;
	int passN = 2; // for EveryNth
};

inline float previousValue() { return NAN; }

struct Lane {
	LaneKind kind = LaneKind::CV;
	std::string name;
	float min = 0.f;   // volts
	float max = 10.f;  // volts
	float rest = 0.f;  // normalised; output before any event has occurred
	float slew = 0.f;  // seconds to traverse the full range (0 = off)
	float gateLevel = 10.f;
	bool invert = false;
	bool mute = false;
};

struct Part {
	std::string name;
	int colour = 0;
	int bars = 4;
	std::vector<Event> events;
};

struct Section {
	int part = 0;    // index into Song::parts
	int repeats = 1;
};

struct Song {
	int beatsPerBar = 4;
	int beatUnit = 4;  // 4 or 8
	int ppqn = 4;      // clock pulses per quarter note; must divide 96
	EndMode endMode = EndMode::Stop;
	Lane lanes[NUM_LANES];
	std::vector<Part> parts;
	std::vector<Section> sections;
	std::vector<Event> songEvents; // absolute positions, ignore part boundaries

	Song() {
		for (int i = 0; i < NUM_LANES; i++) {
			lanes[i].kind = (i < 4 || i >= PANEL_LANES) ? LaneKind::CV : LaneKind::Gate;
			lanes[i].name = std::to_string(i + 1);
		}
	}

	int barTicks() const {
		int unit = beatUnit == 8 ? 8 : 4;
		int beats = beatsPerBar < 1 ? 1 : beatsPerBar;
		return beats * TICKS_PER_QUARTER * 4 / unit;
	}
};

} // namespace mv
