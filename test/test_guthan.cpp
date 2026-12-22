// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
// Tests for Guthan's sound engine (src/voice).
#include "../src/voice/Guthan.hpp"
#include <cstdio>
#include <vector>
using namespace guthan;

static int checks = 0, failures = 0;
static void check(bool ok, const char* what) {
	checks++;
	if (!ok) {
		failures++;
		std::printf("FAIL  %s\n", what);
	}
}
static bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

static const float SR = 48000.f;

static std::vector<float> render(Voice& v, const VoiceInput& in, float seconds, float sr = SR) {
	std::vector<float> out((size_t) (seconds * sr));
	for (size_t i = 0; i < out.size(); i++)
		out[i] = v.process(in, sr);
	return out;
}
static float rms(const std::vector<float>& x, size_t from = 0, size_t to = (size_t) -1) {
	if (to > x.size()) to = x.size();
	double s = 0;
	for (size_t i = from; i < to; i++) s += (double) x[i] * x[i];
	return to > from ? (float) std::sqrt(s / (to - from)) : 0.f;
}
static float peak(const std::vector<float>& x) {
	float p = 0;
	for (float v : x) p = std::max(p, std::fabs(v));
	return p;
}
// The repeat rate of a steady sound, from where it best matches a shifted copy of itself.
static float pitchOf(const std::vector<float>& x, float sr, float loHz, float hiHz) {
	size_t n = x.size() / 2;
	int best = 0;
	double bestScore = -1e30;
	for (int lag = (int) (sr / hiHz); lag <= (int) (sr / loHz); lag++) {
		double s = 0;
		for (size_t i = 0; i < n; i++) s += (double) x[i] * x[i + lag];
		if (s > bestScore * 1.0005 || best == 0) { if (s > bestScore) { bestScore = s; best = lag; } }
	}
	return sr / best;
}
// How much of a sound lies above a frequency (crudely: after a one-pole high-pass).
static float brightness(const std::vector<float>& x, float hz, float sr = SR) {
	float a = 1.f - std::exp(-6.2832f * hz / sr), lp = 0;
	double hi = 0, all = 0;
	for (float v : x) { lp += a * (v - lp); hi += (double) (v - lp) * (v - lp); all += (double) v * v; }
	return all > 0 ? (float) std::sqrt(hi / all) : 0.f;
}

static void testQuantiser() {
	check(quantise(0.37f, SCALE_OFF, 0) == 0.37f, "quantiser: off passes the voltage through");
	check(near(quantise(0.37f, SCALE_CHROMATIC, 0), 4.f / 12.f, 1e-5f), "chromatic goes to the nearest semitone");
	check(near(quantise(1.f / 12.f, SCALE_MAJOR, 0), 0.f, 1e-5f), "C major: C# is pulled to C (a tie goes down)");
	check(near(quantise(6.f / 12.f, SCALE_MINOR, 0), 5.f / 12.f, 1e-5f), "C minor: F# goes to F");
	check(near(quantise(4.f / 12.f, SCALE_MINOR, 0), 3.f / 12.f, 1e-5f), "C minor: E goes to D#");
	check(near(quantise(-1.f + 4.f / 12.f, SCALE_MINOR, 0), -1.f + 3.f / 12.f, 1e-5f), "the same an octave down, below 0 V");
	check(near(quantise(1.f / 12.f, SCALE_MAJOR, 2), 1.f / 12.f, 1e-5f), "root D: C# belongs to D major and stays");
	check(near(quantise(0.f, SCALE_MAJOR, 2), -1.f / 12.f, 1e-5f) || near(quantise(0.f, SCALE_MAJOR, 2), 1.f / 12.f, 1e-5f),
	      "root D: C does not belong and moves a semitone");
	bool all = true;
	for (int sc = 1; sc < NUM_SCALES; sc++)
		for (int root = 0; root < 12; root++)
			for (float v = -5.f; v <= 5.f; v += 0.0137f) {
				float q = quantise(v, sc, root);
				all = all && std::fabs(q - v) <= 3.01f / 12.f && near(q * 12.f, std::round(q * 12.f), 1e-3f) && quantise(q, sc, root) == q;
			}
	check(all, "every scale and root: lands on a semitone, within three semitones, and stays put when quantised again");
	check(near(quantise(7.f / 12.f, SCALE_MINOR_PENTATONIC, 0), 7.f / 12.f, 1e-5f) &&
	          near(quantise(2.f / 12.f, SCALE_MINOR_PENTATONIC, 0), 3.f / 12.f, 1e-5f),
	      "minor pentatonic keeps G and moves D to D#");
}

static void testVoice() {
	Voice v;
	VoiceInput in;
	in.noise = NOISE_WHITE;
	in.position = 0.59f;
	in.cutoff = 0.776f;
	in.resonance = 0.2766f;
	in.drive = DRIVE_REST;
	std::vector<float> quiet = render(v, in, 0.5f);
	check(peak(quiet) == 0.f, "gate: with a cable in TRIG and no trigger, the voice is silent");
	v.ping();
	std::vector<float> hit = render(v, in, 2.f);
	check(rms(hit, 0, 2400) > 0.2f, "a ping lets sound through");
	check(rms(hit, 24000, 28800) < 0.05f * rms(hit, 0, 2400), "and it dies away");
	check(peak(hit) < 12.f, "at a sensible level");
	check(rms(hit, 90000) < 1e-3f, "to silence");

	// decay
	Voice a, b;
	VoiceInput longer = in;
	longer.decay = 0.9f;
	VoiceInput shorter = in;
	shorter.decay = 0.05f;
	a.ping();
	b.ping();
	std::vector<float> la = render(a, longer, 1.f), sh = render(b, shorter, 1.f);
	check(rms(la, 19200, 24000) > 20.f * (rms(sh, 19200, 24000) + 1e-6f), "DECAY: turned up, it rings far longer");
	check(rms(sh, 4800) < 0.01f, "turned right down it is a short tick");
	check(brightness(la, 3000, SR) > 0.f && brightness(std::vector<float>(la.begin(), la.begin() + 4800), 2000) >
	          brightness(std::vector<float>(la.begin() + 38400, la.end()), 2000),
	      "the gate darkens the sound as it closes");

	// attack
	{
		auto riseTime = [&](float attack) {
			Voice q;
			VoiceInput qin = in;
			qin.attack = attack;
			qin.decay = 1.f;
			q.ping();
			int n = 0;
			while (q.rising && n < 200000) { q.process(qin, SR); n++; }
			return n / SR;
		};
		check(near(riseTime(ATTACK_DEFAULT), 0.003f, 0.0003f), "ATTACK: at its default the gate opens in 3 ms");
		check(near(riseTime(0.f), 0.001f, 0.0002f) && near(riseTime(1.f), 1.f, 0.01f), "its range is 1 ms to 1 second");
		Voice slow;
		VoiceInput sin2 = in;
		sin2.attack = 0.8f;
		slow.ping();
		std::vector<float> swell = render(slow, sin2, 0.3f);
		check(rms(swell, 0, 2400) < 0.3f * rms(swell, 9600, 12000), "turned up, the sound swells in");
	}

	// gate open (nothing in TRIG)
	Voice d;
	VoiceInput open = in;
	open.gateOpen = true;
	open.noise = NOISE_BLACK;
	std::vector<float> drone = render(d, open, 2.f);
	check(rms(drone, 48000) > 0.5f && peak(drone) < 12.f, "nothing in TRIG: the gate stands open and the voice drones");

	// pitch: the sound repeats at the master's pitch whatever the wavetable does
	for (int mode = 0; mode < 2; mode++) {
		for (float volts = -2.f; volts <= 1.01f; volts += 1.f) {
			Voice p;
			VoiceInput pin = open;
			pin.noise = NOISE_WHITE;
			pin.cutoff = 4.f;
			pin.pitch = volts;
			pin.wtRatio = mode == 1;
			pin.wtRatioValue = 2.7f;
			// (no noise in this measurement: silence it by measuring through the average of many cycles)
			std::vector<float> s = render(p, pin, 1.5f);
			std::vector<float> tail(s.begin() + 24000, s.end());
			float want = FREQ_C4 * std::pow(2.f, volts);
			float got = pitchOf(tail, SR, want * 0.7f, want * 1.4f);
			check(near(got, want, want * 0.01f), mode ? "pitch: 1 V/oct in Ratio mode" : "pitch: 1 V/oct in Fixed mode");
		}
	}

	// Fixed and Ratio really differ: in Ratio the waveform keeps its shape across pitch
	{
		auto cycle = [&](bool ratio, float volts) {
			Voice p;
			VoiceInput pin = open;
			pin.noise = NOISE_WHITE;
			pin.cutoff = 6.f; // filter wide open
			pin.pitch = volts;
			pin.wtRatio = ratio;
			pin.wtRatioValue = 3.5f;
			pin.wtPitch = 0.3f;
			// average many cycles to lose the noise; resample each to 64 points
			float hz = FREQ_C4 * std::pow(2.f, volts);
			std::vector<float> s = render(p, pin, 3.f);
			std::vector<double> acc(64, 0.0);
			int n = 0;
			double per = SR / hz;
			for (double start = 48000; start + per < s.size(); start += per * 1.0, n++)
				for (int i = 0; i < 64; i++)
					acc[i] += s[(size_t) (start + per * i / 64.0)];
			std::vector<float> c(64);
			double energy = 0;
			for (int i = 0; i < 64; i++) { c[i] = (float) (acc[i] / n); energy += c[i] * c[i]; }
			for (int i = 0; i < 64; i++) c[i] /= (float) std::sqrt(energy + 1e-12);
			return c;
		};
		auto likeness = [](const std::vector<float>& x, const std::vector<float>& y) {
			double best = -1;
			for (int shift = 0; shift < 64; shift++) {
				double s = 0;
				for (int i = 0; i < 64; i++) s += x[i] * y[(i + shift) % 64];
				best = std::max(best, s);
			}
			return (float) best;
		};
		float ratioSame = likeness(cycle(true, -2.f), cycle(true, -1.f));
		float fixedSame = likeness(cycle(false, -2.f), cycle(false, -1.f));
		check(ratioSame > 0.97f, "Ratio mode: an octave up, the wave keeps its shape");
		check(fixedSame < ratioSame - 0.05f, "Fixed mode: an octave up, the shape changes");
	}

	// wavetable
	check(near(wavetable(0.25f, 0.f), 1.f, 1e-4f) && near(wavetable(0.25f, 1.f / 3.f), 1.f, 1e-4f) &&
	          near(wavetable(0.25f, 2.f / 3.f), -0.5f, 1e-4f) && near(wavetable(0.75f, 1.f), -1.f, 1e-4f),
	      "wavetable: sine, triangle, saw and square at their places");
	check(near(wavetable(0.1f, 0.5f), 0.5f * (0.4f + -0.8f), 1e-4f), "and half-way blends between neighbours");

	// filter
	{
		auto bright = [&](float cutoff, float res, float drive) {
			Voice f;
			VoiceInput fin = open;
			fin.noise = NOISE_WHITE;
			fin.pitch = -2.f;
			fin.cutoff = cutoff;
			fin.resonance = res;
			fin.drive = drive;
			std::vector<float> s = render(f, fin, 1.f);
			return std::vector<float>(s.begin() + 9600, s.end());
		};
		check(brightness(bright(4.f, 0.2f, 0.f), 2000) > 3.f * brightness(bright(-1.f, 0.2f, 0.f), 2000),
		      "CUTOFF: turned up, far more treble gets through");
		check(rms(bright(0.776f, 0.2f, 0.5f)) > 1.2f * rms(bright(0.776f, 0.2f, 0.f)), "drive makes it louder");
		check(peak(bright(0.776f, 0.2f, 1.f)) < 12.f, "but full drive stays in bounds");
		std::vector<float> ring = bright(2.f, 1.f, 0.f);
		check(peak(ring) < 12.f && rms(ring) > 0.3f, "full RESONANCE howls but stays in bounds");
	}

	// noise level
	{
		auto level = [&](float amount) {
			Voice q;
			VoiceInput qin = open;
			qin.noise = NOISE_WHITE;
			qin.noiseLevel = amount;
			qin.cutoff = 6.f;
			qin.pitch = -2.f;
			std::vector<float> s = render(q, qin, 1.f);
			return brightness(std::vector<float>(s.begin() + 9600, s.end()), 6000);
		};
		check(level(1.f) > 1.5f * level(0.f) && level(0.5f) > level(0.f) && level(1.f) > level(0.5f), "NOISE: turned up, more hiss; at zero, none");
	}

	// stereo
	{
		auto both = [&](float spread, float pan, int colour, std::vector<float>& l, std::vector<float>& r, std::vector<float>* mono) {
			Voice st, mo;
			st.noise.rng.seed(5); st.noiseRight.rng.seed(6); mo.noise.rng.seed(5);
			VoiceInput sin3 = open;
			sin3.noise = colour;
			sin3.cutoff = 2.f;
			sin3.pitch = -1.f;
			l.assign(48000, 0.f); r.assign(48000, 0.f);
			if (mono) mono->assign(48000, 0.f);
			for (int i = 0; i < 48000; i++) {
				st.processStereo(sin3, SR, spread, pan, l[i], r[i]);
				if (mono) (*mono)[i] = mo.process(sin3, SR);
			}
		};
		auto alike = [](const std::vector<float>& a, const std::vector<float>& b) {
			double ab = 0, aa = 0, bb = 0;
			for (size_t i = 9600; i < a.size(); i++) { ab += (double) a[i] * b[i]; aa += (double) a[i] * a[i]; bb += (double) b[i] * b[i]; }
			return (float) (ab / std::sqrt(aa * bb + 1e-20));
		};
		std::vector<float> l, r, m;
		both(0.f, 0.f, NOISE_WHITE, l, r, &m);
		check(l == m && r == m, "stereo: with SPREAD at zero both sides are exactly the mono sound");
		both(1.f, 0.f, NOISE_WHITE, l, r, &m);
		float same = alike(l, r);
		check(same < 0.8f, "with SPREAD up, left and right differ");
		check(rms(l, 9600) > 0.5f * rms(m, 9600) && rms(l, 9600) < 2.f * rms(m, 9600) && rms(r, 9600) > 0.5f * rms(m, 9600) &&
		          rms(r, 9600) < 2.f * rms(m, 9600) && peak(l) < 12.f && peak(r) < 12.f,
		      "and each side stays near the mono level");
		std::vector<float> l2, r2;
		both(0.5f, 0.f, NOISE_WHITE, l2, r2, NULL);
		check(alike(l2, r2) > same, "half SPREAD is less wide than full");
		both(0.f, -1.f, NOISE_WHITE, l, r, NULL);
		check(rms(r, 9600) < 0.001f * rms(l, 9600), "a voice placed hard left is silent on the right");
		both(0.f, 0.5f, NOISE_WHITE, l, r, NULL);
		check(rms(r, 9600) > 1.5f * rms(l, 9600), "placed to the right, it is louder there");
	}

	// nothing breaks at the extremes
	{
		bool finite = true;
		float biggest = 0;
		Rng r;
		for (int trial = 0; trial < 60; trial++) {
			Voice e;
			e.noise.rng.seed(1000u + trial);
			VoiceInput ein;
			ein.pitch = r.uniform() * 24.f - 12.f;
			ein.wtRatio = trial & 1;
			ein.wtPitch = r.uniform() * 24.f - 12.f;
			ein.wtRatioValue = r.uniform() * 40.f;
			ein.position = r.uniform() * 3.f - 1.f;
			ein.cutoff = r.uniform() * 30.f - 15.f;
			ein.resonance = r.uniform() * 3.f - 1.f;
			ein.drive = r.uniform() * 3.f - 1.f;
			ein.decay = r.uniform() * 3.f - 1.f;
			ein.noise = trial % NUM_NOISE;
			ein.noiseLevel = r.uniform() * 3.f - 1.f;
			ein.attack = r.uniform() * 3.f - 1.f;
			ein.gateOpen = (trial % 3) == 0;
			float sr = trial % 4 == 0 ? 192000.f : (trial % 4 == 1 ? 11025.f : (trial % 4 == 2 ? 44100.f : 96000.f));
			e.ping();
			float spread = r.uniform() * 3.f - 1.f, pan = r.uniform() * 4.f - 2.f;
			for (int i = 0; i < 20000; i++) {
				float o = 0.f, o2 = 0.f;
				if (trial % 5 < 2)
					o = e.process(ein, sr);
				else
					e.processStereo(ein, sr, spread, pan, o, o2);
				finite = finite && std::isfinite(o) && std::isfinite(o2);
				biggest = std::max(biggest, std::max(std::fabs(o), std::fabs(o2)));
			}
		}
		check(finite, "extremes: wild settings at four sample rates never give a broken number");
		check(biggest < 15.f, "nor an output beyond +-15 V");
		Voice n;
		VoiceInput bad;
		bad.pitch = NAN;
		bad.cutoff = INFINITY;
		n.ping();
		bool ok = true;
		for (int i = 0; i < 1000; i++) ok = ok && std::isfinite(n.process(bad, SR));
		check(ok, "a broken voltage at an input gives silence, not a broken output");
	}
}

static void testNoise() {
	for (int c = 0; c < NUM_NOISE; c++) {
		NoiseSource n;
		n.rng.seed(77u + c);
		std::vector<float> x(480000);
		for (float& v : x) v = n.next(c, SR);
		float level = rms(x), p = peak(x);
		double mean = 0;
		for (float v : x) mean += v;
		mean /= x.size();
		char what[80];
		std::snprintf(what, sizeof(what), "noise: %s is at level (%.2f V RMS, peak %.1f)", noiseName(c), level, p);
		check(level > 2.4f && level < 4.8f && p <= 25.f && std::fabs(mean) < 0.6f, what);
	}
	auto tilt = [](int c) {
		NoiseSource n;
		std::vector<float> x(240000);
		for (float& v : x) v = n.next(c, SR);
		return brightness(x, 3000);
	};
	check(tilt(NOISE_RED) < tilt(NOISE_PINK) && tilt(NOISE_PINK) < tilt(NOISE_WHITE) && tilt(NOISE_WHITE) < tilt(NOISE_BLUE) &&
	          tilt(NOISE_BLUE) < tilt(NOISE_VIOLET),
	      "from dark to bright: red, pink, white, blue, violet");
	NoiseSource k;
	bool inside = true;
	for (int i = 0; i < 100000; i++) { float v = k.next(NOISE_BLACK, SR); inside = inside && v >= -5.f && v <= 5.f; }
	check(inside, "black stays within +-5 V");
}

// Cycles per second of one LFO over a stretch of time, by counting upward crossings of the middle.
static float lfoRate(Lfos& l, int which, const int speed[3], bool sync, bool connected, float clockHz, float seconds,
                     float warmUp = 0.f) {
	float dt = 1.f / SR;
	int crossings = 0;
	bool armed = false;
	double firstAt = -1, lastAt = -1;
	for (long i = 0; i < (long) ((seconds + warmUp) * SR); i++) {
		double t = (double) i / SR;
		float clock = clockHz > 0 && std::fmod(t * clockHz, 1.0) < 0.5 ? 10.f : 0.f;
		l.process(dt, speed, sync, connected, clock);
		if (t < warmUp)
			continue;
		float v = l.value[which];
		if (v < 0.3f)
			armed = true;
		else if (armed && v > 0.7f) {
			armed = false;
			if (firstAt < 0) firstAt = t;
			else crossings++;
			lastAt = t;
		}
	}
	return crossings > 0 ? (float) (crossings / (lastAt - firstAt)) : 0.f;
}

static void testLfos() {
	bool freeOk = true, range = true;
	for (int sp = 0; sp < 3; sp++) {
		int speed[3] = {sp, sp, sp};
		for (int i = 0; i < 3; i++) {
			Lfos l;
			float got = lfoRate(l, i, speed, false, false, 0, 3.f / LFO_FREE_HZ[i][sp] + 1.f);
			freeOk = freeOk && near(got, LFO_FREE_HZ[i][sp], 0.01f * LFO_FREE_HZ[i][sp]);
			range = range && l.value[i] >= 0.f && l.value[i] <= 1.f;
		}
	}
	check(freeOk, "LFOs: free-running, each runs at its listed rate on Slow, Medium and Fast");
	check(range, "and stays between 0 and 1");
	{
		Lfos l;
		int speed[3] = {LFO_FAST, LFO_FAST, LFO_FAST};
		float lo = 1, hi = 0;
		for (int i = 0; i < 48000; i++) { l.process(1.f / SR, speed, false, false, 0); lo = std::min(lo, l.value[1]); hi = std::max(hi, l.value[1]); }
		check(lo < 0.01f && hi > 0.99f, "each swings the whole way");
	}
	{
		Lfos l;
		int speed[3] = {LFO_OFF, LFO_FAST, LFO_OFF};
		float most0 = 0, most2 = 0, most1 = 0;
		for (int i = 0; i < 48000; i++) {
			l.process(1.f / SR, speed, true, true, (i / 6000) % 2 ? 10.f : 0.f);
			most0 = std::max(most0, l.value[0]); most1 = std::max(most1, l.value[1]); most2 = std::max(most2, l.value[2]);
		}
		check(most0 == 0.f && most2 == 0.f && most1 > 0.9f, "Off: that LFO adds nothing, free or synced, and the others carry on");
		int on[3] = {LFO_FAST, LFO_FAST, LFO_FAST};
		l.process(1.f / SR, on, false, false, 0.f);
		check(l.value[0] < 0.01f && l.value[2] < 0.01f, "switched back on, it starts from the bottom with no jump");
	}
	// synced: a 2 Hz clock
	bool syncOk = true;
	for (int sp = 0; sp < 3; sp++) {
		int speed[3] = {sp, sp, sp};
		for (int i = 0; i < 3; i++) {
			Lfos l;
			float want = 2.f * LFO_SYNC_RATIO[i][sp];
			float got = lfoRate(l, i, speed, true, true, 2.f, 4.f / want + 2.f, 2.f);
			if (!near(got, want, 0.02f * want)) { syncOk = false; std::printf("   lfo %d speed %d: wanted %.4f got %.4f\n", i, sp, want, got); }
		}
	}
	check(syncOk, "SYNC: with a clock, each runs at its listed number of cycles per pulse");
	{
		Lfos l;
		int speed[3] = {LFO_MEDIUM, LFO_MEDIUM, LFO_MEDIUM};
		check(near(lfoRate(l, 1, speed, true, true, 0, 4.f), LFO_FREE_HZ[1][1], 0.03f), "SYNC on but the clock silent: the free rate is used");
		Lfos m;
		check(near(lfoRate(m, 1, speed, false, true, 2.f, 6.f), LFO_FREE_HZ[1][1], 0.03f), "SYNC off: a clock is ignored");
		Lfos n;
		check(near(lfoRate(n, 1, speed, true, false, 2.f, 6.f), LFO_FREE_HZ[1][1], 0.03f), "nothing in CLOCK: the free rate is used");
		// the clock stops: back to free after a few missed pulses
		Lfos s;
		lfoRate(s, 1, speed, true, true, 4.f, 3.f);
		check(s.locked, "(it was following the clock)");
		float after = lfoRate(s, 1, speed, true, true, 0, 6.f, 2.f);
		check(!s.locked && near(after, LFO_FREE_HZ[1][1], 0.1f), "the clock stops: it carries on at the free rate");
		// tempo change is followed
		Lfos c;
		lfoRate(c, 1, speed, true, true, 2.f, 3.f);
		check(near(lfoRate(c, 1, speed, true, true, 5.f, 4.f, 1.f), 5.f, 0.15f), "the clock speeds up: it follows");
	}
}

int main() {
	testQuantiser();
	testNoise();
	testLfos();
	testVoice();
	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
