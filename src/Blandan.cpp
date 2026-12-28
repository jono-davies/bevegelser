// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Blandan: a mixer of twenty-four strips on a worn desk. The mixing is in
// src/mixer/Blandan.cpp; this is the module and its panel.
#include "plugin.hpp"
#include "mixer/Blandan.hpp"
#include "StilkLink.hpp"
#include <cstring>

using namespace blandan;

struct Blandan : Module {
	// A strip's controls, in the order a scene keeps them (see SceneValue),
	// then the two a scene does not keep.
	enum StripParam { LEVEL, PAN, SEND_A, SEND_B, LOW_CUT, HIGH_CUT, DRIFT, WOW, HEAT, DIRT, MUTE, SOLO, STRIP_PARAMS };
	enum StripInput { IN_L, IN_R, VCA, CV, STRIP_INPUTS };
	enum StripLight { LEVEL_LIGHT, MUTE_LIGHT, SOLO_LIGHT, STRIP_LIGHTS };
	enum ParamId {
		WEAR_PARAM = STRIPS * STRIP_PARAMS, BLEED_PARAM, SAG_PARAM, RETURN_A_PARAM, RETURN_B_PARAM,
		SCENE_PARAM, STORE_PARAM, GLIDE_PARAM, DUCK_PARAM, OVERLOAD_PARAM, MASTER_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		WEAR_INPUT = STRIPS * STRIP_INPUTS, RETURN_A_L_INPUT, RETURN_A_R_INPUT, RETURN_B_L_INPUT, RETURN_B_R_INPUT, SCENE_INPUT,
		RETURN_A_CV_INPUT, RETURN_B_CV_INPUT, // added later, so at the end: patches made before keep their cables
		MASTER_CV_INPUT,
		INPUTS_LEN
	};
	enum OutputId { SEND_A_L_OUTPUT, SEND_A_R_OUTPUT, SEND_B_L_OUTPUT, SEND_B_R_OUTPUT, LEFT_OUTPUT, RIGHT_OUTPUT, OUTPUTS_LEN };
	enum LightId { STORE_LIGHT = STRIPS * STRIP_LIGHTS, LIGHTS_LEN };

	// What a strip's second CV jack can be pointed at.
	enum Target { T_PAN, T_SEND_A, T_SEND_B, T_LOW_CUT, T_HIGH_CUT, T_DRIFT, T_WOW, T_HEAT, T_DIRT, TARGETS };
	static const char* targetName(int t) {
		static const char* names[TARGETS] = {"Pan", "Send A", "Send B", "Low cut", "High cut", "Drift", "Wow", "Heat", "Dirt"};
		return names[t < 0 || t >= TARGETS ? 0 : t];
	}
	static const char* targetShort(int t) {
		static const char* names[TARGETS] = {"PAN", "SEND A", "SEND B", "LO CUT", "HI CUT", "DRIFT", "WOW", "HEAT", "DIRT"};
		return names[t < 0 || t >= TARGETS ? 0 : t];
	}
	static int stripParam(int strip, int kind) { return strip * STRIP_PARAMS + kind; }
	static int stripInput(int strip, int kind) { return strip * STRIP_INPUTS + kind; }
	static int stripLight(int strip, int kind) { return strip * STRIP_LIGHTS + kind; }
	// GLIDE, 0 to 1: at once, up to ten seconds.
	static float glideSeconds(float knob) { return 10.f * knob * knob; }

	struct LevelQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float gain = faderGain(getValue());
			if (gain <= 0.f)
				return "-inf";
			return string::f("%.1f", 20.f * std::log10(gain));
		}
		void setDisplayValueString(std::string s) override {
			float db = 0.f;
			if (std::sscanf(s.c_str(), "%f", &db) == 1)
				setValue(0.75f * std::pow(10.f, db / (20.f * 2.4094208f)));
			else if (!s.empty() && s[0] == '-')
				setValue(0.f);
		}
	};
	struct LowCutQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			return getValue() <= 0.f ? "off" : string::f("%.0f Hz", lowCutHz(getValue()));
		}
	};
	struct HighCutQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			return getValue() <= 0.f ? "off" : string::f("%.0f Hz", highCutHz(getValue()));
		}
	};
	struct GlideQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float s = glideSeconds(getValue());
			return s <= 0.f ? "at once" : string::f("%.2f s", s);
		}
	};

	Mixer mixer;
	Scenes scenes;
	Controls controls;
	Frame frame;
	int target[STRIPS];
	int duckKey = -1;
	bool preA = false, preB = false;
	int divider = 0, lightDivider = 0;
	uint32_t handed = 0;
	dsp::SchmittTrigger storeTrigger;
	float stored = 0.f;       // how long ago STORE was pressed, for its light
	int sceneShown = 0;       // the scene nearest to where the desk is
	bool sceneMoving = false;

	Blandan() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < STRIPS; i++) {
			std::string name = string::f("Strip %d ", i + 1);
			configParam<LevelQuantity>(stripParam(i, LEVEL), 0.f, 1.f, 0.75f, name + "level", " dB");
			configParam(stripParam(i, PAN), -1.f, 1.f, 0.f, name + "pan (balance, with both inputs in use)", "%", 0.f, 100.f);
			configParam(stripParam(i, SEND_A), 0.f, 1.f, 0.f, name + "send A", "%", 0.f, 100.f);
			configParam(stripParam(i, SEND_B), 0.f, 1.f, 0.f, name + "send B", "%", 0.f, 100.f);
			configParam<LowCutQuantity>(stripParam(i, LOW_CUT), 0.f, 1.f, 0.f, name + "low cut");
			configParam<HighCutQuantity>(stripParam(i, HIGH_CUT), 0.f, 1.f, 0.f, name + "high cut");
			configParam(stripParam(i, DRIFT), 0.f, 1.f, 0.f, name + "drift: its level and place wander", "%", 0.f, 100.f);
			configParam(stripParam(i, WOW), 0.f, 1.f, 0.f, name + "wow: its pitch wobbles as tape does", "%", 0.f, 100.f);
			configParam(stripParam(i, HEAT), 0.f, 1.f, 0.f, name + "heat: tape pushed hard, with its hiss", "%", 0.f, 100.f);
			configParam(stripParam(i, DIRT), 0.f, 1.f, 0.f, name + "dirt: scratchy controls and bad contacts", "%", 0.f, 100.f);
			configSwitch(stripParam(i, MUTE), 0.f, 1.f, 0.f, name + "mute", {"Off", "On"});
			configSwitch(stripParam(i, SOLO), 0.f, 1.f, 0.f, name + "solo", {"Off", "On"});
			configInput(stripInput(i, IN_L), name + "left (alone: the strip is mono)");
			configInput(stripInput(i, IN_R), name + "right");
			configInput(stripInput(i, VCA), name + "level CV (0 to 10 V)");
			configInput(stripInput(i, CV), name + "CV (right-click to point it at a control; 10 V = the whole knob)");
			configLight(stripLight(i, LEVEL_LIGHT), name + "level");
			target[i] = T_PAN;
		}
		configParam(WEAR_PARAM, 0.f, 1.f, 1.f, "Wear: how much of every strip's drift, wow, heat and dirt is let through", "%", 0.f, 100.f);
		configParam(BLEED_PARAM, 0.f, 1.f, 0.f, "Bleed: each strip leaks into its neighbours", "%", 0.f, 100.f);
		configParam(SAG_PARAM, 0.f, 1.f, 0.f, "Sag: the desk's supply gives way under a loud mix", "%", 0.f, 100.f);
		configParam(RETURN_A_PARAM, 0.f, 1.f, 1.f, "Return A level", "%", 0.f, 100.f);
		configParam(RETURN_B_PARAM, 0.f, 1.f, 1.f, "Return B level", "%", 0.f, 100.f);
		configParam(SCENE_PARAM, 1.f, (float) SCENES, 1.f, "Scene");
		paramQuantities[SCENE_PARAM]->snapEnabled = true;
		configButton(STORE_PARAM, "Store the mix on the desk as this scene");
		configParam<GlideQuantity>(GLIDE_PARAM, 0.f, 1.f, 0.3f, "Glide: how long the desk takes to move to a scene");
		configParam(DUCK_PARAM, 0.f, 1.f, 0.f, "Duck: the mix dips under the strip chosen in the menu", "%", 0.f, 100.f);
		configParam(OVERLOAD_PARAM, 0.f, 1.f, 0.f, "Overload", "%", 0.f, 100.f);
		configParam<LevelQuantity>(MASTER_PARAM, 0.f, 1.f, 0.75f, "Master level", " dB");
		configInput(WEAR_INPUT, "Wear CV (10 V = the whole knob)");
		configInput(RETURN_A_L_INPUT, "Return A left (alone: to both sides)");
		configInput(RETURN_A_R_INPUT, "Return A right");
		configInput(RETURN_B_L_INPUT, "Return B left (alone: to both sides)");
		configInput(RETURN_B_R_INPUT, "Return B right");
		configInput(SCENE_INPUT, "Scene CV (1 V a scene; between two, a mix between them)");
		configInput(RETURN_A_CV_INPUT, "Return A level CV (0 to 10 V; 0 V shuts it)");
		configInput(RETURN_B_CV_INPUT, "Return B level CV (0 to 10 V; 0 V shuts it)");
		configInput(MASTER_CV_INPUT, "Master level CV (0 to 10 V; 0 V shuts it)");
		configOutput(SEND_A_L_OUTPUT, "Send A left");
		configOutput(SEND_A_R_OUTPUT, "Send A right");
		configOutput(SEND_B_L_OUTPUT, "Send B left");
		configOutput(SEND_B_R_OUTPUT, "Send B right");
		configOutput(LEFT_OUTPUT, "Left");
		configOutput(RIGHT_OUTPUT, "Right");
		mixer.seed(random::u32());
		scenes.reset();
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override { mixer.setSampleRate(e.sampleRate); }

	void onReset() override {
		mixer.reset();
		scenes.reset();
		for (int i = 0; i < STRIPS; i++)
			target[i] = T_PAN;
		duckKey = -1;
		preA = preB = false;
		divider = 0;
	}

	// The mix on the desk: what a scene keeps, read from the controls.
	Mix desk() {
		Mix m;
		for (int i = 0; i < STRIPS; i++)
			for (int k = 0; k < SCENE_VALUES; k++)
				m.v[i][k] = params[stripParam(i, k)].getValue();
		return m;
	}

	// A control with the strip's second CV jack added, if it is pointed there.
	float aimed(int strip, int kind, int which, float cv, float lo, float hi) {
		float v = params[stripParam(strip, kind)].getValue();
		if (target[strip] == which)
			v += cv * (hi - lo) * 0.1f;
		return clamp(v, lo, hi);
	}

	void readControls(float sampleTime) {
		// The scenes first: they move the controls themselves.
		float position = params[SCENE_PARAM].getValue() - 1.f + inputs[SCENE_INPUT].getVoltage();
		position = clamp(position, 0.f, (float) (SCENES - 1));
		sceneShown = (int) std::floor(position + 0.5f);
		if (storeTrigger.process(params[STORE_PARAM].getValue())) {
			scenes.store(sceneShown, desk());
			stored = 0.4f;
		}
		Mix now = desk();
		sceneMoving = scenes.follow(position, glideSeconds(params[GLIDE_PARAM].getValue()), BLOCK * sampleTime, now);
		if (sceneMoving)
			for (int i = 0; i < STRIPS; i++)
				for (int k = 0; k < SCENE_VALUES; k++)
					params[stripParam(i, k)].setValue(now.v[i][k]);

		for (int i = 0; i < STRIPS; i++) {
			StripControls& s = controls.strip[i];
			float cv = inputs[stripInput(i, CV)].getVoltage();
			s.level = params[stripParam(i, LEVEL)].getValue();
			s.pan = aimed(i, PAN, T_PAN, cv, -1.f, 1.f);
			s.sendA = aimed(i, SEND_A, T_SEND_A, cv, 0.f, 1.f);
			s.sendB = aimed(i, SEND_B, T_SEND_B, cv, 0.f, 1.f);
			s.lowCut = aimed(i, LOW_CUT, T_LOW_CUT, cv, 0.f, 1.f);
			s.highCut = aimed(i, HIGH_CUT, T_HIGH_CUT, cv, 0.f, 1.f);
			s.drift = aimed(i, DRIFT, T_DRIFT, cv, 0.f, 1.f);
			s.wow = aimed(i, WOW, T_WOW, cv, 0.f, 1.f);
			s.heat = aimed(i, HEAT, T_HEAT, cv, 0.f, 1.f);
			s.dirt = aimed(i, DIRT, T_DIRT, cv, 0.f, 1.f);
			s.mute = params[stripParam(i, MUTE)].getValue() >= 0.5f;
			s.solo = params[stripParam(i, SOLO)].getValue() >= 0.5f;
		}
		DeskControls& d = controls.desk;
		d.wear = clamp(params[WEAR_PARAM].getValue() + inputs[WEAR_INPUT].getVoltage() * 0.1f, 0.f, 1.f);
		d.bleed = params[BLEED_PARAM].getValue();
		d.sag = params[SAG_PARAM].getValue();
		d.duck = params[DUCK_PARAM].getValue();
		d.overload = params[OVERLOAD_PARAM].getValue();
		d.master = params[MASTER_PARAM].getValue();
		d.key = duckKey;
		d.preA = preA;
		d.preB = preB;
	}

	void process(const ProcessArgs& args) override {
		if (divider <= 0) {
			readControls(args.sampleTime);
			divider = BLOCK;
		}
		divider--;

		for (int i = 0; i < STRIPS; i++) {
			Input& left = inputs[stripInput(i, IN_L)];
			Input& right = inputs[stripInput(i, IN_R)];
			bool l = left.isConnected(), r = right.isConnected();
			StripControls& s = controls.strip[i];
			s.used = l || r;
			s.stereo = l && r;
			if (!s.used)
				continue;
			// One cable alone, in either jack, is a mono strip.
			frame.in[i][0] = l ? left.getVoltageSum() : right.getVoltageSum();
			frame.in[i][1] = r ? right.getVoltageSum() : frame.in[i][0];
			Input& vca = inputs[stripInput(i, VCA)];
			s.vca = vca.isConnected() ? clamp(vca.getVoltage() * 0.1f, 0.f, 1.f) : 1.f;
		}
		for (int which = 0; which < 2; which++) {
			Input& left = inputs[RETURN_A_L_INPUT + 2 * which];
			Input& right = inputs[RETURN_A_R_INPUT + 2 * which];
			frame.returns[which][0] = left.getVoltageSum();
			frame.returns[which][1] = right.isConnected() ? right.getVoltageSum() : frame.returns[which][0];
			// Its level, with a VCA over it as the strips have: read every sample, so an envelope does not step.
			Input& vca = inputs[RETURN_A_CV_INPUT + which];
			float open = vca.isConnected() ? clamp(vca.getVoltage() * 0.1f, 0.f, 1.f) : 1.f;
			(which ? controls.desk.returnB : controls.desk.returnA) = params[RETURN_A_PARAM + which].getValue() * open;
		}
		{
			// The master's, the same: a VCA over the fader.
			Input& vca = inputs[MASTER_CV_INPUT];
			controls.desk.masterOpen = vca.isConnected() ? clamp(vca.getVoltage() * 0.1f, 0.f, 1.f) : 1.f;
		}

		// A Stilk on either side is handed every strip, each return and the mix.
		Module* const left = leftExpander.module && leftExpander.module->model == modelStilk ? leftExpander.module : NULL;
		Module* const right = rightExpander.module && rightExpander.module->model == modelStilk ? rightExpander.module : NULL;
		frame.tap = left || right;

		mixer.process(controls, frame);

		if (left)
			hand(left->rightExpander, args.sampleRate);
		if (right)
			hand(right->leftExpander, args.sampleRate);

		outputs[SEND_A_L_OUTPUT].setVoltage(frame.sends[0][0]);
		outputs[SEND_A_R_OUTPUT].setVoltage(frame.sends[0][1]);
		outputs[SEND_B_L_OUTPUT].setVoltage(frame.sends[1][0]);
		outputs[SEND_B_R_OUTPUT].setVoltage(frame.sends[1][1]);
		outputs[LEFT_OUTPUT].setVoltage(frame.out[0]);
		outputs[RIGHT_OUTPUT].setVoltage(frame.out[1]);

		if (lightDivider <= 0) {
			lightDivider = 256;
			for (int i = 0; i < STRIPS; i++) {
				lights[stripLight(i, LEVEL_LIGHT)].setBrightness(clamp(mixer.stripLevel(i) / 5.f, 0.f, 1.f));
				lights[stripLight(i, MUTE_LIGHT)].setBrightness(controls.strip[i].mute ? 1.f : 0.f);
				lights[stripLight(i, SOLO_LIGHT)].setBrightness(controls.strip[i].solo ? 1.f : 0.f);
			}
			stored = std::max(0.f, stored - 256.f * args.sampleTime);
			lights[STORE_LIGHT].setBrightness(stored > 0.f ? 1.f : 0.f);
		}
		lightDivider--;
	}

	// What a recorder beside the mixer is given: each strip as it goes into
	// the mix and as it came in, the returns likewise, and the mix.
	void hand(Module::Expander& theirs, float sampleRate) {
		static_assert((int) stilk::STRIPS == (int) STRIPS, "Stilk has a place for each strip");
		StilkLink* link = (StilkLink*) theirs.producerMessage;
#ifdef MOVEMENTS_SELFTEST
		if (stilkDirect)
			link = (StilkLink*) theirs.consumerMessage;
#endif
		if (!link)
			return;
		stilk::Moment& m = link->moment;
		m.used = m.stereo = 0;
		for (int i = 0; i < STRIPS; i++) {
			const StripControls& s = controls.strip[i];
			if (s.used)
				m.used |= 1u << i;
			if (s.stereo)
				m.stereo |= 1u << i;
			m.wet[i][0] = frame.stems[i][0];
			m.wet[i][1] = frame.stems[i][1];
			m.dry[i][0] = s.used ? frame.in[i][0] : 0.f;
			m.dry[i][1] = s.used ? frame.in[i][1] : 0.f;
		}
		for (int which = 0; which < 2; which++) {
			const int at = stilk::RETURN_A + which;
			const bool l = inputs[RETURN_A_L_INPUT + 2 * which].isConnected(), r = inputs[RETURN_A_R_INPUT + 2 * which].isConnected();
			if (l || r)
				m.used |= 1u << at;
			if (r)
				m.stereo |= 1u << at;
			for (int side = 0; side < 2; side++) {
				m.wet[at][side] = frame.returnStems[which][side];
				m.dry[at][side] = frame.returns[which][side];
			}
		}
		m.mix[0] = frame.out[0];
		m.mix[1] = frame.out[1];
		link->sampleRate = sampleRate;
		link->count = ++handed;
#ifdef MOVEMENTS_SELFTEST
		if (stilkDirect)
			return;
#endif
		theirs.requestMessageFlip();
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_t* all = json_array();
		for (int n = 0; n < SCENES; n++) {
			json_t* one = json_array();
			for (int i = 0; i < STRIPS; i++)
				for (int k = 0; k < SCENE_VALUES; k++)
					json_array_append_new(one, json_real(scenes.scene[n].v[i][k]));
			json_array_append_new(all, one);
		}
		json_object_set_new(root, "scenes", all);
		json_t* targets = json_array();
		for (int i = 0; i < STRIPS; i++)
			json_array_append_new(targets, json_integer(target[i]));
		json_object_set_new(root, "targets", targets);
		json_object_set_new(root, "duckKey", json_integer(duckKey));
		json_object_set_new(root, "preA", json_boolean(preA));
		json_object_set_new(root, "preB", json_boolean(preB));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* all = json_object_get(root, "scenes");
		if (json_is_array(all)) {
			for (int n = 0; n < SCENES && n < (int) json_array_size(all); n++) {
				json_t* one = json_array_get(all, n);
				if (!json_is_array(one) || (int) json_array_size(one) != STRIPS * SCENE_VALUES)
					continue;
				for (int i = 0; i < STRIPS; i++) {
					for (int k = 0; k < SCENE_VALUES; k++) {
						float v = (float) json_number_value(json_array_get(one, i * SCENE_VALUES + k));
						float lo = k == V_PAN ? -1.f : 0.f;
						scenes.scene[n].v[i][k] = std::isfinite(v) ? clamp(v, lo, 1.f) : (k == V_LEVEL ? 0.75f : 0.f);
					}
				}
			}
		}
		json_t* targets = json_object_get(root, "targets");
		if (json_is_array(targets))
			for (int i = 0; i < STRIPS && i < (int) json_array_size(targets); i++)
				target[i] = clamp((int) json_integer_value(json_array_get(targets, i)), 0, TARGETS - 1);
		json_t* key = json_object_get(root, "duckKey");
		if (json_is_integer(key))
			duckKey = clamp((int) json_integer_value(key), -1, STRIPS - 1);
		preA = json_is_true(json_object_get(root, "preA"));
		preB = json_is_true(json_object_get(root, "preB"));
	}
};

// ---------------------------------------------------------------- widget

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TRBoneLight : TBase {
	TRBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TRBloodLight : TBase {
	TRBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 1680 by 380, 112 HP). A column of
// row names, twenty-four strips of 4 HP, the names again, then the desk.
const float PANEL_W = 1680.f;
const float STRIP_LEFT = 44.f, STRIP_PITCH = 60.f;
const float NAMES_LEFT = 40.f, NAMES_RIGHT = 1488.f;
float stripX(int i) { return STRIP_LEFT + STRIP_PITCH * (i + 0.5f); }
const float SIDE = 15.f; // two things side by side sit this far either side of the strip's middle
const float Y_NUMBER = 42.f, Y_IN = 60.f, Y_CV = 90.f, Y_TARGET = 108.5f;
const float Y_CUT = 129.f, Y_DRIFT = 159.f, Y_HEAT = 189.f, Y_SEND = 219.f;
// Under those, the fader on the left with PAN, MUTE and SOLO beside it.
const float FADER_TALL = 110.f, MASTER_TALL = 84.f, CAP_TALL = 12.f, FADER_WIDE = 22.f;
const float Y_FADER = 299.f, Y_PAN = 257.f, Y_MUTE = 300.f, Y_SOLO = 330.f;
// The desk, right of the strips.
const float DESK[4] = {1550.f, 1586.f, 1622.f, 1658.f};
const float Y_COND = 60.f, Y_SENDS = 117.f, Y_RETURNS = 160.f, Y_RETURN_LEVEL = 196.f, Y_SCENE = 242.f;
const float Y_DUCK = 300.f; // DUCK and OVERLOAD, side by side, over the logo and the master's CV
const float LOGO_X = 1553.f, LOGO_Y = 343.f, LOGO_WIDE = 36.f;
const float MASTER_CV_X = 1591.f, Y_MASTER_CV = 343.f;
const float PRINT_STRENGTH = 0.11f; // how visible the print behind the strips is, 0 to 1
const float MASTER_X = 1623.f, Y_MASTER = 318.f;
const float METER_X = 1638.f, METER_TOP = 280.f, METER_BOTTOM = 356.f;
const float OUT_X = 1662.f, Y_OUT_L = 307.f, Y_OUT_R = 341.f;

// The faders. A bone cap wide enough to see and to take hold of, on a slot,
// with a line across the cap that lights red with what is passing.
template <typename TLight>
struct CapLine : RectangleLight<TLight> {
	CapLine() { this->box.size = Vec(14.f, 2.f); }
};
struct FaderBase : app::SvgSlider {
	void make(const char* track, const char* cap, float tall) {
		setBackgroundSvg(Svg::load(asset::plugin(pluginInstance, track)));
		setHandleSvg(Svg::load(asset::plugin(pluginInstance, cap)));
		setHandlePosCentered(Vec(FADER_WIDE / 2.f, tall - CAP_TALL / 2.f), Vec(FADER_WIDE / 2.f, CAP_TALL / 2.f));
	}
};
struct BoneFader : FaderBase {
	BoneFader() { make("res/blandan-fader-110.svg", "res/blandan-cap-bone.svg", FADER_TALL); }
};
struct MasterFader : FaderBase {
	MasterFader() { make("res/blandan-fader-84.svg", "res/blandan-cap-bone.svg", MASTER_TALL); }
};
// Where a fader's cap sits for a level, as a height above the middle of its travel.
float capY(float middle, float tall, float level) { return middle + (tall - CAP_TALL) * (0.5f - level); }

// The strip's second CV jack: its own menu says what it is pointed at.
struct TargetPort : PJ301MPort {
	int strip = 0;
	void appendContextMenu(Menu* menu) override {
		Blandan* m = dynamic_cast<Blandan*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Pointed at"));
		int s = strip;
		for (int t = 0; t < Blandan::TARGETS; t++)
			menu->addChild(createCheckMenuItem(Blandan::targetName(t), "",
				[=]() { return m->target[s] == t; },
				[=]() { m->target[s] = t; }));
	}
};

// The panel's background, drawn here each frame and not kept as an image. Rack
// keeps an SVG panel as one image at the size it is shown, and the graphics
// card makes none more than 16384 pixels across: this panel is that wide at
// about 490% zoom on a screen of double density, and its background then went
// missing (Rack's log: "Framebuffer of size (17370, 3930) could not be created").
struct BlandanPanel : Widget {
	BlandanPanel() {
		box.size = Vec(PANEL_W, RACK_GRID_HEIGHT);
		PanelBorder* border = new PanelBorder;
		border->box.size = box.size;
		addChild(border);
	}
	static void fill(NVGcontext* vg, float x, float y, float w, float h, NVGcolor colour, float round = 0.f) {
		nvgBeginPath(vg);
		if (round > 0.f)
			nvgRoundedRect(vg, x, y, w, h, round);
		else
			nvgRect(vg, x, y, w, h);
		nvgFillColor(vg, colour);
		nvgFill(vg);
	}
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const NVGcolor ground = nvgRGB(0x0b, 0x0b, 0x0b), strong = nvgRGB(0x3a, 0x38, 0x32), faint = nvgRGB(0x24, 0x24, 0x22),
			rule = nvgRGB(0x26, 0x26, 0x26), band = nvgRGB(0x15, 0x15, 0x13), bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const float stripsRight = STRIP_LEFT + STRIP_PITCH * STRIPS;
		fill(vg, 0.f, 0.f, PANEL_W, box.size.y, ground);
		fill(vg, 0.f, 0.f, PANEL_W, 1.f, rule);
		fill(vg, 0.f, box.size.y - 1.f, PANEL_W, 1.f, nvgRGB(0, 0, 0));
		fill(vg, 12.f, 30.f, PANEL_W - 24.f, 1.f, strong); // under the title
		// the band behind the four knobs of wear, DRIFT and WOW over HEAT and DIRT
		fill(vg, STRIP_LEFT, Y_DRIFT - 15.f, stripsRight - STRIP_LEFT, Y_HEAT - Y_DRIFT + 30.f, band);
		// the linoprint, pale and very faint, behind all twenty-four strips: it
		// keeps its own shape (1922 by 453), which is as wide as they are when it
		// is as tall as they are, near enough
		std::shared_ptr<window::Image> print = APP->window->loadImage(asset::plugin(pluginInstance, "res/blandan-hills.png"));
		if (print && print->handle >= 0) {
			const float w = stripsRight - STRIP_LEFT, h = w * 453.f / 1922.f;
			const float top = 36.f, tall = 332.f;
			nvgBeginPath(vg);
			nvgRect(vg, STRIP_LEFT, top, w, tall);
			nvgFillPaint(vg, nvgImagePattern(vg, STRIP_LEFT, top + (tall - h) / 2.f, w, h, 0.f, print->handle, PRINT_STRENGTH));
			nvgFill(vg);
		}
		// a line between every strip, stronger every four
		for (int i = 0; i <= STRIPS; i++)
			fill(vg, STRIP_LEFT + STRIP_PITCH * i - 0.5f, 36.f, 1.f, 332.f, i % 4 == 0 ? strong : faint);
		// the desk: a line before it, lines between its groups, and bone under its outputs
		fill(vg, 1528.f, 36.f, 1.f, 332.f, strong);
		fill(vg, 1535.f, 86.f, 138.f, 1.f, rule);
		fill(vg, 1535.f, 212.f, 138.f, 1.f, rule);
		fill(vg, 1535.f, 267.f, 60.f, 1.f, rule); // stops short of MASTER's name
		fill(vg, 1533.f, 92.f, 70.f, 40.f, bone, 13.f);
		fill(vg, 1605.f, 92.f, 70.f, 40.f, bone, 13.f);
		fill(vg, 1647.5f, 284.f, 29.f, 74.f, bone, 12.f);
		Widget::draw(args);
	}
};

struct BlandanLabels : TransparentWidget {
	Blandan* module = NULL;

	// The marks beside a fader's slot: 0 dB in bone, and +6, -6, -12, -24 and
	// -48 dB fainter.
	static void marks(NVGcontext* vg, float x, float middle, float tall, NVGcolor bone, NVGcolor ash) {
		static const float decibels[6] = {6.f, 0.f, -6.f, -12.f, -24.f, -48.f};
		for (float db : decibels) {
			float level = 0.75f * std::pow(10.f, db / (20.f * 2.4094208f));
			float y = capY(middle, tall, level);
			bool unity = db == 0.f;
			float reach = unity ? 9.f : 7.f;
			nvgBeginPath(vg);
			nvgRect(vg, x - reach, y - 0.4f, reach - 3.5f, 0.8f);
			nvgRect(vg, x + 3.5f, y - 0.4f, reach - 3.5f, 0.8f);
			nvgFillColor(vg, unity ? bone : ash);
			nvgFill(vg);
		}
	}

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
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = LOGO_WIDE, h = w * ih / iw;
				const float x = LOGO_X - w / 2.f, y = LOGO_Y - h / 2.f;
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
		float end = nvgText(vg, 16.f, 21.f, "BLANDAN", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 8.f, 21.f, "ULTRAWIDE MIX DEGRADER", NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, PANEL_W - 14.f, 21.f, "RASKELD MODULAR", NULL);

		// The rows' names, once at each end of the strips.
		static const struct { float y; const char* text; } rows[] = {
			{Y_IN, "IN L R"}, {Y_CV, "VCA CV"}, {Y_CUT, "LO HI CUT"}, {Y_DRIFT, "DRIFT WOW"},
			{Y_HEAT, "HEAT DIRT"}, {Y_SEND, "SEND A B"}, {Y_PAN, "PAN"}, {Y_MUTE, "MUTE"}, {Y_SOLO, "SOLO"},
		};
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 5.4f);
		nvgTextLetterSpacing(vg, 0.8f);
		for (const auto& r : rows) {
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
			nvgText(vg, NAMES_LEFT, r.y, r.text, NULL);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			nvgText(vg, NAMES_RIGHT, r.y, r.text, NULL);
		}

		// Each strip's number, and what its CV jack is pointed at: in red when
		// there is a cable in it.
		for (int i = 0; i < STRIPS; i++) {
			float x = stripX(i);
			nvgFillColor(vg, bone);
			nvgFontSize(vg, 6.4f);
			nvgTextLetterSpacing(vg, 0.5f);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
			nvgText(vg, x, Y_NUMBER, string::f("%d", i + 1).c_str(), NULL);
			int t = module ? module->target[i] : 0;
			bool live = module && module->inputs[Blandan::stripInput(i, Blandan::CV)].isConnected();
			nvgFillColor(vg, live ? blood : ash);
			nvgFontSize(vg, 5.f);
			nvgTextLetterSpacing(vg, 0.6f);
			nvgText(vg, x + SIDE + 0.3f, Y_TARGET, Blandan::targetShort(t), NULL);
			marks(vg, x - SIDE, Y_FADER, FADER_TALL, bone, ash);
		}
		marks(vg, MASTER_X, Y_MASTER, MASTER_TALL, bone, ash);

		// The desk.
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const struct { float x, y; const char* text; } names[] = {
			{DESK[0], Y_COND - 19.f, "WEAR"}, {DESK[2], Y_COND - 19.f, "BLEED"}, {DESK[3], Y_COND - 19.f, "SAG"},
			{(DESK[0] + DESK[1]) / 2.f, Y_RETURNS - 17.f, "RETURN A"}, {(DESK[2] + DESK[3]) / 2.f, Y_RETURNS - 17.f, "RETURN B"},
			{DESK[0], Y_RETURN_LEVEL - 17.f, "LEVEL"}, {DESK[2], Y_RETURN_LEVEL - 17.f, "LEVEL"},
			{DESK[0], Y_SCENE - 19.f, "SCENE"}, {DESK[1], Y_SCENE - 19.f, "STORE"}, {DESK[2], Y_SCENE - 19.f, "GLIDE"},
			{DESK[0], Y_DUCK - 19.f, "DUCK"}, {MASTER_X, 269.f, "MASTER"},
		};
		for (const auto& n : names)
			nvgText(vg, n.x + 0.75f, n.y, n.text, NULL);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 0.7f);
		nvgText(vg, DESK[1] + 0.35f, Y_DUCK - 19.f, "OVERLOAD", NULL);

		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgText(vg, DESK[1] + 0.6f, Y_COND - 19.f, "CV", NULL);
		nvgText(vg, DESK[3] + 0.6f, Y_SCENE - 19.f, "CV", NULL);
		nvgText(vg, DESK[1] + 0.6f, Y_RETURN_LEVEL - 17.f, "CV", NULL);
		nvgText(vg, DESK[3] + 0.6f, Y_RETURN_LEVEL - 17.f, "CV", NULL);
		nvgFontSize(vg, 5.4f);
		nvgTextLetterSpacing(vg, 0.7f);
		nvgText(vg, MASTER_CV_X + 0.35f, Y_MASTER_CV - 16.5f, "MASTER CV", NULL);

		// The outputs, on their bone plates.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgText(vg, (DESK[0] + DESK[1]) / 2.f + 0.5f, Y_SENDS - 15.5f, "SEND A", NULL);
		nvgText(vg, (DESK[2] + DESK[3]) / 2.f + 0.5f, Y_SENDS - 15.5f, "SEND B", NULL);
		nvgText(vg, OUT_X + 0.5f, Y_OUT_L - 14.5f, "L", NULL);
		nvgText(vg, OUT_X + 0.5f, Y_OUT_R - 14.5f, "R", NULL);

		// Which scene, in red.
		int scene = module ? module->sceneShown : 0;
		nvgFillColor(vg, blood);
		nvgFontSize(vg, 7.f);
		nvgTextLetterSpacing(vg, 0.5f);
		nvgText(vg, DESK[0], Y_SCENE + 21.f, string::f("%d", scene + 1).c_str(), NULL);

		// How far the supply has given way, under SAG.
		float sag = module ? module->mixer.sagNow() : 0.f;
		nvgBeginPath(vg);
		nvgRect(vg, DESK[3] - 12.f, Y_COND + 16.f, 24.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x26, 0x26, 0x26));
		nvgFill(vg);
		if (sag > 0.f) {
			nvgBeginPath(vg);
			nvgRect(vg, DESK[3] - 12.f, Y_COND + 16.f, 24.f * clamp(sag * 2.f, 0.f, 1.f), 2.5f);
			nvgFillColor(vg, blood);
			nvgFill(vg);
		}

		// The mix, left and right: bone up to 5 V, red over it, the top at 10 V.
		for (int side = 0; side < 2; side++) {
			float x = METER_X + 4.5f * side;
			float tall = METER_BOTTOM - METER_TOP;
			nvgBeginPath(vg);
			nvgRect(vg, x, METER_TOP, 3.f, tall);
			nvgFillColor(vg, nvgRGB(0x26, 0x26, 0x26));
			nvgFill(vg);
			float level = module ? clamp(module->mixer.meter(side) / 10.f, 0.f, 1.f) : 0.f;
			if (level > 0.f) {
				float safe = std::min(level, 0.5f);
				nvgBeginPath(vg);
				nvgRect(vg, x, METER_BOTTOM - tall * safe, 3.f, tall * safe);
				nvgFillColor(vg, bone);
				nvgFill(vg);
				if (level > 0.5f) {
					nvgBeginPath(vg);
					nvgRect(vg, x, METER_BOTTOM - tall * level, 3.f, tall * (level - 0.5f));
					nvgFillColor(vg, blood);
					nvgFill(vg);
				}
			}
		}
		nvgRestore(vg);
	}
};

} // namespace

struct BlandanWidget : ModuleWidget {
	BlandanWidget(Blandan* module) {
		setModule(module);
		setPanel(new BlandanPanel);

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		BlandanLabels* labels = new BlandanLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		for (int i = 0; i < STRIPS; i++) {
			float x = stripX(i);
			addInput(createInputCentered<PJ301MPort>(Vec(x - SIDE, Y_IN), module, Blandan::stripInput(i, Blandan::IN_L)));
			addInput(createInputCentered<PJ301MPort>(Vec(x + SIDE, Y_IN), module, Blandan::stripInput(i, Blandan::IN_R)));
			addInput(createInputCentered<PJ301MPort>(Vec(x - SIDE, Y_CV), module, Blandan::stripInput(i, Blandan::VCA)));
			TargetPort* port = createInputCentered<TargetPort>(Vec(x + SIDE, Y_CV), module, Blandan::stripInput(i, Blandan::CV));
			port->strip = i;
			addInput(port);
			static const struct { float dx, y; int kind; } knobs[] = {
				{-SIDE, Y_CUT, Blandan::LOW_CUT}, {SIDE, Y_CUT, Blandan::HIGH_CUT},
				{-SIDE, Y_DRIFT, Blandan::DRIFT}, {SIDE, Y_DRIFT, Blandan::WOW},
				{-SIDE, Y_HEAT, Blandan::HEAT}, {SIDE, Y_HEAT, Blandan::DIRT},
				{-SIDE, Y_SEND, Blandan::SEND_A}, {SIDE, Y_SEND, Blandan::SEND_B},
				{SIDE, Y_PAN, Blandan::PAN},
			};
			for (const auto& k : knobs)
				addParam(createParamCentered<RoundSmallBlackKnob>(Vec(x + k.dx, k.y), module, Blandan::stripParam(i, k.kind)));
			const Vec fader(x - SIDE, Y_FADER);
			const int level = Blandan::stripParam(i, Blandan::LEVEL), light = Blandan::stripLight(i, Blandan::LEVEL_LIGHT);
			addParam(createLightParamCentered<LightSlider<BoneFader, CapLine<TRBloodLight<>>>>(fader, module, level, light));
			addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBloodLight<>>>>(Vec(x + SIDE, Y_MUTE), module,
				Blandan::stripParam(i, Blandan::MUTE), Blandan::stripLight(i, Blandan::MUTE_LIGHT)));
			addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(x + SIDE, Y_SOLO), module,
				Blandan::stripParam(i, Blandan::SOLO), Blandan::stripLight(i, Blandan::SOLO_LIGHT)));
		}

		// The desk's condition.
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(DESK[0], Y_COND), module, Blandan::WEAR_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(DESK[1], Y_COND), module, Blandan::WEAR_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(DESK[2], Y_COND), module, Blandan::BLEED_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(DESK[3], Y_COND), module, Blandan::SAG_PARAM));
		// The sends and their returns.
		for (int k = 0; k < 4; k++) {
			addOutput(createOutputCentered<PJ301MPort>(Vec(DESK[k], Y_SENDS), module, Blandan::SEND_A_L_OUTPUT + k));
			addInput(createInputCentered<PJ301MPort>(Vec(DESK[k], Y_RETURNS), module, Blandan::RETURN_A_L_INPUT + k));
		}
		// Each return's level, and the CV for it beside it.
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(DESK[0], Y_RETURN_LEVEL), module, Blandan::RETURN_A_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(DESK[1], Y_RETURN_LEVEL), module, Blandan::RETURN_A_CV_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(DESK[2], Y_RETURN_LEVEL), module, Blandan::RETURN_B_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(DESK[3], Y_RETURN_LEVEL), module, Blandan::RETURN_B_CV_INPUT));
		// The scenes.
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(DESK[0], Y_SCENE), module, Blandan::SCENE_PARAM));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TRBloodLight<>>>>(Vec(DESK[1], Y_SCENE), module,
			Blandan::STORE_PARAM, Blandan::STORE_LIGHT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(DESK[2], Y_SCENE), module, Blandan::GLIDE_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(DESK[3], Y_SCENE), module, Blandan::SCENE_INPUT));
		// The master.
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(DESK[0], Y_DUCK), module, Blandan::DUCK_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(DESK[1], Y_DUCK), module, Blandan::OVERLOAD_PARAM));
		addParam(createParamCentered<MasterFader>(Vec(MASTER_X, Y_MASTER), module, Blandan::MASTER_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(MASTER_CV_X, Y_MASTER_CV), module, Blandan::MASTER_CV_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(OUT_X, Y_OUT_L), module, Blandan::LEFT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(OUT_X, Y_OUT_R), module, Blandan::RIGHT_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		Blandan* m = dynamic_cast<Blandan*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("Duck under", m->duckKey < 0 ? "nothing" : string::f("strip %d", m->duckKey + 1),
			[=](Menu* sub) {
				sub->addChild(createCheckMenuItem("Nothing", "", [=]() { return m->duckKey < 0; }, [=]() { m->duckKey = -1; }));
				for (int i = 0; i < STRIPS; i++)
					sub->addChild(createCheckMenuItem(string::f("Strip %d", i + 1), "",
						[=]() { return m->duckKey == i; }, [=]() { m->duckKey = i; }));
			}));
		menu->addChild(createBoolPtrMenuItem("Send A before the fader", "", &m->preA));
		menu->addChild(createBoolPtrMenuItem("Send B before the fader", "", &m->preB));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules: drive process() directly and log what came
	// out, to blandan-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Blandan* m = dynamic_cast<Blandan*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("blandan-selftest.log").c_str(), "w");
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
		m->mixer.setSampleRate(48000.f);

		// Nothing is plugged in, so the jacks have to be told they are.
		auto plug = [&](int input, float volts) {
			m->inputs[input].channels = 1;
			m->inputs[input].setVoltage(volts);
		};
		auto unplug = [&](int input) {
			m->inputs[input].setVoltage(0.f);
			m->inputs[input].channels = 0;
		};
		auto set = [&](int param, float v) { m->params[param].setValue(v); };
		auto get = [&](int param) { return m->params[param].getValue(); };
		auto out = [&](int output) { return m->outputs[output].getVoltage(); };
		const int L = Blandan::LEFT_OUTPUT, R = Blandan::RIGHT_OUTPUT;
		auto run = [&](int samples) {
			bool finite = true;
			for (int i = 0; i < samples; i++) {
				m->process(args);
				args.frame++;
				finite = finite && std::isfinite(out(L)) && std::isfinite(out(R));
			}
			return finite;
		};
		auto fresh = [&]() {
			for (int i = 0; i < Blandan::INPUTS_LEN; i++)
				unplug(i);
			for (int i = 0; i < Blandan::PARAMS_LEN; i++)
				m->params[i].setValue(m->paramQuantities[i]->getDefaultValue());
			m->onReset();
		};
		auto in = [](int strip, int kind) { return Blandan::stripInput(strip, kind); };
		auto par = [](int strip, int kind) { return Blandan::stripParam(strip, kind); };
		const float ROOT2 = 1.41421356f;

		fresh();
		run(600);
		check(out(L) == 0.f && out(R) == 0.f, "in Rack, with nothing plugged in, it is silent");

		// Every strip's inputs reach the mix.
		bool all = true, stereo = true, rightAlone = true;
		for (int s = 0; s < STRIPS; s++) {
			plug(in(s, Blandan::IN_L), 3.f);
			run(64);
			all = all && out(L) == 3.f && out(R) == 3.f;
			plug(in(s, Blandan::IN_R), -2.f);
			run(64);
			stereo = stereo && out(L) == 3.f && out(R) == -2.f;
			unplug(in(s, Blandan::IN_L));
			run(64);
			rightAlone = rightAlone && out(L) == -2.f && out(R) == -2.f;
			unplug(in(s, Blandan::IN_R));
			run(64);
		}
		check(all, "3 V at each strip's IN L alone comes out of both sides as 3 V, for all twenty-four");
		check(stereo, "with IN R plugged as well, each side has its own");
		check(rightAlone, "and a cable in IN R alone is a mono strip too");

		// A polyphonic cable is summed.
		m->inputs[in(0, Blandan::IN_L)].channels = 3;
		m->inputs[in(0, Blandan::IN_L)].setVoltage(1.f, 0);
		m->inputs[in(0, Blandan::IN_L)].setVoltage(2.f, 1);
		m->inputs[in(0, Blandan::IN_L)].setVoltage(-0.5f, 2);
		run(64);
		check(out(L) == 2.5f, string::f("a polyphonic cable is summed (%.3f V of 2.5 V)", out(L)));
		m->inputs[in(0, Blandan::IN_L)].setVoltage(0.f, 1);
		m->inputs[in(0, Blandan::IN_L)].setVoltage(0.f, 2);

		// The VCA jack.
		plug(in(0, Blandan::IN_L), 4.f);
		plug(in(0, Blandan::VCA), 5.f);
		run(64);
		check(out(L) == 2.f, string::f("5 V at VCA: the strip at half (%.3f V of 2 V)", out(L)));
		plug(in(0, Blandan::VCA), 0.f);
		run(64);
		check(out(L) == 0.f, "0 V at VCA: shut");
		plug(in(0, Blandan::VCA), 12.f);
		run(64);
		check(out(L) == 4.f, "over 10 V at VCA: no more than open");
		unplug(in(0, Blandan::VCA));

		// The second CV jack, pointed at each control in turn.
		plug(in(0, Blandan::CV), 5.f);
		run(600);
		check(out(L) == 0.f && std::fabs(out(R) - 4.f * ROOT2) < 1e-4f, string::f("CV starts pointed at PAN: +5 V is hard right (%.3f V, %.3f V)", out(L), out(R)));
		plug(in(0, Blandan::CV), -5.f);
		run(600);
		check(out(R) == 0.f && std::fabs(out(L) - 4.f * ROOT2) < 1e-4f, "and -5 V hard left");
		m->target[0] = Blandan::T_SEND_A;
		plug(in(0, Blandan::CV), 10.f);
		run(600);
		check(out(L) == 4.f && out(Blandan::SEND_A_L_OUTPUT) == 4.f && out(Blandan::SEND_B_L_OUTPUT) == 0.f,
			string::f("pointed at SEND A: 10 V opens the send (%.3f V) and leaves the pan alone", out(Blandan::SEND_A_L_OUTPUT)));
		m->target[0] = Blandan::T_SEND_B;
		run(600);
		check(out(Blandan::SEND_A_L_OUTPUT) == 0.f && out(Blandan::SEND_B_L_OUTPUT) == 4.f, "pointed at SEND B: that one instead");
		m->target[0] = Blandan::T_HEAT;
		run(600);
		check(std::fabs(out(L) - 4.f) > 0.3f && std::fabs(out(L)) < 5.2f, string::f("pointed at HEAT: 4 V is pushed towards 5 V (%.3f V)", out(L)));
		m->target[0] = Blandan::T_HIGH_CUT;
		plug(in(0, Blandan::IN_L), 0.f);
		run(600);
		float swing = 0.f;
		for (int i = 0; i < 4800; i++) {
			m->inputs[in(0, Blandan::IN_L)].setVoltage(i % 4 < 2 ? 4.f : -4.f); // 12 kHz
			run(1);
			if (i > 2400)
				swing = std::max(swing, std::fabs(out(L)));
		}
		check(swing < 0.2f, string::f("pointed at HIGH CUT: 10 V takes 12 kHz away (%.3f V left of 4 V)", swing));
		m->target[0] = Blandan::T_LOW_CUT;
		plug(in(0, Blandan::IN_L), 4.f);
		run(48000);
		check(std::fabs(out(L)) < 0.01f, string::f("pointed at LOW CUT: a steady 4 V is cut away (%.4f V)", out(L)));
		for (int t : {Blandan::T_DRIFT, Blandan::T_WOW, Blandan::T_DIRT}) {
			m->target[0] = t;
			bool changed = false;
			run(4800);
			for (int i = 0; i < 288000; i++) {
				m->inputs[in(0, Blandan::IN_L)].setVoltage(4.f * std::sin(i * 0.05f));
				run(1);
				changed = changed || std::fabs(out(L) - 4.f * std::sin(i * 0.05f)) > 0.05f || std::fabs(out(L) - out(R)) > 0.05f;
			}
			check(changed, string::f("pointed at %s: 10 V wears the strip", Blandan::targetName(t)));
		}
		m->target[0] = Blandan::T_PAN;
		unplug(in(0, Blandan::CV));
		plug(in(0, Blandan::IN_L), 4.f);
		run(48000);
		check(out(L) == 4.f && out(R) == 4.f, "the cable taken out, the strip is clean again");

		// Mute, solo and their lights.
		plug(in(1, Blandan::IN_L), 1.f);
		set(par(0, Blandan::MUTE), 1.f);
		run(600);
		check(out(L) == 1.f && m->lights[Blandan::stripLight(0, Blandan::MUTE_LIGHT)].getBrightness() == 1.f, "MUTE on strip 1: only strip 2 is left, and its button is lit");
		set(par(0, Blandan::MUTE), 0.f);
		set(par(0, Blandan::SOLO), 1.f);
		run(600);
		check(out(L) == 4.f && m->lights[Blandan::stripLight(0, Blandan::SOLO_LIGHT)].getBrightness() == 1.f, "SOLO on strip 1: only strip 1");
		set(par(0, Blandan::SOLO), 0.f);
		run(600);
		check(out(L) == 5.f, "neither: both");
		check(m->lights[Blandan::stripLight(0, Blandan::LEVEL_LIGHT)].getBrightness() > 0.7f
			&& m->lights[Blandan::stripLight(5, Blandan::LEVEL_LIGHT)].getBrightness() == 0.f, "a fader is lit by what is passing it");
		unplug(in(1, Blandan::IN_L));

		// The sends, before and after the fader, by the menu.
		set(par(0, Blandan::SEND_A), 1.f);
		set(par(0, Blandan::SEND_B), 1.f);
		set(par(0, Blandan::LEVEL), 0.f);
		m->preB = true;
		run(600);
		check(out(Blandan::SEND_A_L_OUTPUT) == 0.f && out(Blandan::SEND_B_L_OUTPUT) == 4.f && out(Blandan::SEND_B_R_OUTPUT) == 4.f,
			"send B set to before the fader: it carries on with the fader down, and send A does not");
		m->preB = false;
		set(par(0, Blandan::LEVEL), 0.75f);
		set(par(0, Blandan::SEND_A), 0.f);
		set(par(0, Blandan::SEND_B), 0.f);

		// The returns.
		plug(Blandan::RETURN_A_L_INPUT, 1.f);
		run(600);
		check(out(L) == 5.f && out(R) == 5.f, "RETURN A left alone goes to both sides");
		plug(Blandan::RETURN_A_R_INPUT, -1.f);
		plug(Blandan::RETURN_B_L_INPUT, 2.f);
		plug(Blandan::RETURN_B_R_INPUT, 2.f);
		set(Blandan::RETURN_B_PARAM, 0.5f);
		run(600);
		check(out(L) == 6.f && out(R) == 4.f, string::f("both returns, B at half (%.3f V and %.3f V)", out(L), out(R)));
		// The returns' level CV: a VCA over the knob.
		auto near = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
		plug(Blandan::RETURN_B_CV_INPUT, 0.f);
		run(600);
		check(near(out(L), 5.f) && near(out(R), 3.f), string::f("0 V at RETURN B's CV shuts it (%.3f V and %.3f V)", out(L), out(R)));
		plug(Blandan::RETURN_B_CV_INPUT, 5.f);
		run(600);
		check(near(out(L), 5.5f) && near(out(R), 3.5f), string::f("5 V is half of what the knob gives (%.3f V and %.3f V)", out(L), out(R)));
		plug(Blandan::RETURN_B_CV_INPUT, 12.f);
		run(600);
		check(near(out(L), 6.f) && near(out(R), 4.f), string::f("10 V and over is all of it (%.3f V and %.3f V)", out(L), out(R)));
		plug(Blandan::RETURN_A_CV_INPUT, -3.f);
		run(600);
		check(near(out(L), 5.f) && near(out(R), 5.f), string::f("RETURN A's CV shuts A, and a negative voltage is 0 V (%.3f V and %.3f V)", out(L), out(R)));
		unplug(Blandan::RETURN_A_CV_INPUT);
		unplug(Blandan::RETURN_B_CV_INPUT);
		run(600);
		check(out(L) == 6.f && out(R) == 4.f, "with the cables out, the knobs alone set the levels again");
		for (int i = Blandan::RETURN_A_L_INPUT; i <= Blandan::RETURN_B_R_INPUT; i++)
			unplug(i);
		set(Blandan::RETURN_B_PARAM, 1.f);

		// The desk's WEAR, by its knob and its jack.
		set(par(0, Blandan::HEAT), 1.f);
		set(Blandan::WEAR_PARAM, 0.f);
		run(600);
		check(out(L) == 4.f, "WEAR at nothing: a strip with HEAT at full is clean");
		plug(Blandan::WEAR_INPUT, 10.f);
		run(600);
		check(std::fabs(out(L) - 4.f) > 0.3f, string::f("10 V at WEAR's jack lets the heat through (%.3f V)", out(L)));
		unplug(Blandan::WEAR_INPUT);
		set(Blandan::WEAR_PARAM, 1.f);
		set(par(0, Blandan::HEAT), 0.f);

		// DUCK under the strip chosen in the menu.
		plug(in(1, Blandan::IN_L), 5.f);
		set(Blandan::DUCK_PARAM, 1.f);
		m->duckKey = 1;
		run(4800);
		check(std::fabs(out(L) - 5.f) < 0.01f, string::f("DUCK at full under strip 2 at 5 V: strip 1 is gone (%.3f V, all of it strip 2)", out(L)));
		m->duckKey = -1;
		run(4800);
		check(out(L) == 9.f, "ducking under nothing: both whole");
		set(Blandan::DUCK_PARAM, 0.f);
		unplug(in(1, Blandan::IN_L));

		// The master, SAG and OVERLOAD.
		set(Blandan::MASTER_PARAM, 1.f);
		run(600);
		check(std::fabs(out(L) - 8.f) < 1e-3f, string::f("the master at the top is +6 dB (%.3f V)", out(L)));
		// The master's level CV: a VCA over the fader.
		plug(Blandan::MASTER_CV_INPUT, 5.f);
		run(600);
		check(std::fabs(out(L) - 4.f) < 1e-3f, string::f("5 V at the master's CV is half of what the fader gives (%.3f V)", out(L)));
		plug(Blandan::MASTER_CV_INPUT, 0.f);
		run(600);
		check(out(L) == 0.f && out(R) == 0.f, string::f("0 V shuts the master (%.3f V)", out(L)));
		plug(Blandan::MASTER_CV_INPUT, -4.f);
		run(600);
		check(out(L) == 0.f, "a negative voltage is 0 V");
		plug(Blandan::MASTER_CV_INPUT, 12.f);
		run(600);
		check(std::fabs(out(L) - 8.f) < 1e-3f, string::f("10 V and over is all of it (%.3f V)", out(L)));
		unplug(Blandan::MASTER_CV_INPUT);
		run(600);
		check(std::fabs(out(L) - 8.f) < 1e-3f, "with the cable out, the fader alone sets the level again");
		set(Blandan::MASTER_PARAM, 0.75f);
		set(Blandan::SAG_PARAM, 1.f);
		plug(in(0, Blandan::IN_L), 8.f);
		run(48000);
		check(out(L) < 6.5f && m->mixer.sagNow() > 0.2f, string::f("SAG at full under a steady 8 V: it gives way (%.3f V, meter %.2f)", out(L), m->mixer.sagNow()));
		set(Blandan::SAG_PARAM, 0.f);
		set(Blandan::OVERLOAD_PARAM, 1.f);
		plug(in(0, Blandan::IN_L), 1.f);
		run(600);
		check(out(L) > 3.f && out(L) <= 10.f, string::f("OVERLOAD at full: 1 V becomes %.3f V", out(L)));
		set(Blandan::OVERLOAD_PARAM, 0.f);

		// Scenes. The controls themselves are moved.
		fresh();
		run(64);
		set(Blandan::GLIDE_PARAM, 0.f);
		set(par(2, Blandan::LEVEL), 0.2f);
		set(par(2, Blandan::PAN), -1.f);
		set(par(7, Blandan::MUTE), 1.f);
		set(par(7, Blandan::WOW), 0.6f);
		set(par(7, Blandan::SOLO), 1.f);
		set(Blandan::STORE_PARAM, 0.f);
		run(64);
		set(Blandan::STORE_PARAM, 1.f);
		run(64);
		set(Blandan::STORE_PARAM, 0.f);
		run(64);
		check(m->scenes.scene[0].v[2][V_LEVEL] == 0.2f && m->scenes.scene[0].v[7][V_MUTE] == 1.f, "STORE writes the desk to the scene SCENE is at");
		set(Blandan::SCENE_PARAM, 2.f);
		run(64);
		check(get(par(2, Blandan::LEVEL)) == 0.75f && get(par(2, Blandan::PAN)) == 0.f && get(par(7, Blandan::MUTE)) == 0.f && get(par(7, Blandan::WOW)) == 0.f,
			"SCENE turned to 2, which is empty: the faders and knobs themselves go back to where they start");
		check(get(par(7, Blandan::SOLO)) == 1.f, "SOLO is not part of a scene and stays");
		check(m->sceneShown == 1, "and the panel says 2");
		set(Blandan::SCENE_PARAM, 1.f);
		run(64);
		check(get(par(2, Blandan::LEVEL)) == 0.2f && get(par(2, Blandan::PAN)) == -1.f && get(par(7, Blandan::MUTE)) == 1.f && get(par(7, Blandan::WOW)) == 0.6f,
			"back to 1: the mix stored there");
		plug(Blandan::SCENE_INPUT, 0.5f);
		run(64);
		check(std::fabs(get(par(2, Blandan::LEVEL)) - 0.475f) < 1e-5f && std::fabs(get(par(2, Blandan::PAN)) + 0.5f) < 1e-5f,
			string::f("0.5 V at SCENE's jack: half way to scene 2 (the fader at %.3f)", get(par(2, Blandan::LEVEL))));
		plug(Blandan::SCENE_INPUT, 1.f);
		run(64);
		set(Blandan::GLIDE_PARAM, std::sqrt(0.05f)); // half a second
		plug(Blandan::SCENE_INPUT, 0.f);
		run(12000);
		float half = get(par(2, Blandan::LEVEL));
		run(12100);
		check(std::fabs(half - 0.475f) < 0.01f && get(par(2, Blandan::LEVEL)) == 0.2f,
			string::f("with GLIDE at half a second, the fader is half way after a quarter (%.3f) and there after a half", half));
		set(par(2, Blandan::LEVEL), 0.6f);
		run(4800);
		check(get(par(2, Blandan::LEVEL)) == 0.6f, "once there, a fader moved by hand stays where it is put");
		unplug(Blandan::SCENE_INPUT);

		// Saved and loaded.
		m->target[3] = Blandan::T_DIRT;
		m->duckKey = 11;
		m->preA = true;
		json_t* saved = m->dataToJson();
		Mix kept = m->scenes.scene[0];
		m->onReset();
		check(m->target[3] == Blandan::T_PAN && m->duckKey == -1 && !m->preA && m->scenes.scene[0].v[2][V_LEVEL] == 0.75f, "initialised, the scenes and the menus' choices are as they start");
		m->dataFromJson(saved);
		json_decref(saved);
		check(std::memcmp(&kept, &m->scenes.scene[0], sizeof kept) == 0, "saved and loaded, a scene is what it was");
		check(m->target[3] == Blandan::T_DIRT && m->duckKey == 11 && m->preA && !m->preB, "and so are the menus' choices");

		// Everything at once.
		fresh();
		for (int s = 0; s < STRIPS; s++) {
			plug(in(s, Blandan::IN_L), 10.f);
			plug(in(s, Blandan::IN_R), -10.f);
			plug(in(s, Blandan::CV), 10.f);
			m->target[s] = s % Blandan::TARGETS;
			for (int k : {Blandan::LEVEL, Blandan::SEND_A, Blandan::SEND_B, Blandan::LOW_CUT, Blandan::HIGH_CUT, Blandan::DRIFT, Blandan::WOW, Blandan::HEAT, Blandan::DIRT})
				set(par(s, k), 1.f);
		}
		for (int k : {Blandan::BLEED_PARAM, Blandan::SAG_PARAM, Blandan::DUCK_PARAM, Blandan::OVERLOAD_PARAM, Blandan::MASTER_PARAM})
			set(k, 1.f);
		m->duckKey = 0;
		bool finite = true;
		float most = 0.f;
		for (int i = 0; i < 48000; i++) {
			finite = finite && run(1);
			most = std::max(most, std::max(std::fabs(out(L)), std::fabs(out(R))));
			for (int k = 0; k < 4; k++)
				most = std::max(most, std::fabs(out(Blandan::SEND_A_L_OUTPUT + k)));
		}
		check(finite && most <= CEILING, string::f("every strip full of 10 V and every control at its top: numbers, none over %.0f V (%.2f V)", CEILING, most));

		fresh();
		m->mixer.setSampleRate(APP->engine->getSampleRate());
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelBlandan = createModel<Blandan, BlandanWidget>("Blandan");
