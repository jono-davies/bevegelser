// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
#include "Convolver.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace stede {

// ------------------------------------------------------------------ transform

Fft::Fft(int size) : n(size) {
	cs.resize(n / 2 > 0 ? n / 2 : 1);
	sn.resize(cs.size());
	for (int k = 0; k < n / 2; k++) {
		const double a = 2.0 * M_PI * k / n;
		cs[k] = (float) std::cos(a);
		sn[k] = (float) std::sin(a);
	}
	for (int i = 1, j = 0; i < n; i++) {
		int bit = n >> 1;
		for (; j & bit; bit >>= 1)
			j ^= bit;
		j ^= bit;
		if (i < j) {
			swaps.push_back(i);
			swaps.push_back(j);
		}
	}
}

void Fft::run(float* re, float* im, bool back) const {
	for (size_t s = 0; s + 1 < swaps.size(); s += 2) {
		std::swap(re[swaps[s]], re[swaps[s + 1]]);
		std::swap(im[swaps[s]], im[swaps[s + 1]]);
	}
	const float sign = back ? 1.f : -1.f;
	for (int len = 2; len <= n; len <<= 1) {
		const int half = len / 2, stride = n / len;
		for (int i = 0; i < n; i += len) {
			float* ar = re + i;
			float* ai = im + i;
			float* br = ar + half;
			float* bi = ai + half;
			for (int j = 0, t = 0; j < half; j++, t += stride) {
				const float wr = cs[t], wi = sign * sn[t];
				const float xr = br[j] * wr - bi[j] * wi, xi = br[j] * wi + bi[j] * wr;
				br[j] = ar[j] - xr;
				bi[j] = ai[j] - xi;
				ar[j] += xr;
				ai[j] += xi;
			}
		}
	}
}

void Fft::forward(float* re, float* im) const { run(re, im, false); }

void Fft::inverse(float* re, float* im) const {
	run(re, im, true);
	const float scale = 1.f / n;
	for (int i = 0; i < n; i++) {
		re[i] *= scale;
		im[i] *= scale;
	}
}

// One transform for each stage's size, made once and shared: it is not
// changed by being used.
static const Fft& fftFor(int stage) {
	static const Fft a(2 * BLOCK[0]), b(2 * BLOCK[1]), c(2 * BLOCK[2]);
	return stage == 0 ? a : stage == 1 ? b : c;
}

// --------------------------------------------------------------------- kernel

std::shared_ptr<Kernel> makeKernel(const float* left, const float* right, int length, uint64_t key) {
	std::shared_ptr<Kernel> k = std::make_shared<Kernel>();
	k->key = key;
	if (length < 0 || !left || !right)
		length = 0;
	k->length = length;
	const float* in[2] = {left, right};
	for (int c = 0; c < 2; c++) {
		for (int i = 0; i < DIRECT; i++)
			k->direct[c][DIRECT - 1 - i] = i < length && std::isfinite(in[c][i]) ? in[c][i] : 0.f;
	}
	for (int s = 0; s < STAGES; s++) {
		const int block = BLOCK[s], from = FROM[s];
		const int to = s + 1 < STAGES ? std::min(FROM[s + 1], length) : length;
		const int parts = to > from ? (to - from + block - 1) / block : 0;
		k->parts[s] = parts;
		if (!parts)
			continue;
		const Fft& fft = fftFor(s);
		std::vector<float> re(2 * block), im(2 * block);
		for (int c = 0; c < 2; c++) {
			k->re[c][s].assign((size_t) parts * (block + 1), 0.f);
			k->im[c][s].assign((size_t) parts * (block + 1), 0.f);
			for (int p = 0; p < parts; p++) {
				std::fill(re.begin(), re.end(), 0.f);
				std::fill(im.begin(), im.end(), 0.f);
				for (int i = 0; i < block; i++) {
					const int at = from + p * block + i;
					if (at < to && std::isfinite(in[c][at]))
						re[i] = in[c][at];
				}
				fft.forward(re.data(), im.data());
				std::memcpy(&k->re[c][s][(size_t) p * (block + 1)], re.data(), sizeof(float) * (block + 1));
				std::memcpy(&k->im[c][s][(size_t) p * (block + 1)], im.data(), sizeof(float) * (block + 1));
			}
		}
	}
	return k;
}

// ------------------------------------------------------------------ convolver

void Convolver::Stage::set(int block_, int parts_, bool spread_, const float* kre_, const float* kim_) {
	block = block_;
	parts = parts_;
	spread = spread_;
	kre = kre_;
	kim = kim_;
	if (!parts)
		return;
	in.assign(block, 0.f);
	before.assign(block, 0.f);
	now.assign(block, 0.f);
	next.assign(block, 0.f);
	hre.assign((size_t) parts * (block + 1), 0.f);
	him.assign((size_t) parts * (block + 1), 0.f);
	are.assign(block + 1, 0.f);
	aim.assign(block + 1, 0.f);
	sre.assign(2 * block, 0.f);
	sim.assign(2 * block, 0.f);
}

// One part of the response against the block that went in that many blocks ago.
void Convolver::Stage::sum(int part) {
	const int slot = (head - part + parts) % parts, bins = block + 1;
	const float* xr = &hre[(size_t) slot * bins];
	const float* xi = &him[(size_t) slot * bins];
	const float* gr = kre + (size_t) part * bins;
	const float* gi = kim + (size_t) part * bins;
	float* ar = are.data();
	float* ai = aim.data();
	for (int b = 0; b < bins; b++) {
		ar[b] += xr[b] * gr[b] - xi[b] * gi[b];
		ai[b] += xr[b] * gi[b] + xi[b] * gr[b];
	}
}

// The block just in, with the one before it, transformed and kept.
void Convolver::Stage::transform() {
	std::memcpy(sre.data(), before.data(), sizeof(float) * block);
	std::memcpy(sre.data() + block, in.data(), sizeof(float) * block);
	std::fill(sim.begin(), sim.end(), 0.f);
	fft->forward(sre.data(), sim.data());
	head = (head + 1) % parts;
	std::memcpy(&hre[(size_t) head * (block + 1)], sre.data(), sizeof(float) * (block + 1));
	std::memcpy(&him[(size_t) head * (block + 1)], sim.data(), sizeof(float) * (block + 1));
	std::memcpy(before.data(), in.data(), sizeof(float) * block);
	std::fill(are.begin(), are.end(), 0.f);
	std::fill(aim.begin(), aim.end(), 0.f);
}

// The sum, turned back into sound: the second half is the block's answer.
void Convolver::Stage::answer(std::vector<float>& into) {
	std::memcpy(sre.data(), are.data(), sizeof(float) * (block + 1));
	std::memcpy(sim.data(), aim.data(), sizeof(float) * (block + 1));
	for (int b = block + 1; b < 2 * block; b++) {
		sre[b] = are[2 * block - b];
		sim[b] = -aim[2 * block - b];
	}
	fft->inverse(sre.data(), sim.data());
	std::memcpy(into.data(), sre.data() + block, sizeof(float) * block);
}

float Convolver::Stage::step(float x) {
	if (!parts)
		return 0.f;
	const float out = now[pos];
	in[pos] = x;
	if (job) {
		// The sums over the first half of the block, the turning back at its middle.
		const int half = block / 2;
		const int due = pos + 1 >= half ? parts : (int) ((long) parts * (pos + 1) / half);
		while (done < due)
			sum(done++);
		if (pos == half) {
			answer(next);
			job = false;
		}
	}
	if (++pos == block) {
		pos = 0;
		if (late)
			late--;
		if (spread) {
			now.swap(next);
			transform();
			job = true;
			done = 0;
		}
		else {
			transform();
			for (int p = 0; p < parts; p++)
				sum(p);
			answer(now);
		}
	}
	return out;
}

Convolver::Convolver(std::shared_ptr<const Kernel> kernel) : k(kernel) {
	for (int c = 0; c < 2; c++) {
		for (int s = 0; s < STAGES; s++) {
			Stage& st = side[c].stage[s];
			st.fft = &fftFor(s);
			st.set(BLOCK[s], k->parts[s], s > 0, k->parts[s] ? k->re[c][s].data() : NULL, k->parts[s] ? k->im[c][s].data() : NULL);
		}
	}
	// Once this many samples of nothing have gone in, nothing is left in it.
	rest = (long) k->length + 6L * BLOCK[STAGES - 1];
	quiet = rest + 1;
}

void Convolver::inherit(const Convolver& from) {
	for (int c = 0; c < 2; c++) {
		Side& to = side[c];
		const Side& of = from.side[c];
		std::memcpy(to.recent, of.recent, sizeof(to.recent));
		to.at = of.at;
		for (int s = 0; s < STAGES; s++) {
			Stage& st = to.stage[s];
			const Stage& sf = of.stage[s];
			if (!st.parts)
				continue;
			if (!sf.parts)
				continue; // the other never kept this far back: this stage starts from nothing, as it is
			// Nothing it plays is its own yet: an unspread stage answers at
			// the end of the block now coming in, a spread one a block later.
			st.late = st.spread ? 2 : 1;
			st.job = false;
			st.done = 0;
			st.pos = sf.pos;
			std::memcpy(st.in.data(), sf.in.data(), sizeof(float) * st.block);
			std::memcpy(st.before.data(), sf.before.data(), sizeof(float) * st.block);
			// the blocks that went in, newest first, as many as both keep
			const int bins = st.block + 1, both = std::min(st.parts, sf.parts);
			st.head = 0;
			for (int p = 0; p < both; p++) {
				const size_t mine = (size_t) ((st.parts - p) % st.parts) * bins, theirs = (size_t) ((sf.head - p + sf.parts) % sf.parts) * bins;
				std::memcpy(&st.hre[mine], &sf.hre[theirs], sizeof(float) * bins);
				std::memcpy(&st.him[mine], &sf.him[theirs], sizeof(float) * bins);
			}
		}
	}
	// as long without sound as the other has been; with nothing in the other, nothing here
	quiet = from.quiet > from.rest ? rest + 1 : from.quiet;
}

bool Convolver::live(int piece) const {
	if (piece <= 0 || piece > STAGES || quiet > rest)
		return true;
	return side[0].stage[piece - 1].late == 0;
}

void Convolver::process(float inL, float inR, float& outL, float& outR, const float* weight) {
	if (!std::isfinite(inL))
		inL = 0.f;
	if (!std::isfinite(inR))
		inR = 0.f;
	if (inL == 0.f && inR == 0.f) {
		if (quiet > rest) {
			// nothing in it: the silence it plays is the right answer, whatever was still to come
			for (int c = 0; c < 2; c++)
				for (int s = 0; s < STAGES; s++)
					side[c].stage[s].late = 0;
			outL = outR = 0.f;
			return;
		}
		quiet++;
	}
	else
		quiet = 0;
	const float in[2] = {inL, inR};
	float out[2];
	for (int c = 0; c < 2; c++) {
		Side& s = side[c];
		s.recent[s.at] = s.recent[s.at + DIRECT] = in[c];
		s.at = (s.at + 1) % DIRECT;
		// recent[at .. at + DIRECT) is now the last DIRECT samples, oldest first
		const float* x = s.recent + s.at;
		const float* h = k->direct[c];
		float y = 0.f;
		for (int i = 0; i < DIRECT; i++)
			y += x[i] * h[i];
		if (weight) {
			y *= weight[0];
			for (int st = 0; st < STAGES; st++)
				y += weight[1 + st] * s.stage[st].step(in[c]);
		}
		else {
			for (int st = 0; st < STAGES; st++)
				y += s.stage[st].step(in[c]);
		}
		out[c] = y;
	}
	outL = out[0];
	outR = out[1];
}

} // namespace stede
