// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Echoes.hpp"
#include <algorithm>
#include <cmath>

namespace eft {

static const double PI = 3.14159265358979323846;

const float WINDOWS[NUM_WINDOWS] = {0.02f, 0.04f, 0.08f};
const char* windowName(int window) {
	static const char* const names[NUM_WINDOWS] = {"Short", "Middling", "Long"};
	return window >= 0 && window < NUM_WINDOWS ? names[window] : "";
}

const float RATIOS[NUM_RATIOS] = {0.25f, 1.f / 3.f, 0.5f, 2.f / 3.f, 0.75f, 1.f, 1.5f, 2.f, 3.f, 4.f};
const char* ratioName(int ratio) {
	static const char* const names[NUM_RATIOS] = {"1/4", "1/3", "1/2", "2/3", "3/4", "1", "3/2", "2", "3", "4"};
	return ratio >= 0 && ratio < NUM_RATIOS ? names[ratio] : "";
}

static inline float clampf(float x, float lo, float hi) { return x > lo ? (x < hi ? x : hi) : lo; } // not a number comes out as lo
static inline float tidy(float x) { return std::isfinite(x) ? (x > 50.f ? 50.f : (x < -50.f ? -50.f : x)) : 0.f; }
static inline float toward(float x, float to, float step) { return to > x ? std::min(to, x + step) : std::max(to, x - step); }

int ratioAt(float knob) { return (int) std::floor(clampf(knob, 0.f, 1.f) * (float) (NUM_RATIOS - 1) + 0.5f); }
float timeSeconds(float knob) { return TIME_LEAST * std::pow(TIME_MOST / TIME_LEAST, clampf(knob, 0.f, 1.f)); }
float waitSeconds(float knob) { return 0.05f * std::pow(40.f, clampf(knob, 0.f, 1.f)); }

float limit(float x) {
	const float a = std::fabs(x);
	if (a <= KNEE)
		return x;
	const float over = (TOP - KNEE) * std::tanh((a - KNEE) / (TOP - KNEE));
	return x < 0.f ? -(KNEE + over) : KNEE + over;
}

void Low2::set(double ofRate, double q) {
	if (!(ofRate > 0.0005))
		ofRate = 0.0005;
	else if (ofRate > 0.47)
		ofRate = 0.47;
	const double w = 2.0 * PI * ofRate, cs = std::cos(w), alpha = std::sin(w) / (2.0 * q), a0 = 1.0 + alpha;
	b0 = b2 = (float) (0.5 * (1.0 - cs) / a0);
	b1 = (float) ((1.0 - cs) / a0);
	a1 = (float) (-2.0 * cs / a0);
	a2 = (float) ((1.0 - alpha) / a0);
}

Echoes::Echoes() {
	for (int k = 0; k < ECHOES; k++)
		panL[k] = panR[k] = 1.f;
	for (int i = 0; i < NUM_WINDOWS; i++)
		windowSamples[i] = 0.0;
}

void Echoes::setRate(float sampleRate) {
	if (!(sampleRate >= 1000.f))
		sampleRate = 48000.f;
	if (ready && sampleRate == rate)
		return;
	rate = sampleRate;
	// an echo played backwards reads up to twice its gap back
	const double most = 2.0 * (double) GAP_MOST + 0.2;
	stage[0].line.resize((int) ((most + (double) KEEP_SECONDS) * (double) rate));
	for (int k = 1; k < ECHOES; k++)
		stage[k].line.resize((int) (most * (double) rate));
	const double sr = rate;
	for (int i = 0; i < NUM_WINDOWS; i++)
		windowSamples[i] = (double) WINDOWS[i] * sr;
	keepSamples = (double) KEEP_SECONDS * sr;
	slide = 1.0 - std::exp(-1.0 / (0.1 * sr));
	fadeSamples = (double) FADE * sr;
	stillSamples = (double) STILL * sr;
	fadeStep = (float) (1.0 / ((double) FADE * sr));
	turnStep = (float) (1.0 / (0.005 * sr));
	envDecay = (float) std::exp(-1.0 / (0.02 * sr));
	dcK = (float) (1.0 - std::exp(-2.0 * PI * 5.0 / sr));
	ready = true;
	reset();
}

void Echoes::reset() {
	for (int k = 0; k < ECHOES; k++) {
		Stage& s = stage[k];
		s.line.clear();
		s.phase = 0.5;
		s.off[0] = s.off[1] = 0.0;
		s.alike = 0.5f;
		s.lead = 0.0;
		s.ratio = 1.f;
		s.turn = s.turnTo = 1.f;
		s.guard[0].clear();
		s.guard[1].clear();
		s.guardMix = s.guardTo = 0.f;
		s.guardFor = -1.f;
		s.chirp.clear();
		s.chirp.set(0.f, rate);
		s.chirpMix = s.chirpTo = 0.f;
		s.turner.clear();
		s.dark = s.thin = s.dull = 0.f;
		s.out = Mark();
		s.env = 0.f;
		s.open.clear();
		s.pitch = 0.f;
	}
	supply.reset();
	fresh = true;
	count = 0;
	note = 0.f;
	sounding.clear();
	quiet = 1e9;
	held = skipping = false;
	speak = hush = 1.f;
	behind = clear = 0.0;
	send = roundLow = 0.f;
	sinceBeat = 0.0;
	period = 0.f;
	haveBeat = false;
}

// ---------------------------------------------------------------- every BLOCK

void Echoes::slow(const Controls& c) {
	const double sr = rate;
	// the key, with nothing in it that is not a key
	key = c.key;
	key.by = key.by < 0 || key.by >= NUM_BY ? SEMITONES : key.by;
	key.scale = key.scale < 0 ? 0 : (key.scale >= NUM_SCALES ? NUM_SCALES - 1 : key.scale);
	key.chord = key.chord < 0 ? 0 : (key.chord >= numChords() ? numChords() - 1 : key.chord);
	key.root = ((key.root % 12) + 12) % 12;
	key.past = key.past < 0 || key.past >= NUM_PAST ? PAST_ON : key.past;
	if (!std::isfinite(key.step))
		key.step = 0.f;
	ladder.set(key);

	// the gaps: each is the one before times a ratio
	const float lean = clampf(c.lean, -1.f, 1.f);
	const float semis = c.tied && key.by != HZ ? clampf(ladder.about(key), -48.f, 48.f) : 12.f;
	const double each = std::pow(2.0, (double) (-lean * semis / 12.f));
	double g = clampf(c.time, GAP_LEAST, GAP_MOST);
	for (int k = 0; k < ECHOES; k++) {
		stage[k].gapTo = g * sr;
		if (fresh)
			stage[k].gap = stage[k].gapTo;
		g = std::max((double) GAP_LEAST, std::min((double) GAP_MOST, g * each));
	}
	fresh = false;
	waitSamples = (double) clampf(c.gap, 0.01f, 10.f) * sr;

	// the supply
	const float d = supply.droop();
	droopSemis = SAG_SEMIS * d;
	level = clampf(c.repeats, 0.f, REPEATS_MOST) * std::pow(10.f, -SAG_DB * d / 20.f);
	const double top = std::min(20000.0, 0.45 * sr);
	dullK = d > 0.f ? (float) (1.0 - std::exp(-2.0 * PI * top * std::pow((double) SAG_HZ / top, (double) d) / sr)) : 0.f;

	// TONE
	const float tone = clampf(c.tone, -1.f, 1.f);
	const float much = (std::fabs(tone) - 0.02f) / 0.98f;
	darkK = tone < -0.02f ? (float) (1.0 - std::exp(-2.0 * PI * top * std::pow((double) TONE_HZ / top, (double) much) / sr)) : 0.f;
	thinK = tone > 0.02f ? (float) (1.0 - std::exp(-2.0 * PI * 20.0 * std::pow((double) TONE_HZ / 20.0, (double) much) / sr)) : 0.f;

	// CHIRP
	const float chirp = clampf(c.chirp, -1.f, 1.f);
	const float smear = std::fabs(chirp) <= 0.02f ? 0.f : (chirp > 0.f ? 1.f : -1.f) * (std::fabs(chirp) - 0.02f) / 0.98f;
	const int way = smear > 0.f ? 1 : (smear < 0.f ? -1 : 0);

	// where the echoes sit, and the mix
	const float walk = clampf(c.walk, -1.f, 1.f);
	for (int k = 0; k < ECHOES; k++) {
		const float p = walk >= 0.f ? walk * (-1.f + 2.f * (float) k / (float) (ECHOES - 1)) : -walk * (k % 2 == 0 ? -1.f : 1.f);
		panL[k] = p <= 0.f ? 1.f : 1.f - p;
		panR[k] = p >= 0.f ? 1.f : 1.f + p;
	}
	const float mix = clampf(c.mix, 0.f, 1.f);
	dry = mix <= 0.5f ? 1.f : 2.f * (1.f - mix);
	wet = mix >= 0.5f ? 1.f : 2.f * mix;

	const bool hz = key.by == HZ;
	const int window = c.window < 0 ? 0 : (c.window >= NUM_WINDOWS ? NUM_WINDOWS - 1 : c.window);
	for (int k = 0; k < ECHOES; k++) {
		Stage& s = stage[k];
		// a change in how it reads is made while it is turned down
		if (c.flip != s.flip || hz != s.hz || window != s.window) {
			s.turnTo = 0.f;
			if (s.turn <= 0.f) {
				s.flip = c.flip;
				s.hz = hz;
				s.window = window;
				s.phase = 0.5;
				s.off[0] = s.off[1] = 0.0;
				s.turner.clear();
				s.turnTo = 1.f;
			}
		}
		else
			s.turnTo = 1.f;

		// the chirp: out of the path before it goes the other way
		if (way != s.chirp.way && s.chirpMix > 0.f)
			s.chirpTo = 0.f;
		else {
			s.chirp.set(smear, rate);
			s.chirpTo = way != 0 ? 1.f : 0.f;
		}

		// the note that goes with what the heads are reading, and the step from it
		const Mark& at = s.line.mark(s.lead + (k == 0 ? behind : 0.0));
		const float to = ladder.next(at.note, at.origin, key);
		const float move = clampf((to - at.note) * 12.f - droopSemis, -SHIFT_MOST, SHIFT_MOST);
		s.ratio = std::fabs(move) < 1e-4f ? 1.f : std::pow(2.f, move / 12.f);
		s.hzStep = hz ? (double) clampf(key.step, -2000.f, 2000.f) / sr : 0.0;
		s.out.note = to;
		s.out.origin = at.origin;
		s.out.flat = at.flat + droopSemis / 12.f;
		s.out.gate = (at.gate & SOUNDING) ? (SOUNDING | KEEP) : 0;

		// read faster than it was written, a sound must have nothing over what can be read back
		s.guardTo = clampf((s.ratio - 1.f) / 0.06f, 0.f, 1.f);
		if (s.guardTo > 0.f && std::fabs(s.ratio - s.guardFor) > 0.005f * s.ratio) {
			s.guardFor = s.ratio;
			s.guard[0].set(0.45 / (double) s.ratio, 0.5412);
			s.guard[1].set(0.45 / (double) s.ratio, 1.3066);
		}
	}
}

// ---------------------------------------------------------------- one echo

double Echoes::fit(const Stage& s, double other, double fresh, double span, float& alike) const {
	alike = 0.5f; // not known
	const Line& l = s.line;
	const int coarse = std::max(1, (int) (rate / 12000.f + 0.5f));
	const int reach = (int) std::min((double) FIT_REACH * (double) rate, 0.2 * span);
	const int a = (int) (other + 0.5), b = (int) (fresh + 0.5);
	// what each is about to read is on the newer side of where it is
	const int over = std::min((int) ((double) FIT_OVER * (double) rate), std::min(a, b - reach) - 4);
	if (reach < coarse || over < 8 * coarse || a >= l.size - 4 || b + reach >= l.size - 4)
		return 0.0;
	const auto score = [&](int d, int every) {
		double c = 0.0, e = 0.0;
		for (int i = 0; i < over; i += every) {
			const float x = l.at(a - i), y = l.at(b + d - i);
			c += (double) x * y;
			e += (double) y * y;
		}
		return c > 0.0 ? c / std::sqrt(e + 1e-12) : 0.0;
	};
	// as it would be with no move at all, first: anything else has to be better
	double best = score(0, coarse);
	int bestAt = 0;
	for (int d = -reach; d <= reach; d += coarse) {
		if (d == 0)
			continue;
		const double sc = score(d, coarse);
		if (sc > best * 1.0001 + 1e-9) {
			best = sc;
			bestAt = d;
		}
	}
	// and closer, about the best of those
	int fine = coarse;
	if (coarse > 1) {
		fine = std::max(1, coarse / 2);
		const int middle = bestAt;
		best = score(middle, fine);
		for (int d = std::max(-reach, middle - coarse + 1); d <= std::min(reach, middle + coarse - 1); d++) {
			if (d == middle)
				continue;
			const double sc = score(d, fine);
			if (sc > best * 1.0001 + 1e-9) {
				best = sc;
				bestAt = d;
			}
		}
	}
	double mine = 0.0;
	for (int i = 0; i < over; i += fine)
		mine += (double) l.at(a - i) * l.at(a - i);
	alike = mine > 1e-9 ? clampf((float) (best / std::sqrt(mine)), 0.f, 1.f) : 0.5f;
	return (double) bestAt;
}

float Echoes::run(int k, float x, const Mark& in, bool reading) {
	Stage& s = stage[k];

	// the way in
	if (s.guardMix > 0.f || s.guardTo > 0.f) {
		if (s.guardMix <= 0.f) {
			s.guard[0].clear();
			s.guard[1].clear();
		}
		s.guardMix = toward(s.guardMix, s.guardTo, turnStep);
		const float f = s.guard[1].process(s.guard[0].process(x));
		x += s.guardMix * (f - x);
	}
	s.line.write(x, in);
	if (!reading)
		return 0.f;

	// the gap slides to where it is going, and the pitch bends as it does
	double move = (s.gapTo - s.gap) * slide;
	if (move > 0.9)
		move = 0.9;
	else if (move < -3.0)
		move = -3.0;
	s.gap += move;

	// Two heads, half a turn apart, each going over `span` of the line and
	// faded as it comes to the end of it. Read forwards they are both heard,
	// crossing; read backwards one is heard and the other only covers its join.
	const double extra = k == 0 ? behind : 0.0;
	const double span = s.flip ? 2.0 * s.gap : std::min(windowSamples[s.window], 0.5 * s.gap);
	const double base = std::max(2.0, s.gap - 0.5 * span);
	const double r = s.ratio;
	const double was = s.phase;
	double edge = 0.5;
	int begun = -1; // the head that has come round and starts again
	if (s.flip) {
		s.phase += (1.0 + r) / span;
		edge = std::max(0.02, std::min(0.5, fadeSamples * (1.0 + r) / span));
	}
	else if (r == 1.0) {
		// nothing to move: the first head comes to rest in the middle, where it is the sound as it went in
		const double park = 1.0 / (double) rate;
		const double to = 0.5 - s.phase;
		s.phase += to > park ? park : (to < -park ? -park : to);
		s.off[0] = s.off[0] > 0.02 ? s.off[0] - 0.02 : (s.off[0] < -0.02 ? s.off[0] + 0.02 : 0.0);
	}
	else {
		s.phase += (1.0 - r) / span;
		if (s.phase < 0.0 || s.phase >= 1.0)
			begun = 0;
		else if ((was < 0.5) != (s.phase < 0.5))
			begun = 1;
	}
	s.phase -= std::floor(s.phase);
	double other = s.phase + 0.5;
	if (other >= 1.0)
		other -= 1.0;
	if (begun >= 0) {
		// It starts where what it will read is most like what the other is
		// reading, so that where they cross they agree and a held note stays
		// one note.
		const double mine = base + span * (begun == 0 ? s.phase : other), its = base + span * (begun == 0 ? other : s.phase) + s.off[1 - begun];
		s.off[begun] = fit(s, its + extra, mine + extra, span, s.alike);
	}
	float t = (float) (std::min(s.phase, 1.0 - s.phase) / edge);
	if (t > 1.f)
		t = 1.f;
	float ga = t * t * (3.f - 2.f * t), gb = 1.f - ga;
	if (ga < 1.f) {
		// Two sounds that agree add to one at these shares; two that do not
		// come out quieter, by as much as they differ. So the shares are
		// raised by how unlike the heads' sounds were when they were matched.
		const float alike = s.flip ? 0.f : s.alike;
		const float scale = 1.f / std::sqrt(ga * ga + gb * gb + 2.f * alike * ga * gb);
		ga *= scale;
		gb *= scale;
	}
	const double da = base + span * s.phase + s.off[0], db = base + span * other + s.off[1];
	float y = 0.f;
	if (ga > 0.f)
		y += ga * s.line.read(da + extra);
	if (gb > 0.f)
		y += gb * s.line.read(db + extra);
	s.lead = ga >= gb ? da : db;

	// by Hz
	if (s.hz)
		y = s.turner.process(y, s.hzStep);

	// the smear
	if (s.chirpMix > 0.f || s.chirpTo > 0.f) {
		s.chirpMix = toward(s.chirpMix, s.chirpTo, fadeStep);
		const float q = s.chirp.process(y);
		y += s.chirpMix * (q - y);
	}

	// TONE, and what an empty supply does
	if (darkK > 0.f) {
		s.dark += darkK * (y - s.dark);
		y = s.dark;
	}
	else
		s.dark = y;
	if (thinK > 0.f) {
		s.thin += thinK * (y - s.thin);
		y -= s.thin;
	}
	else
		s.thin = 0.f;
	if (dullK > 0.f) {
		s.dull += dullK * (y - s.dull);
		y = s.dull;
	}
	else
		s.dull = y;

	y = limit(y * level);
	if (!std::isfinite(y)) {
		// something went wrong inside: start this echo again from nothing
		y = 0.f;
		s.line.clear();
		s.chirp.clear();
		s.turner.clear();
		s.guard[0].clear();
		s.guard[1].clear();
		s.dark = s.thin = s.dull = 0.f;
	}
	y *= s.turn;
	s.turn = toward(s.turn, s.turnTo, turnStep);
	return y;
}

// ---------------------------------------------------------------- a sample

void Echoes::process(const Controls& c, const Input& in, Output& o) {
	o = Output();
	if (!ready)
		return;
	if (count == 0)
		slow(c);
	if (++count >= BLOCK)
		count = 0;
	const double sr = rate;

	// the clock
	if (c.clocked) {
		sinceBeat += 1.0;
		if (in.beat) {
			if (haveBeat && sinceBeat > 0.001 * sr && sinceBeat < 10.0 * sr)
				period = (float) (sinceBeat / sr);
			haveBeat = true;
			sinceBeat = 0.0;
		}
		else if (sinceBeat > 10.0 * sr)
			haveBeat = false;
	}
	else {
		haveBeat = false;
		period = 0.f;
		sinceBeat = 0.0;
	}

	// the sound coming in, and whether there is any
	const float l = tidy(in.left), r = tidy(in.right);
	const float mono = 0.5f * (l + r);
	const float size = std::max(std::fabs(l), std::fabs(r));
	if (size > OPEN)
		note = clampf(tidy(in.voct), -10.f, 10.f); // the note is taken while there is sound to take it for
	const bool sound = sounding.step(size, OPEN, stillSamples);
	if (sound)
		quiet = 0.0;
	else if (quiet < 1e9)
		quiet += 1.0;
	const bool phrase = quiet < waitSamples;

	// WAIT: held while sound comes in (or the gate says so), let go when it has stopped, on a beat if there is a clock
	if (in.hold || (c.wait && phrase))
		held = true;
	else if (held) {
		const double late = (period > 0.f ? 2.5 * (double) period : 2.0) * sr;
		if (!c.clocked || in.beat || sinceBeat > late)
			held = false;
	}
	speak = toward(speak, held ? 0.f : 1.f, fadeStep);
	const bool frozen = held && speak <= 0.f;

	// How far behind the first echo is. While it is held it falls behind; once
	// let go it plays what it kept, and a silence longer than its gap is gone
	// through fast, so that it catches up.
	Line& first = stage[0].line;
	const bool waits = c.wait || c.holdPatched;
	if (frozen) {
		if (behind < keepSamples)
			behind += 1.0; // at the most it keeps, the oldest is lost
	}
	else if (!skipping) {
		if (first.mark(behind).gate & KEEP)
			clear = 0.0;
		else if (clear < 1e9)
			clear += 1.0;
		if (behind > 0.0 && !held && (!waits || clear >= stage[0].gap))
			skipping = true;
	}
	if (skipping) {
		if (held)
			skipping = false;
		else if (hush <= 0.f) {
			if (!waits) {
				// nothing waits any more: what was kept is let go of
				behind = 0.0;
				skipping = false;
				clear = 0.0;
			}
			else {
				behind -= (double) (SKIP - 1);
				if (behind <= 0.0) {
					behind = 0.0;
					skipping = false;
				}
				else if (first.mark(behind).gate & KEEP) {
					skipping = false;
					clear = 0.0;
				}
			}
		}
	}
	hush = toward(hush, skipping ? 0.f : 1.f, fadeStep);

	// what goes in at the first echo: the sound, and what comes round
	float back = c.returned ? tidy(in.back) : send;
	roundLow += dcK * (back - roundLow);
	back -= roundLow;
	float x = mono + (c.round ? back : 0.f);
	Mark m;
	const Mark& lap = stage[ECHOES - 1].out;
	if (sound) {
		m.note = m.origin = note;
		m.gate = SOUNDING | KEEP;
	}
	else if (c.round && !frozen && stage[ECHOES - 1].open.on && (lap.gate & SOUNDING)) {
		m = lap;
		m.gate = SOUNDING | KEEP;
	}
	else {
		m.note = m.origin = note;
		m.gate = phrase ? KEEP : 0;
	}

	float wetL = 0.f, wetR = 0.f, allL = 0.f, allR = 0.f;
	for (int k = 0; k < ECHOES; k++) {
		Stage& s = stage[k];
		float y = 0.f;
		if (!(frozen && k > 0)) {
			y = run(k, x, m, !frozen) * speak;
			if (k == 0)
				y *= hush;
		}
		// its gate and its note
		const float a = std::fabs(y);
		s.env = a > s.env ? a : s.env * envDecay;
		const bool open = s.open.step(a, 0.5f * OPEN, stillSamples);
		const bool gate = (s.out.gate & SOUNDING) && open && !frozen && (k > 0 || hush > 0.5f);
		if (gate)
			s.pitch = s.out.note - s.out.flat;
		o.echo[k] = y;
		o.gate[k] = gate;
		o.pitch[k] = s.pitch;
		allL += y * panL[k];
		allR += y * panR[k];
		if (!c.lift[k]) {
			wetL += y * panL[k];
			wetR += y * panR[k];
		}
		m = s.out;
		if (!gate)
			m.gate = 0;
		x = y;
	}
	send = x;
	o.send = send;
	o.left = l * dry + wetL * wet;
	o.right = r * dry + wetR * wet;

	if (c.listening)
		supply.process(tidy(in.mixLeft), tidy(in.mixRight), c.sag, c.recover, rate);
	else
		supply.process(l + allL, r + allR, c.sag, c.recover, rate);
	o.supply = supply.supply();
	o.waiting = held;
}

} // namespace eft
