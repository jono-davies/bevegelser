// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Room.hpp"
#include <algorithm>
#include <cmath>

namespace stede {

static float unit(float k) { return std::isfinite(k) ? std::min(1.f, std::max(0.f, k)) : 0.f; }

float sizeOf(float knob) { return std::pow(2.f, 2.f * unit(knob) - 1.f); }
float decayOf(float knob) { return std::pow(10.f, unit(knob) - 1.f); }

int momentsKept(float amount, int moments) {
	const float a = unit(amount);
	if (a <= 0.f || moments <= MOMENTS_LEFT)
		return moments;
	return std::max(MOMENTS_LEFT, (int) std::lround(std::exp(std::log((double) moments) * (1.0 - a) + std::log((double) MOMENTS_LEFT) * a)));
}

Response together(const Response& inner, const Response& outer) {
	Response out;
	out.rate = inner.rate;
	const int na = inner.size(), nb = outer.size();
	if (na == 0 || nb == 0)
		return out;
	const int n = na + nb - 1;
	int size = 2;
	while (size < n)
		size <<= 1;
	const Fft fft(size);
	std::vector<float> are(size), aim(size), bre(size), bim(size);
	for (int c = 0; c < 2; c++) {
		const std::vector<float>& a = c ? inner.r : inner.l;
		const std::vector<float>& b = c ? outer.r : outer.l;
		std::fill(are.begin(), are.end(), 0.f);
		std::fill(aim.begin(), aim.end(), 0.f);
		std::fill(bre.begin(), bre.end(), 0.f);
		std::fill(bim.begin(), bim.end(), 0.f);
		std::copy(a.begin(), a.end(), are.begin());
		std::copy(b.begin(), b.end(), bre.begin());
		fft.forward(are.data(), aim.data());
		fft.forward(bre.data(), bim.data());
		for (int i = 0; i < size; i++) {
			const float re = are[i] * bre[i] - aim[i] * bim[i], im = are[i] * bim[i] + aim[i] * bre[i];
			are[i] = re;
			aim[i] = im;
		}
		fft.inverse(are.data(), aim.data());
		(c ? out.r : out.l).assign(are.begin(), are.begin() + n);
	}
	return out;
}

// A sinc under a Blackman window, sixteen crossings a side, looked up from a
// table: when the response is made shorter the sinc is made wider, so that
// what could not be carried at the new length is taken out first.
Response stretched(const Response& a, double factor) {
	Response out;
	out.rate = a.rate;
	const int n = a.size();
	if (n == 0 || !(factor > 0.0) || !std::isfinite(factor))
		return out;
	if (std::fabs(factor - 1.0) < 1e-9)
		return a;
	const int m = (int) std::min((double) (4 * MOST), std::max(1.0, std::floor(n * factor + 0.5)));
	const int CROSSINGS = 16, STEPS = 256;
	static std::vector<float> table;
	static bool made = false;
	if (!made) {
		// (made once; the functions here are only ever called from one thread at a time for a module, and the table is the same whoever makes it)
		std::vector<float> t(CROSSINGS * STEPS + 2);
		for (size_t i = 0; i < t.size(); i++) {
			const double u = (double) i / STEPS, x = u / CROSSINGS;
			const double window = x >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos(M_PI * x) + 0.08 * std::cos(2.0 * M_PI * x);
			t[i] = (float) ((u == 0.0 ? 1.0 : std::sin(M_PI * u) / (M_PI * u)) * window);
		}
		table.swap(t);
		made = true;
	}
	const double c = std::min(1.0, factor), reach = CROSSINGS / c;
	out.l.assign(m, 0.f);
	out.r.assign(m, 0.f);
	for (int j = 0; j < m; j++) {
		const double t = j / factor;
		const int from = std::max(0, (int) std::ceil(t - reach)), to = std::min(n - 1, (int) std::floor(t + reach));
		double sl = 0.0, sr = 0.0;
		for (int i = from; i <= to; i++) {
			const double u = std::fabs(c * (t - i)) * STEPS;
			const int at = (int) u;
			if (at >= CROSSINGS * STEPS)
				continue;
			const double w = table[at] + (table[at + 1] - table[at]) * (u - at);
			sl += w * a.l[i];
			sr += w * a.r[i];
		}
		out.l[j] = (float) (c * sl);
		out.r[j] = (float) (c * sr);
	}
	return out;
}

double decayOf(const Response& a) {
	const int n = a.size();
	if (n < 2 || !(a.rate > 0.0))
		return 0.0;
	std::vector<double> left(n);
	int peak = 0;
	double most = -1.0;
	for (int i = 0; i < n; i++) {
		const double e = (double) a.l[i] * a.l[i] + (double) a.r[i] * a.r[i];
		left[i] = e;
		if (e > most) {
			most = e;
			peak = i;
		}
	}
	double acc = 0.0;
	for (int i = n - 1; i >= peak; i--) {
		acc += left[i];
		left[i] = acc;
	}
	if (!(acc > 0.0))
		return 0.0;
	const double a5 = acc * std::pow(10.0, -0.5), a25 = acc * std::pow(10.0, -2.5);
	int t5 = -1, t25 = -1;
	for (int i = peak; i < n; i++) {
		if (t5 < 0 && left[i] <= a5)
			t5 = i;
		if (left[i] <= a25) {
			t25 = i;
			break;
		}
	}
	if (t5 < 0 || t25 < 0)
		return 0.0;
	return 3.0 * (t25 - t5) / a.rate;
}

void fall(Response& a, double from, double to) {
	if (!(from > 0.0) || !(to > 0.0) || to >= from || !(a.rate > 0.0))
		return;
	// 60 dB in `to` seconds where it was 60 dB in `from`: the difference, as a slope
	const double slope = -3.0 * (1.0 / to - 1.0 / from) / a.rate; // in powers of ten a sample
	const double step = std::pow(10.0, slope);
	double g = 1.0;
	for (int i = 0; i < a.size(); i++) {
		a.l[i] = (float) (a.l[i] * g);
		a.r[i] = (float) (a.r[i] * g);
		g *= step;
	}
}

void ruin(Response& a, float amount, double* share) {
	const int n = a.size();
	if (share)
		*share = 1.0;
	if (!(amount > 0.f) || n == 0)
		return;
	const int moment = std::max(8, (int) std::lround(a.rate / 1000.0));
	const int moments = (n + moment - 1) / moment;
	const int keep = momentsKept(amount, moments);
	if (keep >= moments)
		return;
	std::vector<double> energy(moments, 0.0);
	double before = 0.0;
	for (int i = 0; i < n; i++) {
		const double e = (double) a.l[i] * a.l[i] + (double) a.r[i] * a.r[i];
		energy[i / moment] += e;
		before += e;
	}
	// How strong a moment is: its energy, over the average of the fifty-one
	// around it to the power STANDING. At 0 that is energy alone, and the
	// strongest would all be the room's first few milliseconds, with nothing
	// of its walls; at 1 it is only how far a moment stands out from those
	// around it, and the strongest are scraps of the quiet end, which holding
	// the level then lifts by 20 to 65 dB in the rooms that ship. At three
	// quarters a moment that stands out is kept ahead of a louder one that
	// does not, the kept moments still reach well into the fall, and the lift
	// stays under about 13 dB in those rooms.
	const double STANDING = 0.75;
	const int AROUND = 25;
	std::vector<double> score(moments);
	double window = 0.0;
	int count = 0;
	for (int i = 0; i < std::min(moments, AROUND); i++) {
		window += energy[i];
		count++;
	}
	for (int i = 0; i < moments; i++) {
		if (i + AROUND < moments) {
			window += energy[i + AROUND];
			count++;
		}
		if (i - AROUND - 1 >= 0) {
			window -= energy[i - AROUND - 1];
			count--;
		}
		const double around = std::max(window, 0.0) / std::max(count, 1);
		score[i] = around > 0.0 ? energy[i] / std::pow(around, STANDING) : 0.0;
	}
	std::vector<int> order(moments);
	for (int i = 0; i < moments; i++)
		order[i] = i;
	// the strongest first; of two as strong, the earlier
	std::sort(order.begin(), order.end(), [&](int x, int y) { return score[x] != score[y] ? score[x] > score[y] : x < y; });
	std::vector<char> kept(moments, 0);
	for (int i = 0; i < keep; i++)
		kept[order[i]] = 1;
	// what is not kept is silenced, and a kept moment's open edges are eased
	const int ease = std::max(1, moment / 4);
	double after = 0.0;
	for (int m = 0; m < moments; m++) {
		const int from = m * moment, to = std::min(n, from + moment);
		for (int i = from; i < to; i++) {
			float g = 0.f;
			if (kept[m]) {
				g = 1.f;
				if (i - from < ease && !(m > 0 && kept[m - 1]))
					g *= 0.5f - 0.5f * (float) std::cos(M_PI * (i - from + 0.5) / ease);
				if (to - 1 - i < ease && !(m + 1 < moments && kept[m + 1]))
					g *= 0.5f - 0.5f * (float) std::cos(M_PI * (to - 1 - i + 0.5) / ease);
			}
			a.l[i] *= g;
			a.r[i] *= g;
			after += (double) a.l[i] * a.l[i] + (double) a.r[i] * a.r[i];
		}
	}
	if (share && before > 0.0)
		*share = after / before;
	if (after > 0.0) {
		const float g = (float) std::sqrt(before / after);
		for (int i = 0; i < n; i++) {
			a.l[i] *= g;
			a.r[i] *= g;
		}
	}
}

void backwards(Response& a) {
	std::reverse(a.l.begin(), a.l.end());
	std::reverse(a.r.begin(), a.r.end());
}

void cap(Response& a, int samples) {
	if (samples < 1 || a.size() <= samples)
		return;
	a.l.resize(samples);
	a.r.resize(samples);
	const int fade = std::max(1, samples / 20);
	for (int i = 0; i < fade; i++) {
		const float g = 0.5f - 0.5f * (float) std::cos(M_PI * (i + 0.5) / fade);
		a.l[samples - 1 - i] *= g;
		a.r[samples - 1 - i] *= g;
	}
}

void level(Response& a) {
	double e = 0.0;
	for (int i = 0; i < a.size(); i++) {
		if (!std::isfinite(a.l[i]))
			a.l[i] = 0.f;
		if (!std::isfinite(a.r[i]))
			a.r[i] = 0.f;
		e += (double) a.l[i] * a.l[i] + (double) a.r[i] * a.r[i];
	}
	if (!(e > 0.0))
		return;
	const float g = (float) (1.0 / std::sqrt(e / 2.0));
	for (int i = 0; i < a.size(); i++) {
		a.l[i] *= g;
		a.r[i] *= g;
	}
}

Response shaped(const Response& base, const Shape& shape, double rate, float* decay) {
	if (!(rate > 0.0) || !std::isfinite(rate))
		rate = 48000.0;
	Response a = stretched(base, sizeOf(shape.size) * rate / (base.rate > 0.0 ? base.rate : 48000.0));
	a.rate = rate;
	cap(a, (int) std::min((double) MOST, LONGEST * rate));
	double t = decayOf(a);
	const float d = decayOf(shape.decay);
	if (d < 1.f && t > 0.0) {
		fall(a, t, d * t);
		t *= d;
	}
	ruin(a, shape.ruin);
	if (shape.reverse)
		backwards(a);
	level(a);
	if (decay)
		*decay = (float) t;
	return a;
}

std::shared_ptr<Kernel> kernelOf(const Response& a, uint64_t key, float decay) {
	std::shared_ptr<Kernel> k = makeKernel(a.l.data(), a.r.data(), a.size(), key);
	k->seconds = (float) a.seconds();
	k->decay = decay;
	// the picture: each part's loudness against the loudest part's, 72 dB to the screen's height
	const int n = a.size();
	double part[OUTLINE] = {}, most = 0.0;
	for (int p = 0; p < OUTLINE && n > 0; p++) {
		const int from = (int) ((long) n * p / OUTLINE), to = std::max(from + 1, (int) ((long) n * (p + 1) / OUTLINE));
		double e = 0.0;
		for (int i = from; i < to && i < n; i++)
			e += (double) a.l[i] * a.l[i] + (double) a.r[i] * a.r[i];
		part[p] = e / (to - from);
		most = std::max(most, part[p]);
	}
	for (int p = 0; p < OUTLINE; p++) {
		const double db = most > 0.0 && part[p] > 0.0 ? 10.0 * std::log10(part[p] / most) : -200.0;
		k->outline[p] = (float) std::min(1.0, std::max(0.0, 1.0 + db / 72.0));
	}
	return k;
}

} // namespace stede
