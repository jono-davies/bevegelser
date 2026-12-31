// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// The birds: one voice, and a row of figures for each kind. A verse is
// written out as notes and then sung.
#include "Outdoors.hpp"
#include <algorithm>

namespace weder {

namespace {
const float PI = 3.14159265f;
enum Song { VERSE, REPEAT, SEESAW, TWONOTE, CUCKOO, BURST, COO, HOOT, DRUM, CHIRP, SCREAM, CAW, RUN, STREAM, BUBBLE, PEEWIT, CACKLE, LAUGH, PIPE, RASP };
enum { BLACKBIRD, ROBIN, SONG_THRUSH, WREN, GREAT_TIT, CHIFFCHAFF, WOOD_PIGEON, CUCKOO_BIRD, TAWNY_OWL, WOODPECKER, HOUSE_SPARROW, SWIFT, ROOK, YELLOWHAMMER, SKYLARK, CURLEW, LAPWING, RED_GROUSE, HERRING_GULL, OYSTERCATCHER, CORNCRAKE };
const unsigned W = 1u << WOOD, G = 1u << GARDEN, F = 1u << FIELD, M = 1u << MOOR, S = 1u << SHORE, A = 1u << MACHAIR;

// name, song, low, high, note least/most, gap least/most, notes least/most,
// wait least/most, slur, rough, buzz, loud, dawn, by day, dusk, night,
// months, places, flock, height
const Species SPECIES[NUM_BIRDS] = {
	{"BLACKBIRD", VERSE, 1750.f, 2600.f, 0.04f, 0.22f, 0.03f, 0.10f, 7, 12, 3.f, 8.f, 3.f, 0.f, 0.f, 1.f, 60.f, 0.35f, 0.9f, 0.f,
		{0.f, 0.3f, 0.8f, 1.f, 1.f, 1.f, 0.7f, 0.05f, 0.f, 0.f, 0.f, 0.f}, W | G, 1, 0.3f},
	{"ROBIN", VERSE, 2400.f, 6000.f, 0.025f, 0.18f, 0.03f, 0.12f, 8, 16, 2.5f, 7.f, 5.f, 0.f, 0.f, 0.8f, 75.f, 0.5f, 0.8f, 0.12f,
		{0.6f, 0.8f, 1.f, 1.f, 0.9f, 0.6f, 0.15f, 0.2f, 0.6f, 0.8f, 0.7f, 0.6f}, W | G, 1, 0.3f},
	{"SONG THRUSH", REPEAT, 2300.f, 3800.f, 0.05f, 0.18f, 0.04f, 0.07f, 6, 12, 0.6f, 1.8f, 2.f, 0.f, 0.f, 1.f, 47.f, 0.4f, 0.9f, 0.f,
		{0.5f, 0.8f, 1.f, 1.f, 1.f, 0.8f, 0.4f, 0.f, 0.f, 0.f, 0.1f, 0.3f}, W | G, 1, 0.4f},
	{"WREN", BURST, 3800.f, 7400.f, 0.023f, 0.07f, 0.02f, 0.04f, 40, 48, 4.f, 9.f, 1.5f, 0.f, 0.f, 1.1f, 40.f, 0.6f, 0.5f, 0.f,
		{0.3f, 0.5f, 0.9f, 1.f, 1.f, 1.f, 0.8f, 0.4f, 0.3f, 0.4f, 0.3f, 0.3f}, W | G | M, 1, 0.2f},
	{"GREAT TIT", SEESAW, 3500.f, 4750.f, 0.07f, 0.14f, 0.09f, 0.12f, 6, 16, 2.f, 5.f, 0.5f, 0.f, 0.f, 0.9f, 20.f, 0.6f, 0.3f, 0.f,
		{0.6f, 0.9f, 1.f, 1.f, 0.8f, 0.4f, 0.05f, 0.f, 0.1f, 0.1f, 0.1f, 0.3f}, W | G, 1, 0.3f},
	{"CHIFFCHAFF", TWONOTE, 3500.f, 5200.f, 0.09f, 0.13f, 0.17f, 0.21f, 8, 30, 3.f, 8.f, 6.f, 0.f, 0.f, 0.8f, 15.f, 0.7f, 0.3f, 0.f,
		{0.f, 0.f, 0.6f, 1.f, 1.f, 0.9f, 0.6f, 0.3f, 0.5f, 0.f, 0.f, 0.f}, W, 1, 0.4f},
	{"WOOD PIGEON", COO, 400.f, 560.f, 0.10f, 0.33f, 0.10f, 0.27f, 15, 26, 4.f, 12.f, 1.5f, 0.f, 0.f, 0.9f, 25.f, 0.5f, 0.5f, 0.f,
		{0.2f, 0.4f, 0.7f, 1.f, 1.f, 1.f, 1.f, 0.8f, 0.6f, 0.3f, 0.2f, 0.2f}, W | G | F, 1, 0.5f},
	{"CUCKOO", CUCKOO, 520.f, 650.f, 0.12f, 0.19f, 0.20f, 0.90f, 10, 30, 6.f, 20.f, 0.5f, 0.f, 0.f, 1.f, 30.f, 0.6f, 0.5f, 0.f,
		{0.f, 0.f, 0.f, 0.5f, 1.f, 0.9f, 0.1f, 0.f, 0.f, 0.f, 0.f, 0.f}, W | F | M, 1, 0.7f},
	{"TAWNY OWL", HOOT, 750.f, 900.f, 0.15f, 1.3f, 0.25f, 4.f, 3, 3, 6.f, 20.f, 0.5f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.4f, 1.f,
		{0.8f, 0.8f, 0.7f, 0.4f, 0.3f, 0.2f, 0.2f, 0.3f, 0.6f, 1.f, 1.f, 1.f}, W | G, 1, 0.6f},
	{"WOODPECKER", DRUM, 800.f, 2250.f, 0.01f, 0.01f, 0.03f, 0.05f, 12, 16, 3.f, 10.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.5f, 0.1f, 0.f,
		{0.5f, 0.9f, 1.f, 1.f, 0.6f, 0.1f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.2f}, W, 1, 0.5f},
	{"HOUSE SPARROW", CHIRP, 2900.f, 4200.f, 0.15f, 0.20f, 0.15f, 0.4f, 1, 3, 0.4f, 1.5f, 6.f, 0.2f, 120.f, 0.7f, -10.f, 0.9f, 0.5f, 0.f,
		{0.7f, 0.8f, 1.f, 1.f, 1.f, 1.f, 0.9f, 0.8f, 0.8f, 0.7f, 0.7f, 0.7f}, G, 3, 0.2f},
	{"SWIFT", SCREAM, 5400.f, 6400.f, 0.3f, 0.9f, 0.15f, 0.5f, 1, 3, 2.f, 8.f, 2.f, 0.5f, 45.f, 0.7f, -30.f, 0.4f, 1.f, 0.f,
		{0.f, 0.f, 0.f, 0.f, 0.9f, 1.f, 1.f, 0.6f, 0.f, 0.f, 0.f, 0.f}, G, 3, 0.8f},
	{"ROOK", CAW, 1230.f, 1500.f, 0.28f, 0.34f, 0.15f, 0.3f, 1, 3, 0.9f, 4.f, 2.f, 0.7f, 380.f, 1.f, 10.f, 0.7f, 1.f, 0.f,
		{0.7f, 0.9f, 1.f, 1.f, 0.9f, 0.7f, 0.6f, 0.6f, 0.7f, 0.7f, 0.7f, 0.7f}, F | W, 4, 0.5f},
	{"YELLOWHAMMER", RUN, 5500.f, 7500.f, 0.05f, 0.07f, 0.05f, 0.06f, 6, 10, 4.f, 8.f, 0.5f, 0.f, 0.f, 0.8f, 10.f, 0.8f, 0.3f, 0.f,
		{0.f, 0.2f, 0.8f, 1.f, 1.f, 1.f, 1.f, 0.7f, 0.1f, 0.f, 0.f, 0.f}, F, 1, 0.4f},
	{"SKYLARK", STREAM, 2500.f, 6000.f, 0.03f, 0.12f, 0.01f, 0.03f, 40, 48, 0.1f, 0.6f, 3.f, 0.f, 0.f, 0.9f, 50.f, 0.8f, 0.2f, 0.f,
		{0.2f, 0.7f, 1.f, 1.f, 1.f, 1.f, 0.8f, 0.2f, 0.1f, 0.2f, 0.f, 0.f}, F | M | A, 1, 1.f},
	{"CURLEW", BUBBLE, 1400.f, 2800.f, 0.06f, 0.3f, 0.03f, 0.35f, 20, 34, 5.f, 15.f, 6.f, 0.f, 0.f, 1.f, 30.f, 0.6f, 0.7f, 0.2f,
		{0.6f, 0.6f, 0.8f, 1.f, 1.f, 0.8f, 0.4f, 0.5f, 0.6f, 0.6f, 0.6f, 0.6f}, M | S, 1, 0.6f},
	{"LAPWING", PEEWIT, 1200.f, 3500.f, 0.1f, 0.25f, 0.05f, 0.4f, 2, 6, 2.f, 7.f, 14.f, 0.35f, 150.f, 0.9f, 20.f, 0.7f, 0.8f, 0.2f,
		{0.1f, 0.3f, 1.f, 1.f, 1.f, 0.7f, 0.2f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f}, M | F | A, 1, 0.5f},
	{"RED GROUSE", CACKLE, 900.f, 1400.f, 0.07f, 0.12f, 0.05f, 0.35f, 10, 16, 8.f, 30.f, 1.f, 0.8f, 85.f, 1.f, 40.f, 0.25f, 0.5f, 0.f,
		{0.5f, 0.6f, 1.f, 1.f, 0.8f, 0.4f, 0.3f, 0.4f, 0.5f, 0.7f, 0.6f, 0.5f}, M, 1, 0.5f},
	{"HERRING GULL", LAUGH, 900.f, 1900.f, 0.18f, 0.35f, 0.1f, 0.25f, 11, 16, 6.f, 25.f, 3.f, 0.5f, 220.f, 1.1f, 20.f, 0.8f, 0.6f, 0.1f,
		{0.8f, 0.8f, 0.9f, 1.f, 1.f, 1.f, 1.f, 1.f, 0.9f, 0.8f, 0.8f, 0.8f}, S | G, 3, 0.5f},
	{"OYSTERCATCHER", PIPE, 2800.f, 4000.f, 0.05f, 0.12f, 0.03f, 0.15f, 14, 28, 4.f, 15.f, 2.f, 0.f, 0.f, 1.1f, 20.f, 0.7f, 0.8f, 0.4f,
		{0.7f, 0.7f, 0.9f, 1.f, 1.f, 1.f, 0.9f, 0.8f, 0.7f, 0.7f, 0.7f, 0.7f}, S | A, 1, 0.4f},
	{"CORNCRAKE", RASP, 3000.f, 5500.f, 0.2f, 0.2f, 0.15f, 0.55f, 20, 48, 2.f, 8.f, 0.f, 1.f, 70.f, 1.f, 60.f, 0.25f, 0.8f, 1.f,
		{0.f, 0.f, 0.f, 0.2f, 1.f, 1.f, 0.9f, 0.2f, 0.f, 0.f, 0.f, 0.f}, A, 1, 0.5f},
};
inline float sq(float x) { return x * x; }
} // namespace

const Species& species(int which) { return SPECIES[which >= 0 && which < NUM_BIRDS ? which : 0]; }

float singsNow(int which, const Air& air, int place) {
	const Species& sp = species(which);
	if (place < 0 || place >= NUM_PLACES || !(sp.places & (1u << place)))
		return 0.f;
	// the month, led from one to the next
	const float at = clampf(air.day, 0.f, 365.f) / 30.4375f - 0.5f;
	const int m0 = (int) std::floor(at);
	const float mf = at - (float) m0;
	float month = sp.months[(m0 + 12) % 12] * (1.f - mf) + sp.months[(m0 + 13) % 12] * mf;
	if (which == CURLEW && place == SHORE)
		month = 1.f - 0.6f * month; // on the shore it is the winter bird
	if (month <= 0.f)
		return 0.f;
	// the hour
	float rise, set;
	sunTimes(air.day, rise, set);
	float hour = 0.f;
	if (!air.hoursHeard) {
		const float dark = 1.f - (set - rise) / 24.f;
		const float byDay = sp.byDay > 0.f ? 0.7f * (0.4f + 0.6f * sp.byDay) : 0.5f * sp.dusk;
		hour = (1.f - dark) * byDay + dark * sp.night;
	}
	else {
		const float mins = (air.hour - rise) * 60.f, eve = (air.hour - set) * 60.f;
		if (air.hour >= rise - 2.5f && air.hour <= set + 1.5f) {
			const float begun = smoothf((mins + sp.dawn) / 10.f);
			if (sp.byDay > 0.f) {
				const float dawn = begun * (1.f - smoothf((mins - 90.f) / 60.f));
				const float day = sp.byDay * begun * (1.f - smoothf((eve - 10.f) / 30.f));
				hour = std::max(dawn, day);
			}
			hour = std::max(hour, sp.dusk * smoothf((eve + 70.f) / 30.f) * (1.f - smoothf((eve - 15.f) / 25.f)));
		}
		const float night = air.hour > set ? smoothf((eve - 20.f) / 30.f) : (air.hour < rise ? smoothf((-mins - 50.f) / 30.f) : 0.f);
		hour = std::max(hour, sp.night * night);
	}
	// the weather: most fall silent in rain and in a strong wind
	const float limit = (which == BLACKBIRD || which == SONG_THRUSH) ? 0.35f : 0.1f;
	const float rain = air.degrees > 2.f ? air.rain : 0.f;
	float weather = 1.f - smoothf((rain - 0.5f * limit) / (0.5f * limit));
	weather *= 1.f - smoothf((air.wind - 11.f) / 3.f);
	return month * hour * weather;
}

void Birds::seed(uint64_t v) {
	rng.seed(v);
	for (int i = 0; i < MOST_SINGERS; i++) {
		Singer& s = singer[i];
		s = Singer();
		s.pan = i == 0 ? 0.15f : 0.95f * rng.bi();
		s.far = i == 0 ? 0.1f : rng.range(0.2f, 1.f);
		s.stay = rng.range(0.f, 4.f);
	}
}

void Birds::hush() {
	for (Singer& s : singer) {
		s.singing = false;
		s.playing = -1;
		s.notes = 0;
		s.hushed = rng.range(5.f, 30.f);
	}
}

void Birds::seat(Singer& s, int place) {
	float weight[NUM_BIRDS], total = 0.f;
	for (int b = 0; b < NUM_BIRDS; b++) {
		int already = 0;
		for (const Singer& o : singer)
			if (&o != &s && o.kind == b)
				already++;
		weight[b] = sings[b] > 0.02f ? sings[b] / (1.f + 2.f * (float) already / (float) std::max(1, species(b).flock)) : 0.f;
		total += weight[b];
	}
	(void) place;
	s.kind = -1;
	s.stay = rng.range(3.f, 12.f);
	// the fewer there are to sing, the more seats stay empty
	if (total < 0.02f || !rng.chance(std::min(1.f, total / 1.2f)))
		return;
	float pick = rng.uni() * total;
	for (int b = 0; b < NUM_BIRDS; b++) {
		pick -= weight[b];
		if (pick <= 0.f && weight[b] > 0.f) {
			s.kind = b;
			break;
		}
	}
	if (s.kind < 0)
		return;
	const Species& sp = species(s.kind);
	s.stay = rng.range(60.f, 240.f);
	s.wait = rng.range(0.2f, sp.waitMost);
	s.phrase = 0;
	s.lift = rng.range(0.96f, 1.04f);
	s.singing = false;
	s.playing = -1;
}

void Birds::write(Singer& s) {
	const Species& sp = species(s.kind);
	const float low = sp.low * s.lift, high = sp.high * s.lift;
	float t = 0.f;
	s.notes = 0;
	auto pitch = [&]() { return low * std::pow(high / low, rng.uni()); };
	auto semis = [](float st) { return std::pow(2.f, st / 12.f); };
	auto add = [&](float lasts, float from, float to, float amp, float gap, float trill = 0.f, float depth = 0.f) {
		if (s.notes >= MOST_NOTES)
			return;
		s.note[s.notes++] = {t, lasts, from, to, amp, trill, depth};
		t += lasts + gap;
	};
	auto len = [&]() { return rng.range(sp.noteLeast, sp.noteMost); };
	auto gap = [&]() { return rng.range(sp.gapLeast, sp.gapMost); };
	const int n = sp.notesLeast + rng.pick(sp.notesMost - sp.notesLeast + 1);
	switch (sp.song) {
		case VERSE: {
			for (int i = 0; i < n; i++) {
				const float f = pitch();
				if (rng.chance(0.3f) && i + 3 < n) { // a quick run of steps
					const float step = semis(rng.chance(0.5f) ? 2.f : -2.f);
					float g = f;
					for (int j = 0; j < 3; j++, i++) {
						add(sp.noteLeast * rng.range(1.f, 1.6f), g, g, 0.8f, sp.gapLeast);
						g = clampf(g * step, low, high);
					}
					i--;
				}
				else
					add(len(), f, f * semis(sp.slur * rng.bi()), rng.range(0.7f, 1.f), gap());
			}
			if (s.kind == BLACKBIRD && rng.chance(0.6f)) // the thin twitter a blackbird ends on
				for (int j = 0, m = 2 + rng.pick(4); j < m; j++)
					add(rng.range(0.03f, 0.06f), rng.range(4000.f, 6500.f) * s.lift, rng.range(4000.f, 6500.f) * s.lift, 0.3f, 0.03f);
			break;
		}
		case REPEAT: {
			while (s.notes < n) {
				const int m = 1 + rng.pick(4), times = 2 + (rng.chance(0.35f) ? 1 : 0) + (rng.chance(0.1f) ? 1 : 0);
				float hz[4], to[4], lasts[4];
				for (int j = 0; j < m; j++) {
					hz[j] = pitch();
					to[j] = hz[j] * semis(sp.slur * rng.bi());
					lasts[j] = len();
				}
				for (int k = 0; k < times; k++) {
					for (int j = 0; j < m; j++)
						add(lasts[j], hz[j], to[j], 0.9f, j + 1 < m ? sp.gapLeast : 0.f);
					t += rng.range(0.12f, 0.22f);
				}
				t += rng.range(0.3f, 0.7f);
			}
			break;
		}
		case SEESAW: {
			if (s.phrase == 0 || rng.chance(0.25f)) {
				s.phraseHz[0] = pitch();
				s.phraseHz[1] = clampf(s.phraseHz[0] * semis(rng.chance(0.5f) ? rng.range(2.f, 5.f) : -rng.range(2.f, 5.f)), low, high);
				s.phraseLasts[0] = len();
				s.phraseLasts[1] = len();
				s.phrase = 1;
			}
			for (int i = 0; i < n; i++)
				add(s.phraseLasts[i & 1], s.phraseHz[i & 1], s.phraseHz[i & 1] * semis(sp.slur * rng.bi()), i & 1 ? 0.85f : 1.f, gap());
			break;
		}
		case TWONOTE: {
			bool up = true;
			for (int i = 0; i < n; i++) {
				if (rng.chance(0.7f))
					up = !up;
				const float f = (up ? high : low * 1.12f) * rng.range(0.98f, 1.02f);
				add(len(), f, f / semis(sp.slur), 0.9f, gap());
			}
			break;
		}
		case CUCKOO: {
			for (int i = 0; i < n / 2; i++) {
				add(sp.noteLeast, high, high * 0.985f, 1.f, sp.gapLeast);
				add(sp.noteMost, low, low * 0.97f, 0.9f, sp.gapMost * rng.range(0.9f, 1.15f));
			}
			break;
		}
		case BURST:
		case STREAM: {
			while (s.notes < n) {
				const int m = 4 + rng.pick(7);
				if (rng.chance(0.45f)) { // a trill: one note over and over
					const float f = pitch(), l = sp.noteLeast * rng.range(1.f, 1.4f);
					for (int j = 0; j < m; j++)
						add(l, f, f * semis(-sp.slur), 0.9f, sp.gapLeast);
				}
				else
					for (int j = 0; j < m; j++) {
						const float f = pitch();
						add(len(), f, f * semis(sp.slur * rng.bi()), rng.range(0.7f, 1.f), gap());
					}
				if (sp.song == STREAM && rng.chance(0.2f))
					t += rng.range(0.05f, 0.2f);
			}
			break;
		}
		case COO: {
			static const float lasts[5] = {0.26f, 0.33f, 0.33f, 0.14f, 0.20f}, gaps[5] = {0.12f, 0.12f, 0.25f, 0.10f, 0.30f}, at[5] = {0.98f, 1.04f, 1.f, 0.94f, 0.96f};
			const float f = 0.5f * (low + high) * rng.range(0.96f, 1.04f);
			const int times = 3 + rng.pick(3);
			for (int k = 0; k < times; k++)
				for (int j = 0; j < 5; j++)
					add(lasts[j], f * at[j] * 0.96f, f * at[j], j == 1 ? 1.f : 0.8f, gaps[j]);
			add(0.15f, f * 0.95f, f * 0.93f, 0.7f, 0.f);
			break;
		}
		case HOOT: {
			const float f = pitch();
			add(0.9f, f, f * 0.94f, 1.f, rng.range(2.5f, 4.f));
			add(0.15f, f * 0.97f, f * 0.95f, 0.6f, 0.25f);
			add(1.3f, f, f * 0.92f, 1.f, 0.f, 9.f, 0.03f);
			break;
		}
		case DRUM: {
			float between = 0.045f;
			for (int i = 0; i < n; i++) {
				add(0.01f, low, high, 1.f - 0.55f * (float) i / (float) n, between);
				between *= 0.97f;
			}
			break;
		}
		case CHIRP:
		case CAW:
		case SCREAM: {
			for (int i = 0; i < n; i++) {
				const float f = pitch();
				add(len(), f * (sp.song == CHIRP ? semis(-0.5f * sp.slur * rng.uni()) : 1.f), f * semis(sp.song == CHIRP ? 0.5f * sp.slur * rng.bi() : -sp.slur * rng.uni()), rng.range(0.7f, 1.f), gap());
			}
			break;
		}
		case RUN: {
			const float f = pitch();
			for (int i = 0; i < n; i++)
				add(len(), f, f, 0.6f + 0.4f * (float) i / (float) n, gap());
			add(rng.range(0.45f, 0.6f), f * (s.lift > 1.f ? 1.15f : 0.8f), f * (s.lift > 1.f ? 1.15f : 0.8f), 0.9f, 0.f);
			break;
		}
		case BUBBLE: {
			const int calls = 3 + rng.pick(3);
			for (int i = 0; i < calls; i++) {
				add(0.25f, low * 1.07f, low * 1.2f, 0.8f, 0.03f);
				add(0.3f, low * 1.35f, low * 1.85f, 1.f, 0.35f);
			}
			const int m = n - 2 * calls;
			float g = 0.06f;
			for (int i = 0; i < m; i++) {
				const float p = (float) i / (float) std::max(1, m - 1);
				const float f = low * (1.45f + 0.55f * std::sin(PI * std::min(1.f, p * 1.3f)));
				add(0.06f, f, f * 1.1f, 0.9f, g);
				g = std::max(0.025f, g * 0.93f);
			}
			break;
		}
		case PEEWIT: {
			for (int i = 0; i < n / 2; i++) {
				add(sp.noteMost, low * 1.2f, high * 0.92f, 1.f, sp.gapLeast);
				add(sp.noteLeast, high, high * 0.75f, 0.8f, sp.gapMost * rng.range(0.6f, 1.2f));
			}
			break;
		}
		case CACKLE: {
			float g = sp.gapLeast;
			for (int i = 0; i < n; i++) {
				const float f = high - (high - low) * (float) i / (float) n;
				add(len(), f, f * 0.93f, 1.f - 0.3f * (float) i / (float) n, g);
				g = std::min(sp.gapMost, g * 1.22f);
			}
			break;
		}
		case LAUGH: {
			const int slow = 3 + rng.pick(2);
			for (int i = 0; i < slow; i++)
				add(sp.noteMost, low, low * 1.1f, 0.7f, sp.gapMost);
			for (int i = slow; i < n; i++) {
				const float f = low * rng.range(1.45f, 1.8f);
				add(sp.noteLeast, f, f / semis(sp.slur), 1.f, sp.gapLeast);
			}
			break;
		}
		case PIPE: {
			const int first = 4 + rng.pick(5);
			float g = sp.gapMost;
			for (int i = 0; i < first; i++) {
				const float f = high * rng.range(0.85f, 0.95f);
				add(sp.noteMost, f, f / semis(sp.slur), 1.f, g);
				g = std::max(sp.gapLeast, g * 0.82f);
			}
			for (int i = first; i < n; i++) {
				const float f = low * rng.range(1.05f, 1.15f);
				add(sp.noteLeast, f, f, 0.9f, sp.gapLeast * (i > n - 5 ? 1.f + 0.5f * (float) (i - n + 5) : 1.f));
			}
			break;
		}
		case RASP: {
			const float f = pitch();
			for (int i = 0; i < n / 2; i++) {
				add(sp.noteLeast, f, f, 1.f, sp.gapLeast);
				add(sp.noteLeast, f * 1.05f, f * 1.05f, 0.9f, sp.gapMost * rng.range(0.95f, 1.1f));
			}
			break;
		}
	}
	s.verseLasts = t + 0.05f;
	s.next = 0;
	s.playing = -1;
	s.clock = 0.f;
	// a flock is many birds in one seat: each verse is another of them
	float pan = s.pan, far = s.far;
	if (sp.flock > 1) {
		pan = clampf(pan + 0.35f * rng.bi(), -1.f, 1.f);
		far = clampf(far + 0.25f * rng.bi(), 0.05f, 1.f);
		s.lift = rng.range(0.94f, 1.06f);
	}
	far = clampf(0.5f * (far + sp.height), 0.05f, 1.f);
	if (sp.height >= 1.f)
		pan *= 0.3f;
	const float p = 0.5f + 0.5f * pan;
	s.gl = std::sqrt(1.f - p);
	s.gr = std::sqrt(p);
	s.gain = sp.loud / (1.f + 3.f * far);
	s.air.set(12000.f * (1.f - 0.75f * far), rate);
}

void Birds::control(const Air& air, const Knobs& k, float snow, int samples) {
	const float dt = (float) samples / rate;
	tune = std::pow(2.f, k.tune);
	seats = (int) clampf(std::floor(k.birds + 0.5f), 1.f, (float) MOST_SINGERS);
	if (--untilLook <= 0) {
		untilLook = 8;
		for (int b = 0; b < NUM_BIRDS; b++)
			sings[b] = singsNow(b, air, k.place) * (1.f - 0.6f * snow);
	}
	uint32_t now = 0;
	for (int i = 0; i < MOST_SINGERS; i++) {
		Singer& s = singer[i];
		if (s.singing) {
			if (s.kind >= 0)
				now |= 1u << s.kind;
			continue;
		}
		if (i >= seats) {
			s.kind = -1;
			continue;
		}
		s.stay -= dt;
		if (s.kind < 0) {
			if (s.stay <= 0.f)
				seat(s, k.place);
			continue;
		}
		if (sings[s.kind] < 0.02f || s.stay <= 0.f) { // its hour is over, or it has moved on
			s.kind = -1;
			s.stay = rng.range(1.f, 6.f);
			continue;
		}
		if (s.hushed > 0.f) {
			s.hushed -= dt;
			continue;
		}
		s.wait -= dt * std::pow(clampf(sings[s.kind], 0.f, 1.f), 0.6f);
		if (s.wait > 0.f)
			continue;
		// it waits for another of its kind to finish
		bool answered = false;
		if (species(s.kind).flock <= 1)
			for (const Singer& o : singer)
				if (&o != &s && o.kind == s.kind && o.singing)
					answered = true;
		if (answered) {
			s.wait = rng.range(0.3f, 1.f);
			continue;
		}
		write(s);
		s.singing = s.notes > 0;
		const Species& sp = species(s.kind);
		s.wait = rng.range(sp.waitLeast, sp.waitMost) / (float) std::max(1, sp.flock);
	}
	heard = now;
}

void Birds::process(float& l, float& r) {
	note = false;
	const float dt = 1.f / rate;
	for (int i = 0; i < MOST_SINGERS; i++) {
		Singer& s = singer[i];
		if (!s.singing || s.kind < 0)
			continue;
		const Species& sp = species(s.kind);
		s.clock += dt;
		if (s.next < s.notes && s.clock >= s.note[s.next].at) {
			s.playing = s.next++;
			s.age = 0.f;
			const Note& n = s.note[s.playing];
			if (sp.song == DRUM) {
				s.form[0].set(n.from, 8.f, rate);
				s.form[1].set(n.to, 6.f, rate);
				s.form[0].kick(n.amp);
				s.form[1].kick(0.6f * n.amp);
			}
			else if (sp.rough > 0.f)
				s.form[0].set(std::sqrt(n.from * n.to) * tune, 3.f, rate);
			if (i == 0) {
				note = true;
				noteHz = n.from * tune;
			}
		}
		float out = 0.f;
		if (sp.song == DRUM)
			out = s.form[0].ring(0.f) + s.form[1].ring(0.f);
		else if (s.playing >= 0) {
			const Note& n = s.note[s.playing];
			if (s.age < n.lasts) {
				const float p = s.age / n.lasts;
				float hz = n.from * std::pow(n.to / n.from, p) * tune;
				if (n.trill > 0.f) {
					s.trillPhase += n.trill * dt;
					if (s.trillPhase >= 1.f)
						s.trillPhase -= 1.f;
					hz *= 1.f + n.depth * sine(s.trillPhase);
				}
				s.phase += hz * dt;
				if (s.phase >= 1.f)
					s.phase -= 1.f;
				const float attack = std::min(0.008f, 0.25f * n.lasts), release = std::min(0.012f, 0.3f * n.lasts);
				float env = std::min(1.f, s.age / attack) * std::min(1.f, (n.lasts - s.age) / release) * n.amp;
				if (n.trill > 0.f)
					env *= 0.75f + 0.25f * sine(s.trillPhase);
				float p2 = 2.f * s.phase;
				if (p2 >= 1.f)
					p2 -= 1.f;
				float tone = sine(s.phase) + (0.12f + 0.4f * sp.rough) * sine(p2);
				if (sp.rough > 0.f) {
					s.buzzPhase += sp.buzz * (0.9f + 0.2f * p) * dt;
					if (s.buzzPhase >= 1.f)
						s.buzzPhase -= 1.f;
					const float beat = sq(0.5f + 0.5f * sine(s.buzzPhase));
					const float rasp = s.form[0].band(rng.hiss()) * sq(sp.rough) * 2.5f;
					tone = (tone * (1.f - 0.7f * sq(sp.rough)) + rasp) * (1.f - sp.rough + sp.rough * beat);
				}
				out = tone * env;
				s.age += dt;
			}
		}
		out = s.air.low(out) * s.gain * 0.5f;
		l += out * s.gl;
		r += out * s.gr;
		if (s.clock >= s.verseLasts && (sp.song != DRUM || s.clock >= s.verseLasts + 0.3f)) {
			s.singing = false;
			s.playing = -1;
		}
	}
}

} // namespace weder
