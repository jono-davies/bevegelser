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
#include "weder/Link.hpp"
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
	if (seconds < 3600.f)
		return string::f("%d min %02d s", (int) (seconds / 60.f), (int) std::fmod(seconds, 60.f));
	return string::f("%d h %02d min", (int) (seconds / 3600.f), (int) (std::fmod(seconds, 3600.f) / 60.f));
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
			if (m && m->dayScale == Weder::TRUE_DAY)
				return "24 hours a day (the menu's choice; the knob is not used)";
			if (m && m->dayScale == Weder::TEN_TIMES)
				return lengthText(10.f * weder::dayLengthOf(getValue())) + " a day (ten times the knob, the menu's choice)";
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

	// The menu's A day lasts: what DAY says, ten times that, or a true day.
	enum DayScale { AS_KNOB, TEN_TIMES, TRUE_DAY };
	int dayScale = AS_KNOB;
	float dayLengthNow(float knob) const {
		if (dayScale == TRUE_DAY)
			return weder::DAY_LONGEST;
		return weder::dayLengthOf(knob) * (dayScale == TEN_TIMES ? 10.f : 1.f);
	}

	// for an expander at the right
	uint32_t toldSerial = 0;
	float wetDays = 0.f;
	bool hardFrost = false;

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
		dayScale = AS_KNOB;
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "pos", json_real(weather.pos)); // how many days on from the place it had got
		json_object_set_new(root, "dayScale", json_integer(dayScale));
		return root;
	}
	void dataFromJson(json_t* root) override {
		if (json_t* j = json_object_get(root, "pos")) {
			const double pos = json_number_value(j);
			weather.reset();
			weather.pos = (pos == pos && pos > 0.0 && pos < 1e7) ? pos : 0.0;
		}
		// a patch from before there was a choice opens at what the knob says
		json_t* j = json_object_get(root, "dayScale");
		dayScale = j ? clamp((int) json_integer_value(j), (int) AS_KNOB, (int) TRUE_DAY) : (int) AS_KNOB;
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
				controls.dayLength = clamp((float) n * period, 0.02f, weder::DAY_LONGEST);
			else
				run = false; // waiting for the clock to say how long
		}
		else {
			clockHigh = clockSeen = clockOnce = clockKnown = false;
			sinceClock = 0;
			controls.pulsesToADay = 0;
			controls.dayLength = dayLengthNow(knob);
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

		// an expander at the right is told the weather, with more than the jacks carry
		if (rightExpander.module && rightExpander.module->model == modelWederExpander) {
			if (weder::Told* told = (weder::Told*) rightExpander.module->leftExpander.producerMessage) {
				const weder::Record& record = theRecord();
				const double whole = std::floor(out.time);
				weder::Air& air = told->air;
				air.wind = 2.f * out.speed; // m/s
				air.rain = out.falling;
				air.degrees = out.degrees;
				air.light = 0.1f * out.light;
				air.day = record.loaded ? (float) (record.yearDay[(size_t) record.wrap((long) whole)] - 1) + (float) (out.time - whole) : 130.f;
				air.hour = 24.f * (float) (out.time - whole);
				air.hoursHeard = controls.dayLength >= weder::HOURS_HEARD_FROM;
				air.drop = out.drop;
				air.strike = out.flash;
				air.strikeFar = out.far;
				air.thunder = 0.1f * out.thunder;
				air.wetDays = wetDays;
				air.hardFrost = hardFrost;
				told->time = out.time;
				told->dayLength = controls.dayLength;
				told->running = run;
				told->serial = ++toldSerial;
				rightExpander.module->leftExpander.requestMessageFlip();
			}
		}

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
			// how wet the last three days were, and whether all three froze hard
			const weder::Record& record = theRecord();
			if (record.loaded) {
				const long today = (long) std::floor(out.time);
				float rain = 0.f, warmest = -99.f;
				for (int back = 0; back < 3; back++) {
					const size_t d = (size_t) record.wrap(today - back);
					rain += record.rain[d];
					warmest = std::max(warmest, record.mean[d]);
				}
				wetDays = rain * weder::rainScale(controls.storm);
				hardFrost = warmest < -1.f;
			}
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

	void appendContextMenu(Menu* menu) override {
		Weder* m = dynamic_cast<Weder*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("A day lasts", {"What DAY says", "Ten times what DAY says", "A true day of 24 hours"},
			[=]() { return m->dayScale; },
			[=](int which) { m->dayScale = clamp(which, 0, 2); }));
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

	// the menu's A day lasts
	{
		fresh(1947, 3, 16, knobFor(1.f));
		m->dayScale = Weder::TEN_TIMES;
		const double from = where();
		run(5.0);
		check(std::fabs(where() - from - 0.5) < 0.01, string::f("A day lasts, ten times: a day of 1 s by the knob lasts 10 s (%.3f days in 5 s)", where() - from));
		check(m->paramQuantities[Weder::DAY_PARAM]->getDisplayValueString().find("10.00 s") != std::string::npos, "and DAY's knob says so: " + m->paramQuantities[Weder::DAY_PARAM]->getDisplayValueString());
		m->dayScale = Weder::TRUE_DAY;
		const double then = where();
		run(8.64);
		check(std::fabs((where() - then) - 1e-4) < 3e-6, string::f("a true day: 8.64 s is a ten-thousandth of a day (%.7f)", where() - then));
		check(m->paramQuantities[Weder::DAY_PARAM]->getDisplayValueString().find("24 hours") != std::string::npos, "and DAY's knob says 24 hours");
		json_t* kept = m->dataToJson();
		m->onReset();
		check(m->dayScale == Weder::AS_KNOB, "a reset of the module puts it back to what DAY says");
		m->dataFromJson(kept);
		json_decref(kept);
		check(m->dayScale == Weder::TRUE_DAY, "a saved patch keeps it");
		json_t* old = json_object();
		json_object_set_new(old, "pos", json_real(0.5));
		m->dataFromJson(old);
		json_decref(old);
		check(m->dayScale == Weder::AS_KNOB, "and a patch from before there was a choice opens at what DAY says");
		// nothing is written for a neighbour that is not the expander
		check(m->toldSerial == 0 || (m->rightExpander.module && m->rightExpander.module->model == modelWederExpander), "it writes the weather down only for an expander at its right");
	}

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

// ---------------------------------------------------------------- the expander
//
// Weder Expander: the place the weather falls on, as sound. It stands at
// Weder's right and is told the weather with no cable; away from Weder its
// four inputs are its weather. The engine is src/weder/Outdoors, with no
// Rack code.

namespace {

const char* const PLACES[weder::NUM_PLACES] = {"Wood", "Garden", "Field", "Moor", "Shore", "Machair"};
const char* const HOURS[6] = {"Before dawn", "Dawn", "Morning", "Afternoon", "Dusk", "Night"};
const char* const HOURS_UP[6] = {"BEFORE DAWN", "DAWN", "MORNING", "AFTERNOON", "DUSK", "NIGHT"};
// what a month's days are usually like, in degrees C, for when there is no Weder to say
const float USUAL[12] = {4.f, 4.5f, 6.5f, 8.5f, 11.5f, 14.5f, 16.5f, 16.f, 14.f, 10.5f, 7.f, 4.5f};

// The wind's force by Beaufort's scale, from m/s.
int forceOf(float v) {
	static const float over[12] = {0.3f, 1.6f, 3.4f, 5.5f, 8.f, 10.8f, 13.9f, 17.2f, 20.8f, 24.5f, 28.5f, 32.7f};
	int f = 0;
	while (f < 12 && v >= over[f])
		f++;
	return f;
}

} // namespace

struct WederExpander : Module {
	enum ParamId { ENUMS(LEVEL_PARAM, weder::NUM_LAYERS), OPEN_PARAM, KIND_PARAM, ON_PARAM, FAR_PARAM, FLOW_PARAM, BIRDS_PARAM, INSECTS_PARAM, PLACE_PARAM, TUNE_PARAM, WIDTH_PARAM, MASTER_PARAM, PARAMS_LEN };
	enum InputId { WIND_INPUT, RAIN_INPUT, LIGHT_INPUT, TEMP_INPUT, PLACE_INPUT, MANY_INPUT, HUSH_INPUT, INPUTS_LEN };
	enum OutputId { LEFT_OUTPUT, RIGHT_OUTPUT, ENUMS(LAYER_OUTPUT, weder::NUM_LAYERS), SONG_OUTPUT, PITCH_OUTPUT, ENV_OUTPUT, BROKE_OUTPUT, OUTPUTS_LEN };
	enum LightId { ENUMS(LAYER_LIGHT, weder::NUM_LAYERS), LINK_LIGHT, LIGHTS_LEN };

	struct TuneQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (std::fabs(v) < 0.005f)
				return "as it is";
			return string::f("%+.1f semitones", 12.f * v);
		}
	};
	struct BirdsQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const int n = (int) std::round(getValue());
			return n == 1 ? "one singer" : string::f("%d singers", n);
		}
	};
	struct FarQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			if (std::fabs(v - 0.5f) < 0.005f)
				return "as far as Weder says";
			return string::f("%.2f times as far as Weder says", std::pow(2.f, 2.f * v - 1.f));
		}
	};

	weder::Told messages[2];
	weder::Told told;      // the last that came
	weder::Air lone;       // the weather with no Weder
	weder::Outdoors place;
	weder::Knobs knobs;
	weder::Heard heard;
	uint32_t seen = 0;
	int stale = 1 << 30, look = 0, lightCount = 0;
	bool hushHigh = false, hushSeen = false;
	dsp::PulseGenerator songPulse, brokePulse;
	float pitch = 0.f, meter[weder::NUM_LAYERS] = {}, sang[weder::NUM_BIRDS] = {};

	// the menu's
	int water = weder::WATER_PLACE, pitchDown = 3, month = 4, hour = 2;

	// for the screen
	enum { TRACE = 128 };
	double clockNow = 0.0;
	std::atomic<double> shownClock{0.0}, shownTime{0.0};
	std::atomic<int> traceHead{0};
	std::atomic<double> traceAt[TRACE];
	std::atomic<float> traceHz[TRACE];
	std::atomic<float> shownWind{0.f}, shownRain{0.f}, shownDegrees{12.f}, shownThunder{0.f}, shownSnow{0.f};
	std::atomic<int> shownPlace{0}, shownTree{weder::OAK}, shownGround{weder::LEAF};
	std::atomic<uint32_t> shownBirds{0}, shownInsects{0};
	std::atomic<bool> shownLinked{false}, shownHours{true};

	WederExpander() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		leftExpander.producerMessage = &messages[0];
		leftExpander.consumerMessage = &messages[1];
		for (int i = 0; i < TRACE; i++) {
			traceAt[i] = -1e9;
			traceHz[i] = 0.f;
		}
		static const char* const layers[weder::NUM_LAYERS] = {"Wind", "Trees", "Rain", "Thunder", "Water", "Birds", "Insects"};
		for (int i = 0; i < weder::NUM_LAYERS; i++) {
			configParam(LEVEL_PARAM + i, 0.f, 1.f, 0.7f, string::f("%s level", layers[i]), "%", 0.f, 100.f);
			configOutput(LAYER_OUTPUT + i, string::f("%s alone (with a cable here it leaves LEFT and RIGHT)", layers[i]));
			configLight(LAYER_LIGHT + i, string::f("%s is heard", layers[i]));
		}
		configParam(OPEN_PARAM, 0.f, 1.f, 0.5f, "Wind: open (in the lee to out on the top)", "%", 0.f, 100.f);
		configSwitch(KIND_PARAM, 0.f, 6.f, 0.f, "Trees: kind", {"As the place has", "Oak", "Birch", "Pine", "Reeds", "Heather", "Grass"});
		configSwitch(ON_PARAM, 0.f, 6.f, 0.f, "Rain: what it falls on", {"As the place has", "Leaves", "Earth", "Water", "Slate", "Tin", "Glass"});
		configParam<FarQuantity>(FAR_PARAM, 0.f, 1.f, 0.5f, "Thunder: far");
		configParam(FLOW_PARAM, 0.f, 1.f, 0.4f, "Water: flow (a trickle to a spate; a calm sea to a high one)", "%", 0.f, 100.f);
		configParam<BirdsQuantity>(BIRDS_PARAM, 1.f, 12.f, 6.f, "Birds: how many");
		paramQuantities[BIRDS_PARAM]->snapEnabled = true;
		configParam(INSECTS_PARAM, 0.f, 1.f, 0.5f, "Insects: how many", "%", 0.f, 100.f);
		configSwitch(PLACE_PARAM, 0.f, 5.f, 0.f, "Place", {"Wood", "Garden", "Field", "Moor", "Shore", "Machair"});
		configParam<TuneQuantity>(TUNE_PARAM, -1.f, 1.f, 0.f, "Tune (everything that has a pitch)");
		configParam(WIDTH_PARAM, 0.f, 1.f, 1.f, "Width", "%", 0.f, 100.f);
		configParam(MASTER_PARAM, 0.f, 1.f, 0.7f, "Level (the whole place)", "%", 0.f, 100.f);
		for (int p : {(int) KIND_PARAM, (int) ON_PARAM, (int) PLACE_PARAM})
			paramQuantities[p]->randomizeEnabled = false;

		configInput(WIND_INPUT, "Wind, in place of what Weder says (0 to 10 V, as Weder's WIND)");
		configInput(RAIN_INPUT, "Rain, in place of what Weder says (0 V none, 10 V a downpour)");
		configInput(LIGHT_INPUT, "Daylight, in place of what Weder says (0 to 10 V, as Weder's LIGHT)");
		configInput(TEMP_INPUT, "Temperature, in place of what Weder says (0 V at -6 C, 10 V at 29 C, as Weder's TEMP)");
		configInput(PLACE_INPUT, "Place (10 V is the whole knob)");
		configInput(MANY_INPUT, "How many birds (10 V is the whole knob)");
		configInput(HUSH_INPUT, "Hush trigger (the birds fall silent, and come back one by one)");
		configOutput(LEFT_OUTPUT, "Left (the whole place if RIGHT has no cable)");
		configOutput(RIGHT_OUTPUT, "Right");
		configOutput(SONG_OUTPUT, "Song (a trigger for each note of the nearest bird)");
		configOutput(PITCH_OUTPUT, "Pitch of that note (1 V/oct, brought down by the octaves the menu says)");
		configOutput(ENV_OUTPUT, "How loud the place is (0 to 10 V)");
		configOutput(BROKE_OUTPUT, "Broke (a trigger when a bough breaks)");
		configLight(LINK_LIGHT, "A Weder is on the left");

		place.setRate(48000.f);
		place.seed(random::u64());
		lone = alone();
	}

	void onReset() override {
		water = weder::WATER_PLACE;
		pitchDown = 3;
		month = 4;
		hour = 2;
		place.reset();
		place.seed(random::u64());
		pitch = 0.f;
		look = 0;
		for (float& s : sang)
			s = 0.f;
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override { place.setRate(e.sampleRate); }

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "water", json_integer(water));
		json_object_set_new(root, "pitchDown", json_integer(pitchDown));
		json_object_set_new(root, "month", json_integer(month));
		json_object_set_new(root, "hour", json_integer(hour));
		return root;
	}
	void dataFromJson(json_t* root) override {
		if (json_t* j = json_object_get(root, "water"))
			water = clamp((int) json_integer_value(j), 0, weder::NUM_WATERS - 1);
		if (json_t* j = json_object_get(root, "pitchDown"))
			pitchDown = clamp((int) json_integer_value(j), 0, 5);
		if (json_t* j = json_object_get(root, "month"))
			month = clamp((int) json_integer_value(j), 0, 11);
		if (json_t* j = json_object_get(root, "hour"))
			hour = clamp((int) json_integer_value(j), 0, 5);
		look = 0;
	}

	// The weather with no Weder: the menu's month and hour, still and dry.
	weder::Air alone() const {
		weder::Air a;
		a.day = 15.f + 30.44f * (float) clamp(month, 0, 11);
		float rise, set;
		weder::sunTimes(a.day, rise, set);
		switch (hour) {
			case 0: a.hour = rise - 0.75f; break;
			case 1: a.hour = rise + 0.3f; break;
			case 2: a.hour = 9.f; break;
			case 3: a.hour = 14.5f; break;
			case 4: a.hour = set - 0.25f; break;
			default: a.hour = set + 2.5f; break;
		}
		const float up = (a.hour - rise) / std::max(1.f, set - rise);
		const float height = up > 0.f && up < 1.f ? std::pow(std::sin((float) M_PI * up), 0.6f) : 0.f;
		a.light = 0.8f * height * clamp(0.45f + 0.55f * ((set - rise) - 7.6f) / 9.1f, 0.45f, 1.f);
		a.degrees = USUAL[clamp(month, 0, 11)] + 5.f * (a.light - 0.25f);
		a.wind = 0.f;
		a.rain = 0.f;
		return a;
	}

	bool besideWeder() const { return leftExpander.module && leftExpander.module->model == modelWeder; }
	bool linked() const { return besideWeder() && stale < 4096; }

	void process(const ProcessArgs& args) override {
		// What Weder says. A message is read once: a Weder that is bypassed
		// sends none, and after a moment this is as if it were not there.
		const weder::Told* heardFrom = (const weder::Told*) leftExpander.consumerMessage;
		bool fresh = false;
		if (besideWeder() && heardFrom && heardFrom->serial != seen) {
			seen = heardFrom->serial;
			told = *heardFrom;
			stale = 0;
			fresh = true;
		}
		else if (stale < (1 << 30))
			stale++;
		const bool with = linked();

		// the knobs and the slow jacks, looked at sixteen times less often than the sound is made
		if (--look <= 0) {
			look = 16;
			for (int i = 0; i < weder::NUM_LAYERS; i++)
				knobs.layer[i] = params[LEVEL_PARAM + i].getValue();
			knobs.open = params[OPEN_PARAM].getValue();
			knobs.tree = (int) std::round(params[KIND_PARAM].getValue());
			knobs.ground = (int) std::round(params[ON_PARAM].getValue());
			knobs.far = params[FAR_PARAM].getValue();
			knobs.flow = params[FLOW_PARAM].getValue();
			knobs.water = water;
			knobs.birds = clamp(params[BIRDS_PARAM].getValue() + (inputs[MANY_INPUT].isConnected() ? 1.1f * inputs[MANY_INPUT].getVoltage() : 0.f), 1.f, 12.f);
			knobs.insects = params[INSECTS_PARAM].getValue();
			knobs.place = clamp((int) std::round(params[PLACE_PARAM].getValue() + (inputs[PLACE_INPUT].isConnected() ? 0.5f * inputs[PLACE_INPUT].getVoltage() : 0.f)), 0, weder::NUM_PLACES - 1);
			knobs.tune = params[TUNE_PARAM].getValue();
			knobs.width = params[WIDTH_PARAM].getValue();
			knobs.level = params[MASTER_PARAM].getValue();
			if (!with)
				lone = alone();
		}

		weder::Air air = with ? told.air : lone;
		if (!fresh)
			air.drop = air.strike = false; // each drop and each stroke is heard once
		// a cable is used in place of what Weder says
		if (inputs[WIND_INPUT].isConnected())
			air.wind = 2.f * clamp(inputs[WIND_INPUT].getVoltage(), 0.f, 12.f);
		if (inputs[RAIN_INPUT].isConnected()) {
			air.rain = clamp(0.1f * inputs[RAIN_INPUT].getVoltage(), 0.f, 1.f);
			air.drop = false;
		}
		if (inputs[LIGHT_INPUT].isConnected())
			air.light = clamp(0.1f * inputs[LIGHT_INPUT].getVoltage(), 0.f, 1.f);
		if (inputs[TEMP_INPUT].isConnected())
			air.degrees = weder::TEMP_LOW + (weder::TEMP_HIGH - weder::TEMP_LOW) * 0.1f * clamp(inputs[TEMP_INPUT].getVoltage(), -3.f, 12.f);

		// HUSH. A jack found high when first seen is not a trigger.
		if (inputs[HUSH_INPUT].isConnected()) {
			const bool now = high(hushHigh, inputs[HUSH_INPUT].getVoltage());
			if (now && !hushHigh && hushSeen)
				place.hushBirds();
			hushHigh = now;
			hushSeen = true;
		}
		else
			hushHigh = hushSeen = false;

		bool inMix[weder::NUM_LAYERS];
		for (int i = 0; i < weder::NUM_LAYERS; i++)
			inMix[i] = !outputs[LAYER_OUTPUT + i].isConnected();
		place.process(air, knobs, inMix, heard);

		if (outputs[RIGHT_OUTPUT].isConnected()) {
			outputs[LEFT_OUTPUT].setVoltage(heard.left);
			outputs[RIGHT_OUTPUT].setVoltage(heard.right);
		}
		else {
			outputs[LEFT_OUTPUT].setVoltage(0.5f * (heard.left + heard.right));
			outputs[RIGHT_OUTPUT].setVoltage(0.f);
		}
		for (int i = 0; i < weder::NUM_LAYERS; i++) {
			const float v = 0.5f * (heard.layerLeft[i] + heard.layerRight[i]);
			outputs[LAYER_OUTPUT + i].setVoltage(v);
			meter[i] = std::max(std::fabs(v), meter[i]);
		}
		clockNow += (double) args.sampleTime;
		if (heard.song) {
			songPulse.trigger(1e-3f);
			pitch = clamp(std::log2(std::max(20.f, heard.songHz) / 261.6256f) - (float) pitchDown, -10.f, 10.f);
			const int at = (traceHead.load() + 1) % TRACE;
			traceAt[at] = clockNow;
			traceHz[at] = heard.songHz;
			traceHead = at;
		}
		if (heard.broke)
			brokePulse.trigger(1e-3f);
		outputs[SONG_OUTPUT].setVoltage(songPulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[PITCH_OUTPUT].setVoltage(pitch);
		outputs[ENV_OUTPUT].setVoltage(heard.env);
		outputs[BROKE_OUTPUT].setVoltage(brokePulse.process(args.sampleTime) ? 10.f : 0.f);

		if (++lightCount >= 64) {
			lightCount = 0;
			const float passed = 64.f * args.sampleTime;
			for (int i = 0; i < weder::NUM_LAYERS; i++) {
				lights[LAYER_LIGHT + i].setBrightness(std::min(1.f, std::sqrt(meter[i] / 3.f)));
				meter[i] *= std::exp(-passed / 0.15f);
			}
			lights[LINK_LIGHT].setBrightness(with ? 1.f : 0.f);
			// a bird is named for a second and a half after it sings
			uint32_t birds = 0;
			for (int b = 0; b < weder::NUM_BIRDS; b++) {
				sang[b] = (heard.birds >> b & 1u) ? 1.5f : std::max(0.f, sang[b] - passed);
				if (sang[b] > 0.f)
					birds |= 1u << b;
			}
			shownBirds = birds;
			shownInsects = (place.insects.bees > 0.05f ? 1u : 0u) | (place.insects.hoppers > 0.05f ? 2u : 0u) | (place.insects.midges > 0.05f ? 4u : 0u);
			shownClock = clockNow;
			shownTime = told.time;
			shownLinked = with;
			shownHours = air.hoursHeard;
			shownWind = air.wind;
			shownRain = air.rain;
			shownDegrees = air.degrees;
			shownThunder = air.thunder;
			shownSnow = heard.snow;
			shownPlace = knobs.place;
			shownTree = knobs.tree > weder::TREE_PLACE && knobs.tree < weder::NUM_TREES ? knobs.tree : weder::treeOfPlace(knobs.place);
			shownGround = knobs.ground > weder::GROUND_PLACE && knobs.ground < weder::NUM_GROUNDS ? knobs.ground : weder::groundOfPlace(knobs.place, weder::leavesOn(air.day));
		}
	}
};

namespace {

// Where things sit, in pixels (the panel is 480 by 380, 32 HP). The screen
// under the title, as on Weder. At the left the seven layers in seven
// columns: its LEVEL, its own knob, its light, and at the foot its output
// on the plate. At the right the place: PLACE, TUNE, WIDTH and LEVEL, the
// seven inputs, and the six outputs of the whole on the plate.
inline float layerX(int i) { return 33.f + 42.f * (float) i; }
inline float placeX(int i) { return 337.f + 37.5f * (float) i; }
inline float outX(int i) { return 343.f + 50.f * (float) i; }
const float X_SCREEN_W = 452.f, X_OWN = 208.f, X_LIGHT = 250.f, X_CV = 186.f, X_IN = 228.f;

// The screen. At the top the place and, from Weder, the date and the hour.
// In the middle the notes of the nearest bird over the last twelve seconds,
// low to high, the newest at the right: what SONG and PITCH give out. Under
// it the weather in words, and who is singing.
struct WederExpanderScreen : TransparentWidget {
	WederExpander* module = NULL;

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

		// what there is to show: as the module has it, or as a new one would on a May morning in a wood
		int place = weder::WOOD, tree = weder::OAK, ground = weder::LEAF, month = 4, hour = 2;
		float wind = 2.5f, rain = 0.f, degrees = 12.f, thunder = 0.f, snow = 0.f;
		uint32_t birds = 1u | 2u | 8u, insects = 0u;
		bool with = false, hours = true;
		double time = 0.0, clockNow = 12.0;
		if (module) {
			place = module->shownPlace.load();
			tree = module->shownTree.load();
			ground = module->shownGround.load();
			month = module->month;
			hour = module->hour;
			wind = module->shownWind.load();
			rain = module->shownRain.load();
			degrees = module->shownDegrees.load();
			thunder = module->shownThunder.load();
			snow = module->shownSnow.load();
			birds = module->shownBirds.load();
			insects = module->shownInsects.load();
			with = module->shownLinked.load();
			hours = module->shownHours.load();
			time = module->shownTime.load();
			clockNow = module->shownClock.load();
		}

		// the paper: a line at each octave from 500 Hz
		const float cx = 5.f, cy = 16.f, cw = w - 10.f, ch = 31.f, bottom = cy + ch;
		const float LOW = 300.f, HIGH = 9000.f, SPAN = 12.f;
		auto up = [&](float hz) { return bottom - ch * clamp(std::log(hz / LOW) / std::log(HIGH / LOW), 0.f, 1.f); };
		nvgStrokeColor(vg, nvgRGB(0x22, 0x20, 0x1c));
		nvgStrokeWidth(vg, 1.f);
		for (float hz = 500.f; hz < HIGH; hz *= 2.f)
			for (float x = cx; x < cx + cw; x += 6.f) {
				nvgBeginPath(vg);
				nvgMoveTo(vg, x, up(hz));
				nvgLineTo(vg, x + 2.f, up(hz));
				nvgStroke(vg);
			}
		// the notes
		nvgStrokeColor(vg, bone);
		nvgStrokeWidth(vg, 1.3f);
		for (int i = 0; i < WederExpander::TRACE; i++) {
			double at;
			float hz;
			if (module) {
				at = module->traceAt[i].load();
				hz = module->traceHz[i].load();
			}
			else {
				// a verse and a half, for the module browser
				if (i >= 22)
					break;
				at = 0.6 + 0.42 * i + (i > 12 ? 1.6 : 0.0) + 0.11 * ((i * 7) % 3);
				hz = 1800.f * std::pow(2.f, (float) ((i * 5) % 9) / 9.f);
			}
			const float age = (float) (clockNow - at);
			if (age < 0.f || age > SPAN || hz <= 0.f)
				continue;
			const float x = cx + cw * (1.f - age / SPAN), y = up(hz);
			nvgBeginPath(vg);
			nvgMoveTo(vg, x - 2.5f, y);
			nvgLineTo(vg, x, y);
			nvgStroke(vg);
		}

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			auto upper = [](std::string s) {
				for (char& c : s)
					c = (char) std::toupper((unsigned char) c);
				return s;
			};
			// the place; the date and the hour
			nvgFontSize(vg, 6.4f);
			nvgTextLetterSpacing(vg, 1.5f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, bone);
			float x = nvgText(vg, 6.f, 10.5f, upper(PLACES[clamp(place, 0, weder::NUM_PLACES - 1)]).c_str(), NULL);
			nvgFillColor(vg, ash);
			const weder::Record& record = theRecord();
			if (with && record.loaded) {
				const weder::Date date = weder::dateOf(record.wrap((long) std::floor(time)));
				const int minutes = clamp((int) ((time - std::floor(time)) * 1440.0), 0, 1439);
				x = nvgText(vg, x + 8.f, 10.5f, string::f("%d %s %d", date.day, upper(MONTHS[date.month - 1]).c_str(), date.year).c_str(), NULL);
				if (hours)
					nvgText(vg, x + 6.f, 10.5f, string::f("%02d:%02d", minutes / 60, minutes % 60).c_str(), NULL);
				else
					nvgText(vg, x + 6.f, 10.5f, "ALL ITS HOURS", NULL);
			}
			else {
				x = nvgText(vg, x + 8.f, 10.5f, upper(MONTHS[clamp(month, 0, 11)]).c_str(), NULL);
				nvgText(vg, x + 6.f, 10.5f, HOURS_UP[clamp(hour, 0, 5)], NULL);
			}
			nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
			nvgFillColor(vg, with ? bone : ash);
			nvgText(vg, w - 6.f, 10.5f, with ? "WITH WEDER" : "ALONE", NULL);

			// the weather in words
			static const char* const grounds[weder::NUM_GROUNDS] = {"", "LEAVES", "EARTH", "WATER", "SLATE", "TIN", "GLASS"};
			static const char* const trees[weder::NUM_TREES] = {"", "OAK", "BIRCH", "PINE", "REEDS", "HEATHER", "GRASS"};
			nvgFontSize(vg, 5.6f);
			nvgTextLetterSpacing(vg, 1.f);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			x = 6.f;
			const float y2 = h - 17.f, y3 = h - 6.f;
			if (rain > 0.02f) {
				nvgFillColor(vg, blood);
				if (degrees < 1.f)
					x = nvgText(vg, x, y2, "SNOW", NULL);
				else {
					x = nvgText(vg, x, y2, degrees < 3.f ? "SLEET" : (rain > 0.66f ? "DOWNPOUR" : (rain > 0.25f ? "RAIN" : "DRIZZLE")), NULL);
					nvgFillColor(vg, bone);
					x = nvgText(vg, x + 4.f, y2, string::f("ON %s", grounds[clamp(ground, 1, weder::NUM_GROUNDS - 1)]).c_str(), NULL);
				}
			}
			else {
				nvgFillColor(vg, ash);
				x = nvgText(vg, x, y2, degrees < 0.f ? "FROST" : (snow > 0.3f ? "SNOW LYING" : "DRY"), NULL);
			}
			nvgFillColor(vg, bone);
			const int force = forceOf(wind);
			x = nvgText(vg, x + 7.f, y2, force == 0 ? "CALM" : string::f("FORCE %d IN %s", force, trees[clamp(tree, 1, weder::NUM_TREES - 1)]).c_str(), NULL);
			nvgFillColor(vg, ash);
			x = nvgText(vg, x + 7.f, y2, string::f("%.0f\xc2\xb0" "C", degrees).c_str(), NULL);
			if (thunder > 0.03f) {
				nvgFillColor(vg, blood);
				nvgText(vg, x + 7.f, y2, "THUNDER", NULL);
			}

			// who is singing
			x = 6.f;
			bool any = false;
			nvgFillColor(vg, bone);
			for (int b = 0; b < weder::NUM_BIRDS; b++)
				if (birds >> b & 1u) {
					float bounds[4];
					nvgTextBounds(vg, x, y3, weder::species(b).name, NULL, bounds);
					if (bounds[2] > w - 6.f)
						break;
					x = nvgText(vg, x, y3, weder::species(b).name, NULL) + 7.f;
					any = true;
				}
			static const char* const small[3] = {"BEES", "GRASSHOPPERS", "MIDGES"};
			nvgFillColor(vg, ash);
			for (int k = 0; k < 3; k++)
				if (insects >> k & 1u) {
					float bounds[4];
					nvgTextBounds(vg, x, y3, small[k], NULL, bounds);
					if (bounds[2] > w - 6.f)
						break;
					x = nvgText(vg, x, y3, small[k], NULL) + 7.f;
					any = true;
				}
			if (!any) {
				nvgFillColor(vg, dark);
				nvgText(vg, 6.f, y3, "NOBODY SINGS", NULL);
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

struct WederExpanderLabels : TransparentWidget {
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

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 13.f);
		nvgTextLetterSpacing(vg, 6.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		const float end = nvgText(vg, 16.f, 21.f, "WEDER", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "NATURE SOUNDS", NULL);

		static const char* const layers[weder::NUM_LAYERS] = {"WIND", "TREES", "RAIN", "THUNDER", "WATER", "BIRDS", "INSECTS"};
		static const char* const own[weder::NUM_LAYERS] = {"OPEN", "KIND", "ON", "FAR", "FLOW", "MANY", "MANY"};
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.1f);
		for (int i = 0; i < weder::NUM_LAYERS; i++) {
			nvgFillColor(vg, bone);
			nvgText(vg, layerX(i) + 0.55f, Y_A - 21.f, layers[i], NULL);
			nvgFillColor(vg, ash);
			nvgText(vg, layerX(i) + 0.55f, X_OWN - 21.f, own[i], NULL);
		}
		static const char* const tops[4] = {"PLACE", "TUNE", "WIDTH", "LEVEL"};
		static const char* const ins[4] = {"WIND", "RAIN", "LIGHT", "TEMP"};
		for (int i = 0; i < 4; i++) {
			nvgFillColor(vg, bone);
			nvgText(vg, placeX(i) + 0.55f, Y_A - 21.f, tops[i], NULL);
			nvgFillColor(vg, ash);
			nvgText(vg, placeX(i) + 0.55f, X_IN - 17.f, ins[i], NULL);
		}
		nvgFillColor(vg, ash);
		nvgText(vg, placeX(2) + 0.55f, X_CV - 17.f, "MANY", NULL);
		nvgText(vg, placeX(3) + 0.55f, X_CV - 17.f, "HUSH", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		for (int i = 0; i < weder::NUM_LAYERS; i++)
			nvgText(vg, layerX(i) + 0.55f, ROW_2 - 17.5f, layers[i], NULL);
		static const char* const upper[3] = {"SONG", "PITCH", "BROKE"};
		static const char* const lower[3] = {"ENV", "LEFT", "RIGHT"};
		for (int i = 0; i < 3; i++) {
			nvgText(vg, outX(i) + 0.55f, ROW_1 - 17.5f, upper[i], NULL);
			nvgText(vg, outX(i) + 0.55f, ROW_2 - 17.5f, lower[i], NULL);
		}
		nvgRestore(vg);
	}
};

} // namespace

struct WederExpanderWidget : ModuleWidget {
	WederExpanderWidget(WederExpander* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/WederExpander.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		WederExpanderLabels* labels = new WederExpanderLabels;
		labels->box.size = box.size;
		addChild(labels);

		WederExpanderScreen* screen = new WederExpanderScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(X_SCREEN_W, SCREEN_H);
		addChild(screen);

		addChild(createLightCentered<SmallLight<TWBoneLight<>>>(Vec(8.5f, 17.f), module, WederExpander::LINK_LIGHT));

		// the seven layers
		for (int i = 0; i < weder::NUM_LAYERS; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(layerX(i), Y_A), module, WederExpander::LEVEL_PARAM + i));
			addParam(createParamCentered<RoundBlackKnob>(Vec(layerX(i), X_OWN), module, WederExpander::OPEN_PARAM + i));
			addChild(createLightCentered<SmallLight<TWBoneLight<>>>(Vec(layerX(i), X_LIGHT), module, WederExpander::LAYER_LIGHT + i));
			addOutput(createOutputCentered<PJ301MPort>(Vec(layerX(i), ROW_2), module, WederExpander::LAYER_OUTPUT + i));
		}

		// the place
		for (int i = 0; i < 4; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(placeX(i), Y_A), module, WederExpander::PLACE_PARAM + i));
			addInput(createInputCentered<PJ301MPort>(Vec(placeX(i), X_IN), module, WederExpander::WIND_INPUT + i));
		}
		addInput(createInputCentered<PJ301MPort>(Vec(placeX(0), X_CV), module, WederExpander::PLACE_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(placeX(2), X_CV), module, WederExpander::MANY_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(placeX(3), X_CV), module, WederExpander::HUSH_INPUT));

		static const int upper[3] = {WederExpander::SONG_OUTPUT, WederExpander::PITCH_OUTPUT, WederExpander::BROKE_OUTPUT};
		static const int lower[3] = {WederExpander::ENV_OUTPUT, WederExpander::LEFT_OUTPUT, WederExpander::RIGHT_OUTPUT};
		for (int i = 0; i < 3; i++) {
			addOutput(createOutputCentered<PJ301MPort>(Vec(outX(i), ROW_1), module, upper[i]));
			addOutput(createOutputCentered<PJ301MPort>(Vec(outX(i), ROW_2), module, lower[i]));
		}
	}

	void appendContextMenu(Menu* menu) override {
		WederExpander* m = dynamic_cast<WederExpander*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Water", {"As the place has", "A burn", "A drip", "The sea on shingle", "The sea on sand"},
			[=]() { return m->water; },
			[=](int which) { m->water = clamp(which, 0, weder::NUM_WATERS - 1); }));
		menu->addChild(createIndexSubmenuItem("PITCH comes down by", {"Nothing", "1 octave", "2 octaves", "3 octaves", "4 octaves", "5 octaves"},
			[=]() { return m->pitchDown; },
			[=](int which) { m->pitchDown = clamp(which, 0, 5); }));
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Away from Weder"));
		std::vector<std::string> months, hours;
		for (int i = 0; i < 12; i++)
			months.push_back(MONTHS[i]);
		for (int i = 0; i < 6; i++)
			hours.push_back(HOURS[i]);
		menu->addChild(createIndexSubmenuItem("The month", months,
			[=]() { return m->month; },
			[=](int which) { m->month = clamp(which, 0, 11); }));
		menu->addChild(createIndexSubmenuItem("The hour", hours,
			[=]() { return m->hour; },
			[=](int which) { m->hour = clamp(which, 0, 5); }));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	int waited = 0;
	void step() override {
		ModuleWidget::step();
		WederExpander* m = dynamic_cast<WederExpander*>(module);
		if (m && !tested)
			selfTest(m);
	}
	void selfTest(WederExpander* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// Drives a Weder and the expander at its right together, flipping the
// message as the engine would, and logs what happened to
// wederexpander-selftest.log in the Rack user folder.
void WederExpanderWidget::selfTest(WederExpander* m) {
	// The engine joins neighbours up as it runs, and here it is not running: do as it would.
	if (!m->leftExpander.module && m->leftExpander.moduleId >= 0) {
		if (Module* left = APP->engine->getModule(m->leftExpander.moduleId)) {
			if (left->rightExpander.moduleId == m->id) {
				m->leftExpander.module = left;
				left->rightExpander.module = m;
			}
		}
	}
	Weder* w = dynamic_cast<Weder*>(m->leftExpander.module);
	if (!w) {
		// not yet beside a Weder; after a while, say so and give up
		if (++waited == 300) {
			tested = true;
			if (FILE* log = std::fopen(asset::user("wederexpander-selftest.log").c_str(), "w")) {
				std::fprintf(log, "FAIL  no Weder on the left\nSELFTEST DONE: 1 checks, 1 failed\n");
				std::fclose(log);
			}
		}
		return;
	}
	tested = true;
	FILE* log = std::fopen(asset::user("wederexpander-selftest.log").c_str(), "w");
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
	float RATE = 48000.f;
	Module::ProcessArgs args;
	args.sampleRate = RATE;
	args.sampleTime = 1.f / RATE;
	args.frame = 0;
	const weder::Record& record = theRecord();
	typedef WederExpander X;
	// both at the rate this test counts time by
	m->onSampleRateChange(Module::SampleRateChangeEvent{RATE, 1.f / RATE});
	w->onSampleRateChange(Module::SampleRateChangeEvent{RATE, 1.f / RATE});
	const int L = weder::NUM_LAYERS;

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

	bool wederRuns = true, finite = true, ranged = true;
	// what the outputs did over a run
	double sum[X::OUTPUTS_LEN];
	float most[X::OUTPUTS_LEN], least[X::OUTPUTS_LEN], last[X::OUTPUTS_LEN];
	int rises[X::OUTPUTS_LEN];
	long count = 0, longestHigh = 0, highNow = 0;
	int flashes = 0, drops = 0;
	auto forget = [&]() {
		for (int o = 0; o < X::OUTPUTS_LEN; o++) {
			sum[o] = 0.0;
			most[o] = -99.f;
			least[o] = 99.f;
			rises[o] = 0;
			last[o] = volts(o);
		}
		count = longestHigh = highNow = 0;
		flashes = drops = 0;
	};
	auto step = [&]() {
		if (wederRuns) {
			w->process(args);
			flashes += w->out.flash;
			drops += w->out.drop;
			if (m->leftExpander.messageFlipRequested) {
				std::swap(m->leftExpander.producerMessage, m->leftExpander.consumerMessage);
				m->leftExpander.messageFlipRequested = false;
			}
		}
		m->process(args);
		args.frame++;
		count++;
		for (int o = 0; o < X::OUTPUTS_LEN; o++) {
			const float v = volts(o);
			finite = finite && std::isfinite(v);
			ranged = ranged && std::fabs(v) <= 12.001f;
			sum[o] += (double) v * v;
			most[o] = std::max(most[o], v);
			least[o] = std::min(least[o], v);
			if (v > 5.f && last[o] <= 5.f)
				rises[o]++;
			last[o] = v;
		}
		highNow = volts(X::SONG_OUTPUT) > 5.f ? highNow + 1 : 0;
		longestHigh = std::max(longestHigh, highNow);
	};
	auto run = [&](double seconds) {
		for (long i = 0; i < (long) (seconds * RATE + 0.5); i++)
			step();
	};
	auto rms = [&](int output) { return (float) std::sqrt(sum[output] / (double) std::max(1L, count)); };
	auto layer = [&](int which) { return rms(X::LAYER_OUTPUT + which); };
	auto knobFor = [&](float seconds) { return std::log(seconds / weder::DAY_LEAST) / std::log(weder::DAY_MOST / weder::DAY_LEAST); };

	// Everything as it comes, every output with a cable but the layers', the
	// same dice each time; Weder at a day and an hour, its day so long.
	auto fresh = [&](long day, double share, float seconds) {
		for (int p = 0; p < X::PARAMS_LEN; p++)
			set(p, m->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < X::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < X::OUTPUTS_LEN; o++)
			m->outputs[o].channels = (o >= X::LAYER_OUTPUT && o < X::LAYER_OUTPUT + L) ? 0 : 1;
		m->onReset();
		m->place.seed(11);
		m->seen = 0;
		m->stale = 1 << 30;
		for (int p = 0; p < Weder::PARAMS_LEN; p++)
			w->params[p].setValue(w->paramQuantities[p]->getDefaultValue());
		for (int i = 0; i < Weder::INPUTS_LEN; i++) {
			w->inputs[i].setVoltage(0.f);
			w->inputs[i].channels = 0;
		}
		const weder::Date date = weder::dateOf(day);
		w->params[Weder::YEAR_PARAM].setValue((float) date.year);
		w->params[Weder::DATE_PARAM].setValue((float) weder::dayIndex(1772, date.month, date.day));
		w->params[Weder::TODAY_PARAM].setValue(0.f);
		w->params[Weder::DAY_PARAM].setValue(knobFor(seconds));
		w->todayFromClock = false;
		w->onReset();
		w->resetButton = false;
		w->runGate = false;
		w->lastDate = -1.f;
		wederRuns = true;
		step();
		w->weather.pos = share;
		step();
		forget();
	};
	// the same with no Weder
	auto freshAlone = [&](int month, int hour) {
		fresh(weder::dayIndex(1947, 5, 10), 0.4, 120.f);
		wederRuns = false;
		m->leftExpander.module = NULL;
		w->rightExpander.module = NULL;
		// and nothing left of what Weder said
		m->onReset();
		m->place.seed(11);
		m->stale = 1 << 30;
		m->month = month;
		m->hour = hour;
		m->look = 0;
		step();
		forget();
	};
	auto beside = [&]() {
		m->leftExpander.module = w;
		w->rightExpander.module = m;
	};

	weder::Sky sky;
	sky.record = &record;
	long stormDay = -1;
	for (long d = weder::dayIndex(1975, 6, 1); d < weder::dayIndex(1976, 1, 1) && stormDay < 0; d++)
		if (sky.thundery(d, 0.5f) && !sky.thundery(d - 1, 0.5f) && !sky.thundery(d + 1, 0.5f))
			stormDay = d;
	check(record.loaded && stormDay > 0, "the record is read, and 1975 has a thundery day");

	// ---- beside Weder
	fresh(stormDay, (double) sky.stormHour(stormDay) - 0.065, 120.f);
	run(0.01);
	check(m->linked() && m->lights[X::LINK_LIGHT].getBrightness() > 0.5f, "beside a Weder the link light is lit");
	{
		const weder::Air& a = m->told.air;
		const double time = w->out.time, whole = std::floor(time);
		const weder::Date date = weder::dateOf(stormDay);
		check(std::fabs(a.wind - 2.f * w->out.speed) < 1e-4f && std::fabs(a.degrees - w->out.degrees) < 1e-4f && std::fabs(a.rain - w->out.falling) < 1e-5f, string::f("it is told the wind, the temperature and the rain as Weder holds them (%.1f m/s, %.1f C, rain %.2f)", a.wind, a.degrees, a.rain));
		check(std::fabs(a.hour - 24.f * (float) (time - whole)) < 0.01f && std::fabs(a.day - (float) (weder::dayOfYear(date) - 1) - (float) (time - whole)) < 0.01f, string::f("and the day of the year and the hour (day %.2f, %.2f h)", a.day, a.hour));
		check(a.hoursHeard && std::fabs(m->told.dayLength - 120.f) < 0.5f && m->told.running, "a day of two minutes is long enough for its hours to be followed");
	}
	run(16.0);
	check(flashes >= 3 && layer(weder::L_THUNDER) > 0.05f && most[X::LAYER_OUTPUT + weder::L_THUNDER] > 1.f, string::f("Weder's storm is heard: %d flashes, THUNDER %.2f V rms and %.1f V at most", flashes, layer(weder::L_THUNDER), most[X::LAYER_OUTPUT + weder::L_THUNDER]));
	check(drops > 10 && layer(weder::L_RAIN) > 0.05f, string::f("and its rain: %d of Weder's drops, RAIN %.2f V rms", drops, layer(weder::L_RAIN)));
	check(rms(X::LEFT_OUTPUT) > 0.2f && rms(X::RIGHT_OUTPUT) > 0.2f && most[X::ENV_OUTPUT] > 1.f && least[X::ENV_OUTPUT] >= 0.f && most[X::ENV_OUTPUT] <= 10.f, string::f("LEFT and RIGHT carry the place (%.2f and %.2f V rms) and ENV follows it (to %.1f V)", rms(X::LEFT_OUTPUT), rms(X::RIGHT_OUTPUT), most[X::ENV_OUTPUT]));
	check(rises[X::SONG_OUTPUT] == 0, "nothing sings in the storm");
	{
		// the lights
		float lit = 0.f;
		for (int i = 0; i < L; i++)
			lit = std::max(lit, m->lights[X::LAYER_LIGHT + i].getBrightness());
		check(lit > 0.2f && m->lights[X::LAYER_LIGHT + weder::L_BIRDS].getBrightness() < 0.01f, "a layer's light is lit while it is heard, and the birds' is dark");
	}

	// a calm May dawn: the birds
	long dawnDay = -1;
	for (long d = weder::dayIndex(1989, 5, 1); d < weder::dayIndex(1989, 6, 1) && dawnDay < 0; d++) {
		float west, south;
		sky.gusted((double) d + 0.21, 0.5f, 0.5f, 600.f, west, south);
		if (record.rain[(size_t) d] < 0.2f && sky.rain((double) d + 0.21, 0.5f) <= 0.f && std::sqrt(west * west + south * south) < 3.f)
			dawnDay = d;
	}
	check(dawnDay > 0, "May 1989 has a calm, dry dawn");
	fresh(dawnDay, 0.195, 600.f);
	set(X::BIRDS_PARAM, 12.f);
	run(40.0);
	{
		int kinds = 0;
		for (int b = 0; b < weder::NUM_BIRDS; b++)
			kinds += m->shownBirds.load() >> b & 1u;
		check(layer(weder::L_BIRDS) > 0.05f && rises[X::SONG_OUTPUT] > 5 && kinds >= 1, string::f("at a calm May dawn in a wood the birds sing (BIRDS %.2f V rms, %d notes at SONG, %d kinds named now)", layer(weder::L_BIRDS), rises[X::SONG_OUTPUT], kinds));
		check(longestHigh >= 40 && longestHigh <= 56, string::f("SONG is a trigger of a thousandth of a second (%ld samples)", longestHigh));
		check(least[X::PITCH_OUTPUT] > -3.5f && most[X::PITCH_OUTPUT] < 2.5f && most[X::PITCH_OUTPUT] > least[X::PITCH_OUTPUT], string::f("PITCH is the note, three octaves down (%.2f to %.2f V)", least[X::PITCH_OUTPUT], most[X::PITCH_OUTPUT]));
		const float low = least[X::PITCH_OUTPUT], high = most[X::PITCH_OUTPUT];
		m->pitchDown = 0;
		forget();
		run(30.0);
		check(least[X::PITCH_OUTPUT] > low + 0.4f && most[X::PITCH_OUTPUT] > high + 2.f && most[X::PITCH_OUTPUT] < high + 4.f, string::f("and where it sounds with the menu at nothing (%.2f to %.2f V)", least[X::PITCH_OUTPUT], most[X::PITCH_OUTPUT]));
		m->pitchDown = 3;
	}
	// HUSH
	plug(X::HUSH_INPUT, 0.f);
	run(0.01);
	plug(X::HUSH_INPUT, 10.f);
	run(0.01);
	plug(X::HUSH_INPUT, 0.f);
	forget();
	run(4.0);
	check(layer(weder::L_BIRDS) < 1e-3f, string::f("HUSH: the birds fall silent (%.4f V rms over the next 4 s)", layer(weder::L_BIRDS)));
	forget();
	run(60.0);
	check(layer(weder::L_BIRDS) > 0.03f, string::f("and come back (%.2f V rms over the minute after)", layer(weder::L_BIRDS)));
	unplug(X::HUSH_INPUT);

	// a layer with a cable leaves LEFT and RIGHT
	fresh(stormDay, (double) sky.stormHour(stormDay) - 0.03, 120.f);
	for (int i = 0; i < L; i++)
		m->outputs[X::LAYER_OUTPUT + i].channels = 1;
	run(4.0);
	check(most[X::LEFT_OUTPUT] == 0.f && least[X::LEFT_OUTPUT] == 0.f && most[X::RIGHT_OUTPUT] == 0.f && layer(weder::L_RAIN) > 0.05f, "with a cable at every layer's jack LEFT and RIGHT are empty, and the layers are at their jacks");
	for (int i = 0; i < L; i++)
		m->outputs[X::LAYER_OUTPUT + i].channels = 0;
	m->outputs[X::RIGHT_OUTPUT].channels = 0;
	{
		bool both = true;
		for (int i = 0; i < 4800; i++) {
			step();
			both = both && std::fabs(volts(X::LEFT_OUTPUT) - 0.5f * (m->heard.left + m->heard.right)) < 1e-5f && volts(X::RIGHT_OUTPUT) == 0.f;
		}
		check(both, "with no cable at RIGHT, LEFT is the two sides together");
	}
	m->outputs[X::RIGHT_OUTPUT].channels = 1;
	// LEVEL
	set(X::MASTER_PARAM, 0.f);
	run(0.01);
	forget();
	run(1.0);
	check(most[X::LEFT_OUTPUT] == 0.f && least[X::LEFT_OUTPUT] == 0.f, "LEVEL at nothing is silence");
	set(X::MASTER_PARAM, 0.7f);
	set(X::LEVEL_PARAM + weder::L_RAIN, 0.f);
	run(0.01);
	forget();
	run(1.0);
	check(layer(weder::L_RAIN) == 0.f && rms(X::LEFT_OUTPUT) > 0.f, "a layer's LEVEL at nothing takes that layer out");

	// the hours
	fresh(dawnDay, 0.3, 4.f);
	run(0.01);
	check(!m->told.air.hoursHeard, "a day of 4 s is too short for its hours to be followed");
	w->dayScale = Weder::TEN_TIMES;
	run(0.01);
	check(!m->told.air.hoursHeard && std::fabs(m->told.dayLength - 40.f) < 0.5f, "ten times that is 40 s, and still too short");
	w->dayScale = Weder::TRUE_DAY;
	run(0.01);
	check(m->told.air.hoursHeard && m->told.dayLength == weder::DAY_LONGEST, "a true day of 24 hours is told as one");
	w->dayScale = Weder::AS_KNOB;
	// Weder stopped: the weather holds and the place plays on
	fresh(dawnDay, 0.195, 600.f);
	w->params[Weder::RUN_PARAM].setValue(0.f);
	run(20.0);
	check(!m->told.running && m->linked() && layer(weder::L_BIRDS) > 0.02f, string::f("with Weder stopped the place plays on in that hour (BIRDS %.2f V rms)", layer(weder::L_BIRDS)));
	// Weder bypassed sends nothing: after a moment the expander is alone
	wederRuns = false;
	run(0.2);
	check(!m->linked() && m->lights[X::LINK_LIGHT].getBrightness() < 0.5f, "a Weder that sends nothing is soon taken as not there, and the link light goes dark");
	wederRuns = true;
	run(0.01);
	check(m->linked(), "and is back when it sends again");

	// ---- away from Weder
	freshAlone(4, 2);
	run(0.01);
	check(!m->linked() && m->lights[X::LINK_LIGHT].getBrightness() < 0.5f, "with no Weder the link light is dark");
	set(X::BIRDS_PARAM, 12.f);
	run(30.0);
	check(layer(weder::L_WIND) < 1e-4f && layer(weder::L_RAIN) == 0.f && layer(weder::L_THUNDER) == 0.f, "alone, with nothing at its inputs, the day is still and dry");
	check(layer(weder::L_BIRDS) > 0.03f && rises[X::SONG_OUTPUT] > 3, string::f("and a May morning has its birds (%.2f V rms)", layer(weder::L_BIRDS)));
	freshAlone(0, 5);
	set(X::BIRDS_PARAM, 12.f);
	uint32_t night = 0;
	for (int i = 0; i < 40; i++) {
		run(1.0);
		night |= m->shownBirds.load();
	}
	check((night & ~(1u << 8 | 1u << 1)) == 0u, string::f("a January night has the owl or the robin or nobody (%u)", (unsigned) night));
	freshAlone(4, 2);
	plug(X::WIND_INPUT, 8.f);
	run(4.0);
	check(layer(weder::L_WIND) > 0.3f && layer(weder::L_TREES) > 0.1f && std::fabs(m->shownWind.load() - 16.f) < 0.01f, string::f("8 V at WIND is 16 m/s: the wind and the trees are loud (%.2f and %.2f V rms)", layer(weder::L_WIND), layer(weder::L_TREES)));
	unplug(X::WIND_INPUT);
	plug(X::RAIN_INPUT, 10.f);
	run(2.0);
	forget();
	run(3.0);
	const float wet = layer(weder::L_RAIN);
	check(wet > 0.3f, string::f("10 V at RAIN is a downpour (%.2f V rms)", wet));
	plug(X::TEMP_INPUT, 1.f);
	run(2.0);
	forget();
	run(3.0);
	check(layer(weder::L_RAIN) < 0.02f * wet && std::fabs(m->shownDegrees.load() - (-2.5f)) < 0.01f && m->shownSnow.load() > 0.f, string::f("1 V at TEMP is -2.5 C: the rain is snow, and silent (%.4f V rms)", layer(weder::L_RAIN)));
	unplug(X::RAIN_INPUT);
	unplug(X::TEMP_INPUT);
	// LIGHT: a July afternoon in a garden has bees, and with LIGHT at nothing it is night and has none
	freshAlone(6, 3);
	set(X::PLACE_PARAM, (float) weder::GARDEN);
	run(0.5);
	const float bees = m->place.insects.bees;
	plug(X::LIGHT_INPUT, 0.f);
	run(0.5);
	check(bees > 0.3f && m->place.insects.bees == 0.f, string::f("LIGHT is taken from its jack: a July afternoon's bees (%.2f) are gone with 0 V there", bees));
	unplug(X::LIGHT_INPUT);
	freshAlone(4, 2);
	// PLACE and MANY by voltage
	plug(X::PLACE_INPUT, 10.f);
	plug(X::MANY_INPUT, 10.f);
	run(0.01);
	check(m->knobs.place == weder::MACHAIR && m->knobs.birds == 12.f, "10 V at PLACE is the last place, and 10 V at MANY twelve singers");
	plug(X::PLACE_INPUT, 4.f);
	plug(X::MANY_INPUT, -10.f);
	run(0.01);
	check(m->knobs.place == weder::FIELD && m->knobs.birds == 1.f, "4 V at PLACE is the third, and -10 V at MANY one singer");
	unplug(X::PLACE_INPUT);
	unplug(X::MANY_INPUT);
	// the menu's water
	set(X::FLOW_PARAM, 0.7f);
	m->water = weder::SHINGLE;
	run(0.01);
	check(m->place.water.kind == weder::SHINGLE, "the menu's water is the water, whatever the place");
	m->water = weder::WATER_PLACE;
	run(0.01);
	check(m->place.water.kind == weder::BURN, "and as the place has, a wood's is a burn");
	// a bough breaks
	freshAlone(6, 3);
	plug(X::WIND_INPUT, 12.f);
	run(240.0);
	check(rises[X::BROKE_OUTPUT] >= 1 && rises[X::BROKE_OUTPUT] <= 16, string::f("in a storm of 24 m/s a bough breaks now and then, and BROKE fires (%d in four minutes)", rises[X::BROKE_OUTPUT]));
	unplug(X::WIND_INPUT);

	// the patch keeps the menu
	m->water = weder::SAND;
	m->pitchDown = 1;
	m->month = 9;
	m->hour = 4;
	json_t* saved = m->dataToJson();
	m->onReset();
	check(m->water == weder::WATER_PLACE && m->pitchDown == 3 && m->month == 4 && m->hour == 2, "a reset puts the menu back: as the place has, three octaves, a May morning");
	m->dataFromJson(saved);
	json_decref(saved);
	check(m->water == weder::SAND && m->pitchDown == 1 && m->month == 9 && m->hour == 4, "and a saved patch opens with the menu as it was");
	m->onReset();

	// every knob at each end, at other rates
	for (float rate : {44100.f, 96000.f}) {
		RATE = rate;
		args.sampleRate = rate;
		args.sampleTime = 1.f / rate;
		m->onSampleRateChange(Module::SampleRateChangeEvent{rate, 1.f / rate});
		w->onSampleRateChange(Module::SampleRateChangeEvent{rate, 1.f / rate});
		for (int end = 0; end < 2; end++) {
			beside();
			fresh(stormDay, (double) sky.stormHour(stormDay) - 0.02, 60.f);
			for (int p = 0; p < X::PARAMS_LEN; p++)
				set(p, end ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
			for (int i = 0; i < L; i++)
				set(X::LEVEL_PARAM + i, 1.f);
			set(X::MASTER_PARAM, 1.f);
			run(3.0);
		}
	}
	RATE = 48000.f;
	args.sampleRate = RATE;
	args.sampleTime = 1.f / RATE;
	m->onSampleRateChange(Module::SampleRateChangeEvent{RATE, 1.f / RATE});
	w->onSampleRateChange(Module::SampleRateChangeEvent{RATE, 1.f / RATE});
	check(finite && ranged, "every output through all of this was a number and within 12 V");

	// what it costs
	beside();
	fresh(stormDay, (double) sky.stormHour(stormDay) - 0.03, 120.f);
	set(X::BIRDS_PARAM, 12.f);
	const double began = system::getTime();
	wederRuns = false;
	beside();
	run(10.0);
	const double took = system::getTime() - began;
	std::fprintf(log, "note  ten seconds of the place took %.0f ms to make (%.1f%% of the time it lasts)\n", 1000.0 * took, 10.0 * took);

	// leave both as they come
	beside();
	for (int p = 0; p < X::PARAMS_LEN; p++)
		set(p, m->paramQuantities[p]->getDefaultValue());
	for (int i = 0; i < X::INPUTS_LEN; i++)
		unplug(i);
	for (int o = 0; o < X::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();
	for (int p = 0; p < Weder::PARAMS_LEN; p++)
		w->params[p].setValue(w->paramQuantities[p]->getDefaultValue());
	w->onReset();
	w->todayFromClock = true;
	// and at the rate the engine has
	const float engineRate = APP->engine->getSampleRate();
	m->onSampleRateChange(Module::SampleRateChangeEvent{engineRate, 1.f / engineRate});
	w->onSampleRateChange(Module::SampleRateChangeEvent{engineRate, 1.f / engineRate});
	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelWeder = createModel<Weder, WederWidget>("Weder");
Model* modelWederExpander = createModel<WederExpander, WederExpanderWidget>("WederExpander");
