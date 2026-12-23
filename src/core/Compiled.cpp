#include "Compiled.hpp"
#include <algorithm>
#include <cmath>

namespace mv {

namespace {

const int64_t MAX_INSTANCES = 1000000;

uint32_t hash32(uint32_t x) {
	x ^= x >> 16;
	x *= 0x7feb352dU;
	x ^= x >> 15;
	x *= 0x846ca68bU;
	x ^= x >> 16;
	return x;
}

float clamp01(float x) {
	return x < 0.f ? 0.f : (x > 1.f ? 1.f : x);
}

bool passOk(const Event& e, int pass, int repeats) {
	switch (e.pass) {
		case PassCond::Always: return true;
		case PassCond::First: return pass == 0;
		case PassCond::Last: return pass == repeats - 1;
		case PassCond::NotFirst: return pass > 0;
		case PassCond::EveryNth: return e.passN > 0 && (pass + 1) % e.passN == 0;
	}
	return true;
}

struct Builder {
	const Song& song;
	CompiledSong& out;
	int64_t count;

	Builder(const Song& s, CompiledSong& o) : song(s), out(o), count(0) {}

	bool room() {
		if (count >= MAX_INSTANCES) {
			out.truncated = true;
			return false;
		}
		count++;
		return true;
	}

	// Expand one event into its occurrences within [scopeStart, scopeEnd).
	void add(const Event& e, int64_t scopeStart, int64_t scopeEnd) {
		if (e.lane < 0 || e.lane >= NUM_LANES)
			return;
		CompiledLane& lane = out.lanes[e.lane];
		// Events that don't match the lane's kind are kept in the song but not played.
		// The exception is a trigger on a CV lane: a pulse to the top of the range.
		bool cvTrigger = e.type == EventType::Trigger && lane.kind == LaneKind::CV;
		if (kindOf(e.type) != lane.kind && !cvTrigger)
			return;

		int64_t scopeLen = scopeEnd - scopeStart;
		int64_t first = e.anchor == Anchor::End ? scopeLen - e.start : e.start;
		if (first < 0 || first >= scopeLen)
			return; // outside the scope (e.g. the part was shortened)

		int64_t step = 0;
		if (e.anchor == Anchor::Start && e.repeatBars > 0)
			step = (int64_t) e.repeatBars * out.barTicks;

		for (int64_t s = first; s < scopeLen; s += step) {
			int64_t len = e.length < 0 ? scopeLen - s : e.length;
			int64_t at = scopeStart + s;
			switch (e.type) {
				case EventType::Gate: {
					int64_t end = std::min(at + len, scopeEnd);
					if (end > at && room()) {
						Interval iv;
						iv.start = at;
						iv.end = end;
						lane.gates.push_back(iv);
						lane.gateStarts.push_back(at);
					}
				} break;
				case EventType::Trigger: {
					if (room())
						lane.triggers.push_back(at);
					if (cvTrigger && room()) {
						// Between pulses the lane sits at the event's `from` value.
						Inst in;
						in.start = at;
						in.length = 0;
						in.type = EventType::Set;
						in.to = std::isnan(e.from) ? lane.rest : clamp01(e.from);
						lane.cv.push_back(in);
					}
				} break;
				case EventType::Burst: {
					int n = std::max(1, e.burstCount);
					for (int i = 0; i < n; i++) {
						int64_t t = at + (int64_t) i * len / n;
						if (t < scopeEnd && room())
							lane.triggers.push_back(t);
					}
				} break;
				case EventType::Random: {
					if (!room())
						break;
					Inst in;
					in.start = at;
					in.length = len;
					in.type = EventType::Random;
					float a = std::isnan(e.from) ? 0.f : clamp01(e.from), b = clamp01(e.to);
					in.from = std::min(a, b);
					in.to = std::max(a, b);
					int every = e.randomEvery < 1 ? 1 : (e.randomEvery > MAX_RANDOM_EVERY ? MAX_RANDOM_EVERY : e.randomEvery);
					in.stepTicks = (int64_t) every * out.ticksPerPulse;
					in.smooth = e.randomSmooth;
					in.repeat = e.randomRepeat;
					in.quantise = e.quantise;
					in.laneMin = lane.min;
					in.laneMax = lane.max;
					in.seed = hash32((uint32_t) at * 2654435761U + (uint32_t) e.lane);
					lane.cv.push_back(in);
				} break;
				case EventType::Set:
				case EventType::Ramp:
				case EventType::Wave: {
					if (!room())
						break;
					Inst in;
					in.start = at;
					in.length = e.type == EventType::Set ? 0 : len;
					in.type = e.type;
					in.from = e.from;
					in.to = clamp01(e.to);
					in.curve = e.curve;
					in.sCurve = e.sCurve;
					in.shape = e.shape;
					in.cycles = e.cycles;
					in.phase = e.phase;
					in.seed = hash32((uint32_t) at * 2654435761U + (uint32_t) e.lane);
					lane.cv.push_back(in);
				} break;
			}
			if (step <= 0)
				break;
		}
	}
};

bool instBefore(const Inst& a, const Inst& b) {
	return a.start < b.start;
}
bool intervalBefore(const Interval& a, const Interval& b) {
	return a.start < b.start;
}

} // namespace

// How steep the exponential and logarithmic shapes are at curve = 1: the ramp
// covers e^STEEPNESS to one. At the menu's setting (0.5) the half-way point of
// an exponential ramp is 8% of the way up, and of a logarithmic one, 68%.
static const float STEEPNESS = 10.f;

float shapeCurve(float t, float curve, bool sCurve) {
	if (sCurve)
		return t * t * (3.f - 2.f * t);
	float k = STEEPNESS * std::fabs(curve);
	if (k < 1e-3f)
		return t;
	if (t <= 0.f)
		return 0.f;
	if (t >= 1.f)
		return 1.f;
	// A true exponential, and the logarithm that undoes it.
	float span = std::expm1(k);
	if (curve > 0.f)
		return std::expm1(k * t) / span;
	return std::log1p(t * span) / k;
}

namespace {

// The notes of each scale, in semitones above C.
const int SCALE_SEMITONES[][12] = {
	{0}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10},
	{0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}, {0, 7}, {0}};
const int SCALE_SIZE[] = {0, 12, 7, 7, 5, 5, 2, 1};

// A number from 0 to 1 for step k of a run of random values.
float randomUnit(uint32_t seed, int64_t k) {
	return (float) (hash32(seed + (uint32_t) k * 0x9e3779b9U) / 4294967295.0);
}

} // namespace

float quantiseVolts(float volts, Quantise q, float lo, float hi) {
	int which = (int) q;
	if (which <= 0 || which >= NUM_QUANTISE || !std::isfinite(volts))
		return volts;
	bool ranged = lo <= hi;
	int octave = (int) std::floor(volts);
	float best = volts, bestIn = volts;
	float bestDist = 1e9f, bestInDist = 1e9f;
	// One octave either side is enough to find the nearest note; a range
	// narrower than the scale's gaps may need looking further for one inside it.
	int reach = ranged ? 2 : 1;
	for (int o = octave - reach; o <= octave + reach; o++) {
		for (int i = 0; i < SCALE_SIZE[which]; i++) {
			float note = (float) o + (float) SCALE_SEMITONES[which][i] / 12.f;
			float d = std::fabs(note - volts);
			if (d < bestDist) {
				bestDist = d;
				best = note;
			}
			if (ranged && note >= lo - 1e-4f && note <= hi + 1e-4f && d < bestInDist) {
				bestInDist = d;
				bestIn = note;
			}
		}
	}
	return bestInDist < 1e8f ? bestIn : best;
}

float evalInst(const Inst& in, double pos, uint32_t salt) {
	if (in.type == EventType::Set)
		return in.to;
	if (in.type == EventType::Random) {
		double into = pos - (double) in.start;
		if (in.length > 0 && into > (double) in.length - 1e-6)
			into = (double) in.length - 1e-6; // past the end: hold the last value
		if (into < 0.0)
			into = 0.0;
		double steps = into / (double) (in.stepTicks > 0 ? in.stepTicks : 1);
		int64_t k = (int64_t) std::floor(steps);
		uint32_t seed = in.repeat ? in.seed : hash32(in.seed ^ (salt * 0x85ebca6bU + 0x165667b1U));
		float u = randomUnit(seed, k);
		if (in.smooth) {
			float f = (float) (steps - (double) k);
			u += (randomUnit(seed, k + 1) - u) * (f * f * (3.f - 2.f * f));
		}
		float v = in.from + (in.to - in.from) * u;
		if (in.quantise != Quantise::Off) {
			float range = in.laneMax - in.laneMin;
			if (range != 0.f) {
				float q = quantiseVolts(in.laneMin + v * range, in.quantise, in.laneMin + in.from * range, in.laneMin + in.to * range);
				v = clamp01((q - in.laneMin) / range);
			}
		}
		return v;
	}
	double t = 1.0;
	if (in.length > 0) {
		t = (pos - (double) in.start) / (double) in.length;
		t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
	}
	if (in.type == EventType::Ramp)
		return in.from + (in.to - in.from) * shapeCurve((float) t, in.curve, in.sCurve);

	// Wave. Once finished, hold the value reached just before the end so that
	// a saw ends high and a square ends low rather than wrapping.
	double x = (double) in.cycles * t + (double) in.phase;
	if (t >= 1.0)
		x -= 1e-6;
	double cycle = std::floor(x);
	double f = x - cycle;
	double w = 0.0;
	switch (in.shape) {
		case WaveShape::Sine: w = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * f); break;
		case WaveShape::Triangle: w = f < 0.5 ? 2.0 * f : 2.0 - 2.0 * f; break;
		case WaveShape::Saw: w = f; break;
		case WaveShape::Square: w = f < 0.5 ? 1.0 : 0.0; break;
		case WaveShape::Random:
			w = hash32(in.seed + (uint32_t) (int64_t) cycle) / 4294967295.0;
			break;
	}
	return in.from + (in.to - in.from) * (float) w;
}

float CompiledSong::cvAt(int lane, double pos, int* hint, uint32_t salt) const {
	const CompiledLane& l = lanes[lane];
	const std::vector<Inst>& cv = l.cv;
	int n = (int) cv.size();
	if (n == 0)
		return l.rest;

	int i = -2;
	if (hint && *hint >= 0 && *hint < n) {
		int h = *hint;
		if ((double) cv[h].start <= pos && (h + 1 == n || (double) cv[h + 1].start > pos))
			i = h;
	}
	if (i == -2) {
		// Last instance with start <= pos.
		int lo = 0, hi = n;
		while (lo < hi) {
			int mid = (lo + hi) / 2;
			if ((double) cv[mid].start <= pos)
				lo = mid + 1;
			else
				hi = mid;
		}
		i = lo - 1;
	}
	if (hint)
		*hint = i;
	if (i < 0)
		return l.rest;
	return evalInst(cv[i], pos, salt);
}

bool CompiledSong::gateAt(int lane, double pos) const {
	const std::vector<Interval>& g = lanes[lane].gates;
	int lo = 0, hi = (int) g.size();
	while (lo < hi) {
		int mid = (lo + hi) / 2;
		if ((double) g[mid].start <= pos)
			lo = mid + 1;
		else
			hi = mid;
	}
	int i = lo - 1;
	return i >= 0 && pos < (double) g[i].end;
}

int CompiledSong::spanAt(double pos) const {
	int n = (int) spans.size();
	if (n == 0)
		return -1;
	int lo = 0, hi = n;
	while (lo < hi) {
		int mid = (lo + hi) / 2;
		if ((double) spans[mid].start <= pos)
			lo = mid + 1;
		else
			hi = mid;
	}
	return lo - 1 < 0 ? 0 : lo - 1;
}

BarAt CompiledSong::barAt(double pos) const {
	BarAt b;
	b.end = barTicks;
	int si = spanAt(pos);
	if (si < 0 || barTicks <= 0)
		return b;
	const Span& sp = spans[si];
	if (sp.partTicks <= 0)
		return b;
	int64_t pass = (int64_t) std::floor((pos - (double) sp.start) / (double) sp.partTicks);
	pass = pass < 0 ? 0 : (pass >= sp.repeats ? sp.repeats - 1 : pass);
	int64_t passStart = sp.start + pass * sp.partTicks;
	int64_t local = (int64_t) std::floor((pos - (double) passStart) / (double) barTicks);
	local = local < 0 ? 0 : (local >= sp.barsPerPass ? sp.barsPerPass - 1 : local);
	b.index = sp.firstBar + pass * sp.barsPerPass + local;
	b.start = passStart + local * barTicks;
	b.end = std::min(b.start + barTicks, passStart + sp.partTicks);
	return b;
}

std::shared_ptr<const CompiledSong> compile(const Song& song) {
	std::shared_ptr<CompiledSong> out = std::make_shared<CompiledSong>();
	out->barTicks = song.barTicks();
	int ppqn = song.ppqn;
	if (ppqn < 1 || TICKS_PER_QUARTER % ppqn != 0)
		ppqn = 4;
	out->ticksPerPulse = TICKS_PER_QUARTER / ppqn;
	out->endMode = song.endMode;

	for (int i = 0; i < NUM_LANES; i++) {
		const Lane& l = song.lanes[i];
		CompiledLane& c = out->lanes[i];
		c.kind = l.kind;
		c.min = l.min;
		c.max = l.max;
		c.rest = clamp01(l.rest);
		c.slew = l.slew;
		c.gateLevel = l.gateLevel;
		c.invert = l.invert;
		c.mute = l.mute;
	}

	// Lay the sections out end to end.
	int64_t cursor = 0;
	for (size_t s = 0; s < song.sections.size() && s < (size_t) MAX_SECTIONS; s++) {
		const Section& sec = song.sections[s];
		if (sec.part < 0 || sec.part >= (int) song.parts.size())
			continue;
		Span sp;
		sp.start = cursor;
		sp.part = sec.part;
		sp.repeats = std::max(1, sec.repeats);
		sp.partTicks = song.partTicks(song.parts[sec.part]);
		sp.barsPerPass = out->barTicks > 0 ? (sp.partTicks + out->barTicks - 1) / out->barTicks : 1;
		sp.firstBar = out->barCount;
		out->barCount += sp.barsPerPass * sp.repeats;
		out->spans.push_back(sp);
		cursor = sp.end();
	}
	out->total = cursor;

	// Song-scoped events go in first so that, when a part event starts on the
	// same tick, the part event is later in the list and wins.
	Builder b(song, *out);
	for (size_t i = 0; i < song.songEvents.size(); i++)
		b.add(song.songEvents[i], 0, out->total);
	for (size_t s = 0; s < out->spans.size(); s++) {
		const Span& sp = out->spans[s];
		const Part& part = song.parts[sp.part];
		for (int pass = 0; pass < sp.repeats; pass++) {
			int64_t passStart = sp.start + sp.partTicks * pass;
			for (size_t i = 0; i < part.events.size(); i++) {
				if (passOk(part.events[i], pass, sp.repeats))
					b.add(part.events[i], passStart, passStart + sp.partTicks);
			}
		}
	}

	for (int i = 0; i < NUM_LANES; i++) {
		CompiledLane& l = out->lanes[i];

		std::stable_sort(l.cv.begin(), l.cv.end(), instBefore);
		// Resolve "previous" and missing values, in order, so each one can
		// depend on the already-resolved instances before it.
		for (size_t k = 0; k < l.cv.size(); k++) {
			Inst& in = l.cv[k];
			if (in.type == EventType::Wave) {
				in.from = std::isnan(in.from) ? 0.f : clamp01(in.from);
				continue;
			}
			if (in.type != EventType::Ramp)
				continue;
			if (!std::isnan(in.from)) {
				in.from = clamp01(in.from);
				continue;
			}
			// The value the lane holds as this ramp begins: the latest
			// instance that started strictly earlier, continued to here.
			int j = (int) k - 1;
			while (j >= 0 && l.cv[j].start >= in.start)
				j--;
			in.from = j >= 0 ? evalInst(l.cv[j], (double) in.start) : l.rest;
		}

		// Merge overlapping or touching gates into single intervals.
		std::sort(l.gates.begin(), l.gates.end(), intervalBefore);
		std::vector<Interval> merged;
		for (size_t k = 0; k < l.gates.size(); k++) {
			if (!merged.empty() && l.gates[k].start <= merged.back().end)
				merged.back().end = std::max(merged.back().end, l.gates[k].end);
			else
				merged.push_back(l.gates[k]);
		}
		l.gates.swap(merged);

		std::sort(l.gateStarts.begin(), l.gateStarts.end());
		std::sort(l.triggers.begin(), l.triggers.end());
		l.triggers.erase(std::unique(l.triggers.begin(), l.triggers.end()), l.triggers.end());
	}

	return out;
}

} // namespace mv
