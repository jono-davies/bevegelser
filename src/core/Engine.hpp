// Movements — playback engine. No Rack dependencies.
// Follows a clock (or an internal tempo), keeps the song position, and turns
// a CompiledSong into output voltages one sample at a time.
// process() does not allocate or lock; call everything here from the audio thread.
#pragma once
#include <memory>
#include "Compiled.hpp"

namespace mv {

enum class CueBoundary {
	SectionEnd, // end of the current play-through of the part
	NextBar,
	Immediately
};

struct EngineSettings {
	CueBoundary cueBoundary = CueBoundary::SectionEnd;
	bool holdWhenStopped = false;    // outputs keep their last values while stopped; as it comes, every jack is at 0 V
	float triggerSeconds = 1e-3f;
	bool retriggerGates = false;     // 1 ms gap when a gate starts while the lane is already high
	bool partTrigOnChangeOnly = false; // PART fires on section changes only, not on repeats
	bool indexVoltPerPart = false;   // INDEX: 1 V per part instead of 1/12 V
	bool phaseWholeSong = false;     // PHASE spans the song instead of the section
	float internalBpm = 120.f;       // used when no clock is patched
};

struct EngineOutput {
	float lane[NUM_LANES];
	bool laneTrig[NUM_LANES]; // a trigger fired on this lane this sample (for LEDs)
	float bar = 0.f, part = 0.f, end = 0.f; // 0 or 10 V
	float index = 0.f;
	float phase = 0.f;
};

// Saved with the patch so it reopens where it was left.
struct PlayState {
	double pos = 0.0;
	bool running = false;
	bool started = false;
};

class Engine {
public:
	EngineSettings settings;

	Engine();

	// Swap in a newly compiled song. Position is kept (clamped to the new length).
	void setSong(std::shared_ptr<const CompiledSong> s);
	const CompiledSong* getSong() const { return song.get(); }
	std::shared_ptr<const CompiledSong> getSongPtr() const { return song; }

	void setRunning(bool run);
	bool isRunning() const { return running; }
	void reset();
	void setLoop(bool on) { loop = on; }
	bool isLooping() const { return loop; }

	// Cue a section. Takes effect at the cue boundary, or at once when stopped.
	void cueSection(int index);
	void cueNext();
	void cuePrev();
	int cuedSection() const { return cue; }
	// Move the playhead to an absolute tick now.
	void locate(int64_t tick);

	void process(float dt, bool clockConnected, bool clockEdge, EngineOutput& out);

	double position() const { return pos; }
	bool hasStarted() const { return started; }
	bool hasEnded() const { return ended; }
	int section() const; // index of the current section, -1 if the song is empty
	int pass() const;    // 0-based pass within the current section
	// Seconds per clock pulse as last measured, or 0 if not yet known.
	float clockPeriod() const { return periodKnown ? period : 0.f; }
	// True when no clock pulse has arrived for a while (2.5 periods, or half a
	// second if the rate isn't known yet): the clock source has been stopped.
	bool clockStalled() const;
	// Only the first n lanes are played; the rest output 0 V. The module sets this
	// to 8 per connected panel so that unused lanes cost nothing.
	void setActiveLanes(int n) { activeLanes = n < 0 ? 0 : (n > NUM_LANES ? NUM_LANES : n); }
	// True while the clock is stopped and for a short while (START_WINDOW) after it
	// starts again. A clock module's start and reset pulses can arrive a little
	// after its first clock pulse; inside this window they still belong to that start.
	bool clockJustStarted() const;
	// Seconds per tick at the current tempo: measured from the clock (smoothed
	// over a few pulses), or the internal tempo when no clock is patched.
	// 0 while the clock's rate is not yet known.
	float secondsPerTick(bool clockConnected) const;

	// Which run of values Random events give. It changes every time the song
	// starts or jumps, so they play something new each time; the display reads
	// it to draw what will actually be played.
	uint32_t randomSalt() const { return salt; }
	// Give the engine something unpredictable to start from (the time, say).
	void setRandomSeed(uint32_t seed) { salt = seed | 1u; }

	PlayState getState() const;
	void setState(const PlayState& s);

private:
	std::shared_ptr<const CompiledSong> song;

	bool running = false;
	bool started = false; // false until the first clock after a reset or locate
	bool ended = false;   // reached the end in EndMode::Stop
	bool loop = false;
	int cue = -1;

	double pos = 0.0;        // ticks
	double sincePulse = 0.0; // ticks advanced since the last clock pulse
	int64_t nextTick = 0;    // smallest integer tick whose triggers have not fired yet
	int epoch = 0;           // bumped on every start or jump
	uint32_t salt = 0x9e3779b9U;
	void newEpoch();

	float sinceClock = 0.f;
	float period = 0.f;
	float periodAvg = 0.f; // smoothed period, for showing times
	bool havePulse = false;
	bool periodKnown = false;
	float resetIgnore = 0.f;
	float stallEndAge = 1e9f;  // seconds since the clock restarted after being stopped
	int pulsesSinceStall = 0;  // clock pulses since then
	int pendingPulses = 0;     // pulses already received that belong to a late start
	void armStart();
	bool pendingStart = false; // run or reset arrived just after a clock pulse: that pulse is the first one

	int activeLanes = NUM_LANES;
	float trigTimer[NUM_LANES];
	float retrigTimer[NUM_LANES];
	bool trigNow[NUM_LANES];
	bool gateWasHigh[NUM_LANES];
	float slewValue[NUM_LANES];
	bool slewInit[NUM_LANES];
	int cvHint[NUM_LANES];
	float barTimer = 0.f, partTimer = 0.f, endTimer = 0.f;
	int64_t lastBar = -1;
	int lastSpan = -1;
	int64_t lastPass = -1;
	int lastEpoch = -1;

	void start();
	void advance(double delta);
	void jump(int64_t target);
	void jumpNow(int64_t target);
	void fireUpTo(double limit);
};

} // namespace mv
