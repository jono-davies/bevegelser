// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Weder: the weather of England, day by day from 1772, played back as
// voltages. The temperature and the rain are the Met Office's record; the
// glass and the wind are reckoned from them; the gusts, the drops and the
// thunder inside each day are made to fit, by arithmetic and not by dice.
// The engine is in src/weder/, with no Rack code; this is the module around
// it, its screen and its panel.
#include "plugin.hpp"
#include "weder/Record.hpp"
#include "weder/Weather.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

namespace {

// A jack is high from 1 V and low again at 0.1 V.
bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }

// The record, read once for every Weder there is. It is not changed after.
const weder::Record& theRecord() {
	static const weder::Record* const read = []() {
		weder::Record* r = new weder::Record;
		r->load(asset::plugin(pluginInstance, "res/weder/weder.bin").c_str());
		return r;
	}();
	return *read;
}

const int PULSES[11] = {1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 64}; // to a day, when a clock leads
const int SPANS[9] = {1, 2, 3, 7, 14, 30, 90, 365, 0};         // days; 0 is never
const char* const MONTHS[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
const char* const POINTS[16] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE", "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};

// DATE's knob counts the days of a year that has a 29th of February.
void monthAndDay(int knob, int& month, int& day) {
	const weder::Date d = weder::dateOf(clamp(knob, 0, 365)); // 1772 was such a year
	month = d.month;
	day = d.day;
}

std::string lengthText(float seconds) {
	if (seconds < 1.f)
		return string::f("%.0f ms", 1000.f * seconds);
	if (seconds < 60.f)
		return string::f("%.2f s", seconds);
	return string::f("%d min %02d s", (int) (seconds / 60.f), (int) std::fmod(seconds, 60.f));
}

} // namespace

struct Weder : Module {
	enum ParamId { YEAR_PARAM, DATE_PARAM, DAY_PARAM, SPAN_PARAM, GUST_PARAM, STORM_PARAM, TODAY_PARAM, RUN_PARAM, RESET_PARAM, PARAMS_LEN };
	enum InputId { YEAR_INPUT, DATE_INPUT, CLOCK_INPUT, GUST_INPUT, STORM_INPUT, RUN_INPUT, RESET_INPUT, INPUTS_LEN };
	enum OutputId { TEMP_OUTPUT, LIGHT_OUTPUT, GLASS_OUTPUT, WIND_OUTPUT, WEST_OUTPUT, SOUTH_OUTPUT, GALE_OUTPUT, DROPS_OUTPUT, RAINING_OUTPUT, FLASH_OUTPUT, THUNDER_OUTPUT, FROST_OUTPUT, CHANGE_OUTPUT, NEWDAY_OUTPUT, OUTPUTS_LEN };
	enum LightId { TODAY_LIGHT, RUN_LIGHT, RESET_LIGHT, LIGHTS_LEN };

	struct YearQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%d", (int) std::round(getValue())); }
	};
	struct DateQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			int month, day;
			monthAndDay((int) std::round(getValue()), month, day);
			std::string text = string::f("%d %s", day, MONTHS[month - 1]);
			Weder* m = dynamic_cast<Weder*>(module);
			if (m && m->params[TODAY_PARAM].getValue() > 0.5f)
				text += " (not used while TODAY is lit)";
			return text;
		}
	};
	struct DayQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			Weder* m = dynamic_cast<Weder*>(module);
			if (m && m->inputs[CLOCK_INPUT].isConnected()) {
				const int n = PULSES[clamp((int) std::round(getValue() * 10.f), 0, 10)];
				return n == 1 ? "a day to each pulse of the clock" : string::f("%d pulses of the clock to a day", n);
			}
			return lengthText(weder::dayLengthOf(getValue())) + " a day";
		}
	};
	struct GustQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "none";
			if (std::fabs(v - 0.5f) < 0.005f)
				return "natural";
			return string::f("%.2f of natural", 2.f * v);
		}
	};
	struct StormQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (v < 0.005f)
				return "dry: no rain, six tenths of the wind";
			if (std::fabs(v - 0.5f) < 0.005f)
				return "as recorded";
			return string::f("rain x %.2f, wind x %.2f", weder::rainScale(v), weder::windScale(v));
		}
	};

	weder::Weather weather;
	weder::Controls controls;
	weder::Output out;

	// Today, as the computer has it: year, month and day in one number. It
	// is read away from the audio thread (when the module is made, and by
	// the panel as it is drawn) and only looked at here.
	std::atomic<int> today{20000101};
	bool todayFromClock = true; // false only while it is being tested
	static int todayNow() {
		std::time_t now = std::time(NULL);
		std::tm* local = std::localtime(&now);
		if (!local)
			return 20000101;
		return (local->tm_year + 1900) * 10000 + (local->tm_mon + 1) * 100 + local->tm_mday;
	}

	// jacks and buttons
	bool clockHigh = false, clockSeen = false, clockOnce = false, clockKnown = false;
	long sinceClock = 0;
	float period = 0.f;
	bool resetHigh = false, resetSeen = false, resetButton = false, runGate = false;
	float lastDate = -1.f;
	dsp::PulseGenerator dropPulse, flashPulse, changePulse, newDayPulse;
	float resetLit = 0.f;
	int lightCount = 0;

	// for the screen
	std::atomic<double> shownTime{0.0};
	std::atomic<float> shownStorm{0.5f}, shownGust{0.5f}, shownSeconds{4.f}, shownFlash{0.f};
	std::atomic<bool> shownRunning{true};

	Weder() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		const weder::Record& record = theRecord();
		const int last = record.loaded ? record.lastYear : 2025;
		configParam<YearQuantity>(YEAR_PARAM, (float) weder::FIRST_YEAR, (float) last, 1947.f, "Year");
		paramQuantities[YEAR_PARAM]->snapEnabled = true;
		configParam<DateQuantity>(DATE_PARAM, 0.f, 365.f, 75.f, "Date");
		paramQuantities[DATE_PARAM]->snapEnabled = true;
		configParam<DayQuantity>(DAY_PARAM, 0.f, 1.f, 0.424f, "Day");
		configSwitch(SPAN_PARAM, 0.f, 8.f, 8.f, "Span", {"1 day", "2 days", "3 days", "7 days", "14 days", "30 days", "90 days", "365 days", "Never goes back"});
		configParam<GustQuantity>(GUST_PARAM, 0.f, 1.f, 0.5f, "Gust");
		configParam<StormQuantity>(STORM_PARAM, 0.f, 1.f, 0.5f, "Storm");
		configSwitch(TODAY_PARAM, 0.f, 1.f, 1.f, "Today's date in place of DATE", {"Off", "On"});
		configSwitch(RUN_PARAM, 0.f, 1.f, 1.f, "Run", {"Off", "On"});
		configButton(RESET_PARAM, "Back to the place (YEAR and DATE)");
		for (int p : {(int) SPAN_PARAM, (int) TODAY_PARAM, (int) RUN_PARAM, (int) RESET_PARAM})
			paramQuantities[p]->randomizeEnabled = false;

		configInput(YEAR_INPUT, "Year (10 V is the whole record)");
		configInput(DATE_INPUT, "Date (10 V is a year of days)");
		configInput(CLOCK_INPUT, "Clock (DAY then sets how many pulses make a day)");
		configInput(GUST_INPUT, "Gust (10 V is the whole knob)");
		configInput(STORM_INPUT, "Storm (10 V is the whole knob)");
		configInput(RUN_INPUT, "Run gate (the other way from the button)");
		configInput(RESET_INPUT, "Reset trigger");

		configOutput(TEMP_OUTPUT, "Temperature (0 V at -6 C, 10 V at 29 C)");
		configOutput(LIGHT_OUTPUT, "Daylight (0 V at night, 10 V a clear midsummer noon)");
		configOutput(GLASS_OUTPUT, "Glass (the pressure, reckoned: 0 V at 985 mb, 10 V at 1035)");
		configOutput(WIND_OUTPUT, "Wind (its strength, reckoned, with gusts: 0 to 10 V)");
		configOutput(WEST_OUTPUT, "West (the wind from the west, +; from the east, -: 5 V either way)");
		configOutput(SOUTH_OUTPUT, "South (the wind from the south, +; from the north, -: 5 V either way)");
		configOutput(GALE_OUTPUT, "Gale gate (high while WIND is over 8.5 V)");
		configOutput(DROPS_OUTPUT, "Drops (a trigger for each drop of rain)");
		configOutput(RAINING_OUTPUT, "Raining gate");
		configOutput(FLASH_OUTPUT, "Flash (a trigger for each stroke of lightning)");
		configOutput(THUNDER_OUTPUT, "Thunder (a rumble after each flash, 0 to 10 V)");
		configOutput(FROST_OUTPUT, "Frost gate (high under freezing)");
		configOutput(CHANGE_OUTPUT, "Change (a trigger when the weather turns settled or unsettled)");
		configOutput(NEWDAY_OUTPUT, "New day (a trigger at midnight)");

		weather.setRecord(&record);
		weather.setRate(48000.f);
		today = todayNow();
	}

	void onReset() override {
		weather.reset();
		clockOnce = clockKnown = false;
		sinceClock = 0;
		lastDate = -1.f;
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "pos", json_real(weather.pos)); // how many days on from the place it had got
		return root;
	}
	void dataFromJson(json_t* root) override {
		if (json_t* j = json_object_get(root, "pos")) {
			const double pos = json_number_value(j);
			weather.reset();
			weather.pos = (pos == pos && pos > 0.0 && pos < 1e7) ? pos : 0.0;
		}
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override { weather.setRate(e.sampleRate); }

	// The place: the day YEAR and DATE (or today's date) name, with what is at their jacks.
	double place() {
		const weder::Record& record = theRecord();
		const int last = record.loaded ? record.lastYear : 2025;
		float year = std::round(params[YEAR_PARAM].getValue());
		if (inputs[YEAR_INPUT].isConnected())
			year += std::round(clamp(inputs[YEAR_INPUT].getVoltage(), -10.f, 10.f) * 0.1f * (float) (last - weder::FIRST_YEAR));
		const int y = clamp((int) year, weder::FIRST_YEAR, last);
		int month, day;
		if (params[TODAY_PARAM].getValue() > 0.5f) {
			const int packed = today.load();
			month = clamp(packed / 100 % 100, 1, 12);
			day = clamp(packed % 100, 1, 31);
		}
		else
			monthAndDay((int) std::round(params[DATE_PARAM].getValue()), month, day);
		long index = weder::dayIndex(y, month, day);
		if (inputs[DATE_INPUT].isConnected())
			index += (long) std::round(clamp(inputs[DATE_INPUT].getVoltage(), -10.f, 10.f) * 36.5f);
		return (double) index;
	}

	void process(const ProcessArgs& args) override {
		// turning DATE puts TODAY out
		const float date = params[DATE_PARAM].getValue();
		if (lastDate >= 0.f && date != lastDate)
			params[TODAY_PARAM].setValue(0.f);
		lastDate = date;

		controls.start = place();
		controls.span = SPANS[clamp((int) std::round(params[SPAN_PARAM].getValue()), 0, 8)];
		controls.gust = clamp(params[GUST_PARAM].getValue() + (inputs[GUST_INPUT].isConnected() ? 0.1f * inputs[GUST_INPUT].getVoltage() : 0.f), 0.f, 1.f);
		controls.storm = clamp(params[STORM_PARAM].getValue() + (inputs[STORM_INPUT].isConnected() ? 0.1f * inputs[STORM_INPUT].getVoltage() : 0.f), 0.f, 1.f);

		// RUN: the button, and a gate that says the other
		if (inputs[RUN_INPUT].isConnected())
			runGate = high(runGate, inputs[RUN_INPUT].getVoltage());
		else
			runGate = false;
		bool run = (params[RUN_PARAM].getValue() > 0.5f) != runGate;

		// RESET: the button or a trigger. A jack found high when first seen is not a press.
		bool reset = false;
		const bool button = params[RESET_PARAM].getValue() > 0.5f;
		if (button && !resetButton)
			reset = true;
		resetButton = button;
		if (inputs[RESET_INPUT].isConnected()) {
			const bool now = high(resetHigh, inputs[RESET_INPUT].getVoltage());
			if (now && !resetHigh && resetSeen)
				reset = true;
			resetHigh = now;
			resetSeen = true;
		}
		else
			resetHigh = resetSeen = false;
		if (reset) {
			weather.reset();
			resetLit = 1.f;
		}

		// the length of a day: the knob's, or so many of the clock's pulses
		const float knob = params[DAY_PARAM].getValue();
		if (inputs[CLOCK_INPUT].isConnected()) {
			const int n = PULSES[clamp((int) std::round(knob * 10.f), 0, 10)];
			const bool now = high(clockHigh, inputs[CLOCK_INPUT].getVoltage());
			sinceClock++;
			if (now && !clockHigh && clockSeen) {
				if (clockOnce && sinceClock > 0) {
					period = (float) sinceClock * args.sampleTime;
					clockKnown = true;
				}
				clockOnce = true;
				sinceClock = 0;
				weather.pulse(n);
			}
			clockHigh = now;
			clockSeen = true;
			controls.pulsesToADay = n;
			if (clockKnown)
				controls.dayLength = clamp((float) n * period, 0.02f, 36000.f);
			else
				run = false; // waiting for the clock to say how long
		}
		else {
			clockHigh = clockSeen = clockOnce = clockKnown = false;
			sinceClock = 0;
			controls.pulsesToADay = 0;
			controls.dayLength = weder::dayLengthOf(knob);
		}
		controls.run = run;

		weather.process(controls, out);

		if (out.drop)
			dropPulse.trigger(1e-3f);
		if (out.flash) {
			flashPulse.trigger(1e-3f);
			shownFlash = 1.f;
		}
		if (out.change)
			changePulse.trigger(1e-3f);
		if (out.newDay)
			newDayPulse.trigger(1e-3f);

		outputs[TEMP_OUTPUT].setVoltage(out.temp);
		outputs[LIGHT_OUTPUT].setVoltage(out.light);
		outputs[GLASS_OUTPUT].setVoltage(out.glass);
		outputs[WIND_OUTPUT].setVoltage(out.wind);
		outputs[WEST_OUTPUT].setVoltage(out.west);
		outputs[SOUTH_OUTPUT].setVoltage(out.south);
		outputs[GALE_OUTPUT].setVoltage(out.gale ? 10.f : 0.f);
		outputs[DROPS_OUTPUT].setVoltage(dropPulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[RAINING_OUTPUT].setVoltage(out.raining ? 10.f : 0.f);
		outputs[FLASH_OUTPUT].setVoltage(flashPulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[THUNDER_OUTPUT].setVoltage(out.thunder);
		outputs[FROST_OUTPUT].setVoltage(out.frost ? 10.f : 0.f);
		outputs[CHANGE_OUTPUT].setVoltage(changePulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[NEWDAY_OUTPUT].setVoltage(newDayPulse.process(args.sampleTime) ? 10.f : 0.f);

		if (++lightCount >= 64) {
			lightCount = 0;
			const float passed = 64.f * args.sampleTime;
			resetLit = std::max(0.f, resetLit - passed * 8.f);
			lights[TODAY_LIGHT].setBrightness(params[TODAY_PARAM].getValue() > 0.5f ? 1.f : 0.f);
			lights[RUN_LIGHT].setBrightness(run ? 1.f : 0.f);
			lights[RESET_LIGHT].setBrightness(resetLit);
			shownTime = weather.timeNow();
			shownStorm = controls.storm;
			shownGust = controls.gust;
			shownSeconds = controls.dayLength;
			shownRunning = run;
			shownFlash = std::max(0.f, shownFlash.load() - passed * 5.f);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TWBoneLight : TBase {
	TWBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};

// Where things sit, in pixels (the panel is 330 by 380, 22 HP). The screen
// under the title; six knobs in a row, the place (YEAR, DATE), the time
// (DAY, SPAN) and the weather that is made (GUST, STORM), with a jack under
// all but SPAN; under them TODAY, RUN and RESET; and on the plate the
// fourteen outputs, the slow weather and the wind above, what falls and
// what happens below.
inline float col(float i) { return 34.f + 52.4f * i; }
inline float jack(int i) { return 33.f + 44.f * (float) i; }
const float RUN_X = 146.f, RESET_X = 206.f; // the middle of each button and its jack
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 302.f, SCREEN_H = 74.f;
const float Y_A = 143.f, Y_CV = 179.f, Y_B = 228.f, ROW_1 = 283.f, ROW_2 = 334.f;

// The screen: a chart of the last three days, as a barograph's drum has
// it, the newest at the right. The temperature is the bright line, the
// glass the dim one; the wind is the ragged band along the bottom; rain
// hangs from the top in red. Over it the date and the hour and whether the
// weather is settled; to the right a vane; under it the readings, and which
// of the day's four figures are on record (lit) and which are reckoned.
struct WederScreen : TransparentWidget {
	Weder* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor dark = nvgRGB(0x3a, 0x38, 0x32);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);
		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		const bool lettered = font && font->handle >= 0;
		if (lettered)
			nvgFontFaceId(vg, font->handle);

		const weder::Record& record = theRecord();
		if (!record.loaded) {
			if (lettered) {
				nvgFontSize(vg, 8.f);
				nvgTextLetterSpacing(vg, 2.f);
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, blood);
				nvgText(vg, w / 2.f, h / 2.f - 5.f, "NO RECORD", NULL);
				nvgFontSize(vg, 5.6f);
				nvgTextLetterSpacing(vg, 1.f);
				nvgFillColor(vg, ash);
				nvgText(vg, w / 2.f, h / 2.f + 7.f, "res/weder/weder.bin is missing from the plugin", NULL);
			}
		}
		else {
			// what there is to show: as the module has it, or as a new one would on a day of the winter of 1947
			double now = (double) weder::dayIndex(1947, 3, 16) + 0.71;
			float storm = 0.5f, gust = 0.5f, seconds = 4.f, flash = 0.f;
			if (module) {
				now = module->shownTime.load();
				storm = module->shownStorm.load();
				gust = module->shownGust.load();
				seconds = module->shownSeconds.load();
				flash = module->shownFlash.load();
			}
			weder::Sky sky;
			sky.record = &record;
			const float cx = 5.f, cy = 15.f, cw = w - 10.f - 31.f, ch = 41.f, bottom = cy + ch;
			const double back = 3.0;
			const int N = (int) (cw / 2.f);
			auto across = [&](double t) { return cx + cw * (float) ((t - (now - back)) / back); };

			// the paper: a line at each midnight, and one at freezing
			nvgStrokeColor(vg, nvgRGB(0x22, 0x20, 0x1c));
			nvgStrokeWidth(vg, 1.f);
			for (double m = std::floor(now); m > now - back; m -= 1.0) {
				nvgBeginPath(vg);
				nvgMoveTo(vg, across(m), cy);
				nvgLineTo(vg, across(m), bottom);
				nvgStroke(vg);
			}
			const float freezing = cy + ch * (1.f - (0.f - weder::TEMP_LOW) / (weder::TEMP_HIGH - weder::TEMP_LOW));
			for (float x = cx; x < cx + cw; x += 6.f) {
				nvgBeginPath(vg);
				nvgMoveTo(vg, x, freezing);
				nvgLineTo(vg, x + 2.f, freezing);
				nvgStroke(vg);
			}

			// the wind, a ragged band along the bottom
			nvgBeginPath(vg);
			nvgMoveTo(vg, cx, bottom);
			for (int k = 0; k <= N; k++) {
				const double t = now - back + back * k / N;
				float west, south;
				sky.gusted(t, storm, gust, seconds, west, south);
				nvgLineTo(vg, cx + cw * k / N, bottom - 1.f - 15.f * std::min(1.f, std::sqrt(west * west + south * south) / 10.f));
			}
			nvgLineTo(vg, cx + cw, bottom);
			nvgClosePath(vg);
			nvgFillColor(vg, nvgRGBA(0x7a, 0x76, 0x6c, 80));
			nvgFill(vg);

			// rain, hanging from the top
			nvgStrokeColor(vg, blood);
			nvgStrokeWidth(vg, 1.f);
			for (int k = 0; k <= N; k++) {
				const float hard = sky.rain(now - back + back * k / N, storm);
				if (hard <= 0.f)
					continue;
				const float x = cx + cw * k / N;
				nvgBeginPath(vg);
				nvgMoveTo(vg, x, cy);
				nvgLineTo(vg, x, cy + 2.f + 13.f * hard);
				nvgStroke(vg);
			}

			// the glass, dim, and the temperature, bright
			nvgLineJoin(vg, NVG_ROUND);
			nvgBeginPath(vg);
			for (int k = 0; k <= N; k++) {
				const float p = sky.glass(now - back + back * k / N);
				const float y = cy + ch * (1.f - clamp((p - weder::GLASS_LOW) / (weder::GLASS_HIGH - weder::GLASS_LOW), 0.f, 1.f));
				if (k == 0)
					nvgMoveTo(vg, cx, y);
				else
					nvgLineTo(vg, cx + cw * k / N, y);
			}
			nvgStrokeColor(vg, ash);
			nvgStrokeWidth(vg, 1.f);
			nvgStroke(vg);
			nvgBeginPath(vg);
			for (int k = 0; k <= N; k++) {
				const float c = sky.temp(now - back + back * k / N);
				const float y = cy + ch * (1.f - clamp((c - weder::TEMP_LOW) / (weder::TEMP_HIGH - weder::TEMP_LOW), 0.f, 1.f));
				if (k == 0)
					nvgMoveTo(vg, cx, y);
				else
					nvgLineTo(vg, cx + cw * k / N, y);
			}
			nvgStrokeColor(vg, bone);
			nvgStrokeWidth(vg, 1.3f);
			nvgStroke(vg);

			// lightning lights the paper
			if (flash > 0.f) {
				nvgBeginPath(vg);
				nvgRect(vg, 1.f, 1.f, w - 2.f, h - 2.f);
				nvgFillColor(vg, nvgRGBA(0xf2, 0xee, 0xe2, (unsigned char) (110.f * std::min(1.f, flash))));
				nvgFill(vg);
			}

			// the vane: an arrow going the way the wind is going
			float west, south;
			sky.gusted(now, storm, gust, seconds, west, south);
			const float speed = std::sqrt(west * west + south * south);
			float bearing = std::atan2(-west, -south) * 180.f / (float) M_PI;
			if (bearing < 0.f)
				bearing += 360.f;
			const float vx = w - 20.f, vy = cy + 15.f, vr = 11.f;
			nvgBeginPath(vg);
			nvgCircle(vg, vx, vy, vr + 2.f);
			nvgStrokeColor(vg, dark);
			nvgStrokeWidth(vg, 1.f);
			nvgStroke(vg);
			nvgBeginPath(vg);
			nvgMoveTo(vg, vx, vy - vr - 2.f);
			nvgLineTo(vg, vx, vy - vr + 1.5f);
			nvgStrokeColor(vg, ash);
			nvgStroke(vg);
			if (speed > 0.05f) {
				const float a = bearing * (float) M_PI / 180.f;
				const float ux = std::sin(a), uy = -std::cos(a); // toward where it is from
				const float reach = vr * (0.45f + 0.55f * std::min(1.f, speed / 7.f));
				nvgBeginPath(vg);
				nvgMoveTo(vg, vx + reach * ux, vy + reach * uy);
				nvgLineTo(vg, vx - reach * ux, vy - reach * uy);
				nvgStrokeColor(vg, bone);
				nvgStrokeWidth(vg, 1.3f);
				nvgStroke(vg);
				nvgBeginPath(vg);
				nvgMoveTo(vg, vx - reach * ux, vy - reach * uy);
				nvgLineTo(vg, vx - (reach - 4.5f) * ux + 2.8f * uy, vy - (reach - 4.5f) * uy - 2.8f * ux);
				nvgLineTo(vg, vx - (reach - 4.5f) * ux - 2.8f * uy, vy - (reach - 4.5f) * uy + 2.8f * ux);
				nvgClosePath(vg);
				nvgFillColor(vg, bone);
				nvgFill(vg);
			}

			if (lettered) {
				const long day = record.wrap((long) std::floor(now));
				const weder::Date date = weder::dateOf(day);
				const int minutes = clamp((int) ((now - std::floor(now)) * 1440.0), 0, 1439);
				std::string month = MONTHS[date.month - 1];
				for (char& c : month)
					c = (char) std::toupper((unsigned char) c);
				// the date in full and the hour; whether the weather is settled
				nvgFontSize(vg, 6.4f);
				nvgTextLetterSpacing(vg, 1.5f);
				nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
				nvgFillColor(vg, bone);
				const float end = nvgText(vg, 6.f, 10.5f, string::f("%d %s %d", date.day, month.c_str(), date.year).c_str(), NULL);
				nvgFillColor(vg, ash);
				nvgText(vg, end + 6.f, 10.5f, string::f("%02d:%02d", minutes / 60, minutes % 60).c_str(), NULL);
				nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
				const bool fair = sky.settled(now);
				nvgFillColor(vg, fair ? ash : bone);
				nvgText(vg, w - 6.f, 10.5f, fair ? "SETTLED" : "UNSETTLED", NULL);

				// where the wind is from, under the vane
				nvgFontSize(vg, 5.6f);
				nvgTextLetterSpacing(vg, 1.f);
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
				nvgFillColor(vg, bone);
				nvgText(vg, vx + 0.5f, vy + vr + 11.f, speed > 0.05f ? POINTS[(int) (bearing / 22.5f + 0.5f) % 16] : "-", NULL);

				// the readings
				nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
				nvgFillColor(vg, bone);
				float x = nvgText(vg, 6.f, h - 6.f, string::f("%.1f\xc2\xb0" "C", sky.temp(now)).c_str(), NULL);
				nvgFillColor(vg, ash);
				x = nvgText(vg, x + 7.f, h - 6.f, string::f("%.0f MB", sky.glass(now)).c_str(), NULL);
				nvgFillColor(vg, bone);
				x = nvgText(vg, x + 7.f, h - 6.f, weder::beaufort(speed), NULL);
				const float falling = sky.rain(now, storm);
				if (falling > 0.f) {
					nvgFillColor(vg, blood);
					nvgText(vg, x + 7.f, h - 6.f, falling > 0.66f ? "DOWNPOUR" : (falling > 0.25f ? "RAIN" : "DRIZZLE"), NULL);
				}

				// which of the day's figures are on record, and which are reckoned
				nvgFontSize(vg, 4.8f);
				nvgTextLetterSpacing(vg, 0.8f);
				nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
				static const char* const figures[4] = {"RAIN", "HIGH", "LOW", "MEAN"};
				const bool onRecord[4] = {record.hasRain(day), record.hasSwing(day), record.hasSwing(day), true};
				float right = w - 6.f;
				for (int k = 0; k < 4; k++) {
					nvgFillColor(vg, onRecord[k] ? bone : dark);
					float bounds[4];
					nvgTextBounds(vg, right, h - 6.f, figures[k], NULL, bounds);
					nvgText(vg, right, h - 6.f, figures[k], NULL);
					right = bounds[0] - 5.f;
				}
			}
		}
		nvgResetScissor(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, 2.5f);
		nvgStrokeColor(vg, dark);
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		nvgRestore(vg);
	}
};

struct WederLabels : TransparentWidget {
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
				const float x = 0.5f * (col(4) + col(5)) + 2.f - w / 2.f, y = Y_B - 3.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "WEDER", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "STORM MODULATION", NULL);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const tops[6] = {"YEAR", "DATE", "DAY", "SPAN", "GUST", "STORM"};
		for (int i = 0; i < 6; i++)
			nvgText(vg, col(i) + 0.75f, Y_A - 21.f, tops[i], NULL);
		nvgText(vg, col(1) + 0.75f, Y_B - 17.f, "TODAY", NULL);
		nvgText(vg, RUN_X - 0.25f, Y_B - 17.f, "RUN", NULL);
		nvgText(vg, RESET_X - 0.25f, Y_B - 17.f, "RESET", NULL);
		// what DAY's jack is
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, col(2) + 0.5f, Y_CV + 20.f, "CLOCK", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.1f);
		static const char* const upper[7] = {"TEMP", "LIGHT", "GLASS", "WIND", "WEST", "SOUTH", "GALE"};
		static const char* const lower[7] = {"DROPS", "RAINING", "FLASH", "THUNDER", "FROST", "CHANGE", "NEW DAY"};
		for (int i = 0; i < 7; i++) {
			nvgText(vg, jack(i) + 0.55f, ROW_1 - 17.5f, upper[i], NULL);
			nvgText(vg, jack(i) + 0.55f, ROW_2 - 17.5f, lower[i], NULL);
		}
		nvgRestore(vg);
	}
};

} // namespace

struct WederWidget : ModuleWidget {
	WederWidget(Weder* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Weder.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		WederLabels* labels = new WederLabels;
		labels->box.size = box.size;
		addChild(labels);

		WederScreen* screen = new WederScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		// the six knobs, and the jacks under them (DAY's is the clock; SPAN has none)
		static const int knobs[6] = {Weder::YEAR_PARAM, Weder::DATE_PARAM, Weder::DAY_PARAM, Weder::SPAN_PARAM, Weder::GUST_PARAM, Weder::STORM_PARAM};
		static const int under[6] = {Weder::YEAR_INPUT, Weder::DATE_INPUT, Weder::CLOCK_INPUT, -1, Weder::GUST_INPUT, Weder::STORM_INPUT};
		for (int i = 0; i < 6; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(i), Y_A), module, knobs[i]));
			if (under[i] >= 0)
				addInput(createInputCentered<PJ301MPort>(Vec(col(i), Y_CV), module, under[i]));
		}

		// TODAY; RUN and RESET, each with its jack
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TWBoneLight<>>>>(Vec(col(1), Y_B), module, Weder::TODAY_PARAM, Weder::TODAY_LIGHT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TWBoneLight<>>>>(Vec(RUN_X - 15.f, Y_B), module, Weder::RUN_PARAM, Weder::RUN_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(RUN_X + 13.f, Y_B), module, Weder::RUN_INPUT));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<TWBoneLight<>>>>(Vec(RESET_X - 15.f, Y_B), module, Weder::RESET_PARAM, Weder::RESET_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(RESET_X + 13.f, Y_B), module, Weder::RESET_INPUT));

		for (int i = 0; i < 7; i++) {
			addOutput(createOutputCentered<PJ301MPort>(Vec(jack(i), ROW_1), module, Weder::TEMP_OUTPUT + i));
			addOutput(createOutputCentered<PJ301MPort>(Vec(jack(i), ROW_2), module, Weder::DROPS_OUTPUT + i));
		}
	}

	// The computer's date is asked for here, not in the audio thread.
	int untilAsked = 0;
#ifndef MOVEMENTS_SELFTEST
	void step() override {
		ModuleWidget::step();
		Weder* m = dynamic_cast<Weder*>(module);
		if (m && m->todayFromClock && --untilAsked <= 0) {
			untilAsked = 30;
			m->today = Weder::todayNow();
		}
	}
#else
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Weder* m = dynamic_cast<Weder*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Weder* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to weder-selftest.log in the Rack user folder.
void WederWidget::selfTest(Weder* m) {
	FILE* log = std::fopen(asset::user("weder-selftest.log").c_str(), "w");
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
	const weder::Record& record = theRecord();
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
	bool finite = true, ranged = true;
	// what the outputs did over a run
	int rises[Weder::OUTPUTS_LEN];
	long highFor[Weder::OUTPUTS_LEN], longest[Weder::OUTPUTS_LEN], lasting[Weder::OUTPUTS_LEN];
	float least[Weder::OUTPUTS_LEN], most[Weder::OUTPUTS_LEN], last[Weder::OUTPUTS_LEN], jump[Weder::OUTPUTS_LEN];
	auto forget = [&]() {
		for (int o = 0; o < Weder::OUTPUTS_LEN; o++) {
			rises[o] = 0;
			highFor[o] = longest[o] = lasting[o] = 0;
			least[o] = 99.f;
			most[o] = -99.f;
			jump[o] = 0.f;
			last[o] = volts(o);
		}
	};
	auto step = [&]() {
		m->process(args);
		args.frame++;
		for (int o = 0; o < Weder::OUTPUTS_LEN; o++) {
			const float v = volts(o);
			finite = finite && std::isfinite(v);
			ranged = ranged && v >= ((o == Weder::WEST_OUTPUT || o == Weder::SOUTH_OUTPUT) ? -5.f : 0.f) && v <= 10.f;
			if (v > 5.f && last[o] <= 5.f)
				rises[o]++;
			if (v > 5.f) {
				highFor[o]++;
				lasting[o]++;
				longest[o] = std::max(longest[o], lasting[o]);
			}
			else
				lasting[o] = 0;
			least[o] = std::min(least[o], v);
			most[o] = std::max(most[o], v);
			jump[o] = std::max(jump[o], std::fabs(v - last[o]));
			last[o] = v;
		}
	};
	auto run = [&](double seconds) {
		for (long i = 0; i < (long) (seconds * RATE + 0.5); i++)
			step();
	};
	auto dateKnob = [&](int month, int day) { return (float) weder::dayIndex(1772, month, day); };
	auto fresh = [&](int year, int month, int day, float dayKnob) {
		// everything as it comes but the place and the day's length; nothing patched but the outputs
		for (int p = 0; p < Weder::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Weder::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Weder::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		set(Weder::YEAR_PARAM, (float) year);
		set(Weder::DATE_PARAM, dateKnob(month, day));
		set(Weder::TODAY_PARAM, 0.f);
		set(Weder::DAY_PARAM, dayKnob);
		m->onReset();
		m->resetButton = false;
		m->runGate = false;
		step();
		forget();
	};
	auto begin = [&]() { // from the place again, with the controls as they now are
		m->onReset();
		step();
		forget();
	};
	auto where = [&]() { return m->weather.timeNow(); };
	auto knobFor = [&](float seconds) { return std::log(seconds / weder::DAY_LEAST) / std::log(weder::DAY_MOST / weder::DAY_LEAST); };
	m->todayFromClock = false;
	m->today = 20261227;
	m->onSampleRateChange(Module::SampleRateChangeEvent{RATE, 1.f / RATE});

	// the record, and what the controls say
	check(record.loaded, "the record is read from the plugin's own folder");
	check(record.lastYear >= 2025 && m->paramQuantities[Weder::YEAR_PARAM]->getMaxValue() == (float) record.lastYear && m->paramQuantities[Weder::YEAR_PARAM]->getMinValue() == 1772.f, string::f("YEAR goes from 1772 to the record's last whole year (%d)", record.lastYear));
	for (int p = 0; p < Weder::PARAMS_LEN; p++)
		set(p, m->paramQuantities[p]->getDefaultValue());
	check(m->paramQuantities[Weder::YEAR_PARAM]->getDisplayValueString() == "1947", "YEAR comes at 1947");
	check(m->paramQuantities[Weder::DAY_PARAM]->getDisplayValueString().find("4.0") == 0, "DAY comes at 4 s a day: " + m->paramQuantities[Weder::DAY_PARAM]->getDisplayValueString());
	check(m->paramQuantities[Weder::SPAN_PARAM]->getDisplayValueString() == "Never goes back", "SPAN comes at never");
	check(m->paramQuantities[Weder::GUST_PARAM]->getDisplayValueString() == "natural" && m->paramQuantities[Weder::STORM_PARAM]->getDisplayValueString() == "as recorded", "GUST comes at natural and STORM at as recorded");
	set(Weder::DATE_PARAM, dateKnob(2, 29));
	set(Weder::TODAY_PARAM, 0.f);
	check(m->paramQuantities[Weder::DATE_PARAM]->getDisplayValueString() == "29 February", "DATE has a 29th of February: " + m->paramQuantities[Weder::DATE_PARAM]->getDisplayValueString());
	set(Weder::DATE_PARAM, 365.f);
	check(m->paramQuantities[Weder::DATE_PARAM]->getDisplayValueString() == "31 December", "and ends at the 31st of December");
	set(Weder::DAY_PARAM, 0.f);
	const std::string shortest = m->paramQuantities[Weder::DAY_PARAM]->getDisplayValueString();
	set(Weder::DAY_PARAM, 1.f);
	check(shortest == "100 ms a day" && m->paramQuantities[Weder::DAY_PARAM]->getDisplayValueString() == "10 min 00 s a day", "DAY goes from a tenth of a second to ten minutes: " + shortest + ", " + m->paramQuantities[Weder::DAY_PARAM]->getDisplayValueString());

	// TODAY
	for (int p = 0; p < Weder::PARAMS_LEN; p++)
		set(p, m->paramQuantities[p]->getDefaultValue());
	m->onReset();
	run(0.01);
	weder::Date d = weder::dateOf((long) std::floor(where()));
	check(d.year == 1947 && d.month == 12 && d.day == 27, string::f("as it comes, with TODAY lit, it begins on today's date in 1947 (%d %s %d)", d.day, MONTHS[d.month - 1], d.year));
	check(m->lights[Weder::TODAY_LIGHT].getBrightness() > 0.9f && m->lights[Weder::RUN_LIGHT].getBrightness() > 0.9f, "TODAY and RUN are lit");
	set(Weder::DATE_PARAM, dateKnob(9, 1));
	run(0.01);
	d = weder::dateOf((long) std::floor(where()));
	check(m->params[Weder::TODAY_PARAM].getValue() < 0.5f && d.month == 9 && d.day == 1, string::f("turning DATE puts TODAY out and goes to the date turned to (%d %s)", d.day, MONTHS[d.month - 1]));
	fresh(1947, 2, 29, knobFor(4.f));
	d = weder::dateOf((long) std::floor(where()));
	check(d.month == 3 && d.day == 1, "the 29th of February in a year without one is the 1st of March");

	// a day goes by
	fresh(1976, 6, 25, knobFor(1.f));
	run(3.2);
	check(rises[Weder::NEWDAY_OUTPUT] == 3 && longest[Weder::NEWDAY_OUTPUT] >= 47 && longest[Weder::NEWDAY_OUTPUT] <= 49 && most[Weder::NEWDAY_OUTPUT] == 10.f, string::f("with a day of 1 s, 3.2 seconds have three midnights, each a 10 V trigger of a millisecond (%d, %ld samples)", rises[Weder::NEWDAY_OUTPUT], longest[Weder::NEWDAY_OUTPUT]));
	check(most[Weder::TEMP_OUTPUT] > 8.5f && least[Weder::TEMP_OUTPUT] > 4.f && most[Weder::TEMP_OUTPUT] - least[Weder::TEMP_OUTPUT] > 3.f, string::f("25 to 28 June 1976 are hot by day and cooler by night (TEMP %.2f to %.2f V)", least[Weder::TEMP_OUTPUT], most[Weder::TEMP_OUTPUT]));
	check(least[Weder::LIGHT_OUTPUT] == 0.f && most[Weder::LIGHT_OUTPUT] > 7.f, string::f("LIGHT is dark at night and bright at noon (to %.2f V)", most[Weder::LIGHT_OUTPUT]));
	check(rises[Weder::FROST_OUTPUT] == 0 && rises[Weder::DROPS_OUTPUT] == 0 && highFor[Weder::RAINING_OUTPUT] == 0, "there is no frost and no rain in them");
	check(jump[Weder::TEMP_OUTPUT] < 0.01f && jump[Weder::GLASS_OUTPUT] < 0.01f && jump[Weder::WIND_OUTPUT] < 0.05f, string::f("the voltages move without steps (most in a sample: TEMP %.4f, GLASS %.4f, WIND %.4f V)", jump[Weder::TEMP_OUTPUT], jump[Weder::GLASS_OUTPUT], jump[Weder::WIND_OUTPUT]));

	// frost
	fresh(1838, 1, 19, knobFor(1.f));
	run(2.0);
	check(highFor[Weder::FROST_OUTPUT] > (long) (1.9 * RATE) && most[Weder::TEMP_OUTPUT] < 1.5f, string::f("19 and 20 January 1838 are under freezing throughout: FROST stays high (TEMP to %.2f V)", most[Weder::TEMP_OUTPUT]));

	// rain
	fresh(1987, 10, 15, knobFor(4.f));
	run(4.0);
	check(rises[Weder::DROPS_OUTPUT] > 40 && rises[Weder::DROPS_OUTPUT] < 125 && longest[Weder::DROPS_OUTPUT] <= 49, string::f("15 October 1987 at 4 s a day: %d drops, each a trigger of a millisecond", rises[Weder::DROPS_OUTPUT]));
	check(highFor[Weder::RAINING_OUTPUT] > (long) (3.0 * RATE), "and RAINING is high for most of it");
	const int drops = rises[Weder::DROPS_OUTPUT];
	fresh(1987, 10, 15, knobFor(4.f));
	run(4.0);
	check(rises[Weder::DROPS_OUTPUT] == drops, "played again it has the same drops");
	fresh(1987, 10, 15, knobFor(4.f));
	set(Weder::STORM_PARAM, 0.f);
	begin();
	run(4.0);
	check(rises[Weder::DROPS_OUTPUT] == 0 && highFor[Weder::RAINING_OUTPUT] == 0, "with STORM at dry it has none");
	fresh(1987, 10, 15, knobFor(4.f));
	set(Weder::STORM_PARAM, 0.f);
	plug(Weder::STORM_INPUT, 5.f);
	begin();
	run(4.0);
	check(rises[Weder::DROPS_OUTPUT] == drops, "5 V at STORM's jack with the knob at dry is as recorded again");

	// thunder
	weder::Sky sky;
	sky.record = &record;
	long thundery = -1;
	for (long day = weder::dayIndex(1975, 6, 1); day < weder::dayIndex(1976, 1, 1) && thundery < 0; day++)
		if (sky.thundery(day, 0.5f) && !sky.thundery(day - 1, 0.5f) && !sky.thundery(day + 1, 0.5f))
			thundery = day;
	d = weder::dateOf(thundery);
	fresh(d.year, d.month, d.day, knobFor(8.f));
	run(8.0);
	const int flashes = rises[Weder::FLASH_OUTPUT];
	set(Weder::RUN_PARAM, 0.f);
	run(8.0);
	check(flashes >= 3 && most[Weder::THUNDER_OUTPUT] > 3.f, string::f("%d %s %d is a thundery day: %d flashes, and THUNDER rumbles to %.1f V", d.day, MONTHS[d.month - 1], d.year, flashes, most[Weder::THUNDER_OUTPUT]));
	check(volts(Weder::THUNDER_OUTPUT) < 0.05f, "which has died away eight seconds on");

	// wind and gusts
	fresh(1990, 1, 25, knobFor(8.f));
	set(Weder::GUST_PARAM, 0.f);
	begin();
	run(8.0);
	const float calmJump = jump[Weder::WIND_OUTPUT], calmMost = most[Weder::WIND_OUTPUT];
	fresh(1990, 1, 25, knobFor(8.f));
	set(Weder::GUST_PARAM, 1.f);
	begin();
	run(8.0);
	check(most[Weder::WIND_OUTPUT] > calmMost + 0.5f && jump[Weder::WIND_OUTPUT] > 3.f * calmJump, string::f("GUST at the top makes the wind of 25 January 1990 rougher and its peaks higher (%.2f V against %.2f with none)", most[Weder::WIND_OUTPUT], calmMost));
	check(rises[Weder::GALE_OUTPUT] >= 1, "and GALE goes high in it");
	check(most[Weder::WEST_OUTPUT] > 2.f, string::f("that day's wind is from the west (WEST to %.2f V)", most[Weder::WEST_OUTPUT]));
	fresh(1990, 1, 25, knobFor(8.f));
	set(Weder::GUST_PARAM, 0.f);
	plug(Weder::GUST_INPUT, 10.f);
	begin();
	run(8.0);
	check(most[Weder::WIND_OUTPUT] > calmMost + 0.5f, "10 V at GUST's jack with the knob at none is the top");

	// RUN
	fresh(1947, 3, 16, knobFor(1.f));
	run(0.5);
	set(Weder::RUN_PARAM, 0.f);
	run(0.01);
	const double stopped = where();
	run(1.0);
	check(where() == stopped && m->lights[Weder::RUN_LIGHT].getBrightness() < 0.1f, "with RUN put out the weather stands still, and the light is out");
	plug(Weder::RUN_INPUT, 10.f);
	run(0.5);
	check(where() > stopped + 0.45, "a gate at RUN's jack sets it going while RUN is out");
	set(Weder::RUN_PARAM, 1.f);
	const double again = where();
	run(0.5);
	check(where() == again || where() - again < 0.001, "and stops it while RUN is lit");

	// RESET
	fresh(1947, 3, 16, knobFor(1.f));
	run(2.3);
	set(Weder::RESET_PARAM, 1.f);
	run(0.002);
	set(Weder::RESET_PARAM, 0.f);
	check(where() - (double) weder::dayIndex(1947, 3, 16) < 0.01 && m->lights[Weder::RESET_LIGHT].getBrightness() > 0.5f, "the RESET button goes back to the place, and lights");
	run(1.3);
	plug(Weder::RESET_INPUT, 10.f);
	run(0.01);
	check(where() - (double) weder::dayIndex(1947, 3, 16) > 1.3, "a RESET jack found high when it is first seen is not a press");
	plug(Weder::RESET_INPUT, 0.f);
	run(0.01);
	plug(Weder::RESET_INPUT, 10.f);
	run(0.002);
	check(where() - (double) weder::dayIndex(1947, 3, 16) < 0.01, "a trigger at it goes back");
	unplug(Weder::RESET_INPUT);

	// SPAN
	fresh(1947, 3, 16, knobFor(0.5f));
	set(Weder::SPAN_PARAM, 1.f); // two days
	begin();
	run(3.2);
	check(where() < (double) weder::dayIndex(1947, 3, 18) && where() >= (double) weder::dayIndex(1947, 3, 16) && rises[Weder::NEWDAY_OUTPUT] == 6, string::f("with SPAN at two days it plays 16 and 17 March over and over (NEW DAY %d times in 6.4 days)", rises[Weder::NEWDAY_OUTPUT]));

	// the jacks under YEAR and DATE
	fresh(1772, 1, 1, knobFor(4.f));
	plug(Weder::YEAR_INPUT, 10.f);
	run(0.01);
	d = weder::dateOf((long) std::floor(where()));
	check(d.year == record.lastYear && d.month == 1 && d.day == 1, string::f("10 V at YEAR's jack with the knob at 1772 is the record's last year (%d)", d.year));
	plug(Weder::YEAR_INPUT, 0.f);
	plug(Weder::DATE_INPUT, 5.f);
	run(0.01);
	const long moved = (long) std::floor(where()) - weder::dayIndex(1772, 1, 1);
	check(moved >= 182 && moved <= 183, string::f("5 V at DATE's jack is half a year on (%ld days)", moved));
	unplug(Weder::YEAR_INPUT);
	unplug(Weder::DATE_INPUT);

	// a clock leads
	fresh(1947, 3, 16, 0.3f); // the fourth place of eleven: 4 pulses to a day
	plug(Weder::CLOCK_INPUT, 0.f);
	check(m->paramQuantities[Weder::DAY_PARAM]->getDisplayValueString() == "4 pulses of the clock to a day", "with a clock patched DAY says how many pulses make a day: " + m->paramQuantities[Weder::DAY_PARAM]->getDisplayValueString());
	run(0.3);
	check(where() - (double) weder::dayIndex(1947, 3, 16) < 0.001, "and the weather waits for the clock");
	const double began = where();
	for (int pulse = 0; pulse < 25; pulse++) { // a pulse every 0.1 s
		plug(Weder::CLOCK_INPUT, 10.f);
		run(0.01);
		plug(Weder::CLOCK_INPUT, 0.f);
		run(0.09);
	}
	check(std::fabs((where() - began) - 6.0) < 0.3, string::f("24 pulses after the first, at 4 to a day, are six days (%.2f)", where() - began));
	const double held = where();
	run(1.0);
	check(where() - held < 0.26 && std::fabs(where() * 4.0 - std::round(where() * 4.0)) < 1e-6, "when the clock stops the weather waits at the next quarter of the day");
	unplug(Weder::CLOCK_INPUT);

	// CHANGE, over a year
	fresh(1950, 1, 1, 0.f);
	run(36.5);
	const int turns = record.turnsAYear(weder::dayIndex(1950, 1, 1), weder::dayIndex(1951, 1, 1));
	check(std::abs(rises[Weder::CHANGE_OUTPUT] - turns) <= 1 && rises[Weder::NEWDAY_OUTPUT] == 365, string::f("1950 in 36.5 s: CHANGE fires %d times for the weather's %d turns, NEW DAY 365 times (%d)", rises[Weder::CHANGE_OUTPUT], turns, rises[Weder::NEWDAY_OUTPUT]));
	check(least[Weder::GLASS_OUTPUT] < 2.5f && most[Weder::GLASS_OUTPUT] > 8.f, string::f("and GLASS goes from %.2f to %.2f V", least[Weder::GLASS_OUTPUT], most[Weder::GLASS_OUTPUT]));

	// the patch keeps where the weather had got to
	fresh(1947, 3, 16, knobFor(1.f));
	run(5.4);
	const double got = where();
	json_t* saved = m->dataToJson();
	m->onReset();
	run(0.01);
	check(where() - (double) weder::dayIndex(1947, 3, 16) < 0.02, "a reset of the module goes back to the place");
	m->dataFromJson(saved);
	json_decref(saved);
	run(0.001);
	check(std::fabs(where() - got) < 0.01, string::f("a patch saved 5.4 days on opens 5.4 days on (%.2f)", where() - (double) weder::dayIndex(1947, 3, 16)));

	// other rates
	for (float rate : {44100.f, 96000.f}) {
		m->onSampleRateChange(Module::SampleRateChangeEvent{rate, 1.f / rate});
		args.sampleRate = rate;
		args.sampleTime = 1.f / rate;
		fresh(1976, 7, 2, knobFor(1.f));
		for (long i = 0; i < (long) (3.0 * rate); i++)
			step();
		check(rises[Weder::NEWDAY_OUTPUT] == 3, string::f("at %.0f Hz a day of 1 s is still 1 s (%d midnights in 3 s)", rate, rises[Weder::NEWDAY_OUTPUT]));
	}
	m->onSampleRateChange(Module::SampleRateChangeEvent{RATE, 1.f / RATE});
	args.sampleRate = RATE;
	args.sampleTime = 1.f / RATE;

	check(finite && ranged, "every output through all of this was a number and within its range");

	// leave it as it comes
	for (int p = 0; p < Weder::PARAMS_LEN; p++)
		set(p, m->paramQuantities[p]->getDefaultValue());
	for (int i = 0; i < Weder::INPUTS_LEN; i++)
		unplug(i);
	for (int o = 0; o < Weder::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();
	m->todayFromClock = true;
	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelWeder = createModel<Weder, WederWidget>("Weder");
