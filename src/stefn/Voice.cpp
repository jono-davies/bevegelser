// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Voice.hpp"
#include <cmath>

namespace stefn {

// The vowels' resonances are the averages for men that Peterson and Barney
// measured (1952), with a middling figure for the schwa; the moving vowels
// go from near one of those to near another. The consonants' figures are
// the usual descriptions: where the resonances point as the mouth closes at
// the lips, behind the teeth or at the back, and where each one's hiss lies.
static const SoundSpec TABLE[SOUNDS] = {
	/* IY */ {{270, 2290, 3010}, {0, 0, 0}, 1.f, 1.f, 0, 0, 0, 0.16f, VOWEL},
	/* IH */ {{390, 1990, 2550}, {0, 0, 0}, 1.f, 1.f, 0, 0, 0, 0.12f, VOWEL},
	/* EH */ {{530, 1840, 2480}, {0, 0, 0}, 1.f, 1.f, 0, 0, 0, 0.12f, VOWEL},
	/* AE */ {{660, 1720, 2410}, {0, 0, 0}, 1.f, 1.f, 0, 0, 0, 0.16f, VOWEL},
	/* AA */ {{730, 1090, 2440}, {0, 0, 0}, 1.f, 1.f, 0, 0, 0, 0.16f, VOWEL},
	/* AO */ {{570, 840, 2410}, {0, 0, 0}, 1.f, 1.f, 0, 0, 0, 0.16f, VOWEL},
	/* AH */ {{640, 1190, 2390}, {0, 0, 0}, 1.f, 1.f, 0, 0, 0, 0.12f, VOWEL},
	/* UH */ {{440, 1020, 2240}, {0, 0, 0}, 1.f, 1.f, 0, 0, 0, 0.12f, VOWEL},
	/* UW */ {{300, 870, 2240}, {0, 0, 0}, 1.f, 1.f, 0, 0, 0, 0.16f, VOWEL},
	/* ER */ {{490, 1350, 1690}, {0, 0, 0}, 1.f, 1.f, 0, 0, 0, 0.16f, VOWEL},
	/* AX */ {{500, 1500, 2500}, {0, 0, 0}, 1.f, 1.f, 0, 0, 0, 0.07f, VOWEL},
	/* EY */ {{480, 2000, 2550}, {330, 2200, 2800}, 1.f, 1.f, 0, 0, 0, 0.2f, VOWEL},
	/* AY */ {{730, 1200, 2500}, {400, 2000, 2600}, 1.f, 1.f, 0, 0, 0, 0.2f, VOWEL},
	/* OY */ {{550, 900, 2400}, {400, 2000, 2550}, 1.f, 1.f, 0, 0, 0, 0.2f, VOWEL},
	/* AW */ {{730, 1200, 2450}, {430, 1000, 2300}, 1.f, 1.f, 0, 0, 0, 0.2f, VOWEL},
	/* OW */ {{540, 1000, 2400}, {380, 900, 2300}, 1.f, 1.f, 0, 0, 0, 0.2f, VOWEL},
	/* P  */ {{300, 800, 2200}, {0, 0, 0}, 0.2f, 0.f, 0.5f, 900, 1400, 0.055f, STOP},
	/* B  */ {{300, 800, 2200}, {0, 0, 0}, 0.2f, 0.12f, 0.4f, 900, 1400, 0.04f, STOP},
	/* T  */ {{300, 1800, 2700}, {0, 0, 0}, 0.2f, 0.f, 0.8f, 4500, 3000, 0.055f, STOP},
	/* D  */ {{300, 1800, 2700}, {0, 0, 0}, 0.2f, 0.12f, 0.6f, 4500, 3000, 0.04f, STOP},
	/* K  */ {{300, 2000, 2300}, {0, 0, 0}, 0.2f, 0.f, 0.8f, 2000, 1200, 0.055f, STOP},
	/* G  */ {{300, 2000, 2300}, {0, 0, 0}, 0.2f, 0.12f, 0.6f, 2000, 1200, 0.04f, STOP},
	/* CH */ {{300, 1800, 2600}, {0, 0, 0}, 0.2f, 0.f, 0.8f, 2900, 1800, 0.07f, AFFRICATE},
	/* JH */ {{300, 1800, 2600}, {0, 0, 0}, 0.2f, 0.3f, 0.6f, 2900, 1800, 0.07f, AFFRICATE},
	/* F  */ {{340, 1100, 2100}, {0, 0, 0}, 0.5f, 0.f, 0.3f, 6000, 6000, 0.1f, FRICATIVE},
	/* V  */ {{340, 1100, 2100}, {0, 0, 0}, 0.5f, 0.5f, 0.2f, 6000, 6000, 0.07f, FRICATIVE},
	/* TH */ {{320, 1300, 2500}, {0, 0, 0}, 0.5f, 0.f, 0.25f, 5500, 5000, 0.1f, FRICATIVE},
	/* DH */ {{320, 1300, 2500}, {0, 0, 0}, 0.5f, 0.5f, 0.15f, 5500, 5000, 0.06f, FRICATIVE},
	/* S  */ {{320, 1700, 2600}, {0, 0, 0}, 0.5f, 0.f, 0.8f, 6500, 2500, 0.1f, FRICATIVE},
	/* Z  */ {{320, 1700, 2600}, {0, 0, 0}, 0.5f, 0.5f, 0.5f, 6500, 2500, 0.07f, FRICATIVE},
	/* SH */ {{300, 1900, 2500}, {0, 0, 0}, 0.5f, 0.f, 0.8f, 2900, 1800, 0.1f, FRICATIVE},
	/* ZH */ {{300, 1900, 2500}, {0, 0, 0}, 0.5f, 0.5f, 0.5f, 2900, 1800, 0.07f, FRICATIVE},
	/* HH */ {{500, 1500, 2500}, {0, 0, 0}, 1.f, 0.f, 0.f, 0, 0, 0.06f, BREATHED},
	/* M  */ {{250, 1100, 2200}, {0, 0, 0}, 0.3f, 0.6f, 0, 0, 0, 0.07f, NASAL},
	/* N  */ {{250, 1700, 2600}, {0, 0, 0}, 0.3f, 0.6f, 0, 0, 0, 0.07f, NASAL},
	/* NG */ {{250, 2300, 2750}, {0, 0, 0}, 0.3f, 0.6f, 0, 0, 0, 0.07f, NASAL},
	/* L  */ {{360, 1050, 2900}, {0, 0, 0}, 0.6f, 0.8f, 0, 0, 0, 0.07f, GLIDE},
	/* R  */ {{420, 1200, 1600}, {0, 0, 0}, 0.7f, 0.8f, 0, 0, 0, 0.07f, GLIDE},
	/* W  */ {{300, 650, 2300}, {0, 0, 0}, 0.6f, 0.8f, 0, 0, 0, 0.07f, GLIDE},
	/* Y  */ {{270, 2200, 3000}, {0, 0, 0}, 0.8f, 0.8f, 0, 0, 0, 0.07f, GLIDE},
};

const SoundSpec& soundSpec(int sound) { return TABLE[sound >= 0 && sound < SOUNDS ? sound : AX]; }

static float unit(float x) { return x >= 0.f && x <= 1.f ? x : (x > 1.f ? 1.f : 0.f); } // and 0 for what is not a number

float rateOf(float k) { return std::pow(4.f, 2.f * unit(k) - 1.f); }
float pitchOf(float k) { return 40.f * std::pow(10.f, unit(k)); }
float throatOf(float k) {
	k = unit(k);
	return k < 0.5f ? std::pow(0.6f, 1.f - 2.f * k) : std::pow(1.6f, 2.f * k - 1.f);
}
float slurSeconds(float k) {
	k = unit(k);
	return k <= 0.f ? 0.f : 0.002f * std::pow(60.f, k);
}
float gritSeconds(float k) {
	k = unit(k);
	return k <= 0.f ? 0.f : 0.03f * std::pow(k, 1.5f);
}

static const float WIDTH[4] = {70.f, 100.f, 150.f, 250.f};
static const float LEVEL[4] = {1.f, 1.f, 0.8f, 0.5f};
static const float MOUTH_GAIN = 1.9f, HISS_GAIN = 0.55f, BREATH_GAIN = 0.55f;
static const double TAIL = 0.15; // seconds of ringing let out after the last sound

void Voice::Resonator::set(double hz, double width, double sampleRate) {
	if (hz < 50.0)
		hz = 50.0;
	if (hz > 0.45 * sampleRate)
		hz = 0.45 * sampleRate;
	if (width > hz * 1.5)
		width = hz * 1.5;
	const double r = std::exp(-M_PI * width / sampleRate);
	c1 = 2.0 * r * std::cos(2.0 * M_PI * hz / sampleRate);
	c2 = -r * r;
	gain = 1.0 - r;
}

Voice::Voice() { reset(); }

void Voice::seed(uint32_t s) {
	noise = s ? s : 0x9E3779B9u;
	chance = (s ^ 0x5bd1e995u) ? (s ^ 0x5bd1e995u) : 0x1234567u;
}

uint32_t Voice::dice() {
	chance ^= chance << 13;
	chance ^= chance >> 17;
	chance ^= chance << 5;
	return chance;
}

void Voice::hush() {
	for (int k = 0; k < 4; k++)
		res[k].clear();
	hissFilter.clear();
	buzzA = breathA = hissA = mouthA = 0.f;
	heldBuzz = heldBreath = heldHiss = 0.f;
	crushed = 0.f;
	crushPhase = 1.0;
}

void Voice::reset() {
	phrase = pos = 0;
	sounding = -1;
	mode = IDLE;
	segCount = seg = 0;
	at = 0;
	loadedEndsWord = loadedFinal = wordHigh = wasStep = false;
	wordDip = sylDip = 0;
	idle = 1;
	toneFrom = toneTo = tone = 0.f;
	sylAt = 0;
	sylSeconds = 1;
	for (int k = 0; k < 3; k++)
		held[k] = cur[k] = TABLE[AX].f[k];
	heldUpper = upperA = 1.f;
	heldHissAt = 3000.f;
	heldHissWide = 2000.f;
	frameLeft = 0;
	coefLeft = 0;
	phase = 0;
	hush();
}

void Voice::setScript(const Script* s) {
	script = s;
	pos = 0;
	const int n = s ? (int) s->phrases.size() : 0;
	phrase = n > 0 ? phrase % n : 0;
}

const Phrase* Voice::phraseNow() const {
	if (!script || phrase < 0 || phrase >= (int) script->phrases.size())
		return NULL;
	return &script->phrases[phrase];
}

int Voice::wanted(int knob) const {
	const int n = script ? (int) script->phrases.size() : 0;
	return n > 0 ? ((knob % n) + n) % n : 0;
}

// How many steps a phrase is: its syllables and rests, but not a rest at its very end.
int Voice::steps(const Phrase& p) {
	int n = (int) p.syllables.size();
	while (n > 0 && p.syllables[n - 1].rest)
		n--;
	return n;
}

bool Voice::atWordStart(const Phrase* p) const {
	if (!p || pos <= 0 || pos >= steps(*p))
		return true;
	const Syllable& s = p->syllables[pos];
	return s.starts || s.rest;
}

void Voice::push(const Seg& s) {
	if (segCount < MAX_SEGS)
		segs[segCount++] = s;
}

void Voice::pushSound(int sound, int next, int prev, bool nucleus, float vowelScale) {
	const SoundSpec& t = soundSpec(sound);
	Seg s;
	for (int k = 0; k < 3; k++) {
		s.f[k] = t.f[k];
		s.g[k] = t.g[k] > 0.f ? t.g[k] : t.f[k];
	}
	s.upper = t.upper;
	s.buzz = t.buzz;
	s.breath = 0.f;
	s.hiss = 0.f;
	s.hissAt = t.hissAt > 0.f ? t.hissAt : 3000.f;
	s.hissWide = t.hissWide > 0.f ? t.hissWide : 2000.f;
	s.seconds = t.seconds;
	s.nucleus = false;
	// the breath of an H, and after P, T and K, is shaped by the sound that follows
	const SoundSpec& after = soundSpec(next >= 0 && soundSpec(next).kind <= NASAL ? next : (t.kind == BREATHED ? AX : sound));
	switch (t.kind) {
		case VOWEL:
			s.seconds = t.seconds * vowelScale;
			s.nucleus = nucleus;
			push(s);
			break;
		case GLIDE:
		case NASAL:
			push(s);
			break;
		case FRICATIVE:
			s.hiss = t.hiss;
			push(s);
			break;
		case BREATHED:
			for (int k = 0; k < 3; k++)
				s.f[k] = s.g[k] = after.f[k];
			s.buzz = 0.f;
			s.breath = 0.7f;
			push(s);
			break;
		case STOP: {
			push(s); // the mouth shut: silence, or a murmur if it is voiced
			Seg burst = s;
			burst.buzz = 0.f;
			burst.hiss = t.hiss;
			burst.seconds = 0.012f;
			push(burst);
			if (t.buzz <= 0.f && prev != S) {
				Seg breath = s;
				for (int k = 0; k < 3; k++)
					breath.f[k] = breath.g[k] = after.f[k];
				breath.upper = 1.f;
				breath.buzz = 0.f;
				breath.breath = 0.5f;
				breath.seconds = 0.03f;
				push(breath);
			}
			break;
		}
		case AFFRICATE: {
			Seg shut = s;
			shut.buzz = t.buzz > 0.f ? 0.12f : 0.f;
			shut.seconds = 0.045f;
			push(shut);
			s.hiss = t.hiss;
			push(s);
			break;
		}
	}
}

// Takes the syllable at `pos` into the mouth and moves `pos` on.
void Voice::load(const Controls& c, const Phrase& p) {
	segCount = seg = 0;
	at = 0;
	if (pos < 0 || pos >= (int) p.syllables.size())
		return;
	const int index = pos++;
	const Syllable& s = p.syllables[index];
	const int n = steps(p);
	sounding = index;
	loadedFinal = index == n - 1;
	loadedEndsWord = s.ends || s.rest != 0;
	if (s.rest) {
		Seg rest;
		for (int k = 0; k < 3; k++)
			rest.f[k] = rest.g[k] = cur[k];
		rest.upper = 1.f;
		rest.buzz = rest.breath = rest.hiss = 0.f;
		rest.hissAt = 3000.f;
		rest.hissWide = 2000.f;
		rest.seconds = s.rest > 1 ? 0.35f : 0.15f;
		rest.nucleus = false;
		push(rest);
		wordHigh = false;
		loadedFinal = false;
		return;
	}
	if (s.starts || !wordHigh) {
		wordHigh = true;
		wordDip = 0.001; // a millisecond low, so that one word after another is two gates
	}
	sylDip = 0.001;
	// the tune: down through the phrase, and at its end down for a full stop or up for a question
	const float along = n > 1 ? (float) index / (float) (n - 1) : 1.f;
	toneFrom = toneTo = 2.f - 5.f * along;
	if (loadedFinal && p.question) {
		toneFrom += 2.f;
		toneTo = toneFrom + 7.f;
	}
	else if (loadedFinal && p.stop)
		toneTo = toneFrom - 4.f;
	const int count = (int) s.sounds.size() < 24 ? (int) s.sounds.size() : 24;
	// a catch: the first sound two to four times before the syllable gets out
	const float stutter = unit(c.stutter);
	if (count > 0 && stutter > 0.f && (dice() >> 8) * (1.f / 16777216.f) < stutter) {
		const int extra = 1 + (int) (dice() % 3u);
		for (int e = 0; e < extra; e++) {
			pushSound(s.sounds[0], count > 1 ? s.sounds[1] : -1, -1, false, 0.4f);
			Seg gap = segs[segCount > 0 ? segCount - 1 : 0];
			gap.buzz = gap.breath = gap.hiss = 0.f;
			gap.seconds = 0.04f;
			gap.nucleus = false;
			push(gap);
		}
	}
	for (int i = 0; i < count; i++)
		pushSound(s.sounds[i], i + 1 < count ? s.sounds[i + 1] : -1, i > 0 ? s.sounds[i - 1] : -1, i == s.nucleus, loadedFinal ? 1.4f : 1.f);
	sylSeconds = 0;
	for (int i = 0; i < segCount; i++)
		sylSeconds += segs[i].seconds;
	if (sylSeconds <= 0)
		sylSeconds = 0.1;
	sylAt = 0;
}

// The syllable in the mouth has been said.
void Voice::finished(const Controls& c, Output& out) {
	segCount = seg = 0;
	at = 0;
	if (loadedEndsWord)
		wordHigh = false;
	if (loadedFinal)
		out.end = true;
	loadedFinal = false;
	const Phrase* p = phraseNow();
	if (mode == PHRASE) {
		if (p && pos < (c.loop ? (int) p->syllables.size() : steps(*p)))
			load(c, *p);
		else if (c.loop && p) {
			phrase = wanted(c.phrase);
			pos = 0;
			p = phraseNow();
			if (p && steps(*p) > 0)
				load(c, *p);
			else
				mode = IDLE;
		}
		else
			mode = IDLE;
	}
	else if (mode == WORD) {
		if (p && pos < steps(*p) && !p->syllables[pos].starts && !p->syllables[pos].rest)
			load(c, *p);
		else
			mode = IDLE;
	}
	else
		mode = IDLE;
}

void Voice::process(const Controls& c, const Input& in, float sampleRate, Output& out) {
	out = Output();
	if (!(sampleRate >= 1000.f && sampleRate <= 1e6f))
		sampleRate = 48000.f;
	const double dt = 1.0 / sampleRate;
	const float rate = rateOf(c.rate);
	const bool rise = in.step && !wasStep;
	wasStep = in.step;

	// ---- what is asked
	if (in.reset) {
		mode = IDLE;
		segCount = seg = 0;
		at = 0;
		wordHigh = loadedFinal = false;
		phrase = wanted(c.phrase);
		pos = 0;
	}
	if (segCount == 0 && mode == IDLE && phrase != wanted(c.phrase) && atWordStart(phraseNow())) {
		phrase = wanted(c.phrase);
		pos = 0;
	}
	if (in.speak) {
		phrase = wanted(c.phrase);
		pos = 0;
		wordHigh = false;
		const Phrase* p = phraseNow();
		if (p && steps(*p) > 0) {
			mode = PHRASE;
			load(c, *p);
		}
	}
	else if (rise) {
		if (phrase != wanted(c.phrase) && atWordStart(phraseNow())) {
			phrase = wanted(c.phrase);
			pos = 0;
		}
		const Phrase* p = phraseNow();
		if (p && steps(*p) > 0) {
			if (pos >= steps(*p) && c.loop)
				pos = 0;
			if (pos < steps(*p)) {
				if (p->syllables[pos].rest) {
					// a rest takes the step and says nothing
					pos++;
					mode = IDLE;
					segCount = seg = 0;
					wordHigh = false;
				}
				else {
					mode = c.words ? WORD : STEP;
					load(c, *p);
				}
			}
		}
	}

	// ---- the syllable in the mouth moves on
	if (segCount > 0) {
		at += dt * rate;
		sylAt += dt * rate;
		const Seg& s = segs[seg];
		const bool heldOpen = mode == STEP && s.nucleus && in.step;
		if (at >= s.seconds && !heldOpen) {
			at -= s.seconds;
			if (at > 0.01)
				at = 0;
			seg++;
			if (seg >= segCount)
				finished(c, out);
		}
	}

	// ---- nothing to say and nothing still ringing: nothing, exactly
	if (segCount == 0 && mode == IDLE) {
		if (idle < TAIL)
			idle += dt;
	}
	else
		idle = 0;
	if (wordDip > 0)
		wordDip -= dt;
	if (sylDip > 0)
		sylDip -= dt;
	out.word = wordHigh && wordDip <= 0;
	out.syl = out.word && segCount > 0 && segs[seg].nucleus && sylDip <= 0;
	if (idle >= TAIL) {
		hush();
		return;
	}

	// ---- where the mouth is told to go, as often as GRIT allows
	const float grit = unit(c.grit);
	frameLeft -= dt;
	if (frameLeft <= 0) {
		const double every = gritSeconds(grit);
		frameLeft = frameLeft + every > 0 ? frameLeft + every : every;
		if (segCount > 0) {
			const Seg& s = segs[seg];
			const float u = s.seconds > 0.f ? (at < s.seconds ? (float) (at / s.seconds) : 1.f) : 1.f;
			for (int k = 0; k < 3; k++) {
				float f = s.f[k] + (s.g[k] - s.f[k]) * u;
				if (grit > 0.f) {
					// fewer places for the mouth to be
					const float q = 0.1f * grit;
					f = std::exp(std::floor(std::log(f) / q + 0.5f) * q);
				}
				held[k] = f;
			}
			heldUpper = s.upper;
			heldBuzz = s.buzz;
			heldBreath = s.breath;
			heldHiss = s.hiss;
			heldHissAt = s.hissAt;
			heldHissWide = s.hissWide;
		}
		else
			heldBuzz = heldBreath = heldHiss = 0.f;
	}

	// ---- the mouth moves there
	const float slur = slurSeconds(c.slur);
	const float glide = slur > 0.f ? 1.f - std::exp(-(float) dt / slur) : 1.f;
	for (int k = 0; k < 3; k++)
		cur[k] += (held[k] - cur[k]) * glide;
	const float quick = 1.f - std::exp(-(float) dt / 0.002f);
	upperA += (heldUpper - upperA) * quick;
	buzzA += (heldBuzz - buzzA) * quick;
	breathA += (heldBreath - breathA) * quick;
	hissA += (heldHiss - hissA) * quick;
	if (std::fabs(heldBuzz - buzzA) < 1e-5f)
		buzzA = heldBuzz;
	if (std::fabs(heldBreath - breathA) < 1e-5f)
		breathA = heldBreath;
	if (std::fabs(heldHiss - hissA) < 1e-5f)
		hissA = heldHiss;

	if (--coefLeft <= 0) {
		coefLeft = 8;
		const float throat = throatOf(c.throat);
		const float wider = c.carrier ? 2.5f : 1.f;
		for (int k = 0; k < 3; k++)
			res[k].set(cur[k] * throat, WIDTH[k] * wider, sampleRate);
		res[3].set(FOURTH_RESONANCE * throat, WIDTH[3] * wider, sampleRate);
		hissFilter.set(heldHissAt, heldHissWide, sampleRate);
	}

	// ---- the tune and the pitch
	const float intone = unit(c.intone);
	const float toneNow = (toneFrom + (toneTo - toneFrom) * (sylAt < sylSeconds ? (float) (sylAt / sylSeconds) : 1.f)) * intone;
	tone += (toneNow - tone) * (1.f - std::exp(-(float) dt / 0.02f));
	float volts = c.voct;
	if (!(volts >= -10.f && volts <= 10.f))
		volts = volts > 10.f ? 10.f : (volts < -10.f ? -10.f : 0.f);
	hz = pitchOf(c.pitch) * std::pow(2.f, volts + tone / 12.f);
	if (hz < 5.f)
		hz = 5.f;
	if (hz > 0.25f * sampleRate)
		hz = 0.25f * sampleRate;

	// ---- the buzz (or the carrier) and the hiss
	const double step = hz * dt;
	phase += step;
	if (phase >= 1.0)
		phase -= 1.0;
	double saw = 2.0 * phase - 1.0;
	if (phase < step) {
		const double t = phase / step;
		saw -= t + t - t * t - 1.0;
	}
	else if (phase > 1.0 - step) {
		const double t = (phase - 1.0) / step;
		saw -= t * t + t + t + 1.0;
	}
	noise ^= noise << 13;
	noise ^= noise >> 17;
	noise ^= noise << 5;
	const double white = (double) (int32_t) noise * (1.0 / 2147483648.0);
	float carrier = in.carrier;
	if (!(carrier >= -4.f && carrier <= 4.f))
		carrier = carrier > 4.f ? 4.f : (carrier < -4.f ? -4.f : 0.f);
	const float breath = unit(c.breath);
	const double voiced = (c.carrier ? (double) carrier : saw) * buzzA * (1.f - breath);
	const double breathed = white * (breathA + buzzA * breath) * BREATH_GAIN;
	const double into = voiced + breathed;
	const double mouth = LEVEL[0] * res[0].run(into) - upperA * (LEVEL[1] * res[1].run(into) - LEVEL[2] * res[2].run(into) + LEVEL[3] * res[3].run(into));
	const double hissed = hissFilter.run(white) * hissA;
	double y = mouth * MOUTH_GAIN + hissed * HISS_GAIN;
	if (!(y >= -4.0 && y <= 4.0)) {
		// something not a number got in: start clean
		y = y > 4.0 ? 4.0 : (y < -4.0 ? -4.0 : 0.0);
		if (y == 0.0)
			hush();
	}

	// as it is up to full level, and above that bent over so that it never passes twice full
	if (y > 1.0)
		y = 1.0 + std::tanh(y - 1.0);
	else if (y < -1.0)
		y = -1.0 - std::tanh(-y - 1.0);

	// ---- GRIT again: fewer samples, and fewer levels
	if (grit > 0.f) {
		const double keep = std::pow(5000.0 / sampleRate < 1.0 ? 5000.0 / sampleRate : 1.0, (double) grit);
		crushPhase += keep;
		if (crushPhase >= 1.0) {
			crushPhase -= 1.0;
			const double levels = std::pow(2.0, 15.0 - 10.0 * grit);
			crushed = (float) (std::floor(y * levels + 0.5) / levels);
		}
		y = crushed;
	}
	out.out = (float) y;

	// ---- how open the mouth is
	float open = (cur[0] - 250.f) / 480.f;
	open = open < 0.f ? 0.f : (open > 1.f ? 1.f : open);
	float sounding = (buzzA + breathA) * 1.2f;
	sounding = sounding > 1.f ? 1.f : sounding;
	mouthA += (open * sounding - mouthA) * (1.f - std::exp(-(float) dt / 0.01f));
	out.mouth = mouthA;
}

} // namespace stefn
