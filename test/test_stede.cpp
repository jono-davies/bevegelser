// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for Stede's engine (src/stede/): the convolver, what is done to a
// room's response before it is used, and the reverb around them. No Rack
// code. Build and run with `make -C test stede`.
#include "../src/stede/Convolver.hpp"
#include "../src/stede/Reverb.hpp"
#include "../src/stede/Room.hpp"
#include "check.hpp"
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

using namespace stede;

static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}

static std::string f(const char* format, double a = 0, double b = 0, double c = 0, double d = 0) {
	char text[400];
	std::snprintf(text, sizeof text, format, a, b, c, d);
	return text;
}

static uint32_t g_seed = 1;
static float dice() {
	g_seed = g_seed * 1664525u + 1013904223u;
	return (float) (g_seed >> 8) / 8388608.f - 1.f;
}

// A made-up response: noise dying away, 60 dB over `decay` samples.
static std::vector<float> madeUp(int length, double decay, uint32_t seed) {
	g_seed = seed;
	std::vector<float> h(length);
	for (int i = 0; i < length; i++)
		h[i] = dice() * (float) std::pow(10.0, -3.0 * i / decay);
	return h;
}

// The plain sum, for comparison: y[n] = sum of h[k] x[n - k].
static std::vector<double> plain(const std::vector<float>& x, const std::vector<float>& h) {
	std::vector<double> y(x.size(), 0.0);
	for (size_t n = 0; n < x.size(); n++) {
		if (x[n] == 0.f)
			continue;
		for (size_t k = 0; k < h.size() && n + k < y.size(); k++)
			y[n + k] += (double) x[n] * h[k];
	}
	return y;
}

TEST(transform) {
	for (int size : {8, 128, 1024, 8192}) {
		Fft fft(size);
		std::vector<float> re(size), im(size), re0, im0;
		g_seed = 7;
		for (int i = 0; i < size; i++) {
			re[i] = dice();
			im[i] = dice();
		}
		re0 = re;
		im0 = im;
		fft.forward(re.data(), im.data());
		// one bin against the sum it stands for
		const int bin = size / 4 + 1;
		double sr = 0, si = 0;
		for (int i = 0; i < size; i++) {
			const double a = -2.0 * M_PI * bin * i / size;
			sr += re0[i] * std::cos(a) - im0[i] * std::sin(a);
			si += re0[i] * std::sin(a) + im0[i] * std::cos(a);
		}
		check(std::fabs(re[bin] - sr) < 1e-2 && std::fabs(im[bin] - si) < 1e-2, f("size %.0f: a bin of the transform is the sum it stands for", size));
		fft.inverse(re.data(), im.data());
		double worst = 0;
		for (int i = 0; i < size; i++)
			worst = std::max(worst, (double) std::max(std::fabs(re[i] - re0[i]), std::fabs(im[i] - im0[i])));
		check(worst < 1e-4, f("size %.0f: there and back is where it began (worst %.2g)", size, worst));
	}
}

TEST(against_the_plain_sum) {
	// lengths at and around every seam between the stages, and awkward ones
	for (int length : {1, 63, 64, 65, 200, 1023, 1024, 1025, 3000, 8191, 8192, 8193, 12289, 20000, 50001}) {
		const std::vector<float> hl = madeUp(length, length * 0.8, 100 + length), hr = madeUp(length, length * 0.6, 900 + length);
		Convolver c(makeKernel(hl.data(), hr.data(), length, 5));
		const int n = length + 14000;
		std::vector<float> xl(n, 0.f), xr(n, 0.f);
		g_seed = 31 + length;
		for (int i = 0; i < 9000; i++) { // sparse, so the plain sum is quick
			if ((g_seed = g_seed * 1664525u + 1013904223u) % 37 == 0) {
				xl[i] = dice();
				xr[i] = dice();
			}
		}
		const std::vector<double> wl = plain(xl, hl), wr = plain(xr, hr);
		double worst = 0, size = 0;
		for (int i = 0; i < n; i++) {
			float l, r;
			c.process(xl[i], xr[i], l, r);
			worst = std::max(worst, std::max(std::fabs(l - wl[i]), std::fabs(r - wr[i])));
			size = std::max(size, std::fabs(wl[i]));
		}
		check(worst < 2e-4 * std::max(1.0, size), f("a response of %.0f samples: the same as the plain sum (worst difference %.2g, the sound's size %.2g)", length, worst, size));
	}
}

TEST(no_delay) {
	const int length = 30000;
	const std::vector<float> h = madeUp(length, 20000, 4);
	Convolver c(makeKernel(h.data(), h.data(), length));
	double worst = 0;
	for (int i = 0; i < length + 100; i++) {
		float l, r;
		c.process(i == 0 ? 1.f : 0.f, i == 0 ? 0.5f : 0.f, l, r);
		const float want = i < length ? h[i] : 0.f;
		worst = std::max(worst, (double) std::max(std::fabs(l - want), std::fabs(r - 0.5f * want)));
	}
	check(worst < 1e-5, f("an impulse in gives the response out, from the same sample on, each side its own (worst %.2g)", worst));
}

TEST(rest) {
	const int length = 20000;
	const std::vector<float> h = madeUp(length, 15000, 9);
	Convolver c(makeKernel(h.data(), h.data(), length, 77));
	float l, r;
	check(!c.ringing() && c.key() == 77, "a convolver that has had nothing is not ringing, and knows its kernel's name");
	c.process(1.f, 1.f, l, r);
	check(c.ringing(), "something in: ringing");
	bool silent = true;
	long stopped = -1;
	for (long i = 1; i < 3 * length + 40000; i++) {
		c.process(0.f, 0.f, l, r);
		if (!c.ringing() && stopped < 0)
			stopped = i;
		if (stopped >= 0)
			silent = silent && l == 0.f && r == 0.f;
	}
	check(stopped > length && stopped < length + 8 * 4096 && silent, f("it stops ringing once the response has passed (after %.0f samples of %.0f) and gives nothing from then", stopped, length));
	// and picks up again as if new
	double worst = 0;
	for (int i = 0; i < length; i++) {
		c.process(i == 0 ? 1.f : 0.f, 0.f, l, r);
		worst = std::max(worst, (double) std::fabs(l - h[i]));
	}
	check(worst < 1e-5, "and after its rest an impulse gives the response again");
	Convolver none(makeKernel(NULL, NULL, 0));
	none.process(1.f, 1.f, l, r);
	check(l == 0.f && r == 0.f, "a response of no length gives silence");
	none.process(NAN, INFINITY, l, r);
	check(l == 0.f && r == 0.f, "and what is not a number is taken as nothing");
}

// Sparse noise for `count` samples, then nothing, `n` samples in all.
static std::vector<float> sparse(int n, int count, uint32_t seed) {
	std::vector<float> x(n, 0.f);
	g_seed = seed;
	for (int i = 0; i < count && i < n; i++)
		if ((g_seed = g_seed * 1664525u + 1013904223u) % 29 == 0)
			x[i] = dice();
	return x;
}

TEST(taking_over) {
	// a sound in one room, taken over by another part of the way through: once
	// the new room has made every piece, it is as if the sound had always been there
	const std::vector<float> ha = madeUp(30000, 40000, 201), hb = madeUp(20000, 26000, 203);
	const int n = 52000, at = 7001;
	const std::vector<float> x = sparse(n, 12000, 205);
	const std::vector<double> want = plain(x, hb);
	Convolver a(makeKernel(ha.data(), ha.data(), 30000, 1));
	Convolver b(makeKernel(hb.data(), hb.data(), 20000, 2)), late(makeKernel(hb.data(), hb.data(), 20000, 2));
	float l, r;
	for (int i = 0; i < at; i++)
		a.process(x[i], x[i], l, r);
	b.inherit(a);
	late.inherit(a);
	check(b.live(0) && !b.live(1) && !b.live(2) && !b.live(3) && b.ringing(), "taking over a room's sound: the direct sum is right at once, the stages not yet");
	int when[PIECES] = {0, -1, -1, -1};
	const float last[PIECES] = {0.f, 0.f, 0.f, 1.f};
	double worst = 0, size = 0, early = 0;
	for (int i = at; i < n; i++) {
		b.process(x[i], x[i], l, r);
		float ll, lr;
		late.process(x[i], x[i], ll, lr, last);
		for (int p = 1; p < PIECES; p++)
			if (when[p] < 0 && b.live(p))
				when[p] = i + 1 - at;
		if (!b.live(3) || when[3] == i + 1 - at)
			early = std::max(early, (double) std::fabs(ll));
		if (when[3] >= 0 && i >= at + when[3]) {
			worst = std::max(worst, std::fabs(l - want[i]));
			size = std::max(size, std::fabs(want[i]));
		}
	}
	check(when[1] > 0 && when[1] <= 64 && when[2] > 64 && when[2] <= 1024 && when[3] > 1024 && when[3] <= 8192,
		f("each stage is its own within its two blocks: after %.0f, %.0f and %.0f samples", when[1], when[2], when[3]));
	check(early == 0.0, "and gives silence until then");
	check(worst < 2e-4 * std::max(1.0, size) && size > 0.5, f("from then on it is the plain sum of everything that went in, before and after, in the new room (worst difference %.2g of %.2g)", worst, size));

	// the other is not changed by it
	Convolver a2(makeKernel(ha.data(), ha.data(), 30000, 1));
	double differs = 0;
	for (int i = 0; i < at; i++)
		a2.process(x[i], x[i], l, r);
	for (int i = at; i < at + 9000; i++) {
		float l2, r2;
		a.process(x[i], x[i], l, r);
		a2.process(x[i], x[i], l2, r2);
		differs = std::max(differs, (double) std::fabs(l - l2));
	}
	check(differs == 0.0, "the room it was taken from goes on as it was");

	// from a room with nothing in it
	Convolver empty(makeKernel(ha.data(), ha.data(), 30000, 1)), c(makeKernel(hb.data(), hb.data(), 20000, 2));
	c.inherit(empty);
	check(!c.ringing() && c.live(1) && c.live(2) && c.live(3), "from a room with nothing in it: nothing, and nothing to wait for");
	double off = 0;
	for (int i = 0; i < 20000; i++) {
		c.process(i == 0 ? 1.f : 0.f, 0.f, l, r);
		off = std::max(off, (double) std::fabs(l - hb[i]));
	}
	check(off < 1e-4, f("and an impulse then gives the response (worst difference %.2g)", off));

	// from a short room into a long one: what the short one no longer held is not there, new sound is whole
	const std::vector<float> hs = madeUp(3000, 2500, 207);
	Convolver shortRoom(makeKernel(hs.data(), hs.data(), 3000, 3)), longRoom(makeKernel(ha.data(), ha.data(), 30000, 1));
	for (int i = 0; i < 5000; i++)
		shortRoom.process(x[i], x[i], l, r);
	longRoom.inherit(shortRoom);
	bool finite = true;
	for (int i = 0; i < 40000; i++) {
		longRoom.process(0.f, 0.f, l, r);
		finite = finite && std::isfinite(l);
	}
	off = 0;
	for (int i = 0; i < 30000; i++) {
		longRoom.process(i == 0 ? 1.f : 0.f, 0.f, l, r);
		off = std::max(off, (double) std::fabs(l - ha[i]));
	}
	check(finite && off < 1e-4, f("from a short room into a long one: sound, and what goes in afterwards is whole (worst difference %.2g)", off));
}

TEST(cost) {
	// the longest room: five and a half seconds at 48 kHz
	const int length = 264000;
	const std::vector<float> h = madeUp(length, 250000, 3);
	Convolver c(makeKernel(h.data(), h.data(), length));
	g_seed = 5;
	const int n = 48000 * 4;
	float l = 0, r = 0, sum = 0;
	double worstBlock = 0;
	const auto t0 = std::chrono::steady_clock::now();
	for (int b = 0; b < n / 256; b++) {
		const auto b0 = std::chrono::steady_clock::now();
		for (int i = 0; i < 256; i++) {
			c.process(dice(), dice(), l, r);
			sum += l;
		}
		worstBlock = std::max(worstBlock, std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count());
	}
	const double each = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / n;
	std::printf("  (the longest room: %.0f ns a sample, %.1f%% of one core at 48 kHz; the worst 256 samples took %.0f%% of their time)\n", each * 1e9, each * 48000 * 100, worstBlock / (256.0 / 48000) * 100);
	check(std::isfinite(sum) && each * 48000 < 0.5, "the longest room costs less than half a core");
}

// ------------------------------------------------------------------ the room

static Response noiseRoom(int length, double decaySamples, uint32_t seed, double rate = 48000.0) {
	Response a;
	a.rate = rate;
	a.l = madeUp(length, decaySamples, seed);
	a.r = madeUp(length, decaySamples, seed + 1000);
	return a;
}

static double energyOf(const Response& a) {
	double e = 0;
	for (int i = 0; i < a.size(); i++)
		e += (double) a.l[i] * a.l[i] + (double) a.r[i] * a.r[i];
	return e;
}

static int momentsSounding(const Response& a) {
	const int moment = (int) std::lround(a.rate / 1000.0);
	int count = 0;
	for (int from = 0; from < a.size(); from += moment) {
		bool any = false;
		for (int i = from; i < std::min(a.size(), from + moment); i++)
			any = any || a.l[i] != 0.f || a.r[i] != 0.f;
		count += any;
	}
	return count;
}

TEST(laws) {
	CHECK_NEAR(sizeOf(0.f), 0.5, 1e-6);
	CHECK_NEAR(sizeOf(0.5f), 1.0, 1e-6);
	CHECK_NEAR(sizeOf(1.f), 2.0, 1e-6);
	CHECK_NEAR(decayOf(0.f), 0.1, 1e-6);
	CHECK_NEAR(decayOf(0.5f), 0.316, 1e-3);
	CHECK_NEAR(decayOf(1.f), 1.0, 1e-6);
	CHECK_EQ(momentsKept(0.f, 3000), 3000);
	CHECK_EQ(momentsKept(1.f, 3000), 12);
	CHECK_EQ(momentsKept(0.5f, 3000), 190);
	CHECK_EQ(momentsKept(0.7f, 10), 10);
	bool falls = true;
	for (int i = 1; i <= 100; i++)
		falls = falls && momentsKept(i / 100.f, 5000) <= momentsKept((i - 1) / 100.f, 5000);
	check(falls, "the more RUIN, the fewer moments are kept");
	CHECK_NEAR(preSeconds(0.f), 0.0, 1e-9);
	CHECK_NEAR(preSeconds(0.5f), 0.0625, 1e-6);
	CHECK_NEAR(preSeconds(1.f), 0.25, 1e-6);
	check(sizeOf(NAN) == 0.5f && decayOf(-3.f) == 0.1f && momentsKept(NAN, 400) == 400 && preSeconds(9.f) == 0.25f, "a knob that is not a number, or is out of its range, is taken at an end of it");
}

TEST(measuring_decay) {
	for (double seconds : {0.4, 1.2, 3.0}) {
		const Response a = noiseRoom((int) (48000 * seconds * 1.3), 48000 * seconds, 17);
		const double t = decayOf(a);
		check(std::fabs(t / seconds - 1.0) < 0.06, f("noise made to fall 60 dB in %.1f s is measured at %.2f s", seconds, t));
	}
	Response brief = noiseRoom(2000, 48000, 19); // cut off long before it has fallen 25 dB
	check(decayOf(brief) > 0.0 && decayOf(Response()) == 0.0, "a response with no length has no decay to speak of");
}

TEST(stretching) {
	const Response a = noiseRoom(40000, 30000, 23);
	const Response same = stretched(a, 1.0);
	check(same.l == a.l && same.r == a.r, "stretched by one, it is unchanged");
	const Response twice = stretched(a, 2.0), half = stretched(a, 0.5);
	check(twice.size() == 80000 && half.size() == 20000, "twice the size is twice the samples, half is half");
	const double t = decayOf(a), t2 = decayOf(twice), th = decayOf(half);
	check(std::fabs(t2 / t - 2.0) < 0.1 && std::fabs(th / t - 0.5) < 0.05, f("its ring is twice as long, or half: %.2f s, then %.2f s and %.2f s", t, t2, th));
	// its colour drops with it: a tone at 1 kHz comes out at 500 Hz
	Response tone;
	tone.l.resize(9600);
	for (int i = 0; i < 9600; i++)
		tone.l[i] = (float) std::sin(2 * M_PI * 1000.0 * i / 48000.0);
	tone.r = tone.l;
	auto crossings = [](const std::vector<float>& x, int from, int to) {
		int n = 0;
		for (int i = from + 1; i < to; i++)
			n += x[i - 1] < 0.f && x[i] >= 0.f;
		return n;
	};
	const Response low = stretched(tone, 2.0), high = stretched(tone, 0.5);
	const int c1 = crossings(tone.l, 960, 8640), c2 = crossings(low.l, 1920, 17280), c3 = crossings(high.l, 480, 4320);
	check(c1 == 160 && c2 == 160 && c3 == 160, f("a tone keeps its count of cycles when stretched, so its pitch moves with the size (%.0f, %.0f, %.0f)", c1, c2, c3));
	double peak2 = 0, peakH = 0;
	for (int i = 1920; i < 17280; i++)
		peak2 = std::max(peak2, (double) std::fabs(low.l[i]));
	for (int i = 480; i < 4320; i++)
		peakH = std::max(peakH, (double) std::fabs(high.l[i]));
	check(std::fabs(peak2 - 1.0) < 0.01 && std::fabs(peakH - 1.0) < 0.01, f("and its size (%.3f, %.3f)", peak2, peakH));
	// what could not be carried at half the length is taken out, not folded back
	Response top;
	top.l.resize(9600);
	for (int i = 0; i < 9600; i++)
		top.l[i] = (float) std::sin(2 * M_PI * 15000.0 * i / 48000.0);
	top.r = top.l;
	const Response gone = stretched(top, 0.5);
	double left = 0;
	for (int i = 480; i < 4320; i++)
		left = std::max(left, (double) std::fabs(gone.l[i]));
	check(left < 0.01, f("a tone too high for half the length is taken out (%.4f left)", left));
	check(stretched(a, 0.0).size() == 0 && stretched(a, NAN).size() == 0 && stretched(Response(), 2.0).size() == 0, "a stretch that is not a size, or of nothing, gives nothing");
}

TEST(one_room_within_another) {
	const Response a = noiseRoom(700, 500, 41), b = noiseRoom(1100, 900, 43);
	const Response both = together(a, b);
	check(both.size() == 700 + 1100 - 1, "as long as the two together");
	const std::vector<double> want = plain([&] { std::vector<float> x = a.l; x.resize(1799, 0.f); return x; }(), b.l);
	double worst = 0;
	for (int i = 0; i < both.size(); i++)
		worst = std::max(worst, std::fabs(both.l[i] - want[i]));
	check(worst < 1e-3, f("one response run through the other (worst difference %.2g)", worst));
	// and to the ear: a sound through the two in turn is the sound through the one made of both
	const Response big = noiseRoom(9000, 7000, 47), small = noiseRoom(3000, 2000, 49);
	const Response one = together(small, big);
	Convolver first(makeKernel(small.l.data(), small.r.data(), small.size())), second(makeKernel(big.l.data(), big.r.data(), big.size()));
	Convolver joined(makeKernel(one.l.data(), one.r.data(), one.size()));
	g_seed = 3;
	double worstL = 0, worstR = 0, size = 0;
	for (int i = 0; i < 20000; i++) {
		const float xl = i < 4000 ? dice() : 0.f, xr = i < 4000 ? dice() : 0.f;
		float l1, r1, l2, r2, jl, jr;
		first.process(xl, xr, l1, r1);
		second.process(l1, r1, l2, r2);
		joined.process(xl, xr, jl, jr);
		worstL = std::max(worstL, (double) std::fabs(l2 - jl));
		worstR = std::max(worstR, (double) std::fabs(r2 - jr));
		size = std::max(size, (double) std::fabs(l2));
	}
	check(worstL < 1e-3 * size && worstR < 1e-3 * size, f("a sound through one room and then the other is the sound through the two made one (worst %.2g of %.2g)", std::max(worstL, worstR), size));
	check(together(a, Response()).size() == 0, "with nothing for the outer room there is nothing");
}

TEST(decay_and_ruin) {
	Response a = noiseRoom(100000, 72000, 53);
	const double t = decayOf(a);
	Response shorter = a;
	fall(shorter, t, t / 3);
	check(std::fabs(decayOf(shorter) / (t / 3) - 1.0) < 0.06, f("made to fall in a third of the time: %.2f s from %.2f s", decayOf(shorter), t));
	Response longer = a;
	fall(longer, t, 2 * t);
	check(longer.l == a.l, "it is never made to ring longer");

	Response none = a;
	ruin(none, 0.f);
	check(none.l == a.l && none.r == a.r, "RUIN at nothing changes nothing");
	const int all = momentsSounding(a);
	int last = all;
	bool fewer = true, held = true;
	for (float amount : {0.25f, 0.5f, 0.75f, 1.f}) {
		Response r = a;
		ruin(r, amount);
		const int m = momentsSounding(r);
		fewer = fewer && m < last && m == momentsKept(amount, all);
		held = held && std::fabs(energyOf(r) / energyOf(a) - 1.0) < 1e-3;
		last = m;
	}
	check(fewer, f("the more RUIN the fewer moments sound, as the law says: %.0f of %.0f at full", last, all));
	check(held, "and the energy is held throughout");
	Response once = a, again = a;
	ruin(once, 0.6f);
	ruin(again, 0.6f);
	check(once.l == again.l, "the same ruin every time");
	// a loud first arrival is among what is kept
	Response direct = a;
	direct.l[10] = direct.r[10] = 20.f;
	ruin(direct, 1.f);
	check(direct.l[10] != 0.f, "the first arrival is among the twelve");
	// and so are moments well into the fall: it is not only the room's start that is left
	Response sparse = a;
	double share = 0.0;
	ruin(sparse, 0.5f, &share);
	int late = 0;
	const int moment = 48, after = (int) (0.1 * t * 48000.0);
	for (int from = after - after % moment; from < sparse.size(); from += moment) {
		bool any = false;
		for (int i = from; i < std::min(sparse.size(), from + moment); i++)
			any = any || sparse.l[i] != 0.f;
		late += any;
	}
	check(late > 20, f("at half, moments from after the first tenth of its decay time are kept too (%.0f of them)", late));
	// but what is kept is the room and not scraps of its quiet end: holding the level is no great lift
	double least = share;
	for (float amount : {0.75f, 1.f}) {
		Response r = a;
		ruin(r, amount, &share);
		least = std::min(least, share);
	}
	check(least > 0.03, f("what is kept had a fair share of the energy, so that holding the level lifts it little: at worst %.1f dB", -10.0 * std::log10(least)));
	Response late2 = a;
	ruin(late2, 1.f);
	int lastSounding = 0;
	for (int i = 0; i < late2.size(); i++)
		if (late2.l[i] != 0.f)
			lastSounding = i;
	check(lastSounding < late2.size() / 2, f("and at full none of the twelve is from the quiet second half (the last is %.0f ms in, of %.0f)", lastSounding / 48.0, late2.size() / 48.0));
}

TEST(shaping) {
	Response a = noiseRoom(30000, 24000, 59);
	Response b = a;
	backwards(b);
	check(b.l[0] == a.l[29999] && b.r[123] == a.r[29999 - 123], "backwards is the mirror");
	backwards(b);
	check(b.l == a.l && b.r == a.r, "and twice is as it was");
	Response c = a;
	cap(c, 10000);
	check(c.size() == 10000 && std::fabs(c.l[9999]) < 1e-3 * std::fabs(a.l[9999]) + 1e-9 && c.l[100] == a.l[100], "a response too long is faded out to end where it must");
	Response d = a;
	cap(d, 50000);
	check(d.l == a.l, "one that is short enough is left alone");
	level(a);
	CHECK_NEAR(energyOf(a) / 2.0, 1.0, 1e-4);
	Response nothing;
	level(nothing);
	check(nothing.size() == 0, "nothing, levelled, is nothing");

	// all of it together
	const Response base = noiseRoom(48000, 36000, 61);
	float t = 0;
	const Response plainOne = shaped(base, Shape(), 48000.0, &t);
	Response want = base;
	level(want);
	double worst = 0;
	for (int i = 0; i < want.size(); i++)
		worst = std::max(worst, (double) std::fabs(plainOne.l[i] - want.l[i]));
	check(plainOne.size() == base.size() && worst < 1e-6 && std::fabs(t - 0.75) < 0.05, f("with the knobs as they start, the response is itself, levelled, and its decay is known (%.2f s)", t));
	Shape s;
	s.size = 1.f;
	float t2 = 0;
	const Response large = shaped(base, s, 48000.0, &t2);
	check(large.size() == 96000 && std::fabs(t2 / t - 2.0) < 0.1 && std::fabs(energyOf(large) / 2.0 - 1.0) < 1e-3, f("SIZE at full: twice as long, ringing twice as long (%.2f s), still levelled", t2));
	float t3 = 0;
	const Response at96 = shaped(base, Shape(), 96000.0, &t3);
	check(at96.size() == 96000 && std::fabs(at96.seconds() - 1.0) < 1e-6 && std::fabs(t3 / t - 1.0) < 0.05, f("at 96 kHz: twice the samples, the same length and the same decay (%.2f s)", t3));
	s = Shape();
	s.decay = 0.f;
	float t4 = 0;
	const Response dead = shaped(base, s, 48000.0, &t4);
	check(std::fabs(t4 / t - 0.1) < 0.01 && std::fabs(decayOf(dead) / t - 0.1) < 0.02, f("DECAY at nothing: a tenth of the ring (%.3f s, measured %.3f s)", t4, decayOf(dead)));
	s = Shape();
	s.reverse = true;
	const Response back = shaped(base, s, 48000.0);
	check(std::fabs(back.l[0] - plainOne.l[47999]) < 1e-6, "REVERSE: backwards");
	const Response huge = noiseRoom(48000 * 8, 48000 * 9, 67);
	s = Shape();
	s.size = 1.f;
	const Response capped = shaped(huge, s, 48000.0);
	check(capped.size() == 48000 * 12, "nothing is longer than twelve seconds");
	const Response fast = shaped(huge, s, 192000.0);
	check(fast.size() == MOST, "nor has more samples than the most allowed");
	const Response odd = shaped(base, Shape(), NAN);
	check(odd.size() == base.size(), "a rate that is not a number is taken as 48 kHz");

	const std::shared_ptr<Kernel> k = kernelOf(plainOne, 42, t);
	check(k->key == 42 && k->length == 48000 && std::fabs(k->seconds - 1.f) < 1e-6 && k->decay == t, "the kernel knows its name, its length and its decay");
	check(k->outline[0] > 0.97f && k->outline[OUTLINE / 2] < k->outline[0] - 0.3f && k->outline[OUTLINE - 1] < k->outline[OUTLINE / 2], f("and has a picture that falls as the response does (%.2f, %.2f, %.2f)", k->outline[0], k->outline[OUTLINE / 2], k->outline[OUTLINE - 1]));
}

// ---------------------------------------------------------------- the reverb

static Convolver* roomOf(const std::vector<float>& h, uint64_t key) {
	return new Convolver(makeKernel(h.data(), h.data(), (int) h.size(), key));
}

struct Bench {
	Reverb r;
	Controls c;
	float rate = 48000.f;
	std::vector<float> outL, outR, ring;
	std::vector<Convolver*> back;
	bool finite = true;
	Bench() {
		r.setRate(rate);
		c.mix = 1.f;
	}
	~Bench() {
		collect();
		for (Convolver* x : back)
			delete x;
	}
	void collect() {
		while (Convolver* x = r.spent())
			back.push_back(x);
	}
	bool has(Convolver* x) {
		collect();
		for (Convolver* y : back)
			if (y == x)
				return true;
		return false;
	}
	void step(float l, float r_) {
		float ol, orr, rg;
		r.process(c, l, r_, ol, orr, rg);
		finite = finite && std::isfinite(ol) && std::isfinite(orr) && std::isfinite(rg);
		outL.push_back(ol);
		outR.push_back(orr);
		ring.push_back(rg);
	}
	void silence(int n) {
		for (int i = 0; i < n; i++)
			step(0.f, 0.f);
	}
	void impulse(float size = 1.f) { step(size, size); }
	void forget() {
		outL.clear();
		outR.clear();
		ring.clear();
	}
	// the largest difference between what came out from `at` on and a response
	double against(size_t at, const std::vector<float>& h, size_t count) {
		double worst = 0;
		for (size_t i = 0; i < count && at + i < outL.size(); i++)
			worst = std::max(worst, (double) std::fabs(outL[at + i] - (i < h.size() ? h[i] : 0.f)));
		return worst;
	}
	double most(size_t from, size_t to) {
		double m = 0;
		for (size_t i = from; i < to && i < outL.size(); i++)
			m = std::max(m, (double) std::fabs(outL[i]));
		return m;
	}
};

TEST(dry_and_wet) {
	Bench b;
	b.c.mix = 0.f;
	b.step(1.5f, -2.f);
	check(b.outL[0] == 1.5f && b.outR[0] == -2.f, "with no room and MIX at nothing, what goes in comes out");
	b.c.mix = 1.f;
	b.step(1.5f, -2.f);
	check(std::fabs(b.outL[1]) < 1e-6, "with no room and MIX at full, nothing does");
	const std::vector<float> h = madeUp(20000, 15000, 71);
	b.r.give(roomOf(h, 1));
	check(b.r.placed() == 1, "a room given is the room asked for");
	b.silence(1000);
	check(b.r.sounding() == 1 && !b.r.two() && b.r.canTake(), "and then the room new sound goes to");
	b.forget();
	b.impulse();
	b.silence(21000);
	check(b.against(0, h, 21000) < 1e-4, f("MIX at full: an impulse gives the room's response, with no delay (worst difference %.2g)", b.against(0, h, 21000)));
	b.forget();
	b.c.mix = 0.5f;
	b.impulse();
	check(std::fabs(b.outL[0] - (0.7071f + 0.7071f * h[0])) < 1e-3, "MIX at the middle: each at 0.707, so the power is held");
}

TEST(pre) {
	Bench b;
	std::vector<float> h(1, 1.f); // a room that only passes the sound on
	b.r.give(roomOf(h, 1));
	b.c.pre = 0.5f;
	b.silence(48000);
	b.forget();
	b.impulse();
	b.silence(6000);
	size_t at = 0;
	for (size_t i = 0; i < b.outL.size(); i++)
		if (std::fabs(b.outL[i]) > std::fabs(b.outL[at]))
			at = i;
	check(at == 3000 && std::fabs(b.outL[at] - 1.f) < 1e-3, f("PRE at the middle: the room hears the sound 62.5 ms late (%.1f ms)", at / 48.0));
	b.c.pre = 0.f;
	b.silence(48000);
	b.forget();
	b.impulse();
	check(std::fabs(b.outL[0] - 1.f) < 1e-3, "PRE back at nothing: no delay at all again");
}

TEST(tone) {
	auto through = [](float tone, double hz) {
		Bench b;
		std::vector<float> h(1, 1.f);
		b.r.give(roomOf(h, 1));
		b.c.tone = tone;
		b.silence(1000);
		for (int i = 0; i < 48000; i++)
			b.step((float) std::sin(2 * M_PI * hz * i / 48000.0), 0.f);
		return 20.0 * std::log10(b.most(24000, 48000) + 1e-12);
	};
	const double midLow = through(0.5f, 100), midHigh = through(0.5f, 5000);
	check(std::fabs(midLow) < 0.1 && std::fabs(midHigh) < 0.1, f("TONE at the middle: flat (%.2f dB at 100 Hz, %.2f dB at 5 kHz)", midLow, midHigh));
	const double darkLow = through(0.f, 100), darkHigh = through(0.f, 5000);
	check(darkLow > -1.0 && darkHigh < -18.0, f("TONE at nothing: dark (%.1f dB at 100 Hz, %.1f dB at 5 kHz)", darkLow, darkHigh));
	const double thinLow = through(1.f, 100), thinHigh = through(1.f, 5000);
	check(thinLow < -18.0 && thinHigh > -1.0, f("TONE at full: thin (%.1f dB at 100 Hz, %.1f dB at 5 kHz)", thinLow, thinHigh));
}

TEST(duck_and_ring) {
	auto wet = [](float duck, float volts) {
		Bench b;
		std::vector<float> h(1, 1.f);
		b.r.give(roomOf(h, 1));
		b.c.duck = duck;
		b.silence(1000);
		for (int i = 0; i < 48000; i++) {
			const float x = volts * ((i / 24) % 2 ? 1.f : -1.f); // a square, so its size is steady
			b.step(x, x);
		}
		return b.most(24000, 48000) / volts;
	};
	CHECK_NEAR(wet(0.f, 5.f), 1.0, 0.01);
	CHECK_NEAR(wet(0.5f, 5.f), 0.5, 0.01);
	CHECK_NEAR(wet(1.f, 5.f), 0.0, 0.01);
	CHECK_NEAR(wet(1.f, 2.5f), 0.5, 0.01);
	CHECK_NEAR(wet(1.f, 10.f), 0.0, 0.01);
	// the room comes back when the playing stops
	Bench b;
	const std::vector<float> h = madeUp(48000, 200000, 73);
	b.r.give(roomOf(h, 1));
	b.c.duck = 1.f;
	b.silence(1000);
	for (int i = 0; i < 9600; i++)
		b.step(5.f * dice(), 5.f * dice());
	b.forget();
	b.silence(48000);
	check(b.most(0, 480) < 0.35 * b.most(24000, 28800) && b.most(24000, 28800) > 0.5, f("DUCK at full: the room is held down while it is played into and comes up after (%.2f, then %.2f)", b.most(0, 480), b.most(24000, 28800)));

	Bench r;
	std::vector<float> one(1, 1.f);
	r.r.give(roomOf(one, 1));
	r.silence(1000);
	for (int i = 0; i < 24000; i++) {
		const float x = 5.f * ((i / 24) % 2 ? 1.f : -1.f);
		r.step(x, x);
	}
	CHECK_NEAR(r.ring.back(), 10.0, 0.05);
	r.silence(48000);
	check(r.ring.back() < 0.01f, "RING: 10 V for a room ringing at 5 V, and nothing once it is quiet");
	r.forget();
	for (int i = 0; i < 24000; i++)
		r.step(50.f, 50.f);
	check(r.ring.back() == 10.f, "and never more than 10 V");
}

TEST(a_change_of_room_ring) {
	Bench b;
	const std::vector<float> ha = madeUp(40000, 30000, 79), hb = madeUp(20000, 15000, 83);
	Convolver* a = roomOf(ha, 1);
	Convolver* bb = roomOf(hb, 2);
	b.r.give(a);
	b.silence(1000);
	b.forget();
	b.impulse();
	b.silence(4999);
	b.r.give(bb);
	check(!b.r.canTake() && b.r.placed() == 2, "a room given waits its turn, and is the room asked for");
	b.silence(1000);
	check(b.r.sounding() == 2 && b.r.two() && b.r.canTake(), "TAILS at RING: the new room takes the new sound and the old one still rings");
	b.impulse();
	b.silence(40000);
	// the old room's tail is all there, and the new room's response on top of it
	double worst = 0;
	for (int i = 0; i < 46000; i++) {
		const float want = (i < 40000 ? ha[i] : 0.f) + (i >= 6000 && i - 6000 < 20000 ? hb[i - 6000] : 0.f);
		worst = std::max(worst, (double) std::fabs(b.outL[i] - want));
	}
	check(worst < 1e-4, f("the old room's tail is whole, with the new room's sound over it (worst difference %.2g)", worst));
	b.silence(80000);
	check(!b.r.two() && b.has(a) && !b.has(bb), "once the old room has stopped ringing it is given back");
}

TEST(a_change_of_room_cut) {
	Bench b;
	b.c.tails = TAILS_CUT;
	const std::vector<float> ha = madeUp(40000, 300000, 89), hb = madeUp(20000, 15000, 97);
	Convolver* a = roomOf(ha, 1);
	b.r.give(a);
	b.silence(1000);
	b.forget();
	b.impulse();
	b.silence(4999);
	b.r.give(roomOf(hb, 2));
	b.silence(4000);
	const double before = b.most(4000, 5000), during = b.most(5000 + 720, 5000 + 1440), after = b.most(5000 + 1445, 9000);
	check(before > 0.3 && during < before && after == 0.0, f("TAILS at CUT: the old room is faded out in 30 ms (%.2f before, %.2f half way, %.2g after)", before, during, after));
	check(b.has(a) && !b.r.two(), "and given back at once");
	b.forget();
	b.impulse();
	b.silence(20000);
	check(b.against(0, hb, 20000) < 1e-4, "the new room has the sound from then on");
}

TEST(a_third_room) {
	Bench b;
	const std::vector<float> ha = madeUp(60000, 400000, 101), hb = madeUp(60000, 400000, 103), hc = madeUp(20000, 15000, 107);
	Convolver* a = roomOf(ha, 1);
	Convolver* bb = roomOf(hb, 2);
	Convolver* cc = roomOf(hc, 3);
	b.r.give(a);
	b.silence(1000);
	b.impulse();
	b.silence(2000);
	b.r.give(bb);
	b.silence(1000);
	b.impulse();
	b.silence(2000);
	check(b.r.two(), "two rooms ringing");
	b.r.give(cc);
	b.silence(10);
	check(b.r.sounding() == 2 && b.r.placed() == 3 && !b.r.canTake(), "a third room waits while the oldest makes way");
	b.silence(2000);
	check(b.r.sounding() == 3 && b.has(a) && !b.has(bb) && b.r.two(), "30 ms on the oldest has gone, the third has the sound and the second still rings");
	// and no fourth can crowd in before then
	b.forget();
	b.impulse();
	b.silence(100);
	check(std::fabs(b.outL[0] - (hc[0] + hb[4011])) < 1e-4, "the sound goes on: the third room's response over the second's tail");
}

TEST(back_to_a_room_still_ringing) {
	Bench b;
	const std::vector<float> ha = madeUp(40000, 30000, 109), hb = madeUp(40000, 30000, 113);
	Convolver* a = roomOf(ha, 1);
	Convolver* a2 = roomOf(ha, 1);
	b.r.give(a);
	b.silence(1000);
	b.forget();
	b.impulse();           // at 0, into the first room
	b.silence(2999);
	b.r.give(roomOf(hb, 2));
	b.silence(1000);
	b.impulse();           // at 4000, into the second
	b.silence(1999);
	b.r.give(a2);          // back to the first, which is still ringing
	b.silence(1000);
	check(b.has(a2) && b.r.sounding() == 1 && b.r.two(), "asked for a room that is still ringing, it goes back to it and hands back the copy");
	b.impulse();           // at 7000, into the first again
	b.silence(40000);
	double worst = 0;
	for (int i = 0; i < 47000; i++) {
		float want = i < 40000 ? ha[i] : 0.f;
		if (i >= 4000 && i - 4000 < 40000)
			want += hb[i - 4000];
		if (i >= 7000 && i - 7000 < 40000)
			want += ha[i - 7000];
		worst = std::max(worst, (double) std::fabs(b.outL[i] - want));
	}
	check(worst < 1e-4, f("nothing of either tail is lost (worst difference %.2g)", worst));
}

TEST(no_click) {
	// two rooms that sound the same: changing from one to the other mid-note is not heard
	const std::vector<float> h = madeUp(20000, 15000, 127);
	Bench plainOne, changed;
	plainOne.r.give(roomOf(h, 1));
	changed.r.give(roomOf(h, 1));
	double worst = 0, size = 0;
	for (int i = 0; i < 40000; i++) {
		const float x = (float) std::sin(2 * M_PI * 220.0 * i / 48000.0) + 0.3f * (float) std::sin(2 * M_PI * 3100.0 * i / 48000.0);
		if (i == 20000)
			changed.r.give(roomOf(h, 2));
		plainOne.step(x, x);
		changed.step(x, x);
		if (i > 1000) {
			worst = std::max(worst, (double) std::fabs(plainOne.outL[i] - changed.outL[i]));
			size = std::max(size, (double) std::fabs(plainOne.outL[i]));
		}
	}
	check(worst < 1e-3 * size, f("a change between two rooms that sound alike cannot be told from none (worst difference %.2g of %.2g)", worst, size));
}

TEST(reset_and_rates) {
	Bench b;
	const std::vector<float> h = madeUp(20000, 15000, 131);
	Convolver* a = roomOf(h, 1);
	Convolver* bb = roomOf(h, 2);
	Convolver* cc = roomOf(h, 3);
	b.r.give(a);
	b.silence(1000);
	b.impulse();
	b.r.give(bb);
	b.silence(1000);
	b.r.give(cc);
	b.r.reset();
	check(b.has(a) && b.has(bb) && b.has(cc) && b.r.placed() == 0 && !b.r.two(), "reset: every room is given back");
	b.forget();
	b.c.mix = 1.f;
	b.impulse();
	check(b.outL[0] == 0.f, "and there is no room for the sound");
	for (float rate : {44100.f, 96000.f, 192000.f}) {
		Bench x;
		x.rate = rate;
		x.r.setRate(rate);
		std::vector<float> one(1, 1.f);
		x.r.give(roomOf(one, 1));
		x.c.pre = 1.f;
		x.silence((int) rate);
		x.forget();
		x.impulse();
		x.silence((int) (0.3f * rate));
		size_t at = 0;
		for (size_t i = 0; i < x.outL.size(); i++)
			if (std::fabs(x.outL[i]) > std::fabs(x.outL[at]))
				at = i;
		check(std::fabs(at / rate - 0.25f) < 0.0005f, f("at %.0f Hz, PRE at full is a quarter of a second (%.1f ms)", rate, 1000.0 * at / rate));
	}
}

TEST(nothing_goes_wrong) {
	Bench b;
	const std::vector<float> h = madeUp(30000, 20000, 137);
	uint64_t key = 1;
	g_seed = 99;
	for (int i = 0; i < 200000; i++) {
		if (i % 7001 == 0 && b.r.canTake())
			b.r.give(roomOf(h, key++ % 3 + 1));
		if (i % 5003 == 0) {
			b.c.pre = i % 3 ? dice() * 2.f : NAN;
			b.c.tone = i % 5 ? dice() * 2.f : INFINITY;
			b.c.duck = i % 2 ? dice() * 3.f : NAN;
			b.c.mix = i % 4 ? std::fabs(dice()) : NAN;
			b.c.tails = i % 3;
		}
		const float x = i % 9973 == 0 ? NAN : i % 9967 == 0 ? INFINITY : 10.f * dice();
		b.step(x, 10.f * dice());
		if (i % 1000 == 0)
			b.collect();
	}
	check(b.finite, "knobs and sound that are not numbers, with the room changing all the while: every output still a number");
	Reverb fresh; // never told its rate
	Controls c;
	float l, r, ring;
	fresh.process(c, 1.f, 1.f, l, r, ring);
	check(std::isfinite(l) && std::isfinite(r), "a reverb never told its rate still answers");
}

TEST(a_change_of_room_move) {
	const std::vector<float> ha = madeUp(40000, 300000, 211), hb = madeUp(20000, 26000, 213);
	const int n = 60000, at = 6000;
	const std::vector<float> x = sparse(n, 9000, 215);
	const std::vector<double> inA = plain(x, ha), inB = plain(x, hb);
	Bench b;
	b.c.tails = TAILS_MOVE;
	Convolver* a = roomOf(ha, 1);
	b.r.give(a);
	b.silence(1000);
	b.forget();
	int crossed = -1;
	bool wasMoving = false;
	for (int i = 0; i < n; i++) {
		if (i == at)
			b.r.give(roomOf(hb, 2));
		b.step(x[i], x[i]);
		if (i == at + 100)
			wasMoving = b.r.moving() && b.r.two();
		if (crossed < 0 && i > at && !b.r.two())
			crossed = i - at;
	}
	double before = 0, after = 0, size = 0, during = 0, bound = 0;
	for (int i = 0; i < at; i++)
		before = std::max(before, std::fabs(b.outL[i] - inA[i]));
	for (int i = at + crossed + 1; i < n; i++) {
		after = std::max(after, std::fabs(b.outL[i] - inB[i]));
		size = std::max(size, std::fabs(inB[i]));
	}
	// on the way it is never more than the two rooms together
	for (int i = at; i <= at + crossed; i++) {
		during = std::max(during, (double) std::fabs(b.outL[i]));
		bound = std::max(bound, std::fabs(inA[i]) + std::fabs(inB[i]));
	}
	check(before < 2e-4 * 30 && wasMoving, f("TAILS at MOVE: until the change the sound is in the first room (worst difference %.2g)", before));
	check(crossed > 240 && crossed <= 8192 + 240 + 2 && b.has(a), f("the old room is done with after %.0f samples, within its 8,192 and the fade, and given back", crossed));
	check(after < 2e-4 * std::max(1.0, size) && size > 0.5, f("and from then on everything that went in, before the change as well as after, is heard in the new room (worst difference %.2g of %.2g)", after, size));
	check(during <= bound * 1.001 + 1e-3 && b.finite, f("on the way it is never more than the two together (%.2f of %.2f)", during, bound));
}

TEST(a_move_is_not_heard_between_like_rooms) {
	// two rooms that sound the same: the sound moved from one to the other, tail and all, cannot be told from no change
	const std::vector<float> h = madeUp(30000, 60000, 217);
	Bench plainOne, changed;
	changed.c.tails = TAILS_MOVE;
	plainOne.r.give(roomOf(h, 1));
	changed.r.give(roomOf(h, 1));
	double worst = 0, size = 0;
	bool moved = false;
	for (int i = 0; i < 60000; i++) {
		// a note, then its tail: the change comes in the tail
		const float x = i < 15000 ? (float) std::sin(2 * M_PI * 220.0 * i / 48000.0) + 0.3f * (float) std::sin(2 * M_PI * 3100.0 * i / 48000.0) : 0.f;
		if (i == 17777)
			changed.r.give(roomOf(h, 2));
		plainOne.step(x, x);
		changed.step(x, x);
		moved = moved || changed.r.moving();
		if (i > 1000) {
			worst = std::max(worst, (double) std::fabs(plainOne.outL[i] - changed.outL[i]));
			size = std::max(size, (double) std::fabs(plainOne.outL[i]));
		}
	}
	check(moved && !changed.r.two() && changed.r.sounding() == 2 && worst < 1e-4 * size, f("a move between two rooms that sound alike cannot be told from none, at any sample of the tail (worst difference %.2g of %.2g)", worst, size));
}

TEST(moves_one_after_another) {
	const std::vector<float> ha = madeUp(30000, 200000, 219), hb = madeUp(24000, 150000, 221), hc = madeUp(20000, 26000, 223);
	const int n = 56000;
	const std::vector<float> x = sparse(n, 9000, 225);
	const std::vector<double> inA = plain(x, ha), inC = plain(x, hc);
	// turned round on the way: back to the room it was leaving
	{
		Bench b;
		b.c.tails = TAILS_MOVE;
		Convolver* a = roomOf(ha, 1);
		Convolver* other = roomOf(hb, 2);
		Convolver* copy = roomOf(ha, 1);
		b.r.give(a);
		b.silence(1000);
		b.forget();
		for (int i = 0; i < n; i++) {
			if (i == 5000)
				b.r.give(other);
			if (i == 5700)
				b.r.give(copy);
			b.step(x[i], x[i]);
		}
		double worst = 0, size = 0;
		for (int i = 5700 + 8192 + 500; i < n; i++) {
			worst = std::max(worst, std::fabs(b.outL[i] - inA[i]));
			size = std::max(size, std::fabs(inA[i]));
		}
		check(b.has(copy) && b.has(other) && !b.r.two() && b.r.sounding() == 1 && worst < 2e-4 * std::max(1.0, size) && b.finite,
			f("asked to go back while on the way: the sound turns round, and is whole in the room it started in (worst difference %.2g of %.2g)", worst, size));
	}
	// a second move before the first is done: the oldest is faded out, and the sound goes on to the third
	{
		Bench b;
		b.c.tails = TAILS_MOVE;
		Convolver* a = roomOf(ha, 1);
		b.r.give(a);
		b.silence(1000);
		b.forget();
		int gone = -1;
		for (int i = 0; i < n; i++) {
			if (i == 5000)
				b.r.give(roomOf(hb, 2));
			if (i == 5600)
				b.r.give(roomOf(hc, 3));
			b.step(x[i], x[i]);
			if (gone < 0 && i > 5600 && b.has(a))
				gone = i - 5600;
		}
		double worst = 0, size = 0;
		for (int i = 5600 + 1440 + 8192 + 500; i < n; i++) {
			worst = std::max(worst, std::fabs(b.outL[i] - inC[i]));
			size = std::max(size, std::fabs(inC[i]));
		}
		check(gone > 0 && gone <= 1442 && b.r.sounding() == 3 && !b.r.two(), f("a second move before the first is done: the oldest room is faded out in 30 ms (%.0f samples)", gone));
		check(worst < 2e-4 * std::max(1.0, size) && size > 0.5 && b.finite, f("and the sound, all of it, ends in the third (worst difference %.2g of %.2g)", worst, size));
	}
	// with a room ringing on from before (TAILS was at RING), MOVE to the room it is in is a move like any other
	{
		Bench b;
		Convolver* a = roomOf(ha, 1);
		b.r.give(a);
		b.silence(1000);
		b.impulse();
		b.silence(2000);
		b.r.give(roomOf(hb, 2));
		b.silence(2000);
		b.c.tails = TAILS_MOVE;
		b.r.give(roomOf(ha, 1));
		b.silence(1500);
		const bool faded = b.has(a);
		b.silence(9000);
		check(faded && b.r.sounding() == 1 && !b.r.two() && b.finite, "at MOVE a room still ringing from before makes way first, as a third would");
	}
}

TEST(cost_of_a_move) {
	const int length = 264000;
	const std::vector<float> h = madeUp(length, 250000, 3);
	Bench b;
	b.c.tails = TAILS_MOVE;
	b.r.give(roomOf(h, 1));
	b.silence(100);
	g_seed = 5;
	for (int i = 0; i < 48000; i++)
		b.step(dice(), dice());
	Controls c = b.c;
	float l, r, ring, sum = 0;
	double first = 0, worst = 0, all = 0;
	int moves = 0;
	for (int m = 0; m < 6; m++) {
		b.r.give(roomOf(h, 2 + m));
		for (int i = 0; i < 9600; i++) {
			const auto t0 = std::chrono::steady_clock::now();
			b.r.process(c, dice(), dice(), l, r, ring);
			const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
			if (i == 0)
				first = std::max(first, took);
			else
				worst = std::max(worst, took);
			all += took;
			sum += l;
		}
		moves += b.r.sounding() == (uint64_t) (2 + m) && !b.r.two();
		b.collect();
	}
	std::printf("  (a move between two of the longest rooms: the sample that takes over costs %.0f us at worst, %.1f%% of 256 samples' time; the worst other sample %.0f us; on the way %.1f%% of one core at 48 kHz)\n",
		first * 1e6, first / (256.0 / 48000) * 100, worst * 1e6, all / (6 * 9600) * 48000 * 100);
	check(std::isfinite(sum) && moves == 6 && first < 256.0 / 48000, "six moves between the longest rooms, each done within a fifth of a second, none taking a block's time");
}

TEST(cost_of_two) {
	const int length = 264000;
	const std::vector<float> h = madeUp(length, 250000, 3);
	Bench b;
	b.r.give(roomOf(h, 1));
	b.silence(100);
	g_seed = 5;
	for (int i = 0; i < 4800; i++)
		b.step(dice(), dice());
	b.r.give(roomOf(h, 2));
	b.forget();
	const int n = 48000 * 3;
	Controls c = b.c;
	float l, r, ring, sum = 0;
	const auto t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < n; i++) {
		b.r.process(c, dice(), dice(), l, r, ring);
		sum += l;
	}
	const double each = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / n;
	std::printf("  (two of the longest rooms ringing, and everything around them: %.0f ns a sample, %.1f%% of one core at 48 kHz)\n", each * 1e9, each * 48000 * 100);
	check(std::isfinite(sum) && b.r.two(), "two rooms at once");
}

int main() {
	RUN(transform);
	RUN(against_the_plain_sum);
	RUN(no_delay);
	RUN(rest);
	RUN(taking_over);
	RUN(cost);
	RUN(laws);
	RUN(measuring_decay);
	RUN(stretching);
	RUN(one_room_within_another);
	RUN(decay_and_ruin);
	RUN(shaping);
	RUN(dry_and_wet);
	RUN(pre);
	RUN(tone);
	RUN(duck_and_ring);
	RUN(a_change_of_room_ring);
	RUN(a_change_of_room_cut);
	RUN(a_third_room);
	RUN(back_to_a_room_still_ringing);
	RUN(no_click);
	RUN(a_change_of_room_move);
	RUN(a_move_is_not_heard_between_like_rooms);
	RUN(moves_one_after_another);
	RUN(cost_of_a_move);
	RUN(reset_and_rates);
	RUN(nothing_goes_wrong);
	RUN(cost_of_two);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
