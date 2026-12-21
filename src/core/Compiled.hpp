// Movements — compiled song. No Rack dependencies.
// compile() flattens a Song into absolute-tick timelines, one per lane, with
// repeats, pass conditions and "previous" values already resolved. Every lane
// value is then a pure function of song position, so jumps and loops are exact.
#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include "Song.hpp"

namespace mv {

// One CV event occurrence at an absolute position.
struct Inst {
	int64_t start = 0;
	int64_t length = 0;
	EventType type = EventType::Set;
	float from = 0.f;
	float to = 0.f;
	float curve = 0.f;
	bool sCurve = false;
	WaveShape shape = WaveShape::Triangle;
	float cycles = 1.f;
	float phase = 0.f;
	uint32_t seed = 0;
	// Random only.
	int64_t stepTicks = 1;     // ticks between new values
	bool smooth = false;
	bool repeat = false;       // ignore the salt: the same values every time
	Quantise quantise = Quantise::Off;
	float laneMin = 0.f, laneMax = 10.f; // the lane's range in volts, for quantising
};

struct Interval {
	int64_t start = 0;
	int64_t end = 0; // exclusive
};

struct CompiledLane {
	LaneKind kind = LaneKind::CV;
	float min = 0.f, max = 10.f, rest = 0.f, slew = 0.f, gateLevel = 10.f;
	bool invert = false, mute = false;
	std::vector<Inst> cv;             // sorted by start; latest start wins
	std::vector<Interval> gates;      // sorted, merged, non-overlapping
	std::vector<int64_t> gateStarts;  // sorted; used for the retrigger option
	std::vector<int64_t> triggers;    // sorted, unique
};

// One section of the song chain on the absolute timeline.
struct Span {
	int64_t start = 0;
	int64_t partTicks = 0;
	int part = 0;
	int repeats = 1;
	int64_t end() const { return start + partTicks * repeats; }
};

struct CompiledSong {
	int barTicks = 384;
	int ticksPerPulse = 24;
	int64_t total = 0; // song length in ticks
	EndMode endMode = EndMode::Stop;
	bool truncated = false; // instance cap was hit; some events were dropped
	std::vector<Span> spans;
	CompiledLane lanes[NUM_LANES];

	// Normalised 0..1 value of a CV lane at a position. `hint` caches the last
	// index found, to skip the search while playing forwards. `salt` chooses
	// which run of random values Random events give (see Engine::randomSalt).
	float cvAt(int lane, double pos, int* hint = nullptr, uint32_t salt = 0) const;
	bool gateAt(int lane, double pos) const;
	// Index of the span containing pos (clamped). -1 if the song is empty.
	int spanAt(double pos) const;
};

float evalInst(const Inst& inst, double pos, uint32_t salt = 0);
// A ramp's shape: t and the result both run 0 to 1. See Event::curve.
float shapeCurve(float t, float curve, bool sCurve);
// The nearest allowed voltage. With lo <= hi, the nearest one inside that
// range if there is one.
float quantiseVolts(float volts, Quantise q, float lo = 1.f, float hi = -1.f);

std::shared_ptr<const CompiledSong> compile(const Song& song);

} // namespace mv
