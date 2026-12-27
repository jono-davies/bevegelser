// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Scræf: a spring tank made in code, so that what a real one does when it
// is mistreated can be played: the springs are struck, go slack, meet the
// case, and have a hand laid on them. The engine is in src/scraef/, with no
// Rack code; this is the module around it, its screen and its panel.
#include "plugin.hpp"
#include "scraef/Tank.hpp"
#include "wanian/Wanian.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

std::string timeText(float seconds) { return seconds < 1.f ? string::f("%.0f ms", 1000.f * seconds) : string::f("%.2f s", seconds); }

const float STRENGTHS[4] = {0.25f, 0.5f, 0.75f, 1.f}; // how hard the button strikes

} // namespace

struct Scraef : Module {
	enum ParamId {
		TENSION_PARAM, GIVE_PARAM, DECAY_PARAM, DRIVE_PARAM, FEED_PARAM, MIX_PARAM,
		SPREAD_PARAM, WIDTH_PARAM, SWAY_PARAM, RECOVER_PARAM, DAMP_PARAM, CASE_PARAM,
		SPRINGS_PARAM, WHERE_PARAM, GRIP_PARAM, STRIKE_PARAM, HAND_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		IN_L_INPUT, IN_R_INPUT, STRIKE_INPUT, STRIKE_1_INPUT, STRIKE_2_INPUT, STRIKE_3_INPUT, HAND_INPUT,
		TENSION_INPUT, GIVE_INPUT, DECAY_INPUT, DRIVE_INPUT, FEED_INPUT, MIX_INPUT,
		INPUTS_LEN
	};
	enum OutputId { OUT_L_OUTPUT, OUT_R_OUTPUT, SPRING_1_OUTPUT, SPRING_2_OUTPUT, SPRING_3_OUTPUT, MOTION_OUTPUT, CLASH_OUTPUT, OUTPUTS_LEN };
	enum LightId { STRIKE_LIGHT, HAND_LIGHT, CLASH_LIGHT, LIGHTS_LEN };

	struct TensionQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float oct = scraef::tensionOctaves(getValue());
			const float trip = 1000.f * scraef::TRIP * std::pow(2.f, -oct);
			if (std::fabs(oct) < 0.01f)
				return string::f("as it comes: about %.0f ms there and back", trip);
			return string::f(oct > 0.f ? "%.2f octaves tighter: about %.0f ms there and back" : "%.2f octaves slacker: about %.0f ms there and back", std::fabs(oct), trip);
		}
	};
	struct DecayQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return timeText(scraef::decaySeconds(getValue())); }
	};
	struct DriveQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.2f times", scraef::driveGain(getValue())); }
	};
	struct CaseQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("a spring thrown %.1f V meets it", scraef::wallVolts(getValue())); }
	};
	struct GripQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return "a tail is gone in " + timeText(scraef::handSeconds(getValue())); }
	};
	struct RecoverQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return timeText(wanian::recoverSeconds(getValue())); }
	};
	struct WhereQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "at the end";
			return string::f("%.0f%% of the way to the middle", 100.f * v);
		}
	};
	struct SpreadQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "all three the same";
			return string::f("the longest %.2f times the shortest", std::pow(2.f, scraef::WIDEST * v));
		}
	};

	scraef::Tank tank;
	scraef::Controls controls;
	scraef::Input in;
	scraef::Output out;

	std::atomic<int> strength{1}; // how hard the STRIKE button strikes: kept with the patch

	int strikeGate[4] = {-1, -1, -1, -1}; // the four STRIKE jacks as last seen: -1 before they have been
	bool handGate = false, strikeButton = false;
	dsp::PulseGenerator clashPulse;
	float clashShown = 0.f, strikeShown = 0.f;
	int lightDivider = 0;

	Scraef() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<TensionQuantity>(TENSION_PARAM, -1.f, 1.f, 0.f, "Tension: how tight the springs are. Slack is slow, low and dark; tight is quick and bright");
		configParam(GIVE_PARAM, 0.f, 1.f, 0.f, "Give: how much the springs slacken when they are worked hard", "%", 0.f, 100.f);
		configParam<DecayQuantity>(DECAY_PARAM, 0.f, 1.f, 0.5372f, "Decay: how long the springs ring");
		configParam<DriveQuantity>(DRIVE_PARAM, 0.f, 1.f, 0.4f, "Drive: how hard the sound is put into the springs");
		configParam(FEED_PARAM, 0.f, 1.f, 0.f, "Feed: the pickups back to the driver. Far enough up, the tank holds itself up", "%", 0.f, 100.f);
		configParam(MIX_PARAM, 0.f, 1.f, 1.f, "Mix: from the sound alone, through both whole at the middle, to the tank alone", "%", 0.f, 100.f);
		configParam<SpreadQuantity>(SPREAD_PARAM, 0.f, 1.f, 0.48f, "Spread: how unlike the three springs are");
		configParam(WIDTH_PARAM, 0.f, 1.f, 1.f, "Width: the springs set out from left to right at OUT", "%", 0.f, 100.f);
		configParam(SWAY_PARAM, 0.f, 1.f, 0.25f, "Sway: how much a spring's length wanders, more the slacker it is", "%", 0.f, 100.f);
		configParam<RecoverQuantity>(RECOVER_PARAM, 0.f, 1.f, 0.5f, "Recover: how long springs that have given take to come back");
		configParam(DAMP_PARAM, 0.f, 1.f, 0.5f, "Damp: how fast the top of the sound dies beside the bottom", "%", 0.f, 100.f);
		configParam<CaseQuantity>(CASE_PARAM, 0.f, 1.f, 0.3758f, "Case: how near the wall of the tank is");
		configSwitch(SPRINGS_PARAM, 0.f, 2.f, 2.f, "Springs in the tank", {"One", "Two", "Three"});
		configParam<WhereQuantity>(WHERE_PARAM, 0.f, 1.f, 0.f, "Where a blow lands on the spring");
		configParam<GripQuantity>(GRIP_PARAM, 0.f, 1.f, 1.f, "Grip: how firmly the hand damps the springs");
		configButton(STRIKE_PARAM, "Strike all three springs");
		configButton(HAND_PARAM, "Hand: while it is held the springs are damped");
		configInput(IN_L_INPUT, "Left");
		configInput(IN_R_INPUT, "Right (takes the left when it has no cable)");
		configInput(STRIKE_INPUT, "Strike: a trigger throws all three springs; its height is how hard (10 V is full)");
		configInput(STRIKE_1_INPUT, "Strike the first spring alone");
		configInput(STRIKE_2_INPUT, "Strike the second spring alone");
		configInput(STRIKE_3_INPUT, "Strike the third spring alone");
		configInput(HAND_INPUT, "Hand gate: while high the springs are damped");
		configInput(TENSION_INPUT, "Tension, 1 V/oct: a volt up halves the time there and back");
		configInput(GIVE_INPUT, "Give CV: 0 to 10 V across the knob, added to it");
		configInput(DECAY_INPUT, "Decay CV: 0 to 10 V across the knob, added to it");
		configInput(DRIVE_INPUT, "Drive CV: 0 to 10 V across the knob, added to it");
		configInput(FEED_INPUT, "Feed CV: 0 to 10 V across the knob, added to it");
		configInput(MIX_INPUT, "Mix CV: 0 to 10 V across the knob, added to it");
		configOutput(OUT_L_OUTPUT, "The sound and the tank, left");
		configOutput(OUT_R_OUTPUT, "The sound and the tank, right");
		configOutput(SPRING_1_OUTPUT, "The first spring alone");
		configOutput(SPRING_2_OUTPUT, "The second spring alone");
		configOutput(SPRING_3_OUTPUT, "The third spring alone");
		configOutput(MOTION_OUTPUT, "Motion: how hard the springs are moving, 0 to 10 V");
		configOutput(CLASH_OUTPUT, "Clash: a trigger each time a spring meets the case");
		configBypass(IN_L_INPUT, OUT_L_OUTPUT);
		configBypass(IN_R_INPUT, OUT_R_OUTPUT);
		paramQuantities[SPRINGS_PARAM]->randomizeEnabled = false;
		paramQuantities[STRIKE_PARAM]->randomizeEnabled = false;
		paramQuantities[HAND_PARAM]->randomizeEnabled = false;
	}

	void onReset() override {
		strength.store(1);
		for (int i = 0; i < 4; i++)
			strikeGate[i] = -1;
		tank.reset();
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "strength", json_integer(strength.load()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		if (json_t* j = json_object_get(root, "strength"))
			strength.store(clamp((int) json_integer_value(j), 0, 3));
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override { tank.setRate(e.sampleRate); }

	float knob(int param, int input) { return clamp(params[param].getValue() + inputs[input].getVoltage() / 10.f, 0.f, 1.f); }

	void process(const ProcessArgs& args) override {
		if (!tank.ready || tank.rate != args.sampleRate)
			tank.setRate(args.sampleRate); // where the engine has not said the rate changed

		scraef::Controls& c = controls;
		c.tension = scraef::tensionOctaves(params[TENSION_PARAM].getValue());
		c.bend = clamp(inputs[TENSION_INPUT].getVoltage(), -10.f, 10.f);
		c.give = knob(GIVE_PARAM, GIVE_INPUT);
		c.recover = params[RECOVER_PARAM].getValue();
		c.decay = scraef::decaySeconds(knob(DECAY_PARAM, DECAY_INPUT));
		c.damp = params[DAMP_PARAM].getValue();
		c.drive = scraef::driveGain(knob(DRIVE_PARAM, DRIVE_INPUT));
		c.wall = scraef::wallVolts(params[CASE_PARAM].getValue());
		c.feed = knob(FEED_PARAM, FEED_INPUT);
		c.where = params[WHERE_PARAM].getValue();
		c.hand = params[GRIP_PARAM].getValue();
		handGate = high(handGate, inputs[HAND_INPUT].getVoltage());
		c.handOn = handGate || params[HAND_PARAM].getValue() > 0.5f;
		c.springs = 1 + clamp((int) std::lround(params[SPRINGS_PARAM].getValue()), 0, 2);
		c.spread = params[SPREAD_PARAM].getValue();
		c.sway = params[SWAY_PARAM].getValue();
		c.width = params[WIDTH_PARAM].getValue();
		c.mix = knob(MIX_PARAM, MIX_INPUT);

		// the blows: the button, the jack for all three, and a jack for each.
		// A jack found high when first seen is not a blow.
		float blow[scraef::SPRINGS] = {0.f, 0.f, 0.f};
		const bool pressed = params[STRIKE_PARAM].getValue() > 0.5f;
		if (pressed && !strikeButton)
			for (int k = 0; k < scraef::SPRINGS; k++)
				blow[k] = STRENGTHS[clamp(strength.load(std::memory_order_relaxed), 0, 3)];
		strikeButton = pressed;
		for (int j = 0; j < 4; j++) {
			Input& jack = inputs[STRIKE_INPUT + j];
			const bool there = jack.isConnected();
			const float volts = jack.getVoltage();
			const bool now = there && high(strikeGate[j] > 0, volts);
			if (strikeGate[j] == 0 && now) {
				const float hard = clamp(volts / 10.f, 0.05f, 1.f);
				for (int k = 0; k < scraef::SPRINGS; k++)
					if (j == 0 || j == k + 1)
						blow[k] = std::max(blow[k], hard);
			}
			strikeGate[j] = there ? (int) now : -1;
		}
		bool struck = false;
		for (int k = 0; k < scraef::SPRINGS; k++) {
			in.strike[k] = blow[k];
			struck = struck || blow[k] > 0.f;
		}
		if (struck)
			strikeShown = 1.f;

		in.left = inputs[IN_L_INPUT].getVoltageSum();
		in.right = inputs[IN_R_INPUT].isConnected() ? inputs[IN_R_INPUT].getVoltageSum() : in.left;

		tank.process(c, in, out);

		if (out.clash) {
			clashPulse.trigger(1e-3f);
			clashShown = 1.f;
		}
		outputs[OUT_L_OUTPUT].setVoltage(out.left);
		outputs[OUT_R_OUTPUT].setVoltage(out.right);
		for (int k = 0; k < scraef::SPRINGS; k++)
			outputs[SPRING_1_OUTPUT + k].setVoltage(out.spring[k]);
		outputs[MOTION_OUTPUT].setVoltage(out.motion);
		outputs[CLASH_OUTPUT].setVoltage(clashPulse.process(args.sampleTime) ? 10.f : 0.f);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			const float fall = 64.f * args.sampleTime / 0.12f;
			lights[STRIKE_LIGHT].setBrightness(strikeShown);
			lights[HAND_LIGHT].setBrightness(c.handOn ? 1.f : 0.f);
			lights[CLASH_LIGHT].setBrightness(clashShown);
			strikeShown = std::max(0.f, strikeShown - fall);
			clashShown = std::max(0.f, clashShown - fall);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TSBoneLight : TBase {
	TSBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TSBloodLight : TBase {
	TSBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 510 by 380, 34 HP). The screen
// under the title; eight columns: the six large knobs with a jack under
// each, then SPREAD and WIDTH; under them the small knobs, the SPRINGS
// switch, and HAND with its jack and GRIP; then the sound in, STRIKE with
// its button, a jack to strike each spring, and under those on the plate
// each spring's own output.
inline float col(float i) { return 40.f + 61.4f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 482.f, SCREEN_H = 66.f;
const float Y_A = 140.f, Y_CV = 176.f, Y_B = 229.f, Y_C = 281.f, ROW = 340.f;

struct ScraefScreen : TransparentWidget {
	Scraef* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		// what there is to show: as the module has it, or as a new one would
		int count = 3;
		float oct[scraef::SPRINGS] = {0.f, 0.f, 0.f}, reach[scraef::SPRINGS] = {0.f, 0.f, 0.f};
		float trip[scraef::SPRINGS] = {0.0323f, 0.0403f, 0.0547f};
		bool touching[scraef::SPRINGS] = {false, false, false};
		float top = scraef::TOP, hand = 0.f, droop = 0.f;
		bool holds = false;
		if (module) {
			const scraef::Tank& t = module->tank;
			count = clamp(module->controls.springs, 1, scraef::SPRINGS);
			for (int k = 0; k < scraef::SPRINGS; k++) {
				oct[k] = t.octavesNow(k);
				reach[k] = t.reach(k);
				touching[k] = t.touching(k);
				trip[k] = t.tripSeconds(k);
			}
			top = t.top(0);
			hand = t.handNow();
			droop = module->out.droop;
			holds = t.holdsItselfUp();
		}

		// the case, the driver at the left and the pickups at the right
		const float left = 22.f, right = w - 22.f, roof = 20.f, floor = h - 5.f;
		nvgBeginPath(vg);
		nvgMoveTo(vg, 8.f, roof);
		nvgLineTo(vg, w - 8.f, roof);
		nvgMoveTo(vg, 8.f, floor);
		nvgLineTo(vg, w - 8.f, floor);
		nvgStrokeColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 0x60));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		nvgBeginPath(vg);
		nvgRect(vg, left - 8.f, roof + 3.f, 4.f, floor - roof - 6.f);
		nvgRect(vg, right + 4.f, roof + 3.f, 4.f, floor - roof - 6.f);
		nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 0x90));
		nvgFill(vg);

		// the springs: closer wound and straight when tight, opened out and
		// hanging when slack, shaking as far as they are thrown
		const double time = system::getTime();
		const float room = (floor - roof) / 3.f;
		for (int k = 0; k < count; k++) {
			const float y0 = roof + room * (k + 0.5f) + (count == 1 ? room : (count == 2 ? room * 0.5f : 0.f));
			const float slack = clamp(-oct[k] / scraef::SLACK, 0.f, 1.f);
			const float turns = clamp(62.f * std::pow(2.f, 0.5f * oct[k]) * (0.85f + 0.15f * k), 12.f, 130.f);
			const float coil = 2.3f + 1.4f * slack;
			const float thrown = clamp(reach[k], 0.f, 1.2f);
			const float hang = 4.5f * slack;
			const int points = (int) (turns * 14.f);
			nvgBeginPath(vg);
			for (int i = 0; i <= points; i++) {
				const float u = (float) i / points;
				const float x = left + coil + (right - left - 2.f * coil) * u - coil * std::cos(2.f * M_PI * turns * u);
				const float shake = thrown * (room * 0.5f - coil - 0.5f) * std::sin(2.f * M_PI * (2.5f * u - (float) std::fmod(time * (5.0 + k), 1.0))) * std::sin(M_PI * u);
				float y = y0 + hang * 4.f * u * (1.f - u) + shake + coil * std::sin(2.f * M_PI * turns * u);
				// a hand holds them where it lies
				if (hand > 0.01f) {
					const float near = std::exp(-std::pow((u - 0.62f) / 0.07f, 2.f));
					y = y + (y0 - y) * hand * near * 0.8f;
				}
				if (i == 0)
					nvgMoveTo(vg, x, y);
				else
					nvgLineTo(vg, x, y);
			}
			nvgStrokeColor(vg, touching[k] ? blood : bone);
			nvgStrokeWidth(vg, 0.9f);
			nvgStroke(vg);
		}
		if (hand > 0.01f) {
			const float x = left + (right - left) * 0.62f;
			nvgBeginPath(vg);
			nvgRoundedRect(vg, x - 3.5f, roof + 2.f, 7.f, floor - roof - 4.f, 2.f);
			nvgFillColor(vg, nvgRGBA(0xd8, 0xd3, 0xc6, (unsigned char) (200.f * hand)));
			nvgFill(vg);
		}

		// the line of words: how long each spring is and what it passes; in red what is not as it is at rest
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgFontSize(vg, 7.5f);
			nvgTextLetterSpacing(vg, 1.2f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			std::string trips;
			for (int k = 0; k < count; k++)
				trips += string::f(k ? "  %.0f" : "%.0f", 1000.f * trip[k]);
			trips += " MS";
			nvgFillColor(vg, bone);
			float after = nvgText(vg, 8.f, 13.5f, trips.c_str(), NULL);
			nvgFillColor(vg, ash);
			after = nvgText(vg, after + 12.f, 13.5f, top >= 1000.f ? string::f("TO %.1f KHZ", top / 1000.f).c_str() : string::f("TO %.0f HZ", top).c_str(), NULL);
			nvgFillColor(vg, blood);
			if (droop > 0.02f)
				after = nvgText(vg, after + 12.f, 13.5f, string::f("GIVEN %.1f OCT", scraef::GIVE_OCTAVES * droop).c_str(), NULL);
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			if (hand > 0.5f)
				nvgText(vg, w - 8.f, 13.5f, "HELD", NULL);
			else if (holds)
				nvgText(vg, w - 8.f, 13.5f, "HOLDS ITSELF UP", NULL);
		}
		nvgResetScissor(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgStrokeColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		nvgRestore(vg);
	}
};

struct ScraefLabels : TransparentWidget {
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
				const float w = 56.f, h = w * ih / iw;
				const float x = 0.5f * (col(6) + col(7)) - w / 2.f, y = Y_C - 4.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "SCR\xc3\x86" "F", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "SPRING TANK", NULL);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const tops[8] = {"TENSION", "GIVE", "DECAY", "DRIVE", "FEED", "MIX", "SPREAD", "WIDTH"};
		for (int i = 0; i < 8; i++)
			nvgText(vg, col(i) + 0.75f, Y_A - 21.f, tops[i], NULL);
		static const char* const unders[8] = {"SWAY", "RECOVER", "DAMP", "CASE", "SPRINGS", "WHERE", "HAND", "GRIP"};
		for (int i = 0; i < 8; i++)
			nvgText(vg, col(i) + 0.75f, Y_B - 18.f, unders[i], NULL);
		static const char* const ins[6] = {"IN L", "IN R", "STRIKE", "STRIKE 1", "STRIKE 2", "STRIKE 3"};
		for (int i = 0; i < 6; i++)
			nvgText(vg, col(i) + 0.75f, Y_C - 17.f, ins[i], NULL);
		// what TENSION's jack is, and the switch's places
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, col(0) + 0.5f, Y_CV + 20.f, "V/OCT", NULL);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, col(4) + 4.f, Y_B - 9.f, "3", NULL);
		nvgText(vg, col(4) + 4.f, Y_B + 0.5f, "2", NULL);
		nvgText(vg, col(4) + 4.f, Y_B + 10.f, "1", NULL);

		// The outputs, on the bone plate: each spring's under the jack that strikes it.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const outs[8] = {"OUT L", "OUT R", "", "SPRING 1", "SPRING 2", "SPRING 3", "MOTION", "CLASH"};
		for (int i = 0; i < 8; i++)
			nvgText(vg, col(i) + 0.6f, ROW - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct ScraefWidget : ModuleWidget {
	ScraefWidget(Scraef* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Scraef.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		ScraefLabels* labels = new ScraefLabels;
		labels->box.size = box.size;
		addChild(labels);

		ScraefScreen* screen = new ScraefScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		// the six large knobs, a jack under each; then SPREAD and WIDTH
		static const int big[6] = {Scraef::TENSION_PARAM, Scraef::GIVE_PARAM, Scraef::DECAY_PARAM, Scraef::DRIVE_PARAM, Scraef::FEED_PARAM, Scraef::MIX_PARAM};
		static const int jack[6] = {Scraef::TENSION_INPUT, Scraef::GIVE_INPUT, Scraef::DECAY_INPUT, Scraef::DRIVE_INPUT, Scraef::FEED_INPUT, Scraef::MIX_INPUT};
		for (int i = 0; i < 6; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(i), Y_A), module, big[i]));
			addInput(createInputCentered<PJ301MPort>(Vec(col(i), Y_CV), module, jack[i]));
		}
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(6), Y_A), module, Scraef::SPREAD_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(7), Y_A), module, Scraef::WIDTH_PARAM));

		// under them
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(0), Y_B), module, Scraef::SWAY_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(1), Y_B), module, Scraef::RECOVER_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(2), Y_B), module, Scraef::DAMP_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(3), Y_B), module, Scraef::CASE_PARAM));
		addParam(createParamCentered<CKSSThree>(Vec(col(4) - 8.f, Y_B), module, Scraef::SPRINGS_PARAM));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(5), Y_B), module, Scraef::WHERE_PARAM));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TSBoneLight<>>>>(Vec(col(6) - 15.f, Y_B), module, Scraef::HAND_PARAM, Scraef::HAND_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(6) + 13.f, Y_B), module, Scraef::HAND_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(7), Y_B), module, Scraef::GRIP_PARAM));

		// the sound in, and the blows
		addInput(createInputCentered<PJ301MPort>(Vec(col(0), Y_C), module, Scraef::IN_L_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(1), Y_C), module, Scraef::IN_R_INPUT));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TSBoneLight<>>>>(Vec(col(2) - 15.f, Y_C), module, Scraef::STRIKE_PARAM, Scraef::STRIKE_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(2) + 13.f, Y_C), module, Scraef::STRIKE_INPUT));
		for (int k = 0; k < 3; k++)
			addInput(createInputCentered<PJ301MPort>(Vec(col(3 + k), Y_C), module, Scraef::STRIKE_1_INPUT + k));

		addOutput(createOutputCentered<PJ301MPort>(Vec(col(0), ROW), module, Scraef::OUT_L_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(1), ROW), module, Scraef::OUT_R_OUTPUT));
		for (int k = 0; k < 3; k++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(col(3 + k), ROW), module, Scraef::SPRING_1_OUTPUT + k));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(6), ROW), module, Scraef::MOTION_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(7), ROW), module, Scraef::CLASH_OUTPUT));
		addChild(createLightCentered<SmallSimpleLight<TSBloodLight<>>>(Vec(col(7) + 19.f, ROW), module, Scraef::CLASH_LIGHT));
	}

	void appendContextMenu(Menu* menu) override {
		Scraef* m = dynamic_cast<Scraef*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("The STRIKE button strikes", {"Softly (a quarter)", "Middling (half)", "Hard (three quarters)", "As hard as it can"},
			[=]() { return (size_t) m->strength.load(); },
			[=](size_t i) { m->strength.store((int) i); }));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Scraef* m = dynamic_cast<Scraef*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Scraef* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to scraef-selftest.log in the Rack user folder.
void ScraefWidget::selfTest(Scraef* m) {
	FILE* log = std::fopen(asset::user("scraef-selftest.log").c_str(), "w");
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
	auto at = [&](double seconds) { return (long) (seconds * RATE + 0.5); };
	bool finite = true;
	float hz = 0.f; // a 5 V tone at IN L while this is over 0
	double turns = 0.0;
	std::vector<float> rec[Scraef::OUTPUTS_LEN];
	auto step = [&]() {
		if (m->inputs[Scraef::IN_L_INPUT].channels > 0 && hz >= 0.f) {
			m->inputs[Scraef::IN_L_INPUT].setVoltage(hz > 0.f ? 5.f * (float) std::sin(2.0 * M_PI * turns) : 0.f);
			turns += hz / RATE;
		}
		m->process(args);
		args.frame++;
		for (int o = 0; o < Scraef::OUTPUTS_LEN; o++) {
			finite = finite && std::isfinite(volts(o));
			rec[o].push_back(volts(o));
		}
	};
	auto run = [&](double seconds) {
		for (long i = 0; i < at(seconds); i++)
			step();
	};
	auto forget = [&]() {
		for (int o = 0; o < Scraef::OUTPUTS_LEN; o++)
			rec[o].clear();
	};
	auto fresh = [&]() {
		// everything as it comes, nothing patched but IN L and the outputs, and the springs still
		for (int p = 0; p < Scraef::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Scraef::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Scraef::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		m->onReset();
		m->strikeButton = false;
		m->handGate = false;
		plug(Scraef::IN_L_INPUT, 0.f);
		hz = 0.f;
		turns = 0.0;
		run(0.01);
		forget();
	};
	auto peak = [&](int output, double from, double to) {
		float p = 0.f;
		for (long i = at(from); i < at(to) && i < (long) rec[output].size(); i++)
			p = std::max(p, std::fabs(rec[output][(size_t) i]));
		return p;
	};
	auto rms = [&](int output, double from, double to) {
		double sum = 0;
		long a = at(from), b = std::min((long) rec[output].size(), at(to));
		for (long i = a; i < b; i++)
			sum += (double) rec[output][(size_t) i] * rec[output][(size_t) i];
		return b > a ? (float) std::sqrt(sum / (b - a)) : 0.f;
	};
	auto press = [&](int param) {
		set(param, 1.f);
		step();
		set(param, 0.f);
	};
	auto trigger = [&](int input, float height) {
		plug(input, 0.f);
		step();
		plug(input, height);
		run(0.001);
		plug(input, 0.f);
	};
	const int S1 = Scraef::SPRING_1_OUTPUT, L = Scraef::OUT_L_OUTPUT, R = Scraef::OUT_R_OUTPUT;

	// --- as it comes
	fresh();
	auto shown = [&](int p) { return m->paramQuantities[p]->getDisplayValueString(); };
	check(shown(Scraef::TENSION_PARAM) == "as it comes: about 42 ms there and back", "TENSION as it comes reads: " + shown(Scraef::TENSION_PARAM));
	check(shown(Scraef::DECAY_PARAM) == "2.50 s", "DECAY as it comes reads " + shown(Scraef::DECAY_PARAM));
	check(shown(Scraef::DRIVE_PARAM) == "1.00 times", "DRIVE as it comes reads " + shown(Scraef::DRIVE_PARAM));
	check(shown(Scraef::CASE_PARAM) == "a spring thrown 15.0 V meets it", "CASE as it comes reads: " + shown(Scraef::CASE_PARAM));
	check(shown(Scraef::GRIP_PARAM) == "a tail is gone in 30 ms", "GRIP as it comes reads: " + shown(Scraef::GRIP_PARAM));
	check(shown(Scraef::RECOVER_PARAM) == "2.00 s", "RECOVER as it comes reads " + shown(Scraef::RECOVER_PARAM));
	check(shown(Scraef::SPRINGS_PARAM) == "Three", "SPRINGS as it comes reads " + shown(Scraef::SPRINGS_PARAM));
	run(0.3);
	check(peak(L, 0.0, 0.3) == 0.f && peak(R, 0.0, 0.3) == 0.f, "nothing in, nothing out");
	check(std::fabs(m->tank.tripSeconds(1) - 0.0403f) < 0.0005f, string::f("the middle spring's trip is %.1f ms", 1000.f * m->tank.tripSeconds(1)));

	// --- a sound through it: MIX as it comes is all tank
	fresh();
	hz = 440.f;
	run(0.5);
	hz = 0.f;
	run(1.0);
	check(peak(L, 0.0, 0.005) == 0.f, "MIX as it comes is all tank: none of the sound itself at OUT");
	check(rms(L, 0.2, 0.5) > 0.3f && rms(R, 0.2, 0.5) > 0.3f, string::f("a tone at IN L is in the tank at both sides (%.2f V and %.2f V; IN R takes IN L)", rms(L, 0.2, 0.5), rms(R, 0.2, 0.5)));
	check(rms(L, 0.7, 0.9) > 0.02f && rms(L, 0.7, 0.9) < rms(L, 0.2, 0.5), "and it rings on after the tone stops");
	check(rms(S1, 0.2, 0.5) > 0.1f && rms(S1 + 1, 0.2, 0.5) > 0.1f && rms(S1 + 2, 0.2, 0.5) > 0.1f, "each spring is at its own jack");
	check(peak(Scraef::MOTION_OUTPUT, 0.2, 0.5) > 0.5f && rec[Scraef::MOTION_OUTPUT].back() < peak(Scraef::MOTION_OUTPUT, 0.2, 0.5), string::f("MOTION follows it (%.2f V while it sounds, %.3f V a second after)", peak(Scraef::MOTION_OUTPUT, 0.2, 0.5), rec[Scraef::MOTION_OUTPUT].back()));
	set(Scraef::MIX_PARAM, 0.f);
	hz = 440.f;
	forget();
	run(0.05);
	check(std::fabs(peak(L, 0.0, 0.05) - 5.f) < 0.01f, "MIX right down: the sound as it came in");
	set(Scraef::MIX_PARAM, 0.f);
	plug(Scraef::MIX_INPUT, 10.f);
	run(0.01);
	check(m->controls.mix == 1.f, "and 10 V at MIX's jack takes it right up");

	// --- STRIKE: the button, its jack, and a jack for each spring
	fresh();
	press(Scraef::STRIKE_PARAM);
	run(0.5);
	check(peak(L, 0.0, 0.2) > 0.5f && peak(S1, 0.0, 0.2) > 0.5f && peak(S1 + 2, 0.0, 0.2) > 0.5f, string::f("the STRIKE button throws all three springs (%.2f V at OUT)", peak(L, 0.0, 0.2)));
	check(m->lights[Scraef::STRIKE_LIGHT].getBrightness() == 0.f && peak(Scraef::CLASH_OUTPUT, 0.0, 0.5) == 0.f, "at its middling strength it does not reach the case, and its light has gone out again");
	const float middling = rms(S1 + 1, 0.0, 0.3);
	fresh();
	m->strength.store(3);
	press(Scraef::STRIKE_PARAM);
	run(0.002);
	const float lit = m->lights[Scraef::STRIKE_LIGHT].getBrightness();
	run(0.5);
	check(peak(Scraef::CLASH_OUTPUT, 0.0, 0.5) > 9.f, "as hard as it can (the menu): the springs meet the case, and CLASH fires");
	check(lit > 0.9f, "the button's light comes on with the blow");
	{
		// a clash is a 1 ms trigger
		long longest = 0, runLength = 0;
		for (float v : rec[Scraef::CLASH_OUTPUT]) {
			runLength = v > 5.f ? runLength + 1 : 0;
			longest = std::max(longest, runLength);
		}
		check(longest >= 40 && longest <= 3 * 48 + 2, string::f("CLASH's pulses are about a millisecond (%ld samples the longest run)", longest));
	}
	m->strength.store(1);
	fresh();
	trigger(Scraef::STRIKE_INPUT, 5.f);
	run(0.5);
	const float byJack = rms(S1 + 1, 0.0, 0.3);
	check(byJack > 0.7f * middling && byJack < 1.4f * middling, string::f("a 5 V trigger at STRIKE is half strength, as the button is (%.3f V against %.3f V)", byJack, middling));
	fresh();
	trigger(Scraef::STRIKE_INPUT, 2.5f);
	run(0.5);
	check(rms(S1 + 1, 0.0, 0.3) < 0.75f * byJack && rms(S1 + 1, 0.0, 0.3) > 0.2f * byJack, "and a 2.5 V one is softer");
	for (int k = 0; k < 3; k++) {
		fresh();
		trigger(Scraef::STRIKE_1_INPUT + k, 5.f);
		run(0.3);
		bool only = peak(S1 + k, 0.0, 0.3) > 0.5f;
		for (int j = 0; j < 3; j++)
			if (j != k)
				only = only && peak(S1 + j, 0.0, 0.3) == 0.f;
		check(only, string::f("STRIKE %d strikes spring %d and no other", k + 1, k + 1));
	}
	// a jack found high is not a blow
	fresh();
	plug(Scraef::STRIKE_INPUT, 10.f);
	run(0.2);
	check(peak(L, 0.0, 0.2) == 0.f, "a STRIKE jack found high when first seen is not a blow");
	plug(Scraef::STRIKE_INPUT, 0.f);
	run(0.01);
	plug(Scraef::STRIKE_INPUT, 10.f);
	run(0.2);
	check(peak(L, 0.2, 0.41) > 0.5f, "but its next rise is");

	// --- HAND: its gate, its button, and GRIP
	fresh();
	set(Scraef::DECAY_PARAM, 0.9f);
	press(Scraef::STRIKE_PARAM);
	run(0.3);
	plug(Scraef::HAND_INPUT, 5.f);
	run(0.3);
	check(rms(L, 0.25, 0.3) > 0.1f && rms(L, 0.45, 0.6) < 0.001f * rms(L, 0.25, 0.3), string::f("a gate at HAND stops a ringing tank (%.3f V, then %.6f V)", rms(L, 0.25, 0.3), rms(L, 0.45, 0.6)));
	check(m->lights[Scraef::HAND_LIGHT].getBrightness() > 0.9f, "and HAND's light is on");
	unplug(Scraef::HAND_INPUT);
	run(0.1);
	press(Scraef::STRIKE_PARAM);
	run(0.2);
	set(Scraef::HAND_PARAM, 1.f);
	run(0.3);
	check(rms(L, 0.85, 0.9) > 0.1f && rms(L, 1.05, 1.2) < 0.001f * rms(L, 0.85, 0.9), "the HAND button does the same while it is held");
	set(Scraef::HAND_PARAM, 0.f);
	set(Scraef::GRIP_PARAM, 0.f);
	run(0.1);
	forget();
	press(Scraef::STRIKE_PARAM);
	run(0.2);
	plug(Scraef::HAND_INPUT, 5.f);
	run(0.3);
	check(rms(L, 0.4, 0.5) > 0.1f * rms(L, 0.15, 0.2), "GRIP right down: the hand hardly touches them");

	// --- TENSION, by the knob and by its jack
	fresh();
	plug(Scraef::TENSION_INPUT, 1.f);
	run(1.0);
	check(std::fabs(m->tank.tripSeconds(1) - 0.0403f / 2.f) < 0.0004f, string::f("a volt at TENSION's jack halves the trip (%.1f ms)", 1000.f * m->tank.tripSeconds(1)));
	unplug(Scraef::TENSION_INPUT);
	set(Scraef::TENSION_PARAM, -1.f);
	run(2.0);
	check(std::fabs(m->tank.tripSeconds(1) - 0.0403f * 4.f) < 0.002f && m->tank.top(1) < 850.f, string::f("TENSION right down: four times the trip (%.0f ms), and dark (%.0f Hz)", 1000.f * m->tank.tripSeconds(1), m->tank.top(1)));
	check(shown(Scraef::TENSION_PARAM) == "2.00 octaves slacker: about 168 ms there and back", "and the knob reads: " + shown(Scraef::TENSION_PARAM));

	// --- the other knobs and jacks reach the engine
	fresh();
	plug(Scraef::GIVE_INPUT, 5.f);
	plug(Scraef::DECAY_INPUT, 10.f);
	plug(Scraef::DRIVE_INPUT, 6.f);
	plug(Scraef::FEED_INPUT, 2.5f);
	set(Scraef::SPREAD_PARAM, 1.f);
	set(Scraef::WIDTH_PARAM, 0.2f);
	set(Scraef::SWAY_PARAM, 0.7f);
	set(Scraef::RECOVER_PARAM, 0.1f);
	set(Scraef::DAMP_PARAM, 0.9f);
	set(Scraef::CASE_PARAM, 1.f);
	set(Scraef::WHERE_PARAM, 0.6f);
	set(Scraef::SPRINGS_PARAM, 0.f);
	run(0.01);
	{
		const scraef::Controls& c = m->controls;
		check(std::fabs(c.give - 0.5f) < 1e-5f && std::fabs(c.decay - 10.f) < 1e-3f && std::fabs(c.drive - 8.f) < 1e-3f && std::fabs(c.feed - 0.25f) < 1e-5f, string::f("GIVE, DECAY, DRIVE and FEED by their jacks: %.2f, %.1f s, %.1f times, %.2f", c.give, c.decay, c.drive, c.feed));
		check(c.spread == 1.f && c.width == 0.2f && c.sway == 0.7f && c.recover == 0.1f && c.damp == 0.9f && std::fabs(c.wall - 1.5f) < 1e-3f && c.where == 0.6f && c.springs == 1, "SPREAD, WIDTH, SWAY, RECOVER, DAMP, CASE, WHERE and SPRINGS reach the engine");
	}
	// GIVE: a loud sound slackens them
	fresh();
	set(Scraef::GIVE_PARAM, 1.f);
	hz = 300.f;
	run(2.0);
	check(m->out.droop > 0.5f && m->tank.octavesNow(1) < -1.f, string::f("GIVE right up and a 5 V tone: the springs give (%.2f, %.2f octaves)", m->out.droop, m->tank.octavesNow(1)));
	// FEED: the tank holds itself up, under 10 V
	fresh();
	set(Scraef::FEED_PARAM, 1.f);
	press(Scraef::STRIKE_PARAM);
	run(5.0);
	check(rms(L, 4.0, 5.0) > 0.5f && peak(L, 0.0, 5.0) <= 10.f && m->tank.holdsItselfUp(), string::f("FEED right up: struck once, it is still sounding five seconds on (%.2f V), under 10 V", rms(L, 4.0, 5.0)));
	// IN R with a cable of its own
	fresh();
	set(Scraef::MIX_PARAM, 0.f);
	plug(Scraef::IN_R_INPUT, -3.f);
	hz = 500.f;
	run(0.01);
	check(std::fabs(volts(R) + 3.f) < 1e-4f, "IN R with its own cable is the right side of the sound");
	// WIDTH: the first spring on the left, the third on the right
	fresh();
	trigger(Scraef::STRIKE_1_INPUT, 5.f);
	run(0.2);
	check(peak(L, 0.0, 0.2) > 0.3f && peak(R, 0.0, 0.2) == 0.f, "WIDTH as it comes: the first spring is on the left only");

	// --- what the menu sets is kept with the patch
	m->strength.store(3);
	json_t* saved = m->dataToJson();
	m->onReset();
	check(m->strength.load() == 1, "a reset puts the button's strength back as it comes");
	m->dataFromJson(saved);
	json_decref(saved);
	check(m->strength.load() == 3, "and the patch brings it back as it was saved");
	m->strength.store(1);

	// --- everything at once
	fresh();
	finite = true;
	float most = 0.f;
	for (long i = 0; i < 48000 * 4; i++) {
		if (i % 3001 == 0) {
			for (int p = 0; p < Scraef::PARAMS_LEN; p++) {
				ParamQuantity* q = m->paramQuantities[p];
				set(p, (i / 3001 + p) % 2 ? q->getMaxValue() : q->getMinValue());
			}
			for (int in = Scraef::STRIKE_INPUT; in < Scraef::INPUTS_LEN; in++)
				plug(in, (i / 3001 + in) % 3 ? 10.f : -10.f);
		}
		hz = -1.f;
		m->inputs[Scraef::IN_L_INPUT].setVoltage(i % 5 ? 10.f : -10.f);
		m->process(args);
		args.frame++;
		for (int o = 0; o < Scraef::OUTPUTS_LEN; o++) {
			finite = finite && std::isfinite(volts(o));
			most = std::max(most, std::fabs(volts(o)));
		}
	}
	check(finite && most <= 10.f, string::f("every knob and jack at its ends, 10 V coming in: every output a number, none over 10 V (%.1f V)", most));

	// leave it as it came
	fresh();
	unplug(Scraef::IN_L_INPUT);
	for (int o = 0; o < Scraef::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelScraef = createModel<Scraef, ScraefWidget>("Scraef");
