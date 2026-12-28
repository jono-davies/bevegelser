// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Player.hpp"
#include <algorithm>
#include <cmath>

namespace tid {

namespace {

const double EPS = 1e-7;            // seconds: two times this near are the same sample
const double LOG2_WANDER = 0.26303; // a fifth faster
const double LOG2_LEAN = 0.32193;   // a quarter faster
const double LOG2_SHAPE = 0.37851;  // a last beat three tenths longer
const double LOW = 0.0005;          // a pulse is down this long before the next of its jack

inline double clampd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }

uint32_t hash(uint32_t x) {
	x ^= x >> 16;
	x *= 0x7feb352dU;
	x ^= x >> 15;
	x *= 0x846ca68bU;
	x ^= x >> 16;
	return x;
}

} // namespace

double tempoOf(float knob) { return 20.0 * std::pow(15.0, clampd(knob, 0.0, 1.0)); }
float knobOfTempo(double tempo) { return (float) clampd(std::log(clampd(tempo, 20.0, 300.0) / 20.0) / std::log(15.0), 0.0, 1.0); }

Player::Player() {}

void Player::setRate(double r) {
	if (!(r > 0.0) || r == rate)
		return;
	rate = r;
	frame = (long) std::floor(now * rate + 0.5);
}

double Player::followGain(float knob) {
	const double f = clampd(knob, 0.0, 1.0);
	// deaf, to on the click at five sixths of the knob, and past that it overshoots
	return f <= 5.0 / 6.0 ? 1.2 * f : 1.0 + (f - 5.0 / 6.0) * 3.6;
}

double Player::swingAt(float knob, double tempo, bool eases) {
	double s = 0.5 + 0.25 * clampd(knob, 0.0, 1.0);
	if (eases)
		s = 0.5 + (s - 0.5) * clampd((300.0 - tempo) / 180.0, 0.0, 1.5);
	return clampd(s, 0.5, 7.0 / 9.0); // never longer than three and a half to one
}

double Player::uniform() {
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return (double) (rng >> 8) / 16777216.0;
}
double Player::tri() { return uniform() + uniform() - 1.0; }
double Player::gauss() { return (uniform() + uniform() + uniform() + uniform() - 2.0) * 1.7320508; }

void Player::seed(const Controls& c) {
	const uint32_t s = c.newTake ? hash(c.take ^ 0x51ed270bU) : hash(0x9e3779b9U * (uint32_t) (clampd(c.player, 0, PLAYERS - 1) + 1));
	rng = s ? s : 0x1234567U;
	// a player's habits: how each stroke of its hand leans, and how long its tempo remembers
	for (int k = 0; k < 6; k++)
		habit[k] = 2.0 * uniform() - 1.0;
	memory = 1.0 / (16.0 + 32.0 * uniform());
}

double Player::clickAt(long n) const {
	if (source == INTERNAL && n > clickIndex)
		return nextClick + (double) (n - clickIndex - 1) * clickPeriod;
	return clickBeatTime + (double) (n - clickIndex) * clickPeriod;
}

double Player::length(const Controls& c, int o, double period) const {
	if (c.pulseLength == 1)
		return 0.005;
	if (c.pulseLength != 2)
		return 0.001;
	static const double STEP[OUTS] = {1.0, 1.0, 0.5, 1.0 / 3.0, 0.25};
	return 0.5 * period * STEP[o] * (o == BAR ? (double) clampd(c.beats, 1, 16) : 1.0);
}

double Player::stallAfter(const Controls& c) const { return 2.5 * extPeriod / clampd(c.pulses, 1, 24) + 0.002; }

// How much slower this beat of the phrase is, in octaves of tempo: it eases
// through the second half toward the end, and is a little quicker before, so
// that a phrase is about as long as it would have been.
double Player::shapeAt(const Controls& c) const {
	const int n = (int) clampd(c.phrase, 1, 64) * (int) clampd(c.beats, 1, 16);
	if (c.shape <= 0.f || n < 2)
		return 0.0;
	double mean = 0.0, mine = 0.0;
	for (int k = 0; k < n; k++) {
		const double u = (double) (k + 1) / (double) n;
		const double g = u > 0.5 ? (u - 0.5) * (u - 0.5) * 4.0 : 0.0;
		mean += g;
		if (k == phraseBeat % n)
			mine = g;
	}
	mean /= (double) n;
	return -LOG2_SHAPE * clampd(c.shape, 0.0, 1.0) * (mine - mean) / (1.0 - mean);
}

void Player::pushMark(float off, float ratio, bool bar) {
	Mark& m = markRing[markHead];
	m.off = off;
	m.ratio = ratio;
	m.bar = bar;
	markHead = (markHead + 1) % MARKS;
	markCount = std::min(markCount + 1, MARKS);
}

void Player::halt(State to) {
	state = to;
	eventCount = 0;
	for (int o = 0; o < OUTS; o++)
		offTime[o] = -1.0;
	clickOff = -1.0;
	tempoVolts = offVolts = 0.f;
	if (to == STOPPED)
		resetOff = -1.0;
}

void Player::fireClick(const Controls& c) {
	clickOff = now + (c.pulseLength == 2 ? 0.5 * clickPeriod : (c.pulseLength == 1 ? 0.005 : 0.001));
}

void Player::fire(const Event& e) {
	for (int o = 0; o < OUTS; o++)
		if (e.mask & (1 << o)) {
			firedCount[o]++;
			offTime[o] = std::max(e.off[o], now + 1.5 / rate);
		}
	if (e.beat) {
		lastOff = e.fell;
		offVolts = (float) clampd(10.0 * e.fell, -5.0, 5.0);
		played++;
		if (e.bar)
			bars++;
		shownBeat = e.barPos;
		shownPhraseBeat = e.phrasePos;
		pushMark(e.fell, e.ratio, e.bar);
	}
}

void Player::add(const Controls& c, double time, uint8_t mask, double period, bool beat, bool bar, float fell, float ratio) {
	if (eventCount >= EVENTS)
		return;
	Event& e = events[eventCount++];
	e.time = time;
	e.mask = mask;
	e.beat = beat;
	e.bar = bar;
	e.fell = fell;
	e.ratio = ratio;
	e.barPos = barBeat;
	e.phrasePos = phraseBeat;
	for (int o = 0; o < OUTS; o++) {
		e.off[o] = time + length(c, o, period);
		if (!(mask & (1 << o)))
			continue;
		// whatever of this jack's comes before it is down in time for it
		offTime[o] = std::min(offTime[o], time - LOW);
		for (int i = 0; i < eventCount - 1; i++)
			if ((events[i].mask & (1 << o)) && events[i].time < time)
				events[i].off[o] = std::min(events[i].off[o], time - LOW);
	}
}

void Player::advanceCounters(const Controls& c) {
	const int beats = (int) clampd(c.beats, 1, 16);
	if (++barBeat >= beats)
		barBeat = 0;
	if (++phraseBeat >= beats * (int) clampd(c.phrase, 1, 64))
		phraseBeat = 0;
}

// The beat `index` falls now, on the click: at the start, and when it finds the click again.
void Player::strikeNow(const Controls& c) {
	Event e;
	e.time = now;
	e.mask = (uint8_t) ((1 << BEAT) | (1 << EIGHTH) | (1 << TRIPLET) | (1 << SIXTEENTH) | (barBeat == 0 ? (1 << BAR) : 0));
	e.beat = true;
	e.bar = barBeat == 0;
	e.barPos = barBeat;
	e.phrasePos = phraseBeat;
	e.fell = 0.f;
	e.ratio = 1.f;
	for (int o = 0; o < OUTS; o++)
		e.off[o] = now + length(c, o, lastPeriod);
	fire(e);
	lastBeatFire = now;
}

void Player::startInternal(const Controls& c) {
	source = INTERNAL;
	state = PLAYING;
	clickPeriod = 60.0 / clampd(c.tempo, 5.0, 1200.0);
	clickIndex = index;
	clickBeatTime = now;
	nextClick = now + clickPeriod;
	fireClick(c);
	if (!paced)
		base = lastPeriod = clickPeriod;
	started = paced = true;
	beatTime = now;
	strikeNow(c);
}

// The first pulse of a patched clock after it set out: beat one of the bar.
void Player::takeFirst(const Controls& c) {
	source = EXTERNAL;
	state = PLAYING;
	started = true;
	clickIndex = 0;
	clickBeatTime = now;
	beatPulse = 0;
	paced = extKnown;
	if (extKnown) {
		clickPeriod = extPeriod;
		base = lastPeriod = clickPeriod;
	}
	fireClick(c);
	index = 0;
	beatTime = now;
	strikeNow(c);
}

void Player::toInternal(const Controls& c) {
	source = INTERNAL;
	if (!paced) {
		// one pulse came and no more: it sets out again from here
		paced = true;
		clickPeriod = 60.0 / clampd(c.tempo, 5.0, 1200.0);
		base = lastPeriod = clickPeriod;
		advanceCounters(c);
		index++;
		clickIndex = index;
		clickBeatTime = now;
		nextClick = now + clickPeriod;
		fireClick(c);
		beatTime = now;
		strikeNow(c);
		return;
	}
	nextClick = clickBeatTime + clickPeriod;
	while (nextClick <= now) {
		clickBeatTime = nextClick;
		clickIndex++;
		nextClick += clickPeriod;
	}
}

void Player::pulse(const Controls& c) {
	const int ppb = (int) clampd(c.pulses, 1, 24);
	const bool inARow = pulsesInARow > 0 && now - lastPulse <= (extKnown ? stallAfter(c) : 12.0);
	if (!inARow) {
		pulsesInARow = 0;
		extKnown = false;
	}
	pulseTimes[pulseHead] = now;
	pulseHead = (pulseHead + 1) % PULSES;
	pulsesInARow = std::min(pulsesInARow + 1, PULSES);
	lastPulse = now;
	if (pulsesInARow >= 2) {
		// a beat of the click, over as many pulses back as make one where there are that many
		const int k = std::min(ppb, pulsesInARow - 1);
		const double back = pulseTimes[((pulseHead - 1 - k) % PULSES + PULSES) % PULSES];
		extPeriod = clampd((now - back) / (double) k * (double) ppb, 0.05, 12.0);
		extKnown = true;
	}

	if (state == WAITING) {
		if (!started) {
			takeFirst(c);
			return;
		}
		// it had stopped; the beat that was coming falls now
		source = EXTERNAL;
		state = PLAYING;
		clickIndex = index;
		clickBeatTime = now;
		beatPulse = 0;
		if (extKnown)
			clickPeriod = extPeriod;
		fireClick(c);
		beatTime = now;
		strikeNow(c);
		return;
	}
	if (state != PLAYING)
		return;
	if (source == INTERNAL) {
		// it was going alone: this pulse is the beat of the click nearest its own
		source = EXTERNAL;
		beatPulse = 0;
		clickIndex = (beatTime - now < now - (beatTime - lastPeriod)) ? index : index - 1;
		clickBeatTime = now;
		if (extKnown)
			clickPeriod = extPeriod;
		fireClick(c);
		return;
	}
	if (++beatPulse >= ppb)
		beatPulse = 0;
	if (extKnown)
		clickPeriod = extPeriod;
	if (beatPulse == 0) {
		clickIndex++;
		clickBeatTime = now;
		fireClick(c);
	}
	if (!paced && extKnown) {
		// two pulses have come, and it knows how long a beat is
		paced = true;
		base = lastPeriod = clickPeriod;
		if (beatPulse == 0) {
			advanceCounters(c);
			index++;
			beatTime = now;
			strikeNow(c);
		}
	}
}

void Player::begin(const Controls& c) {
	// pulses already heard keep their distance from now
	for (int i = 0; i < PULSES; i++)
		pulseTimes[i] -= now;
	lastPulse -= now;
	frame = 0;
	now = 0.0;
	halt(WAITING);
	seed(c);
	wanderState = creep = 0.0;
	index = 0;
	barBeat = phraseBeat = 0;
	bars = 0;
	played = 0;
	for (int o = 0; o < OUTS; o++)
		firedCount[o] = 0;
	markHead = markCount = 0;
	lastOff = 0.0;
	shownBeat = shownPhraseBeat = 0;
	started = paced = false;
	resetOff = 0.001;
	if (!c.clocked || c.carryOn)
		startInternal(c);
	else {
		source = EXTERNAL;
		// a reset that comes just after a pulse belongs with that pulse
		if (pulsesInARow > 0 && lastPulse > -0.001)
			takeFirst(c);
	}
}

// The beat `index` is due: how far it is from the click, and so how long it will be.
void Player::decide(const Controls& c) {
	const double b = beatTime;
	const double cp = clickPeriod;
	const double alpha = followGain(c.follow);
	const double feel = clampd(c.feel, -1.0, 1.0);

	double err = b - clickAt(index) + feel * cp / 8.0; // ahead of the beat is where it likes to be
	err -= std::floor(err / cp + 0.5) * cp;            // the nearest beat of the click is the one it hears

	// the tempo in its head: the click's, taken up over a few beats
	base += 0.75 * std::min(alpha, 1.0) * (cp - base);
	// which wanders, a step from where it was, and is drawn home
	wanderState = wanderState * (1.0 - memory) + std::sqrt(2.0 * memory) * 0.5 * gauss();
	const double x = LOG2_WANDER * clampd(c.wander, 0.0, 1.0) * std::tanh(wanderState)
		+ LOG2_LEAN * clampd(c.lean, -1.0, 1.0) * loud
		+ shapeAt(c)
		+ creep;
	// with no click heard, where it likes to sit is a tempo that creeps
	const double deaf = 1.0 - std::min(1.0, 10.0 * alpha);
	creep = clampd((creep + 0.0072 * feel * deaf) * (1.0 - 0.5 * std::min(alpha, 1.0)), -1.0, 1.0);

	double p = base * std::pow(2.0, -x) - alpha * err;
	p = clampd(p, 0.5 * lastPeriod, 2.0 * lastPeriod); // no beat under half the last, or over twice it
	p = clampd(p, 0.05, 12.0);

	// the pulses inside it, by its tempo now, each with the hand's looseness
	const double amount = clampd(c.loose, 0.0, 1.0) * 0.1 * p;
	double j[6];
	for (int k = 0; k < 6; k++)
		j[k] = amount * (0.35 * habit[k] + 0.65 * tri());
	const double s = swingAt(c.swing, 60.0 / p, c.swingEases);
	const double g = 0.03 * p;
	const double t0 = lastBeatFire;
	const double t12 = std::max(b + p + j[0], t0 + 8.0 * g);
	const double t6 = clampd(b + s * p + j[3], t0 + 2.0 * g, t12 - 2.0 * g);
	const double t3 = clampd(b + 0.5 * s * p + j[1], t0 + g, t6 - g);
	const double t9 = clampd(b + 0.5 * (1.0 + s) * p + j[5], t6 + g, t12 - g);
	const double t4 = clampd(b + p / 3.0 + j[2], t0 + g, t12 - 2.0 * g);
	const double t8 = clampd(b + 2.0 * p / 3.0 + j[4], t4 + g, t12 - g);
	const float ratio = (float) (cp / p);
	const bool late = now > b + EPS; // thought about after it began: what has gone by is let go
	if (!late || t3 > now)
		add(c, t3, 1 << SIXTEENTH, p, false, false, 0.f, ratio);
	if (!late || t4 > now)
		add(c, t4, 1 << TRIPLET, p, false, false, 0.f, ratio);
	if (!late || t6 > now)
		add(c, t6, (1 << EIGHTH) | (1 << SIXTEENTH), p, false, false, 0.f, ratio);
	if (!late || t8 > now)
		add(c, t8, 1 << TRIPLET, p, false, false, 0.f, ratio);
	if (!late || t9 > now)
		add(c, t9, 1 << SIXTEENTH, p, false, false, 0.f, ratio);

	// and the next beat
	double fell = (t12 - clickAt(index + 1)) / cp;
	fell -= std::floor(fell + 0.5);
	advanceCounters(c);
	add(c, t12, (uint8_t) ((1 << BEAT) | (1 << EIGHTH) | (1 << TRIPLET) | (1 << SIXTEENTH) | (barBeat == 0 ? (1 << BAR) : 0)), p, true, barBeat == 0, (float) fell, ratio);
	index++;
	beatTime = b + p;
	lastPeriod = p;
	lastBeatFire = t12;
	tempoVolts = (float) clampd(std::log(cp / p) / 0.69314718, -5.0, 5.0);
}

void Player::process(const Controls& c, const Input& in, Output& out) {
	out = Output();

	// the loudness it leans on: up in a hundredth of a second, down over about a beat
	{
		double x = in.loud;
		if (!(x >= 0.0))
			x = 0.0;
		x = std::min(x, 20.0);
		const double over = x > loud * 5.0 ? 0.01 : clampd(clickPeriod, 0.25, 3.0);
		loud += std::min(1.0, 1.0 / (over * rate)) * (x / 5.0 - loud);
		loud = clampd(loud, 0.0, 2.0);
	}

	if (!c.run) {
		if (state != STOPPED)
			halt(STOPPED);
		wasRun = false;
		return;
	}
	if (!wasRun || in.reset) {
		wasRun = true;
		begin(c);
	}
	else {
		frame++;
		now = (double) frame / rate;
	}

	if (c.clocked && in.clock)
		pulse(c);

	// which click it is
	if (state == WAITING && (!c.clocked || c.carryOn)) {
		startInternal(c); // where it had stopped, the beat that was coming falls now, to its own click
	}
	else if (state == PLAYING && source == EXTERNAL && !c.clocked)
		toInternal(c);
	else if (state == PLAYING && source == EXTERNAL && paced && now - lastPulse > stallAfter(c)) {
		if (c.carryOn)
			toInternal(c);
		else
			halt(WAITING);
	}
	else if (state == PLAYING && source == INTERNAL && c.clocked && !c.carryOn)
		halt(WAITING);

	if (state == PLAYING && source == INTERNAL) {
		const double want = 60.0 / clampd(c.tempo, 5.0, 1200.0);
		if (want != clickPeriod) {
			nextClick = now + (nextClick - now) * (want / clickPeriod);
			clickPeriod = want;
		}
		if (now >= nextClick - EPS) {
			clickIndex++;
			clickBeatTime = nextClick;
			nextClick += clickPeriod;
			fireClick(c);
		}
	}

	for (int guard = 0; state == PLAYING && paced && now >= beatTime - EPS && guard < 4; guard++)
		decide(c);

	for (int i = 0; i < eventCount;) {
		if (events[i].time <= now + EPS) {
			const Event e = events[i];
			events[i] = events[--eventCount];
			fire(e);
		}
		else
			i++;
	}

	out.reset = now < resetOff;
	if (state != PLAYING)
		return;
	out.click = now < clickOff;
	for (int o = 0; o < OUTS; o++)
		out.out[o] = now < offTime[o];
	out.tempo = tempoVolts;
	out.off = offVolts;
}

} // namespace tid
