// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Síð: a sequencer that makes its own tune, in which every move from one note
// to another is made once, and once only, before it comes round. The round is
// made in src/sith; this plays it from a clock.
#include "plugin.hpp"
#include "sith/Round.hpp"
#include <set>

namespace {

// A gate is high from 1 V and low again at 0.1 V.
inline bool high(bool was, float volts) { return was ? volts > 0.1f : volts >= 1.f; }
const char* const NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

} // namespace

struct Sith : Module {
	enum ParamId {
		ROOT_PARAM,
		SCALE_PARAM,
		NOTES_PARAM,
		HOME_PARAM,
		OCTAVE_PARAM,
		REACH_PARAM,
		FIRST_PARAM,
		PHRASE_PARAM,
		WAY_PARAM,
		REPEATS_PARAM,
		ONCE_PARAM,
		BREATH_PARAM,
		GATE_PARAM,
		RESET_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		CLOCK_INPUT,
		RESET_INPUT,
		VOCT_INPUT,
		NOTES_INPUT,
		REACH_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		VOCT_OUTPUT,
		GATE_OUTPUT,
		HOME_OUTPUT,
		END_OUTPUT,
		LEFT_OUTPUT,
		LEAP_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LIGHTS_LEN
	};

	// A knob that counts notes says so, and says when it is past what there is.
	struct HomeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const int n = (int) std::round(getValue());
			return n == 1 ? "1 (the lowest note)" : string::f("%d", n);
		}
	};
	struct PhraseQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const int n = (int) std::round(getValue());
			return n == 0 ? "Never turns for home" : string::f("%d notes", n);
		}
	};
	struct GateQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			const float v = getValue();
			return v >= TIED ? "Tied" : string::f("%.0f%% of a step", 100.f * gateShare(v));
		}
	};
	static constexpr float TIED = 0.98f;
	static float gateShare(float knob) { return 0.05f + 0.9f * clamp(knob, 0.f, 1.f); }

	sith::Round round;
	sith::Plan plan;        // the plan the round was made from
	bool made = false;
	float volts[sith::MOST_NOTES] = {};
	int index = -1;         // the place in the round last played; -1 before the first
	int last = -1;          // the note before this one
	bool resting = false, rested = false;
	bool stopped = false;   // the round ended and the menu says to stop there
	bool again = false;     // this note is the same pitch as the one before
	bool clockWas = false, resetWas = false, buttonWas = false;
	float leap = 0.f;
	float since = 0.f, period = 0.f; // the time since the last clock, and between the last two
	bool seen = false;
	dsp::PulseGenerator homePulse, endPulse;
	// from the menu; saved
	bool waitChange = false; // a change of plan waits for the round to end
	bool stopAtEnd = false;  // one round, then wait for RESET
	// for the screen
	unsigned char spent[sith::MOST_NOTES][sith::MOST_NOTES] = {};
	int shownFrom = -1, shownTo = -1;
	bool fromCable = false;

	Sith() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(ROOT_PARAM, 0.f, 11.f, 0.f, "Root", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"});
		std::vector<std::string> scales;
		for (int i = 0; i < sith::SCALES; i++)
			scales.push_back(sith::scaleName(i));
		configSwitch(SCALE_PARAM, 0.f, sith::SCALES - 1.f, 0.f, "Scale", scales);
		configParam(NOTES_PARAM, 2.f, (float) sith::MOST_NOTES, 7.f, "Notes: how many")->snapEnabled = true;
		configParam<HomeQuantity>(HOME_PARAM, 1.f, (float) sith::MOST_NOTES, 1.f, "Home: which of the notes is the root. Those before it lie under the root")->snapEnabled = true;
		configParam(OCTAVE_PARAM, -2.f, 2.f, 0.f, "Octave")->snapEnabled = true;
		configParam(REACH_PARAM, 1.f, sith::MOST_NOTES - 1.f, 2.f, "Reach: the furthest a move may go, in notes. At or past the number of notes, every move")->snapEnabled = true;
		configParam(FIRST_PARAM, 1.f, sith::MOST_NOTES - 1.f, 1.f, "First: the size of move spent first. The others follow, nearest in size first")->snapEnabled = true;
		configParam<PhraseQuantity>(PHRASE_PARAM, 0.f, 16.f, 6.f, "Phrase: about how many notes before it turns for home")->snapEnabled = true;
		configSwitch(WAY_PARAM, 0.f, 1.f, 1.f, "Of two moves the same size, first the one", {"Down", "Up"});
		configSwitch(REPEATS_PARAM, 0.f, 1.f, 0.f, "A note to itself is a move", {"No", "Yes"});
		configSwitch(ONCE_PARAM, 0.f, 1.f, 0.f, "Once each", {"Every move (two notes)", "Every run of three notes: long, and Reach is not read"});
		configSwitch(BREATH_PARAM, 0.f, 1.f, 1.f, "A rest before each return home", {"No", "Yes"});
		configParam<GateQuantity>(GATE_PARAM, 0.f, 1.f, 0.5f, "Gate: how long, from a tick to the whole step. At the top the notes are tied");
		configButton(RESET_PARAM, "Reset: the next clock starts the round again");
		configInput(CLOCK_INPUT, "Clock: a note at each rise");
		configInput(RESET_INPUT, "Reset (trigger)");
		configInput(VOCT_INPUT, "1 V/oct: added to every note");
		configInput(NOTES_INPUT, "Notes: a polyphonic cable of two or more pitches takes the place of Root, Scale, Notes, Home and Octave. Its first channel is home");
		configInput(REACH_INPUT, "Reach CV: 10 V is the whole knob");
		configOutput(VOCT_OUTPUT, "1 V/oct");
		configOutput(GATE_OUTPUT, "Gate");
		configOutput(HOME_OUTPUT, "Home: a trigger each time the note is home");
		configOutput(END_OUTPUT, "End: a trigger as the round ends");
		configOutput(LEFT_OUTPUT, "Left: how much of the round is still to come, 10 V to 0 V");
		configOutput(LEAP_OUTPUT, "Leap: how big the move to this note was, 0 to 10 V");
	}

	void onReset() override {
		waitChange = stopAtEnd = false;
		stillAll();
	}

	// Everything stops, and the next clock begins a round.
	void stillAll() {
		made = false;
		restart();
		clockWas = resetWas = buttonWas = false;
		leap = 0.f;
		since = period = 0.f;
		seen = false;
		homePulse.reset();
		endPulse.reset();
	}

	void restart() {
		index = last = -1;
		resting = rested = stopped = again = false;
		clearSpent();
	}

	void clearSpent() {
		for (int a = 0; a < sith::MOST_NOTES; a++)
			for (int b = 0; b < sith::MOST_NOTES; b++)
				spent[a][b] = 0;
		shownFrom = shownTo = -1;
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "waitChange", json_boolean(waitChange));
		json_object_set_new(rootJ, "stopAtEnd", json_boolean(stopAtEnd));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		json_t* j = json_object_get(rootJ, "waitChange");
		waitChange = j && json_is_true(j);
		j = json_object_get(rootJ, "stopAtEnd");
		stopAtEnd = j && json_is_true(j);
	}

	// The plan as the knobs and the cable now have it, and the pitch of each note.
	sith::Plan wanted(float* pitch) {
		sith::Plan p;
		const int channels = inputs[NOTES_INPUT].getChannels();
		fromCable = channels >= 2;
		if (fromCable) {
			p.count = std::min(channels, sith::MOST_NOTES);
			const float first = clamp(inputs[NOTES_INPUT].getVoltage(0), -10.f, 10.f);
			for (int i = 0; i < p.count; i++)
				pitch[i] = clamp(inputs[NOTES_INPUT].getVoltage(i), -10.f, 10.f);
			std::sort(pitch, pitch + p.count);
			p.home = 0;
			for (int i = 0; i < p.count; i++)
				if (pitch[i] == first) {
					p.home = i;
					break;
				}
		}
		else {
			p.count = clamp((int) std::round(params[NOTES_PARAM].getValue()), 2, sith::MOST_NOTES);
			p.home = clamp((int) std::round(params[HOME_PARAM].getValue()), 1, p.count) - 1;
			const int root = clamp((int) std::round(params[ROOT_PARAM].getValue()), 0, 11);
			const int scale = clamp((int) std::round(params[SCALE_PARAM].getValue()), 0, sith::SCALES - 1);
			const float octave = std::round(params[OCTAVE_PARAM].getValue());
			for (int i = 0; i < p.count; i++)
				pitch[i] = (float) (root + sith::scaleNote(scale, i - p.home)) / 12.f + octave;
		}
		const float reach = params[REACH_PARAM].getValue() + inputs[REACH_INPUT].getVoltage() * 0.1f * (sith::MOST_NOTES - 2);
		p.reach = clamp((int) std::round(reach), 1, p.count - 1);
		p.first = clamp((int) std::round(params[FIRST_PARAM].getValue()), 1, p.count - 1);
		p.phrase = clamp((int) std::round(params[PHRASE_PARAM].getValue()), 0, 16);
		p.downFirst = params[WAY_PARAM].getValue() < 0.5f;
		p.repeats = params[REPEATS_PARAM].getValue() > 0.5f;
		p.depth = params[ONCE_PARAM].getValue() > 0.5f ? 3 : 2;
		return p;
	}

	void process(const ProcessArgs& args) override {
		const sith::Plan now = wanted(volts);

		const bool reset = inputs[RESET_INPUT].isConnected() && high(resetWas, inputs[RESET_INPUT].getVoltage());
		const bool button = params[RESET_PARAM].getValue() > 0.5f;
		if ((reset && !resetWas) || (button && !buttonWas))
			restart();
		resetWas = reset;
		buttonWas = button;

		const bool clock = high(clockWas, inputs[CLOCK_INPUT].getVoltage());
		since += args.sampleTime;
		if (clock && !clockWas) {
			period = seen && since < 10.f ? since : 0.f;
			seen = true;
			since = 0.f;
			const bool atEnd = made && index >= 0 && round.length > 0 && (index + 1) % round.length == 0;
			// A change of plan starts a new round: at once, or by the menu when the one playing has ended.
			const bool differs = !made || !(now == plan);
			bool ended = false;
			if (differs && (!made || !waitChange || index < 0 || (atEnd && (rested || !breathes())))) {
				ended = atEnd;
				plan = now;
				sith::make(plan, round);
				made = true;
				const bool was = stopped;
				restart();
				stopped = was;
			}
			if (ended && stopAtEnd)
				stopped = true;
			if (ended)
				endPulse.trigger(1e-3f);
			if (round.length > 0 && !stopped) {
				const int next = (index + 1) % round.length;
				const bool wraps = index >= 0 && next == 0;
				if (wraps && stopAtEnd) {
					endPulse.trigger(1e-3f); // one round, and it waits for RESET
					stopped = true;
					resting = true;
				}
				else if (breathes() && index >= 0 && round.note[next] == plan.home && !rested) {
					resting = rested = true; // a rest, and the note waits for the next clock
				}
				else {
					if (wraps) {
						endPulse.trigger(1e-3f);
						clearSpent();
					}
					const int note = round.note[next];
					again = last >= 0 && !resting && volts[note] == volts[last];
					if (last >= 0) {
						leap = 10.f * (float) std::abs(note - last) / (float) std::max(1, plan.count - 1);
						if (spent[last][note] < 255)
							spent[last][note]++;
						shownFrom = last;
						shownTo = note;
					}
					if (note == plan.home)
						homePulse.trigger(1e-3f);
					last = note;
					index = next;
					resting = rested = false;
				}
			}
		}
		clockWas = clock;

		const int note = index >= 0 && index < round.length ? round.note[index] : (made ? plan.home : now.home);
		outputs[VOCT_OUTPUT].setVoltage(clamp(volts[clamp(note, 0, sith::MOST_NOTES - 1)] + inputs[VOCT_INPUT].getVoltage(), -10.f, 10.f));
		// The gate: a share of the time between clocks, or tied from note to note. Before the time
		// between clocks is known it is as long as the clock's own pulse.
		const float knob = params[GATE_PARAM].getValue();
		bool open;
		if (period <= 0.f)
			open = clock;
		else if (knob >= TIED)
			open = since < 2.f * period && !(again && since < 2e-3f); // a note played again is parted from the last
		else
			open = since < gateShare(knob) * period;
		outputs[GATE_OUTPUT].setVoltage(open && index >= 0 && !resting && !stopped ? 10.f : 0.f);
		outputs[HOME_OUTPUT].setVoltage(homePulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[END_OUTPUT].setVoltage(endPulse.process(args.sampleTime) ? 10.f : 0.f);
		outputs[LEFT_OUTPUT].setVoltage(stopped ? 0.f : (index >= 0 && round.length > 0 ? 10.f * (1.f - (float) index / (float) round.length) : 10.f));
		outputs[LEAP_OUTPUT].setVoltage(leap);
	}

	bool breathes() { return params[BREATH_PARAM].getValue() > 0.5f && plan.depth == 2; }
};

constexpr float Sith::TIED;

namespace {

// Where things sit, in pixels (the panel is 420 by 380, 28 HP). The screen
// under the title; eight columns under it. A row of knobs, a row of switches,
// and two rows of jacks.
inline float cx(int i) { return 35.f + 50.f * (float) i; }
const float R1 = 162.f, R2 = 216.f, R3 = 274.f, R4 = 332.f;
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 392.f, SCREEN_H = 86.f;

struct SithScreen : TransparentWidget {
	Sith* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y;
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);
		const NVGcolor rule = nvgRGB(0x3a, 0x38, 0x32);
		const NVGcolor blood = nvgRGB(0xe0, 0x1c, 0x26);

		nvgSave(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.f, 0.f, w, h, 2.5f);
		nvgFillColor(vg, nvgRGB(0x05, 0x05, 0x05));
		nvgFill(vg);
		nvgScissor(vg, 0.f, 0.f, w, h);

		// The moves, as a square: the note left is the row, lowest at the bottom, and the note arrived at
		// is the column. A move that cannot be made is not drawn; one not yet made is dim; one made is
		// lit; the last made is red. A mark at the left and under shows which note is home.
		const bool live = module && module->made;
		const int k = live ? module->plan.count : 7;
		const int home = live ? module->plan.home : 0;
		const int reach = live ? (module->plan.depth == 3 ? k - 1 : module->plan.reach) : 2;
		const bool repeats = live ? module->plan.repeats : false;
		const int most = live && module->plan.depth == 3 ? (repeats ? k : k - 1) : 1;
		const float side = 66.f, x0 = 12.f, y0 = 8.f, cell = side / (float) k;
		for (int a = 0; a < k; a++)
			for (int b = 0; b < k; b++) {
				if (a == b ? !repeats : std::abs(a - b) > reach)
					continue;
				const int n = module ? module->spent[a][b] : 0;
				const bool now = module && module->shownFrom == a && module->shownTo == b;
				nvgBeginPath(vg);
				nvgRect(vg, x0 + cell * b + 0.5f, y0 + side - cell * (a + 1) + 0.5f, cell - 1.f, cell - 1.f);
				nvgFillColor(vg, now ? blood : (n > 0 ? nvgLerpRGBA(ash, bone, clamp((float) n / (float) most, 0.f, 1.f)) : nvgRGB(0x1c, 0x1b, 0x18)));
				nvgFill(vg);
			}
		nvgBeginPath(vg);
		nvgRect(vg, x0 - 4.f, y0 + side - cell * (home + 1) + 0.5f, 2.f, cell - 1.f);
		nvgRect(vg, x0 + cell * home + 0.5f, y0 + side + 2.f, cell - 1.f, 2.f);
		nvgFillColor(vg, ash);
		nvgFill(vg);

		// The round itself, as a line of notes from left to right: those played are lit, the one sounding
		// is red, and those still to come are dim. In the browser, the round as it comes.
		{
			static sith::Round preview;
			if (!live && preview.length == 0)
				sith::make(sith::Plan(), preview);
			const sith::Round& r = live ? module->round : preview;
			const int n = clamp(r.length, 0, sith::MOST_STEPS);
			const int at = live && !module->stopped ? module->index : -1;
			const float gx = 238.f, gw = 144.f, gy = 10.f, gh = 64.f;
			const float dx = n > 0 ? gw / (float) n : gw, bw = std::max(dx - 0.6f, 0.5f), bh = std::max(gh / (float) k - 1.f, 1.5f);
			for (int pass = 0; pass < 3 && n > 0; pass++) {
				nvgBeginPath(vg);
				bool any = false;
				for (int i = 0; i < n; i++) {
					const int which = i == at ? 2 : (i < at ? 1 : 0);
					if (which != pass)
						continue;
					const int note = std::min((int) r.note[i], k - 1);
					nvgRect(vg, gx + dx * (float) i, gy + gh - (gh / (float) k) * (float) (note + 1) + 0.5f, bw, bh);
					any = true;
				}
				if (any) {
					nvgFillColor(vg, pass == 2 ? blood : (pass == 1 ? bone : rule));
					nvgFill(vg);
				}
			}
		}

		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
			const float tx = 96.f;
			std::string notes = "C MAJOR, 7 NOTES", moves = "STEPS AND THIRDS", place = "22 NOTES", now = "";
			if (module) {
				Sith* m = module;
				const int count = live ? k : clamp((int) std::round(m->params[Sith::NOTES_PARAM].getValue()), 2, sith::MOST_NOTES);
				if (m->fromCable)
					notes = string::f("%d NOTES FROM THE CABLE", count);
				else
					notes = string::f("%s %s, %d NOTES", NOTE_NAMES[clamp((int) std::round(m->params[Sith::ROOT_PARAM].getValue()), 0, 11)],
						sith::scaleName((int) std::round(m->params[Sith::SCALE_PARAM].getValue())), count);
				if (live && m->plan.depth == 3)
					moves = "EVERY RUN OF THREE NOTES";
				else if (reach >= k - 1)
					moves = "EVERY MOVE";
				else if (reach == 1)
					moves = "STEPS ONLY";
				else if (reach == 2)
					moves = "STEPS AND THIRDS";
				else
					moves = string::f("MOVES UP TO %d NOTES AWAY", reach);
				if (m->stopped)
					place = "ENDED: WAITING FOR RESET";
				else if (live && m->index >= 0)
					place = string::f("%d OF %d", m->index + 1, m->round.length);
				else if (live)
					place = string::f("%d NOTES", m->round.length);
				else
					place = "WAITING FOR A CLOCK";
				if (live && m->index >= 0 && !m->stopped) {
					if (m->resting)
						now = "REST";
					else if (!m->fromCable) {
						const int semis = (int) std::round(m->volts[m->round.note[m->index]] * 12.f);
						now = string::f("%s%d", NOTE_NAMES[((semis % 12) + 12) % 12], 4 + (int) std::floor((float) semis / 12.f));
					}
					else
						now = string::f("%d", m->round.note[m->index] + 1);
				}
			}
			nvgFontSize(vg, 18.f);
			nvgTextLetterSpacing(vg, 1.f);
			nvgFillColor(vg, bone);
			nvgText(vg, tx, 30.f, now.c_str(), NULL);
			nvgFontSize(vg, 5.4f);
			nvgTextLetterSpacing(vg, 0.7f);
			nvgText(vg, tx, 48.f, notes.c_str(), NULL);
			nvgFillColor(vg, ash);
			nvgText(vg, tx, 60.f, moves.c_str(), NULL);
			nvgFillColor(vg, blood);
			nvgText(vg, tx, 72.f, place.c_str(), NULL);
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

struct SithLabels : TransparentWidget {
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
				const float w = 40.f, h = w * ih / iw;
				const float x = 0.5f * (cx(5) + cx(6)) - w / 2.f, y = R3 - 6.f - h / 2.f;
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
		const float end = nvgText(vg, 16.f, 21.f, "S\u00cd\u00d0", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 6.f, 21.f, "MELODY ROUND", NULL);

		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgFillColor(vg, bone);
		static const char* const top[8] = {"ROOT", "SCALE", "NOTES", "HOME", "OCTAVE", "REACH", "FIRST", "PHRASE"};
		static const char* const mid[8] = {"WAY", "REPEATS", "ONCE", "BREATH", "GATE", NULL, NULL, "RESET"};
		for (int i = 0; i < 8; i++) {
			nvgText(vg, cx(i) + 0.75f, R1 - 18.f, top[i], NULL);
			if (mid[i])
				nvgText(vg, cx(i) + 0.75f, R2 - 18.f, mid[i], NULL);
		}
		nvgText(vg, cx(0) + 0.75f, R3 - 17.f, "V/OCT", NULL);
		nvgText(vg, cx(1) + 0.75f, R3 - 17.f, "NOTES", NULL);
		nvgText(vg, cx(0) + 0.75f, R4 - 17.f, "CLOCK", NULL);
		nvgText(vg, cx(1) + 0.75f, R4 - 17.f, "RESET", NULL);
		// REACH's jack, under its knob
		nvgFillColor(vg, ash);
		nvgText(vg, cx(5) + 0.75f, R2 - 18.f, "REACH", NULL);
		// what the switches' places are
		nvgFontSize(vg, 4.8f);
		nvgTextLetterSpacing(vg, 0.8f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		static const char* const up[4] = {"UP", "YES", "THREES", "YES"};
		static const char* const down[4] = {"DOWN", "NO", "MOVES", "NO"};
		for (int i = 0; i < 4; i++) {
			nvgText(vg, cx(i) + 6.f, R2 - 5.f, up[i], NULL);
			nvgText(vg, cx(i) + 6.f, R2 + 5.f, down[i], NULL);
		}

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.f);
		nvgTextLetterSpacing(vg, 1.2f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const outs[6] = {"V/OCT", "GATE", "HOME", "END", "LEFT", "LEAP"};
		for (int i = 0; i < 6; i++)
			nvgText(vg, cx(2 + i) + 0.6f, R4 - 17.5f, outs[i], NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct SithWidget : ModuleWidget {
	SithWidget(Sith* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Sith.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		SithLabels* labels = new SithLabels;
		labels->box.size = box.size;
		addChild(labels);

		SithScreen* screen = new SithScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		for (int i = 0; i < 8; i++)
			addParam(createParamCentered<RoundSmallBlackKnob>(Vec(cx(i), R1), module, Sith::ROOT_PARAM + i));
		for (int i = 0; i < 4; i++)
			addParam(createParamCentered<CKSS>(Vec(cx(i) - 6.f, R2), module, Sith::WAY_PARAM + i));
		addParam(createParamCentered<RoundSmallBlackKnob>(Vec(cx(4), R2), module, Sith::GATE_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(cx(5), R2), module, Sith::REACH_INPUT));
		addParam(createParamCentered<VCVButton>(Vec(cx(7), R2), module, Sith::RESET_PARAM));

		addInput(createInputCentered<PJ301MPort>(Vec(cx(0), R3), module, Sith::VOCT_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(cx(1), R3), module, Sith::NOTES_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(cx(0), R4), module, Sith::CLOCK_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(cx(1), R4), module, Sith::RESET_INPUT));
		for (int i = 0; i < 6; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(cx(2 + i), R4), module, Sith::VOCT_OUTPUT + i));
	}

	void appendContextMenu(Menu* menu) override {
		Sith* m = dynamic_cast<Sith*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("A change starts a new round", {"At the next clock", "When the round playing ends"},
			[=]() { return m->waitChange ? 1 : 0; },
			[=](int i) { m->waitChange = i == 1; }));
		menu->addChild(createIndexSubmenuItem("When the round ends", {"It goes round again", "It stops, and waits for RESET"},
			[=]() { return m->stopAtEnd ? 1 : 0; },
			[=](int i) { m->stopAtEnd = i == 1; }));
	}

#ifdef MOVEMENTS_SELFTEST
	bool tested = false;
	void step() override {
		ModuleWidget::step();
		Sith* m = dynamic_cast<Sith*>(module);
		if (m && !tested) {
			tested = true;
			selfTest(m);
		}
	}
	void selfTest(Sith* m);
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to sith-selftest.log in the Rack user folder.
void SithWidget::selfTest(Sith* m) {
	FILE* log = std::fopen(asset::user("sith-selftest.log").c_str(), "w");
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
		for (int c = 0; c < 16; c++)
			m->inputs[input].setVoltage(0.f, c);
		m->inputs[input].channels = 0;
	};
	auto set = [&](int param, float value) { m->params[param].setValue(value); };
	auto volts = [&](int output) { return m->outputs[output].getVoltage(); };
	auto text = [&](int param) { return m->paramQuantities[param]->getDisplayValueString(); };
	bool finite = true;
	// What one clock gave: the pitch, whether a gate opened, the triggers, and how long the gate was.
	struct Step { float pitch; bool gate, home, end; float left, leap; int gateSamples; };
	const int STEP = 480; // a clock every 10 ms
	auto tick = [&]() {
		Step s = {0.f, false, false, false, 0.f, 0.f, 0};
		for (int i = 0; i < STEP; i++) {
			m->inputs[Sith::CLOCK_INPUT].setVoltage(i < 48 ? 10.f : 0.f);
			m->process(args);
			args.frame++;
			for (int o = 0; o < Sith::OUTPUTS_LEN; o++)
				finite = finite && std::isfinite(volts(o)) && std::fabs(volts(o)) <= 10.f;
			s.gate = s.gate || volts(Sith::GATE_OUTPUT) > 5.f;
			s.gateSamples += volts(Sith::GATE_OUTPUT) > 5.f;
			s.home = s.home || volts(Sith::HOME_OUTPUT) > 5.f;
			s.end = s.end || volts(Sith::END_OUTPUT) > 5.f;
		}
		s.pitch = volts(Sith::VOCT_OUTPUT);
		s.left = volts(Sith::LEFT_OUTPUT);
		s.leap = volts(Sith::LEAP_OUTPUT);
		return s;
	};
	auto fresh = [&]() {
		for (int i = 0; i < Sith::INPUTS_LEN; i++)
			unplug(i);
		for (int p = 0; p < Sith::PARAMS_LEN; p++)
			m->params[p].setValue(m->paramQuantities[p]->getDefaultValue());
		m->waitChange = m->stopAtEnd = false;
		m->stillAll();
		m->inputs[Sith::CLOCK_INPUT].channels = 1;
		m->inputs[Sith::CLOCK_INPUT].setVoltage(0.f);
	};
	auto press = [&]() {
		set(Sith::RESET_PARAM, 1.f);
		m->process(args);
		set(Sith::RESET_PARAM, 0.f);
		m->process(args);
	};
	// Plays until END has fired `rounds` times after the first note; returns the notes (rests left out).
	auto playRound = [&](std::vector<Step>& all, int most) {
		all.clear();
		for (int i = 0; i < most; i++) {
			Step s = tick();
			if (s.end && !all.empty()) {
				all.push_back(s);
				return true;
			}
			all.push_back(s);
		}
		return false;
	};
	for (int o = 0; o < Sith::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 1;

	// what the knobs say
	fresh();
	check(text(Sith::ROOT_PARAM) == "C" && text(Sith::SCALE_PARAM) == "MAJOR", "ROOT and SCALE read C and MAJOR as they come (" + text(Sith::ROOT_PARAM) + ", " + text(Sith::SCALE_PARAM) + ")");
	set(Sith::PHRASE_PARAM, 0.f);
	set(Sith::GATE_PARAM, 1.f);
	check(text(Sith::PHRASE_PARAM) == "Never turns for home" && text(Sith::GATE_PARAM) == "Tied", "PHRASE at nothing and GATE at the top say what they do");
	set(Sith::GATE_PARAM, 0.5f);
	check(text(Sith::GATE_PARAM) == "50% of a step", "GATE in the middle reads half a step (" + text(Sith::GATE_PARAM) + ")");

	// before a clock
	fresh();
	for (int i = 0; i < 64; i++)
		m->process(args);
	check(volts(Sith::VOCT_OUTPUT) == 0.f && volts(Sith::GATE_OUTPUT) == 0.f && volts(Sith::LEFT_OUTPUT) == 10.f, "before a clock: the root at V/OCT, no gate, all of the round left");

	// a round as it comes: C major, seven notes, steps and thirds, a breath before each return home
	fresh();
	{
		std::vector<Step> all;
		const bool ended = playRound(all, 200);
		sith::Plan p;
		sith::Round want;
		sith::make(p, want);
		int at = 0, rests = 0, homes = 0;
		bool right = true, restsRight = true;
		for (size_t i = 0; i + 1 < all.size(); i++) {
			if (!all[i].gate) {
				rests++;
				restsRight = restsRight && want.note[at % want.length] == 0; // a rest comes only before home
				continue;
			}
			right = right && at < want.length && std::fabs(all[i].pitch - (float) sith::scaleNote(0, want.note[at]) / 12.f) < 1e-5f;
			homes += all[i].home;
			right = right && all[i].home == (want.note[at] == 0);
			at++;
		}
		check(ended && at == want.length && want.length == 22 && right, string::f("a round as it comes is the engine's own, 22 notes, played in order (%d played)", at));
		check(rests == 2 && restsRight && homes == 2, string::f("with a rest before each return home, and a HOME trigger on each home note (%d rests, %d triggers)", rests, homes));
		check(all.back().gate && all.back().home && std::fabs(all.back().pitch) < 1e-5f && all.back().left == 10.f, "END fires as the round begins again on the root, with all of it left");
		check(all[all.size() - 3].left < 1.f && all[1].left > 9.f && all[1].leap > 0.f, string::f("LEFT falls through the round, and LEAP follows the moves (%.2f V then %.2f V)", all[1].left, all[all.size() - 3].left));
		check(all[0].gateSamples > 0 && std::abs(all[2].gateSamples - STEP / 2) < 8, string::f("the gate is half a step once the clock's pace is known (%d of %d samples)", all[2].gateSamples, STEP));
	}

	// every move once, counted from the outputs
	fresh();
	set(Sith::BREATH_PARAM, 0.f);
	set(Sith::REACH_PARAM, 11.f);
	{
		std::vector<Step> all;
		playRound(all, 200);
		std::set<std::pair<int, int>> moves;
		for (size_t i = 0; i + 1 < all.size(); i++)
			moves.insert(std::make_pair((int) std::round(all[i].pitch * 12.f), (int) std::round(all[i + 1].pitch * 12.f)));
		check(all.size() == 43 && moves.size() == 42, string::f("REACH at the top: all 42 moves between seven notes, each once, and no rests with BREATH off (%d clocks, %d moves)", (int) all.size() - 1, (int) moves.size()));
	}
	fresh();
	set(Sith::BREATH_PARAM, 0.f);
	set(Sith::REACH_PARAM, 1.f);
	plug(Sith::REACH_INPUT, 10.f);
	{
		std::vector<Step> all;
		playRound(all, 200);
		check(all.size() == 43, string::f("10 V at REACH's jack is the whole knob (%d notes)", (int) all.size() - 1));
		unplug(Sith::REACH_INPUT);
		press();
		playRound(all, 200);
		bool scale = all.size() == 13;
		static const int upDown[12] = {0, 2, 4, 5, 7, 9, 11, 9, 7, 5, 4, 2};
		for (int i = 0; scale && i < 12; i++)
			scale = (int) std::round(all[i].pitch * 12.f) == upDown[i];
		check(scale, "REACH at 1 is the scale up and down");
	}

	// HOME in the middle
	fresh();
	set(Sith::HOME_PARAM, 4.f);
	set(Sith::BREATH_PARAM, 0.f);
	{
		std::vector<Step> all;
		playRound(all, 200);
		float low = 0.f, top = 0.f;
		for (const Step& s : all) {
			low = std::min(low, s.pitch);
			top = std::max(top, s.pitch);
		}
		check(std::fabs(all[0].pitch) < 1e-5f && std::fabs(low + 5.f / 12.f) < 1e-5f && std::fabs(top - 5.f / 12.f) < 1e-5f, string::f("HOME at 4: it starts on the root, with three notes under it and three over (%.3f V to %.3f V)", low, top));
	}

	// a chord from a cable
	fresh();
	set(Sith::BREATH_PARAM, 0.f);
	set(Sith::REACH_PARAM, 11.f);
	m->inputs[Sith::NOTES_INPUT].channels = 4;
	m->inputs[Sith::NOTES_INPUT].setVoltage(0.25f, 0);
	m->inputs[Sith::NOTES_INPUT].setVoltage(0.f, 1);
	m->inputs[Sith::NOTES_INPUT].setVoltage(0.5f, 2);
	m->inputs[Sith::NOTES_INPUT].setVoltage(1.f, 3);
	{
		std::vector<Step> all;
		playRound(all, 100);
		std::set<std::pair<int, int>> moves;
		for (size_t i = 0; i + 1 < all.size(); i++)
			moves.insert(std::make_pair((int) std::round(all[i].pitch * 100.f), (int) std::round(all[i + 1].pitch * 100.f)));
		check(all.size() == 13 && moves.size() == 12 && std::fabs(all[0].pitch - 0.25f) < 1e-5f, string::f("four pitches on a cable at NOTES: twelve moves, each once, from the first channel's pitch (%d, %d)", (int) all.size() - 1, (int) moves.size()));
	}
	unplug(Sith::NOTES_INPUT);

	// V/OCT, RESET, the gate's length
	fresh();
	plug(Sith::VOCT_INPUT, 1.f);
	{
		Step a = tick(), b = tick();
		check(std::fabs(a.pitch - 1.f) < 1e-5f && std::fabs(b.pitch - (1.f + 2.f / 12.f)) < 1e-5f, "1 V at V/OCT lifts every note an octave");
		tick();
		tick();
		plug(Sith::RESET_INPUT, 10.f);
		m->process(args);
		plug(Sith::RESET_INPUT, 0.f);
		Step c = tick();
		check(std::fabs(c.pitch - 1.f) < 1e-5f && c.home && m->index == 0, "a trigger at RESET: the next clock plays the first note again");
		tick();
		press();
		Step d = tick();
		check(d.home && m->index == 0, "and so does the button");
	}
	fresh();
	set(Sith::BREATH_PARAM, 0.f);
	{
		tick();
		tick();
		set(Sith::GATE_PARAM, 0.f);
		const int small = tick().gateSamples;
		set(Sith::GATE_PARAM, 0.9f);
		const int big = tick().gateSamples;
		set(Sith::GATE_PARAM, 1.f);
		tick();
		const int tied = tick().gateSamples;
		check(small > 10 && small < 40 && big > 400 && big < STEP && tied == STEP, string::f("GATE: a tick at the bottom, most of the step near the top, and tied at the top (%d, %d, %d of %d samples)", small, big, tied, STEP));
		set(Sith::REPEATS_PARAM, 1.f);
		bool parted = false;
		float was = -99.f;
		for (int i = 0; i < 40 && !parted; i++) {
			Step s = tick();
			if (i > 1 && s.pitch == was)
				parted = s.gateSamples < STEP && s.gateSamples > STEP - 200;
			was = s.pitch;
		}
		check(parted, "tied, a note played again is parted from the last by a gap in the gate");
	}

	// a change of plan: at once, or by the menu at the round's end
	fresh();
	set(Sith::BREATH_PARAM, 0.f);
	{
		for (int i = 0; i < 5; i++)
			tick();
		set(Sith::REACH_PARAM, 11.f);
		Step s = tick();
		check(m->index == 0 && m->round.length == 42 && s.home && !s.end, "a change of plan starts a new round at the next clock, with no END");
		m->waitChange = true;
		for (int i = 0; i < 5; i++)
			tick();
		set(Sith::REACH_PARAM, 2.f);
		tick();
		const bool waited = m->index == 6 && m->round.length == 42;
		int more = 0;
		Step e = {0.f, false, false, false, 0.f, 0.f, 0};
		for (; more < 60 && !e.end; more++)
			e = tick();
		check(waited && more == 36 && m->round.length == 22 && m->index == 0, string::f("by the menu the change waits for the round to end, and END fires as the new one begins (%d clocks later)", more));
		m->waitChange = false;
	}

	// one round and stop
	fresh();
	set(Sith::BREATH_PARAM, 0.f);
	m->stopAtEnd = true;
	{
		Step s = {0.f, false, false, false, 0.f, 0.f, 0};
		int n = 0;
		for (; n < 60 && !s.end; n++)
			s = tick();
		Step after = tick();
		check(n == 23 && !s.gate && !after.gate && !after.end && m->stopped && after.left == 0.f, string::f("by the menu it plays one round, fires END and stops (%d clocks)", n));
		press();
		Step again = tick();
		check(again.gate && again.home && m->index == 0 && !m->stopped, "and RESET sets it going again");
		m->stopAtEnd = false;
	}

	// threes
	fresh();
	set(Sith::ONCE_PARAM, 1.f);
	{
		std::vector<Step> all;
		playRound(all, 400);
		std::set<int> runs;
		bool rest = false;
		for (size_t i = 0; i + 1 < all.size(); i++) {
			rest = rest || !all[i].gate;
			const int a = (int) std::round(all[i].pitch * 12.f), b = (int) std::round(all[(i + 1) % (all.size() - 1)].pitch * 12.f), c = (int) std::round(all[(i + 2) % (all.size() - 1)].pitch * 12.f);
			runs.insert((a * 32 + b) * 32 + c);
		}
		check(all.size() == 253 && runs.size() == 252 && !rest, string::f("ONCE at THREES: every run of three of seven notes once, 252 notes, with no rests (%d, %d)", (int) all.size() - 1, (int) runs.size()));
	}

	// saved and brought back
	fresh();
	m->waitChange = m->stopAtEnd = true;
	json_t* saved = m->dataToJson();
	m->waitChange = m->stopAtEnd = false;
	m->dataFromJson(saved);
	json_decref(saved);
	check(m->waitChange && m->stopAtEnd, "the menu's two choices are saved and come back");

	// everything at its ends
	fresh();
	finite = true;
	for (int pass = 0; pass < 2; pass++) {
		for (int p = 0; p < Sith::PARAMS_LEN; p++)
			set(p, pass ? m->paramQuantities[p]->getMaxValue() : m->paramQuantities[p]->getMinValue());
		set(Sith::RESET_PARAM, 0.f);
		m->inputs[Sith::NOTES_INPUT].channels = pass ? 16 : 0;
		for (int c = 0; c < 16; c++)
			m->inputs[Sith::NOTES_INPUT].setVoltage(pass ? 12.f - 3.f * c : 0.f, c);
		plug(Sith::VOCT_INPUT, pass ? 12.f : -12.f);
		plug(Sith::REACH_INPUT, pass ? 12.f : -12.f);
		for (int i = 0; i < 300; i++) {
			if (i % 50 == 49)
				plug(Sith::RESET_INPUT, 10.f);
			else
				plug(Sith::RESET_INPUT, 0.f);
			tick();
		}
	}
	check(finite, "every knob and jack at its ends: every output a number within 10 V");

	// leave it as it came
	fresh();
	m->inputs[Sith::CLOCK_INPUT].channels = 0;
	for (int o = 0; o < Sith::OUTPUTS_LEN; o++)
		m->outputs[o].channels = 0;
	m->onReset();

	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelSith = createModel<Sith, SithWidget>("Sith");
