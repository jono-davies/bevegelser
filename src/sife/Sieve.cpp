// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Sieve.hpp"
#include <algorithm>
#include <cmath>

namespace sife {

namespace {
const float PI = 3.14159265358979f;
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
} // namespace

float fadeTime(float fade) { return 0.05f * std::pow(400.f, clampf(fade, 0.f, NEVER) / NEVER); }

Sieve::Sieve() {
	window.resize(MOST);
	weight.resize(MOST / 2 + 1);
	swap.resize(MOST);
	twiddle.resize(MOST / 2);
	for (std::vector<float>* v : {&inL, &inR, &inS, &outL, &outR, &heldL, &heldR})
		v->assign(MOST, 0.f);
	for (std::vector<Cx>* v : {&z, &zs, &y})
		v->assign(MOST, Cx(0.f, 0.f));
	for (std::vector<Cx>* v : {&xL, &xR, &lastL, &lastR, &hL, &hR, &turnL, &turnR})
		v->assign(MOST / 2 + 1, Cx(0.f, 0.f));
	for (std::vector<float>* v : {&gL, &gR, &keptGL, &keptGR})
		v->assign(MOST / 2 + 1, 0.f);
	rank.assign(3 * (MOST / 2 + 1), 0.f);
	resize(1024);
}

void Sieve::setRate(float r) {
	rate = r > 1000.f ? r : 48000.f;
	mult = rate >= 170000.f ? 4 : (rate >= 85000.f ? 2 : 1); // the frame is reckoned again at the next sample
}

int Sieve::wanted(const Knobs& k) const { return (256 << std::max(0, std::min(SIZES - 1, k.size))) * mult; }

void Sieve::reset() {
	for (std::vector<float>* v : {&inL, &inR, &inS, &outL, &outR, &heldL, &heldR})
		std::fill(v->begin(), v->end(), 0.f);
	for (std::vector<Cx>* v : {&xL, &xR, &lastL, &lastR, &hL, &hR, &turnL, &turnR})
		std::fill(v->begin(), v->end(), Cx(0.f, 0.f));
	std::fill(keptGL.begin(), keptGL.end(), 0.f);
	std::fill(keptGR.begin(), keptGR.end(), 0.f);
	for (int b = 0; b < BANDS; b++)
		shownKept[b] = shownLost[b] = 0.f;
	pos = count = frames = 0;
	dropAsk = dropped = false;
	loss = 0.f;
}

void Sieve::resize(int frame) {
	n = frame;
	hop = n / 4;
	int bits = 0;
	while ((1 << bits) < n)
		bits++;
	for (int i = 0; i < n; i++) {
		int r = 0;
		for (int b = 0; b < bits; b++)
			if (i & (1 << b))
				r |= 1 << (bits - 1 - b);
		swap[i] = r;
		window[i] = 0.5f - 0.5f * std::cos(2.f * PI * (float) i / (float) n);
	}
	for (int i = 0; i < n / 2; i++)
		twiddle[i] = Cx(std::cos(2.f * PI * (float) i / (float) n), -std::sin(2.f * PI * (float) i / (float) n));
	weighWas = -1.f;
	reset();
}

// In place, a power of two long. Back is not scaled.
void Sieve::transform(Cx* a, bool back) {
	for (int i = 0; i < n; i++)
		if (swap[i] > i)
			std::swap(a[i], a[swap[i]]);
	for (int len = 2; len <= n; len <<= 1) {
		const int half = len >> 1, stride = n / len;
		for (int i = 0; i < n; i += len)
			for (int j = 0; j < half; j++) {
				Cx w = twiddle[j * stride];
				if (back)
					w = std::conj(w);
				const Cx u = a[i + j];
				const Cx v = Cx(a[i + j + half].real() * w.real() - a[i + j + half].imag() * w.imag(),
					a[i + j + half].real() * w.imag() + a[i + j + half].imag() * w.real());
				a[i + j] = u + v;
				a[i + j + half] = u - v;
			}
	}
}

void Sieve::process(float l, float r, float s, bool sideThere, bool drop, const Knobs& k, Heard& out) {
	// A change of frame: the outputs fade out, the frame is changed, and once the new frames have
	// filled they fade in again, so that there is a short gap and no click.
	const float step = 1.f / (0.004f * rate);
	if (change == 0 && wanted(k) != n)
		change = 1;
	if (change == 1) {
		level -= step;
		if (level <= 0.f) {
			level = 0.f;
			resize(wanted(k));
			change = 2;
			wait = n;
		}
	}
	else if (change == 2) {
		if (--wait <= 0)
			change = 3;
	}
	else if (change == 3) {
		level += step;
		if (level >= 1.f) {
			level = 1.f;
			change = 0;
		}
	}
	// What comes out now is what came in a frame ago.
	const float thenL = inL[pos], thenR = inR[pos];
	const float gotL = outL[pos], gotR = outR[pos];
	const float keptL = gotL + heldL[pos], keptR = gotR + heldR[pos];
	const float lostL = thenL - gotL, lostR = thenR - gotR;
	// SPARE: some of what did not get through is let through after all, and is then not lost.
	const float spare = clampf(k.spare, 0.f, 1.f);
	out.keptL = level * (keptL + spare * lostL);
	out.keptR = level * (keptR + spare * lostR);
	out.lostL = level * (1.f - spare) * lostL;
	out.lostR = level * (1.f - spare) * lostR;
	out.loss = loss * (1.f - spare) * (1.f - spare);
	outL[pos] = outR[pos] = heldL[pos] = heldR[pos] = 0.f;
	// AGAIN: what got through goes round, a frame late, to be sieved with what comes in. It is bent at
	// 12 V on the way, so that it cannot run away.
	const float again = MOST_AGAIN * clampf(k.again, 0.f, 1.f);
	if (again > 0.f) {
		l += again * 12.f * std::tanh(keptL / 12.f);
		r += again * 12.f * std::tanh(keptR / 12.f);
	}
	// held within 100 V, far past anything a patch gives, so that nothing can overflow
	inL[pos] = std::isfinite(l) ? clampf(l, -100.f, 100.f) : 0.f;
	inR[pos] = std::isfinite(r) ? clampf(r, -100.f, 100.f) : 0.f;
	inS[pos] = std::isfinite(s) ? clampf(s, -100.f, 100.f) : 0.f;
	pos = (pos + 1) % n;
	dropAsk = dropAsk || drop;
	if (++count >= hop) {
		count = 0;
		frame(sideThere, k);
		dropAsk = drop;
	}
}

// A moment: the last n samples, parted into partials, judged, and put back.
void Sieve::frame(bool sideThere, const Knobs& k) {
	const int half = n / 2, bins = half + 1;
	const bool rival = sideThere && k.side > 0.f;
	for (int i = 0; i < n; i++) {
		const int at = (pos + i) % n;
		z[i] = Cx(inL[at] * window[i], inR[at] * window[i]);
		if (rival)
			zs[i] = Cx(inS[at] * window[i], 0.f);
	}
	transform(z.data(), false);
	if (rival)
		transform(zs.data(), false);
	// the two sides' partials, out of the one transform
	std::swap(xL, lastL);
	std::swap(xR, lastR);
	for (int b = 0; b < bins; b++) {
		const Cx a = z[b], c = std::conj(z[(n - b) % n]);
		xL[b] = 0.5f * (a + c);
		xR[b] = Cx(0.f, -0.5f) * (a - c);
	}

	// Which partials count for most: a tilt, low to high.
	if (k.weigh != weighWas) {
		weighWas = k.weigh;
		const float power = -0.5f + 2.f * clampf(k.weigh, 0.f, 1.f);
		for (int b = 0; b < bins; b++)
			weight[b] = std::pow((float) (b + 1) / (float) bins, power);
	}

	const bool wasDropped = dropped;
	dropped = dropAsk;
	float powerIn = 0.f, powerLost = 0.f;
	if (!dropped) {
		// The budget: how many partials it affords, of the two sides' together.
		const int all = 2 * bins;
		const float frac = std::pow(2.f, -std::log2((float) all) * (1.f - clampf(k.budget, 0.f, 1.f)));
		const int afford = std::max(1, std::min(all, (int) std::lround(frac * (float) all)));
		partials = all;
		afforded = afford;
		int ranked = 0;
		for (int b = 0; b < bins; b++) {
			rank[ranked++] = gL[b] = weight[b] * std::abs(xL[b]);
			rank[ranked++] = gR[b] = weight[b] * std::abs(xR[b]);
		}
		if (rival) {
			const float loud = clampf(k.side, 0.f, 2.f);
			for (int b = 0; b < bins; b++)
				rank[ranked++] = loud * weight[b] * std::abs(zs[b]);
		}
		float bar = 0.f; // a partial as loud as this, weighed, gets through
		if (afford < ranked) {
			std::nth_element(rank.begin(), rank.begin() + (afford - 1), rank.begin() + ranked, [](float a, float c) { return a > c; });
			bar = rank[afford - 1];
			// with nothing under the bar to tell it from, everything is as loud as everything else
			if (!(bar > 1e-12f))
				bar = 0.f;
		}
		const float edge = clampf(k.edge, 0.f, 1.f);
		const float slope = 1.f + 11.f * (1.f - edge) * (1.f - edge); // soft: the gain falls as the loudness does; harder: far faster
		const float step = 24.f * k.grain * k.grain; // dB
		for (int side = 0; side < 2; side++) {
			std::vector<float>& g = side ? gR : gL;
			const std::vector<Cx>& x = side ? xR : xL;
			for (int b = 0; b < bins; b++) {
				const float loud = g[b];
				float gain = 1.f;
				if (bar > 0.f && loud < bar)
					gain = edge > 0.f && loud > 0.f ? std::pow(loud / bar, slope) : 0.f;
				if (step > 0.01f && gain > 0.f) {
					const float mag = std::abs(x[b]);
					if (mag > 1e-9f) {
						const float db = 20.f * std::log10(mag);
						// written down as the step at or under it, so that a partial is never made louder
						gain *= std::pow(10.f, (step * std::floor(db / step) - db) / 20.f);
					}
				}
				g[b] = gain;
				const float p = std::norm(x[b]) * (b == 0 || b == half ? 1.f : 2.f);
				powerIn += p;
				powerLost += p * (1.f - gain) * (1.f - gain);
			}
		}
		std::copy(gL.begin(), gL.begin() + bins, keptGL.begin());
		std::copy(gR.begin(), gR.begin() + bins, keptGR.begin());
		for (int b = 0; b < bins; b++) {
			const Cx a = gL[b] * xL[b], c = gR[b] * xR[b];
			y[b] = a + Cx(0.f, 1.f) * c;
			if (b > 0 && b < half)
				y[n - b] = std::conj(a) + Cx(0.f, 1.f) * std::conj(c);
		}
		transform(y.data(), true);
		const float scale = 1.f / (1.5f * (float) n);
		for (int i = 0; i < n; i++) {
			const int at = (pos + i) % n;
			outL[at] += y[i].real() * window[i] * scale;
			outR[at] += y[i].imag() * window[i] * scale;
		}
		loss = powerIn > 1e-12f ? clampf(powerLost / powerIn, 0.f, 1.f) : 0.f;
	}
	else {
		// Nothing of this moment gets through. With HOLD the last moment that did rings on: each of
		// its partials keeps its loudness and turns on by as much as it last turned in a hop.
		loss = 1.f;
		if (k.hold && frames >= 2) {
			if (!wasDropped) {
				for (int b = 0; b < bins; b++) {
					// lastL is the moment before this one, which got through; xL was swapped, so the one
					// before that is gone: the turn is reckoned from this moment's partials against the last
					const Cx tL = xL[b] * std::conj(lastL[b]), tR = xR[b] * std::conj(lastR[b]);
					const float mL = std::abs(tL), mR = std::abs(tR);
					turnL[b] = mL > 1e-20f ? tL / mL : Cx(1.f, 0.f);
					turnR[b] = mR > 1e-20f ? tR / mR : Cx(1.f, 0.f);
					hL[b] = keptGL[b] * lastL[b];
					hR[b] = keptGR[b] * lastR[b];
				}
			}
			// FADE: how much of it is left after each hop
			const float left = k.fade >= NEVER ? 1.f : std::pow(10.f, -(float) hop / (rate * fadeTime(k.fade)));
			for (int b = 0; b < bins; b++) {
				hL[b] *= turnL[b] * left;
				hR[b] *= turnR[b] * left;
				const Cx a = hL[b], c = hR[b];
				y[b] = a + Cx(0.f, 1.f) * c;
				if (b > 0 && b < half)
					y[n - b] = std::conj(a) + Cx(0.f, 1.f) * std::conj(c);
			}
			transform(y.data(), true);
			const float scale = 1.f / (1.5f * (float) n);
			for (int i = 0; i < n; i++) {
				const int at = (pos + i) % n;
				heldL[at] += y[i].real() * window[i] * scale;
				heldR[at] += y[i].imag() * window[i] * scale;
			}
		}
		for (int b = 0; b < bins; b++)
			gL[b] = gR[b] = 0.f;
	}
	if (frames < 2)
		frames++;

	// for the screen: the loudest kept and lost partial in each band, bands evenly spaced in pitch
	for (int band = 0; band < BANDS; band++) {
		const float lo = 2.f * std::pow((float) half / 2.f, (float) band / (float) BANDS);
		const float hi = 2.f * std::pow((float) half / 2.f, (float) (band + 1) / (float) BANDS);
		const int from = std::min(half, (int) lo), to = std::min(half, std::max((int) lo, (int) hi - 1));
		float kept = 0.f, lost = 0.f;
		for (int b = from; b <= to; b++) {
			const float mL = std::abs(xL[b]), mR = std::abs(xR[b]);
			kept = std::max(kept, std::max(mL * gL[b], mR * gR[b]));
			lost = std::max(lost, std::max(mL * (1.f - gL[b]), mR * (1.f - gR[b])));
		}
		shownKept[band] = kept * 4.f / (float) n;
		shownLost[band] = lost * 4.f / (float) n;
	}
}

} // namespace sife
