// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Windhearpe: a harp for the wind to play. Up to eight strings; the wind's
// speed picks which harmonic of each one sings. The wind is a voltage, with
// gusts of the harp's own on it; the harp faces a way, and strings can
// break. The harp itself is in windhearpe/Harp.
#include "plugin.hpp"
#include "windhearpe/Harp.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

std::string timeText(float seconds) {
	if (seconds < 1.f)
		return string::f("%.0f ms", 1000.f * seconds);
	return string::f("%.1f s", seconds);
}

const char* const NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

// A pitch in volts (0 V middle C) as the nearest note's name.
std::string noteName(float volts) {
	const int near = (int) std::lround(12.f * volts);
	const int name = ((near % 12) + 12) % 12, octave = 4 + (near - name) / 12;
	return string::f("%s%d", NOTE_NAMES[name], octave);
}
// And with the cents it is off by.
std::string noteText(float volts) {
	const float semis = 12.f * volts;
	const int near = (int) std::lround(semis);
	const int cents = (int) std::lround(100.f * (semis - (float) near));
	std::string s = noteName(volts);
	return cents ? s + string::f(" %+d cents", cents) : s;
}

const char* compass(float degrees) {
	static const char* const NAMES[8] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
	return NAMES[(((int) std::lround(degrees / 45.f)) % 8 + 8) % 8];
}

} // namespace

struct Windhearpe : Module {
	enum ParamId {
		WIND_PARAM, GUST_PARAM, WIRE_PARAM, HOLD_PARAM, TUNE_PARAM, STRINGS_PARAM, TUNING_PARAM, GAUGE_PARAM,
		SWELL_PARAM, RING_PARAM, AIR_PARAM, BOX_PARAM, STRAY_PARAM, WIDTH_PARAM, FACING_PARAM, SNAP_PARAM, MEND_PARAM,
		PARAMS_LEN
	};
	enum InputId { VOCT_INPUT, WIND_INPUT, WEST_INPUT, SOUTH_INPUT, MEND_INPUT, GUST_INPUT, WIRE_INPUT, HOLD_INPUT, INPUTS_LEN };
	enum OutputId { OUT_L_OUTPUT, OUT_R_OUTPUT, SINGS_OUTPUT, FELT_OUTPUT, SNAPPED_OUTPUT, OUTPUTS_LEN };
	enum LightId { MEND_LIGHT, SNAPPED_LIGHT, LIGHTS_LEN };

	struct WindQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v <= 0.f)
				return "none";
			return string::f("%.1f V: %.1f m/s", v, v * windhearpe::MS_PER_VOLT);
		}
	};
	struct GustQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v <= 0.f)
				return "none: as steady as the wind it is given";
			return string::f("%.0f%%: from %.2f to %.1f times the wind", 100.f * v, std::exp(-1.6f * v), std::exp(1.6f * v));
		}
	};
	struct WireQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float w = windhearpe::wireOf(getValue());
			return string::f("%.2f harmonics to a volt of wind: the next every %.2f V", w, 1.f / w);
		}
	};
	struct HoldQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "none: a string sings only in the wind that is right for it";
			if (v > 0.995f)
				return "full: there is always a harmonic held";
			return string::f("%.0f%%", 100.f * v);
		}
	};
	struct TuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return noteText(getValue()) + " with 0 V at V/OCT"; }
	};
	struct TuningQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			static const char* const NAMES[windhearpe::TUNINGS] = {"unison", "octaves", "fifths", "major pentatonic", "minor pentatonic"};
			return NAMES[clamp((int) std::lround(getValue()), 0, windhearpe::TUNINGS - 1)];
		}
	};
	struct GaugeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "every string the same thickness";
			return string::f("the thickest %.2f times the thinnest", std::pow(windhearpe::THINNEST, v));
		}
	};
	struct SwellQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return timeText(windhearpe::swellOf(getValue())); }
	};
	struct RingQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return timeText(windhearpe::ringOf(getValue())); }
	};
	struct FacingQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			return string::f("%s (%.0f\xc2\xb0): hears the wind from the %s and from the %s", compass(v), v, compass(v), compass(v + 180.f));
		}
	};
	struct SnapQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			float volts = 0.f;
			if (!windhearpe::snapOf(getValue(), volts))
				return "never";
			return string::f("from %.1f V of wind (%.0f m/s)", volts, volts * windhearpe::MS_PER_VOLT);
		}
	};

	windhearpe::Harp harp;
	windhearpe::Controls controls;
	windhearpe::Output out;

	float rate = 0.f;
	int mendGate = -1; // the trigger jack as last seen: -1 before it has been
	bool mendButton = false;
	dsp::PulseGenerator snappedPulse;
	float mendShown = 0.f, snappedShown = 0.f;
	int lightDivider = 0, controlDivider = 0;

	Windhearpe() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<WindQuantity>(WIND_PARAM, 0.f, 10.f, 0.f, "Wind: how hard it blows. With none the harp is silent");
		configParam<GustQuantity>(GUST_PARAM, 0.f, 1.f, 0.3333f, "Gust: the harp's own gusts, on whatever wind there is");
		configParam<WireQuantity>(WIRE_PARAM, 0.f, 1.f, 0.5283f, "Wire: how thin the strings are. Thin wire sings high in a light wind");
		configParam<HoldQuantity>(HOLD_PARAM, 0.f, 1.f, 0.5f, "Hold: how hard a string holds on to the harmonic it is singing as the wind moves away from it");
		configParam<TuneQuantity>(TUNE_PARAM, -3.f, 3.f, -2.f, "Tune: the note the strings are tuned to, three octaves either way of middle C");
		configParam(STRINGS_PARAM, 1.f, (float) windhearpe::STRINGS, 6.f, "Strings");
		paramQuantities[STRINGS_PARAM]->snapEnabled = true;
		configParam<TuningQuantity>(TUNING_PARAM, 0.f, (float) (windhearpe::TUNINGS - 1), 0.f, "Tuning: how the strings are tuned to one another");
		paramQuantities[TUNING_PARAM]->snapEnabled = true;
		configParam<GaugeQuantity>(GAUGE_PARAM, 0.f, 1.f, 0.5f, "Gauge: how unlike in thickness the strings are. Unlike strings sing different harmonics in the same wind");
		configParam<SwellQuantity>(SWELL_PARAM, 0.f, 1.f, 0.5462f, "Swell: how long a harmonic takes to come up once the wind has hold of it");
		configParam<RingQuantity>(RING_PARAM, 0.f, 1.f, 0.5637f, "Ring: how long a harmonic rings on once the wind has let it go");
		configParam(AIR_PARAM, 0.f, 1.f, 0.2f, "Air: the wind's own whistle across the wires", "%", 0.f, 100.f);
		configParam(BOX_PARAM, 0.f, 1.f, 0.5f, "Box: how much of the harp's wooden box is heard", "%", 0.f, 100.f);
		configParam(STRAY_PARAM, 0.f, windhearpe::STRAY_MOST, 4.f, "Stray: how far out of tune with one another the strings are. Two on the same harmonic beat", " cents");
		configParam(WIDTH_PARAM, 0.f, 1.f, 0.75f, "Width: how far apart the strings are, from left to right", "%", 0.f, 100.f);
		configParam<FacingQuantity>(FACING_PARAM, 0.f, 360.f, 225.f, "Facing: which way the harp faces. Only with a cable at WEST or SOUTH");
		configParam<SnapQuantity>(SNAP_PARAM, 0.f, 1.f, 1.f, "Snap: the wind in which strings begin to break");
		configButton(MEND_PARAM, "Mend: broken strings are put back");
		paramQuantities[MEND_PARAM]->randomizeEnabled = false;
		paramQuantities[SNAP_PARAM]->randomizeEnabled = false;
		configInput(VOCT_INPUT, "The harp's note, 1 V/oct, added to TUNE");
		configInput(WIND_INPUT, "Wind: 0 to 10 V, 2 m/s to a volt, added to the knob");
		configInput(WEST_INPUT, "West: how much of the wind is from the west (+) or the east (-). With a cable here or at SOUTH the harp hears only the wind across its strings");
		configInput(SOUTH_INPUT, "South: how much of the wind is from the south (+) or the north (-)");
		configInput(MEND_INPUT, "Mend: a trigger, and broken strings are put back");
		configInput(GUST_INPUT, "Gust CV: 0 to 10 V across the knob, added to it");
		configInput(WIRE_INPUT, "Wire CV: 0 to 10 V across the knob, added to it");
		configInput(HOLD_INPUT, "Hold CV: 0 to 10 V across the knob, added to it");
		configOutput(OUT_L_OUTPUT, "The harp, left (both sides when the right has no cable)");
		configOutput(OUT_R_OUTPUT, "The harp, right");
		configOutput(SINGS_OUTPUT, "Sings: how loud the harp is, 0 to 10 V");
		configOutput(FELT_OUTPUT, "Felt: the wind the harp feels, 0 to 10 V, with its own gusts and only what is across the strings");
		configOutput(SNAPPED_OUTPUT, "Snapped: a trigger when a string breaks");
		harp.reset(random::u32());
	}

	void onReset() override {
		mendGate = -1;
		controlDivider = 0;
		harp.reset(random::u32());
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		rate = e.sampleRate;
		harp.setRate(rate);
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "broken", json_integer(harp.brokenMask()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* j = json_object_get(root, "broken");
		if (j && json_is_integer(j))
			harp.setBrokenMask((int) json_integer_value(j) & ((1 << windhearpe::STRINGS) - 1));
	}

	// a knob with the jack under it: 10 V covers the knob
	float knob(int param, int input) { return clamp(params[param].getValue() + inputs[input].getVoltage() * 0.1f, 0.f, 1.f); }

	void process(const ProcessArgs& args) override {
		if (rate != args.sampleRate) { // where the engine has not said the rate changed
			rate = args.sampleRate;
			harp.setRate(rate);
		}

		if (--controlDivider <= 0) {
			controlDivider = 8;
			windhearpe::Controls& c = controls;
			c.strings = clamp((int) std::lround(params[STRINGS_PARAM].getValue()), 1, windhearpe::STRINGS);
			c.tuning = clamp((int) std::lround(params[TUNING_PARAM].getValue()), 0, windhearpe::TUNINGS - 1);
			c.volts = params[TUNE_PARAM].getValue() + inputs[VOCT_INPUT].getVoltage();
			c.stray = params[STRAY_PARAM].getValue();
			c.wire = windhearpe::wireOf(knob(WIRE_PARAM, WIRE_INPUT));
			c.gauge = params[GAUGE_PARAM].getValue();
			c.wind = clamp(params[WIND_PARAM].getValue() + inputs[WIND_INPUT].getVoltage(), 0.f, 10.f);
			c.gust = knob(GUST_PARAM, GUST_INPUT);
			c.directed = inputs[WEST_INPUT].isConnected() || inputs[SOUTH_INPUT].isConnected();
			c.west = inputs[WEST_INPUT].getVoltage();
			c.south = inputs[SOUTH_INPUT].getVoltage();
			c.facing = params[FACING_PARAM].getValue();
			c.hold = knob(HOLD_PARAM, HOLD_INPUT);
			c.swell = windhearpe::swellOf(params[SWELL_PARAM].getValue());
			c.ring = windhearpe::ringOf(params[RING_PARAM].getValue());
			c.air = params[AIR_PARAM].getValue();
			c.box = params[BOX_PARAM].getValue();
			c.width = params[WIDTH_PARAM].getValue();
			c.snaps = windhearpe::snapOf(params[SNAP_PARAM].getValue(), c.snap);
		}

		// MEND: a button and a jack. A jack found high when first seen is not a press.
		const bool pressed = params[MEND_PARAM].getValue() > 0.5f;
		bool mend = pressed && !mendButton;
		mendButton = pressed;
		{
			const bool there = inputs[MEND_INPUT].isConnected();
			const bool now = there && high(mendGate > 0, inputs[MEND_INPUT].getVoltage());
			mend = mend || (mendGate == 0 && now);
			mendGate = there ? (int) now : -1;
		}
		if (mend) {
			harp.mend();
			mendShown = 1.f;
		}

		harp.process(controls, out);

		if (out.snapped) {
			snappedPulse.trigger(1e-3f);
			snappedShown = 1.f;
		}
		if (outputs[OUT_R_OUTPUT].isConnected())
			outputs[OUT_L_OUTPUT].setVoltage(out.left);
		else
			outputs[OUT_L_OUTPUT].setVoltage(windhearpe::soft(0.7071f * (out.left + out.right)));
		outputs[OUT_R_OUTPUT].setVoltage(out.right);
		outputs[SINGS_OUTPUT].setVoltage(out.sings);
		outputs[FELT_OUTPUT].setVoltage(out.felt);
		outputs[SNAPPED_OUTPUT].setVoltage(snappedPulse.process(args.sampleTime) ? 10.f : 0.f);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			const float fall = 64.f * args.sampleTime / 0.12f;
			// MEND glows while there is a string to mend, and flashes when pressed
			lights[MEND_LIGHT].setBrightness(std::max(mendShown, harp.brokenCount() ? 0.45f : 0.f));
			lights[SNAPPED_LIGHT].setBrightness(snappedShown);
			mendShown = std::max(0.f, mendShown - fall);
			snappedShown = std::max(0.f, snappedShown - fall);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TWBoneLight : TBase {
	TWBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TWBloodLight : TBase {
	TWBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 420 by 380, 28 HP). The screen
// under the title; eight columns: the eight large knobs, a jack under
// three of them; under them six small knobs; then the jacks for the wind
// and the note, with FACING and SNAP, and MEND a button with its jack; and
// on the plate the five outputs.
inline float col(float i) { return 35.f + 50.f * i; }
inline float outCol(float i) { return 42.f + 84.f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 392.f, SCREEN_H = 74.f;
const float Y_A = 146.f, Y_CV = 182.f, Y_B = 233.f, Y_C = 284.f, ROW = 340.f;

struct WindhearpeScreen : TransparentWidget {
	Windhearpe* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		// what there is to show: as the module has it, or as a new one's harp would be in a fresh wind
		windhearpe::Seen seen[windhearpe::STRINGS];
		float felt = 4.2f, crossing = 1.f;
		int tuning = 0;
		double t = 0.37;
		if (module) {
			for (int i = 0; i < windhearpe::STRINGS; i++)
				seen[i] = module->harp.seen(i);
			felt = module->harp.feltNow();
			crossing = module->harp.acrossNow();
			tuning = module->controls.tuning;
			t = system::getTime();
		}
		else {
			static const int N[6] = {6, 5, 8, 5, 7, 4}, OTHER[6] = {0, 6, 7, 0, 0, 5};
			static const float LEVEL[6] = {0.7f, 0.5f, 0.6f, 0.75f, 0.65f, 0.45f}, THICK[6] = {1.f, 1.1f, 0.91f, 1.06f, 0.95f, 1.15f};
			for (int i = 0; i < 6; i++) {
				seen[i].member = true;
				seen[i].harmonic = seen[i].held = N[i];
				seen[i].level = LEVEL[i];
				seen[i].other = OTHER[i];
				seen[i].otherLevel = OTHER[i] ? 0.3f : 0.f;
				seen[i].thick = THICK[i];
				seen[i].hz = windhearpe::C4 / 4.f;
			}
		}

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		const bool text = font && font->handle >= 0;
		if (text)
			nvgFontFaceId(vg, font->handle);

		int members = 0, broken = 0;
		for (int i = 0; i < windhearpe::STRINGS; i++) {
			members += seen[i].member;
			broken += seen[i].member && seen[i].broken;
		}
		members = std::max(1, members);
		const float x0 = 10.f, x1 = w - 128.f, labelX = w - 120.f, infoX = w - 70.f;
		const float top = 7.f, gap = (h - 14.f) / (float) members;

		// the wind: streaks that cross the strings, closer and faster the stronger it is; a wind along the strings runs along them
		if (felt > 0.05f) {
			const float slant = std::acos(clamp(crossing, 0.f, 1.f)); // 0 straight across
			const float dx = std::sin(slant), dy = std::cos(slant);
			const int count = 4 + (int) (felt * 2.4f);
			const float length = 5.f + felt * 1.6f, speed = 0.05f + 0.06f * felt;
			nvgStrokeWidth(vg, 0.6f);
			nvgStrokeColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, (unsigned char) (40.f + 9.f * felt)));
			nvgBeginPath(vg);
			for (int k = 0; k < count; k++) {
				const float a = std::fmod(0.6180339f * (float) (k + 1), 1.f), b = std::fmod(0.7548777f * (float) (k + 1), 1.f);
				const float along = (float) std::fmod(t * (double) speed * (0.7 + 0.6 * b) + (double) b, 1.0);
				// each streak crosses the strings' part of the screen and comes round again
				const float span = (x1 - x0) + 40.f, tall = h + 30.f;
				const float x = x0 - 20.f + std::fmod(a * span + along * dx * span, span);
				const float y = -15.f + std::fmod(b * tall + along * dy * tall, tall);
				nvgMoveTo(vg, x, y);
				nvgLineTo(vg, x + dx * length, y + dy * length);
			}
			nvgStroke(vg);
		}

		// the strings
		int row = 0;
		for (int i = 0; i < windhearpe::STRINGS; i++) {
			const windhearpe::Seen& s = seen[i];
			if (!s.member)
				continue;
			const float y = top + gap * ((float) row + 0.5f);
			row++;
			const float stroke = clamp(0.95f * s.thick, 0.5f, 1.8f);
			if (s.broken) {
				// a broken string hangs from both ends
				nvgStrokeColor(vg, blood);
				nvgStrokeWidth(vg, stroke);
				const float drop = std::min(gap * 1.6f, 11.f);
				nvgBeginPath(vg);
				nvgMoveTo(vg, x0, y);
				nvgQuadTo(vg, x0 + 26.f, y + 1.f, x0 + 30.f, y + drop);
				nvgMoveTo(vg, x1, y);
				nvgQuadTo(vg, x1 - 40.f, y + 1.5f, x1 - 46.f, y + drop * 0.8f);
				nvgStroke(vg);
				if (text) {
					nvgFontSize(vg, 5.6f);
					nvgTextLetterSpacing(vg, 0.8f);
					nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
					nvgFillColor(vg, blood);
					nvgText(vg, labelX, y, "BROKEN", NULL);
				}
				continue;
			}
			// the shape of what it sings: as many loops as the harmonic's number
			const float size = std::min(gap * 0.48f, 4.2f);
			const float a1 = size * clamp(s.level, 0.f, 1.f), a2 = size * clamp(s.otherLevel, 0.f, 1.f);
			const float swing1 = (float) std::sin(2.0 * M_PI * t * (1.3 + 0.17 * s.harmonic) + i), swing2 = (float) std::sin(2.0 * M_PI * t * (1.3 + 0.17 * s.other) + i * 2.3);
			const bool still = a1 < 0.05f && a2 < 0.05f;
			nvgStrokeColor(vg, still ? nvgRGB(0x4a, 0x47, 0x40) : bone);
			nvgStrokeWidth(vg, stroke);
			nvgBeginPath(vg);
			nvgMoveTo(vg, x0, y);
			if (still)
				nvgLineTo(vg, x1, y);
			else {
				const int points = 96;
				for (int p = 1; p <= points; p++) {
					const float u = (float) p / (float) points;
					float dy = a1 * swing1 * std::sin(M_PI * u * (float) s.harmonic);
					if (s.other)
						dy += a2 * swing2 * std::sin(M_PI * u * (float) s.other);
					nvgLineTo(vg, x0 + (x1 - x0) * u, y + dy);
				}
			}
			nvgStroke(vg);
			// its harmonic and that harmonic's note
			if (text && s.harmonic) {
				nvgFontSize(vg, 5.6f);
				nvgTextLetterSpacing(vg, 0.8f);
				nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, s.held == s.harmonic ? bone : ash);
				nvgText(vg, labelX, y, string::f("%d", s.harmonic).c_str(), NULL);
				nvgFillColor(vg, ash);
				nvgText(vg, labelX + 15.f, y, noteName(std::log2(std::max(1.f, s.hz * (float) s.harmonic) / windhearpe::C4)).c_str(), NULL);
			}
		}

		// at the right: the wind
		if (text) {
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFontSize(vg, 5.6f);
			nvgTextLetterSpacing(vg, 1.2f);
			nvgFillColor(vg, ash);
			nvgText(vg, infoX, 13.f, "WIND", NULL);
			nvgFontSize(vg, 11.f);
			nvgTextLetterSpacing(vg, 0.5f);
			nvgFillColor(vg, bone);
			const float end = nvgText(vg, infoX, 28.f, string::f("%.1f", felt * windhearpe::MS_PER_VOLT).c_str(), NULL);
			nvgFontSize(vg, 5.6f);
			nvgTextLetterSpacing(vg, 0.8f);
			nvgFillColor(vg, ash);
			nvgText(vg, end + 3.f, 28.f, "m/s", NULL);
			// a bar of it, to the wind that is 10 V
			const float barW = w - 10.f - infoX;
			nvgBeginPath(vg);
			nvgRect(vg, infoX, 34.f, barW, 3.f);
			nvgFillColor(vg, nvgRGB(0x1c, 0x1b, 0x18));
			nvgFill(vg);
			nvgBeginPath(vg);
			nvgRect(vg, infoX, 34.f, barW * clamp(felt / 10.f, 0.f, 1.f), 3.f);
			nvgFillColor(vg, bone);
			nvgFill(vg);
			nvgFontSize(vg, 5.2f);
			nvgTextLetterSpacing(vg, 0.8f);
			nvgFillColor(vg, ash);
			static const char* const SHORT[windhearpe::TUNINGS] = {"UNISON", "OCTAVES", "FIFTHS", "MAJOR PENT.", "MINOR PENT."};
			nvgText(vg, infoX, 50.f, SHORT[clamp(tuning, 0, windhearpe::TUNINGS - 1)], NULL);
			if (crossing < 0.995f)
				nvgText(vg, infoX, 59.f, string::f("%.0f%% ACROSS", 100.f * crossing).c_str(), NULL);
			if (broken) {
				nvgFillColor(vg, blood);
				nvgText(vg, infoX, 68.f, string::f("%d BROKEN", broken).c_str(), NULL);
			}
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

struct WindhearpeLabels : TransparentWidget {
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
				const float x = col(6.5f) - w / 2.f, y = Y_B - 4.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "WINDHEARPE", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "AEOLIAN HARP", NULL);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const tops[8] = {"WIND", "GUST", "WIRE", "HOLD", "TUNE", "STRINGS", "TUNING", "GAUGE"};
		for (int i = 0; i < 8; i++)
			nvgText(vg, col(i) + 0.75f, Y_A - 21.f, tops[i], NULL);
		static const char* const unders[6] = {"SWELL", "RING", "AIR", "BOX", "STRAY", "WIDTH"};
		for (int i = 0; i < 6; i++)
			nvgText(vg, col(i) + 0.75f, Y_B - 18.f, unders[i], NULL);
		static const char* const ins[6] = {"WIND", "WEST", "SOUTH", "FACING", "V/OCT", "SNAP"};
		for (int i = 0; i < 6; i++)
			nvgText(vg, col(i) + 0.75f, Y_C - (i == 3 || i == 5 ? 18.f : 17.f), ins[i], NULL);
		nvgText(vg, col(6.5f) + 0.75f, Y_C - 17.f, "MEND", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		static const char* const outs[5] = {"OUT L", "OUT R", "SINGS", "FELT", "SNAPPED"};
		for (int i = 0; i < 5; i++)
			nvgText(vg, outCol(i) + 0.6f, ROW - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct WindhearpeWidget : ModuleWidget {
	WindhearpeWidget(Windhearpe* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Windhearpe.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		WindhearpeLabels* labels = new WindhearpeLabels;
		labels->box.size = box.size;
		addChild(labels);

		WindhearpeScreen* screen = new WindhearpeScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		// the eight large knobs, a jack under three of them
		static const int big[8] = {Windhearpe::WIND_PARAM, Windhearpe::GUST_PARAM, Windhearpe::WIRE_PARAM, Windhearpe::HOLD_PARAM, Windhearpe::TUNE_PARAM, Windhearpe::STRINGS_PARAM, Windhearpe::TUNING_PARAM, Windhearpe::GAUGE_PARAM};
		static const int jack[8] = {-1, Windhearpe::GUST_INPUT, Windhearpe::WIRE_INPUT, Windhearpe::HOLD_INPUT, -1, -1, -1, -1};
		for (int i = 0; i < 8; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(i), Y_A), module, big[i]));
			if (jack[i] >= 0)
				addInput(createInputCentered<PJ301MPort>(Vec(col(i), Y_CV), module, jack[i]));
		}

		// under them: six small knobs
		static const int small[6] = {Windhearpe::SWELL_PARAM, Windhearpe::RING_PARAM, Windhearpe::AIR_PARAM, Windhearpe::BOX_PARAM, Windhearpe::STRAY_PARAM, Windhearpe::WIDTH_PARAM};
		for (int i = 0; i < 6; i++)
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(i), Y_B), module, small[i]));

		// the wind and where it is from, the note, and breaking
		addInput(createInputCentered<PJ301MPort>(Vec(col(0), Y_C), module, Windhearpe::WIND_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(1), Y_C), module, Windhearpe::WEST_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(2), Y_C), module, Windhearpe::SOUTH_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(3), Y_C), module, Windhearpe::FACING_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(4), Y_C), module, Windhearpe::VOCT_INPUT));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(col(5), Y_C), module, Windhearpe::SNAP_PARAM));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TWBloodLight<>>>>(Vec(col(6.5f) - 15.f, Y_C), module, Windhearpe::MEND_PARAM, Windhearpe::MEND_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(6.5f) + 13.f, Y_C), module, Windhearpe::MEND_INPUT));

		static const int outs[5] = {Windhearpe::OUT_L_OUTPUT, Windhearpe::OUT_R_OUTPUT, Windhearpe::SINGS_OUTPUT, Windhearpe::FELT_OUTPUT, Windhearpe::SNAPPED_OUTPUT};
		for (int i = 0; i < 5; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(outCol(i), ROW), module, outs[i]));
		addChild(createLightCentered<SmallSimpleLight<TWBloodLight<>>>(Vec(outCol(4) + 18.f, ROW - 12.f), module, Windhearpe::SNAPPED_LIGHT));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Windhearpe* m = dynamic_cast<Windhearpe*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Windhearpe* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to windhearpe-selftest.log in the Rack user folder.
void WindhearpeWidget::selfTest(Windhearpe* m) {
	FILE* log = std::fopen(asset::user("windhearpe-selftest.log").c_str(), "w");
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
	const float C2 = windhearpe::C4 / 4.f;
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
	auto text = [&](int param) { return m->paramQuantities[param]->getDisplayValueString(); };
	bool finite = true;
	float most = 0.f;
	std::vector<float> rec[Windhearpe::OUTPUTS_LEN];
	auto step = [&]() {
		m->process(args);
		args.frame++;
		for (int o = 0; o < Windhearpe::OUTPUTS_LEN; o++) {
			finite = finite && std::isfinite(volts(o));
			most = std::max(most, std::fabs(volts(o)));
			rec[o].push_back(volts(o));
		}
	};
	auto run = [&](double seconds) {
		for (long i = 0; i < at(seconds); i++)
			step();
	};
	auto forget = [&]() {
		for (int o = 0; o < Windhearpe::OUTPUTS_LEN; o++)
			rec[o].clear();
	};
	auto fresh = [&]() {
		// everything as it comes but for GUST at nothing, nothing patched but the outputs, and the harp whole and the same each time
		for (int p = 0; p < Windhearpe::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		set(Windhearpe::GUST_PARAM, 0.f);
		for (int i = 0; i < Windhearpe::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Windhearpe::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		m->onReset();
		m->harp.reset(5);
		m->mendButton = false;
		m->controlDivider = 0;
		run(0.01);
		forget();
	};
	auto rms = [&](int output, double from, double to) {
		double sum = 0;
		long a = at(from), b = std::min((long) rec[output].size(), at(to));
		for (long i = a; i < b; i++)
			sum += (double) rec[output][(size_t) i] * rec[output][(size_t) i];
		return b > a ? (float) std::sqrt(sum / (b - a)) : 0.f;
	};
	auto peak = [&](int output) {
		float p = 0.f;
		for (float x : rec[output])
			p = std::max(p, std::fabs(x));
		return p;
	};
	auto press = [&](int param) {
		set(param, 1.f);
		step();
		set(param, 0.f);
		step();
	};
	auto triggers = [&](int output) {
		int n = 0;
		for (size_t i = 1; i < rec[output].size(); i++)
			n += rec[output][i] >= 5.f && rec[output][i - 1] < 5.f;
		return n;
	};
	auto held = [&](int string) { return m->harp.seen(string).held; };

	// as it comes
	fresh();
	set(Windhearpe::GUST_PARAM, m->paramQuantities[Windhearpe::GUST_PARAM]->getDefaultValue());
	run(1.0);
	check(peak(Windhearpe::OUT_L_OUTPUT) == 0.f && peak(Windhearpe::OUT_R_OUTPUT) == 0.f && volts(Windhearpe::SINGS_OUTPUT) == 0.f && volts(Windhearpe::FELT_OUTPUT) == 0.f && peak(Windhearpe::SNAPPED_OUTPUT) == 0.f, "as it comes, with nothing patched: silence, SINGS and FELT at 0 V, nothing snapped");
	check(text(Windhearpe::WIND_PARAM) == "none" && text(Windhearpe::SNAP_PARAM) == "never" && text(Windhearpe::TUNE_PARAM) == "C2 with 0 V at V/OCT" && text(Windhearpe::TUNING_PARAM) == "unison", "the knobs say: WIND none, SNAP never, TUNE C2, TUNING unison (" + text(Windhearpe::TUNE_PARAM) + ")");
	check(text(Windhearpe::SWELL_PARAM) == "1.5 s" && text(Windhearpe::RING_PARAM) == "4.0 s" && text(Windhearpe::WIRE_PARAM).find("1.50 harmonics") == 0 && text(Windhearpe::FACING_PARAM).find("south-west (225") == 0, "SWELL 1.5 s, RING 4.0 s, WIRE 1.50 harmonics to a volt, FACING south-west (" + text(Windhearpe::WIRE_PARAM) + "; " + text(Windhearpe::FACING_PARAM) + ")");

	// the WIND knob
	fresh();
	set(Windhearpe::WIND_PARAM, 4.f);
	run(8.0);
	int members = 0;
	for (int i = 0; i < windhearpe::STRINGS; i++)
		members += m->harp.seen(i).member;
	check(members == 6 && held(0) == 6 && std::fabs(m->harp.seen(0).hz - C2) < 0.01f && std::fabs(volts(Windhearpe::FELT_OUTPUT) - 4.f) < 1e-4f, string::f("WIND at 4 V: FELT is 4 V, six strings, the first (at %.2f Hz) on its %dth harmonic", m->harp.seen(0).hz, held(0)));
	check(rms(Windhearpe::OUT_L_OUTPUT, 6.0, 8.0) > 0.3f && rms(Windhearpe::OUT_R_OUTPUT, 6.0, 8.0) > 0.3f && volts(Windhearpe::SINGS_OUTPUT) > 3.f, string::f("and the harp sings: %.2f V rms left, %.2f V right, SINGS at %.1f V", rms(Windhearpe::OUT_L_OUTPUT, 6.0, 8.0), rms(Windhearpe::OUT_R_OUTPUT, 6.0, 8.0), volts(Windhearpe::SINGS_OUTPUT)));
	check(text(Windhearpe::WIND_PARAM) == "4.0 V: 8.0 m/s", "the knob says " + text(Windhearpe::WIND_PARAM));
	// OUT L is both sides when OUT R has no cable
	fresh();
	set(Windhearpe::STRINGS_PARAM, 1.f);
	set(Windhearpe::WIND_PARAM, 4.f);
	run(8.0);
	{
		const float both = rms(Windhearpe::OUT_L_OUTPUT, 6.0, 8.0);
		m->outputs[Windhearpe::OUT_R_OUTPUT].channels = 0;
		forget();
		run(2.0);
		const float mono = rms(Windhearpe::OUT_L_OUTPUT, 0.0, 2.0);
		check(both > 0.3f && std::fabs(mono / both - 1.4142f) < 0.02f, string::f("one string, in the middle: with no cable at OUT R, OUT L is both sides (%.2f V against %.2f V)", mono, both));
	}

	// the WIND jack is added to the knob
	fresh();
	plug(Windhearpe::WIND_INPUT, 3.f);
	set(Windhearpe::WIND_PARAM, 1.f);
	run(0.5);
	check(std::fabs(volts(Windhearpe::FELT_OUTPUT) - 4.f) < 1e-4f, "3 V at the WIND jack and 1 V on the knob are a wind of 4 V");
	plug(Windhearpe::WIND_INPUT, 30.f);
	run(0.1);
	const bool over = volts(Windhearpe::FELT_OUTPUT) == 10.f;
	plug(Windhearpe::WIND_INPUT, -5.f);
	run(0.1);
	check(over && volts(Windhearpe::FELT_OUTPUT) == 0.f, "and the wind is never over 10 V or under none");

	// V/OCT is added to TUNE
	fresh();
	plug(Windhearpe::VOCT_INPUT, 1.f);
	set(Windhearpe::WIND_PARAM, 4.f);
	run(3.0);
	check(std::fabs(m->harp.seen(0).hz - 2.f * C2) < 0.02f && held(0) == 6, string::f("1 V at V/OCT: the strings are an octave up (%.2f Hz), and the wind picks the same harmonic", m->harp.seen(0).hz));
	set(Windhearpe::TUNE_PARAM, 0.f);
	run(0.1);
	check(std::fabs(m->harp.seen(0).hz - 2.f * windhearpe::C4) < 0.05f && text(Windhearpe::TUNE_PARAM) == "C4 with 0 V at V/OCT", "TUNE in the middle and 1 V: C5");

	// the three CVs
	fresh();
	set(Windhearpe::WIRE_PARAM, 0.f);
	set(Windhearpe::GAUGE_PARAM, 0.f);
	set(Windhearpe::WIND_PARAM, 4.f);
	run(2.0);
	const int thick = held(0);
	plug(Windhearpe::WIRE_INPUT, 10.f);
	run(2.0);
	check(thick == 2 && held(0) == 16, string::f("WIRE at its least, a wind of 4 V: harmonic %d; with 10 V at its jack: %d", thick, held(0)));
	fresh();
	set(Windhearpe::HOLD_PARAM, 0.f);
	set(Windhearpe::GAUGE_PARAM, 0.f);
	set(Windhearpe::WIND_PARAM, 4.3f);
	run(1.0);
	const int loose = held(0);
	plug(Windhearpe::HOLD_INPUT, 10.f);
	run(1.0);
	check(loose == 0 && held(0) == 6, "a wind between two harmonics: nothing with HOLD at nothing, the 6th with 10 V at its jack");
	fresh();
	set(Windhearpe::WIND_PARAM, 4.f);
	run(1.0);
	float low = 99.f, high = 0.f;
	plug(Windhearpe::GUST_INPUT, 10.f);
	for (int i = 0; i < 300; i++) {
		run(0.1);
		low = std::min(low, volts(Windhearpe::FELT_OUTPUT));
		high = std::max(high, volts(Windhearpe::FELT_OUTPUT));
	}
	check(low < 3.f && high > 5.5f, string::f("10 V at the GUST jack: the wind felt goes from %.1f V to %.1f V in half a minute", low, high));

	// where the wind is from
	fresh();
	set(Windhearpe::WIND_PARAM, 4.f);
	plug(Windhearpe::WEST_INPUT, 3.f);
	plug(Windhearpe::SOUTH_INPUT, 3.f);
	run(3.0);
	const float acrossFelt = volts(Windhearpe::FELT_OUTPUT), acrossSings = volts(Windhearpe::SINGS_OUTPUT);
	plug(Windhearpe::SOUTH_INPUT, -3.f);
	set(Windhearpe::RING_PARAM, 0.f);
	run(6.0);
	check(std::fabs(acrossFelt - 4.f) < 1e-3f && acrossSings > 3.f && volts(Windhearpe::FELT_OUTPUT) < 1e-3f && volts(Windhearpe::SINGS_OUTPUT) < 0.01f, string::f("a harp facing south-west: a south-west wind is felt whole (%.2f V), a north-west one not at all (%.4f V), and it falls silent", acrossFelt, volts(Windhearpe::FELT_OUTPUT)));
	set(Windhearpe::FACING_PARAM, 315.f);
	run(0.5);
	check(std::fabs(volts(Windhearpe::FELT_OUTPUT) - 4.f) < 1e-3f, "turned to face north-west, it feels it");
	unplug(Windhearpe::WEST_INPUT);
	plug(Windhearpe::SOUTH_INPUT, 2.f);
	run(0.5);
	check(std::fabs(volts(Windhearpe::FELT_OUTPUT) - 4.f * 0.7071f) < 0.01f, string::f("SOUTH alone is a south wind: a harp facing north-west feels %.2f V of 4", volts(Windhearpe::FELT_OUTPUT)));

	// breaking and mending
	fresh();
	set(Windhearpe::WIND_PARAM, 9.f);
	set(Windhearpe::HOLD_PARAM, 1.f);
	run(20.0);
	check(m->harp.brokenCount() == 0 && triggers(Windhearpe::SNAPPED_OUTPUT) == 0, "with SNAP at never, twenty seconds of a 9 V wind break nothing");
	set(Windhearpe::SNAP_PARAM, 0.f);
	check(text(Windhearpe::SNAP_PARAM) == "from 4.0 V of wind (8 m/s)", "SNAP at its least says: " + text(Windhearpe::SNAP_PARAM));
	forget();
	for (int i = 0; i < 600 && m->harp.brokenCount() < 6; i++)
		run(0.1);
	{
		int longest = 0, now = 0;
		for (float v : rec[Windhearpe::SNAPPED_OUTPUT]) {
			now = v > 5.f ? now + 1 : 0;
			longest = std::max(longest, now);
		}
		check(m->harp.brokenCount() == 6 && triggers(Windhearpe::SNAPPED_OUTPUT) == 6 && peak(Windhearpe::SNAPPED_OUTPUT) == 10.f && longest >= 47 && longest <= 49, string::f("SNAP at 4 V: all six strings break, with six triggers of 10 V and 1 ms at SNAPPED (%d, %d samples)", triggers(Windhearpe::SNAPPED_OUTPUT), longest));
	}
	run(1.0);
	check(m->lights[Windhearpe::MEND_LIGHT].getBrightness() > 0.3f, "the MEND light glows while there is a string to mend");
	// what is broken is kept with the patch
	{
		json_t* saved = m->dataToJson();
		m->harp.reset(5);
		const int after = m->harp.brokenCount();
		m->dataFromJson(saved);
		json_decref(saved);
		run(0.01);
		check(after == 0 && m->harp.brokenCount() == 6, "broken strings are saved with the patch, and are broken when it is opened again");
	}
	set(Windhearpe::SNAP_PARAM, 1.f);
	press(Windhearpe::MEND_PARAM);
	run(0.01);
	check(m->harp.brokenCount() == 0, "the MEND button puts them back");
	run(4.0);
	check(volts(Windhearpe::SINGS_OUTPUT) > 5.f, "and they sing again");
	// the MEND jack; one found high when first seen is not a press
	set(Windhearpe::SNAP_PARAM, 0.f);
	for (int i = 0; i < 600 && m->harp.brokenCount() < 2; i++)
		run(0.1);
	set(Windhearpe::SNAP_PARAM, 1.f);
	const int gone = m->harp.brokenCount();
	plug(Windhearpe::MEND_INPUT, 10.f);
	run(0.01);
	const int still = m->harp.brokenCount();
	m->inputs[Windhearpe::MEND_INPUT].setVoltage(0.f);
	run(0.01);
	m->inputs[Windhearpe::MEND_INPUT].setVoltage(10.f);
	run(0.01);
	check(gone >= 2 && still == gone && m->harp.brokenCount() == 0, "a MEND jack found high is not a press; a trigger at it mends");
	// Initialize makes the harp whole
	set(Windhearpe::SNAP_PARAM, 0.f);
	for (int i = 0; i < 600 && m->harp.brokenCount() < 1; i++)
		run(0.1);
	const int before = m->harp.brokenCount();
	m->onReset();
	check(before >= 1 && m->harp.brokenCount() == 0, "Initialize makes the harp whole");

	// every knob and jack at its ends
	most = 0.f;
	for (int round = 0; round < 6; round++) {
		fresh();
		for (int p = 0; p < Windhearpe::PARAMS_LEN; p++)
			set(p, (round + p) % 2 ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		set(Windhearpe::WIND_PARAM, 10.f);
		for (int i = 0; i < Windhearpe::INPUTS_LEN; i++)
			plug(i, (round + i) % 3 == 0 ? 10.f : ((round + i) % 3 == 1 ? -10.f : 5.f));
		if (round >= 3)
			plug(Windhearpe::WIND_INPUT, 10.f);
		forget();
		run(2.0);
	}
	check(finite && most <= 10.f, string::f("every knob and jack at its ends: every output a number, none over 10 V (%.1f V)", most));

	// leave it as it came
	fresh();
	set(Windhearpe::GUST_PARAM, m->paramQuantities[Windhearpe::GUST_PARAM]->getDefaultValue());
	for (int o = 0; o < Windhearpe::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelWindhearpe = createModel<Windhearpe, WindhearpeWidget>("Windhearpe");
