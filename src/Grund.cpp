// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Grund: a bass voice in two layers that knows where the kick is. A clean sub
// under a top whose lows are cut by the note; a KICK input that ducks the
// voice, puts its wave at the same place every time, and can make it fall to
// its note. The voice itself is in grund/Voice.
#include "plugin.hpp"
#include "grund/Voice.hpp"
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

const char* const NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

// The name of the note nearest a pitch given in volts, 0 V at C4.
std::string noteName(float volts) {
	const int semis = (int) std::floor(volts * 12.f + 0.5f) + 48; // from C0
	const int octave = (int) std::floor((float) semis / 12.f);
	return std::string(NOTE_NAMES[((semis % 12) + 12) % 12]) + std::to_string(octave);
}

std::string timeText(float seconds) {
	return seconds < 1.f ? string::f("%.0f ms", seconds * 1000.f) : string::f("%.2f s", seconds);
}

// What the screen shows, copied from the module so that the screen never reads it while it moves.
struct Shown {
	grund::Controls k;
	float note = -2.f;   // volts, glide and FALL left out
	float room = 1.f;
	float flash = 0.f;
	bool sounding = false;
};

} // namespace

struct Grund : Module {
	enum ParamId {
		OCTAVE_PARAM, TUNE_PARAM, FINE_PARAM, GLIDE_PARAM,
		SUB_PARAM, IMPLY_PARAM, FLOOR_PARAM, EVEN_PARAM,
		WAVE_PARAM, REESE_PARAM, SPLIT_PARAM, TOP_PARAM,
		DRIVE_PARAM, KIND_PARAM, CUTOFF_PARAM, RES_PARAM,
		ENV_PARAM, FATT_PARAM, FDEC_PARAM,
		DUCK_PARAM, RETURN_PARAM, PHASE_PARAM,
		FALL_PARAM, TIME_PARAM, LOCK_PARAM,
		A_PARAM, D_PARAM, S_PARAM, R_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT_INPUT, GATE_INPUT, SLIDE_INPUT, ACCENT_INPUT, KICK_INPUT,
		IMPLY_INPUT, DRIVE_INPUT, REESE_INPUT, CUTOFF_INPUT, DUCK_INPUT, PHASE_INPUT,
		INPUTS_LEN
	};
	enum OutputId { L_OUTPUT, R_OUTPUT, SUB_OUTPUT, ROOM_OUTPUT, ENV_OUTPUT, OUTPUTS_LEN };
	enum LightId { KICK_LIGHT, LIGHTS_LEN };

	// A time that grows by equal steps of ratio across the knob.
	struct TimeQuantity : ParamQuantity {
		float least = 0.001f, ratio = 1000.f;
		float seconds() { return least * std::pow(ratio, getValue()); }
		std::string getDisplayValueString() override { return timeText(seconds()); }
	};
	struct GlideQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float s = 0.5f * getValue() * getValue();
			return s < 0.0005f ? std::string("none") : timeText(s);
		}
	};
	struct TuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const int v = (int) std::floor(getValue() + 0.5f);
			return v == 0 ? std::string("as it is") : string::f("%+d semitone%s", v, std::abs(v) == 1 ? "" : "s");
		}
	};
	struct FloorQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.0f Hz", 20.f * std::pow(4.f, getValue())); }
	};
	struct ImplyQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v <= 0.f)
				return "the note itself";
			if (v >= 1.f)
				return "its second and third harmonics alone";
			return string::f("%.0f%% moved into its harmonics", v * 100.f);
		}
	};
	struct EvenQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			return v <= 0.f ? std::string("every note the same") : string::f("%.1f dB from 30 Hz to 160 Hz", v * 9.f);
		}
	};
	struct WaveQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			return v <= 0.f ? std::string("saw") : (v >= 1.f ? std::string("square") : string::f("%.0f%% of the way to a square", v * 100.f));
		}
	};
	struct CutoffQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Grund* m = static_cast<Grund*>(module);
			const float hz = 8.f * grund::C4 * std::exp2((m ? m->note : -2.f) + getValue() - 3.f);
			return string::f("%.0f Hz for this note", clamp(hz, 20.f, 20000.f));
		}
	};
	struct PhaseQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.0f degrees", getValue() * 360.f); }
	};
	struct FallQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			return v <= 0.f ? std::string("none") : string::f("%.1f octaves", v);
		}
	};

	grund::Voice voice;
	grund::Controls controls;
	grund::Output out;
	Shown shown;
	float rate = 0.f;
	int controlDivider = 0, lightDivider = 0;
	bool gate = false, slide = false;
	float note = -2.f, kickFlash = 0.f;
	bool duckSubOnly = false, startAtNote = true;

	TimeQuantity* timeParam(int id, float least, float ratio, float normal, const std::string& name) {
		TimeQuantity* q = configParam<TimeQuantity>(id, 0.f, 1.f, std::log(normal / least) / std::log(ratio), name);
		q->least = least;
		q->ratio = ratio;
		return q;
	}
	float timeOf(int id) { return static_cast<TimeQuantity*>(paramQuantities[id])->seconds(); }

	Grund() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(OCTAVE_PARAM, 0.f, 2.f, 1.f, "Octave", {"0 V is C1", "0 V is C2", "0 V is C3"});
		configParam<TuneQuantity>(TUNE_PARAM, -12.f, 12.f, 0.f, "Tune");
		paramQuantities[TUNE_PARAM]->snapEnabled = true;
		configParam(FINE_PARAM, -1.f, 1.f, 0.f, "Fine", " cents", 0.f, 100.f);
		configParam<GlideQuantity>(GLIDE_PARAM, 0.f, 1.f, std::sqrt(0.06f / 0.5f), "Glide: how long a slide takes");

		configParam(SUB_PARAM, 0.f, 1.f, 1.f, "Sub: its level", "%", 0.f, 100.f);
		configParam<ImplyQuantity>(IMPLY_PARAM, 0.f, 1.f, 0.f, "Imply: the sub, for small speakers");
		configParam<FloorQuantity>(FLOOR_PARAM, 0.f, 1.f, std::log(30.f / 20.f) / std::log(4.f), "Floor: the lowest the sub will go");
		configParam<EvenQuantity>(EVEN_PARAM, 0.f, 1.f, 0.f, "Even: low notes leaned up and high ones down");

		configParam<WaveQuantity>(WAVE_PARAM, 0.f, 1.f, 0.f, "Wave of the top");
		configParam(REESE_PARAM, 0.f, 50.f, 12.f, "Reese: how sharp the second saw is", " cents");
		configParam(SPLIT_PARAM, 1.5f, 4.f, 2.f, "Split: where the top begins", " times the note");
		configParam(TOP_PARAM, 0.f, 1.f, 0.5f, "Top: its level", "%", 0.f, 100.f);
		configParam(DRIVE_PARAM, 0.f, 1.f, 0.33f, "Drive", "%", 0.f, 100.f);
		configSwitch(KIND_PARAM, 0.f, 2.f, 0.f, "Kind of drive", {"Warm", "Hard", "Fold"});
		configParam<CutoffQuantity>(CUTOFF_PARAM, 0.f, 9.f, 3.f, "Cutoff of the top's filter, which follows the note");
		configParam(RES_PARAM, 0.f, 1.f, 0.15f, "Resonance", "%", 0.f, 100.f);
		configParam(ENV_PARAM, 0.f, 1.f, 0.5f, "Env: how far its envelope opens the filter", " octaves", 0.f, 6.f);
		timeParam(FATT_PARAM, 0.001f, 500.f, 0.001f, "Filter envelope: attack");
		timeParam(FDEC_PARAM, 0.005f, 1000.f, 0.25f, "Filter envelope: decay, to nothing");

		configParam(DUCK_PARAM, 0.f, 1.f, 0.75f, "Duck: how far the voice drops at a kick", "%", 0.f, 100.f);
		timeParam(RETURN_PARAM, 0.02f, 50.f, 0.15f, "Return: how long it takes to come back");
		configParam<PhaseQuantity>(PHASE_PARAM, 0.f, 1.f, 0.f, "Phase: where in its wave the sub is put at a kick");
		configParam<FallQuantity>(FALL_PARAM, 0.f, 4.f, 0.f, "Fall: how far above the note the pitch starts at a kick");
		timeParam(TIME_PARAM, 0.01f, 30.f, 0.06f, "Time: how long the fall takes");
		configSwitch(LOCK_PARAM, 0.f, 1.f, 1.f, "Lock: a kick puts the wave at PHASE", {"Off", "On"});

		timeParam(A_PARAM, 0.001f, 2000.f, 0.002f, "Attack");
		timeParam(D_PARAM, 0.005f, 1000.f, 0.3f, "Decay");
		configParam(S_PARAM, 0.f, 1.f, 0.75f, "Sustain", "%", 0.f, 100.f);
		timeParam(R_PARAM, 0.005f, 1000.f, 0.15f, "Release");

		configInput(VOCT_INPUT, "V/oct");
		configInput(GATE_INPUT, "Gate: a note for as long as it is high");
		configInput(SLIDE_INPUT, "Slide: a gate, and the next note slides to its pitch");
		configInput(ACCENT_INPUT, "Accent: 0 to 10 V, how hard the note is played, read as it starts");
		configInput(KICK_INPUT, "Kick: a trigger, or the kick's own sound");
		configInput(IMPLY_INPUT, "Imply CV: 10 V is the whole knob");
		configInput(DRIVE_INPUT, "Drive CV: 10 V is the whole knob");
		configInput(REESE_INPUT, "Reese CV: 10 V is the whole knob");
		configInput(CUTOFF_INPUT, "Cutoff CV: 1 V/oct");
		configInput(DUCK_INPUT, "Duck CV: 10 V is the whole knob");
		configInput(PHASE_INPUT, "Phase CV: 10 V is once round the wave");
		configOutput(L_OUTPUT, "Left, or the whole voice in mono");
		configOutput(R_OUTPUT, "Right");
		configOutput(SUB_OUTPUT, "Sub alone: a cable here takes it out of L and R");
		configOutput(ROOM_OUTPUT, "Room: 10 V while the low end is free, falling at each kick");
		configOutput(ENV_OUTPUT, "Envelope: the loudness envelope, 0 to 10 V");
	}

	void onReset() override {
		voice.reset();
		controlDivider = 0;
		gate = slide = false;
		duckSubOnly = false;
		startAtNote = true;
		out = grund::Output();
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		voice.setRate(rate);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "duckSubOnly", json_boolean(duckSubOnly));
		json_object_set_new(rootJ, "startAtNote", json_boolean(startAtNote));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		json_t* j = json_object_get(rootJ, "duckSubOnly");
		if (j)
			duckSubOnly = json_boolean_value(j);
		j = json_object_get(rootJ, "startAtNote");
		if (j)
			startAtNote = json_boolean_value(j);
	}

	void readControls() {
		grund::Controls& c = controls;
		const float glide = params[GLIDE_PARAM].getValue();
		c.glide = 0.5f * glide * glide;
		c.sub = params[SUB_PARAM].getValue();
		c.imply = clamp(params[IMPLY_PARAM].getValue() + inputs[IMPLY_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		c.floorHz = 20.f * std::pow(4.f, params[FLOOR_PARAM].getValue());
		c.even = params[EVEN_PARAM].getValue();
		c.wave = params[WAVE_PARAM].getValue();
		c.reese = clamp(params[REESE_PARAM].getValue() + inputs[REESE_INPUT].getVoltage() * 5.f, 0.f, 50.f);
		c.split = params[SPLIT_PARAM].getValue();
		c.top = params[TOP_PARAM].getValue();
		c.drive = clamp(params[DRIVE_PARAM].getValue() + inputs[DRIVE_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		c.kind = clamp((int) std::floor(params[KIND_PARAM].getValue() + 0.5f), 0, 2);
		c.cutoff = clamp(params[CUTOFF_PARAM].getValue() + inputs[CUTOFF_INPUT].getVoltage(), -3.f, 12.f);
		c.res = params[RES_PARAM].getValue();
		c.env = params[ENV_PARAM].getValue();
		c.fAtt = timeOf(FATT_PARAM);
		c.fDec = timeOf(FDEC_PARAM);
		c.duck = clamp(params[DUCK_PARAM].getValue() + inputs[DUCK_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		c.ret = timeOf(RETURN_PARAM);
		float phase = params[PHASE_PARAM].getValue() + clamp(inputs[PHASE_INPUT].getVoltage(), -10.f, 10.f) * 0.1f;
		c.phase = phase - std::floor(phase);
		c.lock = params[LOCK_PARAM].getValue() > 0.5f;
		c.fall = params[FALL_PARAM].getValue();
		c.fallTime = timeOf(TIME_PARAM);
		c.a = timeOf(A_PARAM);
		c.d = timeOf(D_PARAM);
		c.s = params[S_PARAM].getValue();
		c.r = timeOf(R_PARAM);
		c.duckSubOnly = duckSubOnly;
		c.startAtNote = startAtNote;
	}

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			voice.setRate(rate);
		}
		if (--controlDivider <= 0) {
			controlDivider = 8;
			readControls();
		}

		const int octave = clamp((int) std::floor(params[OCTAVE_PARAM].getValue() + 0.5f), 0, 2);
		note = (float) (octave - 3) + (std::floor(params[TUNE_PARAM].getValue() + 0.5f) + params[FINE_PARAM].getValue()) / 12.f
			+ clamp(inputs[VOCT_INPUT].getVoltage(), -10.f, 10.f);
		gate = inputs[GATE_INPUT].isConnected() && high(gate, inputs[GATE_INPUT].getVoltage());
		slide = inputs[SLIDE_INPUT].isConnected() && high(slide, inputs[SLIDE_INPUT].getVoltage());
		controls.pitch = note;
		controls.gate = gate;
		controls.slide = slide;
		controls.accent = inputs[ACCENT_INPUT].isConnected() ? clamp(inputs[ACCENT_INPUT].getVoltage() * 0.1f, 0.f, 1.f) : 1.f;
		controls.kickPatched = inputs[KICK_INPUT].isConnected();
		controls.kick = inputs[KICK_INPUT].getVoltage();

		voice.process(controls, out);
		if (out.kicked)
			kickFlash = 1.f;

		const float sub = outputs[SUB_OUTPUT].isConnected() ? 0.f : out.sub;
		if (outputs[R_OUTPUT].isConnected()) {
			outputs[L_OUTPUT].setVoltage(grund::Voice::rail(sub + out.topL));
			outputs[R_OUTPUT].setVoltage(grund::Voice::rail(sub + out.topR));
		}
		else
			outputs[L_OUTPUT].setVoltage(grund::Voice::rail(sub + 0.5f * (out.topL + out.topR)));
		outputs[SUB_OUTPUT].setVoltage(out.sub);
		outputs[ROOM_OUTPUT].setVoltage(10.f * out.room);
		outputs[ENV_OUTPUT].setVoltage(10.f * out.env);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[KICK_LIGHT].setBrightness(kickFlash);
			kickFlash = std::max(0.f, kickFlash - 64.f * args.sampleTime / 0.1f);
			shown.k = controls;
			shown.note = note;
			shown.room = out.room;
			shown.flash = kickFlash;
			shown.sounding = out.env > 0.f;
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TGrundBoneLight : TBase {
	TGrundBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};

// Where things sit, in pixels (the panel is 510 by 380, 34 HP). The screen
// under the title. Eleven columns and five rows under it. From the left: the
// note (two columns), the sub (two), the top (four), the kick (three); two
// rows of knobs for each, then a row of the envelopes' knobs, then a row of
// jacks, each CV under its own knob's column, then the bottom row.
inline float cx(int i) { return 35.f + 44.f * (float) i; }
const float R1 = 146.f, R2 = 192.f, R3 = 238.f, R4 = 286.f, R5 = 340.f;
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 482.f, SCREEN_H = 74.f;
const float X_LOGO = 189.f;

struct GrundScreen : TransparentWidget {
	Grund* module = NULL;

	// With no module, the module as it comes with a kick patched in.
	static const Shown& sample() {
		static Shown s;
		static bool made = false;
		if (!made) {
			made = true;
			s.k.kickPatched = true;
			s.sounding = true;
		}
		return s;
	}

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor dim = nvgRGB(0x4a, 0x47, 0x40);
		const NVGcolor rule = nvgRGB(0x3a, 0x38, 0x32);
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		const Shown s = module ? module->shown : sample();
		const grund::Controls& k = s.k;
		const float hz = clamp(grund::C4 * std::exp2(s.note), 5.f, 4000.f);
		const bool kick = k.kickPatched;

		// On the left, the kick's moment: a third of a second of the sub from the kick on, at the
		// note being played. Where PHASE starts it, the duck biting and letting go, the fall.
		{
			const float x0 = 8.f, xk = 20.f, x1 = 236.f, mid = 30.f, tall = 21.f;
			const float span = 1.f / 3.f;
			nvgBeginPath(vg);
			nvgRect(vg, x0, mid - 0.25f, x1 - x0, 0.5f);
			nvgFillColor(vg, rule);
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgRect(vg, xk - 0.4f, mid - tall - 3.f, 0.8f, 2.f * tall + 6.f);
			nvgFillColor(vg, !kick ? dim : (s.flash > 0.05f ? blood : ash));
			nvgFill(vg);
			double phase = kick && k.lock ? (double) k.phase : 0.;
			const int steps = (int) ((x1 - xk) * 3.f);
			const float dt = span / (float) steps;
			nvgBeginPath(vg);
			for (int i = 0; i <= steps; i++) {
				const float t = (float) i * dt;
				float now = hz, gain = 1.f;
				if (kick) {
					const float u = t / std::max(0.001f, k.fallTime);
					if (u < 1.f)
						now = hz * std::exp2(k.fall * (1.f - u) * (1.f - u));
					float bite;
					if (t < 0.002f)
						bite = 0.5f - 0.5f * std::cos(M_PI * t / 0.002f);
					else {
						const float v = clamp((t - 0.002f) / std::max(0.001f, k.ret), 0.f, 1.f);
						bite = 1.f - v * v * (3.f - 2.f * v);
					}
					gain = 1.f - k.duck * bite;
				}
				const float v = grund::subShape(phase, now, k.floorHz, k.imply, 0.f) * gain;
				const float x = xk + (x1 - xk) * (float) i / (float) steps, y = mid - tall * clamp(v, -1.f, 1.f);
				if (i == 0)
					nvgMoveTo(vg, x, y);
				else
					nvgLineTo(vg, x, y);
				phase += (double) (now * dt);
			}
			nvgStrokeColor(vg, kick ? bone : ash);
			nvgStrokeWidth(vg, 0.9f);
			nvgStroke(vg);
		}

		// On the right, the split: the note's harmonics up to the sixteenth, the sub's in bone and
		// the top's in ash, with a line where SPLIT cuts and the filter's shape over them.
		const float bx = 254.f, pitch = 13.6f, top = 6.f, base = 56.f;
		{
			auto height = [&](float volts) { return (base - top) * clamp((20.f * std::log10(std::max(volts, 1e-6f) / 5.f) + 54.f) / 54.f, 0.f, 1.f); };
			float subs[17] = {};
			for (int n = 1; n <= 16; n++) {
				double re = 0., im = 0.;
				for (int i = 0; i < 64; i++) {
					const double p = (double) i / 64.;
					const double v = grund::subShape(p, hz, k.floorHz, k.imply, k.even);
					re += v * std::cos(2. * M_PI * n * p);
					im += v * std::sin(2. * M_PI * n * p);
				}
				subs[n] = (float) (std::sqrt(re * re + im * im) / 32.) * grund::SUB_VOLTS * k.sub;
			}
			const float cut = 8.f * hz * std::exp2(k.cutoff - 3.f);
			for (int n = 1; n <= 16; n++) {
				const float x = bx + pitch * ((float) n - 0.5f);
				const float hs = height(subs[n]);
				if (hs > 0.f) {
					nvgBeginPath(vg);
					nvgRect(vg, x - 4.f, base - hs, 4.f, hs);
					nvgFillColor(vg, bone);
					nvgFill(vg);
				}
				const float saw = (2.f / (float) M_PI) / (float) n * (n % 2 ? 1.f + k.wave : 1.f - k.wave);
				const float cutBy = 1.f / (1.f + std::pow(k.split / (float) n, 16.f));
				const float filter = 1.f / std::sqrt(1.f + std::pow((float) n * hz / std::max(cut, 20.f), 8.f));
				const float ht = height(saw * cutBy * filter * grund::TOP_VOLTS * k.top);
				if (ht > 0.f) {
					nvgBeginPath(vg);
					nvgRect(vg, x + 0.5f, base - ht, 4.f, ht);
					nvgFillColor(vg, ash);
					nvgFill(vg);
				}
			}
			nvgBeginPath(vg);
			nvgRect(vg, bx, base, pitch * 16.f, 0.5f);
			nvgFillColor(vg, rule);
			nvgFill(vg);
			const float xs = bx + pitch * (k.split - 0.5f);
			nvgBeginPath(vg);
			for (float y = top - 2.f; y < base; y += 4.f)
				nvgRect(vg, xs - 0.3f, y, 0.6f, 2.f);
			nvgFillColor(vg, blood);
			nvgFill(vg);
		}

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 4.8f);
			nvgTextLetterSpacing(vg, 0.6f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			float at = hz;
			grund::subShape(0., hz, k.floorHz, k.imply, 0.f, &at);
			std::string line = string::f("%s  %.1f HZ", noteName(s.note).c_str(), hz);
			if (std::fabs(at - hz) > 0.01f)
				line += string::f("   SUB AT %.1f HZ", at);
			nvgFillColor(vg, s.sounding ? bone : ash);
			nvgText(vg, 8.f, 68.f, line.c_str(), NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			const bool ducked = kick && s.room < 0.98f;
			nvgFillColor(vg, ducked ? blood : (kick ? ash : dim));
			nvgText(vg, 236.f, 68.f, !kick ? "NO KICK" : (ducked ? "DUCKED" : "FREE"), NULL);
			nvgFillColor(vg, ash);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgText(vg, bx, 68.f, "SUB", NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgText(vg, bx + pitch * 16.f, 68.f, string::f("TOP FROM %.1f TIMES THE NOTE", k.split).c_str(), NULL);
		}

		nvgResetScissor(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgStrokeColor(vg, rule);
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		nvgRestore(vg);
	}
};

struct GrundLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (!font || font->handle < 0)
			return;
		nvgSave(vg);
		nvgFontFaceId(vg, font->handle);
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor ink = nvgRGB(0x0b, 0x0b, 0x0b);

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 46.f, h = w * ih / iw;
				const float x = X_LOGO - w / 2.f, y = R5 - 4.f - h / 2.f;
				nvgBeginPath(vg);
				nvgRect(vg, x, y, w, h);
				nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, logo->handle, 0.92f));
				nvgFill(vg);
			}
		}

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 13.f);
		nvgTextLetterSpacing(vg, 6.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		const float end = nvgText(vg, 16.f, 21.f, "GRUND", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "KICK-LOCKED BASS", NULL);

		// rules between the note, the sub, the top and the kick
		nvgBeginPath(vg);
		static const float between[3] = {1.5f, 3.5f, 7.5f};
		for (float b : between)
			nvgRect(vg, 35.f + 44.f * b - 0.3f, 122.f, 0.6f, 178.f);
		nvgFillColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgFill(vg);

		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		struct Label { int col; float y; const char* text; };
		static const Label knobs[] = {
			{0, R1, "TUNE"}, {1, R1, "FINE"}, {0, R2, "GLIDE"}, {1, R2, "OCTAVE"},
			{2, R1, "SUB"}, {3, R1, "IMPLY"}, {2, R2, "FLOOR"}, {3, R2, "EVEN"},
			{4, R1, "WAVE"}, {5, R1, "REESE"}, {6, R1, "SPLIT"}, {7, R1, "TOP"},
			{4, R2, "DRIVE"}, {5, R2, "KIND"}, {6, R2, "CUTOFF"}, {7, R2, "RES"},
			{8, R1, "DUCK"}, {9, R1, "RETURN"}, {10, R1, "PHASE"},
			{8, R2, "FALL"}, {9, R2, "TIME"}, {10, R2, "LOCK"},
			{0, R3, "A"}, {1, R3, "D"}, {2, R3, "S"}, {3, R3, "R"},
			{4, R3, "ENV"}, {5, R3, "F.ATT"}, {6, R3, "F.DEC"},
		};
		nvgFillColor(vg, bone);
		for (const Label& l : knobs)
			nvgText(vg, cx(l.col) + 0.75f, l.y - 18.f, l.text, NULL);
		static const Label jacks[] = {{0, R4, "V/OCT"}, {1, R4, "GATE"}, {9, R4, "KICK"}, {0, R5, "SLIDE"}, {1, R5, "ACCENT"}};
		for (const Label& l : jacks)
			nvgText(vg, cx(l.col) + 0.75f, l.y - 17.f, l.text, NULL);
		// the CV jacks, each under the column of the knob it moves
		nvgFillColor(vg, ash);
		static const Label cvs[] = {{3, R4, "IMPLY"}, {4, R4, "DRIVE"}, {5, R4, "REESE"}, {6, R4, "CUTOFF"}, {8, R4, "DUCK"}, {10, R4, "PHASE"}};
		for (const Label& l : cvs)
			nvgText(vg, cx(l.col) + 0.75f, l.y - 17.f, l.text, NULL);

		// what the switches' places are
		nvgFontSize(vg, 4.8f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		static const char* const octaves[3] = {"C3", "C2", "C1"};
		static const char* const kinds[3] = {"FOLD", "HARD", "WARM"};
		for (int i = 0; i < 3; i++) {
			nvgText(vg, cx(1) + 10.f, R2 - 9.f + 9.f * (float) i, octaves[i], NULL);
			nvgText(vg, cx(5) + 10.f, R2 - 9.f + 9.f * (float) i, kinds[i], NULL);
		}
		nvgText(vg, cx(10) + 10.f, R2 - 5.f, "ON", NULL);
		nvgText(vg, cx(10) + 10.f, R2 + 5.f, "OFF", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const outs[5] = {"L", "R", "SUB", "ROOM", "ENV"};
		for (int i = 0; i < 5; i++)
			nvgText(vg, cx(6 + i) + 0.6f, R5 - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct GrundWidget : ModuleWidget {
	GrundWidget(Grund* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Grund.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		GrundLabels* labels = new GrundLabels;
		labels->box.size = box.size;
		addChild(labels);

		GrundScreen* screen = new GrundScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		struct Knob { int col; float y; int id; };
		static const Knob knobs[] = {
			{0, R1, Grund::TUNE_PARAM}, {1, R1, Grund::FINE_PARAM}, {0, R2, Grund::GLIDE_PARAM},
			{2, R1, Grund::SUB_PARAM}, {3, R1, Grund::IMPLY_PARAM}, {2, R2, Grund::FLOOR_PARAM}, {3, R2, Grund::EVEN_PARAM},
			{4, R1, Grund::WAVE_PARAM}, {5, R1, Grund::REESE_PARAM}, {6, R1, Grund::SPLIT_PARAM}, {7, R1, Grund::TOP_PARAM},
			{4, R2, Grund::DRIVE_PARAM}, {6, R2, Grund::CUTOFF_PARAM}, {7, R2, Grund::RES_PARAM},
			{8, R1, Grund::DUCK_PARAM}, {9, R1, Grund::RETURN_PARAM}, {10, R1, Grund::PHASE_PARAM},
			{8, R2, Grund::FALL_PARAM}, {9, R2, Grund::TIME_PARAM},
			{0, R3, Grund::A_PARAM}, {1, R3, Grund::D_PARAM}, {2, R3, Grund::S_PARAM}, {3, R3, Grund::R_PARAM},
			{4, R3, Grund::ENV_PARAM}, {5, R3, Grund::FATT_PARAM}, {6, R3, Grund::FDEC_PARAM},
		};
		for (const Knob& k : knobs)
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(cx(k.col), k.y), module, k.id));
		addParam(createParamCentered<CKSSThree>(Vec(cx(1) - 2.f, R2), module, Grund::OCTAVE_PARAM));
		addParam(createParamCentered<CKSSThree>(Vec(cx(5) - 2.f, R2), module, Grund::KIND_PARAM));
		addParam(createParamCentered<CKSS>(Vec(cx(10) - 2.f, R2), module, Grund::LOCK_PARAM));

		struct Jack { int col; float y; int id; };
		static const Jack ins[] = {
			{0, R4, Grund::VOCT_INPUT}, {1, R4, Grund::GATE_INPUT}, {0, R5, Grund::SLIDE_INPUT}, {1, R5, Grund::ACCENT_INPUT},
			{3, R4, Grund::IMPLY_INPUT}, {4, R4, Grund::DRIVE_INPUT}, {5, R4, Grund::REESE_INPUT}, {6, R4, Grund::CUTOFF_INPUT},
			{8, R4, Grund::DUCK_INPUT}, {9, R4, Grund::KICK_INPUT}, {10, R4, Grund::PHASE_INPUT},
		};
		for (const Jack& j : ins)
			addInput(createInputCentered<PJ301MPort>(Vec(cx(j.col), j.y), module, j.id));
		addChild(createLightCentered<SmallSimpleLight<TGrundBoneLight<>>>(Vec(cx(9) + 22.f, R4), module, Grund::KICK_LIGHT));
		for (int i = 0; i < 5; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(cx(6 + i), R5), module, Grund::L_OUTPUT + i));
	}

	void appendContextMenu(Menu* menu) override {
		Grund* m = dynamic_cast<Grund*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createCheckMenuItem("Duck the sub only", "",
			[=]() { return m->duckSubOnly; },
			[=]() { m->duckSubOnly = !m->duckSubOnly; }));
		menu->addChild(createCheckMenuItem("Start the wave at each note", "",
			[=]() { return m->startAtNote; },
			[=]() { m->startAtNote = !m->startAtNote; }));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Grund* m = dynamic_cast<Grund*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Grund* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to grund-selftest.log in the Rack user folder.
void GrundWidget::selfTest(Grund* m) {
	FILE* log = std::fopen(asset::user("grund-selftest.log").c_str(), "w");
	if (!log)
		return;
	int checks = 0, failures = 0;
	auto check = [&](bool ok, const std::string& what) {
		checks++;
		if (!ok)
			failures++;
		std::fprintf(log, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
		std::fflush(log);
	};
	const float RATE = 48000.f;
	Module::ProcessArgs args;
	args.sampleRate = RATE;
	args.sampleTime = 1.f / RATE;
	args.frame = 0;
	auto plug = [&](int input, float volts) {
		m->inputs[input].channels = 1;
		m->inputs[input].setVoltage(volts);
	};
	auto unplug = [&](int input) {
		m->inputs[input].setVoltage(0.f);
		m->inputs[input].channels = 0;
	};
	auto set = [&](int param, float value) { m->params[param].setValue(value); };
	auto volts = [&](int output) { return m->outputs[output].getVoltage(); };
	auto text = [&](int param) { return m->paramQuantities[param]->getDisplayValueString(); };
	bool finite = true;
	float most = 0.f;
	std::vector<float> heard[Grund::OUTPUTS_LEN];
	bool keep = false;
	auto step = [&]() {
		m->process(args);
		args.frame++;
		for (int o = 0; o < Grund::OUTPUTS_LEN; o++) {
			const float v = volts(o);
			finite = finite && std::isfinite(v);
			most = std::max(most, std::fabs(v));
			if (keep)
				heard[o].push_back(v);
		}
	};
	auto run = [&](float seconds) {
		const int n = (int) std::floor(seconds * RATE + 0.5f);
		for (int i = 0; i < n; i++)
			step();
	};
	auto listen = [&](float seconds) {
		for (int o = 0; o < Grund::OUTPUTS_LEN; o++)
			heard[o].clear();
		keep = true;
		run(seconds);
		keep = false;
	};
	auto fresh = [&](bool stereo) {
		for (int p = 0; p < Grund::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Grund::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Grund::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		m->outputs[Grund::R_OUTPUT].channels = stereo ? 1 : 0;
		m->outputs[Grund::SUB_OUTPUT].channels = 0;
		m->onReset();
		run(0.001f);
	};
	// the pitch of what is at an output, from where it crosses nothing going up
	auto pitch = [&](int o) {
		const std::vector<float>& x = heard[o];
		double first = -1., last = -1.;
		int count = 0;
		for (size_t i = 1; i < x.size(); i++)
			if (x[i - 1] < 0.f && x[i] >= 0.f) {
				const double at = (double) (i - 1) + (double) (-x[i - 1]) / (double) (x[i] - x[i - 1]);
				if (first < 0.)
					first = at;
				last = at;
				count++;
			}
		return count > 1 ? (float) ((double) (count - 1) * RATE / (last - first)) : 0.f;
	};
	auto peak = [&](int o) {
		float p = 0.f;
		for (float v : heard[o])
			p = std::max(p, std::fabs(v));
		return p;
	};
	auto loud = [&](int o) {
		double sum = 0.;
		for (float v : heard[o])
			sum += (double) v * v;
		return heard[o].empty() ? 0.f : (float) std::sqrt(sum / heard[o].size());
	};
	auto kick = [&]() {
		plug(Grund::KICK_INPUT, 10.f);
		run(0.001f);
		plug(Grund::KICK_INPUT, 0.f);
	};

	// As it comes.
	fresh(true);
	listen(0.1f);
	check(peak(Grund::L_OUTPUT) == 0.f && peak(Grund::R_OUTPUT) == 0.f && volts(Grund::ENV_OUTPUT) == 0.f && volts(Grund::ROOM_OUTPUT) == 10.f,
		"as it comes, with no gate, L, R and ENV are at 0 V and ROOM is at 10 V");
	check(text(Grund::TUNE_PARAM) == "as it is" && text(Grund::GLIDE_PARAM) == "60 ms" && text(Grund::FLOOR_PARAM) == "30 Hz" && text(Grund::IMPLY_PARAM) == "the note itself" && text(Grund::EVEN_PARAM) == "every note the same",
		"the knobs say: TUNE " + text(Grund::TUNE_PARAM) + "; GLIDE " + text(Grund::GLIDE_PARAM) + "; FLOOR " + text(Grund::FLOOR_PARAM) + "; IMPLY " + text(Grund::IMPLY_PARAM) + "; EVEN " + text(Grund::EVEN_PARAM));
	check(text(Grund::WAVE_PARAM) == "saw" && text(Grund::FATT_PARAM) == "1 ms" && text(Grund::FDEC_PARAM) == "250 ms" && text(Grund::RETURN_PARAM) == "150 ms" && text(Grund::PHASE_PARAM) == "0 degrees" && text(Grund::FALL_PARAM) == "none" && text(Grund::TIME_PARAM) == "60 ms",
		"and: WAVE " + text(Grund::WAVE_PARAM) + "; F.ATT " + text(Grund::FATT_PARAM) + "; F.DEC " + text(Grund::FDEC_PARAM) + "; RETURN " + text(Grund::RETURN_PARAM) + "; PHASE " + text(Grund::PHASE_PARAM) + "; FALL " + text(Grund::FALL_PARAM) + "; TIME " + text(Grund::TIME_PARAM));
	check(text(Grund::A_PARAM) == "2 ms" && text(Grund::D_PARAM) == "300 ms" && text(Grund::R_PARAM) == "150 ms" && text(Grund::OCTAVE_PARAM) == "0 V is C2" && text(Grund::KIND_PARAM) == "Warm" && text(Grund::LOCK_PARAM) == "On" && text(Grund::CUTOFF_PARAM) == "523 Hz for this note",
		"and: A " + text(Grund::A_PARAM) + "; D " + text(Grund::D_PARAM) + "; R " + text(Grund::R_PARAM) + "; OCTAVE " + text(Grund::OCTAVE_PARAM) + "; KIND " + text(Grund::KIND_PARAM) + "; LOCK " + text(Grund::LOCK_PARAM) + "; CUTOFF " + text(Grund::CUTOFF_PARAM));

	// A note.
	fresh(true);
	m->outputs[Grund::SUB_OUTPUT].channels = 1;
	plug(Grund::GATE_INPUT, 10.f);
	run(1.f);
	listen(1.f);
	{
		const float hz = pitch(Grund::SUB_OUTPUT);
		const float subPeak = peak(Grund::SUB_OUTPUT), topL = peak(Grund::L_OUTPUT), topR = peak(Grund::R_OUTPUT);
		check(std::fabs(1200.f * std::log2(hz / 65.4064f)) < 1.f, string::f("a gate with 0 V at V/OCT plays C2: the sub is at %.2f Hz", hz));
		check(std::fabs(subPeak - 3.75f) < 0.02f && std::fabs(volts(Grund::ENV_OUTPUT) - 7.5f) < 0.02f, string::f("held, it settles at S: the sub at %.2f V and ENV at %.2f V", subPeak, volts(Grund::ENV_OUTPUT)));
		check(topL > 0.2f && topR > 0.2f && topL < 4.f, string::f("with a cable at SUB, L and R are the top alone (%.2f V and %.2f V at their highest)", topL, topR));
		m->outputs[Grund::SUB_OUTPUT].channels = 0;
		listen(1.f);
		const float both = peak(Grund::L_OUTPUT);
		m->outputs[Grund::R_OUTPUT].channels = 0;
		listen(1.f);
		check(both > subPeak && peak(Grund::L_OUTPUT) > subPeak && std::fabs(1200.f * std::log2(pitch(Grund::L_OUTPUT) / 65.4064f)) < 1.f,
			string::f("without it L and R carry the sub too (%.2f V), and L alone is the whole voice in mono (%.2f V)", both, peak(Grund::L_OUTPUT)));
		std::fprintf(log, "      as it comes, a held C2: the sub %.2f V at its highest, the top %.2f V and %.2f V, L in stereo %.2f V\n", subPeak, topL, topR, both);
	}
	m->outputs[Grund::SUB_OUTPUT].channels = 1;
	set(Grund::OCTAVE_PARAM, 0.f);
	set(Grund::TUNE_PARAM, 7.f);
	set(Grund::FINE_PARAM, 0.5f);
	plug(Grund::VOCT_INPUT, 1.f);
	run(0.3f);
	listen(1.f);
	check(std::fabs(1200.f * std::log2(pitch(Grund::SUB_OUTPUT) / (32.7032f * std::exp2(1.f + 7.5f / 12.f)))) < 1.f && text(Grund::TUNE_PARAM) == "+7 semitones",
		string::f("OCTAVE at C1, TUNE up seven, FINE up 50 cents and 1 V at V/OCT: %.2f Hz", pitch(Grund::SUB_OUTPUT)));
	plug(Grund::GATE_INPUT, 0.f);
	run(1.5f);
	check(volts(Grund::SUB_OUTPUT) == 0.f && volts(Grund::L_OUTPUT) == 0.f && volts(Grund::ENV_OUTPUT) == 0.f, "let go, it dies away to 0 V exactly");

	// ACCENT.
	{
		float level[2];
		for (int k = 0; k < 2; k++) {
			fresh(true);
			m->outputs[Grund::SUB_OUTPUT].channels = 1;
			plug(Grund::ACCENT_INPUT, k ? 10.f : 0.f);
			plug(Grund::GATE_INPUT, 10.f);
			run(1.f);
			listen(0.5f);
			level[k] = loud(Grund::SUB_OUTPUT);
		}
		check(std::fabs(20.f * std::log10(level[1] / level[0]) - 12.04f) < 0.1f, string::f("0 V at ACCENT plays a note 12 dB under one with 10 V there (%.2f dB)", 20.f * std::log10(level[1] / level[0])));
	}

	// The kick.
	fresh(true);
	plug(Grund::GATE_INPUT, 10.f);
	plug(Grund::KICK_INPUT, 0.f);
	run(0.5f);
	kick();
	run(0.001f);
	check(std::fabs(volts(Grund::ROOM_OUTPUT) - 2.5f) < 0.1f && m->lights[Grund::KICK_LIGHT].getBrightness() >= 0.f, string::f("a trigger at KICK: 2 ms later ROOM is at %.2f V, DUCK being three quarters", volts(Grund::ROOM_OUTPUT)));
	run(0.16f);
	check(volts(Grund::ROOM_OUTPUT) == 10.f, "and after RETURN it is back at 10 V");
	plug(Grund::DUCK_INPUT, 2.5f);
	plug(Grund::PHASE_INPUT, 2.5f);
	plug(Grund::IMPLY_INPUT, 5.f);
	plug(Grund::DRIVE_INPUT, 10.f);
	plug(Grund::REESE_INPUT, -10.f);
	plug(Grund::CUTOFF_INPUT, 2.f);
	run(0.01f);
	check(std::fabs(m->controls.duck - 1.f) < 1e-5f && std::fabs(m->controls.phase - 0.25f) < 1e-5f && std::fabs(m->controls.imply - 0.5f) < 1e-5f && m->controls.drive == 1.f && m->controls.reese == 0.f && std::fabs(m->controls.cutoff - 5.f) < 1e-5f,
		"the CV jacks: 2.5 V takes DUCK from three quarters to full and PHASE a quarter of the way round, 5 V takes IMPLY half way, 10 V DRIVE to full, -10 V REESE to nothing, 2 V CUTOFF up two octaves");
	kick();
	run(0.001f + 1.f / RATE);
	check(volts(Grund::ROOM_OUTPUT) < 0.01f && std::fabs(volts(Grund::L_OUTPUT)) < 0.01f, "with DUCK at full the voice is silent at the bottom of a kick");

	// The menu.
	fresh(true);
	m->duckSubOnly = true;
	m->startAtNote = false;
	{
		json_t* j = m->dataToJson();
		m->duckSubOnly = false;
		m->startAtNote = true;
		m->dataFromJson(j);
		json_decref(j);
		check(m->duckSubOnly && !m->startAtNote, "the two menu settings are kept with the patch");
		run(0.01f);
		check(m->controls.duckSubOnly && !m->controls.startAtNote, "and reach the voice");
	}

	// Every knob and jack at its ends.
	finite = true;
	most = 0.f;
	for (int round = 0; round < 6; round++) {
		fresh(round % 2 == 0);
		for (int p = 0; p < Grund::PARAMS_LEN; p++)
			set(p, (round + p) % 2 ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		set(Grund::SUB_PARAM, 1.f);
		set(Grund::TOP_PARAM, 1.f);
		for (int i = 0; i < Grund::INPUTS_LEN; i++)
			plug(i, (round + i) % 3 == 0 ? 10.f : ((round + i) % 3 == 1 ? -10.f : 5.f));
		for (long i = 0; i < 96000; i++) {
			m->inputs[Grund::GATE_INPUT].setVoltage((i / 7000) % 2 ? 10.f : 0.f);
			m->inputs[Grund::KICK_INPUT].setVoltage((i / 5000) % 2 ? 10.f : 0.f);
			m->inputs[Grund::VOCT_INPUT].setVoltage(-4.f + (float) ((i / 9000) % 7));
			step();
		}
	}
	check(finite && most <= 12.f, string::f("every knob and jack at its ends: every output a number, none over 12 V (%.1f V)", most));

	// leave it as it came
	fresh(true);
	for (int o = 0; o < Grund::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelGrund = createModel<Grund, GrundWidget>("Grund");
