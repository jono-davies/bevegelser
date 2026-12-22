// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Hearm: four industrial drum voices. The sound is made in src/drum (no Rack
// code there); this file is the panel and the jacks.
#include "plugin.hpp"
#include "drum/Hearm.hpp"

using namespace hearm;

struct Hearm : Module {
	enum ParamId {
		ENUMS(TUNE_PARAM, NUM_VOICES), ENUMS(DECAY_PARAM, NUM_VOICES),
		ENUMS(A_PARAM, NUM_VOICES), ENUMS(B_PARAM, NUM_VOICES), ENUMS(C_PARAM, NUM_VOICES),
		ENUMS(DRIVE_PARAM, NUM_VOICES), ENUMS(RUST_PARAM, NUM_VOICES), ENUMS(LEVEL_PARAM, NUM_VOICES),
		ENUMS(HIT_PARAM, NUM_VOICES),
		OVERLOAD_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		ENUMS(TRIG_INPUT, NUM_VOICES), ENUMS(ACCENT_INPUT, NUM_VOICES),
		ENUMS(TUNE_INPUT, NUM_VOICES), ENUMS(DECAY_INPUT, NUM_VOICES), ENUMS(A_INPUT, NUM_VOICES),
		INPUTS_LEN
	};
	enum OutputId { ENUMS(VOICE_OUTPUT, NUM_VOICES), MIX_OUTPUT, OUTPUTS_LEN };
	enum LightId { ENUMS(HIT_LIGHT, NUM_VOICES), LIGHTS_LEN };

	struct DecayQuantity : ParamQuantity {
		int kind() { return paramId - DECAY_PARAM; }
		std::string getDisplayValueString() override {
			float s = decaySeconds(kind(), getValue());
			return s < 1.f ? string::f("%.0f", s * 1000.f) : string::f("%.2f", s);
		}
		std::string getUnit() override { return decaySeconds(kind(), getValue()) < 1.f ? " ms" : " s"; }
	};

	Voice voices[NUM_VOICES];
	dsp::SchmittTrigger triggers[NUM_VOICES];
	dsp::BooleanTrigger buttons[NUM_VOICES];
	int lightDivider = 0;

	Hearm() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		// What a new module sounds like: tune, decay, the three character controls, drive, rust.
		static const float rest[NUM_VOICES][7] = {
			{0.f, 0.45f, 0.50f, 0.35f, 0.15f, 0.25f, 0.00f},
			{0.f, 0.40f, 0.60f, 0.55f, 0.00f, 0.20f, 0.25f},
			{0.f, 0.25f, 0.60f, 0.75f, 0.30f, 0.00f, 0.20f},
			{0.f, 0.50f, 0.62f, 0.55f, 0.30f, 0.30f, 0.00f},
		};
		static const char* const what[NUM_VOICES][3] = {
			{"how far the pitch drops", "how long the drop takes", "sine to square"},
			{"drum body to noise", "where the noise sits", "splits the attack into bursts"},
			{"noise to a cluster of squares", "high-pass cutoff", "the filter's resonance"},
			{"the second oscillator's multiple", "how hard it bends the first", "ring modulation"},
		};
		for (int k = 0; k < NUM_VOICES; k++) {
			std::string name = voiceName(k);
			configParam(TUNE_PARAM + k, -2.f, 2.f, rest[k][0], name + " tune", " Hz", 2.f, baseHz(k));
			configParam<DecayQuantity>(DECAY_PARAM + k, 0.f, 1.f, rest[k][1], name + " decay");
			for (int c = 0; c < 3; c++) {
				ParamQuantity* q = configParam(A_PARAM + NUM_VOICES * c + k, 0.f, 1.f, rest[k][2 + c],
				                               name + " " + string::lowercase(controlName(k, c)), "%", 0.f, 100.f);
				q->description = what[k][c];
			}
			configParam(DRIVE_PARAM + k, 0.f, 1.f, rest[k][5], name + " drive", "%", 0.f, 100.f)->description = "A lopsided overdrive";
			configParam(RUST_PARAM + k, 0.f, 1.f, rest[k][6], name + " rust", "%", 0.f, 100.f)->description =
				"Holds the sound to a low sample rate and a few bits";
			configParam(LEVEL_PARAM + k, 0.f, 1.f, 0.8f, name + " level", "%", 0.f, 100.f);
			configButton(HIT_PARAM + k, "Hit the " + string::lowercase(name));
			configInput(TRIG_INPUT + k, name + " trigger");
			configInput(ACCENT_INPUT + k, name + " accent (0 to 10 V, read at each hit; full with nothing plugged in)");
			configInput(TUNE_INPUT + k, name + " tune CV (1 V/oct)");
			configInput(DECAY_INPUT + k, name + " decay CV (10 V = the whole knob)");
			configInput(A_INPUT + k, name + " " + string::lowercase(controlName(k, 0)) + " CV (10 V = the whole knob)");
			configOutput(VOICE_OUTPUT + k, name + " (plugging in takes it out of the mix)");
			voices[k].kind = k;
			voices[k].rng.seed(random::u32());
		}
		configParam(OVERLOAD_PARAM, 0.f, 1.f, 0.f, "Overload", "%", 0.f, 100.f)->description = "Overdrives the whole mix";
		configOutput(MIX_OUTPUT, "Mix of every voice whose own output is not in use");
	}

	void onReset() override {
		for (int k = 0; k < NUM_VOICES; k++)
			voices[k].reset();
	}

	Settings settings(int k) {
		Settings s;
		s.tune = params[TUNE_PARAM + k].getValue() + inputs[TUNE_INPUT + k].getVoltage();
		s.decay = clamp(params[DECAY_PARAM + k].getValue() + inputs[DECAY_INPUT + k].getVoltage() * 0.1f, 0.f, 1.f);
		s.a = clamp(params[A_PARAM + k].getValue() + inputs[A_INPUT + k].getVoltage() * 0.1f, 0.f, 1.f);
		s.b = params[B_PARAM + k].getValue();
		s.c = params[C_PARAM + k].getValue();
		s.drive = params[DRIVE_PARAM + k].getValue();
		s.rust = params[RUST_PARAM + k].getValue();
		s.level = params[LEVEL_PARAM + k].getValue();
		return s;
	}

	void process(const ProcessArgs& args) override {
		float mix = 0.f;
		for (int k = 0; k < NUM_VOICES; k++) {
			Settings s = settings(k);
			bool hit = triggers[k].process(inputs[TRIG_INPUT + k].getVoltage(), 0.1f, 1.f);
			bool pressed = buttons[k].process(params[HIT_PARAM + k].getValue() > 0.5f);
			if (hit || pressed) {
				float accent = 1.f;
				if (inputs[ACCENT_INPUT + k].isConnected())
					accent = clamp(inputs[ACCENT_INPUT + k].getVoltage() * 0.1f, 0.f, 1.f);
				voices[k].trigger(accent, s);
			}
			float v = voices[k].process(s, args.sampleRate);
			outputs[VOICE_OUTPUT + k].setVoltage(v);
			if (!outputs[VOICE_OUTPUT + k].isConnected())
				mix += v;
		}
		outputs[MIX_OUTPUT].setVoltage(overload(mix, params[OVERLOAD_PARAM].getValue()));

		if (++lightDivider >= 64) {
			lightDivider = 0;
			for (int k = 0; k < NUM_VOICES; k++)
				lights[HIT_LIGHT + k].setBrightnessSmooth(voices[k].env * voices[k].accent, 64.f * args.sampleTime);
		}
	}
};

// ---------------------------------------------------------------- widget

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TABloodLight : TBase {
	TABloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 420 by 380). Each voice is a
// column 84 wide; the mix has the narrow column at the right.
const float COLUMN_X = 14.f, COLUMN_W = 84.f;
const float KNOB_DX[2] = {24.f, 60.f};
const float JACK_DX[3] = {15.f, 42.f, 69.f};
const float NAME_Y = 46.f;
const float KNOB_Y[4] = {77.f, 115.f, 153.f, 191.f};
const float ROW_TRIG = 241.f, ROW_CV = 283.f, ROW_IO = 349.f;
const float MIX_X = 378.f;

float columnX(int k) { return COLUMN_X + COLUMN_W * k; }

std::string upper(std::string s) {
	for (char& c : s)
		c = (char) std::toupper((unsigned char) c);
	return s;
}

struct HearmLabels : TransparentWidget {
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
				const float w = 42.f, h = w * ih / iw;
				const float x = MIX_X - w / 2.f, y = 258.f - h / 2.f;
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
		float end = nvgText(vg, 16.f, 21.f, "HEARM", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 8.f, 21.f, "DRUMS", NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, 406.f, 21.f, "RASKELD MODULAR", NULL);

		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		for (int k = 0; k < NUM_VOICES; k++) {
			const float x = columnX(k);
			// the voice's name, over its column
			nvgFillColor(vg, bone);
			nvgFontSize(vg, 8.5f);
			nvgTextLetterSpacing(vg, 4.f);
			nvgText(vg, x + COLUMN_W / 2.f + 2.f, NAME_Y, upper(voiceName(k)).c_str(), NULL);

			nvgFontSize(vg, 6.4f);
			nvgTextLetterSpacing(vg, 1.5f);
			const std::string knobs[8] = {"TUNE", "DECAY", upper(controlName(k, 0)), upper(controlName(k, 1)),
			                              upper(controlName(k, 2)), "DRIVE", "RUST", "LEVEL"};
			for (int i = 0; i < 8; i++)
				nvgText(vg, x + KNOB_DX[i % 2] + 0.75f, KNOB_Y[i / 2] - 17.f, knobs[i].c_str(), NULL);

			// the jacks sit closer together, so their names are smaller
			nvgFontSize(vg, 5.8f);
			nvgTextLetterSpacing(vg, 1.f);
			const std::string top[3] = {"TRIG", "HIT", "ACC"};
			const std::string cv[3] = {"TUNE", "DECAY", upper(controlName(k, 0))};
			for (int i = 0; i < 3; i++) {
				nvgFillColor(vg, i == 1 ? ash : bone);
				nvgText(vg, x + JACK_DX[i] + 0.5f, ROW_TRIG - 17.5f, top[i].c_str(), NULL);
				nvgFillColor(vg, bone);
				nvgText(vg, x + JACK_DX[i] + 0.5f, ROW_CV - 17.5f, cv[i].c_str(), NULL);
			}
			// the output, on its bone plate
			nvgFontSize(vg, 6.4f);
			nvgFillColor(vg, ink);
			nvgText(vg, x + COLUMN_W / 2.f + 0.5f, ROW_IO - 17.5f, "OUT", NULL);
		}

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 8.5f);
		nvgTextLetterSpacing(vg, 4.f);
		nvgText(vg, MIX_X + 2.f, NAME_Y, "MIX", NULL);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgText(vg, MIX_X + 0.75f, KNOB_Y[0] - 17.f, "OVERLOAD", NULL);
		nvgFillColor(vg, ink);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, MIX_X + 0.5f, ROW_IO - 17.5f, "MIX", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct HearmWidget : ModuleWidget {
	HearmWidget(Hearm* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Hearm.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		HearmLabels* labels = new HearmLabels;
		labels->box.size = box.size;
		addChild(labels);

		static const int knobs[8] = {Hearm::TUNE_PARAM, Hearm::DECAY_PARAM, Hearm::A_PARAM, Hearm::B_PARAM,
		                             Hearm::C_PARAM, Hearm::DRIVE_PARAM, Hearm::RUST_PARAM, Hearm::LEVEL_PARAM};
		for (int k = 0; k < NUM_VOICES; k++) {
			const float x = columnX(k);
			for (int i = 0; i < 8; i++)
				addParam(createParamCentered<RoundSmallBlackKnob>(Vec(x + KNOB_DX[i % 2], KNOB_Y[i / 2]), module, knobs[i] + k));
			addInput(createInputCentered<PJ301MPort>(Vec(x + JACK_DX[0], ROW_TRIG), module, Hearm::TRIG_INPUT + k));
			addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TABloodLight<>>>>(
				Vec(x + JACK_DX[1], ROW_TRIG), module, Hearm::HIT_PARAM + k, Hearm::HIT_LIGHT + k));
			addInput(createInputCentered<PJ301MPort>(Vec(x + JACK_DX[2], ROW_TRIG), module, Hearm::ACCENT_INPUT + k));
			addInput(createInputCentered<PJ301MPort>(Vec(x + JACK_DX[0], ROW_CV), module, Hearm::TUNE_INPUT + k));
			addInput(createInputCentered<PJ301MPort>(Vec(x + JACK_DX[1], ROW_CV), module, Hearm::DECAY_INPUT + k));
			addInput(createInputCentered<PJ301MPort>(Vec(x + JACK_DX[2], ROW_CV), module, Hearm::A_INPUT + k));
			addOutput(createOutputCentered<PJ301MPort>(Vec(x + COLUMN_W / 2.f, ROW_IO), module, Hearm::VOICE_OUTPUT + k));
		}
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(MIX_X, KNOB_Y[0]), module, Hearm::OVERLOAD_PARAM));
		addOutput(createOutputCentered<PJ301MPort>(Vec(MIX_X, ROW_IO), module, Hearm::MIX_OUTPUT));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: Rack does not run process() without an audio
	// device, so drive it directly and log what came out, to
	// hearm-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Hearm* m = dynamic_cast<Hearm*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("hearm-selftest.log").c_str(), "w");
		if (!log)
			return;
		int checks = 0, failures = 0;
		auto check = [&](bool ok, const std::string& what) {
			checks++;
			if (!ok)
				failures++;
			std::fprintf(log, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
		};
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		args.frame = 0;
		float peak[NUM_VOICES + 1];
		bool finite = true;
		// Runs the module, noting the loudest each output got.
		auto run = [&](int samples) {
			for (int o = 0; o <= NUM_VOICES; o++)
				peak[o] = 0.f;
			for (int i = 0; i < samples; i++) {
				m->process(args);
				args.frame++;
				for (int o = 0; o <= NUM_VOICES; o++) {
					float v = m->outputs[o].getVoltage();
					finite = finite && std::isfinite(v);
					peak[o] = std::max(peak[o], std::fabs(v));
				}
			}
		};
		// A trigger pulse into one voice, then `samples` of its sound.
		auto pulse = [&](int k, int samples) {
			m->inputs[Hearm::TRIG_INPUT + k].channels = 1;
			m->inputs[Hearm::TRIG_INPUT + k].setVoltage(0.f);
			run(8);
			m->inputs[Hearm::TRIG_INPUT + k].setVoltage(10.f);
			run(48);
			float early[NUM_VOICES + 1];
			for (int o = 0; o <= NUM_VOICES; o++)
				early[o] = peak[o];
			m->inputs[Hearm::TRIG_INPUT + k].setVoltage(0.f);
			run(samples);
			for (int o = 0; o <= NUM_VOICES; o++)
				peak[o] = std::max(peak[o], early[o]);
		};
		auto silence = [&]() {
			m->onReset();
			run(64);
		};

		silence();
		check(peak[NUM_VOICES] == 0.f, "in Rack, nothing sounds until something is hit");
		for (int k = 0; k < NUM_VOICES; k++) {
			std::string name = voiceName(k);
			silence();
			pulse(k, 4800);
			bool alone = true;
			for (int o = 0; o < NUM_VOICES; o++)
				alone = alone && (o == k || peak[o] == 0.f);
			check(peak[k] > 1.5f && peak[k] < 8.f, string::f("%s: a trigger sounds it (peak %.2f V)", name.c_str(), peak[k]));
			check(alone, name + ": and no other voice");
			check(peak[NUM_VOICES] > 1.5f, string::f("%s: it reaches the mix (peak %.2f V)", name.c_str(), peak[NUM_VOICES]));
			float full = peak[k];

			silence();
			m->inputs[Hearm::ACCENT_INPUT + k].channels = 1;
			m->inputs[Hearm::ACCENT_INPUT + k].setVoltage(3.f);
			pulse(k, 4800);
			check(peak[k] < 0.6f * full && peak[k] > 0.05f * full, string::f("%s: 3 V on ACC is a softer hit (peak %.2f V)", name.c_str(), peak[k]));
			m->inputs[Hearm::ACCENT_INPUT + k].setVoltage(0.f);
			m->inputs[Hearm::ACCENT_INPUT + k].channels = 0;

			silence();
			m->outputs[Hearm::VOICE_OUTPUT + k].channels = 1;
			pulse(k, 4800);
			check(peak[k] > 1.5f && peak[NUM_VOICES] == 0.f, name + ": with its own output in use it leaves the mix");
			m->outputs[Hearm::VOICE_OUTPUT + k].channels = 0;

			silence();
			m->params[Hearm::HIT_PARAM + k].setValue(1.f);
			run(4800);
			m->params[Hearm::HIT_PARAM + k].setValue(0.f);
			check(peak[k] > 1.5f, name + ": the HIT button sounds it");
		}

		// Decay CV: the kick is still going after half a second with 10 V in, and long gone with -10 V.
		silence();
		m->inputs[Hearm::DECAY_INPUT + KICK].channels = 1;
		m->inputs[Hearm::DECAY_INPUT + KICK].setVoltage(10.f);
		pulse(KICK, 24000);
		run(480);
		float longTail = peak[KICK];
		silence();
		m->inputs[Hearm::DECAY_INPUT + KICK].setVoltage(-10.f);
		pulse(KICK, 24000);
		run(480);
		check(longTail > 0.3f && peak[KICK] == 0.f, string::f("kick: DECAY CV lengthens and shortens it (%.2f V left after half a second at 10 V)", longTail));
		m->inputs[Hearm::DECAY_INPUT + KICK].setVoltage(0.f);
		m->inputs[Hearm::DECAY_INPUT + KICK].channels = 0;

		// Overload on the mix.
		silence();
		m->params[Hearm::LEVEL_PARAM + HAT].setValue(0.3f);
		pulse(HAT, 2400);
		float quiet = peak[NUM_VOICES];
		silence();
		m->params[Hearm::OVERLOAD_PARAM].setValue(1.f);
		pulse(HAT, 2400);
		check(peak[NUM_VOICES] > 2.f * quiet && peak[NUM_VOICES] <= 10.f, string::f("OVERLOAD lifts a quiet mix (%.2f V to %.2f V)", quiet, peak[NUM_VOICES]));
		m->params[Hearm::OVERLOAD_PARAM].setValue(0.f);
		m->params[Hearm::LEVEL_PARAM + HAT].setValue(0.8f);

		// Everything at once, flat out.
		silence();
		for (int k = 0; k < NUM_VOICES; k++) {
			m->params[Hearm::LEVEL_PARAM + k].setValue(1.f);
			m->params[Hearm::DRIVE_PARAM + k].setValue(1.f);
			m->inputs[Hearm::TRIG_INPUT + k].channels = 1;
			m->inputs[Hearm::TRIG_INPUT + k].setVoltage(10.f);
		}
		run(9600);
		check(peak[NUM_VOICES] <= 10.f && peak[NUM_VOICES] > 7.f, string::f("every voice at once, flat out, stays within 10 V on the mix (%.2f V)", peak[NUM_VOICES]));
		check(finite, "nothing ever came out that was not a number");
		for (int k = 0; k < NUM_VOICES; k++) {
			m->inputs[Hearm::TRIG_INPUT + k].setVoltage(0.f);
			m->inputs[Hearm::TRIG_INPUT + k].channels = 0;
			m->paramQuantities[Hearm::LEVEL_PARAM + k]->reset();
			m->paramQuantities[Hearm::DRIVE_PARAM + k]->reset();
		}
		silence();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelHearm = createModel<Hearm, HearmWidget>("Hearm");
