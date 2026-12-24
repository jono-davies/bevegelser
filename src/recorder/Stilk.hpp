// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Stilk: a stem recorder for Blandan. Each strip in use, the two effect
// returns and the mix, each to a WAV file of its own, all starting on the
// same sample. No Rack code here: the module in src/Stilk.cpp hands this a
// Moment every sample, and this puts it on the disk.
//
// The sound never waits for the disk. give() only copies the moment into a
// buffer; a thread of the recorder's own empties the buffer into the files.
// If the disk falls behind and the buffer fills, what could not be kept is
// written as silence, so the files stay in line with each other.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace stilk {

const int STRIPS = 24;                 // as Blandan has
const int SOURCES = STRIPS + 2;        // the strips, then return A and return B
const int RETURN_A = STRIPS, RETURN_B = STRIPS + 1;
const float FULL_SCALE = 10.f;         // volts for a sample of 1, as Rack's audio modules have it
const size_t BUFFER_MOMENTS = 96000;   // how much is held for the disk: two seconds at 48 kHz
const float SETTLE_SECONDS = 2.f;      // how often every file is made whole on the disk
const double RESERVE_BYTES = 500e6;    // a take is closed when the disk has less than this left
const uint64_t WAV_LIMIT = 0xFFFFFFFFull - 4096; // the most sound one WAV file can hold, in bytes

enum Stems { WET, DRY, BOTH, NUM_STEMS };
enum State { IDLE, RECORDING, SAVED, FAILED };
enum Trouble { NONE, NO_FOLDER, CANNOT_WRITE, DISK_FULL };

const char* stemsName(int stems);      // "WET", "DRY", "BOTH"
std::string sourceName(int source);    // "strip 01" ... "strip 24", "return A", "return B"
std::string clockTime(double seconds); // "00:03:12"
bool makeFolders(const std::string& path); // the folder and any above it that are missing
double freeBytes(const std::string& path); // left on the disk the folder is on; negative if it cannot be told

// ---------------------------------------------------------------- a file

// A WAV file being written: 16 bits (dithered), 24 bits, or 32-bit float.
class WavWriter {
public:
	WavWriter() {}
	~WavWriter() { close(); }
	WavWriter(const WavWriter&) = delete;
	WavWriter& operator=(const WavWriter&) = delete;

	bool open(const std::string& path, int channels, int sampleRate, int bits);
	bool write(const float* volts, size_t frames); // interleaved
	bool silence(size_t frames);
	// Brings the header up to date and puts everything on the disk: the file
	// is whole as it stands, whatever happens next.
	bool settle();
	bool close();
	// As a crash would leave it: nothing more is written, not even what was
	// waiting to be. For the tests.
	void abandon();

	bool isOpen() const { return file != NULL; }
	uint64_t frames() const { return written; }
	uint64_t bytes() const { return written * (uint64_t) (channels * (bits / 8)); }
	int frameBytes() const { return channels * (bits / 8); }

private:
	FILE* file = NULL;
	int channels = 0, bits = 0, rate = 0;
	uint64_t written = 0;
	uint32_t rng = 0x9E3779B9u;
	std::vector<uint8_t> scratch;
	bool header();
};

// ---------------------------------------------------------------- a take

// What the mixer hands over, each sample.
struct Moment {
	uint32_t used = 0;   // a bit for each source with a cable in it
	uint32_t stereo = 0; // a bit for each with two
	float wet[SOURCES][2];
	float dry[SOURCES][2];
	float mix[2];
};

struct Settings {
	std::string folder;  // where takes go, each in a folder of its own
	int stems = WET;
	int bits = 24;       // 16, 24 or 32 (float)
	bool returns = true; // the two returns are recorded
	bool mix = true;     // and the mix
};

struct Status {
	State state = IDLE;
	Trouble trouble = NONE;
	uint64_t frames = 0;   // given in this take (or the last)
	uint64_t dropped = 0;  // of those, how many the disk was too slow for
	int files = 0;         // open now, or written by the last take
	double free = -1.0;    // bytes left on the disk, when last looked at
	double rate = 0.0;     // bytes a second this take is using
	float sampleRate = 0.f;
};

class Recorder {
public:
	Recorder();
	~Recorder();
	Recorder(const Recorder&) = delete;
	Recorder& operator=(const Recorder&) = delete;

	// Not from the audio thread. Refused, and false, while a take is running.
	bool set(const Settings& settings);
	Settings settings() const;

	// From the audio thread, none of which waits for anything.
	// A take, from the next moment given. `mixOnly`: the mix and nothing
	// else, whatever the settings say of stems, returns and the mix.
	bool start(float sampleRate, bool mixOnly = false);
	void stop();
	void tick();                   // once a sample, whether or not there is a moment to give
	void give(const Moment& m);
	bool recording() const { return active.load(std::memory_order_relaxed); }

	// From anywhere.
	Status status() const;
	std::vector<std::string> takes() const; // the folders written so far, oldest first

	// For the tests.
	void wait();                       // until everything given has been dealt with
	void slow(int milliseconds) { slowBy.store(milliseconds); }
	void limit(uint64_t bytes) { fileLimit.store(bytes); }
	void reserve(double bytes) { reserveBytes.store(bytes); }
	void crash();                      // leaves the files as a crash would

private:
	enum Kind { K_FRAME = 1, K_START, K_STOP, K_GAP };
	struct Track {
		WavWriter file;
		std::string name;
		int source = 0, channels = 2;
		bool dry = false, mix = false;
		std::vector<float> waiting;
	};
	Track* wetTrack[SOURCES];
	Track* dryTrack[SOURCES];

	// The buffer between the audio thread and the writer: records of `stride`
	// words, written at head by the one, read at tail by the other.
	std::vector<float> ring;
	size_t stride = 0, capacity = 0;
	int ringStems = WET;
	std::atomic<size_t> head, tail;
	float* claim();               // room for one more record, or NULL
	void commit();
	static void put(float* record, int word, uint32_t value);
	static uint32_t get(const float* record, int word);
	void arrange(int stems);

	// The audio thread's own.
	std::atomic<bool> active, configuring, folderKnown, failed;
	bool startPending = false, stopPending = false;
	float startRate = 0.f;
	bool startMixOnly = false;
	uint64_t lost = 0;
	std::atomic<uint64_t> given, droppedCount;

	// The writer's.
	std::thread writer;
	std::mutex work;              // held while the writer is at the buffer or the files
	mutable std::mutex facts;     // over what set(), settings(), status() and takes() share with it
	std::atomic<bool> quit;
	std::atomic<int> slowBy;
	std::atomic<uint64_t> fileLimit;
	std::atomic<double> reserveBytes;
	Settings wanted, taking;
	std::vector<Track*> tracks;
	std::vector<std::string> folders, gaps;
	std::string folder, started, ended;
	bool open = false, onlyMix = false;
	float rate = 0.f;
	uint64_t length = 0, sinceSettle = 0, sinceLook = 0;
	std::atomic<int> stateNow, troubleNow, fileCount;
	std::atomic<double> freeNow, usingNow;
	std::atomic<float> rateNow;

	void run();
	void drain();
	void begin(float sampleRate, bool mixOnly);
	void frame(const float* record);
	void gap(uint64_t count);
	void finish(const char* why, State then, Trouble with);
	Track* track(int source, bool dry, bool mix, int channels);
	bool flush(Track& t);
	void notes(bool done);
	void fail(Trouble with);
};

} // namespace stilk
