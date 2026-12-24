// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "SampleFile.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace snaed {

namespace {

// ------------------------------------------------------------ reading bytes

struct Bytes {
	const uint8_t* p;
	size_t n;
	bool has(size_t at, size_t length) const { return at <= n && length <= n - at; }
	bool is(size_t at, const char* four) const { return has(at, 4) && std::memcmp(p + at, four, 4) == 0; }
	uint32_t u16le(size_t at) const { return (uint32_t) p[at] | ((uint32_t) p[at + 1] << 8); }
	uint32_t u16be(size_t at) const { return (uint32_t) p[at + 1] | ((uint32_t) p[at] << 8); }
	uint32_t u32le(size_t at) const { return u16le(at) | (u16le(at + 2) << 16); }
	uint32_t u32be(size_t at) const { return u16be(at + 2) | (u16be(at) << 16); }
};

// How one sample is written in the file.
enum Kind { U8, S8, S16LE, S16BE, S24LE, S24BE, S32LE, S32BE, F32LE, F32BE, F64LE, F64BE, UNKNOWN };

int bytesOf(Kind k) {
	switch (k) {
		case U8: case S8: return 1;
		case S16LE: case S16BE: return 2;
		case S24LE: case S24BE: return 3;
		case S32LE: case S32BE: case F32LE: case F32BE: return 4;
		case F64LE: case F64BE: return 8;
		default: return 0;
	}
}

inline float tidy(double v) {
	if (!(v == v) || v > 1e30 || v < -1e30) // not a number, or not a finite one
		return 0.f;
	return (float) std::max(-16.0, std::min(16.0, v));
}

inline float one(const uint8_t* p, Kind k) {
	switch (k) {
		case U8: return ((int) p[0] - 128) / 128.f;
		case S8: return (int8_t) p[0] / 128.f;
		case S16LE: return (int16_t) (p[0] | (p[1] << 8)) / 32768.f;
		case S16BE: return (int16_t) (p[1] | (p[0] << 8)) / 32768.f;
		case S24LE: return (float) ((int32_t) (((uint32_t) p[0] << 8) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 24)) / 2147483648.0);
		case S24BE: return (float) ((int32_t) (((uint32_t) p[2] << 8) | ((uint32_t) p[1] << 16) | ((uint32_t) p[0] << 24)) / 2147483648.0);
		case S32LE: return (float) ((int32_t) ((uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24)) / 2147483648.0);
		case S32BE: return (float) ((int32_t) ((uint32_t) p[3] | ((uint32_t) p[2] << 8) | ((uint32_t) p[1] << 16) | ((uint32_t) p[0] << 24)) / 2147483648.0);
		case F32LE: case F32BE: {
			uint32_t bits = k == F32LE ? ((uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24))
			                           : ((uint32_t) p[3] | ((uint32_t) p[2] << 8) | ((uint32_t) p[1] << 16) | ((uint32_t) p[0] << 24));
			float v;
			std::memcpy(&v, &bits, 4);
			return tidy(v);
		}
		case F64LE: case F64BE: {
			uint64_t bits = 0;
			for (int i = 0; i < 8; i++)
				bits |= (uint64_t) p[k == F64LE ? i : 7 - i] << (8 * i);
			double v;
			std::memcpy(&v, &bits, 8);
			return tidy(v);
		}
		default: return 0.f;
	}
}

// The 80-bit number an AIFF keeps its sample rate in.
double extended(const uint8_t* p) {
	int exponent = ((p[0] & 0x7f) << 8) | p[1];
	uint64_t mantissa = 0;
	for (int i = 0; i < 8; i++)
		mantissa = (mantissa << 8) | p[2 + i];
	if (exponent == 0 && mantissa == 0)
		return 0.0;
	if (exponent == 0x7fff)
		return 0.0;
	double v = std::ldexp((double) mantissa, exponent - 16383 - 63);
	return (p[0] & 0x80) ? -v : v;
}

struct Found {
	Kind kind = UNKNOWN;
	int channels = 0;
	double rate = 0.0;
	size_t at = 0, length = 0; // where the sound is in the file, in bytes
	size_t frames = 0;         // as the header counts them; 0 if it does not
	bool sound = false, described = false;
};

bool readWav(const Bytes& b, Found& f, std::string& why) {
	size_t at = 12;
	while (b.has(at, 8) && !(f.sound && f.described)) {
		size_t size = b.u32le(at + 4), body = at + 8;
		if (b.is(at, "fmt ")) {
			if (size < 16 || !b.has(body, 16)) {
				why = "its header is cut short";
				return false;
			}
			unsigned format = b.u16le(body);
			f.channels = (int) b.u16le(body + 2);
			f.rate = b.u32le(body + 4);
			unsigned bits = b.u16le(body + 14);
			if (format == 0xfffe && size >= 26 && b.has(body, 26))
				format = b.u16le(body + 24); // the kind is in the longer header
			int bytes = (int) (bits + 7) / 8;
			if (format == 1)
				f.kind = bytes == 1 ? U8 : bytes == 2 ? S16LE : bytes == 3 ? S24LE : bytes == 4 ? S32LE : UNKNOWN;
			else if (format == 3)
				f.kind = bytes == 4 ? F32LE : bytes == 8 ? F64LE : UNKNOWN;
			if (f.kind == UNKNOWN) {
				why = format == 1 || format == 3 ? "its samples are a size this cannot read" : "it is compressed, which this cannot read";
				return false;
			}
			f.described = true;
		}
		else if (b.is(at, "data")) {
			f.at = body;
			size_t left = b.n - body;
			f.length = size == 0 || size == 0xffffffffu ? left : std::min(size, left);
			f.sound = true;
		}
		if (size > b.n - body)
			break;
		at = body + size + (size & 1);
	}
	return true;
}

bool readAiff(const Bytes& b, Found& f, std::string& why) {
	bool compressed = b.is(8, "AIFC");
	size_t at = 12;
	bool little = false, floating = false;
	unsigned bits = 0;
	while (b.has(at, 8) && !(f.sound && f.described)) {
		size_t size = b.u32be(at + 4), body = at + 8;
		if (b.is(at, "COMM")) {
			if (size < 18 || !b.has(body, 18)) {
				why = "its header is cut short";
				return false;
			}
			f.channels = (int) b.u16be(body);
			f.frames = b.u32be(body + 2);
			bits = b.u16be(body + 6);
			f.rate = extended(b.p + body + 8);
			if (compressed && size >= 22 && b.has(body, 22)) {
				if (b.is(body + 18, "sowt"))
					little = true;
				else if (b.is(body + 18, "fl32") || b.is(body + 18, "FL32")) {
					floating = true;
					bits = 32;
				}
				else if (b.is(body + 18, "fl64") || b.is(body + 18, "FL64")) {
					floating = true;
					bits = 64;
				}
				else if (!(b.is(body + 18, "NONE") || b.is(body + 18, "twos") || b.is(body + 18, "in24") || b.is(body + 18, "in32"))) {
					why = "it is compressed, which this cannot read";
					return false;
				}
			}
			int bytes = (int) (bits + 7) / 8;
			if (floating)
				f.kind = bytes == 4 ? F32BE : F64BE;
			else if (little)
				f.kind = bytes == 1 ? S8 : bytes == 2 ? S16LE : bytes == 3 ? S24LE : bytes == 4 ? S32LE : UNKNOWN;
			else
				f.kind = bytes == 1 ? S8 : bytes == 2 ? S16BE : bytes == 3 ? S24BE : bytes == 4 ? S32BE : UNKNOWN;
			if (f.kind == UNKNOWN) {
				why = "its samples are a size this cannot read";
				return false;
			}
			f.described = true;
		}
		else if (b.is(at, "SSND")) {
			if (!b.has(body, 8)) {
				why = "its sound is cut short";
				return false;
			}
			size_t skip = b.u32be(body);
			size_t from = body + 8;
			size_t left = b.n - from;
			if (skip > left) {
				why = "its sound is cut short";
				return false;
			}
			f.at = from + skip;
			left -= skip;
			size_t claimed = size >= 8 + skip ? size - 8 - skip : 0;
			f.length = claimed == 0 ? left : std::min(claimed, left);
			f.sound = true;
		}
		if (size > b.n - body)
			break;
		at = body + size + (size & 1);
	}
	return true;
}

} // namespace

bool decode(const uint8_t* bytes, size_t size, Sample& sample, std::string& why) {
	sample = Sample();
	why.clear();
	if (!bytes || size < 12) {
		why = "it is empty, or too short to be a sound file";
		return false;
	}
	Bytes b{bytes, size};
	Found f;
	if (b.is(0, "RIFF") && b.is(8, "WAVE")) {
		if (!readWav(b, f, why))
			return false;
	}
	else if (b.is(0, "FORM") && (b.is(8, "AIFF") || b.is(8, "AIFC"))) {
		if (!readAiff(b, f, why))
			return false;
	}
	else {
		why = "it is not a WAV or an AIFF file";
		return false;
	}
	if (!f.described || !f.sound) {
		why = "there is no sound in it";
		return false;
	}
	if (f.channels < 1 || f.channels > 64) {
		why = "it has a number of channels this cannot read";
		return false;
	}
	if (!(f.rate >= 1000.0 && f.rate <= 768000.0)) {
		why = "it has a sample rate this cannot read";
		return false;
	}
	const size_t each = (size_t) bytesOf(f.kind), frame = each * (size_t) f.channels;
	size_t frames = f.length / frame;
	if (f.frames > 0)
		frames = std::min(frames, f.frames);
	if (frames == 0) {
		why = "there is no sound in it";
		return false;
	}
	const size_t most = (size_t) ((double) MAX_SECONDS * f.rate);
	if (frames > most) {
		frames = most;
		sample.cut = true;
	}

	sample.channels = f.channels > 1 ? 2 : 1;
	sample.sampleRate = (float) f.rate;
	sample.frames = frames;
	for (int c = 0; c < sample.channels; c++) {
		std::vector<float>& out = sample.data[c];
		out.resize(frames);
		const uint8_t* p = bytes + f.at + (size_t) c * each;
		for (size_t i = 0; i < frames; i++, p += frame)
			out[i] = one(p, f.kind);
	}
	survey(sample);
	return true;
}

void survey(Sample& s) {
	s.peak = 0.f;
	s.low.assign(OVERVIEW, 0.f);
	s.high.assign(OVERVIEW, 0.f);
	for (int k = 0; k < SENSITIVITIES; k++)
		s.hits[k].clear();
	if (s.frames == 0 || s.channels < 1)
		return;
	const float* l = s.left();
	const float* r = s.right();
	for (int col = 0; col < OVERVIEW; col++) {
		size_t from = (size_t) ((double) col * s.frames / OVERVIEW), to = (size_t) ((double) (col + 1) * s.frames / OVERVIEW);
		to = std::min(std::max(to, from + 1), s.frames);
		if (from >= s.frames)
			from = s.frames - 1;
		float least = l[from], top = l[from];
		for (size_t i = from; i < to; i++) {
			least = std::min(least, std::min(l[i], r[i]));
			top = std::max(top, std::max(l[i], r[i]));
		}
		s.low[col] = least;
		s.high[col] = top;
		s.peak = std::max(s.peak, std::max(std::fabs(least), std::fabs(top)));
	}
	for (int k = 0; k < SENSITIVITIES; k++)
		s.hits[k] = findHits(s, k);
}

// A hit is where the level rises suddenly above what it was just before. The
// level is taken in short steps; each step is compared with the dozen
// milliseconds ahead of it, the sharpest rises are kept, and each is then
// walked back to the sample where the rise begins.
std::vector<uint32_t> findHits(const Sample& s, int sensitivity) {
	std::vector<uint32_t> hits;
	if (s.frames == 0 || s.channels < 1 || s.sampleRate <= 0.f)
		return hits;
	static const double RISE[SENSITIVITIES] = {12.0, 8.0, 5.0}; // dB
	const double rise = RISE[std::max(0, std::min(SENSITIVITIES - 1, sensitivity))];
	const float* l = s.left();
	const float* r = s.right();
	const size_t hop = (size_t) std::max(1.0, std::floor(s.sampleRate * 0.0015 + 0.5));
	const size_t steps = s.frames / hop;
	if (steps < 12)
		return hits;

	std::vector<float> level(steps);
	float loudest = 0.f;
	for (size_t i = 0; i < steps; i++) {
		double sum = 0.0;
		for (size_t n = i * hop; n < (i + 1) * hop; n++) {
			double m = 0.5 * ((double) l[n] + (double) r[n]);
			sum += m * m;
		}
		level[i] = (float) std::sqrt(sum / hop);
		loudest = std::max(loudest, level[i]);
	}
	if (loudest <= 0.f)
		return hits;
	const double ground = std::max(1e-6, (double) loudest * 0.003);
	const int BEFORE = 8;
	std::vector<float> sharp(steps, 0.f);
	double before = 0.0; // the sum of the BEFORE steps ahead of this one
	for (size_t i = 0; i < steps; i++) {
		if (i >= 1) {
			before += level[i - 1];
			if (i > (size_t) BEFORE)
				before -= level[i - 1 - BEFORE];
			double was = before / std::min<size_t>(i, BEFORE);
			double now = std::max(level[i], i + 1 < steps ? level[i + 1] : level[i]);
			if (now > 0.01 * loudest)
				sharp[i] = (float) (20.0 * std::log10((now + ground) / (std::max(0.0, was) + ground)));
		}
	}

	// Those over the line that are the sharpest for 30 ms either way.
	struct Rise { size_t step; float sharp; };
	std::vector<Rise> rises;
	const size_t reach = 20;
	for (size_t i = 1; i < steps; i++) {
		if (sharp[i] < rise)
			continue;
		bool top = true;
		for (size_t j = i > reach ? i - reach : 0; j < std::min(steps, i + reach + 1) && top; j++)
			top = j == i || sharp[j] < sharp[i] || (sharp[j] == sharp[i] && j > i);
		if (top)
			rises.push_back({i, sharp[i]});
	}
	std::sort(rises.begin(), rises.end(), [](const Rise& a, const Rise& b) { return a.sharp > b.sharp; });

	const size_t margin = (size_t) (s.sampleRate * 0.02f), apart = (size_t) (s.sampleRate * 0.045f);
	const size_t ms = (size_t) std::max(1.f, s.sampleRate * 0.001f);
	auto size = [&](size_t n) { return std::fabs(0.5f * (l[n] + r[n])); };
	for (const Rise& rise : rises) {
		if ((int) hits.size() >= MAX_HITS)
			break;
		// Where in these few steps the rise begins.
		size_t from = rise.step >= 2 ? (rise.step - 2) * hop : 0, to = std::min(s.frames, (rise.step + 2) * hop);
		float top = 0.f, was = 0.f;
		for (size_t n = from; n < std::min(s.frames, to + 5 * ms); n++)
			top = std::max(top, size(n));
		for (size_t n = from > 3 * ms ? from - 3 * ms : 0; n < from; n++)
			was = std::max(was, size(n));
		size_t where = rise.step * hop;
		if (top > was) {
			const float line = was + 0.25f * (top - was);
			for (size_t n = from; n < to; n++) {
				if (size(n) > line) {
					where = n;
					break;
				}
			}
			// back to where the wave last crossed nothing, if that is close
			float m = 0.5f * (l[where] + r[where]);
			for (size_t back = 0; back < ms && where > 0; back++) {
				float previous = 0.5f * (l[where - 1] + r[where - 1]);
				if (std::fabs(m) < 0.02f * top || (m > 0.f) != (previous > 0.f) || previous == 0.f)
					break;
				where--;
				m = previous;
			}
		}
		if (where < margin || where + margin >= s.frames)
			continue;
		bool clear = true;
		for (uint32_t h : hits)
			clear = clear && (h > where ? h - where : where - h) >= apart;
		if (clear)
			hits.push_back((uint32_t) where);
	}
	std::sort(hits.begin(), hits.end());
	return hits;
}

} // namespace snaed
