// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Stilk.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <sys/statvfs.h>
#endif

namespace stilk {

// ---------------------------------------------------------------- names

const char* stemsName(int stems) {
	static const char* const names[NUM_STEMS] = {"WET", "DRY", "BOTH"};
	return names[stems < 0 || stems >= NUM_STEMS ? 0 : stems];
}

std::string sourceName(int source) {
	char text[32];
	if (source == RETURN_A)
		return "return A";
	if (source == RETURN_B)
		return "return B";
	std::snprintf(text, sizeof text, "strip %02d", std::max(0, std::min(STRIPS - 1, source)) + 1);
	return text;
}

std::string clockTime(double seconds) {
	if (!(seconds > 0.0))
		seconds = 0.0;
	uint64_t whole = (uint64_t) seconds;
	char text[32];
	std::snprintf(text, sizeof text, "%02u:%02u:%02u", (unsigned) (whole / 3600), (unsigned) (whole / 60 % 60), (unsigned) (whole % 60));
	return text;
}

static bool isFolder(const std::string& path) {
	struct stat info;
	return stat(path.c_str(), &info) == 0 && (info.st_mode & S_IFMT) == S_IFDIR;
}

static bool exists(const std::string& path) {
	struct stat info;
	return stat(path.c_str(), &info) == 0;
}

bool makeFolders(const std::string& path) {
	if (path.empty())
		return false;
	for (size_t at = 1; at <= path.size(); at++) {
		if (at < path.size() && path[at] != '/' && path[at] != '\\')
			continue;
		std::string part = path.substr(0, at);
		if (part.empty() || part.back() == ':' || isFolder(part))
			continue;
#ifdef _WIN32
		_mkdir(part.c_str());
#else
		mkdir(part.c_str(), 0755);
#endif
	}
	return isFolder(path);
}

double freeBytes(const std::string& path) {
#ifdef _WIN32
	ULARGE_INTEGER left;
	if (!GetDiskFreeSpaceExA(path.c_str(), &left, NULL, NULL))
		return -1.0;
	return (double) left.QuadPart;
#else
	struct statvfs info;
	if (statvfs(path.c_str(), &info) != 0)
		return -1.0;
	return (double) info.f_bavail * (double) info.f_frsize;
#endif
}

static void now(std::string& name, std::string& said) {
	std::time_t t = std::time(NULL);
	std::tm parts;
#ifdef _WIN32
	localtime_s(&parts, &t);
#else
	localtime_r(&t, &parts);
#endif
	char text[64];
	std::strftime(text, sizeof text, "%Y-%m-%d %H.%M.%S", &parts);
	name = text;
	std::strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", &parts);
	said = text;
}

// ---------------------------------------------------------------- a file

static void put16(uint8_t* at, uint32_t v) {
	at[0] = (uint8_t) v;
	at[1] = (uint8_t) (v >> 8);
}
static void put32(uint8_t* at, uint32_t v) {
	put16(at, v);
	put16(at + 2, v >> 16);
}

bool WavWriter::header() {
	// PCM has the plain 44 bytes; float says so, and has the chunk that kind
	// is asked to carry.
	const bool real = bits == 32;
	const uint64_t data = bytes();
	const uint32_t size = (uint32_t) std::min<uint64_t>(data, 0xFFFFFFFFull - 64);
	uint8_t h[56];
	std::memcpy(h, "RIFF", 4);
	put32(h + 4, size + (real ? 48 : 36));
	std::memcpy(h + 8, "WAVEfmt ", 8);
	put32(h + 16, 16);
	put16(h + 20, real ? 3 : 1);
	put16(h + 22, (uint32_t) channels);
	put32(h + 24, (uint32_t) rate);
	put32(h + 28, (uint32_t) (rate * frameBytes()));
	put16(h + 32, (uint32_t) frameBytes());
	put16(h + 34, (uint32_t) bits);
	size_t length = 36;
	if (real) {
		std::memcpy(h + 36, "fact", 4);
		put32(h + 40, 4);
		put32(h + 44, (uint32_t) std::min<uint64_t>(written, 0xFFFFFFFFull));
		length = 48;
	}
	std::memcpy(h + length, "data", 4);
	put32(h + length + 4, size);
	length += 8;
	if (std::fseek(file, 0, SEEK_SET) != 0)
		return false;
	bool ok = std::fwrite(h, 1, length, file) == length;
	return std::fseek(file, 0, SEEK_END) == 0 && ok;
}

bool WavWriter::open(const std::string& path, int channelCount, int sampleRate, int bitDepth) {
	close();
	if (channelCount < 1 || channelCount > 2 || sampleRate < 1 || (bitDepth != 16 && bitDepth != 24 && bitDepth != 32))
		return false;
	file = std::fopen(path.c_str(), "wb");
	if (!file)
		return false;
	std::setvbuf(file, NULL, _IOFBF, 1 << 16);
	channels = channelCount;
	rate = sampleRate;
	bits = bitDepth;
	written = 0;
	if (!header() || std::fflush(file) != 0) {
		std::fclose(file);
		file = NULL;
		return false;
	}
	return true;
}

bool WavWriter::write(const float* volts, size_t frames) {
	if (!file)
		return false;
	const size_t count = frames * (size_t) channels, each = (size_t) bits / 8;
	scratch.resize(count * each);
	uint8_t* at = scratch.data();
	for (size_t i = 0; i < count; i++, at += each) {
		float v = volts[i] / FULL_SCALE;
		if (!std::isfinite(v))
			v = 0.f;
		if (bits == 32) {
			std::memcpy(at, &v, 4);
		}
		else if (bits == 24) {
			// A sample of 1 is two to the twenty-third, as those who read
			// these files take it to be; the very top is one step short.
			int32_t s = (int32_t) std::max(-8388608.0, std::min(8388607.0, (double) std::lrint((double) v * 8388608.0)));
			at[0] = (uint8_t) s;
			at[1] = (uint8_t) (s >> 8);
			at[2] = (uint8_t) (s >> 16);
		}
		else {
			// Dither: two dice, so that what is lost in sixteen bits is a
			// steady hiss and not something that follows the sound.
			rng = rng * 1664525u + 1013904223u;
			double a = (double) (rng >> 8) / 16777216.0;
			rng = rng * 1664525u + 1013904223u;
			double b = (double) (rng >> 8) / 16777216.0;
			double x = std::floor((double) v * 32768.0 + (a - b) + 0.5);
			int32_t s = (int32_t) std::max(-32768.0, std::min(32767.0, x));
			at[0] = (uint8_t) s;
			at[1] = (uint8_t) (s >> 8);
		}
	}
	if (std::fwrite(scratch.data(), 1, scratch.size(), file) != scratch.size())
		return false;
	written += frames;
	return true;
}

bool WavWriter::silence(size_t frames) {
	if (!file)
		return false;
	static const uint8_t nothing[4096] = {};
	uint64_t left = (uint64_t) frames * (uint64_t) frameBytes();
	while (left > 0) {
		size_t some = (size_t) std::min<uint64_t>(left, sizeof nothing);
		if (std::fwrite(nothing, 1, some, file) != some)
			return false;
		left -= some;
	}
	written += frames;
	return true;
}

bool WavWriter::settle() {
	if (!file)
		return false;
	bool ok = header();
	return std::fflush(file) == 0 && ok;
}

bool WavWriter::close() {
	if (!file)
		return true;
	bool ok = header();
	ok = std::fclose(file) == 0 && ok;
	file = NULL;
	return ok;
}

void WavWriter::abandon() {
	file = NULL; // left open and unfinished, as a crash would leave it
}

// ---------------------------------------------------------------- the buffer

// A record is four words (what it is, which sources have cables, which have
// two, and a count) and then the sound: the wet sources, or the dry, or
// both, and the mix.
void Recorder::put(float* record, int word, uint32_t value) { std::memcpy(record + word, &value, 4); }
uint32_t Recorder::get(const float* record, int word) {
	uint32_t value;
	std::memcpy(&value, record + word, 4);
	return value;
}

void Recorder::arrange(int stems) {
	ringStems = stems;
	stride = 4 + (size_t) (stems == BOTH ? 4 : 2) * SOURCES + 2;
	capacity = BUFFER_MOMENTS;
	ring.assign(stride * capacity, 0.f);
	head.store(0);
	tail.store(0);
}

float* Recorder::claim() {
	size_t h = head.load(std::memory_order_relaxed);
	if (h - tail.load(std::memory_order_acquire) >= capacity)
		return NULL;
	return &ring[(h % capacity) * stride];
}

void Recorder::commit() { head.store(head.load(std::memory_order_relaxed) + 1, std::memory_order_release); }

// ---------------------------------------------------------------- the audio thread's side

Recorder::Recorder() {
	head.store(0);
	tail.store(0);
	active.store(false);
	configuring.store(false);
	folderKnown.store(false);
	failed.store(false);
	given.store(0);
	droppedCount.store(0);
	quit.store(false);
	slowBy.store(0);
	fileLimit.store(WAV_LIMIT);
	reserveBytes.store(RESERVE_BYTES);
	stateNow.store(IDLE);
	troubleNow.store(NONE);
	fileCount.store(0);
	freeNow.store(-1.0);
	usingNow.store(0.0);
	rateNow.store(0.f);
	for (int s = 0; s < SOURCES; s++)
		wetTrack[s] = dryTrack[s] = NULL;
	arrange(WET);
	writer = std::thread([this] { run(); });
}

Recorder::~Recorder() {
	quit.store(true);
	if (writer.joinable())
		writer.join();
}

bool Recorder::set(const Settings& settings) {
	// Either this sees a take running, or a take starting sees this: never
	// neither.
	configuring.store(true);
	if (active.load()) {
		configuring.store(false);
		return false;
	}
	wait();
	{
		std::lock_guard<std::mutex> hold(work);
		std::lock_guard<std::mutex> lock(facts);
		wanted = settings;
		wanted.stems = std::max(0, std::min(NUM_STEMS - 1, settings.stems));
		if (wanted.bits != 16 && wanted.bits != 32)
			wanted.bits = 24;
		folderKnown.store(!wanted.folder.empty());
		if (wanted.stems != ringStems)
			arrange(wanted.stems);
	}
	configuring.store(false);
	return true;
}

Settings Recorder::settings() const {
	std::lock_guard<std::mutex> lock(facts);
	return wanted;
}

bool Recorder::start(float sampleRate, bool mixOnly) {
	if (active.load() || configuring.load())
		return false;
	if (!folderKnown.load()) {
		stateNow.store(FAILED);
		troubleNow.store(NO_FOLDER);
		return false;
	}
	active.store(true);
	if (configuring.load()) {
		active.store(false);
		return false;
	}
	failed.store(false);
	startPending = true;
	stopPending = false;
	startRate = sampleRate;
	startMixOnly = mixOnly;
	lost = 0;
	given.store(0);
	droppedCount.store(0);
	troubleNow.store(NONE);
	return true;
}

void Recorder::stop() {
	if (!active.load(std::memory_order_relaxed))
		return;
	stopPending = true;
	tick();
}

void Recorder::tick() {
	if (!active.load(std::memory_order_relaxed))
		return;
	if (failed.load(std::memory_order_relaxed)) {
		// The writer has closed the take itself.
		startPending = stopPending = false;
		active.store(false);
		return;
	}
	if (!stopPending)
		return;
	if (startPending) {
		// Stopped before it began.
		startPending = stopPending = false;
		active.store(false);
		return;
	}
	if (lost > 0) {
		float* r = claim();
		if (!r)
			return;
		put(r, 0, K_GAP);
		put(r, 3, (uint32_t) std::min<uint64_t>(lost, 0xFFFFFFFFull));
		commit();
		lost = 0;
	}
	float* r = claim();
	if (!r)
		return;
	put(r, 0, K_STOP);
	commit();
	stopPending = false;
	active.store(false);
}

void Recorder::give(const Moment& m) {
	if (!active.load(std::memory_order_relaxed) || stopPending || failed.load(std::memory_order_relaxed))
		return;
	if (startPending) {
		float* r = claim();
		if (!r)
			return;
		put(r, 0, K_START);
		std::memcpy(r + 1, &startRate, 4);
		put(r, 3, startMixOnly ? 1u : 0u);
		commit();
		startPending = false;
	}
	given.fetch_add(1, std::memory_order_relaxed);
	if (lost > 0) {
		float* r = claim();
		if (!r) {
			lost++;
			droppedCount.fetch_add(1, std::memory_order_relaxed);
			return;
		}
		put(r, 0, K_GAP);
		put(r, 3, (uint32_t) std::min<uint64_t>(lost, 0xFFFFFFFFull));
		commit();
		lost = 0;
	}
	float* r = claim();
	if (!r) {
		lost++;
		droppedCount.fetch_add(1, std::memory_order_relaxed);
		return;
	}
	put(r, 0, K_FRAME);
	put(r, 1, m.used);
	put(r, 2, m.stereo);
	float* p = r + 4;
	if (ringStems != DRY) {
		std::memcpy(p, m.wet, sizeof m.wet);
		p += 2 * SOURCES;
	}
	if (ringStems != WET) {
		std::memcpy(p, m.dry, sizeof m.dry);
		p += 2 * SOURCES;
	}
	p[0] = m.mix[0];
	p[1] = m.mix[1];
	commit();
}

Status Recorder::status() const {
	Status s;
	s.state = active.load() ? RECORDING : (State) stateNow.load();
	s.trouble = (Trouble) troubleNow.load();
	s.frames = given.load();
	s.dropped = droppedCount.load();
	s.files = fileCount.load();
	s.free = freeNow.load();
	s.rate = usingNow.load();
	s.sampleRate = rateNow.load();
	return s;
}

std::vector<std::string> Recorder::takes() const {
	std::lock_guard<std::mutex> lock(facts);
	return folders;
}

void Recorder::wait() {
	for (;;) {
		{
			std::lock_guard<std::mutex> hold(work);
			if (tail.load() == head.load())
				return;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
}

void Recorder::crash() {
	std::lock_guard<std::mutex> hold(work);
	for (Track* t : tracks) {
		t->file.abandon();
		delete t;
	}
	tracks.clear();
	for (int s = 0; s < SOURCES; s++)
		wetTrack[s] = dryTrack[s] = NULL;
	open = false;
	failed.store(true);
}

// ---------------------------------------------------------------- the writer

void Recorder::run() {
	while (!quit.load()) {
		{
			std::lock_guard<std::mutex> hold(work);
			drain();
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(2 + slowBy.load()));
	}
	std::lock_guard<std::mutex> hold(work);
	drain();
	if (open)
		finish("the recorder was taken away", SAVED, NONE);
}

void Recorder::drain() {
	size_t t = tail.load(std::memory_order_relaxed);
	size_t h = head.load(std::memory_order_acquire);
	while (t != h) {
		const float* r = &ring[(t % capacity) * stride];
		switch (get(r, 0)) {
			case K_START: {
				float sampleRate;
				std::memcpy(&sampleRate, r + 1, 4);
				begin(sampleRate, get(r, 3) != 0);
			} break;
			case K_FRAME:
				if (open)
					frame(r);
				break;
			case K_GAP:
				if (open)
					gap(get(r, 3));
				break;
			case K_STOP:
				if (open)
					finish("stopped", SAVED, NONE);
				break;
			default:
				break;
		}
		t++;
		tail.store(t, std::memory_order_release);
	}
	if (!open)
		return;
	for (Track* track : tracks) {
		if (!flush(*track)) {
			fail(CANNOT_WRITE);
			return;
		}
	}
	if ((float) sinceSettle >= SETTLE_SECONDS * rate) {
		sinceSettle = 0;
		for (Track* track : tracks)
			track->file.settle();
	}
	if ((float) sinceLook >= rate) {
		sinceLook = 0;
		double left = freeBytes(folder);
		freeNow.store(left);
		if (left >= 0.0 && left < reserveBytes.load()) {
			finish("stopped: the disk was nearly full", FAILED, DISK_FULL);
			failed.store(true);
		}
	}
}

void Recorder::fail(Trouble with) {
	if (open)
		finish("stopped: the files could not be written", FAILED, with);
	stateNow.store(FAILED);
	troubleNow.store(with);
	failed.store(true);
}

void Recorder::begin(float sampleRate, bool mixOnly) {
	if (open)
		finish("another take was begun", SAVED, NONE);
	{
		std::lock_guard<std::mutex> lock(facts);
		taking = wanted;
	}
	rate = sampleRate;
	onlyMix = mixOnly;
	rateNow.store(sampleRate);
	length = sinceSettle = sinceLook = 0;
	gaps.clear();
	ended.clear();
	fileCount.store(0);
	usingNow.store(0.0);
	if (taking.folder.empty()) {
		fail(NO_FOLDER);
		return;
	}
	std::string name;
	now(name, started);
	std::string path = taking.folder + "/" + name;
	for (int n = 2; exists(path) && n < 1000; n++)
		path = taking.folder + "/" + name + " (" + std::to_string(n) + ")";
	if (!makeFolders(path)) {
		fail(CANNOT_WRITE);
		return;
	}
	folder = path;
	{
		std::lock_guard<std::mutex> lock(facts);
		folders.push_back(path);
	}
	open = true;
	freeNow.store(freeBytes(path));
	if ((taking.mix || onlyMix) && !track(0, false, true, 2))
		return;
	notes(false);
}

Recorder::Track* Recorder::track(int source, bool dry, bool mix, int channels) {
	Track* t = new Track;
	t->source = source;
	t->dry = dry;
	t->mix = mix;
	t->channels = channels;
	t->name = (mix ? std::string("mix") : sourceName(source) + (dry ? " dry" : "")) + ".wav";
	// A file begun part of the way through a take has silence for the time
	// before, so that every file starts at the same sample.
	if (!t->file.open(folder + "/" + t->name, channels, (int) std::lrint(rate), taking.bits) || (length > 0 && !t->file.silence((size_t) length))) {
		delete t;
		fail(CANNOT_WRITE);
		return NULL;
	}
	tracks.push_back(t);
	if (!mix)
		(dry ? dryTrack : wetTrack)[source] = t;
	fileCount.store((int) tracks.size());
	double bytes = 0.0;
	for (Track* each : tracks)
		bytes += each->file.frameBytes() * (double) rate;
	usingNow.store(bytes);
	notes(false);
	return t;
}

bool Recorder::flush(Track& t) {
	if (t.waiting.empty())
		return true;
	bool ok = t.file.write(t.waiting.data(), t.waiting.size() / (size_t) t.channels);
	t.waiting.clear();
	return ok;
}

void Recorder::frame(const float* r) {
	// A WAV file can hold only so much: at that point this take is closed
	// and another begun, with nothing lost between them.
	if ((length + 1) * (uint64_t) (2 * (taking.bits / 8)) > fileLimit.load()) {
		finish("a file reached the most a WAV file can hold: the take goes on in the next folder", SAVED, NONE);
		begin(rate, onlyMix);
		if (!open)
			return;
	}
	const uint32_t used = get(r, 1), stereo = get(r, 2);
	const float* p = r + 4;
	const float* wet = ringStems != DRY ? p : NULL;
	const float* dry = ringStems == WET ? NULL : ringStems == DRY ? p : p + 2 * SOURCES;
	const float* mix = p + (ringStems == BOTH ? 4 : 2) * SOURCES;
	for (int s = 0; s < SOURCES && !onlyMix; s++) {
		if (!((used >> s) & 1u) || (s >= STRIPS && !taking.returns))
			continue;
		if (wet && !wetTrack[s] && !track(s, false, false, 2))
			return;
		if (dry && !dryTrack[s] && !track(s, true, false, ((stereo >> s) & 1u) ? 2 : 1))
			return;
	}
	for (Track* t : tracks) {
		if (t->mix) {
			t->waiting.push_back(mix[0]);
			t->waiting.push_back(mix[1]);
		}
		else {
			const float* from = (t->dry ? dry : wet) + 2 * t->source;
			t->waiting.push_back(from[0]);
			if (t->channels == 2)
				t->waiting.push_back(from[1]);
		}
		if (t->waiting.size() >= 8192 && !flush(*t)) {
			fail(CANNOT_WRITE);
			return;
		}
	}
	length++;
	sinceSettle++;
	sinceLook++;
}

void Recorder::gap(uint64_t count) {
	for (Track* t : tracks) {
		if (!flush(*t) || !t->file.silence((size_t) count)) {
			fail(CANNOT_WRITE);
			return;
		}
	}
	char text[160];
	std::snprintf(text, sizeof text, "at %s (sample %llu), %llu samples of silence where the disk could not keep up",
		clockTime(rate > 0.f ? (double) length / rate : 0.0).c_str(), (unsigned long long) length, (unsigned long long) count);
	gaps.push_back(text);
	length += count;
	sinceSettle += count;
	sinceLook += count;
}

void Recorder::finish(const char* why, State then, Trouble with) {
	int count = (int) tracks.size();
	ended = why;
	bool ok = true;
	for (Track* t : tracks)
		ok = flush(*t) && ok;
	notes(true);
	for (Track* t : tracks) {
		ok = t->file.close() && ok;
		delete t;
	}
	tracks.clear();
	for (int s = 0; s < SOURCES; s++)
		wetTrack[s] = dryTrack[s] = NULL;
	open = false;
	fileCount.store(count);
	usingNow.store(0.0);
	stateNow.store(ok || then == FAILED ? then : FAILED);
	troubleNow.store(ok || then == FAILED ? with : CANNOT_WRITE);
}

void Recorder::notes(bool done) {
	FILE* f = std::fopen((folder + "/take.txt").c_str(), "w");
	if (!f)
		return;
	std::fprintf(f, "Stilk: a take from Blandan\n\n");
	std::fprintf(f, "started      %s\n", started.c_str());
	std::fprintf(f, "sample rate  %d Hz\n", (int) std::lrint(rate));
	std::fprintf(f, "bit depth    %s\n", taking.bits == 32 ? "32, floating point" : taking.bits == 16 ? "16" : "24");
	std::fprintf(f, "full scale   %g V\n", (double) FULL_SCALE);
	std::fprintf(f, "stems        %s\n", onlyMix ? "none: the mix only" : taking.stems == DRY ? "dry: each strip as it arrives at its input" : taking.stems == BOTH ? "wet and dry" : "wet: each strip as it goes into the mix");
	if (done) {
		std::fprintf(f, "length       %s (%llu samples)\n", clockTime(rate > 0.f ? (double) length / rate : 0.0).c_str(), (unsigned long long) length);
		std::fprintf(f, "ended        %s\n", ended.c_str());
	}
	else {
		std::fprintf(f, "ended        not yet: if this is all there is, the take was cut off, and the files hold all but its last moments\n");
	}
	std::fprintf(f, "\nfiles\n");
	for (Track* t : tracks)
		std::fprintf(f, "  %-22s %s\n", t->name.c_str(), t->channels == 2 ? "stereo" : "mono");
	if (done) {
		std::fprintf(f, "\ngaps\n");
		if (gaps.empty())
			std::fprintf(f, "  none\n");
		for (const std::string& g : gaps)
			std::fprintf(f, "  %s\n", g.c_str());
	}
	std::fclose(f);
}

} // namespace stilk
