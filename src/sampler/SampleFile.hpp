// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// A sample, as Snæd holds it: the sound itself at the rate it was recorded,
// a small picture of it for the screen, and where its hits are. Read from the
// bytes of a WAV or AIFF file by decode(), which is this plugin's own reader.
//
// Plain C++, no Rack: tested in test/test_snaed.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace snaed {

const float MAX_SECONDS = 300.f; // a longer file is cut here
const int MAX_HITS = 64;         // the most hits kept
const int OVERVIEW = 2048;       // columns in the picture of the sample
const int SENSITIVITIES = 3;     // how readily a rise counts as a hit: low, middle, high

struct Sample {
	int channels = 0;        // 1 or 2
	float sampleRate = 0.f;  // of the file
	size_t frames = 0;
	std::vector<float> data[2]; // -1 to 1; a mono file has only data[0]
	bool cut = false;        // the file was longer than MAX_SECONDS
	float peak = 0.f;        // the largest sample, as a size

	// The picture: the least and the most in each of OVERVIEW equal parts.
	std::vector<float> low, high;
	// Where the hits are, in frames, in order, for each sensitivity. Never the
	// very start (which is always somewhere to play from) nor the very end.
	std::vector<uint32_t> hits[SENSITIVITIES];

	const float* left() const { return data[0].data(); }
	const float* right() const { return channels > 1 ? data[1].data() : data[0].data(); }
	float seconds() const { return sampleRate > 0.f ? (float) frames / sampleRate : 0.f; }
};

// Reads a WAV or AIFF file from its bytes. False, with a reason, if it is not
// one this can read; `sample` is then left empty. A file that stops short of
// what its header promises is read as far as it goes.
bool decode(const uint8_t* bytes, size_t size, Sample& sample, std::string& why);

// Makes the picture and finds the hits. decode() does this itself; it is here
// for a sample made some other way (the tests make theirs by hand).
void survey(Sample& sample);

// The hits alone, for one sensitivity (0 to SENSITIVITIES - 1).
std::vector<uint32_t> findHits(const Sample& sample, int sensitivity);

} // namespace snaed
