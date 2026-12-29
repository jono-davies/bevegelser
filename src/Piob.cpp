// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Pìob: a voice after the Highland pipes. A chanter of nine notes that cannot
// stop, whose notes are parted by gracing; three drones; and one bag whose
// pressure is the tuning of all four reeds. The engine is in piob/Pipes.
#include "plugin.hpp"
#include "piob/Pipes.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

const int HISTORY = 256;        // the tune on the screen: this many marks
const float HISTORY_SECONDS = 4.f;
const signed char SILENT = 0x7f;
const signed char GRACING = 0x10;

// What the screen shows, copied from the module so that the screen never reads it while it moves.
struct Shown {
	signed char tune[HISTORY]; // oldest first: the note, with GRACING added, or SILENT
	piob::Output out;
	float lowAHz = 440.f;
	bool play = false;
	Shown() {
		for (int i = 0; i < HISTORY; i++)
			tune[i] = SILENT;
	}
};

} // namespace

struct Piob : Module {
	enum ParamId {
		TUNE_PARAM, FINE_PARAM, SCALE_PARAM, WARM_PARAM,
		REED_PARAM, BRIGHT_PARAM, CHANTER_PARAM,
		GRACE_PARAM, CUT_PARAM, HAND_PARAM,
		STEADY_PARAM, PLAY_PARAM,
		SLIDE1_PARAM, SLIDE2_PARAM, SLIDEB_PARAM,
		TENORS_PARAM, BASS_PARAM, DRONE_PARAM,
		PARAMS_LEN
	};
	enum InputId { VOCT_INPUT, GATE_INPUT, ACCENT_INPUT, GRACE_INPUT, PRESSURE_INPUT, PLAY_INPUT, INPUTS_LEN };
	enum OutputId {
		L_OUTPUT, R_OUTPUT, CHANTER_OUTPUT, DRONES_OUTPUT, LOWA_OUTPUT,
		PRESSURE_OUTPUT, CHOKE_OUTPUT, NOTE_OUTPUT, CUT_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId { PLAY_LIGHT, LIGHTS_LEN };

	struct TuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Piob* m = static_cast<Piob*>(module);
			const float semis = m ? m->tuning() : 0.f;
			return string::f("%+.0f semitones (low A at %.1f Hz)", std::floor(getValue() + 0.5f), 440.f * std::exp2(semis / 12.f));
		}
	};
	struct FineQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Piob* m = static_cast<Piob*>(module);
			const float semis = m ? m->tuning() : 0.f;
			return string::f("%+.0f cents (low A at %.1f Hz)", getValue() * 100.f, 440.f * std::exp2(semis / 12.f));
		}
	};
	struct GraceQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			const char* what = v < 0.02f ? "none"
				: (v < 0.2f ? "gracenotes on accented and repeated notes"
				: (v < 0.4f ? "a gracenote to every note"
				: (v < 0.7f ? "doublings on accented notes"
				: (v < 0.85f ? "throws, grips, taorluaths and birls on accented notes" : "the heavy movements, and doublings on every other note"))));
			return string::f("%.0f%%: %s", v * 100.f, what);
		}
	};
	struct WarmQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			return v <= 0.f ? std::string("none") : string::f("the chanter climbs %.0f cents in five minutes", v * piob::WARM_CENTS);
		}
	};

	piob::Pipes pipes;
	piob::Controls controls;
	piob::Output out;
	Shown shown;
	float rate = 0.f;
	int controlDivider = 0, lightDivider = 0;
	bool gate = false, accent = false, playJack = false;
	dsp::PulseGenerator notePulse, cutPulse;
	signed char history[HISTORY];
	int historyAt = 0;
	float historyFor = 0.f;

	Piob() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<TuneQuantity>(TUNE_PARAM, -12.f, 12.f, 0.f, "Tune")->snapEnabled = true;
		configParam<FineQuantity>(FINE_PARAM, -1.f, 1.f, 0.f, "Fine");
		configSwitch(SCALE_PARAM, 0.f, 2.f, 2.f, "Scale", {"Equal temperament", "Old: 8/9 low G, 27/20 D, 9/5 high G", "Now: 7/8 low G, 4/3 D, 7/4 high G"});
		configParam<WarmQuantity>(WARM_PARAM, 0.f, 1.f, 0.f, "Warm")->description =
			"How far the chanter climbs in pitch as it is played. The drones stay, and go out against it";
		configParam(REED_PARAM, 0.f, 1.f, 0.5f, "Reed", "%", 0.f, 100.f)->description = "The chanter's reed, from mild to hard";
		configParam(BRIGHT_PARAM, 0.f, 1.f, 0.5f, "Bright", "%", 0.f, 100.f)->description = "Where the chanter's resonances lie, down or up";
		configParam(CHANTER_PARAM, 0.f, 1.f, 1.f, "Chanter level", "%", 0.f, 100.f);
		configParam<GraceQuantity>(GRACE_PARAM, 0.f, 1.f, 1.f / 3.f, "Grace")->description =
			"How much gracing parts the notes. The module chooses the ornament from the notes";
		configParam(CUT_PARAM, 25.f, 85.f, 44.f, "Cut", " ms")->description = "How long a gracenote is";
		configParam(HAND_PARAM, 0.f, 1.f, 1.f, "Hand", "%", 0.f, 100.f)->description =
			"How clean the fingers are. Turned down, gracenotes vary in length and false notes sound between notes";
		configParam(STEADY_PARAM, 0.f, 1.f, 1.f, "Steady", "%", 0.f, 100.f)->description =
			"The piper's arm: how well the bag's pressure is held. Turned down, it swells and sinks with each breath";
		configSwitch(PLAY_PARAM, 0.f, 1.f, 0.f, "Play", {"Off", "On: the piper blows"});
		configParam(SLIDE1_PARAM, -50.f, 50.f, 0.f, "Tenor 1 tuning slide", " cents");
		configParam(SLIDE2_PARAM, -50.f, 50.f, 0.f, "Tenor 2 tuning slide", " cents");
		configParam(SLIDEB_PARAM, -50.f, 50.f, 0.f, "Bass tuning slide", " cents");
		configParam(TENORS_PARAM, 0.f, 1.f, 0.6f, "Tenor drones level", "%", 0.f, 100.f);
		configParam(BASS_PARAM, 0.f, 1.f, 0.6f, "Bass drone level", "%", 0.f, 100.f);
		configParam(DRONE_PARAM, 0.f, 1.f, 0.5f, "Drone tone", "%", 0.f, 100.f)->description = "From hollow to buzzing";
		for (int p : {SCALE_PARAM, PLAY_PARAM, TUNE_PARAM})
			getParamQuantity(p)->randomizeEnabled = false;

		configInput(VOCT_INPUT, "The note, 1 V/oct, taken to the nearest of the chanter's nine. With no cable, low A");
		configInput(GATE_INPUT, "Gate: a rise is a new note. A fall is nothing");
		configInput(ACCENT_INPUT, "Accent, read as a note begins: an accented note gets the heavier ornament");
		configInput(GRACE_INPUT, "Grace CV (10 V is the whole knob)");
		configInput(PRESSURE_INPUT, "Pressure: added to the bag, 5 V the whole of its mark");
		configInput(PLAY_INPUT, "Play: the piper blows while this is high");
		configOutput(L_OUTPUT, "Left, or the whole of it in mono");
		configOutput(R_OUTPUT, "Right");
		configOutput(CHANTER_OUTPUT, "Chanter alone");
		configOutput(DRONES_OUTPUT, "Drones alone");
		configOutput(LOWA_OUTPUT, "Low A as it stands, 1 V/oct");
		configOutput(PRESSURE_OUTPUT, "Pressure, 8 V at the mark");
		configOutput(CHOKE_OUTPUT, "Choke: high while there is air in the bag and the chanter is silent");
		configOutput(NOTE_OUTPUT, "Note: a trigger at each note of the tune");
		configOutput(CUT_OUTPUT, "Cut: a trigger at each gracenote");
		pipes.rng.seed(random::u32());
		for (int i = 0; i < HISTORY; i++)
			history[i] = SILENT;
		onReset();
	}

	// TUNE and FINE together, in semitones.
	float tuning() { return std::floor(params[TUNE_PARAM].getValue() + 0.5f) + params[FINE_PARAM].getValue(); }

	// Set TUNE and FINE so that low A is at this many Hz.
	void setLowA(float hz) {
		const float semis = 12.f * std::log2(hz / 440.f);
		const float whole = std::floor(semis + 0.5f);
		params[TUNE_PARAM].setValue(whole);
		params[FINE_PARAM].setValue(semis - whole);
	}

	void onReset() override {
		pipes.reset();
		gate = accent = playJack = false;
		controlDivider = 0;
		out = piob::Output();
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		pipes.setRate(rate);
	}

	void readControls() {
		piob::Controls& c = controls;
		c.tune = tuning();
		c.scale = 2 - clamp((int) std::floor(params[SCALE_PARAM].getValue() + 0.5f), 0, 2); // NOW is at the top
		c.warm = params[WARM_PARAM].getValue();
		c.reed = params[REED_PARAM].getValue();
		c.bright = params[BRIGHT_PARAM].getValue();
		c.chanter = params[CHANTER_PARAM].getValue();
		c.grace = clamp(params[GRACE_PARAM].getValue() + inputs[GRACE_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		c.cut = params[CUT_PARAM].getValue() * 0.001f;
		c.hand = params[HAND_PARAM].getValue();
		c.steady = params[STEADY_PARAM].getValue();
		for (int d = 0; d < 3; d++)
			c.slide[d] = params[SLIDE1_PARAM + d].getValue();
		c.tenors = params[TENORS_PARAM].getValue();
		c.bass = params[BASS_PARAM].getValue();
		c.drone = params[DRONE_PARAM].getValue();
	}

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			pipes.setRate(rate);
		}
		if (--controlDivider <= 0) {
			controlDivider = 8;
			readControls();
		}
		piob::Controls& c = controls;
		// with nothing at V/OCT the chanter rests on low A
		c.pitch = inputs[VOCT_INPUT].isConnected() ? clamp(inputs[VOCT_INPUT].getVoltage(), -10.f, 10.f) : piob::LOW_A_VOLTS;
		c.gatePatched = inputs[GATE_INPUT].isConnected();
		gate = c.gatePatched && high(gate, inputs[GATE_INPUT].getVoltage());
		c.gate = gate;
		c.accentPatched = inputs[ACCENT_INPUT].isConnected();
		accent = c.accentPatched && high(accent, inputs[ACCENT_INPUT].getVoltage());
		c.accent = accent;
		playJack = inputs[PLAY_INPUT].isConnected() && high(playJack, inputs[PLAY_INPUT].getVoltage());
		c.play = params[PLAY_PARAM].getValue() > 0.5f || playJack;
		c.pressure = inputs[PRESSURE_INPUT].getVoltage();

		pipes.process(c, out);

		float left = 0.f, right = 0.f;
		out.mix(outputs[R_OUTPUT].isConnected(), left, right);
		outputs[L_OUTPUT].setVoltage(left);
		outputs[R_OUTPUT].setVoltage(right);
		outputs[CHANTER_OUTPUT].setVoltage(out.chanter);
		outputs[DRONES_OUTPUT].setVoltage(out.tenor[0] + out.tenor[1] + out.bass);
		outputs[LOWA_OUTPUT].setVoltage(out.lowA);
		outputs[PRESSURE_OUTPUT].setVoltage(clamp(8.f * out.pressure, 0.f, 10.f));
		outputs[CHOKE_OUTPUT].setVoltage(out.choke ? 10.f : 0.f);
		if (out.note)
			notePulse.trigger(1e-3f);
		if (out.cut)
			cutPulse.trigger(1e-3f);
		outputs[NOTE_OUTPUT].setVoltage(notePulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[CUT_OUTPUT].setVoltage(cutPulse.process(args.sampleTime) ? 10.f : 0.f);

		// the tune for the screen: a mark every sixty-fourth of a second
		historyFor += args.sampleTime;
		if (historyFor >= HISTORY_SECONDS / HISTORY) {
			historyFor -= HISTORY_SECONDS / HISTORY;
			history[historyAt] = out.on[piob::CHANTER] ? (signed char) (out.sounding | (out.gracing ? GRACING : 0)) : SILENT;
			historyAt = (historyAt + 1) % HISTORY;
		}

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[PLAY_LIGHT].setBrightness(c.play ? 1.f : 0.f);
			for (int i = 0; i < HISTORY; i++)
				shown.tune[i] = history[(historyAt + i) % HISTORY];
			shown.out = out;
			shown.lowAHz = piob::C4 * std::exp2(out.lowA);
			shown.play = c.play;
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TPiobBoneLight : TBase {
	TPiobBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};

// Where things sit, in pixels (the panel is 450 by 380, 30 HP). The screen
// under the title; nine columns under it. From the left: the pitch (two
// columns), the chanter (three), the bag (one), the drones (three). Two rows
// of knobs, a row of inputs, and the nine outputs on the bone plate.
inline float cx(int i) { return 31.f + 48.5f * (float) i; }
const float R1 = 152.f, R2 = 200.f, R3 = 252.f, R5 = 334.f;
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 422.f, SCREEN_H = 78.f;

struct PiobScreen : TransparentWidget {
	Piob* module = NULL;

	// With no module: the pipes going, part way through a tune with a doubling just played.
	static const Shown& sample() {
		static Shown s;
		static bool made = false;
		if (!made) {
			made = true;
			using namespace piob;
			// a phrase, each note with its gracing before it
			static const int phrase[][2] = {
				{LOW_A, 0}, {C, GRACE_G}, {E, DOUBLING}, {C, GRACE_D}, {LOW_A, STRIKE}, {LOW_A, BIRL},
				{D, THROW}, {B, GRACE_G}, {HIGH_G, GRACE_A}, {E, DOUBLING}};
			int at = 0;
			bool turn = false;
			int from = LOW_A;
			for (const auto& p : phrase) {
				bool heavy = p[1] >= THROW;
				const Movement m = choose(from, p[0], p[1] == GRACE_G || p[1] == GRACE_A || p[1] >= DOUBLING,
				                          heavy ? 0.9f : (p[1] == DOUBLING ? 0.5f : 0.3f), 0.047f, turn);
				for (int i = 0; i < m.count && at < HISTORY; i++)
					for (int k = 0; k < 3 && at < HISTORY; k++)
						s.tune[at++] = (signed char) (m.steps[i].note | GRACING);
				for (int k = 0; k < 20 - 3 * m.count && at < HISTORY; k++)
					s.tune[at++] = (signed char) p[0];
				from = p[0];
			}
			// shift it so that it ends at the right-hand edge
			for (int i = HISTORY - 1; i >= 0; i--)
				s.tune[i] = i - (HISTORY - at) >= 0 ? s.tune[i - (HISTORY - at)] : SILENT;
			s.out.pressure = 1.f;
			s.out.ornament = DOUBLING;
			s.out.melody = s.out.sounding = E;
			for (int r = 0; r < REEDS; r++)
				s.out.on[r] = true;
			s.out.hz[CHANTER] = 660.f;
			s.out.hz[TENOR1] = 220.f;
			s.out.hz[TENOR2] = 220.5f;
			s.out.hz[BASS] = 109.9f;
			s.play = true;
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
		const piob::Output& o = s.out;
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		const bool text = font && font->handle >= 0;
		if (text) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 5.6f);
			nvgTextLetterSpacing(vg, 1.2f);
		}

		// ---- on the left, the bag: the pressure against its mark, the chanter's line and the drones'
		{
			const float x = 10.f, top = 9.f, bottom = h - 17.f, wide = 12.f;
			auto yOf = [&](float p) { return bottom - (bottom - top) * clamp(p / 1.5f, 0.f, 1.f); };
			nvgBeginPath(vg);
			nvgRect(vg, x, top, wide, bottom - top);
			nvgStrokeColor(vg, rule);
			nvgStrokeWidth(vg, 1.f);
			nvgStroke(vg);
			nvgBeginPath(vg);
			nvgRect(vg, x + 1.5f, yOf(o.pressure), wide - 3.f, bottom - yOf(o.pressure) - 1.f);
			nvgFillColor(vg, o.choke || !o.on[piob::BASS] ? blood : bone);
			nvgFill(vg);
			static const float lines[3] = {piob::CHOKE_LINE, piob::MARK, piob::BASS_SHUT};
			for (int i = 0; i < 3; i++) {
				nvgBeginPath(vg);
				nvgRect(vg, x - 3.f, yOf(lines[i]) - 0.4f, i == 1 ? wide + 10.f : wide + 6.f, 0.8f);
				nvgFillColor(vg, i == 1 ? ash : dim);
				nvgFill(vg);
			}
			if (text) {
				nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
				nvgFillColor(vg, o.choke ? blood : ash);
				nvgText(vg, 8.f, h - 7.f, o.choke ? "CHOKE" : "BAG", NULL);
			}
		}

		// ---- in the middle, the tune: nine lines, the last four seconds, gracenotes in red
		{
			const float left = 48.f, right = 300.f, top = 14.f, bottom = h - 20.f;
			const float row = (bottom - top) / (piob::NOTES - 1);
			for (int n = 0; n < piob::NOTES; n++) {
				nvgBeginPath(vg);
				nvgRect(vg, left, bottom - row * n - 0.25f, right - left, 0.5f);
				nvgFillColor(vg, n == piob::LOW_A || n == piob::HIGH_A ? dim : nvgRGB(0x26, 0x25, 0x22));
				nvgFill(vg);
			}
			const float step = (right - left) / HISTORY;
			for (int pass = 0; pass < 2; pass++) {
				nvgBeginPath(vg);
				bool any = false;
				int start = 0;
				for (int i = 0; i <= HISTORY; i++) {
					// a run of the same mark is one bar
					if (i < HISTORY && i > start && s.tune[i] == s.tune[start])
						continue;
					if (i > start) {
						const signed char v = s.tune[start];
						const bool grace = v != SILENT && (v & GRACING);
						if (v != SILENT && grace == (pass == 1)) {
							const int n = v & 0x0f;
							const float y = bottom - row * n;
							nvgRect(vg, left + step * start, y - (grace ? 2.2f : 1.3f), std::max(step * (i - start), 1.2f), grace ? 4.4f : 2.6f);
							any = true;
						}
					}
					start = i;
				}
				if (any) {
					nvgFillColor(vg, pass ? blood : bone);
					nvgFill(vg);
				}
			}
			if (text) {
				nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
				nvgFillColor(vg, o.on[piob::CHANTER] ? bone : ash);
				const char* state = o.on[piob::CHANTER] ? piob::noteName(o.melody) : (s.play ? "STRIKING IN" : "PLAY IS OFF");
				nvgText(vg, left, h - 7.f, state, NULL);
				nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
				nvgFillColor(vg, ash);
				nvgText(vg, right, h - 7.f, piob::ornamentName(o.ornament), NULL);
			}
		}

		// ---- on the right, the tuning: low A, and each drone against the chanter
		if (text) {
			const float left = 314.f, right = w - 10.f, middle = 0.5f * (left + 36.f + right);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, ash);
			nvgText(vg, left, 15.f, "LOW A", NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, bone);
			nvgText(vg, right, 15.f, string::f("%.1f HZ", s.lowAHz).c_str(), NULL);
			static const char* const names[3] = {"T1", "T2", "B"};
			for (int d = 0; d < 3; d++) {
				const int r = piob::TENOR1 + d;
				const float y = 28.f + 13.f * d;
				const float under = r == piob::BASS ? 4.f : 2.f;
				const float cents = o.hz[r] > 0.f && s.lowAHz > 0.f ? 1200.f * std::log2(o.hz[r] * under / s.lowAHz) : 0.f;
				nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, o.on[r] ? ash : dim);
				nvgText(vg, left, y, names[d], NULL);
				// a line 50 cents either way, a tick in its middle, and where the drone is
				nvgBeginPath(vg);
				nvgRect(vg, left + 22.f, y - 0.25f, right - left - 22.f, 0.5f);
				nvgRect(vg, middle - 0.4f, y - 3.f, 0.8f, 6.f);
				nvgFillColor(vg, dim);
				nvgFill(vg);
				if (o.on[r]) {
					const float span = 0.5f * (right - left - 22.f) - 2.f;
					nvgBeginPath(vg);
					nvgRect(vg, middle + span * clamp(cents / 50.f, -1.f, 1.f) - 1.5f, y - 2.5f, 3.f, 5.f);
					nvgFillColor(vg, std::fabs(cents) < 1.5f ? bone : blood);
					nvgFill(vg);
				}
			}
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, ash);
			nvgText(vg, left, h - 7.f, "DRONES", NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgText(vg, right, h - 7.f, "50 CENTS", NULL);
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

struct PiobLabels : TransparentWidget {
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
				const float x = cx(7) - w / 2.f, y = R3 - 4.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "P\xc3\x8cOB", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "HIGHLAND PIPES", NULL);

		// rules between the pitch, the chanter, the bag and the drones
		nvgBeginPath(vg);
		static const float between[3] = {1.5f, 4.5f, 5.5f};
		for (float b : between)
			nvgRect(vg, 31.f + 48.5f * b - 0.3f, 128.f, 0.6f, 94.f);
		nvgFillColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgFill(vg);

		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		struct Label { int col; float y; const char* text; };
		static const Label knobs[] = {
			{0, R1, "TUNE"}, {1, R1, "FINE"}, {0, R2, "SCALE"}, {1, R2, "WARM"},
			{2, R1, "REED"}, {3, R1, "BRIGHT"}, {4, R1, "CHANTER"},
			{2, R2, "GRACE"}, {3, R2, "CUT"}, {4, R2, "HAND"},
			{5, R1, "STEADY"}, {5, R2, "PLAY"},
			{6, R1, "TENOR 1"}, {7, R1, "TENOR 2"}, {8, R1, "BASS"},
			{6, R2, "TENORS"}, {7, R2, "BASS"}, {8, R2, "DRONE"},
		};
		nvgFillColor(vg, bone);
		for (const Label& l : knobs)
			nvgText(vg, cx(l.col) + 0.75f, l.y - 18.f, l.text, NULL);
		static const char* const ins[6] = {"V/OCT", "GATE", "ACCENT", "GRACE", "PRESS", "PLAY"};
		for (int i = 0; i < 6; i++)
			nvgText(vg, cx(i) + 0.75f, R3 - 17.f, ins[i], NULL);

		// what the drones' two rows are, and the scale's three places
		nvgFontSize(vg, 4.8f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgFillColor(vg, ash);
		nvgText(vg, cx(7), R1 - 28.f, "THE SLIDES", NULL);
		nvgText(vg, cx(6) + 24.f, R2 - 28.f, "LEVELS", NULL);
		nvgText(vg, cx(8), R2 - 28.f, "TONE", NULL);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, bone);
		static const char* const scales[3] = {"NOW", "OLD", "EQUAL"};
		for (int i = 0; i < 3; i++)
			nvgText(vg, cx(0) + 9.f, R2 - 9.f + 9.f * (float) i, scales[i], NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const outs[9] = {"L", "R", "CHANTER", "DRONES", "LOW A", "PRESS", "CHOKE", "NOTE", "CUT"};
		for (int i = 0; i < 9; i++)
			nvgText(vg, cx(i) + 0.6f, R5 - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct PiobWidget : ModuleWidget {
	PiobWidget(Piob* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Piob.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		PiobLabels* labels = new PiobLabels;
		labels->box.size = box.size;
		addChild(labels);

		PiobScreen* screen = new PiobScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		struct Knob { int col; float y; int id; };
		static const Knob knobs[] = {
			{0, R1, Piob::TUNE_PARAM}, {1, R1, Piob::FINE_PARAM}, {1, R2, Piob::WARM_PARAM},
			{2, R1, Piob::REED_PARAM}, {3, R1, Piob::BRIGHT_PARAM}, {4, R1, Piob::CHANTER_PARAM},
			{2, R2, Piob::GRACE_PARAM}, {3, R2, Piob::CUT_PARAM}, {4, R2, Piob::HAND_PARAM},
			{5, R1, Piob::STEADY_PARAM},
			{6, R1, Piob::SLIDE1_PARAM}, {7, R1, Piob::SLIDE2_PARAM}, {8, R1, Piob::SLIDEB_PARAM},
			{6, R2, Piob::TENORS_PARAM}, {7, R2, Piob::BASS_PARAM}, {8, R2, Piob::DRONE_PARAM},
		};
		for (const Knob& k : knobs)
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(cx(k.col), k.y), module, k.id));
		addParam(createParamCentered<CKSSThree>(Vec(cx(0) - 6.f, R2), module, Piob::SCALE_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TPiobBoneLight<>>>>(
			Vec(cx(5), R2), module, Piob::PLAY_PARAM, Piob::PLAY_LIGHT));

		for (int i = 0; i < 6; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(cx(i), R3), module, Piob::VOCT_INPUT + i));
		for (int i = 0; i < 9; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(cx(i), R5), module, Piob::L_OUTPUT + i));
	}

	void appendContextMenu(Menu* menu) override {
		Piob* m = dynamic_cast<Piob*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Low A"));
		menu->addChild(createMenuItem("440 Hz: with the rest of a patch", "", [=]() { m->setLowA(440.f); }));
		menu->addChild(createMenuItem("459 Hz: pipes of the 1950s", "", [=]() { m->setLowA(459.f); }));
		menu->addChild(createMenuItem("476 Hz: pipes of today", "", [=]() { m->setLowA(476.f); }));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Piob* m = dynamic_cast<Piob*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Piob* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to piob-selftest.log in the Rack user folder.
void PiobWidget::selfTest(Piob* m) {
	FILE* log = std::fopen(asset::user("piob-selftest.log").c_str(), "w");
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
	double power[Piob::OUTPUTS_LEN] = {};
	int rose[Piob::OUTPUTS_LEN] = {};
	bool was[Piob::OUTPUTS_LEN] = {};
	long counted = 0;
	auto step = [&]() {
		m->process(args);
		args.frame++;
		counted++;
		for (int o = 0; o < Piob::OUTPUTS_LEN; o++) {
			const float v = volts(o);
			finite = finite && std::isfinite(v);
			most = std::max(most, std::fabs(v));
			power[o] += (double) v * v;
			const bool now = v >= 1.f;
			rose[o] += now && !was[o] ? 1 : 0;
			was[o] = now;
		}
	};
	auto run = [&](float seconds) {
		const long n = (long) std::floor(seconds * RATE + 0.5f);
		for (long i = 0; i < n; i++)
			step();
	};
	auto count = [&]() {
		counted = 0;
		for (int o = 0; o < Piob::OUTPUTS_LEN; o++) {
			power[o] = 0.;
			rose[o] = 0;
		}
	};
	auto level = [&](int o) { return (float) std::sqrt(power[o] / std::max(1L, counted)); };
	auto fresh = [&]() {
		for (int p = 0; p < Piob::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Piob::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Piob::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		m->outputs[Piob::R_OUTPUT].channels = 0;
		m->onReset();
		run(0.01f);
		count();
	};
	auto note = [&](int semisFromLowA, float on, float off) {
		plug(Piob::VOCT_INPUT, piob::LOW_A_VOLTS + semisFromLowA / 12.f);
		plug(Piob::GATE_INPUT, 10.f);
		run(on);
		plug(Piob::GATE_INPUT, 0.f);
		run(off);
	};
	const float* hz = m->out.hz;

	// ---- as it comes
	fresh();
	run(1.f);
	check(level(Piob::L_OUTPUT) == 0.f && level(Piob::CHANTER_OUTPUT) == 0.f && level(Piob::DRONES_OUTPUT) == 0.f, "as it comes, with PLAY off, it is silent");
	check(std::fabs(volts(Piob::LOWA_OUTPUT) - 0.75f) < 1e-4f, "LOW A is at 0.75 V: the A above middle C, 440 Hz");
	check(text(Piob::TUNE_PARAM) == "+0 semitones (low A at 440.0 Hz)" && text(Piob::WARM_PARAM) == "none" && text(Piob::GRACE_PARAM) == "33%: a gracenote to every note",
	      "the knobs say what they are set to: " + text(Piob::TUNE_PARAM) + "; " + text(Piob::GRACE_PARAM));

	// ---- PLAY
	set(Piob::PLAY_PARAM, 1.f);
	run(4.f);
	count();
	run(1.f);
	check(level(Piob::L_OUTPUT) > 1.f && level(Piob::CHANTER_OUTPUT) > 1.f && level(Piob::DRONES_OUTPUT) > 0.3f,
	      string::f("the PLAY button strikes it in: chanter %.2f V rms, drones %.2f V rms", level(Piob::CHANTER_OUTPUT), level(Piob::DRONES_OUTPUT)));
	check(std::fabs(volts(Piob::PRESSURE_OUTPUT) - 8.f) < 0.1f && volts(Piob::CHOKE_OUTPUT) == 0.f, "PRESSURE is at 8 V, the mark, and CHOKE is low");
	check(std::fabs(hz[piob::CHANTER] - 440.f) < 0.5f && std::fabs(hz[piob::TENOR1] - 220.f) < 0.2f && std::fabs(hz[piob::BASS] - 110.f) < 0.1f,
	      "the chanter is on low A at 440 Hz, the tenors at 220 and the bass at 110");
	// mono and stereo
	const float mono = level(Piob::L_OUTPUT);
	m->outputs[Piob::R_OUTPUT].channels = 1;
	count();
	run(1.f);
	bool differ = false;
	for (int i = 0; i < 100; i++) {
		step();
		differ = differ || std::fabs(volts(Piob::L_OUTPUT) - volts(Piob::R_OUTPUT)) > 0.01f;
	}
	check(differ && level(Piob::R_OUTPUT) > 0.5f * mono, "with a cable at R the two sides are not the same: a tenor to each");
	m->outputs[Piob::R_OUTPUT].channels = 0;

	// ---- a tune
	count();
	note(7, 0.3f, 0.2f);
	check(std::fabs(hz[piob::CHANTER] - 660.f) < 0.5f && rose[Piob::NOTE_OUTPUT] == 1 && rose[Piob::CUT_OUTPUT] == 1,
	      "E at V/OCT with a gate: the chanter is on E at 660 Hz, with one trigger at NOTE and one at CUT for its gracenote");
	count();
	run(2.f);
	check(level(Piob::CHANTER_OUTPUT) > 1.f && std::fabs(hz[piob::CHANTER] - 660.f) < 0.5f, "two seconds after the gate fell the chanter is still on E, as loud as ever");
	set(Piob::GRACE_PARAM, 0.f);
	count();
	note(10, 0.3f, 0.1f);
	check(std::fabs(hz[piob::CHANTER] - 770.f) < 0.5f && rose[Piob::CUT_OUTPUT] == 0, "SCALE at NOW: high G is at 770 Hz, 7/4 of low A; with GRACE at nothing there is no gracenote");
	set(Piob::SCALE_PARAM, 1.f);
	run(0.1f);
	const float old = hz[piob::CHANTER];
	set(Piob::SCALE_PARAM, 0.f);
	run(0.1f);
	check(std::fabs(old - 792.f) < 0.5f && std::fabs(hz[piob::CHANTER] - 783.99f) < 0.5f, "at OLD it is at 792 Hz, 9/5; at EQUAL at 784 Hz");
	note(15, 0.2f, 0.1f);
	check(m->out.melody == piob::C, "a C an octave too high for the chanter is played as its C");
	unplug(Piob::GATE_INPUT);
	plug(Piob::VOCT_INPUT, piob::LOW_A_VOLTS + 5 / 12.f);
	run(0.1f);
	check(m->out.melody == piob::D, "with no cable at GATE a change of pitch is a note");

	// ---- the menu's pitches, and TUNE
	m->setLowA(476.f);
	run(0.1f);
	check(std::fabs(hz[piob::TENOR1] - 238.f) < 0.1f && m->params[Piob::TUNE_PARAM].getValue() == 1.f, string::f("Low A at 476 Hz from the menu: the tenors at 238 Hz (%s)", text(Piob::FINE_PARAM).c_str()));
	m->setLowA(459.f);
	run(0.1f);
	check(std::fabs(hz[piob::BASS] - 114.75f) < 0.05f, "and at 459 Hz");
	m->setLowA(440.f);
	set(Piob::TUNE_PARAM, -12.f);
	run(0.1f);
	check(std::fabs(hz[piob::BASS] - 55.f) < 0.05f, "TUNE down an octave: the bass at 55 Hz");
	set(Piob::TUNE_PARAM, 0.f);

	// ---- the bag
	plug(Piob::VOCT_INPUT, piob::LOW_A_VOLTS);
	plug(Piob::PRESSURE_INPUT, -1.5f);
	run(1.f);
	count();
	run(0.5f);
	check(volts(Piob::CHOKE_OUTPUT) == 10.f && level(Piob::CHANTER_OUTPUT) < 1e-3f && level(Piob::DRONES_OUTPUT) > 0.3f && std::fabs(volts(Piob::PRESSURE_OUTPUT) - 5.6f) < 0.1f,
	      "-1.5 V at PRESSURE: the chanter chokes, CHOKE is high, the drones go on, PRESSURE reads 5.6 V");
	plug(Piob::PRESSURE_INPUT, -0.5f);
	run(1.f);
	check(hz[piob::CHANTER] < 439.f && hz[piob::TENOR1] > 220.1f && std::fabs(volts(Piob::LOWA_OUTPUT) - std::log2(hz[piob::CHANTER] / piob::C4)) < 1e-3f,
	      "-0.5 V: the chanter flat and the drones sharp, and LOW A following the chanter");
	unplug(Piob::PRESSURE_INPUT);
	set(Piob::SLIDE1_PARAM, 10.f);
	set(Piob::SLIDEB_PARAM, -50.f);
	run(1.f);
	check(std::fabs(1200.f * std::log2(hz[piob::TENOR1] / 220.f) - 10.f) < 0.2f && std::fabs(1200.f * std::log2(hz[piob::BASS] / 110.f) + 50.f) < 0.2f
	      && std::fabs(hz[piob::TENOR2] - 220.f) < 0.05f,
	      "the slides move their own drone and no other");
	// PLAY off, and the jack
	set(Piob::PLAY_PARAM, 0.f);
	run(3.f);
	count();
	run(0.5f);
	check(level(Piob::L_OUTPUT) < 1e-3f, "PLAY off: it runs down to silence");
	plug(Piob::PLAY_INPUT, 10.f);
	run(3.f);
	count();
	run(0.5f);
	check(level(Piob::CHANTER_OUTPUT) > 1.f, "a gate at PLAY blows as the button does");
	plug(Piob::PLAY_INPUT, 0.f);

	// ---- GRACE and ACCENT at their jacks
	fresh();
	set(Piob::PLAY_PARAM, 1.f);
	run(4.f);
	plug(Piob::GRACE_INPUT, 10.f);
	run(0.01f);
	check(m->controls.grace == 1.f, "10 V at GRACE takes the knob to the top");
	plug(Piob::GRACE_INPUT, 2.f); // a little over a half in all
	plug(Piob::ACCENT_INPUT, 10.f);
	note(4, 0.3f, 0.1f);
	const int accented = m->out.ornament;
	plug(Piob::ACCENT_INPUT, 0.f);
	note(2, 0.3f, 0.1f);
	check(accented == piob::DOUBLING && m->out.ornament == piob::GRACE_D, "with ACCENT high a note gets a doubling, and with it low a D gracenote");

	// ---- everything thrown about
	fresh();
	m->outputs[Piob::R_OUTPUT].channels = 1;
	finite = true;
	most = 0.f;
	for (int n = 0; n < 400; n++) {
		for (int p = 0; p < Piob::PARAMS_LEN; p++) {
			ParamQuantity* q = m->paramQuantities[p];
			set(p, q->getMinValue() + (q->getMaxValue() - q->getMinValue()) * random::uniform());
		}
		for (int i = 0; i < Piob::INPUTS_LEN; i++)
			plug(i, -12.f + 24.f * random::uniform());
		run(0.05f);
	}
	check(finite && most <= 10.f, string::f("every knob and jack thrown about: every output a number, none over 10 V (%.1f V)", most));

	// leave it as it came
	fresh();
	for (int o = 0; o < Piob::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelPiob = createModel<Piob, PiobWidget>("Piob");
