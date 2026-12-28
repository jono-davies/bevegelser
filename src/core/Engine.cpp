#include "Engine.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace mv {

namespace {
const double BOUNDARY_EPS = 1e-6;   // ticks
const double PULSE_HOLDBACK = 1e-3; // ticks kept in hand until the next pulse arrives
const float RETRIGGER_GAP = 1e-3f;  // seconds
const float START_WINDOW = 0.15f;  // seconds after the clock restarts in which a start or reset pulse belongs to that restart
const float MAX_CLOCK_GAP = 4.f;    // seconds; longer gaps are not treated as a tempo
}

Engine::Engine() {
	for (int i = 0; i < NUM_LANES; i++) {
		trigTimer[i] = 0.f;
		retrigTimer[i] = 0.f;
		trigNow[i] = false;
		gateWasHigh[i] = false;
		slewValue[i] = 0.f;
		slewInit[i] = false;
		cvHint[i] = -1;
	}
}

void Engine::setSong(std::shared_ptr<const CompiledSong> s) {
	song = s;
	for (int i = 0; i < NUM_LANES; i++)
		cvHint[i] = -1;
	if (!song)
		return;
	double total = (double) song->total;
	if (pos > total)
		pos = total;
	// Don't re-fire triggers the playhead has already passed.
	nextTick = started ? (int64_t) std::floor(pos) + 1 : (int64_t) std::floor(pos);
	if (cue >= (int) song->spans.size())
		cue = -1;
	if (ended && pos < total)
		ended = false;
}

void Engine::setRunning(bool run) {
	if (run && ended) {
		// Pressing run after the song has finished starts it again.
		pos = 0.0;
		nextTick = 0;
		sincePulse = 0.0;
		started = false;
		ended = false;
	}
	// A clock pulse that arrived a moment before run was switched on (the clock
	// source's own start, sent on separate cables) counts as the first pulse.
	if (run && !running && !started)
		armStart();
	running = run;
}

// Called when run or reset arrives. If the clock has just delivered the pulse(s)
// that this start belongs to, play them now from tick 0 instead of losing them.
void Engine::armStart() {
	if (!havePulse)
		return;
	if (!clockStalled() && stallEndAge < START_WINDOW && pulsesSinceStall >= 1) {
		// The clock restarted a moment ago: its first pulse was tick 0.
		pendingStart = true;
		pendingPulses = pulsesSinceStall - 1;
	}
	else if (sinceClock < 1e-3f) {
		// Steady clock: a pulse within 1 ms before counts as the first one.
		pendingStart = true;
		pendingPulses = 0;
	}
}

bool Engine::clockJustStarted() const {
	return clockStalled() || stallEndAge < START_WINDOW;
}

bool Engine::clockStalled() const {
	float limit = periodKnown ? std::max(2.5f * period, 0.1f) : 0.5f;
	return sinceClock > limit;
}

void Engine::reset() {
	pos = 0.0;
	sincePulse = 0.0;
	nextTick = 0;
	started = false;
	ended = false;
	cue = -1;
	// Reset and the clock's first pulse usually arrive together, in either order.
	// A pulse within 1 ms either side of the reset is the pulse for tick 0:
	// after the reset it starts the song there (see process()); just before, likewise.
	resetIgnore = 1e-3f;
	pendingStart = false;
	if (running)
		armStart();
}

int Engine::section() const {
	return song ? song->spanAt(pos) : -1;
}

int Engine::pass() const {
	int si = section();
	if (si < 0)
		return 0;
	const Span& sp = song->spans[si];
	int64_t p = (int64_t) std::floor((pos - (double) sp.start) / (double) sp.partTicks);
	if (p < 0)
		p = 0;
	if (p > sp.repeats - 1)
		p = sp.repeats - 1;
	return (int) p;
}

PlayState Engine::getState() const {
	PlayState s;
	s.pos = pos;
	s.running = running;
	s.started = started;
	return s;
}

void Engine::setState(const PlayState& s) {
	pos = s.pos < 0.0 ? 0.0 : s.pos;
	if (song && pos > (double) song->total)
		pos = (double) song->total;
	running = s.running;
	started = s.started;
	ended = false;
	cue = -1;
	// Resume on the pulse grid.
	double tpp = song ? (double) song->ticksPerPulse : 24.0;
	sincePulse = std::fmod(pos, tpp);
	nextTick = started ? (int64_t) std::floor(pos) + 1 : (int64_t) std::floor(pos);
}

void Engine::cueSection(int index) {
	if (!song || song->spans.empty())
		return;
	int n = (int) song->spans.size();
	index = index < 0 ? 0 : (index > n - 1 ? n - 1 : index);
	if (!running || !started || settings.cueBoundary == CueBoundary::Immediately)
		jumpNow(song->spans[index].start);
	else
		cue = index;
}

void Engine::cueNext() {
	if (!song || song->spans.empty())
		return;
	cueSection((cue >= 0 ? cue : section()) + 1);
}

void Engine::cuePrev() {
	if (!song || song->spans.empty())
		return;
	cueSection((cue >= 0 ? cue : section()) - 1);
}

void Engine::locate(int64_t tick) {
	if (!song)
		return;
	if (tick < 0)
		tick = 0;
	if (tick > song->total)
		tick = song->total;
	jumpNow(tick);
}

// A start or a jump: Random events move on to a new run of values.
void Engine::newEpoch() {
	epoch++;
	salt ^= salt << 13;
	salt ^= salt >> 17;
	salt ^= salt << 5;
}

// A jump made by the transport at a boundary: the playhead is exactly on the grid.
void Engine::jump(int64_t target) {
	pos = (double) target;
	nextTick = target;
	newEpoch();
}

// A jump requested from outside (cue, locate).
void Engine::jumpNow(int64_t target) {
	cue = -1;
	ended = false;
	if (running && started) {
		// Keep our place between clock pulses so we stay on the grid.
		pos = (double) target + sincePulse;
		nextTick = target;
		newEpoch();
	}
	else {
		// Stopped or waiting: play from here on the next clock.
		pos = (double) target;
		nextTick = target;
		sincePulse = 0.0;
		started = false;
	}
}

void Engine::start() {
	started = true;
	sincePulse = 0.0;
	nextTick = (int64_t) std::floor(pos);
	newEpoch();
	advance(0.0);
}

// Fire every trigger on integer ticks from nextTick up to and including floor(limit).
void Engine::fireUpTo(double limit) {
	int64_t last = (int64_t) std::floor(limit);
	if (last < nextTick)
		return;
	for (int i = 0; i < activeLanes; i++) {
		const CompiledLane& l = song->lanes[i];
		if (!l.triggers.empty()) {
			std::vector<int64_t>::const_iterator it =
				std::lower_bound(l.triggers.begin(), l.triggers.end(), nextTick);
			if (it != l.triggers.end() && *it <= last) {
				trigTimer[i] = settings.triggerSeconds;
				trigNow[i] = true;
			}
		}
		if (l.kind == LaneKind::Gate && settings.retriggerGates && gateWasHigh[i] && !l.gateStarts.empty()) {
			std::vector<int64_t>::const_iterator it =
				std::lower_bound(l.gateStarts.begin(), l.gateStarts.end(), nextTick);
			if (it != l.gateStarts.end() && *it <= last)
				retrigTimer[i] = RETRIGGER_GAP;
		}
	}
	nextTick = last + 1;
}

// Move the playhead forward by delta ticks, handling loop, cue and song-end boundaries.
void Engine::advance(double delta) {
	const CompiledSong& s = *song;
	if (s.total <= 0 || ended)
		return;
	const double INF = std::numeric_limits<double>::infinity();

	for (int guard = 0; guard < 1024; guard++) {
		const Span& sp = s.spans[s.spanAt(pos)];
		double bEnd = (double) s.total;
		double bLoop = loop ? (double) sp.end() : INF;
		double bCue = INF;
		if (cue >= 0) {
			if (settings.cueBoundary == CueBoundary::NextBar)
				bCue = (double) s.barAt(pos).end;
			else
				bCue = (double) sp.start
					+ (std::floor((pos - (double) sp.start) / (double) sp.partTicks) + 1.0) * (double) sp.partTicks;
		}
		double b = std::min(bEnd, std::min(bLoop, bCue));

		if (pos + delta < b - BOUNDARY_EPS) {
			pos += delta;
			break;
		}

		// Reached boundary b. Triggers on b itself belong to whatever comes next.
		delta = std::max(0.0, delta - (b - pos));
		fireUpTo(b - 0.5);
		pos = b;

		if (bCue == b) {
			int c = cue;
			cue = -1;
			jump(s.spans[c].start);
		}
		else if (bLoop == b) {
			jump(sp.start);
		}
		else {
			endTimer = settings.triggerSeconds;
			if (s.endMode == EndMode::LoopSong) {
				jump(0);
			}
			else if (s.endMode == EndMode::LoopLast) {
				jump(s.spans.back().start);
			}
			else {
				running = false;
				ended = true;
				return;
			}
		}
	}
	fireUpTo(pos);
}

float Engine::secondsPerTick(bool clockConnected) const {
	if (!clockConnected)
		return settings.internalBpm > 0.f ? 60.f / (settings.internalBpm * (float) TICKS_PER_QUARTER) : 0.f;
	if (!periodKnown || !song || song->ticksPerPulse <= 0)
		return 0.f;
	return periodAvg / (float) song->ticksPerPulse;
}

void Engine::process(float dt, bool clockConnected, bool clockEdge, EngineOutput& out) {
	for (int i = 0; i < NUM_LANES; i++) {
		out.lane[i] = 0.f;
		out.laneTrig[i] = false;
		trigNow[i] = false;
	}
	out.bar = out.part = out.end = out.index = out.phase = 0.f;
	if (!song)
		return;
	const CompiledSong& s = *song;
	double tpp = (double) s.ticksPerPulse;

	if (resetIgnore > 0.f) {
		resetIgnore -= dt;
		// Once started at tick 0, further pulses inside the window don't advance it.
		if (started)
			clockEdge = false;
	}
	if (pendingStart) {
		pendingStart = false;
		if (clockConnected && running && !started && !ended) {
			start();
			if (pendingPulses > 0)
				advance(pendingPulses * tpp);
			sincePulse = 0.0;
			clockEdge = false;
		}
		pendingPulses = 0;
	}
	if (clockEdge && clockConnected && (!havePulse || clockStalled())) {
		// First pulse after the clock was stopped.
		stallEndAge = 0.f;
		pulsesSinceStall = 0;
	}
	if (clockEdge)
		pulsesSinceStall++;
	if (stallEndAge < 1e6f)
		stallEndAge += dt;
	if (sinceClock < MAX_CLOCK_GAP * 2.f)
		sinceClock += dt;

	// --- Transport ---
	if (clockConnected) {
		if (clockEdge) {
			if (havePulse && sinceClock < MAX_CLOCK_GAP) {
				period = sinceClock;
				// Smooth out jitter and swing, but follow a real tempo change at once.
				if (!periodKnown || std::fabs(period - periodAvg) > 0.2f * periodAvg)
					periodAvg = period;
				else
					periodAvg += 0.25f * (period - periodAvg);
				periodKnown = true;
			}
			havePulse = true;
			sinceClock = 0.f;
			if (running) {
				if (!started) {
					start();
				}
				else {
					// Snap to the exact pulse tick.
					double target = std::floor(pos + (tpp - sincePulse) + 0.5);
					advance(target - pos);
					if (!ended && std::fabs(pos - std::floor(pos + 0.5)) < 1e-3)
						pos = std::floor(pos + 0.5);
					sincePulse = 0.0;
				}
			}
		}
		else if (running && started && periodKnown) {
			// Glide between pulses, but never run past the next expected one.
			double d = (double) dt / (double) period * tpp;
			double room = tpp - PULSE_HOLDBACK - sincePulse;
			if (d > room)
				d = room;
			if (d > 0.0) {
				advance(d);
				sincePulse += d;
			}
		}
	}
	else if (running) {
		havePulse = false;
		if (!started)
			start();
		else
			advance((double) dt * (double) settings.internalBpm / 60.0 * TICKS_PER_QUARTER);
	}

	// --- Lane outputs ---
	// Not running: stopped, or run with a clock that is not ticking.
	bool silent = !settings.holdWhenStopped && (!running || (clockConnected && clockStalled()));
	for (int i = 0; i < activeLanes; i++) {
		const CompiledLane& l = s.lanes[i];
		if (l.kind == LaneKind::CV) {
			float norm = (l.mute || silent) ? l.rest : s.cvAt(i, pos, &cvHint[i], salt);
			float v = l.min + norm * (l.max - l.min);
			if (l.slew > 0.f && slewInit[i]) {
				float step = std::fabs(l.max - l.min) / l.slew * dt;
				float diff = v - slewValue[i];
				if (diff > step)
					v = slewValue[i] + step;
				else if (diff < -step)
					v = slewValue[i] - step;
			}
			slewValue[i] = v;
			slewInit[i] = true;
			// A trigger on a CV lane pulses to the top of its range.
			if (trigTimer[i] > 0.f) {
				trigTimer[i] -= dt;
				if (!l.mute && !silent)
					v = l.max;
			}
			out.lane[i] = v;
			out.laneTrig[i] = trigNow[i] && !l.mute;
		}
		else {
			// Gates stay low until the song has started (first clock after reset).
			bool gate = started && !silent && s.gateAt(i, pos);
			gateWasHigh[i] = gate;
			if (retrigTimer[i] > 0.f) {
				retrigTimer[i] -= dt;
				gate = false;
			}
			bool high = gate;
			if (trigTimer[i] > 0.f) {
				trigTimer[i] -= dt;
				high = true;
			}
			if (l.mute)
				out.lane[i] = 0.f;
			else
				out.lane[i] = (high != l.invert) ? l.gateLevel : 0.f;
			out.laneTrig[i] = trigNow[i] && !l.mute;
		}
	}

	// --- Utility outputs ---
	int si = s.spanAt(pos);
	if (si >= 0) {
		const Span& sp = s.spans[si];
		if (started && !ended) {
			int64_t bar = s.barAt(pos).index;
			int64_t pass = (int64_t) std::floor((pos - (double) sp.start) / (double) sp.partTicks);
			bool jumped = epoch != lastEpoch;
			if (bar != lastBar || jumped)
				barTimer = settings.triggerSeconds;
			bool partChanged = settings.partTrigOnChangeOnly
				? (si != lastSpan)
				: (si != lastSpan || pass != lastPass || jumped);
			if (partChanged)
				partTimer = settings.triggerSeconds;
			lastBar = bar;
			lastSpan = si;
			lastPass = pass;
			lastEpoch = epoch;
		}
		out.index = (float) sp.part * (settings.indexVoltPerPart ? 1.f : 1.f / 12.f);
		double span = settings.phaseWholeSong ? (double) s.total : (double) (sp.end() - sp.start);
		double base = settings.phaseWholeSong ? 0.0 : (double) sp.start;
		double ph = span > 0.0 ? (pos - base) / span : 0.0;
		out.phase = 10.f * (float) (ph < 0.0 ? 0.0 : (ph > 1.0 ? 1.0 : ph));
	}
	if (barTimer > 0.f) {
		barTimer -= dt;
		out.bar = 10.f;
	}
	if (partTimer > 0.f) {
		partTimer -= dt;
		out.part = 10.f;
	}
	if (endTimer > 0.f) {
		endTimer -= dt;
		out.end = 10.f;
	}
	if (silent) {
		// Every jack at 0 V, whatever a lane's range or rest is. A slewed lane starts from its value, not from here.
		// END alone is let through: the song stops as it fires.
		for (int i = 0; i < NUM_LANES; i++) {
			out.lane[i] = 0.f;
			out.laneTrig[i] = false;
			slewInit[i] = false;
		}
		out.bar = out.part = out.index = out.phase = 0.f;
	}
}

} // namespace mv
