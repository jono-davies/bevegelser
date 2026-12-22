// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Guthan: a polyphonic voice. The sound is made in src/voice (no Rack code
// there); this file is the panel, the jacks and the polyphony.
#include "plugin.hpp"
#include "voice/Guthan.hpp"

using namespace guthan;

struct Guthan : Module {
	enum ParamId {
		TUNE_PARAM, SCALE_PARAM, ROOT_PARAM, NOISE_COLOUR_PARAM,
		WT_MODE_PARAM, WT_PITCH_PARAM, POSITION_PARAM, DECAY_PARAM,
		CUTOFF_PARAM, RES_PARAM,
		LFO1_PARAM, LFO2_PARAM, LFO3_PARAM, SYNC_PARAM,
		NOISE_LEVEL_PARAM, ATTACK_PARAM, DRIVE_PARAM, SPREAD_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT_INPUT, TRIG_INPUT, CLOCK_INPUT,
		TUNE_INPUT, POSITION_INPUT, CUTOFF_INPUT, RES_INPUT, DECAY_INPUT, DRIVE_INPUT, ATTACK_INPUT,
		INPUTS_LEN
	};
	enum OutputId { OUT_OUTPUT, RIGHT_OUTPUT, OUTPUTS_LEN }; // OUT_OUTPUT is left, or mono
	enum LightId { LFO1_LIGHT, LFO2_LIGHT, LFO3_LIGHT, GATE_LIGHT, LIGHTS_LEN };

	// WT PITCH means a pitch in Fixed mode and a multiple in Ratio mode.
	static float wtFixedVolts(float knob) { return -3.f + 5.f * knob; } // C1 to C6
	static float wtRatio(float knob) { return 1.f + 7.f * knob; }       // 1x to 8x

	struct WtPitchQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			if (!module)
				return "";
			if (module->params[WT_MODE_PARAM].getValue() > 0.5f)
				return string::f("%.2f", wtRatio(getValue()));
			return string::f("%.1f", FREQ_C4 * std::pow(2.f, wtFixedVolts(getValue())));
		}
		std::string getUnit() override {
			return module && module->params[WT_MODE_PARAM].getValue() > 0.5f ? " x the master" : " Hz";
		}
		void setDisplayValueString(std::string s) override {
			if (!module)
				return;
			float v = std::atof(s.c_str());
			if (!(v > 0.f))
				return;
			if (module->params[WT_MODE_PARAM].getValue() > 0.5f)
				setValue((v - 1.f) / 7.f);
			else
				setValue((std::log2(v / FREQ_C4) + 3.f) / 5.f);
		}
	};

	Voice voices[16];
	Lfos lfos;
	dsp::SchmittTrigger triggers[16];
	int channels = 1;
	int lightDivider = 0;

	Guthan() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(TUNE_PARAM, -3.f, 3.f, -28.963f / 12.f, "Tune", " Hz", 2.f, FREQ_C4);
		std::vector<std::string> scales, notes, colours;
		for (int i = 0; i < NUM_SCALES; i++)
			scales.push_back(scaleName(i));
		for (int i = 0; i < 12; i++)
			notes.push_back(noteName(i));
		for (int i = 0; i < NUM_NOISE; i++)
			colours.push_back(noiseName(i));
		configSwitch(SCALE_PARAM, 0.f, NUM_SCALES - 1, SCALE_MINOR, "Scale", scales);
		configSwitch(ROOT_PARAM, 0.f, 11.f, 0.f, "Root", notes);
		configSwitch(NOISE_COLOUR_PARAM, 0.f, NUM_NOISE - 1, NOISE_BLACK, "Noise colour", colours);
		configParam(NOISE_LEVEL_PARAM, 0.f, 1.f, NOISE_LEVEL_DEFAULT, "Noise level", "%", 0.f, 100.f);
		configSwitch(WT_MODE_PARAM, 0.f, 1.f, 0.f, "Wavetable pitch", {"Fixed", "Ratio of the master"});
		configParam<WtPitchQuantity>(WT_PITCH_PARAM, 0.f, 1.f, 0.4f, "Wavetable pitch");
		configParam(POSITION_PARAM, 0.f, 1.f, 0.5941f, "Wavetable position", "%", 0.f, 100.f);
		configParam(ATTACK_PARAM, 0.f, 1.f, ATTACK_DEFAULT, "Gate attack", " ms", 1000.f, 1.f);
		configParam(DECAY_PARAM, 0.f, 1.f, 0.3593f, "Gate decay", "%", 0.f, 100.f);
		configParam(CUTOFF_PARAM, std::log2(20.f / FREQ_C4), std::log2(20000.f / FREQ_C4), 0.775f, "Filter cutoff", " Hz", 2.f, FREQ_C4);
		configParam(DRIVE_PARAM, 0.f, 1.f, DRIVE_REST, "Filter drive", "%", 0.f, 100.f);
		configParam(RES_PARAM, 0.f, 1.f, 0.2766f, "Filter resonance", "%", 0.f, 100.f);
		configSwitch(LFO1_PARAM, 0.f, 3.f, 2.f, "Wavetable position LFO", {"Off", "Slow", "Medium", "Fast"});
		configSwitch(LFO2_PARAM, 0.f, 3.f, 2.f, "Filter cutoff LFO", {"Off", "Slow", "Medium", "Fast"});
		configSwitch(LFO3_PARAM, 0.f, 3.f, 2.f, "Filter drive LFO", {"Off", "Slow", "Medium", "Fast"});
		configSwitch(SYNC_PARAM, 0.f, 1.f, 0.f, "LFO rates", {"Free", "Synced to CLOCK"});
		for (int id : {SCALE_PARAM, ROOT_PARAM, NOISE_COLOUR_PARAM, LFO1_PARAM, LFO2_PARAM, LFO3_PARAM})
			paramQuantities[id]->snapEnabled = true;

		configInput(VOCT_INPUT, "1 V/oct pitch (polyphonic)");
		configInput(TRIG_INPUT, "Trigger: pings the gate. With nothing plugged in the gate stands open");
		configInput(CLOCK_INPUT, "Clock for the LFOs, when SYNC is on");
		configInput(TUNE_INPUT, "Tune CV (1 V/oct, not quantised)");
		configInput(POSITION_INPUT, "Wavetable position CV (10 V = the whole table)");
		configInput(CUTOFF_INPUT, "Filter cutoff CV (1 V per octave)");
		configInput(RES_INPUT, "Filter resonance CV (10 V = full)");
		configInput(DECAY_INPUT, "Gate decay CV (10 V = full)");
		configInput(DRIVE_INPUT, "Filter drive CV (10 V = full drive)");
		configInput(ATTACK_INPUT, "Gate attack CV (10 V = full)");
		configParam(SPREAD_PARAM, 0.f, 1.f, 0.5f, "Stereo spread (when both outputs are used)", "%", 0.f, 100.f);
		configOutput(OUT_OUTPUT, "Left, or mono when R is not used (polyphonic)");
		configOutput(RIGHT_OUTPUT, "Right (polyphonic)");

		for (int c = 0; c < 16; c++) {
			voices[c].noise.rng.seed(random::u32());
			voices[c].noiseRight.rng.seed(random::u32());
		}
	}

	void onReset() override {
		for (int c = 0; c < 16; c++)
			voices[c].reset();
		lfos.reset();
	}

	void process(const ProcessArgs& args) override {
		channels = std::max(1, inputs[VOCT_INPUT].getChannels());

		int speed[NUM_LFOS];
		for (int i = 0; i < NUM_LFOS; i++)
			speed[i] = (int) std::round(params[LFO1_PARAM + i].getValue()) - 1; // 0 on the knob is off
		lfos.process(args.sampleTime, speed, params[SYNC_PARAM].getValue() > 0.5f, inputs[CLOCK_INPUT].isConnected(),
		             inputs[CLOCK_INPUT].getVoltage());

		int scale = (int) std::round(params[SCALE_PARAM].getValue());
		int root = (int) std::round(params[ROOT_PARAM].getValue());
		float tune = params[TUNE_PARAM].getValue();
		bool ratio = params[WT_MODE_PARAM].getValue() > 0.5f;
		float wtKnob = params[WT_PITCH_PARAM].getValue();
		float position = params[POSITION_PARAM].getValue() + LFO1_POSITION_DEPTH * lfos.value[0];
		float cutoff = params[CUTOFF_PARAM].getValue() + LFO2_CUTOFF_DEPTH * lfos.value[1];
		float drive = params[DRIVE_PARAM].getValue() + LFO3_DRIVE_DEPTH * lfos.value[2];
		float res = params[RES_PARAM].getValue();
		float decay = params[DECAY_PARAM].getValue();
		bool trigConnected = inputs[TRIG_INPUT].isConnected();
		// Stereo only when both outputs are used; either one alone carries the mono voice.
		bool stereo = outputs[OUT_OUTPUT].isConnected() && outputs[RIGHT_OUTPUT].isConnected();
		float spread = params[SPREAD_PARAM].getValue();

		VoiceInput in;
		in.wtRatio = ratio;
		in.wtPitch = wtFixedVolts(wtKnob);
		in.wtRatioValue = wtRatio(wtKnob);
		in.noise = (int) std::round(params[NOISE_COLOUR_PARAM].getValue());
		in.noiseLevel = params[NOISE_LEVEL_PARAM].getValue();
		in.gateOpen = !trigConnected;
		float attack = params[ATTACK_PARAM].getValue();
		float loudest = 0.f;
		for (int c = 0; c < channels; c++) {
			in.pitch = quantise(inputs[VOCT_INPUT].getVoltage(c), scale, root) + tune + inputs[TUNE_INPUT].getPolyVoltage(c);
			in.position = clamp(position + inputs[POSITION_INPUT].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			in.cutoff = cutoff + inputs[CUTOFF_INPUT].getPolyVoltage(c);
			in.resonance = clamp(res + inputs[RES_INPUT].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			in.drive = clamp(drive + inputs[DRIVE_INPUT].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			in.attack = clamp(attack + inputs[ATTACK_INPUT].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			in.decay = clamp(decay + inputs[DECAY_INPUT].getPolyVoltage(c) * 0.1f, 0.f, 1.f);
			if (trigConnected && triggers[c].process(inputs[TRIG_INPUT].getPolyVoltage(c), 0.1f, 1.f))
				voices[c].ping();
			if (stereo) {
				// Several voices fan out across the field, the first on the left.
				float pan = channels > 1 ? 0.6f * spread * (2.f * c / (channels - 1) - 1.f) : 0.f;
				float left = 0.f, right = 0.f;
				voices[c].processStereo(in, args.sampleRate, spread, pan, left, right);
				outputs[OUT_OUTPUT].setVoltage(left, c);
				outputs[RIGHT_OUTPUT].setVoltage(right, c);
			}
			else {
				float v = voices[c].process(in, args.sampleRate);
				outputs[OUT_OUTPUT].setVoltage(v, c);
				outputs[RIGHT_OUTPUT].setVoltage(v, c);
			}
			loudest = std::max(loudest, voices[c].env);
		}
		outputs[OUT_OUTPUT].setChannels(channels);
		outputs[RIGHT_OUTPUT].setChannels(channels);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			for (int i = 0; i < NUM_LFOS; i++)
				lights[LFO1_LIGHT + i].setBrightness(lfos.value[i]);
			lights[GATE_LIGHT].setBrightness(trigConnected ? loudest : 0.f);
		}
	}
};

// ---------------------------------------------------------------- widget

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TGBoneLight : TBase {
	TGBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TGBloodLight : TBase {
	TGBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 270 by 380).
const float COL[5] = {35.f, 85.f, 135.f, 185.f, 235.f};
const float BIG[3] = {55.f, 135.f, 215.f};
// Each divider line has the next row's names 12 px below it (to their baseline).
const float ROW_A = 65.f, ROW_B = 116.f, ROW_C = 186.f, ROW_D = 245.f, ROW_CV = 304.f, ROW_IO = 350.f;
const float CVJACK[7] = {27.f, 63.f, 99.f, 135.f, 171.f, 207.f, 243.f};
const float LOGO_X = 147.f, OUT_L_X = 203.f, OUT_R_X = 243.f;
const float FIGURE_STRENGTH = 0.10f; // how visible the background figure is, 0 to 1

std::string upper(std::string s) {
	for (char& c : s)
		c = (char) std::toupper((unsigned char) c);
	return s;
}

struct GuthanLabels : TransparentWidget {
	Guthan* module = NULL;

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

// The linoprint behind everything, pale on the black and very faint.
		std::shared_ptr<window::Image> figure = APP->window->loadImage(asset::plugin(pluginInstance, "res/guthan-figure.png"));
		if (figure && figure->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, figure->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 262.f, h = w * ih / iw;
				const float x = (box.size.x - w) / 2.f, y = 36.f + (336.f - h) / 2.f;
				nvgBeginPath(vg);
				nvgRect(vg, x, y, w, h);
				nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, figure->handle, FIGURE_STRENGTH));
				nvgFill(vg);
			}
		}

				std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 44.f, h = w * ih / iw;
				const float x = LOGO_X - w / 2.f, y = ROW_IO - 2.f - h / 2.f;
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
		nvgText(vg, 16.f, 21.f, "GUTHAN", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, 256.f, 21.f, "RASKELD MODULAR", NULL);

		// names, above each control
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const struct { float x, y; const char* text; } names[] = {
			{COL[0], ROW_A - 23.f, "TUNE"}, {COL[1], ROW_A - 23.f, "POSITION"}, {COL[2], ROW_A - 23.f, "NOISE"}, {COL[3], ROW_A - 23.f, "ATTACK"}, {COL[4], ROW_A - 23.f, "DECAY"},
			{COL[0], ROW_B - 23.f, "SCALE"}, {COL[1], ROW_B - 23.f, "ROOT"}, {COL[2], ROW_B - 23.f, "WT MODE"}, {COL[3], ROW_B - 23.f, "WT PITCH"}, {COL[4], ROW_B - 23.f, "COLOUR"},
			{BIG[0], ROW_C - 26.f, "CUTOFF"}, {BIG[1], ROW_C - 26.f, "RESONANCE"}, {BIG[2], ROW_C - 26.f, "DRIVE"},
			{COL[0], ROW_D - 21.f, "WAVE LFO"}, {COL[1], ROW_D - 21.f, "CUT LFO"}, {COL[2], ROW_D - 21.f, "DRV LFO"}, {COL[3], ROW_D - 21.f, "LFO SYNC"}, {COL[4], ROW_D - 21.f, "SPREAD"},
			{CVJACK[0], ROW_CV - 18.f, "TUNE"}, {CVJACK[1], ROW_CV - 18.f, "POS"}, {CVJACK[2], ROW_CV - 18.f, "CUT"}, {CVJACK[3], ROW_CV - 18.f, "DRIVE"}, {CVJACK[4], ROW_CV - 18.f, "RES"}, {CVJACK[5], ROW_CV - 18.f, "ATTACK"}, {CVJACK[6], ROW_CV - 18.f, "DECAY"},
			{CVJACK[0], ROW_IO - 17.5f, "V/OCT"}, {CVJACK[1], ROW_IO - 17.5f, "TRIG"}, {CVJACK[2], ROW_IO - 17.5f, "CLOCK"},
		};
		for (const auto& n : names)
			nvgText(vg, n.x, n.y, n.text, NULL);
		nvgFillColor(vg, ink);
		// The outputs, on their bone plate. Letter spacing trails each letter,
		// so half of it is added back to sit the words centrally over the jacks.
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, OUT_L_X + 0.5f, ROW_IO - 17.5f, "L / MONO", NULL);
		nvgText(vg, OUT_R_X + 0.5f, ROW_IO - 17.5f, "R", NULL);
		nvgTextLetterSpacing(vg, 1.5f);

		// what the stepped controls are set to, underneath them
		int scale = SCALE_MINOR, root = 0, noise = NOISE_BLACK, lfo[3] = {2, 2, 2};
		bool ratio = false, sync = false;
		float wt = 0.4f;
		if (module) {
			scale = (int) std::round(module->params[Guthan::SCALE_PARAM].getValue());
			root = (int) std::round(module->params[Guthan::ROOT_PARAM].getValue());
			noise = (int) std::round(module->params[Guthan::NOISE_COLOUR_PARAM].getValue());
			ratio = module->params[Guthan::WT_MODE_PARAM].getValue() > 0.5f;
			sync = module->params[Guthan::SYNC_PARAM].getValue() > 0.5f;
			wt = module->params[Guthan::WT_PITCH_PARAM].getValue();
			for (int i = 0; i < 3; i++)
				lfo[i] = (int) std::round(module->params[Guthan::LFO1_PARAM + i].getValue());
		}
		static const char* const shortScale[NUM_SCALES] = {"OFF", "CHROMATIC", "MAJOR", "MINOR", "HARM MIN", "DORIAN", "PHRYGIAN", "MAJ PENT", "MIN PENT"};
		std::string wtText;
		if (ratio)
			wtText = string::f("x %.2f", Guthan::wtRatio(wt));
		else {
			float semis = Guthan::wtFixedVolts(wt) * 12.f;
			int note = (int) std::floor(semis + 0.5f);
			wtText = string::f("%s%d", noteName(note), 4 + (int) std::floor(note / 12.f));
		}
		static const char* const speeds[4] = {"OFF", "SLOW", "MED", "FAST"};
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgText(vg, COL[0], ROW_B + 25.f, shortScale[clamp(scale, 0, NUM_SCALES - 1)], NULL);
		nvgText(vg, COL[1], ROW_B + 25.f, noteName(root), NULL);
		nvgText(vg, COL[4], ROW_B + 25.f, upper(noiseName(noise)).c_str(), NULL);
		nvgText(vg, COL[2], ROW_B + 25.f, ratio ? "RATIO" : "FIXED", NULL);
		nvgText(vg, COL[3], ROW_B + 25.f, wtText.c_str(), NULL);
		for (int i = 0; i < 3; i++)
			nvgText(vg, COL[i] + 4.f, ROW_D + 22.f, speeds[clamp(lfo[i], 0, 3)], NULL);
		nvgText(vg, COL[3], ROW_D + 22.f, sync ? "CLOCK" : "FREE", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct GuthanWidget : ModuleWidget {
	GuthanWidget(Guthan* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Guthan.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		GuthanLabels* labels = new GuthanLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		static const int rowA[5] = {Guthan::TUNE_PARAM, Guthan::POSITION_PARAM, Guthan::NOISE_LEVEL_PARAM, Guthan::ATTACK_PARAM, Guthan::DECAY_PARAM};
		for (int i = 0; i < 5; i++)
			addParam(createParamCentered<RoundBlackKnob>(Vec(COL[i], ROW_A), module, rowA[i]));
		// The second row's controls all show their setting in words underneath.
		addParam(createParamCentered<RoundBlackKnob>(Vec(COL[0], ROW_B), module, Guthan::SCALE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(COL[1], ROW_B), module, Guthan::ROOT_PARAM));
		addParam(createParamCentered<CKSS>(Vec(COL[2], ROW_B), module, Guthan::WT_MODE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(COL[3], ROW_B), module, Guthan::WT_PITCH_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(COL[4], ROW_B), module, Guthan::NOISE_COLOUR_PARAM));
		static const int rowC[3] = {Guthan::CUTOFF_PARAM, Guthan::RES_PARAM, Guthan::DRIVE_PARAM};
		for (int i = 0; i < 3; i++)
			addParam(createParamCentered<RoundLargeBlackKnob>(Vec(BIG[i], ROW_C), module, rowC[i]));

		for (int i = 0; i < 3; i++) {
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(COL[i], ROW_D), module, Guthan::LFO1_PARAM + i));
			addChild(createLightCentered<SmallLight<TGBoneLight<>>>(Vec(COL[i] - 14.f, ROW_D + 20.f), module, Guthan::LFO1_LIGHT + i));
		}
		addParam(createParamCentered<CKSS>(Vec(COL[3], ROW_D), module, Guthan::SYNC_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(COL[4], ROW_D), module, Guthan::SPREAD_PARAM));

		static const int cv[7] = {Guthan::TUNE_INPUT, Guthan::POSITION_INPUT, Guthan::CUTOFF_INPUT, Guthan::DRIVE_INPUT, Guthan::RES_INPUT, Guthan::ATTACK_INPUT, Guthan::DECAY_INPUT};
		for (int i = 0; i < 7; i++)
			addInput(createInputCentered<PJ301MPort>(Vec(CVJACK[i], ROW_CV), module, cv[i]));
		addInput(createInputCentered<PJ301MPort>(Vec(CVJACK[0], ROW_IO), module, Guthan::VOCT_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(CVJACK[1], ROW_IO), module, Guthan::TRIG_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(CVJACK[2], ROW_IO), module, Guthan::CLOCK_INPUT));
		addChild(createLightCentered<SmallLight<TGBloodLight<>>>(Vec(CVJACK[1] + 16.f, ROW_IO - 19.5f), module, Guthan::GATE_LIGHT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(OUT_L_X, ROW_IO), module, Guthan::OUT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(OUT_R_X, ROW_IO), module, Guthan::RIGHT_OUTPUT));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for Endebyrdnes: drive process() directly and log what came out, to
	// guthan-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Guthan* m = dynamic_cast<Guthan*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("guthan-selftest.log").c_str(), "w");
		if (!log)
			return;
		int checks = 0, failures = 0;
		auto check = [&](bool ok, const char* what) {
			checks++;
			if (!ok)
				failures++;
			std::fprintf(log, "%s  %s\n", ok ? "ok  " : "FAIL", what);
		};
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		args.frame = 0;
		auto level = [&](int samples, float* peak) {
			double sum = 0.0;
			float most = 0.f;
			bool finite = true;
			for (int i = 0; i < samples; i++) {
				m->process(args);
				args.frame++;
				float v = m->outputs[Guthan::OUT_OUTPUT].getVoltage(0);
				finite = finite && std::isfinite(v);
				sum += (double) v * v;
				most = std::max(most, std::fabs(v));
			}
			if (peak)
				*peak = most;
			return finite ? (float) std::sqrt(sum / samples) : -1.f;
		};
		float peak = 0.f;
		float drone = level(48000, &peak);
		check(drone > 0.3f && peak < 12.f, string::f("in Rack, with nothing in TRIG it drones (%.2f V RMS, peak %.1f V)", drone, peak).c_str());
		check(m->outputs[Guthan::RIGHT_OUTPUT].getVoltage(0) == m->outputs[Guthan::OUT_OUTPUT].getVoltage(0), "R carries the same as L when not in stereo");
		float before = m->params[Guthan::CUTOFF_PARAM].getValue();
		m->params[Guthan::CUTOFF_PARAM].setValue(-3.5f);
		for (int i = 0; i < 3; i++)
			m->params[Guthan::LFO1_PARAM + i].setValue(0.f);
		level(24000, NULL);
		float dark = level(24000, NULL);
		m->params[Guthan::CUTOFF_PARAM].setValue(5.f);
		level(24000, NULL);
		float bright = level(24000, NULL);
		check(bright > 1.5f * dark && dark >= 0.f, string::f("CUTOFF closed is quieter than open (%.2f against %.2f V RMS)", dark, bright).c_str());
		m->params[Guthan::NOISE_LEVEL_PARAM].setValue(0.f);
		m->inputs[Guthan::CUTOFF_INPUT].setVoltage(-12.f);
		level(24000, NULL);
		float shut = level(24000, NULL);
		check(shut < 0.25f * bright, string::f("the CUT input closes the filter (%.3f V RMS)", shut).c_str());
		m->inputs[Guthan::CUTOFF_INPUT].setVoltage(0.f);
		m->params[Guthan::CUTOFF_PARAM].setValue(before);
		m->params[Guthan::NOISE_LEVEL_PARAM].setValue(NOISE_LEVEL_DEFAULT);
		for (int i = 0; i < 3; i++)
			m->params[Guthan::LFO1_PARAM + i].setValue(2.f);
		m->onReset();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelGuthan = createModel<Guthan, GuthanWidget>("Guthan");
