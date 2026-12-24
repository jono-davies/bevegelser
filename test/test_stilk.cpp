// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for Stilk's recorder. Files are written to a folder under build/ and
// read back with Snæd's reader: what comes back has to be what went in, every
// file of a take has to be the same length and in line with the others, and
// a slow disk, a full one and a crash each have to leave files that are whole.
#include "../src/recorder/Stilk.hpp"
#include "../src/sampler/SampleFile.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace stilk;

static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}
static std::string f(const char* format, double a = 0, double b = 0, double c = 0, double d = 0) {
	char buffer[320];
	std::snprintf(buffer, sizeof buffer, format, a, b, c, d);
	return buffer;
}

// ---------------------------------------------------------------- files

static const std::string ROOT = "build/stilk-tmp";

static bool isFile(const std::string& path) {
	struct stat info;
	return stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode);
}
static long sizeOf(const std::string& path) {
	struct stat info;
	return stat(path.c_str(), &info) == 0 ? (long) info.st_size : -1;
}
static std::vector<std::string> list(const std::string& path) {
	std::vector<std::string> names;
	if (DIR* d = opendir(path.c_str())) {
		while (dirent* e = readdir(d))
			if (std::strcmp(e->d_name, ".") && std::strcmp(e->d_name, ".."))
				names.push_back(e->d_name);
		closedir(d);
	}
	std::sort(names.begin(), names.end());
	return names;
}
static void clear(const std::string& path) {
	for (const std::string& name : list(path)) {
		std::string each = path + "/" + name;
		struct stat info;
		if (stat(each.c_str(), &info) == 0 && S_ISDIR(info.st_mode))
			clear(each);
		else
			unlink(each.c_str());
	}
	rmdir(path.c_str());
}
static std::string text(const std::string& path) {
	std::string all;
	if (FILE* file = std::fopen(path.c_str(), "rb")) {
		char buffer[4096];
		size_t n;
		while ((n = std::fread(buffer, 1, sizeof buffer, file)) > 0)
			all.append(buffer, n);
		std::fclose(file);
	}
	return all;
}
// A file as volts, or nothing if it cannot be read.
static bool read(const std::string& path, snaed::Sample& s) {
	std::string bytes = text(path);
	std::string why;
	if (!snaed::decode((const uint8_t*) bytes.data(), bytes.size(), s, why))
		return false;
	for (int ch = 0; ch < s.channels; ch++)
		for (float& v : s.data[ch])
			v *= FULL_SCALE;
	return true;
}
static std::string fresh(const char* name) {
	std::string path = ROOT + "/" + name;
	clear(path);
	makeFolders(path);
	return path;
}

// What each source holds at each moment: something that says which source,
// which side and which sample it is, so that a file can be checked against
// where it should have come from.
static float wetAt(int source, int side, uint64_t i) { return 0.02f * (float) (source + 1) * (side ? -1.f : 1.f) + 0.001f * (float) (i % 1000); }
static float dryAt(int source, int side, uint64_t i) { return -0.03f * (float) (source + 1) * (side ? -1.f : 1.f) - 0.0005f * (float) (i % 2000); }
static Moment moment(uint64_t i, uint32_t used, uint32_t stereo) {
	Moment m;
	m.used = used;
	m.stereo = stereo;
	m.mix[0] = m.mix[1] = 0.f;
	for (int s = 0; s < SOURCES; s++) {
		for (int side = 0; side < 2; side++) {
			bool on = (used >> s) & 1u;
			m.wet[s][side] = on ? wetAt(s, side, i) : 0.f;
			m.dry[s][side] = on ? dryAt(s, side, i) : 0.f;
			m.mix[side] += m.wet[s][side];
		}
	}
	return m;
}
// Gives a stretch of a take, no faster than the writer can take it.
static void play(Recorder& r, uint64_t from, uint64_t count, uint32_t used, uint32_t stereo) {
	for (uint64_t i = from; i < from + count; i++) {
		r.tick();
		r.give(moment(i, used, stereo));
		if (i % 20000 == 19999)
			r.wait();
	}
}
static Settings settings(const std::string& folder, int stems = WET, int bits = 24) {
	Settings s;
	s.folder = folder;
	s.stems = stems;
	s.bits = bits;
	return s;
}

// ---------------------------------------------------------------- tests

TEST(names) {
	check(sourceName(0) == "strip 01" && sourceName(23) == "strip 24" && sourceName(RETURN_A) == "return A" && sourceName(RETURN_B) == "return B", "the sources are named for the files");
	check(clockTime(0) == "00:00:00" && clockTime(192.7) == "00:03:12" && clockTime(3600 * 5 + 61) == "05:01:01", "time reads in hours, minutes and seconds");
	check(std::string(stemsName(WET)) == "WET" && std::string(stemsName(BOTH)) == "BOTH", "and the kinds of stem have names");
	std::string deep = fresh("names") + "/a/b c/d";
	check(makeFolders(deep) && makeFolders(deep) && list(ROOT + "/names/a").size() == 1, "folders are made, with any above them that are missing");
	check(freeBytes(deep) > 1e6 && freeBytes(ROOT + "/nowhere/at/all") < 0.0, "and the room left on a disk can be asked");
}

TEST(wav_files) {
	std::string dir = fresh("wav");
	const int N = 5000;
	for (int bits : {16, 24, 32}) {
		for (int channels : {1, 2}) {
			std::vector<float> in((size_t) N * channels);
			for (int i = 0; i < N; i++)
				for (int ch = 0; ch < channels; ch++)
					in[(size_t) i * channels + ch] = i < 10 ? (i % 2 ? 12.f : -12.f) : 7.f * (float) std::sin(0.01 * i + ch) + (ch ? 0.5f : 0.f);
			std::string path = dir + f("/%.0f-%.0f.wav", bits, channels);
			WavWriter w;
			bool ok = w.open(path, channels, 44100, bits);
			ok = ok && w.write(in.data(), 2000) && w.settle();
			// As it stands part of the way through, the file is whole.
			snaed::Sample half;
			bool whole = read(path, half) && half.frames == 2000;
			ok = ok && w.write(in.data() + (size_t) 2000 * channels, N - 2000) && w.silence(300) && w.close();
			snaed::Sample s;
			bool back = read(path, s);
			double worst = 0.0, quiet = 0.0;
			bool stopped = true;
			if (back && s.frames == (size_t) N + 300) {
				for (int ch = 0; ch < channels; ch++) {
					for (int i = 10; i < N; i++)
						worst = std::max(worst, (double) std::fabs(s.data[ch][i] - in[(size_t) i * channels + ch]));
					for (int i = 0; i < 10; i++)
						stopped = stopped && std::fabs(std::fabs(s.data[ch][i]) - (bits == 32 ? 12.f : 10.f)) < 0.002f;
					for (int i = N; i < N + 300; i++)
						quiet = std::max(quiet, (double) std::fabs(s.data[ch][i]));
				}
			}
			const double step = bits == 16 ? 10.0 / 32768.0 : bits == 24 ? 10.0 / 8388608.0 : 0.0;
			const double allowed = bits == 16 ? 1.6 * step : bits == 24 ? 0.6 * step : 1e-6;
			check(ok && back && s.channels == channels && s.sampleRate == 44100.f && s.frames == (size_t) N + 300,
				f("%.0f bits, %.0f channels: the file is read back, as long as what was written", bits, channels));
			check(worst <= allowed && worst >= (bits == 32 ? 0.0 : 0.1 * step), f("  and it holds what was put in (out by %.7f V at most, %.7f allowed)", worst, allowed));
			check(stopped && quiet == 0.0, bits == 32 ? "  12 V is kept, and silence is silence" : "  anything over 10 V is stopped there, and silence is silence");
			check(whole && sizeOf(path) == (bits == 32 ? 56 : 44) + (long) (N + 300) * channels * bits / 8, "  whole part of the way through, and no longer than its sound and its header");
		}
	}
	WavWriter bad;
	check(!bad.open(dir + "/no/such/folder/x.wav", 2, 48000, 24) && !bad.open(dir + "/x.wav", 3, 48000, 24) && !bad.open(dir + "/x.wav", 2, 48000, 20) && !bad.isOpen(),
		"a file that cannot be made, or of a kind not written, is refused");
}

// Checks one file of a take against where it came from. `first` is the
// sample its source began at; before that it has to be silence.
static bool matches(const std::string& path, int channels, uint64_t frames, int source, bool dry, uint64_t first, double allowed, const std::vector<bool>* lostAt = NULL) {
	snaed::Sample s;
	if (!read(path, s) || s.channels != channels || s.frames != frames)
		return false;
	for (int ch = 0; ch < channels; ch++) {
		for (uint64_t i = 0; i < frames; i++) {
			float want = i < first || (lostAt && (*lostAt)[i]) ? 0.f : dry ? dryAt(source, ch, i) : wetAt(source, ch, i);
			if (std::fabs(s.data[ch][i] - want) > allowed)
				return false;
		}
	}
	return true;
}

TEST(a_take) {
	std::string dir = fresh("take");
	Recorder r;
	check(r.status().state == IDLE && !r.recording() && !r.start(48000.f) && r.status().trouble == NO_FOLDER, "with no folder chosen it will not start, and says why");
	check(r.set(settings(dir)), "a folder is chosen");
	const uint32_t used = (1u << 0) | (1u << 1) | (1u << 5) | (1u << RETURN_A), stereo = 1u << 1;
	const uint64_t N = 48000;
	check(r.start(48000.f) && r.recording() && !r.start(48000.f), "a take starts, and will not start twice");
	check(!r.set(settings(dir, BOTH)), "its settings cannot be changed while it runs");
	play(r, 0, N, used, stereo);
	Status during = r.status();
	r.stop();
	r.wait();
	Status after = r.status();
	std::vector<std::string> takes = r.takes();
	check(during.state == RECORDING && during.frames == N && during.files == 5 && std::fabs(during.rate - 5 * 6 * 48000.0) < 1.0 && during.free > 0.0,
		f("while it runs: %.0f files, %.0f bytes a second, and the room left on the disk", during.files, during.rate));
	check(!r.recording() && after.state == SAVED && after.files == 5 && after.dropped == 0 && takes.size() == 1, "stopped: saved, five files, nothing lost");
	if (takes.size() == 1) {
		const std::string& t = takes[0];
		std::vector<std::string> names = list(t);
		check(names == std::vector<std::string>({"mix.wav", "return A.wav", "strip 01.wav", "strip 02.wav", "strip 06.wav", "take.txt"}), "the strips in use, the return in use and the mix, each a file, in a folder of the take's own");
		const double fine = 0.6 * 10.0 / 8388607.0;
		check(matches(t + "/strip 01.wav", 2, N, 0, false, 0, fine) && matches(t + "/strip 02.wav", 2, N, 1, false, 0, fine) && matches(t + "/strip 06.wav", 2, N, 5, false, 0, fine) && matches(t + "/return A.wav", 2, N, RETURN_A, false, 0, fine),
			"each holds its own source, every one stereo and as long as the take");
		snaed::Sample mix, a, b, c, d;
		bool all = read(t + "/mix.wav", mix) && read(t + "/strip 01.wav", a) && read(t + "/strip 02.wav", b) && read(t + "/strip 06.wav", c) && read(t + "/return A.wav", d) && mix.frames == N;
		double worst = 0.0;
		for (uint64_t i = 0; all && i < N; i++)
			for (int ch = 0; ch < 2; ch++)
				worst = std::max(worst, (double) std::fabs(a.data[ch][i] + b.data[ch][i] + c.data[ch][i] + d.data[ch][i] - mix.data[ch][i]));
		check(all && worst < 5 * fine, f("the stems add up to the mix file (out by %.7f V at most)", worst));
		std::string notes = text(t + "/take.txt");
		check(notes.find("48000 Hz") != std::string::npos && notes.find("00:00:01 (48000 samples)") != std::string::npos && notes.find("strip 06.wav") != std::string::npos && notes.find("ended        stopped") != std::string::npos && notes.find("  none") != std::string::npos,
			"take.txt says what the take is");
	}
	// Again, at once: another folder, though the clock has not moved on.
	check(r.start(44100.f), "another take can follow at once");
	play(r, 0, 4410, 1u << 2, 0);
	r.stop();
	r.wait();
	takes = r.takes();
	check(takes.size() == 2 && takes[1] != takes[0] && matches(takes[1] + "/strip 03.wav", 2, 4410, 2, false, 0, 1e-5) && r.status().sampleRate == 44100.f, "in a folder of its own, at the rate it was made at");
	// Stopped before anything was given: nothing is made.
	check(r.start(48000.f), "a take started");
	r.stop();
	r.wait();
	check(!r.recording() && r.takes().size() == 2, "and stopped before a sample came makes nothing");
}

TEST(dry_and_both) {
	std::string dir = fresh("dry");
	const uint32_t used = (1u << 3) | (1u << 4) | (1u << RETURN_B), stereo = (1u << 4) | (1u << RETURN_B);
	const uint64_t N = 9000;
	{
		Recorder r;
		Settings s = settings(dir, DRY, 32);
		r.set(s);
		r.start(96000.f);
		play(r, 0, N, used, stereo);
		r.stop();
		r.wait();
		std::string t = r.takes().empty() ? "" : r.takes()[0];
		check(list(t) == std::vector<std::string>({"mix.wav", "return B dry.wav", "strip 04 dry.wav", "strip 05 dry.wav", "take.txt"}), "dry: the files say so in their names");
		check(matches(t + "/strip 04 dry.wav", 1, N, 3, true, 0, 1e-6) && matches(t + "/strip 05 dry.wav", 2, N, 4, true, 0, 1e-6) && matches(t + "/return B dry.wav", 2, N, RETURN_B, true, 0, 1e-6),
			"a strip with one cable is one channel, with two it is two, and each is what came in");
		snaed::Sample mix;
		check(read(t + "/mix.wav", mix) && mix.frames == N && mix.sampleRate == 96000.f && std::fabs(mix.data[0][100] - (wetAt(3, 0, 100) + wetAt(4, 0, 100) + wetAt(RETURN_B, 0, 100))) < 1e-5f, "the mix is still the mix");
	}
	{
		Recorder r;
		Settings s = settings(dir + "/both", BOTH, 16);
		s.returns = false;
		s.mix = false;
		r.set(s);
		r.start(48000.f);
		play(r, 0, N, used, stereo);
		r.stop();
		r.wait();
		std::string t = r.takes().empty() ? "" : r.takes()[0];
		const double coarse = 1.6 * 10.0 / 32767.0;
		check(list(t) == std::vector<std::string>({"strip 04 dry.wav", "strip 04.wav", "strip 05 dry.wav", "strip 05.wav", "take.txt"}), "both, with the returns and the mix left out: wet and dry beside each other, and nothing else");
		check(matches(t + "/strip 04.wav", 2, N, 3, false, 0, coarse) && matches(t + "/strip 04 dry.wav", 1, N, 3, true, 0, coarse) && matches(t + "/strip 05 dry.wav", 2, N, 4, true, 0, coarse), "and each is its own");
		check(r.status().files == 4 && text(t + "/take.txt").find("wet and dry") != std::string::npos, "four files, and take.txt says which kind");
	}
}

TEST(mix_only) {
	std::string dir = fresh("mixonly");
	Recorder r;
	// Whatever the settings say: both kinds of stem, and the mix left out.
	Settings s = settings(dir, BOTH, 24);
	s.mix = false;
	r.set(s);
	const uint32_t used = 0x7 | (1u << RETURN_A) | (1u << RETURN_B), stereo = 0x2;
	const uint64_t N = 20000;
	check(r.start(48000.f, true), "a take of the mix only starts");
	play(r, 0, N, used, stereo);
	Status during = r.status();
	r.stop();
	r.wait();
	std::string t = r.takes().empty() ? "" : r.takes()[0];
	snaed::Sample mix;
	bool right = read(t + "/mix.wav", mix) && mix.frames == N && mix.channels == 2;
	for (uint64_t i = 0; right && i < N; i += 7) {
		float want = 0.f;
		for (int k : {0, 1, 2, (int) RETURN_A, (int) RETURN_B})
			want += wetAt(k, 1, i);
		right = std::fabs(mix.data[1][i] - want) < 1e-5f;
	}
	check(list(t) == std::vector<std::string>({"mix.wav", "take.txt"}) && right, "the mix and nothing else, though five sources had cables and the settings asked for stems and no mix");
	check(during.files == 1 && std::fabs(during.rate - 6 * 48000.0) < 1.0 && r.status().state == SAVED && text(t + "/take.txt").find("the mix only") != std::string::npos, "one file, the disk used at one file's rate, and take.txt says so");
	// Kept across a file's limit, and gone with the next take.
	r.limit(6 * 8000);
	r.start(48000.f, true);
	play(r, 0, N, used, stereo);
	r.stop();
	r.wait();
	std::vector<std::string> takes = r.takes();
	bool only = takes.size() == 4;
	for (size_t k = 1; only && k < takes.size(); k++)
		only = list(takes[k]) == std::vector<std::string>({"mix.wav", "take.txt"});
	check(only, "a mix-only take that passes a file's limit goes on as mix only");
	r.limit(WAV_LIMIT);
	r.start(48000.f);
	play(r, 0, 1000, 0x1, 0);
	r.stop();
	r.wait();
	takes = r.takes();
	check(takes.size() == 5 && list(takes[4]) == std::vector<std::string>({"strip 01 dry.wav", "strip 01.wav", "take.txt"}), "and the take after it is by the settings again");
}

TEST(in_line) {
	std::string dir = fresh("line");
	Recorder r;
	r.set(settings(dir, BOTH, 32));
	r.start(48000.f);
	// Two strips from the start; a third patched a third of the way through,
	// a return after that; one of the first unpatched near the end.
	const uint64_t A = 30000, B = 50000, C = 70000, N = 90000;
	play(r, 0, A, 0x3, 0x1);
	play(r, A, B - A, 0x7, 0x5);
	play(r, B, C - B, 0x7 | (1u << RETURN_A), 0x5);
	play(r, C, N - C, 0x6 | (1u << RETURN_A), 0x5);
	r.stop();
	r.wait();
	std::string t = r.takes().empty() ? "" : r.takes()[0];
	bool same = true;
	int files = 0;
	for (const std::string& name : list(t)) {
		if (name == "take.txt")
			continue;
		snaed::Sample s;
		same = read(t + "/" + name, s) && s.frames == N && same;
		files++;
	}
	check(files == 9 && same, f("every file of a take is the same length, whenever its cable went in (%.0f files)", files));
	check(matches(t + "/strip 03.wav", 2, N, 2, false, A, 1e-6) && matches(t + "/strip 03 dry.wav", 2, N, 2, true, A, 1e-6) && matches(t + "/return A.wav", 2, N, RETURN_A, false, B, 1e-6),
		"one patched during the take has silence before, and is in line with the rest from the sample it began");
	snaed::Sample gone;
	check(read(t + "/strip 01.wav", gone) && gone.data[0][C - 1] != 0.f && gone.data[0][C] == 0.f && gone.data[0][N - 1] == 0.f, "one unpatched during the take goes on as silence");
}

TEST(slow_disk) {
	std::string dir = fresh("slow");
	Recorder r;
	r.set(settings(dir, WET, 32));
	r.slow(120);
	r.start(48000.f);
	// Far faster than the writer is let work: the buffer fills, and what
	// cannot be kept is counted.
	const uint64_t N = 400000;
	std::vector<bool> lostAt(N, false);
	uint64_t before = 0;
	for (uint64_t i = 0; i < N; i++) {
		r.tick();
		r.give(moment(i, 0x1, 0x1));
		uint64_t dropped = r.status().dropped;
		if (dropped != before)
			lostAt[i] = true;
		before = dropped;
		if (i % 150000 == 149999)
			std::this_thread::sleep_for(std::chrono::milliseconds(300));
	}
	r.stop();
	for (int i = 0; i < 4000 && r.recording(); i++) {
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
		r.tick();
	}
	r.slow(0);
	r.wait();
	Status s = r.status();
	std::string t = r.takes().empty() ? "" : r.takes()[0];
	uint64_t lost = 0;
	for (bool each : lostAt)
		lost += each;
	check(s.dropped > 1000 && s.dropped == lost && s.frames == N && s.state == SAVED && !r.recording(), f("a disk too slow: %.0f of %.0f samples could not be kept, and it says so", (double) s.dropped, (double) N));
	check(matches(t + "/strip 01.wav", 2, N, 0, false, 0, 1e-6, &lostAt) && matches(t + "/mix.wav", 2, N, 0, false, 0, 1e-6, &lostAt),
		"the files are as long as the take, silent where it was lost, and in line everywhere else");
	check(text(t + "/take.txt").find("could not keep up") != std::string::npos, "and take.txt says where");
}

TEST(cut_off) {
	std::string dir = fresh("cut");
	Recorder r;
	r.set(settings(dir, BOTH, 24));
	r.start(48000.f);
	const uint64_t N = 5 * 48000 + 1000;
	play(r, 0, N, 0x3, 0x2);
	r.wait();
	r.crash();
	std::string t = r.takes().empty() ? "" : r.takes()[0];
	bool whole = true;
	uint64_t least = N, most = 0;
	int files = 0;
	for (const std::string& name : list(t)) {
		if (name == "take.txt")
			continue;
		snaed::Sample s;
		whole = read(t + "/" + name, s) && whole;
		least = std::min<uint64_t>(least, s.frames);
		most = std::max<uint64_t>(most, s.frames);
		files++;
	}
	check(files == 5 && whole && least == most && least >= N - 2 * 48000 - 20000 && least <= N, f("a take cut off without being closed: every file still opens, all the same length, %.2f s of %.2f", least / 48000.0, N / 48000.0));
	check(matches(t + "/strip 02 dry.wav", 2, least, 1, true, 0, 1e-5), "and what is there is right");
	check(text(t + "/take.txt").find("cut off") != std::string::npos, "take.txt was there from the start, and says what a cut-off take is");
	r.tick();
	check(!r.recording(), "the recorder knows the take is over");
}

TEST(limits) {
	// A file as large as a WAV can be: the take goes on in another folder.
	std::string dir = fresh("limits");
	{
		Recorder r;
		r.set(settings(dir, WET, 16));
		r.limit(40000); // bytes: 10000 samples of stereo at 16 bits
		r.start(48000.f);
		const uint64_t N = 25000;
		play(r, 0, N, 0x1, 0x1);
		r.stop();
		r.wait();
		std::vector<std::string> takes = r.takes();
		uint64_t total = 0;
		bool right = takes.size() == 3;
		for (size_t k = 0; right && k < takes.size(); k++) {
			snaed::Sample s;
			right = read(takes[k] + "/strip 01.wav", s) && s.frames == (k < 2 ? 10000u : 5000u);
			for (uint64_t i = 0; right && i < s.frames; i += 97)
				right = std::fabs(s.data[0][i] - wetAt(0, 0, total + i)) < 1.6f * 10.f / 32767.f;
			total += s.frames;
		}
		check(right && total == N, f("a file at its limit: the take goes on in the next folder, and not a sample is lost between them (%.0f folders)", (double) takes.size()));
		check(takes.size() == 3 && text(takes[0] + "/take.txt").find("goes on in the next folder") != std::string::npos && r.status().state == SAVED, "and take.txt says so");
	}
	// A disk nearly full: the take is closed, and is whole.
	{
		Recorder r;
		r.set(settings(dir + "/full"));
		r.reserve(1e30);
		r.start(48000.f);
		play(r, 0, 60000, 0x1, 0x1);
		r.wait();
		r.tick();
		Status s = r.status();
		std::string t = r.takes().empty() ? "" : r.takes()[0];
		snaed::Sample file;
		check(!r.recording() && s.state == FAILED && s.trouble == DISK_FULL, "a disk nearly full: the take is stopped, and it says why");
		check(read(t + "/strip 01.wav", file) && file.frames >= 48000 && file.frames <= 60000 && text(t + "/take.txt").find("nearly full") != std::string::npos, "and what was taken is whole");
		r.reserve(RESERVE_BYTES);
		check(r.start(48000.f), "with room again, another take starts");
		play(r, 0, 100, 0x1, 0x1);
		r.stop();
		r.wait();
		check(r.status().state == SAVED && r.status().trouble == NONE, "and is saved");
	}
	// Somewhere that cannot be written.
	{
		std::string blocked = dir + "/blocked";
		if (FILE* file = std::fopen(blocked.c_str(), "w"))
			std::fclose(file);
		Recorder r;
		r.set(settings(blocked));
		r.start(48000.f);
		play(r, 0, 100, 0x1, 0x1);
		r.wait();
		r.tick();
		check(isFile(blocked) && !r.recording() && r.status().state == FAILED && r.status().trouble == CANNOT_WRITE, "a folder that cannot be made: no take, and it says why");
	}
}

TEST(taken_away) {
	// The recorder removed while a take runs: the take is closed properly.
	std::string dir = fresh("away");
	std::string t;
	{
		Recorder r;
		r.set(settings(dir));
		r.start(48000.f);
		play(r, 0, 12345, 0x1, 0x1);
		r.wait();
		t = r.takes().empty() ? "" : r.takes()[0];
	}
	check(matches(t + "/strip 01.wav", 2, 12345, 0, false, 0, 1e-5) && text(t + "/take.txt").find("taken away") != std::string::npos, "the recorder taken away during a take: the take is closed, whole");
}

TEST(cost) {
	std::string dir = fresh("cost");
	Recorder r;
	r.set(settings(dir, BOTH, 24));
	r.start(48000.f);
	Moment m = moment(0, 0x3FFFFFF, 0x3FFFFFF);
	const int N = 480000;
	auto t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < N; i++) {
		r.tick();
		r.give(m);
		if (i % 48000 == 47999) {
			auto pause = std::chrono::steady_clock::now();
			r.wait();
			t0 += std::chrono::steady_clock::now() - pause;
		}
	}
	double each = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / N;
	auto w0 = std::chrono::steady_clock::now();
	r.stop();
	r.wait();
	double writing = std::chrono::duration<double>(std::chrono::steady_clock::now() - w0).count();
	std::printf("  the audio thread's share, 24 strips and both returns, wet and dry: %.0f ns a sample, %.2f%% of one core at 48 kHz (closing %.0f files took %.0f ms)\n", each * 1e9, each * 48000.0 * 100.0, (double) r.status().files, writing * 1e3);
	check(each * 48000.0 < 0.05 && r.status().dropped == 0 && r.status().files == 53, "handing over a sample costs the audio thread next to nothing");
}

int main() {
	makeFolders(ROOT);
	RUN(names);
	RUN(wav_files);
	RUN(a_take);
	RUN(dry_and_both);
	RUN(mix_only);
	RUN(in_line);
	RUN(slow_disk);
	RUN(cut_off);
	RUN(limits);
	RUN(taken_away);
	RUN(cost);
	clear(ROOT);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
