// Unit tests for the Movements engine. No Rack or jansson needed.
#include "check.hpp"
#include "Compiled.hpp"
#include "DemoSong.hpp"
#include "DefaultSong.hpp"
#include "Engine.hpp"

using namespace mv;

static const int BAR = 384; // 4/4

// ---------- builders ----------

static Event evSet(int lane, int start, float v) {
	Event e;
	e.lane = lane;
	e.type = EventType::Set;
	e.start = start;
	e.to = v;
	return e;
}
static Event evRamp(int lane, int start, int length, float from, float to) {
	Event e;
	e.lane = lane;
	e.type = EventType::Ramp;
	e.start = start;
	e.length = length;
	e.from = from;
	e.to = to;
	return e;
}
static Event evWave(int lane, int length, WaveShape shape, float cycles) {
	Event e;
	e.lane = lane;
	e.type = EventType::Wave;
	e.length = length;
	e.shape = shape;
	e.cycles = cycles;
	e.from = 0.f;
	e.to = 1.f;
	return e;
}
static Event evGate(int lane, int start, int length) {
	Event e;
	e.lane = lane;
	e.type = EventType::Gate;
	e.start = start;
	e.length = length;
	return e;
}
static Event evTrig(int lane, int start) {
	Event e;
	e.lane = lane;
	e.type = EventType::Trigger;
	e.start = start;
	return e;
}
static int rawPart(Song& s, int bars) {
	Part p;
	p.bars = bars;
	s.parts.push_back(p);
	return (int) s.parts.size() - 1;
}
static void addSection(Song& s, int part, int repeats = 1) {
	Section sec;
	sec.part = part;
	sec.repeats = repeats;
	s.sections.push_back(sec);
}
// One part of `bars` bars, played once.
static Song single(int bars) {
	Song s;
	addSection(s, rawPart(s, bars));
	return s;
}

// Drives an engine with a 120 BPM clock at 48 kHz and counts output edges.
struct Rig {
	Engine e;
	EngineOutput out;
	float dt;
	int samplesPerPulse;
	bool first;
	bool connected;
	int rises[NUM_LANES];
	int trigs[NUM_LANES];
	bool wasHigh[NUM_LANES];
	int barRises, partRises, endRises;
	bool barHigh, partHigh, endHigh;

	explicit Rig(const Song& song, int ppqn = 4) {
		dt = 1.f / 48000.f;
		samplesPerPulse = 24000 / ppqn; // 120 BPM
		first = true;
		connected = true;
		for (int i = 0; i < NUM_LANES; i++) {
			rises[i] = trigs[i] = 0;
			wasHigh[i] = false;
		}
		barRises = partRises = endRises = 0;
		barHigh = partHigh = endHigh = false;
		e.setSong(compile(song));
	}
	void step(bool edge) {
		e.process(dt, connected, edge, out);
		for (int i = 0; i < NUM_LANES; i++) {
			bool high = out.lane[i] > 5.f;
			if (high && !wasHigh[i])
				rises[i]++;
			wasHigh[i] = high;
			if (out.laneTrig[i])
				trigs[i]++;
		}
		if (out.bar > 5.f && !barHigh) barRises++;
		if (out.part > 5.f && !partHigh) partRises++;
		if (out.end > 5.f && !endHigh) endRises++;
		barHigh = out.bar > 5.f;
		partHigh = out.part > 5.f;
		endHigh = out.end > 5.f;
	}
	void idle(int samples) {
		for (int i = 0; i < samples; i++)
			step(false);
	}
	// n clock pulses. Always returns on the sample of the last pulse, so the
	// position is exactly on the pulse grid.
	void run(int n) {
		for (int i = 0; i < n; i++) {
			if (!first)
				idle(samplesPerPulse - 1);
			first = false;
			step(true);
		}
	}
};

// ---------- compiler and evaluator ----------

TEST(layout) {
	std::shared_ptr<const CompiledSong> c = compile(makeDemoSong());
	CHECK_EQ(c->barTicks, BAR);
	CHECK_EQ(c->ticksPerPulse, 24);
	CHECK_EQ(c->total, 32 * BAR);
	CHECK_EQ(c->spans.size(), 5);
	CHECK_EQ(c->spans[3].start, 24 * BAR);
	CHECK_EQ(c->spanAt(0), 0);
	CHECK_EQ(c->spanAt(8 * BAR), 1);
	CHECK_EQ(c->spanAt(8 * BAR - 1), 0);
	CHECK_EQ(c->spanAt(1e9), 4);

	Song s = single(2);
	s.beatsPerBar = 6;
	s.beatUnit = 8;
	CHECK_EQ(compile(s)->barTicks, 288);
	CHECK_EQ(compile(Song())->total, 0);
	CHECK_EQ(compile(Song())->spanAt(0), -1);
}

TEST(cv_ramp_set_rest) {
	Song s = single(4);
	s.lanes[1].rest = 0.25f;
	s.parts[0].events.push_back(evRamp(0, 0, 2 * BAR, 0.f, 1.f));
	s.parts[0].events.push_back(evSet(2, BAR, 0.7f));
	std::shared_ptr<const CompiledSong> c = compile(s);
	CHECK_NEAR(c->cvAt(0, 0), 0.0, 1e-6);
	CHECK_NEAR(c->cvAt(0, BAR), 0.5, 1e-6);
	CHECK_NEAR(c->cvAt(0, 2 * BAR), 1.0, 1e-6);
	CHECK_NEAR(c->cvAt(0, 3 * BAR), 1.0, 1e-6); // holds after finishing
	CHECK_NEAR(c->cvAt(1, 100), 0.25, 1e-6);    // no events: rest value
	CHECK_NEAR(c->cvAt(2, BAR - 1), 0.0, 1e-6);
	CHECK_NEAR(c->cvAt(2, BAR), 0.7, 1e-6);
	// The search hint gives the same answers going forwards and backwards.
	int hint = -1;
	CHECK_NEAR(c->cvAt(2, BAR + 5, &hint), 0.7, 1e-6);
	CHECK_NEAR(c->cvAt(2, BAR + 6, &hint), 0.7, 1e-6);
	CHECK_NEAR(c->cvAt(2, 3, &hint), 0.0, 1e-6);
}

TEST(cv_previous) {
	Song s = single(4);
	s.parts[0].events.push_back(evSet(0, 0, 0.6f));
	s.parts[0].events.push_back(evRamp(0, 2 * BAR, BAR, previousValue(), 0.f));
	// "previous" taken from a ramp that is still in progress
	s.parts[0].events.push_back(evRamp(1, 0, 4 * BAR, 0.f, 1.f));
	s.parts[0].events.push_back(evRamp(1, 2 * BAR, BAR, previousValue(), 0.f));
	// "previous" with nothing before it: rest
	s.lanes[2].rest = 0.4f;
	s.parts[0].events.push_back(evRamp(2, 0, BAR, previousValue(), 1.f));
	std::shared_ptr<const CompiledSong> c = compile(s);
	CHECK_NEAR(c->cvAt(0, 2 * BAR), 0.6, 1e-6);
	CHECK_NEAR(c->cvAt(0, 2 * BAR + BAR / 2), 0.3, 1e-6);
	CHECK_NEAR(c->cvAt(0, 3 * BAR), 0.0, 1e-6);
	CHECK_NEAR(c->cvAt(1, 2 * BAR - 1), 0.5, 2e-3);
	CHECK_NEAR(c->cvAt(1, 2 * BAR), 0.5, 1e-6);
	CHECK_NEAR(c->cvAt(1, 3 * BAR), 0.0, 1e-6);
	CHECK_NEAR(c->cvAt(2, 0), 0.4, 1e-6);
	CHECK_NEAR(c->cvAt(2, BAR / 2), 0.7, 1e-6);
}

TEST(cv_curves) {
	CHECK_NEAR(shapeCurve(0.5f, 0.f, false), 0.5, 1e-6);
	CHECK(shapeCurve(0.5f, 1.f, false) < 0.01f);   // exponential: slow then fast
	CHECK(shapeCurve(0.5f, -1.f, false) > 0.9f);   // logarithmic: fast then slow
	// Exponential is a true exponential: equal steps in time multiply the
	// height above its starting offset by the same amount each time.
	{
		float k = 10.f * 0.5f, span = std::exp(k) - 1.f;
		for (float t = 0.1f; t < 0.95f; t += 0.1f) {
			CHECK_NEAR(shapeCurve(t, 0.5f, false), (std::exp(k * t) - 1.f) / span, 1e-5);
			// Logarithmic is the logarithm that undoes it, at any steepness.
			for (float c = 0.1f; c <= 1.f; c += 0.3f) {
				CHECK_NEAR(shapeCurve(shapeCurve(t, c, false), -c, false), t, 2e-4);
				CHECK_NEAR(shapeCurve(shapeCurve(t, -c, false), c, false), t, 2e-4);
			}
		}
	}
	// Every shape rises all the way without turning back, and a very gentle
	// one is all but a straight line.
	for (float c = -1.f; c <= 1.001f; c += 0.125f) {
		float last = 0.f;
		for (int i = 0; i <= 200; i++) {
			float v = shapeCurve((float) i / 200.f, c, false);
			CHECK(v >= last - 1e-6f && v >= 0.f && v <= 1.f);
			last = v;
		}
		CHECK_NEAR(last, 1.0, 1e-6);
	}
	CHECK_NEAR(shapeCurve(0.3f, 0.0001f, false), 0.3, 1e-3);
	CHECK_NEAR(shapeCurve(0.3f, -0.0001f, false), 0.3, 1e-3);
	CHECK_NEAR(shapeCurve(0.25f, 0.f, true), 0.15625, 1e-6);
	CHECK_NEAR(shapeCurve(0.f, 0.7f, false), 0.0, 1e-6);
	CHECK_NEAR(shapeCurve(1.f, 0.7f, false), 1.0, 1e-6);
	CHECK_NEAR(shapeCurve(1.f, -0.7f, false), 1.0, 1e-6);
}

TEST(cv_wave) {
	Song s = single(8);
	s.parts[0].events.push_back(evWave(0, 4 * BAR, WaveShape::Triangle, 2.f));
	s.parts[0].events.push_back(evWave(1, 4 * BAR, WaveShape::Saw, 2.f));
	s.parts[0].events.push_back(evWave(2, 4 * BAR, WaveShape::Square, 2.f));
	s.parts[0].events.push_back(evWave(3, 4 * BAR, WaveShape::Sine, 1.f));
	std::shared_ptr<const CompiledSong> c = compile(s);
	CHECK_NEAR(c->cvAt(0, 0), 0.0, 1e-6);
	CHECK_NEAR(c->cvAt(0, BAR / 2), 0.5, 1e-6);
	CHECK_NEAR(c->cvAt(0, BAR), 1.0, 1e-6);
	CHECK_NEAR(c->cvAt(0, 2 * BAR), 0.0, 1e-6);
	CHECK_NEAR(c->cvAt(0, 6 * BAR), 0.0, 1e-4); // held after the end
	CHECK_NEAR(c->cvAt(1, BAR), 0.5, 1e-6);
	CHECK_NEAR(c->cvAt(1, 6 * BAR), 1.0, 1e-4); // saw ends high
	CHECK_NEAR(c->cvAt(2, 10), 1.0, 1e-6);
	CHECK_NEAR(c->cvAt(2, BAR + 10), 0.0, 1e-6);
	CHECK_NEAR(c->cvAt(2, 6 * BAR), 0.0, 1e-6); // square ends low
	CHECK_NEAR(c->cvAt(3, 0), 0.0, 1e-6);
	CHECK_NEAR(c->cvAt(3, 2 * BAR), 1.0, 1e-6);

	// Random steps: one value per cycle, in range, the same every time.
	Song r = single(4);
	r.parts[0].events.push_back(evWave(0, 4 * BAR, WaveShape::Random, 4.f));
	std::shared_ptr<const CompiledSong> a = compile(r), b = compile(r);
	bool varies = false;
	for (int bar = 0; bar < 4; bar++) {
		float v = a->cvAt(0, bar * BAR + 5);
		CHECK(v >= 0.f && v <= 1.f);
		CHECK_EQ(v, a->cvAt(0, bar * BAR + 300));
		CHECK_EQ(v, b->cvAt(0, bar * BAR + 5));
		if (v != a->cvAt(0, 5))
			varies = true;
	}
	CHECK(varies);
}

static Event evRandom(int lane, float lo, float hi, int every) {
	Event e;
	e.lane = lane;
	e.type = EventType::Random;
	e.length = WHOLE_LENGTH;
	e.from = lo;
	e.to = hi;
	e.randomEvery = every;
	return e;
}

TEST(cv_random) {
	// ppqn 4: a clock pulse is 24 ticks.
	const int PULSE = 24;
	Song s = single(8);
	s.parts[0].events.push_back(evRandom(0, 0.f, 1.f, 1));
	s.parts[0].events.push_back(evRandom(1, 0.2f, 0.6f, 4));
	s.parts[0].events.push_back(evRandom(2, 0.9f, 0.1f, 1)); // the wrong way round
	Event smooth = evRandom(3, 0.f, 1.f, 4);
	smooth.randomSmooth = true;
	s.parts[0].events.push_back(smooth);
	Event same = evRandom(4, 0.f, 1.f, 1);
	same.randomRepeat = true;
	s.parts[0].events.push_back(same);
	std::shared_ptr<const CompiledSong> c = compile(s);
	const int pulses = 8 * 16;

	// Stepped: one value for the whole of each step, a new one at the next.
	int changes = 0, changes4 = 0;
	double sum = 0.0;
	float lowest = 1.f, highest = 0.f;
	for (int p = 0; p < pulses; p++) {
		float v = c->cvAt(0, p * PULSE, nullptr, 7);
		CHECK_EQ(v, c->cvAt(0, p * PULSE + 23.9, nullptr, 7));
		CHECK(v >= 0.f && v <= 1.f);
		if (p && v != c->cvAt(0, (p - 1) * PULSE, nullptr, 7))
			changes++;
		sum += v;
		lowest = std::min(lowest, v);
		highest = std::max(highest, v);
		// every 4 pulses, within its own range
		float w = c->cvAt(1, p * PULSE + 5, nullptr, 7);
		CHECK(w >= 0.2f - 1e-6f && w <= 0.6f + 1e-6f);
		CHECK_EQ(w, c->cvAt(1, (p / 4) * 4 * PULSE, nullptr, 7));
		if (p && w != c->cvAt(1, (p - 1) * PULSE + 5, nullptr, 7)) {
			changes4++;
			CHECK_EQ(p % 4, 0);
		}
		float x = c->cvAt(2, p * PULSE, nullptr, 7);
		CHECK(x >= 0.1f - 1e-6f && x <= 0.9f + 1e-6f);
	}
	CHECK(changes >= pulses - 3);   // a new value on (all but) every pulse
	CHECK(changes4 >= pulses / 4 - 2);
	CHECK(lowest < 0.1f && highest > 0.9f); // uses the whole range
	CHECK_NEAR(sum / pulses, 0.5, 0.1);     // and is not lopsided

	// A different salt gives different values; the same salt, the same ones.
	int differ = 0;
	for (int p = 0; p < pulses; p++) {
		CHECK_EQ(c->cvAt(0, p * PULSE, nullptr, 7), c->cvAt(0, p * PULSE, nullptr, 7));
		if (c->cvAt(0, p * PULSE, nullptr, 7) != c->cvAt(0, p * PULSE, nullptr, 8))
			differ++;
		// ...unless the event asks for the same values every time.
		CHECK_EQ(c->cvAt(4, p * PULSE, nullptr, 7), c->cvAt(4, p * PULSE, nullptr, 8));
	}
	CHECK(differ >= pulses - 3);

	// Smooth: never jumps, passes through each step's value at its start, and
	// is level there (it eases in and out).
	float biggestMove = 0.f;
	for (double t = 0.0; t < 8 * BAR - 1; t += 1.0)
		biggestMove = std::max(biggestMove, (float) std::fabs(c->cvAt(3, t + 1.0, nullptr, 7) - c->cvAt(3, t, nullptr, 7)));
	CHECK(biggestMove < 0.02f); // a step is 96 ticks: the steepest it can be is 1.5/96 a tick
	CHECK(biggestMove > 0.001f);
	CHECK_NEAR(c->cvAt(3, 96 + 0.5, nullptr, 7), c->cvAt(3, 96.0, nullptr, 7), 1e-3);

	// Each pass of a repeated section, and each section, gets its own values.
	Song two = single(1);
	two.sections[0].repeats = 2;
	two.parts[0].events.push_back(evRandom(0, 0.f, 1.f, 1));
	std::shared_ptr<const CompiledSong> t = compile(two);
	int samePass = 0;
	for (int p = 0; p < 16; p++)
		if (t->cvAt(0, p * PULSE, nullptr, 7) == t->cvAt(0, BAR + p * PULSE, nullptr, 7))
			samePass++;
	CHECK(samePass < 3);

	// The clock rate is the song's: at 2 pulses per quarter note a pulse is 48 ticks.
	Song slow = single(4);
	slow.ppqn = 2;
	slow.parts[0].events.push_back(evRandom(0, 0.f, 1.f, 1));
	std::shared_ptr<const CompiledSong> sl = compile(slow);
	CHECK_EQ(sl->cvAt(0, 0.0, nullptr, 7), sl->cvAt(0, 47.0, nullptr, 7));
	CHECK(sl->cvAt(0, 0.0, nullptr, 7) != sl->cvAt(0, 48.0, nullptr, 7));

	// Held at its last value once the event is over.
	CHECK_EQ(c->cvAt(0, 8 * BAR + 500, nullptr, 7), c->cvAt(0, 8 * BAR - 1, nullptr, 7));
}

TEST(cv_quantise) {
	// 1 V per octave, C at 0 V.
	CHECK_NEAR(quantiseVolts(1.26f, Quantise::Off), 1.26, 1e-6);
	CHECK_NEAR(quantiseVolts(1.26f, Quantise::Octaves), 1.0, 1e-6);
	CHECK_NEAR(quantiseVolts(1.51f, Quantise::Octaves), 2.0, 1e-6);
	CHECK_NEAR(quantiseVolts(-0.4f, Quantise::Octaves), 0.0, 1e-6);
	CHECK_NEAR(quantiseVolts(-0.6f, Quantise::Octaves), -1.0, 1e-6);
	CHECK_NEAR(quantiseVolts(1.26f, Quantise::Semitones), 1.25, 1e-5);
	CHECK_NEAR(quantiseVolts(0.1f, Quantise::Major), 2.0 / 12.0, 1e-5);  // C# is not in C major: D is nearer than C
	CHECK_NEAR(quantiseVolts(0.26f, Quantise::Major), 4.0 / 12.0, 1e-5); // D#: up to E, or down to D? 0.26 is nearer E
	CHECK_NEAR(quantiseVolts(0.26f, Quantise::Minor), 3.0 / 12.0, 1e-5); // E flat is in C minor
	CHECK_NEAR(quantiseVolts(0.5f, Quantise::Fifths), 7.0 / 12.0, 1e-5);
	CHECK_NEAR(quantiseVolts(0.9f, Quantise::Fifths), 1.0, 1e-5);        // up to the next C
	CHECK_NEAR(quantiseVolts(-0.05f, Quantise::MajorPentatonic), 0.0, 1e-5);
	CHECK_NEAR(quantiseVolts(-0.2f, Quantise::MinorPentatonic), -2.0 / 12.0, 1e-5); // B flat below
	// Every result is a note of its scale, and never more than the scale's
	// widest gap away.
	const int notes[NUM_QUANTISE][12] = {{0}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10},
	                                     {0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}, {0, 7}, {0}};
	const int count[NUM_QUANTISE] = {0, 12, 7, 7, 5, 5, 2, 1};
	for (int q = 1; q < NUM_QUANTISE; q++) {
		for (float v = -5.f; v <= 10.f; v += 0.0173f) {
			float out = quantiseVolts(v, (Quantise) q);
			float semis = out * 12.f;
			int nearest = (int) std::lround(semis);
			CHECK_NEAR(semis, nearest, 1e-3);
			int inOctave = ((nearest % 12) + 12) % 12;
			bool inScale = false;
			for (int i = 0; i < count[q]; i++)
				inScale = inScale || notes[q][i] == inOctave;
			CHECK(inScale);
			CHECK(std::fabs(out - v) <= 0.5f + 1e-4f);
		}
	}
	// Kept inside a range when a note fits in it; nearest note when none does.
	CHECK_NEAR(quantiseVolts(1.9f, Quantise::Octaves, 0.5f, 1.8f), 1.0, 1e-6);
	CHECK_NEAR(quantiseVolts(0.3f, Quantise::Octaves, 0.2f, 0.4f), 0.0, 1e-6);

	// In a song: a random cell from 0 to 2 V on a -5..+5 V lane, quantised to octaves.
	Song s = single(8);
	s.lanes[0].min = -5.f;
	s.lanes[0].max = 5.f;
	Event e = evRandom(0, 0.5f, 0.7f, 1);
	e.quantise = Quantise::Octaves;
	s.parts[0].events.push_back(e);
	Event g = evRandom(1, 0.f, 0.3f, 2); // 0 to 3 V on the default 0..10 V lane, gliding
	g.quantise = Quantise::Semitones;
	g.randomSmooth = true;
	s.parts[0].events.push_back(g);
	std::shared_ptr<const CompiledSong> c = compile(s);
	bool seen[3] = {false, false, false};
	for (int p = 0; p < 128; p++) {
		float volts = -5.f + 10.f * c->cvAt(0, p * 24, nullptr, 3);
		int which = (int) std::lround(volts);
		CHECK_NEAR(volts, which, 1e-4);
		CHECK(which >= 0 && which <= 2);
		if (which >= 0 && which <= 2)
			seen[which] = true;
	}
	CHECK(seen[0] && seen[1] && seen[2]);
	for (double t = 0.0; t < 8 * BAR; t += 3.0) {
		float volts = 10.f * c->cvAt(1, t, nullptr, 3);
		CHECK_NEAR(volts * 12.f, std::lround(volts * 12.f), 1e-3); // a glide comes out as a run of semitones
		CHECK(volts >= -1e-4f && volts <= 3.f + 1e-4f);
	}
}

TEST(random_new_each_play) {
	Song s = single(4);
	s.parts[0].events.push_back(evRandom(0, 0.f, 1.f, 1));
	Event same = evRandom(1, 0.f, 1.f, 1);
	same.randomRepeat = true;
	s.parts[0].events.push_back(same);
	const int PULSES = 64; // 4 bars

	// Play it twice, noting what each lane gave at each clock pulse of the song.
	Rig r(s);
	float play[2][2][PULSES];
	for (int n = 0; n < 2; n++) {
		for (int p = 0; p < PULSES; p++)
			play[n][0][p] = play[n][1][p] = -1.f;
		r.e.setRunning(false);
		r.e.reset();
		r.e.setRunning(true);
		for (int p = 0; p < PULSES - 2; p++) {
			r.run(1);
			int at = (int) (r.e.position() / 24.0);
			if (at < 0 || at >= PULSES)
				continue;
			play[n][0][at] = r.out.lane[0];
			play[n][1][at] = r.out.lane[1];
			// What plays is what the display draws for the engine's salt.
			CHECK_NEAR(r.out.lane[0], 10.f * r.e.getSong()->cvAt(0, r.e.position(), nullptr, r.e.randomSalt()), 1e-5);
		}
	}
	int both = 0, differ = 0;
	for (int p = 0; p < PULSES; p++) {
		if (play[0][0][p] < 0.f || play[1][0][p] < 0.f)
			continue;
		both++;
		if (play[0][0][p] != play[1][0][p])
			differ++;
		CHECK_EQ(play[0][1][p], play[1][1][p]); // "same values every time" is the same
	}
	CHECK(both > 55);
	CHECK(differ > both - 4); // played again, it is a new run of values

	// A looped section gets new values each time round.
	Rig m(s);
	m.e.setLoop(true);
	m.e.setRunning(true);
	float pass[2][PULSES];
	for (int p = 0; p < 2 * PULSES; p++) {
		m.run(1);
		int at = (int) (m.e.position() / 24.0);
		if (at >= 0 && at < PULSES)
			pass[p < PULSES ? 0 : 1][at] = m.out.lane[0];
	}
	differ = 0;
	for (int p = 0; p < PULSES; p++)
		if (pass[0][p] != pass[1][p])
			differ++;
	CHECK(differ > PULSES - 6);
}

TEST(cv_anchor_and_whole_length) {
	Song s = single(4);
	Event riser = evRamp(0, BAR, WHOLE_LENGTH, 0.f, 1.f);
	riser.anchor = Anchor::End; // the last bar of the part
	s.parts[0].events.push_back(riser);
	s.parts[0].events.push_back(evRamp(1, 0, WHOLE_LENGTH, 0.f, 1.f));
	CHECK_NEAR(compile(s)->cvAt(0, 3 * BAR - 1), 0.0, 1e-6);
	CHECK_NEAR(compile(s)->cvAt(0, 3 * BAR + BAR / 2), 0.5, 1e-6);
	CHECK_NEAR(compile(s)->cvAt(1, 2 * BAR), 0.5, 1e-6);
	// The riser stays on the last bar when the part gets longer.
	s.parts[0].bars = 6;
	CHECK_NEAR(compile(s)->cvAt(0, 5 * BAR + BAR / 2), 0.5, 1e-6);
	CHECK_NEAR(compile(s)->cvAt(1, 3 * BAR), 0.5, 1e-6);
}

TEST(cv_song_scope_merges_with_parts) {
	Song s;
	int a = rawPart(s, 4);
	addSection(s, a, 2);
	s.parts[a].events.push_back(evSet(0, 0, 0.2f));
	s.songEvents.push_back(evSet(0, 0, 0.9f));        // same tick as the part's: part wins
	s.songEvents.push_back(evSet(0, 2 * BAR, 0.9f));
	std::shared_ptr<const CompiledSong> c = compile(s);
	CHECK_NEAR(c->cvAt(0, 0), 0.2, 1e-6);
	CHECK_NEAR(c->cvAt(0, 2 * BAR), 0.9, 1e-6);
	CHECK_NEAR(c->cvAt(0, 4 * BAR), 0.2, 1e-6); // second pass of the part
	CHECK_NEAR(c->cvAt(0, 7 * BAR), 0.2, 1e-6);
}

TEST(gates) {
	Song s;
	int a = rawPart(s, 4);
	addSection(s, a, 2);
	s.parts[a].events.push_back(evGate(4, BAR, BAR + 100));
	s.parts[a].events.push_back(evGate(4, 2 * BAR, BAR / 2)); // overlaps: OR-ed
	Event late = evGate(5, 3 * BAR, 4 * BAR);                 // runs past the part end
	late.pass = PassCond::First;
	s.parts[a].events.push_back(late);
	// Wrong kind for the lane: kept in the song, not played.
	s.parts[a].events.push_back(evRamp(6, 0, BAR, 0.f, 1.f));
	s.parts[a].events.push_back(evGate(0, 0, BAR));
	std::shared_ptr<const CompiledSong> c = compile(s);
	CHECK(!c->gateAt(4, BAR - 1));
	CHECK(c->gateAt(4, BAR));
	CHECK(c->gateAt(4, 2 * BAR + BAR / 2 - 1));
	CHECK(!c->gateAt(4, 2 * BAR + BAR / 2));
	CHECK_EQ(c->lanes[4].gates.size(), 2); // one merged interval per pass
	CHECK(c->gateAt(5, 4 * BAR - 1));
	CHECK(!c->gateAt(5, 4 * BAR)); // clipped at the end of its pass
	CHECK(!c->gateAt(5, 7 * BAR + 10));
	CHECK(c->lanes[6].cv.empty());
	CHECK(c->lanes[6].gates.empty());
	CHECK(c->lanes[0].gates.empty());
	CHECK(!c->gateAt(0, 10));
}

TEST(triggers_repeat_burst_pass) {
	Song s;
	int a = rawPart(s, 8);
	addSection(s, a, 4);
	Event every2 = evTrig(4, 0);
	every2.repeatBars = 2;
	every2.pass = PassCond::First;
	s.parts[a].events.push_back(every2);
	Event burst;
	burst.lane = 5;
	burst.type = EventType::Burst;
	burst.start = BAR;
	burst.length = BAR;
	burst.burstCount = 4;
	burst.pass = PassCond::Last;
	s.parts[a].events.push_back(burst);
	Event nth = evTrig(6, 0);
	nth.pass = PassCond::EveryNth;
	nth.passN = 2;
	s.parts[a].events.push_back(nth);
	Event notFirst = evTrig(7, 0);
	notFirst.pass = PassCond::NotFirst;
	s.parts[a].events.push_back(notFirst);
	Event hidden = evTrig(7, 9 * BAR); // beyond the end of the part
	s.parts[a].events.push_back(hidden);

	std::shared_ptr<const CompiledSong> c = compile(s);
	const int64_t PASS = 8 * BAR;
	const std::vector<int64_t>& t4 = c->lanes[4].triggers;
	CHECK_EQ(t4.size(), 4);
	if (t4.size() == 4) {
		CHECK_EQ(t4[0], 0);
		CHECK_EQ(t4[1], 2 * BAR);
		CHECK_EQ(t4[3], 6 * BAR);
	}
	const std::vector<int64_t>& t5 = c->lanes[5].triggers;
	CHECK_EQ(t5.size(), 4);
	if (t5.size() == 4) {
		CHECK_EQ(t5[0], 3 * PASS + BAR);
		CHECK_EQ(t5[1], 3 * PASS + BAR + 96);
		CHECK_EQ(t5[3], 3 * PASS + BAR + 288);
	}
	const std::vector<int64_t>& t6 = c->lanes[6].triggers;
	CHECK_EQ(t6.size(), 2);
	if (t6.size() == 2) {
		CHECK_EQ(t6[0], PASS);
		CHECK_EQ(t6[1], 3 * PASS);
	}
	CHECK_EQ(c->lanes[7].triggers.size(), 3);
	CHECK(!c->truncated);
}

// ---------- transport ----------

TEST(demo_song_plays_through) {
	Rig r(makeDemoSong());
	r.e.setRunning(true);

	// Before the first clock: CV shows its starting value, gates stay low.
	r.idle(100);
	CHECK(!r.e.hasStarted());
	CHECK_NEAR(r.out.lane[0], 0.0, 1e-6);
	CHECK_NEAR(r.out.lane[7], 0.0, 1e-6); // PAN: 0.5 of -5..+5 V
	CHECK_EQ(r.trigs[4], 0);

	r.run(1);
	CHECK(r.e.hasStarted());
	CHECK_EQ(r.e.position(), 0);
	CHECK_EQ(r.trigs[4], 1); // the event on tick 0 fires on the first clock
	CHECK_EQ(r.barRises, 1);
	CHECK_EQ(r.partRises, 1);

	r.run(4 * 16); // bar 5
	CHECK_EQ(r.e.position(), 4 * BAR);
	CHECK_NEAR(r.out.lane[0], 8.0 / (std::exp(2.5) + 1.0), 1e-3); // half way up an exponential ramp to 8 V
	CHECK_NEAR(r.out.lane[3], 10.0, 1e-6); // bass in
	CHECK_NEAR(r.out.lane[2], 0.0, 1e-6);

	r.run(4 * 16); // bar 9: verse
	CHECK_EQ(r.e.section(), 1);
	CHECK_NEAR(r.out.lane[0], 8.0, 1e-3);
	CHECK_NEAR(r.out.lane[1], 5.0, 1e-3);
	CHECK_NEAR(r.out.lane[2], 10.0, 1e-6);
	CHECK_NEAR(r.out.lane[7], -3.0, 1e-3);
	CHECK_NEAR(r.out.index, 1.0 / 12.0, 1e-6);
	CHECK_NEAR(r.out.phase, 0.0, 1e-6);

	r.run(4 * 16); // bar 13: halfway through the verse
	CHECK_NEAR(r.out.phase, 5.0, 1e-3);

	r.run(20 * 16); // to the end of bar 32
	CHECK_EQ(r.e.position(), 32 * BAR);
	CHECK(r.e.hasEnded());
	CHECK(!r.e.isRunning());
	r.idle(200);
	CHECK_EQ(r.endRises, 1);
	CHECK_EQ(r.barRises, 32);
	CHECK_EQ(r.partRises, 5);
	CHECK_EQ(r.trigs[4], 5);  // one per part
	CHECK_EQ(r.trigs[5], 8);  // every 4 bars
	CHECK_EQ(r.rises[2], 2);  // drums: verse+chorus, then the outro
	CHECK_EQ(r.rises[3], 1);  // bass: one unbroken gate
	CHECK_NEAR(r.out.lane[0], 0.0, 1e-3); // faded out, and held
	CHECK_NEAR(r.out.lane[2], 0.0, 1e-6);

	// Further clocks do nothing once ended; run again restarts from the top.
	r.run(8);
	CHECK_EQ(r.e.position(), 32 * BAR);
	r.idle(100);
	r.e.setRunning(true);
	r.run(1);
	CHECK_EQ(r.e.position(), 0);
	CHECK_EQ(r.trigs[4], 6);
}

TEST(clock_interpolation) {
	Rig r(makeDemoSong());
	r.e.setRunning(true);
	r.run(1);
	r.idle(3000);
	CHECK_EQ(r.e.position(), 0); // no tempo known yet: hold
	r.idle(2999);
	r.step(true);
	r.first = false;
	CHECK_EQ(r.e.position(), 24);
	CHECK_NEAR(r.e.clockPeriod(), 0.125, 1e-4);

	// Glides between pulses.
	double last = r.e.position();
	bool monotonic = true;
	for (int i = 0; i < 3000; i++) {
		r.step(false);
		if (r.e.position() < last)
			monotonic = false;
		last = r.e.position();
	}
	CHECK(monotonic);
	CHECK_NEAR(r.e.position(), 36.0, 0.05);

	// If the clock is late, wait just short of the next pulse tick.
	r.idle(20000);
	CHECK(r.e.position() < 48.0);
	CHECK(r.e.position() > 47.9);
	r.step(true);
	CHECK_EQ(r.e.position(), 48);
}

TEST(reset_and_stop) {
	Rig r(makeDemoSong());
	r.e.setRunning(true);
	r.run(40);
	CHECK_EQ(r.e.position(), 39 * 24);

	// Stopped: clocks are ignored and outputs hold.
	r.e.setRunning(false);
	float bass = r.out.lane[3];
	r.run(10);
	CHECK_EQ(r.e.position(), 39 * 24);
	CHECK_EQ(r.out.lane[3], bass);
	r.e.setRunning(true);
	r.run(1);
	CHECK_EQ(r.e.position(), 40 * 24);

	// Reset between pulses: back to the top, waiting; the next clock plays tick 0.
	r.idle(100);
	r.e.reset();
	r.idle(100);
	CHECK(!r.e.hasStarted());
	CHECK_EQ(r.e.position(), 0);
	int before = r.trigs[4];
	r.step(true);
	CHECK(r.e.hasStarted());
	CHECK_EQ(r.e.position(), 0);
	CHECK_EQ(r.trigs[4], before + 1);
	r.run(3);
	CHECK_EQ(r.e.position(), 3 * 24);

	// Reset together with a clock pulse (reset first): that pulse plays tick 0 at once,
	// so the song stays in step with whatever sent both.
	r.idle(100);
	r.e.reset();
	before = r.trigs[4];
	r.step(true);
	CHECK(r.e.hasStarted());
	CHECK_EQ(r.e.position(), 0);
	CHECK_EQ(r.trigs[4], before + 1);
	r.step(true); // a second edge inside the 1 ms window does not advance
	CHECK(r.e.position() < 1);

	// The other order: the clock pulse lands a sample before the reset.
	r.idle(2000);
	r.step(true);
	CHECK(r.e.position() > 0);
	r.e.reset();
	before = r.trigs[4];
	r.step(false);
	CHECK(r.e.hasStarted());
	CHECK(r.e.position() < 1);
	CHECK_EQ(r.trigs[4], before + 1);
	r.first = false;
	r.run(2);
	CHECK_EQ(r.e.position(), 2 * 24);

	// Stopped, every jack is at 0 V; with the menu's Hold they stay where they were.
	r.run(5 * 16);
	CHECK(r.out.lane[3] > 5.f);
	r.e.setRunning(false);
	r.idle(10);
	for (int i = 0; i < NUM_LANES; i++)
		CHECK_EQ(r.out.lane[i], 0);
	CHECK_EQ(r.out.index, 0);
	CHECK_EQ(r.out.phase, 0);
	CHECK_EQ(r.out.bar, 0);
	r.e.settings.holdWhenStopped = true;
	r.idle(10);
	CHECK(r.out.lane[3] > 5.f);
	r.e.settings.holdWhenStopped = false;
	r.idle(10);
	CHECK_EQ(r.out.lane[3], 0);
}

// Not running, every jack is at 0 V: stopped, and run with a clock that is not ticking.
TEST(stopped_is_zero_volts) {
	Rig r(makeDemoSong());
	r.e.locate(8 * BAR); // where lane 2 is at 5 V
	r.e.setRunning(true);
	r.idle(48000); // run, and no clock has ever come
	for (int i = 0; i < NUM_LANES; i++)
		CHECK_EQ(r.out.lane[i], 0);
	CHECK_EQ(r.out.index, 0);
	r.run(1); // the first pulse: it plays
	CHECK_NEAR(r.out.lane[1], 5.0, 1e-3);
	r.run(8);
	// A reset while the clock ticks is not a stop: the first value is there until the next pulse plays it.
	r.idle(100);
	r.e.reset();
	r.idle(100);
	CHECK(r.e.isRunning());
	CHECK_NEAR(r.out.lane[0], r.e.getSong()->lanes[0].min + r.e.getSong()->cvAt(0, 0.0, NULL, 0) * (r.e.getSong()->lanes[0].max - r.e.getSong()->lanes[0].min), 1e-3);
	// The clock stops after a reset: once it is known to have stopped, 0 V.
	r.idle(48000);
	for (int i = 0; i < NUM_LANES; i++)
		CHECK_EQ(r.out.lane[i], 0);
	// The clock stops in the middle of the song, and comes back.
	r.first = true;
	r.run(20);
	CHECK(r.out.lane[1] != 0.f);
	r.idle(48000);
	for (int i = 0; i < NUM_LANES; i++)
		CHECK_EQ(r.out.lane[i], 0);
	r.first = true;
	r.run(2);
	CHECK(r.out.lane[1] != 0.f);
	// Stopped by hand in the middle of the song.
	r.run(20);
	r.e.setRunning(false);
	r.idle(10);
	for (int i = 0; i < NUM_LANES; i++)
		CHECK_EQ(r.out.lane[i], 0);
	CHECK_EQ(r.out.phase, 0);
}

// A: 1 bar, B: 1 bar, C: 1 bar, each with a trigger on its first tick (lanes 4, 5, 6).
static Song abc(int aRepeats = 1, int aBars = 1) {
	Song s;
	int a = rawPart(s, aBars), b = rawPart(s, 1), c = rawPart(s, 1);
	s.parts[a].events.push_back(evTrig(4, 0));
	s.parts[b].events.push_back(evTrig(5, 0));
	s.parts[c].events.push_back(evTrig(6, 0));
	addSection(s, a, aRepeats);
	addSection(s, b);
	addSection(s, c);
	return s;
}

TEST(loop_section) {
	Rig r(abc());
	r.e.setRunning(true);
	r.e.setLoop(true);
	r.run(1 + 48); // three bars of clock, all spent in A
	CHECK_EQ(r.e.section(), 0);
	CHECK_EQ(r.e.position(), 0);
	CHECK_EQ(r.trigs[4], 4);
	CHECK_EQ(r.trigs[5], 0);
	CHECK_EQ(r.partRises, 4);
	r.e.setLoop(false);
	r.run(16);
	CHECK_EQ(r.e.section(), 1);
	CHECK_EQ(r.trigs[5], 1);

	// Looping a repeated section loops all of its passes.
	Rig r2(abc(2));
	r2.e.setRunning(true);
	r2.e.setLoop(true);
	r2.run(1 + 16);
	CHECK_EQ(r2.e.pass(), 1);
	r2.run(16);
	CHECK_EQ(r2.e.position(), 0);
	CHECK_EQ(r2.e.pass(), 0);
}

TEST(cue) {
	{ // At the end of the current play-through of the part.
		Rig r(abc(2, 2));
		r.e.setRunning(true);
		r.run(1);
		r.e.cueSection(2);
		CHECK_EQ(r.e.cuedSection(), 2);
		r.run(31);
		CHECK_EQ(r.e.section(), 0);
		r.run(1);
		CHECK_EQ(r.e.section(), 2);
		CHECK_EQ(r.e.position(), 5 * BAR);
		CHECK_EQ(r.e.cuedSection(), -1);
		CHECK_EQ(r.trigs[4], 1);
		CHECK_EQ(r.trigs[5], 0); // skipped
		CHECK_EQ(r.trigs[6], 1);
	}
	{ // At the next bar.
		Rig r(abc(2, 2));
		r.e.settings.cueBoundary = CueBoundary::NextBar;
		r.e.setRunning(true);
		r.run(1);
		r.e.cueSection(2);
		r.run(16);
		CHECK_EQ(r.e.position(), 5 * BAR);
		CHECK_EQ(r.trigs[6], 1);
	}
	{ // Immediately.
		Rig r(abc(2, 2));
		r.e.settings.cueBoundary = CueBoundary::Immediately;
		r.e.setRunning(true);
		r.run(3);
		r.idle(3000); // halfway between pulses
		r.e.cueSection(1);
		r.step(false);
		CHECK_EQ(r.e.section(), 1);
		CHECK_NEAR(r.e.position(), 4 * BAR + 12, 0.1); // still on the pulse grid
		CHECK_EQ(r.trigs[5], 1);
		r.idle(2998);
		r.step(true);
		CHECK_EQ(r.e.position(), 4 * BAR + 24);
	}
	{ // Next / previous step through sections; the last one clamps.
		Rig r(abc());
		r.e.setRunning(true);
		r.run(1);
		r.e.cueNext();
		CHECK_EQ(r.e.cuedSection(), 1);
		r.e.cueNext();
		r.e.cueNext();
		CHECK_EQ(r.e.cuedSection(), 2);
		r.e.cuePrev();
		CHECK_EQ(r.e.cuedSection(), 1);
		// A cue beats the loop, and the loop then holds the new section.
		r.e.setLoop(true);
		r.run(16);
		CHECK_EQ(r.e.section(), 1);
		r.run(16);
		CHECK_EQ(r.e.section(), 1);
		CHECK_EQ(r.trigs[5], 2);
	}
	{ // Stopped: a cue moves the playhead at once and plays from there.
		Rig r(abc());
		r.e.cueSection(2);
		CHECK_EQ(r.e.position(), 2 * BAR);
		r.e.setRunning(true);
		r.run(1);
		CHECK_EQ(r.e.position(), 2 * BAR);
		CHECK_EQ(r.trigs[6], 1);
		CHECK_EQ(r.trigs[4], 0);
	}
}

TEST(end_modes) {
	Song s = abc();
	s.endMode = EndMode::LoopSong;
	Rig r(s);
	r.e.setRunning(true);
	r.run(1 + 2 * 48);
	CHECK(r.e.isRunning());
	CHECK_EQ(r.e.position(), 0);
	CHECK_EQ(r.endRises, 2);
	CHECK_EQ(r.trigs[4], 3);
	CHECK_EQ(r.trigs[6], 2);

	s.endMode = EndMode::LoopLast;
	Rig r2(s);
	r2.e.setRunning(true);
	r2.run(1 + 48 + 16);
	CHECK(r2.e.isRunning());
	CHECK_EQ(r2.e.section(), 2);
	CHECK_EQ(r2.e.position(), 2 * BAR);
	CHECK_EQ(r2.trigs[4], 1);
	CHECK_EQ(r2.trigs[6], 3);
	CHECK_EQ(r2.endRises, 2);
}

TEST(locate) {
	Rig r(makeDemoSong());
	r.e.locate(8 * BAR); // verse
	r.idle(10);
	CHECK_EQ(r.out.lane[1], 0); // stopped, every jack is at 0 V
	r.e.settings.holdWhenStopped = true;
	r.idle(10);
	CHECK_NEAR(r.out.lane[1], 5.0, 1e-3); // held, the CV shows the value there straight away
	CHECK_NEAR(r.out.lane[2], 0.0, 1e-6); // gates wait for the first clock
	r.e.setRunning(true);
	r.run(1);
	CHECK_EQ(r.e.position(), 8 * BAR);
	CHECK_EQ(r.trigs[4], 1);
	CHECK_NEAR(r.out.lane[2], 10.0, 1e-6);
	CHECK_NEAR(r.out.lane[0], 8.0, 1e-3); // the fade-in's end value is held
	r.run(1);
	CHECK_EQ(r.e.position(), 8 * BAR + 24);
	// Mid-song, mid-gate: gates come up, skipped triggers do not fire.
	r.e.setRunning(false);
	r.e.locate(20 * BAR);
	r.e.setRunning(true);
	r.run(1);
	CHECK_NEAR(r.out.lane[2], 10.0, 1e-6);
	CHECK_EQ(r.trigs[4], 1);
	CHECK_EQ(r.trigs[5], 0);
}

TEST(internal_tempo) {
	Song s = single(1);
	s.parts[0].events.push_back(evTrig(4, 0));
	s.parts[0].events.push_back(evTrig(5, 192));
	Rig r(s);
	r.connected = false;
	r.e.settings.internalBpm = 120.f;
	r.e.setRunning(true);
	r.idle(48000); // one second = half a bar
	CHECK_NEAR(r.e.position(), 192.0, 0.5);
	CHECK_EQ(r.trigs[4], 1);
	r.idle(48100);
	CHECK(r.e.hasEnded());
	CHECK_EQ(r.trigs[5], 1);
	CHECK_EQ(r.endRises, 1);
}

TEST(lane_options) {
	Song s = single(2);
	s.lanes[0].slew = 1.f; // one second across the full 10 V
	s.parts[0].events.push_back(evSet(0, 24, 1.f));
	s.lanes[1].mute = true;
	s.parts[0].events.push_back(evSet(1, 0, 1.f));
	s.lanes[1].rest = 0.3f;
	s.lanes[4].invert = true;
	s.lanes[4].gateLevel = 5.f;
	s.parts[0].events.push_back(evGate(4, 24, 24));
	s.lanes[5].mute = true;
	s.parts[0].events.push_back(evGate(5, 0, BAR));
	s.parts[0].events.push_back(evTrig(6, 48));
	Rig r(s);
	r.e.setRunning(true);
	r.run(1);
	CHECK_NEAR(r.out.lane[0], 0.0, 1e-6);
	CHECK_NEAR(r.out.lane[1], 3.0, 1e-4);  // muted CV: rest value
	CHECK_NEAR(r.out.lane[4], 5.0, 1e-6);  // inverted: high when idle
	CHECK_NEAR(r.out.lane[5], 0.0, 1e-6);  // muted gate
	r.run(1);
	CHECK_NEAR(r.out.lane[4], 0.0, 1e-6);
	r.idle(4800); // 0.1 s after the jump to 10 V
	CHECK_NEAR(r.out.lane[0], 1.0, 0.01);
	r.idle(1199);
	r.first = false;

	// Trigger length: 1 ms at 48 kHz.
	int high = 0;
	r.step(true);
	for (int i = 0; i < 200; i++) {
		if (r.out.lane[6] > 5.f)
			high++;
		r.step(false);
	}
	CHECK(high >= 47 && high <= 49);
}

TEST(retrigger_option) {
	Song s = single(4);
	s.parts[0].events.push_back(evGate(4, 0, BAR));
	s.parts[0].events.push_back(evGate(4, BAR, BAR)); // starts as the first one ends
	Rig a(s);
	a.e.setRunning(true);
	a.run(40);
	CHECK_EQ(a.rises[4], 1);
	Rig b(s);
	b.e.settings.retriggerGates = true;
	b.e.setRunning(true);
	b.run(40);
	CHECK_EQ(b.rises[4], 2);
}

TEST(song_swap_while_playing) {
	Song s = abc();
	Rig r(s);
	r.e.setRunning(true);
	r.run(1 + 16); // on B's first tick; its trigger has fired
	CHECK_EQ(r.trigs[5], 1);
	s.parts[1].events.push_back(evTrig(7, 48));
	r.e.setSong(compile(s));
	r.idle(10);
	CHECK_EQ(r.e.position() >= BAR, 1);
	CHECK_EQ(r.trigs[5], 1); // not fired twice
	r.run(2);
	CHECK_EQ(r.trigs[7], 1); // the new event plays

	// Song gets shorter than the playhead.
	Song shortSong = single(1);
	r.e.setSong(compile(shortSong));
	r.idle(10);
	CHECK(r.e.position() <= BAR);
}

TEST(clock_resolutions) {
	Song s = single(1);
	s.parts[0].events.push_back(evTrig(4, 0));
	s.parts[0].events.push_back(evTrig(4, 100)); // off the pulse grid
	s.parts[0].events.push_back(evTrig(4, 200));
	s.ppqn = 1;
	Rig r(s, 1);
	r.e.setRunning(true);
	r.run(5);
	CHECK(r.e.hasEnded());
	CHECK_EQ(r.trigs[4], 3);

	s.ppqn = 24;
	Rig r24(s, 24);
	r24.e.setRunning(true);
	r24.run(1 + 96);
	CHECK(r24.e.hasEnded());
	CHECK_EQ(r24.trigs[4], 3);
}

TEST(seconds_per_tick) {
	Song s = single(4);
	const float at120 = 60.f / (120.f * 96.f);
	Rig r(s);
	r.e.setRunning(true);
	// Clock patched but no pulses yet: rate unknown.
	CHECK_NEAR(r.e.secondsPerTick(true), 0.f, 1e-9);
	// No clock patched: the internal tempo.
	CHECK_NEAR(r.e.secondsPerTick(false), at120, 1e-9);
	r.e.settings.internalBpm = 60.f;
	CHECK_NEAR(r.e.secondsPerTick(false), 2.f * at120, 1e-9);
	// After a few pulses at 120 BPM the measured rate matches.
	r.run(6);
	CHECK_NEAR(r.e.secondsPerTick(true), at120, 1e-6);
	// Halve the tempo: the estimate follows straight away.
	r.samplesPerPulse *= 2;
	r.run(3);
	CHECK_NEAR(r.e.secondsPerTick(true), 2.f * at120, 1e-6);

	// 24 PPQN clock at 120 BPM gives the same answer.
	Song s24 = single(4);
	s24.ppqn = 24;
	Rig r24(s24, 24);
	r24.e.setRunning(true);
	r24.run(30);
	CHECK_NEAR(r24.e.secondsPerTick(true), at120, 1e-6);
}

// ---------- cells: one setting per lane per section ----------

TEST(new_sections_get_their_own_letter) {
	// Unnamed song: insert after A. Letters run A..F left to right and the new one is blank.
	Song s = makeDefaultSong();
	setCellHold(cellRef(s, 0, 0), 1.f); // A: lane 1 at max
	setCellHold(cellRef(s, 1, 0), 0.5f); // B: lane 1 at half
	s.parts[1].bars = 4;
	int p = insertNewSection(s, 1, 8);
	CHECK_EQ(p, 5);
	CHECK(relabelParts(s));
	CHECK_EQ((int) s.parts.size(), 6);
	CHECK_EQ((int) s.sections.size(), 6);
	for (int i = 0; i < 6; i++)
		CHECK_EQ(s.sections[i].part, i); // A B C D E F in order, no letter twice
	CHECK_EQ(cellValue(s, 0, 0).to, 1.f);  // A unchanged
	CHECK_EQ(cellValue(s, 1, 0).to, 0.f);  // the new B is blank
	CHECK_EQ(s.parts[1].bars, 8);
	CHECK_EQ(cellValue(s, 2, 0).to, 0.5f); // the old B is now C, with its settings
	CHECK_EQ(s.parts[2].bars, 4);
	// Editing the new section touches nothing else.
	setCellHold(cellRef(s, 1, 3), 1.f);
	CHECK_EQ(cellValue(s, 0, 3).to, 0.f);
	CHECK_EQ(cellValue(s, 2, 3).to, 0.f);
	CHECK(!relabelParts(s)); // already tidy

	// Moving a section re-letters too; a repeated letter stays shared.
	s.sections[4].part = 0; // A B C D A F
	relabelParts(s);        // the old E is dropped: A B C D A E
	CHECK_EQ((int) s.parts.size(), 5);
	CHECK_EQ(s.sections[4].part, 0);
	CHECK_EQ(s.sections[5].part, 4);
	moveSection(s, 0, 2);   // B C A D A E -> re-lettered A B C D C E
	relabelParts(s);
	CHECK_EQ(s.sections[0].part, 0);
	CHECK_EQ(s.sections[2].part, 2);
	CHECK_EQ(s.sections[4].part, 2);
	CHECK_EQ(cellValue(s, 2, 0).to, 1.f); // the section that had lane 1 at max is now C

	// With a custom name anywhere, nothing is re-lettered: the new one takes the next free letter.
	Song n = makeDefaultSong();
	n.parts[2].name = "DROP";
	setCellHold(cellRef(n, 0, 0), 1.f);
	p = insertNewSection(n, 0, 8);
	CHECK_EQ(p, 5);
	CHECK(!relabelParts(n));
	CHECK_EQ(n.sections[0].part, 5); // F, at the front
	CHECK_EQ(n.sections[1].part, 0); // A still A
	CHECK_EQ(n.sections[3].part, 2);
	CHECK_EQ(cellValue(n, 5, 0).to, 0.f);
	CHECK_EQ(cellValue(n, 0, 0).to, 1.f);

	// Sixty-four sections, each with a letter of its own, is the limit.
	Song full = makeDefaultSong();
	const int had = (int) full.sections.size();
	for (int i = had; i < MAX_SECTIONS; i++)
		CHECK(insertNewSection(full, (int) full.sections.size(), 4) >= 0);
	CHECK_EQ((int) full.sections.size(), 64);
	CHECK_EQ((int) full.parts.size(), 64);
	CHECK_EQ(MAX_PARTS, MAX_SECTIONS);
	CHECK_EQ(insertNewSection(full, 0, 4), -1);
	CHECK_EQ((int) full.sections.size(), 64);
	// they are lettered in order, and past Z go on as AA, AB ...
	bool inOrder = true;
	for (int i = 0; i < 64; i++)
		inOrder = inOrder && full.sections[i].part == i;
	CHECK(inOrder);
	CHECK(partLetter(0) == "A");
	CHECK(partLetter(15) == "P");
	CHECK(partLetter(16) == "Q");
	CHECK(partLetter(25) == "Z");
	CHECK(partLetter(26) == "AA");
	CHECK(partLetter(27) == "AB");
	CHECK(partLetter(51) == "AZ");
	CHECK(partLetter(52) == "BA");
	CHECK(partLetter(63) == "BL");
	CHECK(partLetter(-3) == "A");
	bool distinct = true;
	for (int i = 0; i < 64; i++)
		for (int j = i + 1; j < 64; j++)
			distinct = distinct && partLetter(i) != partLetter(j);
	CHECK(distinct);
	full.parts[40].name = "DROP";
	CHECK(partLabel(full, 40) == "AO DROP");

	// and it plays: the last of the sixty-four holds its own value, and the song is as long as all of them
	setCellHold(cellRef(full, 63, 0), 0.7f);
	setCellHold(cellRef(full, 30, 0), 0.4f);
	std::shared_ptr<const CompiledSong> c = compile(full);
	CHECK_EQ((int) c->spans.size(), 64);
	int64_t total = 0;
	for (int i = 0; i < 64; i++)
		total += full.partTicks(full.parts[full.sections[i].part]) * full.sections[i].repeats;
	CHECK_EQ(c->total, total);
	CHECK_EQ(c->spans[63].part, 63);
	CHECK_NEAR(c->cvAt(0, (double) c->spans[63].start + 10.0), 0.7f, 1e-6);
	CHECK_NEAR(c->cvAt(0, (double) c->spans[30].start + 10.0), 0.4f, 1e-6);
	CHECK_NEAR(c->cvAt(0, (double) c->spans[31].start + 10.0), 0.f, 1e-6);
	// a section in the middle can still be deleted and another put in
	CHECK(removePart(full, 10));
	CHECK_EQ((int) full.sections.size(), 63);
	CHECK(insertNewSection(full, 5, 2) >= 0);
	CHECK_EQ((int) full.sections.size(), 64);
}

TEST(copy_settings_keeps_sections_separate) {
	Song s = makeDefaultSong();
	s.parts[0].name = "INTRO";
	s.parts[0].bars = 16;
	setCellHold(cellRef(s, 0, 0), 1.f);
	setCellType(cellRef(s, 0, 1), CellType::Trigger, s.lanes[1]);
	Part before = s.parts[2];
	CHECK(copySettingsToSection(s, 0, 2)); // section 3 (C) takes A's settings
	CHECK_EQ(s.sections[2].part, 2);       // still C
	CHECK(s.parts[2].name.empty());        // A's name is not copied
	CHECK_EQ(s.parts[2].bars, before.bars);
	CHECK_EQ(s.parts[2].colour, before.colour);
	CHECK_EQ(cellValue(s, 2, 0).to, 1.f);
	CHECK(cellType(cellValue(s, 2, 1)) == CellType::Trigger);
	CHECK_EQ((int) s.parts.size(), 5);
	// Changing either afterwards leaves the other alone.
	setCellHold(cellRef(s, 2, 0), 0.25f);
	CHECK_EQ(cellValue(s, 0, 0).to, 1.f);
	setCellHold(cellRef(s, 0, 3), 1.f);
	CHECK_EQ(cellValue(s, 2, 3).to, 0.f);
	CHECK(!copySettingsToSection(s, 2, 2)); // from itself: nothing to do

	// A section that shares its letter (older songs) is separated first.
	Song o = makeDefaultSong();
	o.sections[3].part = 1; // A B C B E
	setCellHold(cellRef(o, 0, 0), 1.f);
	CHECK(copySettingsToSection(o, 0, 3));
	CHECK_EQ(o.sections[3].part, 5);
	CHECK_EQ(cellValue(o, 5, 0).to, 1.f);
	CHECK_EQ(cellValue(o, 1, 0).to, 0.f); // the other B is untouched
}

TEST(expander_lanes) {
	// Lanes beyond the first 8 belong to expanders: same cells, same engine.
	CHECK_EQ(NUM_LANES, 32);
	Song s = makeDefaultSong();
	CHECK(s.lanes[8].name == "9");
	CHECK(s.lanes[31].name == "32");
	setCellHold(cellRef(s, 0, 8), 1.f);                               // lane 9 at max in A
	setCellType(cellRef(s, 1, 20), CellType::Trigger, s.lanes[20]);   // lane 21 triggers on B
	setLaneRange(s, 31, -5.f, 5.f);
	setCellHold(cellRef(s, 0, 31), 1.f);                              // lane 32 at +5 V in A
	Rig r(s);
	r.e.setRunning(true);
	r.run(4);
	CHECK_NEAR(r.out.lane[8], 10.f, 1e-4);
	CHECK_NEAR(r.out.lane[31], 5.f, 1e-4);
	CHECK_NEAR(r.out.lane[0], 0.f, 1e-6);
	CHECK_EQ(r.trigs[20], 0);
	r.run(8 * 16);
	CHECK_EQ(r.trigs[20], 1);
	CHECK_NEAR(r.out.lane[8], 0.f, 1e-4);
	CHECK_NEAR(r.out.lane[31], 0.f, 1e-4); // 0 V, the middle of its range

	// Lanes that no panel shows are not played.
	Rig q(s);
	q.e.setActiveLanes(PANEL_LANES);
	q.e.setRunning(true);
	q.run(4 + 8 * 16);
	CHECK_NEAR(q.out.lane[8], 0.f, 1e-6);
	CHECK_EQ(q.trigs[20], 0);
	q.e.setActiveLanes(16);
	q.e.reset();
	q.idle(100);
	q.run(4);
	CHECK_NEAR(q.out.lane[8], 10.f, 1e-4);
	CHECK_NEAR(q.out.lane[31], 0.f, 1e-6);
}

TEST(default_song) {
	Song s = makeDefaultSong();
	CHECK_EQ((int) s.parts.size(), 5);
	CHECK_EQ((int) s.sections.size(), 5);
	for (int p = 0; p < 5; p++) {
		CHECK_EQ((int) s.parts[p].events.size(), NUM_LANES);
		CHECK(s.parts[p].name.empty());
		CHECK_EQ(s.sections[p].part, p);
	}
	for (int i = 0; i < NUM_LANES; i++) {
		CHECK(s.lanes[i].kind == LaneKind::CV);
		CHECK(s.lanes[i].name == std::to_string(i + 1));
	}
	std::shared_ptr<const CompiledSong> c = compile(s);
	CHECK_EQ(c->total, (int64_t) 40 * BAR);
	for (int i = 0; i < NUM_LANES; i++) {
		CHECK_NEAR(c->cvAt(i, 0.0), 0.f, 1e-6);
		CHECK_NEAR(c->cvAt(i, 20.5 * BAR), 0.f, 1e-6);
		CHECK(c->lanes[i].triggers.empty());
	}
}

TEST(cells_do_not_carry_over) {
	Song s = makeDefaultSong();
	setCellHold(cellRef(s, 1, 0), 0.8f); // B: lane 1 at 8 V
	Event& r = cellRef(s, 2, 0);         // C: ramp 2 V to 10 V
	setCellType(r, CellType::Ramp, s.lanes[0]);
	r.from = 0.2f;
	r.to = 1.f;
	std::shared_ptr<const CompiledSong> c = compile(s);
	CHECK_NEAR(c->cvAt(0, 4.0 * BAR), 0.f, 1e-6);    // A
	CHECK_NEAR(c->cvAt(0, 8.0 * BAR), 0.8f, 1e-6);   // B from its first tick
	CHECK_NEAR(c->cvAt(0, 15.9 * BAR), 0.8f, 1e-6);
	CHECK_NEAR(c->cvAt(0, 16.0 * BAR), 0.2f, 1e-6);  // C starts at its own value
	CHECK_NEAR(c->cvAt(0, 20.0 * BAR), 0.6f, 1e-4);
	CHECK_NEAR(c->cvAt(0, 24.0 * BAR), 0.f, 1e-6);   // D is back at 0 V
	CHECK_NEAR(c->cvAt(1, 10.0 * BAR), 0.f, 1e-6);   // other lanes untouched
}

TEST(a_new_ramp_joins_its_neighbours) {
	Song s = makeDefaultSong(); // lanes 1 to 4 are 0 to 10 V
	const Lane& l = s.lanes[0];
	float before, after;
	auto ramp = [&](int section) {
		Event e = defaultCell(l, 0);
		cellNeighbours(s, section, 0, before, after);
		setCellRampBetween(e, l, before, after);
		return e;
	};
	CHECK(s.sections.size() >= 4);
	for (size_t i = 0; i < s.sections.size(); i++)
		cellRef(s, s.sections[i].part, 0) = defaultCell(l, 0);

	// nothing either side: up from 0 V to the top
	Event e = ramp(1);
	CHECK(cellType(e) == CellType::Ramp);
	CHECK_NEAR(e.from, 0.f, 1e-6);
	CHECK_NEAR(e.to, 1.f, 1e-6);
	CHECK(e.start == 0 && e.length == WHOLE_LENGTH && e.curve == 0.f && !e.sCurve);

	// a voltage before it: down from there to 0 V
	setCellHold(cellRef(s, s.sections[0].part, 0), 0.6f);
	e = ramp(1);
	CHECK_NEAR(e.from, 0.6f, 1e-6);
	CHECK_NEAR(e.to, 0.f, 1e-6);

	// a voltage either side: from the one to the other
	setCellHold(cellRef(s, s.sections[2].part, 0), 0.9f);
	e = ramp(1);
	CHECK_NEAR(e.from, 0.6f, 1e-6);
	CHECK_NEAR(e.to, 0.9f, 1e-6);

	// only after it: up from 0 V to that
	setCellHold(cellRef(s, s.sections[0].part, 0), 0.f);
	e = ramp(1);
	CHECK_NEAR(e.from, 0.f, 1e-6);
	CHECK_NEAR(e.to, 0.9f, 1e-6);

	// the same voltage either side would be no ramp: it comes down to 0 V
	setCellHold(cellRef(s, s.sections[0].part, 0), 0.9f);
	e = ramp(1);
	CHECK_NEAR(e.from, 0.9f, 1e-6);
	CHECK_NEAR(e.to, 0.f, 1e-6);

	// a ramp before it: it starts where that ends; a ramp after it: it ends where that begins
	{
		Event& a = cellRef(s, s.sections[0].part, 0);
		a.type = EventType::Ramp;
		a.from = 0.1f;
		a.to = 0.4f;
		Event& c = cellRef(s, s.sections[2].part, 0);
		c.type = EventType::Ramp;
		c.from = 0.7f;
		c.to = 0.2f;
	}
	e = ramp(1);
	CHECK_NEAR(e.from, 0.4f, 1e-6);
	CHECK_NEAR(e.to, 0.7f, 1e-6);

	// a random cell before it has no one voltage: the cell's own value is where it starts
	setCellType(cellRef(s, s.sections[0].part, 0), CellType::Random, l);
	cellNeighbours(s, 1, 0, before, after);
	CHECK(before != before);
	{
		Event own = defaultCell(l, 0);
		setCellHold(own, 0.3f);
		setCellRampBetween(own, l, before, after);
		CHECK_NEAR(own.from, 0.3f, 1e-6);
		CHECK_NEAR(own.to, 0.7f, 1e-6);
	}

	// the first section has nothing before it and the last nothing after
	const int last = (int) s.sections.size() - 1;
	cellNeighbours(s, 0, 0, before, after);
	CHECK(before != before);
	cellNeighbours(s, last, 0, before, after);
	CHECK(after != after);
	cellNeighbours(s, -1, 0, before, after);
	CHECK(before != before && after != after);
	cellNeighbours(s, last + 1, 0, before, after);
	CHECK(before != before && after != after);
	{
		Event first = defaultCell(l, 0);
		setCellHold(first, 1.f);
		setCellRampBetween(first, l, NAN, NAN);
		CHECK_NEAR(first.from, 1.f, 1e-6); // as it was before: from the cell's own value
		CHECK_NEAR(first.to, 0.f, 1e-6);
	}

	// a range either side of 0 V: under 0 V it comes up to 0 V, over it down to 0 V, and from 0 V up to the top
	Lane both = l;
	both.min = -5.f;
	both.max = 5.f;
	{
		Event b = defaultCell(both, 0);
		setCellRampBetween(b, both, 0.2f, NAN); // -3 V before it
		CHECK_NEAR(b.from, 0.2f, 1e-6);
		CHECK_NEAR(b.to, 0.5f, 1e-6);
		b = defaultCell(both, 0);
		setCellRampBetween(b, both, 0.8f, 0.5f); // 3 V before it, 0 V after
		CHECK_NEAR(b.from, 0.8f, 1e-6);
		CHECK_NEAR(b.to, 0.5f, 1e-6);
		b = defaultCell(both, 0);
		setCellRampBetween(b, both, 0.5f, 0.5f); // 0 V either side
		CHECK_NEAR(b.from, 0.5f, 1e-6);
		CHECK_NEAR(b.to, 1.f, 1e-6);
		b = defaultCell(both, 0);
		setCellRampBetween(b, both, 0.5f, 0.1f); // 0 V before it, -4 V after
		CHECK_NEAR(b.to, 0.1f, 1e-6);
	}
	// a range whose top is 0 V: from 0 V the only way is down
	Lane under = l;
	under.min = -5.f;
	under.max = 0.f;
	{
		Event b = defaultCell(under, 0);
		setCellRampBetween(b, under, 1.f, NAN);
		CHECK_NEAR(b.from, 1.f, 1e-6);
		CHECK_NEAR(b.to, 0.f, 1e-6);
	}
	// a cell that is a ramp already is left as it is
	{
		Event b = defaultCell(l, 0);
		setCellRampBetween(b, l, 0.6f, 0.9f);
		b.curve = 0.5f;
		setCellRampBetween(b, l, 0.1f, 0.2f);
		CHECK_NEAR(b.from, 0.6f, 1e-6);
		CHECK_NEAR(b.to, 0.9f, 1e-6);
		CHECK_NEAR(b.curve, 0.5f, 1e-6);
	}
	// and what plays is joined: the end of A, all of B, the start of C
	{
		Song t = makeDefaultSong();
		for (size_t i = 0; i < t.sections.size(); i++)
			cellRef(t, t.sections[i].part, 0) = defaultCell(l, 0);
		setCellHold(cellRef(t, t.sections[0].part, 0), 0.25f);
		setCellHold(cellRef(t, t.sections[2].part, 0), 0.75f);
		cellNeighbours(t, 1, 0, before, after);
		setCellRampBetween(cellRef(t, t.sections[1].part, 0), t.lanes[0], before, after);
		std::shared_ptr<const CompiledSong> c = compile(t);
		CHECK_NEAR(c->cvAt(0, 7.99 * BAR), 0.25f, 1e-6);
		CHECK_NEAR(c->cvAt(0, 8.0 * BAR), 0.25f, 1e-4);
		CHECK_NEAR(c->cvAt(0, 12.0 * BAR), 0.5f, 1e-4);
		CHECK_NEAR(c->cvAt(0, 15.99 * BAR), 0.75f, 2e-3);
		CHECK_NEAR(c->cvAt(0, 16.0 * BAR), 0.75f, 1e-6);
	}
}

TEST(cell_type_changes) {
	Song s = makeDefaultSong();
	const Lane& l = s.lanes[0];
	Event e = defaultCell(l, 0);
	CHECK(cellType(e) == CellType::Hold);
	CHECK_NEAR(e.to, 0.f, 1e-6);
	setCellType(e, CellType::Ramp, l); // from 0 V: ramps up to max
	CHECK(cellType(e) == CellType::Ramp);
	CHECK_NEAR(e.from, 0.f, 1e-6);
	CHECK_NEAR(e.to, 1.f, 1e-6);
	setCellType(e, CellType::Hold, l); // keeps the end value
	CHECK_NEAR(e.to, 1.f, 1e-6);
	setCellType(e, CellType::Ramp, l); // from max: ramps down
	CHECK_NEAR(e.from, 1.f, 1e-6);
	CHECK_NEAR(e.to, 0.f, 1e-6);
	setCellType(e, CellType::Trigger, l);
	CHECK(cellType(e) == CellType::Trigger);
	CHECK_NEAR(e.from, 0.f, 1e-6);
	setCellType(e, CellType::Hold, l);
	CHECK_NEAR(e.to, 0.f, 1e-6);
	CHECK_EQ(e.start, 0);
	CHECK_EQ(e.length, WHOLE_LENGTH);
}

TEST(trigger_cell_on_any_lane) {
	Song s = makeDefaultSong();
	setCellType(cellRef(s, 1, 2), CellType::Trigger, s.lanes[2]); // B, lane 3
	s.sections[1].repeats = 2;
	Rig r(s);
	r.e.setRunning(true);
	float peak = 0.f;
	int highSamples = 0;
	for (int pulse = 0; pulse < 48 * 16 + 4; pulse++) {
		for (int i = 0; i < r.samplesPerPulse; i++) {
			r.step(i == 0);
			peak = std::max(peak, r.out.lane[2]);
			if (r.out.lane[2] > 5.f)
				highSamples++;
		}
	}
	CHECK(r.e.hasEnded());
	CHECK_EQ(r.trigs[2], 2); // once per pass of B
	CHECK_NEAR(peak, 10.f, 1e-6);
	CHECK(highSamples >= 2 * 40 && highSamples <= 2 * 60); // two 1 ms pulses at 48 kHz
	CHECK_EQ(r.trigs[0], 0);
}

TEST(lane_range_keeps_volts) {
	Song s = makeDefaultSong();
	setCellHold(cellRef(s, 0, 0), 0.3f); // 3 V
	setLaneRange(s, 0, -5.f, 5.f);
	CHECK_NEAR(cellRef(s, 0, 0).to, 0.8f, 1e-6); // still 3 V
	CHECK_NEAR(cellRef(s, 1, 0).to, 0.5f, 1e-6); // untouched cells stay at 0 V
	CHECK_NEAR(s.lanes[0].rest, 0.5f, 1e-6);
	setLaneRange(s, 0, 0.f, 1.f);
	CHECK_NEAR(cellRef(s, 0, 0).to, 1.f, 1e-6); // 3 V no longer fits: clamps to the top
}

TEST(older_songs_are_converted) {
	Song s = makeDemoSong();
	normaliseSong(s);
	CHECK(s.songEvents.empty());
	for (int i = 0; i < NUM_LANES; i++)
		CHECK(s.lanes[i].kind == LaneKind::CV);
	for (size_t p = 0; p < s.parts.size(); p++) {
		CHECK_EQ((int) s.parts[p].events.size(), NUM_LANES);
		for (int lane = 0; lane < NUM_LANES; lane++) {
			const Event& e = s.parts[p].events[lane];
			CHECK_EQ(e.lane, lane);
			CHECK_EQ(e.start, 0);
			CHECK_EQ(e.length, WHOLE_LENGTH);
			CHECK(e.type == EventType::Set || e.type == EventType::Ramp || e.type == EventType::Trigger);
			CHECK(e.from >= 0.f && e.from <= 1.f && e.to >= 0.f && e.to <= 1.f);
		}
	}
	// Converting twice changes nothing more.
	Song again = s;
	normaliseSong(again);
	for (size_t p = 0; p < s.parts.size(); p++) {
		for (int lane = 0; lane < NUM_LANES; lane++) {
			CHECK(again.parts[p].events[lane].type == s.parts[p].events[lane].type);
			CHECK_NEAR(again.parts[p].events[lane].to, s.parts[p].events[lane].to, 1e-6);
		}
	}
	// The example song is already in cell form and compiles to the expected length.
	Song ex = makeExampleSong();
	CHECK_EQ(compile(ex)->total, (int64_t) 40 * BAR);
	CHECK_NEAR(compile(ex)->cvAt(7, 0.0), 0.5f, 1e-6); // PAN rests at 0 V in a -5..+5 range
}

TEST(run_and_clock_arriving_together) {
	// The clock source starts: its first pulse lands a sample before run is switched on.
	Rig r(single(4));
	r.step(true);
	CHECK(!r.e.hasStarted());
	r.e.setRunning(true);
	r.step(false);
	CHECK(r.e.hasStarted());
	CHECK_EQ(r.e.position(), 0);
	r.first = false;
	r.run(4);
	CHECK_EQ(r.e.position(), 4 * 24); // in step: pulse n is tick 24n

	// Run switched on long after the last pulse: wait for the next one.
	Rig r2(single(4));
	r2.step(true);
	r2.idle(12000);
	r2.e.setRunning(true);
	r2.idle(500);
	CHECK(!r2.e.hasStarted());
	r2.step(true);
	CHECK(r2.e.hasStarted());
	CHECK_EQ(r2.e.position(), 0);
}

TEST(late_start_and_reset_pulses) {
	// Playing, then the clock module is stopped and started again. Its reset pulse
	// arrives 10 ms after its first clock pulse: that pulse was still tick 0.
	Rig r(single(4));
	r.e.setRunning(true);
	r.run(6);
	r.idle(48000);
	CHECK(r.e.clockStalled());
	CHECK(r.e.clockJustStarted());
	r.step(true);              // first pulse of the new run
	r.idle(480);               // 10 ms
	CHECK(!r.e.clockStalled());
	CHECK(r.e.clockJustStarted());
	r.e.reset();
	r.step(false);
	CHECK(r.e.hasStarted());
	CHECK(r.e.position() < 1);
	r.idle(r.samplesPerPulse - 482);
	r.step(true);
	CHECK_EQ(r.e.position(), 24);
	r.run(3);
	CHECK_EQ(r.e.position(), 4 * 24);
	r.idle(48000 / 2);
	CHECK(!r.e.clockJustStarted() || r.e.clockStalled());

	// Reset arriving after two pulses of the new run (still inside the window).
	r.idle(48000);
	r.step(true);
	r.idle(r.samplesPerPulse - 1);
	r.step(true);
	r.idle(100);
	r.e.reset();
	r.step(false);
	CHECK(r.e.position() >= 24 && r.e.position() < 25);
	r.idle(r.samplesPerPulse - 102);
	r.step(true);
	CHECK_EQ(r.e.position(), 2 * 24);

	// A reset in the middle of steady playing is not a late start: wait for the next pulse.
	r.run(8);
	r.idle(480);
	r.e.reset();
	r.step(false);
	CHECK(!r.e.hasStarted());
	r.idle(r.samplesPerPulse - 482);
	r.step(true);
	CHECK(r.e.hasStarted());
	CHECK_EQ(r.e.position(), 0);
}

TEST(clock_stalled) {
	Rig r(single(4));
	r.e.setRunning(true);
	r.idle(48000 / 4);
	CHECK(!r.e.clockStalled()); // a quarter of a second in: too soon to say
	r.idle(48000 / 2);
	CHECK(r.e.clockStalled());  // no pulses at all for over half a second
	r.run(8);
	CHECK(!r.e.clockStalled());
	r.idle(r.samplesPerPulse * 2);
	CHECK(!r.e.clockStalled()); // two periods late could still be a slow pulse
	r.idle(r.samplesPerPulse);
	CHECK(r.e.clockStalled());  // three periods: the clock has stopped
	CHECK(r.e.isRunning());     // which does not by itself stop the song
	r.first = true;
	r.run(1);
	CHECK(!r.e.clockStalled());
}

// A slow clock (one pulse every 1.5 s, slower than the half second that counts
// as stopped before the tempo is known): each pulse moves on exactly one
// pulse's worth, and once two have come it is not taken for stopped.
TEST(slow_clock) {
	Rig r(single(4));
	r.samplesPerPulse = 72000;
	r.e.setRunning(true);
	r.run(2);
	CHECK_EQ(r.e.position(), 24);
	for (int k = 2; k < 6; k++) {
		bool ticking = true;
		for (int i = 0; i < r.samplesPerPulse - 1; i++) {
			r.step(false);
			ticking = ticking && !r.e.clockStalled();
		}
		CHECK(ticking);
		CHECK(r.e.position() > 24 * (k - 1) && r.e.position() < 24 * k); // gliding towards the next pulse, never past it
		r.step(true);
		CHECK_EQ(r.e.position(), 24 * k);
	}
}

// Sections of half a bar and a quarter of a bar, and lengths in between.
TEST(short_sections) {
	{ // Lengths are kept in quarters of a bar.
		Part p;
		setPartQuarters(p, 1);
		CHECK_EQ(p.bars, 1);
		CHECK_EQ(p.division, 4);
		setPartQuarters(p, 2);
		CHECK_EQ(p.bars, 1);
		CHECK_EQ(p.division, 2);
		setPartQuarters(p, 6);
		CHECK_EQ(p.bars, 3);
		CHECK_EQ(p.division, 2);
		CHECK_EQ(partQuarters(p), 6);
		setPartQuarters(p, 32);
		CHECK_EQ(p.bars, 8);
		CHECK_EQ(p.division, 1);
		setPartQuarters(p, 0);
		CHECK_EQ(partQuarters(p), 1);
		setPartQuarters(p, 100000);
		CHECK_EQ(p.bars, 64);
		CHECK_EQ(p.division, 1);
		CHECK(formatBars(1) == "1/4 bar");
		CHECK(formatBars(2) == "1/2 bar");
		CHECK(formatBars(3) == "3/4 bar");
		CHECK(formatBars(4) == "1 bar");
		CHECK(formatBars(6) == "1 1/2 bars");
		CHECK(formatBars(32) == "8 bars");
		CHECK(formatBars(161) == "40 1/4 bars");
		CHECK(barsAsNumber(1) == "0.25" && barsAsNumber(2) == "0.5" && barsAsNumber(6) == "1.5" && barsAsNumber(32) == "8");
		int q = 0;
		CHECK(parseBars("8", q) && q == 32);
		CHECK(parseBars("0.5", q) && q == 2);
		CHECK(parseBars(".25", q) && q == 1);
		CHECK(parseBars("1/2", q) && q == 2);
		CHECK(parseBars(" 1/4 ", q) && q == 1);
		CHECK(parseBars("1 1/2", q) && q == 6);
		CHECK(parseBars("1.5", q) && q == 6);
		CHECK(parseBars("0.1", q) && q == 1);   // nothing shorter than a quarter of a bar
		CHECK(parseBars("900", q) && q == 256); // nor longer than 64 bars
		CHECK(!parseBars("", q) && !parseBars("long", q) && !parseBars("0", q) && !parseBars("-2", q) && !parseBars("1/0", q) && !parseBars("8 4", q));
	}
	// A: 1 bar. B: half a bar. C: a quarter of a bar, twice. D: 1 bar.
	Song s;
	int a = rawPart(s, 1), b = rawPart(s, 1), c = rawPart(s, 1), d = rawPart(s, 1);
	s.parts[b].division = 2;
	s.parts[c].division = 4;
	addSection(s, a);
	addSection(s, b);
	addSection(s, c, 2);
	addSection(s, d);
	for (int i = 0; i < 4; i++)
		s.parts[i].events.push_back(evTrig(i, 0));
	{
		CHECK_EQ(s.partTicks(s.parts[b]), BAR / 2);
		CHECK_EQ(s.partTicks(s.parts[c]), BAR / 4);
		CHECK_EQ(songTicks(s), 2 * BAR + BAR / 2 + 2 * (BAR / 4));
		CHECK_EQ(sectionStartTick(s, 2), BAR + BAR / 2);
		CHECK_EQ(sectionStartTick(s, 3), 2 * BAR);
		auto k = compile(s);
		CHECK_EQ(k->total, 3 * BAR);
		CHECK_EQ(k->spans[1].partTicks, BAR / 2);
		CHECK_EQ(k->spans[2].partTicks, BAR / 4);
		CHECK_EQ(k->spans[3].start, 2 * BAR);
		// Bars are counted from the start of each section, and of each time round it.
		CHECK_EQ(k->barCount, 5);
		CHECK_EQ(k->barAt(0.0).index, 0);
		CHECK_EQ(k->barAt(BAR - 1.0).index, 0);
		BarAt at = k->barAt((double) BAR);
		CHECK_EQ(at.index, 1);
		CHECK_EQ(at.start, BAR);
		CHECK_EQ(at.end, BAR + BAR / 2);
		at = k->barAt(BAR + BAR / 2 + 10.0);
		CHECK_EQ(at.index, 2);
		CHECK_EQ(at.end, BAR + 3 * (BAR / 4));
		CHECK_EQ(k->barAt(BAR + 3 * (BAR / 4)).index, 3);
		at = k->barAt(2.0 * BAR);
		CHECK_EQ(at.index, 4);
		CHECK_EQ(at.end, 3 * BAR);
		CHECK_EQ(k->barAt(99.0 * BAR).index, 4); // past the end: the last bar
		int lines = 0;
		int64_t where[8] = {};
		k->eachBar(0.0, (double) k->total, [&](int64_t index, int64_t tick) {
			if (index == lines && lines < 8)
				where[lines] = tick;
			lines++;
		});
		CHECK_EQ(lines, 5);
		CHECK_EQ(where[1], BAR);
		CHECK_EQ(where[2], BAR + BAR / 2);
		CHECK_EQ(where[3], BAR + 3 * (BAR / 4));
		CHECK_EQ(where[4], 2 * BAR);
	}
	{ // Played: a BAR and a PART trigger at the start of each, and each one's own trigger.
		Rig r(s);
		r.e.setRunning(true);
		r.run(16 + 1);
		CHECK_EQ(r.e.section(), 1);
		CHECK_EQ(r.e.position(), BAR);
		r.run(8);
		CHECK_EQ(r.e.section(), 2);
		CHECK_EQ(r.e.position(), BAR + BAR / 2);
		r.run(4);
		CHECK_EQ(r.e.section(), 2);
		r.run(4);
		CHECK_EQ(r.e.section(), 3);
		CHECK_EQ(r.e.position(), 2 * BAR);
		r.run(15);
		CHECK_EQ(r.barRises, 5);
		CHECK_EQ(r.partRises, 5);
		CHECK_EQ(r.trigs[0], 1);
		CHECK_EQ(r.trigs[1], 1);
		CHECK_EQ(r.trigs[2], 2);
		CHECK_EQ(r.trigs[3], 1);
		CHECK_EQ(r.endRises, 0);
		r.run(1);
		CHECK_EQ(r.endRises, 1);
	}
	{ // Cued for the next bar while a half bar plays: that is where the half bar ends.
		Rig r(s);
		r.e.settings.cueBoundary = CueBoundary::NextBar;
		r.e.setRunning(true);
		r.run(16 + 1 + 2);
		r.e.cueSection(3);
		r.run(5);
		CHECK_EQ(r.e.section(), 1);
		r.run(1);
		CHECK_EQ(r.e.section(), 3);
		CHECK_EQ(r.e.position(), 2 * BAR);
	}
	{ // A bar and a half: its second bar is a short one, and two of them make three bars.
		Song t;
		int p = rawPart(t, 1);
		setPartQuarters(t.parts[p], 6);
		addSection(t, p, 2);
		auto k = compile(t);
		CHECK_EQ(k->total, 3 * BAR);
		CHECK_EQ(k->barCount, 4);
		BarAt at = k->barAt(BAR + 10.0);
		CHECK_EQ(at.index, 1);
		CHECK_EQ(at.end, BAR + BAR / 2);
		CHECK_EQ(k->barAt(BAR + BAR / 2).index, 2);
		Rig r(t);
		r.e.setRunning(true);
		r.run(48);
		CHECK_EQ(r.barRises, 4);
		CHECK_EQ(r.partRises, 2);
	}
	{ // In 3/4 a quarter of a bar falls between clock pulses, and still adds up.
		Song t;
		t.beatsPerBar = 3;
		int p = rawPart(t, 1);
		t.parts[p].division = 4;
		t.parts[p].events.push_back(evTrig(0, 0));
		addSection(t, p, 4);
		addSection(t, rawPart(t, 1));
		auto k = compile(t);
		CHECK_EQ(k->spans[0].partTicks, 72);
		CHECK_EQ(k->total, 2 * 288);
		Rig r(t);
		r.e.setRunning(true);
		r.run(12 + 1);
		CHECK_EQ(r.e.section(), 1);
		CHECK_EQ(r.e.position(), 288);
		CHECK_EQ(r.trigs[0], 4);
		CHECK_EQ(r.barRises, 5);
	}
	{ // A new section beside a short one is as short.
		Song t = s;
		int made = insertNewSection(t, 2, t.parts[b].bars, t.parts[b].division);
		CHECK(made >= 0);
		CHECK_EQ(partQuarters(t.parts[made]), 2);
	}
}

TEST(empty_and_missing_song) {
	Engine e;
	EngineOutput out;
	e.setRunning(true);
	e.cueNext();
	e.locate(100);
	e.process(1.f / 48000.f, true, true, out);
	CHECK_EQ(out.lane[0], 0);

	Rig r((Song()));
	r.e.setRunning(true);
	r.e.cueNext();
	r.e.setLoop(true);
	r.run(4);
	CHECK_EQ(r.e.position(), 0);
	CHECK_EQ(r.e.section(), -1);
}

TEST(play_state) {
	Rig r(makeDemoSong());
	r.e.setRunning(true);
	r.run(1 + 9 * 16 + 3);
	PlayState st = r.e.getState();
	int fired = 0;

	Rig r2(makeDemoSong());
	r2.e.setState(st);
	r2.idle(10);
	CHECK_EQ(r2.e.position(), r.e.position());
	CHECK(r2.e.isRunning());
	CHECK_EQ(r2.e.section(), 1);
	fired = r2.trigs[4];
	CHECK_EQ(fired, 0); // restoring does not re-fire anything
	r2.run(1);
	CHECK_EQ(r2.e.position(), r.e.position() + 24);
}

int main() {
	RUN(layout);
	RUN(cv_ramp_set_rest);
	RUN(cv_previous);
	RUN(cv_curves);
	RUN(cv_wave);
	RUN(cv_random);
	RUN(cv_quantise);
	RUN(random_new_each_play);
	RUN(cv_anchor_and_whole_length);
	RUN(cv_song_scope_merges_with_parts);
	RUN(gates);
	RUN(triggers_repeat_burst_pass);
	RUN(demo_song_plays_through);
	RUN(clock_interpolation);
	RUN(reset_and_stop);
	RUN(stopped_is_zero_volts);
	RUN(loop_section);
	RUN(cue);
	RUN(end_modes);
	RUN(locate);
	RUN(internal_tempo);
	RUN(lane_options);
	RUN(retrigger_option);
	RUN(song_swap_while_playing);
	RUN(clock_resolutions);
	RUN(seconds_per_tick);
	RUN(run_and_clock_arriving_together);
	RUN(clock_stalled);
	RUN(slow_clock);
	RUN(late_start_and_reset_pulses);
	RUN(default_song);
	RUN(expander_lanes);
	RUN(copy_settings_keeps_sections_separate);
	RUN(new_sections_get_their_own_letter);
	RUN(cells_do_not_carry_over);
	RUN(a_new_ramp_joins_its_neighbours);
	RUN(cell_type_changes);
	RUN(trigger_cell_on_any_lane);
	RUN(lane_range_keeps_volts);
	RUN(older_songs_are_converted);
	RUN(short_sections);
	RUN(empty_and_missing_song);
	RUN(play_state);
	return report();
}
