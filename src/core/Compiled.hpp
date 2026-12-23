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
	int64_t barsPerPass = 1; // bar lines in one play-through, counting the one it starts on
	int64_t firstBar = 0;    // how many bar lines the song has before this span
	int64_t end() const { return start + partTicks * repeats; }
};

// One bar of the song: which one, counted from 0, and where it starts and ends.
struct BarAt {
	int64_t index = 0;
	int64_t start = 0;
	int64_t end = 0;
};

struct CompiledSong {
	int barTicks = 384;
	int ticksPerPulse = 24;
	int64_t total = 0; // song length in ticks
	int64_t barCount = 0; // bar lines in the song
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
	// The bar containing pos. Bars are counted from the start of each
	// play-through of each section, so a section that is not a whole number of
	// bars ends in a short bar and the next section starts on a bar line.
	BarAt barAt(double pos) const;
	// Calls fn(index, tick) for the bar line at or before `lo` and each one after it up to `hi`.
	template <typename F>
	void eachBar(double lo, double hi, F fn) const {
		if (spans.empty() || total <= 0)
			return;
		BarAt b = barAt(lo < 0.0 ? 0.0 : lo);
		for (int64_t guard = 0; guard <= barCount; guard++) {
			fn(b.index, b.start);
			if (b.end >= total || (double) b.end > hi)
				break;
			b = barAt((double) b.end);
		}
	}
};

float evalInst(const Inst& inst, double pos, uint32_t salt = 0);
// A ramp's shape: t and the result both run 0 to 1. See Event::curve.
float shapeCurve(float t, float curve, bool sCurve);
// The nearest allowed voltage. With lo <= hi, the nearest one inside that
// range if there is one.
float quantiseVolts(float volts, Quantise q, float lo = 1.f, float hi = -1.f);

std::shared_ptr<const CompiledSong> compile(const Song& song);

} // namespace mv
