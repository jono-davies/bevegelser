// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Bede: the day's rhythms, reckoned from the calendar. Four wheels, one for
// each of the calendar's cycles, played by clocks; tomorrow's are different.
// The reckoning and the wheels are in src/bede/ and have no Rack code in
// them; this file is the panel, the screen, the jacks and the day.
#include "plugin.hpp"
#include "bede/Bede.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

using namespace bede;

struct Bede : Module {
	enum ParamId { PREV_PARAM, TODAY_PARAM, NEXT_PARAM, PARAMS_LEN };
	enum InputId { ENUMS(CLOCK_INPUT, LANES), RESET_INPUT, PREV_INPUT, NEXT_INPUT, INPUTS_LEN };
	enum OutputId { ENUMS(LANE_OUTPUT, LANES), ANY_OUTPUT, MEET_OUTPUT, MOON_OUTPUT, SUN_OUTPUT, NEWDAY_OUTPUT, OUTPUTS_LEN };
	enum LightId { TODAY_LIGHT, ENUMS(FIRED_LIGHT, 7), LIGHTS_LEN }; // a light for each output that fires, in the order of the outputs

	// Today, as the computer has it: year, month and day in one number. It
	// is read away from the audio thread (when the module is made, and by
	// the panel as it is drawn) and only looked at here.
	static int todayNow() {
		std::time_t now = std::time(NULL);
		std::tm* local = std::localtime(&now);
		if (!local)
			return 20000101;
		return (local->tm_year + 1900) * 10000 + (local->tm_mon + 1) * 100 + local->tm_mday;
	}
	static long numberOf(int packed) {
		Date d;
		d.year = packed / 10000;
		d.month = packed / 100 % 100;
		d.day = packed % 100;
		return dayNumber(d);
	}
	std::atomic<int> today{20000101};
	bool todayFromClock = true; // false only while the module is being tested

	Player player;
	bool following = true; // today, or a day that is held
	long held = 0;
	long current = -1;     // the day being played, as a count of days
	Day day;
	bool clockHigh[LANES] = {};
	dsp::SchmittTrigger resetTrigger, prevTrigger, nextTrigger, prevButton, nextButton, todayButton;
	dsp::PulseGenerator newDayPulse;
	int lightDivider = 0;
	// Whether each firing output has been high since its light was last
	// set, so that a gate shorter than the lights' own pace is still seen.
	bool fired[7] = {};

	// for the screen
	struct Shown {
		Day day;
		Wheel wheel[LANES];
		bool bits[LANES][MAX_STEPS] = {};
		int sounding[LANES] = {-1, -1, -1, -1};
		bool on[LANES] = {};
		bool waiting[LANES] = {};
		bool following = true;
	};
	Shown shown;

	Bede() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configButton(PREV_PARAM, "The day before, and stay there");
		configButton(TODAY_PARAM, "Today, and follow it");
		configButton(NEXT_PARAM, "The day after, and stay there");
		for (int l = 0; l < LANES; l++) {
			configInput(CLOCK_INPUT + l, l == 0 ? std::string("Clock for DAY, and for the lanes to its right with no clock of their own")
				: string::f("Clock for %s (the clock to its left, with nothing here)", laneName(l)));
			configOutput(LANE_OUTPUT + l, string::f("%s: gates, as long as the clock's pulse", laneName(l)));
		}
		configInput(RESET_INPUT, "Reset: every wheel to its first step, and to the day");
		configInput(PREV_INPUT, "Trigger: the day before");
		configInput(NEXT_INPUT, "Trigger: the day after");
		configOutput(ANY_OUTPUT, "Any: high when any lane's gate is");
		configOutput(MEET_OUTPUT, "Meet: high when two or more lanes' gates are at once");
		configOutput(MOON_OUTPUT, "The moon: 0 V when new to 10 V at the full");
		configOutput(SUN_OUTPUT, "The light: 0 V at midwinter to 10 V at midsummer");
		configOutput(NEWDAY_OUTPUT, "A trigger when the day changes");
		static const char* const firing[7] = {"DAY", "WEEK", "MOON", "YEAR", "ANY", "MEET", "NEW DAY"};
		for (int i = 0; i < 7; i++)
			configLight(FIRED_LIGHT + i, string::f("%s fired", firing[i]));
		today = todayNow();
		day = reckon(numberOf(today));
	}

	void onReset() override {
		following = true;
		current = -1;
		player.reset();
		for (int l = 0; l < LANES; l++)
			clockHigh[l] = false;
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "following", json_boolean(following));
		const Date d = dateOf(following ? numberOf(today) : held);
		json_object_set_new(root, "year", json_integer(d.year));
		json_object_set_new(root, "month", json_integer(d.month));
		json_object_set_new(root, "day", json_integer(d.day));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* f = json_object_get(root, "following");
		following = !f || json_is_true(f);
		json_t* y = json_object_get(root, "year");
		json_t* m = json_object_get(root, "month");
		json_t* d = json_object_get(root, "day");
		if (y && m && d) {
			Date date;
			date.year = (int) json_integer_value(y);
			date.month = (int) json_integer_value(m);
			date.day = (int) json_integer_value(d);
			held = std::max(firstDay(), std::min(lastDay(), dayNumber(date)));
		}
		else
			following = true;
		current = -1;
	}

	void process(const ProcessArgs& args) override {
		// which day
		const long now = std::max(firstDay(), std::min(lastDay(), numberOf(today)));
		const bool backPressed = prevButton.process(params[PREV_PARAM].getValue());
		const bool backAsked = prevTrigger.process(inputs[PREV_INPUT].getVoltage(), 0.1f, 1.f);
		const bool onPressed = nextButton.process(params[NEXT_PARAM].getValue());
		const bool onAsked = nextTrigger.process(inputs[NEXT_INPUT].getVoltage(), 0.1f, 1.f);
		const bool back = backPressed || backAsked, on = onPressed || onAsked;
		if (back || on) {
			const long from = following ? now : held;
			held = std::max(firstDay(), std::min(lastDay(), from + (on ? 1 : 0) - (back ? 1 : 0)));
			following = false;
		}
		if (todayButton.process(params[TODAY_PARAM].getValue()))
			following = true;
		const long want = following ? now : held;
		if (want != current) {
			const bool first = current < 0;
			current = want;
			day = reckon(want);
			player.setDay(day);
			if (!first)
				newDayPulse.trigger(1e-3f);
		}

		// the clocks, each fed by the one to its left when it has no cable
		bede::Input in;
		float volts = 0.f;
		for (int l = 0; l < LANES; l++) {
			if (inputs[CLOCK_INPUT + l].isConnected())
				volts = inputs[CLOCK_INPUT + l].getVoltage();
			clockHigh[l] = clockHigh[l] ? volts > 0.1f : volts >= 1.f;
			in.clock[l] = clockHigh[l];
		}
		in.reset = resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f);

		bede::Output out;
		player.process(in, args.sampleTime, out);

		for (int l = 0; l < LANES; l++)
			outputs[LANE_OUTPUT + l].setVoltage(out.gate[l] ? 10.f : 0.f);
		outputs[ANY_OUTPUT].setVoltage(out.any ? 10.f : 0.f);
		outputs[MEET_OUTPUT].setVoltage(out.meet ? 10.f : 0.f);
		outputs[MOON_OUTPUT].setVoltage(10.f * moonLight(day));
		outputs[SUN_OUTPUT].setVoltage(10.f * sunLight(day));
		const bool newDay = newDayPulse.process(args.sampleTime);
		outputs[NEWDAY_OUTPUT].setVoltage(newDay ? 10.f : 0.f);
		for (int l = 0; l < LANES; l++)
			fired[l] = fired[l] || out.gate[l];
		fired[4] = fired[4] || out.any;
		fired[5] = fired[5] || out.meet;
		fired[6] = fired[6] || newDay;

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[TODAY_LIGHT].setBrightness(following ? 1.f : 0.f);
			// Each comes on at once and fades, so that a millisecond is seen.
			for (int i = 0; i < 7; i++) {
				lights[FIRED_LIGHT + i].setBrightnessSmooth(fired[i] ? 1.f : 0.f, 64.f * args.sampleTime, 20.f);
				fired[i] = false;
			}
			shown.day = day;
			shown.following = following;
			for (int l = 0; l < LANES; l++) {
				const Player::LaneState& s = player.lane[l];
				shown.wheel[l] = s.wheel;
				for (int i = 0; i < MAX_STEPS; i++)
					shown.bits[l][i] = s.bits[i];
				shown.sounding[l] = s.sounding;
				shown.on[l] = out.gate[l];
				shown.waiting[l] = s.pending;
			}
		}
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

// Where things sit, in pixels (the panel is 240 by 380, 16 HP). The screen
// across the top; under it the day's three buttons, the four clocks and
// RESET; and the outputs on two plates.
inline float col(int i) { return 30.f + 36.f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 212.f, SCREEN_H = 114.f;
const float Y_DAY = 180.f, Y_CLOCK = 231.f, ROW_A = 293.f, ROW_B = 342.f;
const float TODAY_X = 120.f;

struct BedeScreen : TransparentWidget {
	Bede* module = NULL;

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

		// What the browser shows, with no module behind it: the day the
		// module was first made, 25 December 2026.
		Bede::Shown s;
		if (module)
			s = module->shown;
		else {
			Date d;
			d.year = 2026;
			d.month = 12;
			d.day = 25;
			s.day = reckon(d);
			for (int l = 0; l < LANES; l++) {
				s.wheel[l] = wheelFor(s.day, l);
				readWheel(s.wheel[l], s.day.custom, l, 0, s.bits[l]);
			}
			s.sounding[MOON] = 4;
			s.sounding[DAY] = 9;
			s.sounding[YEAR] = 0;
			s.sounding[WEEK] = 3;
		}

		// The four wheels, as a reckoner's book draws them: one ring inside
		// another, the first step at the top, read the way the sun goes.
		const float cx = 57.f, cy = h / 2.f;
		static const float radius[LANES] = {39.5f, 21.5f, 49.f, 30.5f}; // DAY, WEEK, MOON, YEAR
		for (int l = 0; l < LANES; l++) {
			const int n = clamp(s.wheel[l].steps, 1, (int) MAX_STEPS);
			nvgBeginPath(vg);
			nvgCircle(vg, cx, cy, radius[l]);
			nvgStrokeColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 40));
			nvgStrokeWidth(vg, 0.6f);
			nvgStroke(vg);
			for (int i = 0; i < n; i++) {
				const float angle = 2.f * (float) M_PI * (float) i / (float) n - 0.5f * (float) M_PI;
				const float x = cx + radius[l] * std::cos(angle), y = cy + radius[l] * std::sin(angle);
				const bool hit = s.bits[l][i], now = i == s.sounding[l];
				nvgBeginPath(vg);
				nvgCircle(vg, x, y, hit ? (now ? 2.9f : 2.2f) : (now ? 1.6f : 0.8f));
				nvgFillColor(vg, now ? blood : (hit ? bone : ash));
				nvgFill(vg);
			}
			// a wheel that has a new day waiting for it
			if (s.waiting[l]) {
				nvgBeginPath(vg);
				nvgRect(vg, cx - 0.5f, cy - radius[l] - 4.5f, 1.f, 2.5f);
				nvgFillColor(vg, blood);
				nvgFill(vg);
			}
		}
		// In the middle, the moon as it stands: lit from the right as it
		// waxes and from the left as it wanes.
		{
			const float r = 9.f;
			const float through = (float) (s.day.moonDay - 1) / (float) std::max(1, s.day.moonLength);
			const bool waxing = through <= 0.5f;
			const float edge = r * std::cos(2.f * (float) M_PI * through); // where the edge of the light crosses the middle
			nvgBeginPath(vg);
			nvgCircle(vg, cx, cy, r);
			nvgFillColor(vg, nvgRGB(0x16, 0x15, 0x13));
			nvgFill(vg);
			if (s.day.moonDay > 1) {
				const float side = waxing ? 1.f : -1.f;
				nvgBeginPath(vg);
				for (int i = 0; i <= 24; i++) {
					const float a = (float) M_PI * ((float) i / 24.f - 0.5f);
					const float x = cx + side * r * std::cos(a), y = cy + r * std::sin(a);
					if (i == 0)
						nvgMoveTo(vg, x, y);
					else
						nvgLineTo(vg, x, y);
				}
				for (int i = 24; i >= 0; i--) {
					const float a = (float) M_PI * ((float) i / 24.f - 0.5f);
					nvgLineTo(vg, cx + side * edge * std::cos(a), cy + r * std::sin(a));
				}
				nvgClosePath(vg);
				nvgFillColor(vg, bone);
				nvgFill(vg);
			}
			nvgBeginPath(vg);
			nvgCircle(vg, cx, cy, r);
			nvgStrokeColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 150));
			nvgStrokeWidth(vg, 0.7f);
			nvgStroke(vg);
		}

		// The day in words.
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			static const char* const months[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
			const float x = 118.f;
			nvgFontFaceId(vg, font->handle);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFontSize(vg, 8.4f);
			nvgTextLetterSpacing(vg, 1.1f);
			nvgFillColor(vg, blood);
			nvgText(vg, x, 18.f, monthName(s.day.monthId), NULL);
			nvgFontSize(vg, 7.2f);
			nvgTextLetterSpacing(vg, 1.f);
			nvgFillColor(vg, bone);
			nvgText(vg, x, 33.f, weekdayName(s.day.feria), NULL);
			nvgText(vg, x, 46.f, string::f("MOON %d OF %d", s.day.moonDay, s.day.moonLength).c_str(), NULL);
			nvgFillColor(vg, ash);
			nvgText(vg, x, 59.f, string::f("%s OF %d MOONS", roman(s.day.month).c_str(), s.day.moons).c_str(), NULL);
			nvgText(vg, x, 72.f, string::f("GOLDEN %s", roman(s.day.golden).c_str()).c_str(), NULL);
			nvgFillColor(vg, bone);
			nvgText(vg, x, 85.f, customName(s.day.custom), NULL);
			nvgFillColor(vg, ash);
			const float end = nvgText(vg, x, 103.f, string::f("%d %s %d", s.day.date.day, months[clamp(s.day.date.month, 1, 12) - 1], s.day.date.year).c_str(), NULL);
			if (!s.following) {
				nvgFillColor(vg, blood);
				nvgText(vg, end + 6.f, 103.f, "HELD", NULL);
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

struct BedeLabels : TransparentWidget {
	Bede* module = NULL;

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
				const float x = col(1) - w / 2.f, y = ROW_B - 4.f - h / 2.f;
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
		float end = nvgText(vg, 16.f, 21.f, "BEDE", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 8.f, 21.f, "RHYTHM RECKONER", NULL);

		// names, above each control
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgText(vg, 0.5f * (col(0) + col(1)) + 0.75f, Y_DAY - 17.f, "PREV", NULL);
		nvgText(vg, TODAY_X + 0.75f, Y_DAY - 17.f, "TODAY", NULL);
		nvgText(vg, 0.5f * (col(4) + col(5)) + 0.75f, Y_DAY - 17.f, "NEXT", NULL);
		for (int l = 0; l < LANES; l++)
			nvgText(vg, col(l) + 0.75f, Y_CLOCK - 16.f, laneName(l), NULL);
		nvgText(vg, col(5) + 0.75f, Y_CLOCK - 16.f, "RESET", NULL);
		// the four clocks, with a rule either side of the word
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.6f);
		const float middle = 0.5f * (col(0) + col(3));
		nvgText(vg, middle + 0.8f, Y_CLOCK - 27.f, "CLOCKS", NULL);
		nvgBeginPath(vg);
		nvgRect(vg, col(0) - 12.f, Y_CLOCK - 29.5f, middle - 22.f - (col(0) - 12.f), 1.f);
		nvgRect(vg, middle + 22.f, Y_CLOCK - 29.5f, col(3) + 12.f - (middle + 22.f), 1.f);
		nvgFillColor(vg, nvgRGB(0x26, 0x26, 0x26));
		nvgFill(vg);

		// The outputs, on their bone plates.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.f);
		static const char* const outs[6] = {"DAY", "WEEK", "MOON", "YEAR", "ANY", "MEET"};
		for (int j = 0; j < 6; j++)
			nvgText(vg, col(j) + 0.5f, ROW_A - 17.5f, outs[j], NULL);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 0.5f);
		static const char* const more[3] = {"MOON CV", "SUN CV", "NEW DAY"};
		for (int j = 0; j < 3; j++)
			nvgText(vg, col(3 + j) + 0.25f, ROW_B - 17.5f, more[j], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct BedeWidget : ModuleWidget {
	BedeWidget(Bede* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Bede.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		BedeLabels* labels = new BedeLabels;
		labels->module = module;
		labels->box.size = box.size;
		addChild(labels);

		BedeScreen* screen = new BedeScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		// the day: each of PREV and NEXT with its jack outside it
		addInput(createInputCentered<PJ301MPort>(Vec(col(0), Y_DAY), module, Bede::PREV_INPUT));
		addParam(createParamCentered<VCVButton>(Vec(col(1), Y_DAY), module, Bede::PREV_PARAM));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TRBoneLight<>>>>(Vec(TODAY_X, Y_DAY), module, Bede::TODAY_PARAM, Bede::TODAY_LIGHT));
		addParam(createParamCentered<VCVButton>(Vec(col(4), Y_DAY), module, Bede::NEXT_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(5), Y_DAY), module, Bede::NEXT_INPUT));

		for (int l = 0; l < LANES; l++) {
			addInput(createInputCentered<PJ301MPort>(Vec(col(l), Y_CLOCK), module, Bede::CLOCK_INPUT + l));
			addOutput(createOutputCentered<PJ301MPort>(Vec(col(l), ROW_A), module, Bede::LANE_OUTPUT + l));
		}
		addInput(createInputCentered<PJ301MPort>(Vec(col(5), Y_CLOCK), module, Bede::RESET_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(4), ROW_A), module, Bede::ANY_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(5), ROW_A), module, Bede::MEET_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(3), ROW_B), module, Bede::MOON_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(4), ROW_B), module, Bede::SUN_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(col(5), ROW_B), module, Bede::NEWDAY_OUTPUT));
		// A light at the shoulder of each output that fires: the six in the
		// upper row, and NEW DAY. (The two voltages have none.)
		for (int j = 0; j < 6; j++)
			addChild(createLightCentered<SmallLight<TRBloodLight<>>>(Vec(col(j) + 13.f, ROW_A - 11.5f), module, Bede::FIRED_LIGHT + j));
		addChild(createLightCentered<SmallLight<TRBloodLight<>>>(Vec(col(5) + 13.f, ROW_B - 11.5f), module, Bede::FIRED_LIGHT + 6));
	}

	// The computer's date is asked for here, not in the audio thread.
	int untilAsked = 0;
#ifndef MOVEMENTS_SELFTEST
	void step() override {
		ModuleWidget::step();
		Bede* m = dynamic_cast<Bede*>(module);
		if (m && m->todayFromClock && --untilAsked <= 0) {
			untilAsked = 30;
			m->today = Bede::todayNow();
		}
	}
#else
	// As for the other modules: drive process() directly and log what came
	// out, to bede-selftest.log in the Rack user folder.
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Bede* m = dynamic_cast<Bede*>(module);
		if (!m || tested)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("bede-selftest.log").c_str(), "w");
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

		// Nothing is plugged in, so the jacks have to be told they are.
		auto plug = [&](int input, float volts) {
			m->inputs[input].channels = 1;
			m->inputs[input].setVoltage(volts);
		};
		auto unplug = [&](int input) {
			m->inputs[input].setVoltage(0.f);
			m->inputs[input].channels = 0;
		};
		std::string heard[LANES];
		long newDays = 0, anyRight = 0, meetRight = 0, samples = 0, gateSamples[LANES] = {}, gateRises[LANES] = {};
		bool wasNew = false, wasGate[LANES] = {};
		auto run = [&](long count) {
			for (long i = 0; i < count; i++) {
				m->process(args);
				args.frame++;
				const bool fresh = m->outputs[Bede::NEWDAY_OUTPUT].getVoltage() > 5.f;
				newDays += fresh && !wasNew;
				wasNew = fresh;
				int high = 0;
				for (int l = 0; l < LANES; l++) {
					const bool g = m->outputs[Bede::LANE_OUTPUT + l].getVoltage() > 5.f;
					high += g;
					gateSamples[l] += g;
					gateRises[l] += g && !wasGate[l];
					wasGate[l] = g;
				}
				anyRight += (m->outputs[Bede::ANY_OUTPUT].getVoltage() > 5.f) == (high >= 1);
				meetRight += (m->outputs[Bede::MEET_OUTPUT].getVoltage() > 5.f) == (high >= 2);
				samples++;
			}
		};
		// A pulse at one of the clocks, and what each lane then gave.
		auto pulse = [&](int input = Bede::CLOCK_INPUT, long high = 24, long low = 24) {
			plug(input, 10.f);
			run(1);
			for (int l = 0; l < LANES; l++)
				heard[l] += m->outputs[Bede::LANE_OUTPUT + l].getVoltage() > 5.f ? 'x' : '.';
			run(high - 1);
			plug(input, 0.f);
			run(low);
		};
		auto press = [&](int param) {
			m->params[param].setValue(1.f);
			run(8);
			m->params[param].setValue(0.f);
			run(72); // longer than NEW DAY's millisecond, so that each is counted

		};
		auto trig = [&](int input) {
			plug(input, 10.f);
			run(8);
			plug(input, 0.f);
			run(72);
		};
		auto forget = [&]() {
			for (int l = 0; l < LANES; l++) {
				heard[l].clear();
				gateSamples[l] = gateRises[l] = 0;
			}
			newDays = anyRight = meetRight = samples = 0;
		};
		auto drawn = [&](const Day& d, int l, int pass = 0) {
			bool bits[MAX_STEPS];
			const Wheel w = wheelFor(d, l);
			readWheel(w, d.custom, l, pass, bits);
			std::string s;
			for (int i = 0; i < w.steps; i++)
				s += bits[i] ? 'x' : '.';
			return s;
		};
		auto on = [&](int year, int month, int dayOf) {
			m->today = year * 10000 + month * 100 + dayOf;
		};
		auto fresh = [&]() {
			for (int i = 0; i < Bede::INPUTS_LEN; i++)
				unplug(i);
			for (int i = 0; i < Bede::PARAMS_LEN; i++)
				m->params[i].setValue(0.f);
			m->onReset();
			run(128);
			forget();
		};

		// today, by the computer's clock
		const int clock = Bede::todayNow();
		m->today = clock;
		fresh();
		const Day real = reckon(Bede::numberOf(clock));
		check(m->following && m->day.number == real.number && m->lights[Bede::TODAY_LIGHT].getBrightness() == 1.f && clock > 20200101,
			string::f("a new one follows today: %d %d %d by the computer, which is %s, the %s day of a moon of %d", real.date.day, real.date.month, real.date.year, monthName(real.monthId), roman(real.moonDay).c_str(), real.moonLength));

		// from here on the day is given, so that what is expected is known
		m->todayFromClock = false;
		on(2027, 3, 22);
		fresh();
		const Day d = m->day;
		check(d.date.year == 2027 && d.date.month == 3 && d.date.day == 22 && d.custom == PLAIN && m->shown.day.number == d.number, string::f("22 March 2027: %s, %s, moon %d of %d", monthName(d.monthId), weekdayName(d.feria), d.moonDay, d.moonLength));
		run(48000);
		check(gateSamples[0] + gateSamples[1] + gateSamples[2] + gateSamples[3] == 0 && m->outputs[Bede::ANY_OUTPUT].getVoltage() == 0.f, "with no clock nothing sounds");
		forget();
		for (int i = 0; i < 60; i++)
			pulse();
		bool right = true, lengths = true;
		for (int l = 0; l < LANES; l++) {
			const std::string one = drawn(d, l);
			std::string want;
			for (int i = 0; i < 60; i++)
				want += one[i % one.size()];
			right = right && heard[l] == want;
			long hits = 0;
			for (char c : heard[l])
				hits += c == 'x';
			lengths = lengths && gateSamples[l] == 24 * hits && gateRises[l] == hits;
		}
		check(right, "one clock at the first jack moves all four, and each lane plays its wheel (WEEK " + heard[WEEK].substr(0, 14) + ", YEAR " + heard[YEAR].substr(0, 12) + ")");
		check(lengths, "each gate is 10 V and as long as the clock's pulse");
		{
			// the lights: one pulse on a step where WEEK and ANY fire, read at once, and again a second later
			m->onReset();
			run(48000); // long enough for the lights of the sixty pulses to have faded
			bool dark = true;
			for (int i = 0; i < 7; i++)
				dark = dark && m->lights[Bede::FIRED_LIGHT + i].getBrightness() < 0.01f;
			pulse();
			run(64);
			const bool week = heard[WEEK].back() == 'x', yearHit = heard[YEAR].back() == 'x';
			const float lit = m->lights[Bede::FIRED_LIGHT + WEEK].getBrightness(), any = m->lights[Bede::FIRED_LIGHT + 4].getBrightness();
			const float year = m->lights[Bede::FIRED_LIGHT + YEAR].getBrightness();
			run(48000);
			const float after = m->lights[Bede::FIRED_LIGHT + WEEK].getBrightness();
			check(dark && week && !yearHit && lit > 0.8f && any > 0.8f && year < 0.01f && after < 0.01f,
				string::f("a light by each output comes on when it fires and fades: WEEK's %.2f and ANY's %.2f after a hit, YEAR's %.2f with none, WEEK's %.2f a second on", lit, any, year, after));
			m->onReset();
			run(128);
		}
		check(anyRight == samples && meetRight == samples, "ANY and MEET are right at every sample");

		// a clock of its own
		fresh();
		for (int i = 0; i < 5; i++)
			pulse(Bede::CLOCK_INPUT + MOON);
		check(heard[MOON] == drawn(d, MOON).substr(0, 5) && heard[YEAR] == drawn(d, YEAR).substr(0, 5) && m->player.lane[DAY].at == 0 && m->player.lane[WEEK].at == 0,
			"a clock at MOON's jack moves MOON and YEAR, to its right, and not DAY or WEEK");
		plug(Bede::CLOCK_INPUT + YEAR, 0.f);
		forget();
		for (int i = 0; i < 3; i++)
			pulse(Bede::CLOCK_INPUT + MOON);
		check(m->player.lane[MOON].at == 8 && m->player.lane[YEAR].at == 5, "and with a cable at YEAR's own, YEAR waits for that");

		// RESET
		fresh();
		for (int i = 0; i < 5; i++)
			pulse();
		trig(Bede::RESET_INPUT);
		forget();
		for (int i = 0; i < 7; i++)
			pulse();
		check(heard[WEEK] == drawn(d, WEEK) && heard[DAY] == drawn(d, DAY).substr(0, 7), "after RESET the next pulse is the first step of every wheel");

		// the day: NEXT, PREV, TODAY
		fresh();
		press(Bede::NEXT_PARAM);
		run(128);
		check(!m->following && m->day.date.day == 23 && newDays == 1 && m->lights[Bede::TODAY_LIGHT].getBrightness() == 0.f && !m->shown.following, "NEXT goes to the day after and holds it: NEW DAY fires and TODAY's light goes out");
		check(m->lights[Bede::FIRED_LIGHT + 6].getBrightness() > 0.3f, string::f("and NEW DAY's light shows its millisecond (%.2f, a few milliseconds on)", m->lights[Bede::FIRED_LIGHT + 6].getBrightness()));
		trig(Bede::NEXT_INPUT);
		trig(Bede::NEXT_INPUT);
		check(m->day.date.day == 25 && newDays == 3, "a trigger at NEXT's jack does the same");
		press(Bede::PREV_PARAM);
		trig(Bede::PREV_INPUT);
		trig(Bede::PREV_INPUT);
		trig(Bede::PREV_INPUT);
		check(m->day.date.day == 21 && newDays == 7, "PREV, by its button and its jack, goes back, past today");
		on(2027, 3, 23);
		run(128);
		check(m->day.date.day == 21, "a held day stays when midnight passes");
		press(Bede::TODAY_PARAM);
		run(128);
		check(m->following && m->day.date.day == 23 && m->lights[Bede::TODAY_LIGHT].getBrightness() == 1.f, "TODAY goes back to today and follows it");

		// midnight
		on(2027, 3, 22);
		fresh();
		for (int i = 0; i < 3; i++)
			pulse();
		forget();
		on(2027, 3, 23);
		run(128);
		const Day next = m->day;
		check(newDays == 1 && next.date.day == 23 && m->player.lane[WEEK].pending && m->shown.waiting[WEEK], "at midnight NEW DAY fires, and a wheel in the middle of a pass waits");
		for (int i = 0; i < 4; i++)
			pulse();
		check(heard[WEEK] == drawn(d, WEEK).substr(3) && !m->player.lane[WEEK].pending && m->player.lane[DAY].pending, "WEEK plays the old day out and takes up the new; DAY has further to go");
		forget();
		for (int i = 0; i < 7; i++)
			pulse();
		check(heard[WEEK] == drawn(next, WEEK), "and then WEEK is the new day's");

		// the day as voltages
		on(2027, 1, 7); // the day of a new moon, the first of the year
		fresh();
		const float dark = m->outputs[Bede::MOON_OUTPUT].getVoltage();
		check(m->day.moonDay == 1 && m->day.month == 1 && dark == 0.f, string::f("7 January 2027 is the first day of %s: MOON CV is 0 V", monthName(m->day.monthId)));
		on(2027, 1, 22);
		run(128);
		const float full = m->outputs[Bede::MOON_OUTPUT].getVoltage();
		on(2027, 6, 21);
		run(128);
		const float summer = m->outputs[Bede::SUN_OUTPUT].getVoltage();
		on(2027, 12, 21);
		run(128);
		const float winter = m->outputs[Bede::SUN_OUTPUT].getVoltage();
		check(full > 9.3f && summer > 9.9f && winter < 0.1f, string::f("at the full moon MOON CV is %.2f V; SUN CV is %.2f V at midsummer and %.2f V at midwinter", full, summer, winter));

		// a custom: THRICE in Þrimilce
		on(2026, 5, 25);
		fresh();
		for (int i = 0; i < 24; i++)
			pulse(Bede::CLOCK_INPUT, 240, 240);
		forget();
		for (int i = 0; i < 24; i++)
			pulse(Bede::CLOCK_INPUT, 240, 240);
		const int dayHits = wheelFor(m->day, DAY).hits;
		check(m->day.custom == THRICE && gateRises[DAY] == 3 * dayHits && gateSamples[DAY] == 3L * 80 * dayHits, string::f("in %s every hit of DAY is three short gates (%ld from %d hits)", monthName(m->day.monthId), gateRises[DAY], dayHits));
		// and TURN at Yule
		on(2026, 12, 25);
		fresh();
		for (int i = 0; i < 14; i++)
			pulse();
		check(m->day.custom == TURN_BACK && heard[WEEK] == drawn(m->day, WEEK, 0) + drawn(m->day, WEEK, 1), "on 25 December 2026, in Ærra Geola, WEEK is turned a step back each pass: " + heard[WEEK]);

		// saved and loaded
		on(2027, 3, 22);
		fresh();
		press(Bede::NEXT_PARAM);
		press(Bede::NEXT_PARAM);
		json_t* saved = m->dataToJson();
		m->onReset();
		run(128);
		const bool wiped = m->following && m->day.date.day == 22;
		m->dataFromJson(saved);
		json_decref(saved);
		forget();
		run(128);
		check(wiped && !m->following && m->day.date.day == 24 && m->day.date.month == 3 && newDays == 0, "a held day is kept with the patch, and loading it fires no NEW DAY");
		press(Bede::TODAY_PARAM);
		saved = m->dataToJson();
		on(2027, 4, 2);
		m->dataFromJson(saved);
		json_decref(saved);
		run(128);
		check(m->following && m->day.date.month == 4 && m->day.date.day == 2, "a patch that follows today is today's when it is loaded, whatever day it was saved");

		// everything at once
		fresh();
		bool finite = true;
		for (int k = 0; k < 4000; k++) {
			for (int i = 0; i < Bede::INPUTS_LEN; i++)
				plug(i, k % 2 ? 10.f : 0.f);
			run(7);
			for (int o = 0; o < Bede::OUTPUTS_LEN; o++)
				finite = finite && std::isfinite(m->outputs[o].getVoltage()) && m->outputs[o].getVoltage() >= 0.f && m->outputs[o].getVoltage() <= 10.f;
		}
		check(finite && m->day.number >= firstDay() && m->day.number <= lastDay(), "10 V pulsing at every jack at once: every output stays between 0 and 10 V");

		// put back as it was found
		m->todayFromClock = true;
		m->today = Bede::todayNow();
		fresh();
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelBede = createModel<Bede, BedeWidget>("Bede");
