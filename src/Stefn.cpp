// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Stefn: typed text, spoken by a machine. The reading of English and the
// voice are in src/stefn/ and have no Rack code in them; this file is the
// panel, the screen that is typed into, and the jacks.
#include "plugin.hpp"
#include "stefn/Voice.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace stefn;

static const char* const STEFN_TEXT = "I am Stefn.\nType what I should say.";
static const size_t STEFN_MOST = 4000; // bytes of text kept

struct Stefn : Module {
	enum ParamId { RATE_PARAM, PITCH_PARAM, THROAT_PARAM, BREATH_PARAM, INTONE_PARAM, SLUR_PARAM, STUTTER_PARAM, GRIT_PARAM, PHRASE_PARAM, WORDS_PARAM, LOOP_PARAM, SPEAK_PARAM, PARAMS_LEN };
	enum InputId { ENUMS(CV_INPUT, 9), VOCT_INPUT, CARRIER_INPUT, SPEAK_INPUT, STEP_INPUT, RESET_INPUT, NEXT_INPUT, INPUTS_LEN }; // the CV inputs in the order of the knobs
	enum OutputId { OUT_OUTPUT, SYL_OUTPUT, WORD_OUTPUT, END_OUTPUT, MOUTH_OUTPUT, OUTPUTS_LEN };
	enum LightId { LOOP_LIGHT, SYL_LIGHT, WORD_LIGHT, END_LIGHT, LIGHTS_LEN };

	struct RateQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.2f", rateOf(getValue())); }
	};
	struct PitchQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.1f", pitchOf(getValue())); }
	};
	struct ThroatQuantity : ParamQuantity {
		std::string getDisplayValueString() override { return string::f("%.2f", throatOf(getValue())); }
	};

	Voice voice;
	dsp::SchmittTrigger speakTrigger, speakButton, stepGate, resetTrigger, nextTrigger;
	dsp::PulseGenerator endPulse, endLight;
	int lightDivider = 0;

	// The text is the panel's: it is read there, and the sounds handed to the
	// audio thread whole. `pending` is one waiting to be taken; `spent` is one
	// the audio thread has done with, for the panel's thread to free.
	std::string text;
	bool textDirty = true;            // the field on the panel has yet to show it
	Script shownScript;               // the panel's own copy of what was read
	std::vector<int> lineOfPhrase;    // which typed line each phrase is
	std::atomic<Script*> pending{NULL}, spent{NULL};
	Script* script = NULL;            // the audio thread's
	std::atomic<int> next{0};         // how far NEXT has moved on from the knob
	std::atomic<bool> askReset{false};
	std::atomic<int> shownPhrase{0}, shownSyllable{-1}, shownNext{0};

	Stefn() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<RateQuantity>(RATE_PARAM, 0.f, 1.f, 0.5f, "Rate: how fast it speaks when left to itself, and how long a stepped syllable's consonants take", " times the usual");
		configParam<PitchQuantity>(PITCH_PARAM, 0.f, 1.f, 0.44f, "Pitch of the buzz, to which V/OCT is added", " Hz");
		configParam<ThroatQuantity>(THROAT_PARAM, 0.f, 1.f, 0.5f, "Throat: every resonance moved together, a giant at one end and something small at the other", " times");
		configParam(BREATH_PARAM, 0.f, 1.f, 0.f, "Breath: from all buzz to all hiss, a whisper at full", "%", 0.f, 100.f);
		configParam(INTONE_PARAM, 0.f, 1.f, 0.f, "Intone: at nothing a monotone. Turned up, the pitch falls through a phrase, drops at a full stop and rises at a question mark", "%", 0.f, 100.f);
		configParam(SLUR_PARAM, 0.f, 1.f, 0.4f, "Slur: how the mouth moves between sounds. At nothing it jumps; at full it never quite arrives", "%", 0.f, 100.f);
		configParam(STUTTER_PARAM, 0.f, 1.f, 0.f, "Stutter: the chance that a syllable catches on its first sound", "%", 0.f, 100.f);
		configParam(GRIT_PARAM, 0.f, 1.f, 0.f, "Grit: the mouth moves in fewer, coarser steps, and the output loses rate and depth", "%", 0.f, 100.f);
		configParam(PHRASE_PARAM, 1.f, 16.f, 1.f, "Phrase: which line is said. Past the last line it goes round");
		getParamQuantity(PHRASE_PARAM)->snapEnabled = true;
		configSwitch(WORDS_PARAM, 0.f, 1.f, 0.f, "A step is", {"A syllable, its vowel held while the gate is high", "A whole word"});
		configSwitch(LOOP_PARAM, 0.f, 1.f, 0.f, "At the end of the phrase", {"Stop", "Go round"});
		configButton(SPEAK_PARAM, "Speak the phrase");
		static const char* const knobs[9] = {"Rate", "Pitch", "Throat", "Breath", "Intone", "Slur", "Stutter", "Grit", "Phrase"};
		for (int i = 0; i < 9; i++)
			configInput(CV_INPUT + i, string::f("%s CV (0 to 10 V covers the knob, added to it)", knobs[i]));
		configInput(VOCT_INPUT, "Pitch, 1 V/oct, added to the knob and followed all the time");
		configInput(CARRIER_INPUT, "Carrier: with a cable here, this takes the place of the buzz");
		configInput(SPEAK_INPUT, "Speak: a trigger says the whole phrase from its start");
		configInput(STEP_INPUT, "Step: a gate says the next syllable, and holds its vowel while it is high");
		configInput(RESET_INPUT, "Reset: back to the phrase's first syllable");
		configInput(NEXT_INPUT, "Next phrase");
		configOutput(OUT_OUTPUT, "The voice");
		configOutput(SYL_OUTPUT, "Syllable: a gate, high while a syllable's vowel sounds");
		configOutput(WORD_OUTPUT, "Word: a gate, high while a word is being said");
		configOutput(END_OUTPUT, "End: a trigger when the phrase's last sound has finished");
		configOutput(MOUTH_OUTPUT, "Mouth: how open it is, 0 to 10 V");
		voice.seed(random::u32());
		setText(STEFN_TEXT);
	}

	~Stefn() {
		delete pending.exchange(NULL);
		delete spent.exchange(NULL);
		delete script;
	}

	// Reads the text and leaves its sounds for the audio thread. Never called from the audio thread.
	void setText(const std::string& t) {
		text = t.size() > STEFN_MOST ? t.substr(0, STEFN_MOST) : t;
		textDirty = true;
		delete spent.exchange(NULL);
		Script* fresh = new Script(readText(text));
		shownScript = *fresh;
		// which typed line each phrase is: the lines that say something, in order
		lineOfPhrase.clear();
		int line = 0;
		std::string one;
		for (size_t i = 0; i <= text.size(); i++) {
			if (i == text.size() || text[i] == '\n') {
				if ((int) lineOfPhrase.size() < MAX_PHRASES && !readLine(one).syllables.empty())
					lineOfPhrase.push_back(line);
				one.clear();
				line++;
			}
			else if (text[i] != '\r')
				one += text[i];
		}
		delete pending.exchange(fresh);
	}

	void onReset() override {
		setText(STEFN_TEXT);
		next.store(0);
		askReset.store(true);
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "text", json_stringn(text.c_str(), text.size()));
		json_object_set_new(root, "next", json_integer(next.load()));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* t = json_object_get(root, "text");
		if (json_is_string(t))
			setText(std::string(json_string_value(t), json_string_length(t)));
		json_t* n = json_object_get(root, "next");
		next.store(json_is_integer(n) ? clamp((int) json_integer_value(n), 0, MAX_PHRASES - 1) : 0);
	}

	float knob(int i) { return clamp(params[RATE_PARAM + i].getValue() + 0.1f * inputs[CV_INPUT + i].getVoltage(), 0.f, 1.f); }

	void process(const ProcessArgs& args) override {
		// a new text, if the last one has been cleared away
		if (pending.load(std::memory_order_relaxed) && !spent.load(std::memory_order_relaxed)) {
			if (Script* fresh = pending.exchange(NULL)) {
				spent.store(script);
				script = fresh;
				voice.setScript(script);
			}
		}
		Controls c;
		c.rate = knob(0);
		c.pitch = knob(1);
		c.throat = knob(2);
		c.breath = knob(3);
		c.intone = knob(4);
		c.slur = knob(5);
		c.stutter = knob(6);
		c.grit = knob(7);
		c.voct = inputs[VOCT_INPUT].getVoltage();
		const int count = script ? (int) script->phrases.size() : 0;
		if (nextTrigger.process(inputs[NEXT_INPUT].getVoltage(), 0.1f, 1.f))
			next.store(count > 0 ? (next.load(std::memory_order_relaxed) + 1) % count : 0, std::memory_order_relaxed);
		const float chosen = params[PHRASE_PARAM].getValue() - 1.f + 1.5f * inputs[CV_INPUT + 8].getVoltage();
		c.phrase = clamp((int) std::floor((std::isfinite(chosen) ? chosen : 0.f) + 0.5f), 0, MAX_PHRASES - 1) + next.load(std::memory_order_relaxed);
		c.words = params[WORDS_PARAM].getValue() > 0.5f;
		c.loop = params[LOOP_PARAM].getValue() > 0.5f;
		c.carrier = inputs[CARRIER_INPUT].isConnected();

		stefn::Input in;
		in.carrier = inputs[CARRIER_INPUT].getVoltage() / 5.f;
		const bool jack = speakTrigger.process(inputs[SPEAK_INPUT].getVoltage(), 0.1f, 1.f), button = speakButton.process(params[SPEAK_PARAM].getValue());
		in.speak = jack || button;
		in.reset = resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f);
		if (askReset.exchange(false, std::memory_order_relaxed)) {
			voice.reset();
			voice.setScript(script);
		}
		stepGate.process(inputs[STEP_INPUT].getVoltage(), 0.1f, 1.f);
		in.step = stepGate.isHigh();

		stefn::Output out;
		voice.process(c, in, args.sampleRate, out);
		if (out.end) {
			endPulse.trigger(1e-3f);
			endLight.trigger(0.08f);
		}
		const bool end = endPulse.process(args.sampleTime);
		outputs[OUT_OUTPUT].setVoltage(5.f * out.out);
		outputs[SYL_OUTPUT].setVoltage(out.syl ? 10.f : 0.f);
		outputs[WORD_OUTPUT].setVoltage(out.word ? 10.f : 0.f);
		outputs[END_OUTPUT].setVoltage(end ? 10.f : 0.f);
		outputs[MOUTH_OUTPUT].setVoltage(10.f * out.mouth);

		shownPhrase.store(voice.phraseInHand(), std::memory_order_relaxed);
		shownSyllable.store(voice.syllableSounding(), std::memory_order_relaxed);
		shownNext.store(voice.nextSyllable(), std::memory_order_relaxed);
		const bool lit = endLight.process(args.sampleTime);
		if (++lightDivider >= 64) {
			lightDivider = 0;
			const float dt = args.sampleTime * 64.f;
			lights[LOOP_LIGHT].setBrightness(c.loop ? 1.f : 0.f);
			lights[SYL_LIGHT].setBrightnessSmooth(out.syl ? 1.f : 0.f, dt);
			lights[WORD_LIGHT].setBrightnessSmooth(out.word ? 1.f : 0.f, dt);
			lights[END_LIGHT].setBrightnessSmooth(lit ? 1.f : 0.f, dt);
		}
	}
};

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TRBoneLight : TBase {
	TRBoneLight() { this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2)); }
};
template <typename TBase = GrayModuleLightWidget>
struct TRBloodLight : TBase {
	TRBloodLight() { this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26)); }
};

// Where things sit, in pixels (the panel is 390 by 380, 26 HP). The screen
// under the title; nine knobs, each with its CV jack under it; a row of
// what plays it; and the outputs on the plate.
inline float col(int i) { return 30.f + 41.25f * i; }
const float SCREEN_X = 14.f, SCREEN_Y = 36.f, SCREEN_W = 362.f, SCREEN_H = 124.f, READ_H = 24.f;
const float Y_KNOB = 194.f, Y_CV = 228.f, Y_PLAY = 276.f, ROW = 336.f;

const NVGcolor BONE = nvgRGB(0xd8, 0xd3, 0xc6);
const NVGcolor ASH = nvgRGB(0x7a, 0x76, 0x6c);
const NVGcolor BLOOD = nvgRGB(0xe0, 0x1c, 0x26);

// The text, typed into directly. The line that is the phrase in hand is
// brighter than the rest and has a red mark beside it.
struct StefnField : ui::TextField {
	Stefn* module = NULL;
	struct Row {
		int begin, end, line;
	};
	std::vector<Row> rows;
	int top = 0, lastCursor = -1;
	size_t lastSize = (size_t) -1;
	const float SIZE = 9.5f, LINE = 12.f, PAD_X = 13.f, PAD_Y = 5.f;

	StefnField() { multiline = true; }

	bool lettering(NVGcontext* vg) {
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (!font || font->handle < 0)
			return false;
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, SIZE);
		nvgTextLetterSpacing(vg, 0.3f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		return true;
	}

	// The text as rows that fit the width: each typed line is one or more.
	void layout(NVGcontext* vg) {
		rows.clear();
		const float width = box.size.x - 2.f * PAD_X;
		const char* all = text.c_str();
		const int n = (int) text.size();
		int at = 0, line = 0;
		while (rows.size() < 600) {
			int end = at;
			while (end < n && all[end] != '\n')
				end++;
			if (end == at)
				rows.push_back({at, at, line});
			else {
				const char* s = all + at;
				const char* e = all + end;
				while (s < e && rows.size() < 600) {
					NVGtextRow got[4];
					const int count = nvgTextBreakLines(vg, s, e, width, got, 4);
					if (count <= 0)
						break;
					for (int i = 0; i < count; i++)
						rows.push_back({(int) (got[i].start - all), (int) (got[i].end - all), line});
					if (got[count - 1].next <= s)
						break;
					s = got[count - 1].next;
				}
			}
			if (end >= n)
				break;
			at = end + 1;
			line++;
		}
		if (rows.empty())
			rows.push_back({0, 0, 0});
	}

	int rowOf(int position) const {
		int r = 0;
		for (int i = 0; i < (int) rows.size(); i++)
			if (rows[i].begin <= position)
				r = i;
		return r;
	}
	int shownRows() const { return std::max(1, (int) ((box.size.y - 2.f * PAD_Y) / LINE)); }
	float along(NVGcontext* vg, const Row& r, int position) const {
		position = clamp(position, r.begin, r.end);
		return position > r.begin ? nvgTextBounds(vg, 0.f, 0.f, text.c_str() + r.begin, text.c_str() + position, NULL) : 0.f;
	}

	void step() override {
		ui::TextField::step();
		if (module && module->textDirty) {
			// the module's text is not the field's: after a patch is loaded, or the module is reset
			if (text != module->text) {
				text = module->text;
				cursor = selection = std::min(cursor, (int) text.size());
			}
			module->textDirty = false;
		}
	}

	void onChange(const ChangeEvent& e) override {
		if (module) {
			if (text.size() > STEFN_MOST) {
				text.resize(STEFN_MOST);
				cursor = std::min(cursor, (int) text.size());
				selection = std::min(selection, (int) text.size());
			}
			module->setText(text);
			module->textDirty = false;
		}
	}

	void draw(const DrawArgs& args) override {}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		nvgSave(vg);
		nvgScissor(vg, 0.f, 0.f, box.size.x, box.size.y);
		if (!lettering(vg)) {
			nvgRestore(vg);
			return;
		}
		if (!module && text.empty())
			text = STEFN_TEXT; // in the browser
		layout(vg);
		const int shown = shownRows();
		const bool typing = APP->event->selectedWidget == this;
		if (cursor != lastCursor || text.size() != lastSize) {
			// keep the place being typed at in sight
			const int r = rowOf(cursor);
			if (r < top)
				top = r;
			if (r >= top + shown)
				top = r - shown + 1;
			lastCursor = cursor;
			lastSize = text.size();
		}
		top = clamp(top, 0, std::max(0, (int) rows.size() - shown));
		int inHand = 0;
		if (module) {
			const int p = module->shownPhrase.load(std::memory_order_relaxed);
			inHand = p >= 0 && p < (int) module->lineOfPhrase.size() ? module->lineOfPhrase[p] : -1;
		}
		const int lo = std::min(cursor, selection), hi = std::max(cursor, selection);
		for (int i = top; i < (int) rows.size() && i < top + shown; i++) {
			const Row& r = rows[i];
			const float y = PAD_Y + (i - top + 1) * LINE - 3.f;
			if (typing && hi > lo && hi >= r.begin && lo <= r.end) {
				const float x0 = along(vg, r, lo), x1 = along(vg, r, hi) + (hi > r.end ? 3.f : 0.f);
				nvgBeginPath(vg);
				nvgRect(vg, PAD_X + x0, y - 8.5f, x1 - x0, LINE);
				nvgFillColor(vg, nvgRGBA(0xe0, 0x1c, 0x26, 0x66));
				nvgFill(vg);
			}
			if (r.line == inHand && (i == 0 || rows[i - 1].line != r.line)) {
				nvgBeginPath(vg);
				nvgMoveTo(vg, 4.f, y - 6.5f);
				nvgLineTo(vg, 8.5f, y - 3.25f);
				nvgLineTo(vg, 4.f, y);
				nvgClosePath(vg);
				nvgFillColor(vg, BLOOD);
				nvgFill(vg);
			}
			nvgFillColor(vg, r.line == inHand ? BONE : nvgRGB(0x8e, 0x89, 0x7e));
			if (r.end > r.begin)
				nvgText(vg, PAD_X, y, text.c_str() + r.begin, text.c_str() + r.end);
		}
		if (text.empty() && !typing) {
			nvgFillColor(vg, ASH);
			nvgText(vg, PAD_X, PAD_Y + LINE - 3.f, "type what it should say, a phrase to a line", NULL);
		}
		if (typing) {
			const int r = rowOf(cursor);
			if (r >= top && r < top + shown) {
				const float y = PAD_Y + (r - top + 1) * LINE - 3.f;
				nvgBeginPath(vg);
				nvgRect(vg, PAD_X + along(vg, rows[r], cursor) - 0.25f, y - 8.5f, 1.f, LINE);
				nvgFillColor(vg, BLOOD);
				nvgFill(vg);
			}
		}
		nvgRestore(vg);
	}

	int getTextPosition(math::Vec mousePos) override {
		NVGcontext* vg = APP->window->vg;
		nvgSave(vg);
		int position = (int) text.size();
		if (lettering(vg)) {
			layout(vg);
			const int i = clamp(top + (int) std::floor((mousePos.y - PAD_Y) / LINE), 0, (int) rows.size() - 1);
			const Row& r = rows[i];
			position = r.end;
			if (r.end > r.begin) {
				NVGglyphPosition glyphs[256];
				const int count = nvgTextGlyphPositions(vg, 0.f, 0.f, text.c_str() + r.begin, text.c_str() + r.end, glyphs, 256);
				for (int g = 0; g < count; g++) {
					if (mousePos.x - PAD_X < 0.5f * (glyphs[g].minx + glyphs[g].maxx)) {
						position = (int) (glyphs[g].str - text.c_str());
						break;
					}
				}
			}
		}
		nvgRestore(vg);
		return position;
	}

	// Up and down, which a text field of Rack's own does not have.
	void onSelectKey(const SelectKeyEvent& e) override {
		if ((e.action == GLFW_PRESS || e.action == GLFW_REPEAT) && (e.key == GLFW_KEY_UP || e.key == GLFW_KEY_DOWN) && (e.mods & RACK_MOD_MASK & ~GLFW_MOD_SHIFT) == 0) {
			NVGcontext* vg = APP->window->vg;
			nvgSave(vg);
			float x = 0.f;
			int r = 0;
			if (lettering(vg)) {
				layout(vg);
				r = rowOf(cursor);
				x = along(vg, rows[r], cursor);
			}
			nvgRestore(vg);
			const int to = r + (e.key == GLFW_KEY_UP ? -1 : 1);
			if (to < 0)
				cursor = 0;
			else if (to >= (int) rows.size())
				cursor = (int) text.size();
			else
				cursor = getTextPosition(Vec(PAD_X + x + 0.5f, PAD_Y + (to - top + 0.5f) * LINE));
			if (!(e.mods & GLFW_MOD_SHIFT))
				selection = cursor;
			e.consume(this);
			return;
		}
		ui::TextField::onSelectKey(e);
	}

	void onHoverScroll(const HoverScrollEvent& e) override {
		top += e.scrollDelta.y > 0.f ? -1 : (e.scrollDelta.y < 0.f ? 1 : 0);
		e.consume(this);
	}
};

// The screen's backing, and under the text one line of what it read: the
// phrase in hand as sounds, the syllable being said in red.
struct StefnScreen : TransparentWidget {
	Stefn* module = NULL;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f, 2.5f);
		nvgFillColor(vg, nvgRGB(0x04, 0x03, 0x03));
		nvgFill(vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		const float w = box.size.x, h = box.size.y, y0 = h - READ_H;
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (!font || font->handle < 0)
			return;
		nvgSave(vg);
		nvgScissor(vg, 1.f, 1.f, w - 2.f, h - 2.f);
		nvgBeginPath(vg);
		nvgRect(vg, 8.f, y0, w - 16.f, 0.6f);
		nvgFillColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgFill(vg);

		Script browser;
		const Script* script = &browser;
		int phrase = 0, sounding = 1, next = 2;
		if (module) {
			script = &module->shownScript;
			phrase = module->shownPhrase.load(std::memory_order_relaxed);
			sounding = module->shownSyllable.load(std::memory_order_relaxed);
			next = module->shownNext.load(std::memory_order_relaxed);
		}
		else
			browser = readText(STEFN_TEXT);
		const int count = (int) script->phrases.size();
		nvgFontFaceId(vg, font->handle);
		nvgFontSize(vg, 7.6f);
		nvgTextLetterSpacing(vg, 0.8f);
		const float base = y0 + 15.5f;

		// which phrase of how many, at the right
		const std::string which = count > 0 ? string::f("%d/%d", clamp(phrase, 0, count - 1) + 1, count) : std::string("-");
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgFillColor(vg, ASH);
		nvgText(vg, w - 10.f, base, which.c_str(), NULL);
		const float room = w - 10.f - nvgTextBounds(vg, 0.f, 0.f, which.c_str(), NULL, NULL) - 10.f - 13.f;

		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		if (phrase < 0 || phrase >= count) {
			nvgText(vg, 13.f, base, "nothing to say", NULL);
			nvgRestore(vg);
			return;
		}
		const Phrase& p = script->phrases[phrase];
		// each syllable's place along the line, so that the one in hand can be kept in sight
		struct Piece {
			std::string text;
			float x, width;
			int syllable; // -1 for what lies between two
		};
		std::vector<Piece> pieces;
		float x = 0.f;
		for (int i = 0; i < (int) p.syllables.size(); i++) {
			const Syllable& s = p.syllables[i];
			if (i > 0) {
				const bool inside = !s.rest && !s.starts && !p.syllables[i - 1].rest;
				Piece gap = {inside ? "\xc2\xb7" : "", x + (inside ? 3.f : 0.f), 0.f, -1};
				x += inside ? 9.f : 11.f;
				pieces.push_back(gap);
			}
			Piece piece = {s.rest ? (s.rest > 1 ? "\xe2\x80\x94" : "\xe2\x80\x93") : written(s.sounds), x, 0.f, i};
			piece.width = nvgTextBounds(vg, 0.f, 0.f, piece.text.c_str(), NULL, NULL);
			x += piece.width;
			pieces.push_back(piece);
		}
		const int watch = sounding >= 0 ? sounding : std::min(next, (int) p.syllables.size() - 1);
		float shift = 0.f;
		for (const Piece& piece : pieces)
			if (piece.syllable == watch && piece.x + piece.width > room)
				shift = piece.x + piece.width - room + 24.f;
		nvgScissor(vg, 12.f, y0 + 1.f, room + 2.f, READ_H - 2.f);
		for (const Piece& piece : pieces) {
			if (piece.x - shift > room || piece.x + piece.width - shift < -20.f || piece.text.empty())
				continue;
			nvgFillColor(vg, piece.syllable < 0 ? ASH : (piece.syllable == sounding ? BLOOD : (piece.syllable < next ? ASH : BONE)));
			nvgText(vg, 13.f + piece.x - shift, base, piece.text.c_str(), NULL);
		}
		nvgRestore(vg);
	}
};

struct StefnLabels : TransparentWidget {
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (!font || font->handle < 0)
			return;
		nvgSave(vg);
		nvgFontFaceId(vg, font->handle);
		const NVGcolor ink = nvgRGB(0x0b, 0x0b, 0x0b);

		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 56.f, h = w * ih / iw;
				const float x = 0.5f * (col(0) + col(1)) - w / 2.f, y = ROW - 1.f - h / 2.f;
				nvgBeginPath(vg);
				nvgRect(vg, x, y, w, h);
				nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, logo->handle, 0.92f));
				nvgFill(vg);
			}
		}

		nvgFillColor(vg, BONE);
		nvgFontSize(vg, 13.f);
		nvgTextLetterSpacing(vg, 6.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		float end = nvgText(vg, 16.f, 21.f, "STEFN", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgFillColor(vg, ASH);
		nvgText(vg, end + 6.f, 21.f, "SPEAKING MACHINE", NULL);

		// names, above each control
		nvgFillColor(vg, BONE);
		nvgFontSize(vg, 6.4f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		static const char* const knobs[9] = {"RATE", "PITCH", "THROAT", "BREATH", "INTONE", "SLUR", "STUTTER", "GRIT", "PHRASE"};
		for (int i = 0; i < 9; i++) {
			const bool wide = i == 6; // STUTTER is the long one
			nvgTextLetterSpacing(vg, wide ? 0.9f : 1.5f);
			nvgText(vg, col(i) + (wide ? 0.45f : 0.75f), Y_KNOB - 21.f, knobs[i], NULL);
		}
		nvgTextLetterSpacing(vg, 1.5f);
		nvgText(vg, 0.5f * (col(0) + col(1)) + 0.75f, Y_PLAY - 17.f, "SPEAK", NULL);
		nvgText(vg, col(2) + 0.75f, Y_PLAY - 17.f, "STEP", NULL);
		nvgText(vg, col(3) + 0.75f, Y_PLAY - 17.f, "RESET", NULL);
		nvgText(vg, col(5) + 0.75f, Y_PLAY - 17.f, "LOOP", NULL);
		nvgText(vg, col(6) + 0.75f, Y_PLAY - 17.f, "V/OCT", NULL);
		nvgText(vg, col(8) + 0.75f, Y_PLAY - 17.f, "NEXT", NULL);
		nvgTextLetterSpacing(vg, 0.9f);
		nvgText(vg, col(7) + 0.45f, Y_PLAY - 17.f, "CARRIER", NULL);
		// the switch: what a step is
		nvgFontSize(vg, 5.6f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, col(4) + 0.5f, Y_PLAY - 17.f, "WORD", NULL);
		nvgText(vg, col(4) + 0.5f, Y_PLAY + 21.f, "SYLLABLE", NULL);

		// The outputs, on the bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		static const char* const outs[5] = {"OUT", "SYL", "WORD", "END", "MOUTH"};
		for (int i = 0; i < 5; i++) {
			nvgTextLetterSpacing(vg, i == 4 ? 0.9f : 1.5f); // MOUTH is by the plate's end
			nvgText(vg, col(4 + i) + (i == 4 ? -0.5f : 0.75f), ROW - 17.5f, outs[i], NULL);
		}
		nvgRestore(vg);
	}
};

} // namespace

struct StefnWidget : ModuleWidget {
	StefnField* field = NULL;

	StefnWidget(Stefn* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Stefn.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		StefnLabels* labels = new StefnLabels;
		labels->box.size = box.size;
		addChild(labels);

		StefnScreen* screen = new StefnScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);
		field = new StefnField;
		field->module = module;
		field->box.pos = Vec(SCREEN_X, SCREEN_Y);
		field->box.size = Vec(SCREEN_W, SCREEN_H - READ_H);
		addChild(field);

		for (int i = 0; i < 9; i++) {
			addParam(createParamCentered<RoundBlackKnob>(Vec(col(i), Y_KNOB), module, Stefn::RATE_PARAM + i));
			addInput(createInputCentered<PJ301MPort>(Vec(col(i), Y_CV), module, Stefn::CV_INPUT + i));
		}
		addParam(createParamCentered<VCVButton>(Vec(col(0), Y_PLAY), module, Stefn::SPEAK_PARAM));
		addInput(createInputCentered<PJ301MPort>(Vec(col(1), Y_PLAY), module, Stefn::SPEAK_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(2), Y_PLAY), module, Stefn::STEP_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(3), Y_PLAY), module, Stefn::RESET_INPUT));
		addParam(createParamCentered<CKSS>(Vec(col(4), Y_PLAY), module, Stefn::WORDS_PARAM));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(col(5), Y_PLAY), module, Stefn::LOOP_PARAM, Stefn::LOOP_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(6), Y_PLAY), module, Stefn::VOCT_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(7), Y_PLAY), module, Stefn::CARRIER_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(col(8), Y_PLAY), module, Stefn::NEXT_INPUT));
		for (int i = 0; i < 5; i++)
			addOutput(createOutputCentered<PJ301MPort>(Vec(col(4 + i), ROW), module, Stefn::OUT_OUTPUT + i));
		for (int i = 0; i < 3; i++)
			addChild(createLightCentered<SmallLight<TRBloodLight<>>>(Vec(col(5 + i) + 13.f, ROW - 11.5f), module, Stefn::SYL_LIGHT + i));
	}

	void step() override {
		ModuleWidget::step();
		// what the audio thread has done with is freed here
		if (Stefn* m = dynamic_cast<Stefn*>(module))
			delete m->spent.exchange(NULL);
		selftest();
	}

	void appendContextMenu(Menu* menu) override {
		Stefn* m = dynamic_cast<Stefn*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		const int moved = m->next.load();
		menu->addChild(createMenuItem("Back to the knob's phrase", moved ? string::f("NEXT has moved on %d", moved) : std::string(), [=]() { m->next.store(0); }, moved == 0));
	}

#ifndef MOVEMENTS_SELFTEST
	void selftest() {}
#else
	void selftest();
#endif
};

#ifdef MOVEMENTS_SELFTEST
// As for the other modules: drive process() directly and log what came out,
// to stefn-selftest.log in the Rack user folder.
void StefnWidget::selftest() {
	static bool tested = false;
	Stefn* m = dynamic_cast<Stefn*>(module);
	if (!m || tested)
		return;
	tested = true;
	FILE* log = std::fopen(asset::user("stefn-selftest.log").c_str(), "w");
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
	auto volts = [&](int output) { return m->outputs[output].getVoltage(); };
	long syls = 0, words = 0, ends = 0, sylSamples = 0, wordSamples = 0, endSamples = 0, wrong = 0;
	double energy = 0, peak = 0, mouth = 0;
	bool wasSyl = false, wasWord = false, wasEnd = false;
	float carrierHz = 0.f;
	auto run = [&](long count) {
		for (long i = 0; i < count; i++) {
			if (carrierHz > 0.f)
				m->inputs[Stefn::CARRIER_INPUT].setVoltage(5.f * std::sin(2.0 * M_PI * carrierHz * args.frame / 48000.0));
			m->process(args);
			args.frame++;
			const float out = volts(Stefn::OUT_OUTPUT), syl = volts(Stefn::SYL_OUTPUT), word = volts(Stefn::WORD_OUTPUT), end = volts(Stefn::END_OUTPUT), open = volts(Stefn::MOUTH_OUTPUT);
			syls += syl > 5.f && !wasSyl;
			words += word > 5.f && !wasWord;
			ends += end > 5.f && !wasEnd;
			wasSyl = syl > 5.f;
			wasWord = word > 5.f;
			wasEnd = end > 5.f;
			sylSamples += wasSyl;
			wordSamples += wasWord;
			endSamples += wasEnd;
			energy += out * out;
			peak = std::fmax(peak, std::fabs(out));
			mouth = std::fmax(mouth, open);
			wrong += !std::isfinite(out) || std::fabs(out) > 10.f || (syl != 0.f && syl != 10.f) || (word != 0.f && word != 10.f) || (end != 0.f && end != 10.f) || !(open >= 0.f && open <= 10.f) || (wasSyl && !wasWord);
		}
	};
	auto seconds = [&](double s) { run(std::lround(s * 48000.0)); };
	auto forget = [&]() {
		syls = words = ends = sylSamples = wordSamples = endSamples = wrong = 0;
		energy = peak = mouth = 0;
	};
	auto set = [&](int param, float value) { m->params[param].setValue(value); };
	auto text = [&](const std::string& t) {
		m->setText(t);
		run(2);
	};
	// until there is nothing in its mouth; how long that took
	auto done = [&]() {
		long count = 0;
		while (m->voice.busy() && count < 48000 * 30) {
			run(1);
			count++;
		}
		return count / 48000.0;
	};
	auto trigger = [&](int input) {
		plug(input, 10.f);
		run(48);
		plug(input, 0.f);
		run(1);
	};
	auto gate = [&](double s = 0.001) {
		plug(Stefn::STEP_INPUT, 10.f);
		seconds(s);
		plug(Stefn::STEP_INPUT, 0.f);
		run(1);
	};
	const std::string three = "The machine is broken.\none two\nAre you there?";
	auto fresh = [&](const std::string& t) {
		carrierHz = 0.f;
		for (int i = 0; i < Stefn::INPUTS_LEN; i++)
			unplug(i);
		for (int o = 0; o < Stefn::OUTPUTS_LEN; o++)
			m->outputs[o].channels = 1;
		for (int i = 0; i < Stefn::PARAMS_LEN; i++)
			set(i, m->paramQuantities[i]->getDefaultValue());
		m->next.store(0);
		m->askReset.store(true);
		m->setText(t);
		seconds(0.3);
		forget();
	};

	fresh(three);
	seconds(0.2);
	check(energy == 0.0 && syls == 0 && words == 0 && ends == 0 && mouth == 0.0, "until it is asked nothing is said: 0 V at OUT exactly, and no gate");

	trigger(Stefn::SPEAK_INPUT);
	const double took = done() + 0.001;
	seconds(0.3);
	check(ends == 1 && syls == 6 && words == 4 && endSamples == 48, string::f("a trigger at SPEAK says the phrase: SYL six times, WORD four, END once for a millisecond (%ld, %ld, %ld, %ld samples)", syls, words, ends, endSamples));
	check(took > 0.8 && took < 2.0 && peak > 2.5 && peak < 6.5 && mouth > 5.0, string::f("in %.2f s, peaking at %.2f V, with MOUTH opening to %.1f V", took, peak, mouth));
	check(wrong == 0 && volts(Stefn::OUT_OUTPUT) == 0.f && volts(Stefn::MOUTH_OUTPUT) == 0.f, "the gates are 0 or 10 V, SYL only inside WORD, and afterwards OUT is 0 V exactly");
	forget();
	set(Stefn::SPEAK_PARAM, 1.f);
	run(10);
	set(Stefn::SPEAK_PARAM, 0.f);
	done();
	check(ends == 1 && syls == 6, "the SPEAK button says it too");

	// stepping
	fresh("[M AA S]");
	plug(Stefn::STEP_INPUT, 10.f);
	seconds(1.0);
	const long held = sylSamples;
	plug(Stefn::STEP_INPUT, 0.f);
	const double tail = done();
	check(std::fabs(held / 48000.0 - 0.93) < 0.01 && ends == 1 && std::fabs(tail - 0.1) < 0.01, string::f("a gate held a second at STEP holds the vowel (SYL high %.3f s), and the last consonant follows its fall (%.3f s) and then END", held / 48000.0, tail));
	fresh(three);
	for (int i = 0; i < 6; i++) {
		gate();
		done();
	}
	const bool stepped = syls == 6 && ends == 1 && words == 4;
	gate();
	done();
	const bool stopped = syls == 6;
	set(Stefn::LOOP_PARAM, 1.f);
	gate();
	done();
	check(stepped && stopped && syls == 7, string::f("six short triggers say the six syllables and END follows the last; a seventh says nothing; with LOOP on it starts again (%ld syllables)", syls));
	fresh(three);
	set(Stefn::WORDS_PARAM, 1.f);
	for (int i = 0; i < 4; i++) {
		gate();
		done();
	}
	check(syls == 6 && words == 4 && ends == 1, "with the switch at WORD four steps say the four words");
	fresh(three);
	gate();
	done();
	gate();
	done();
	trigger(Stefn::RESET_INPUT);
	check(m->voice.nextSyllable() == 0, "RESET goes back to the first syllable");
	fresh(three);
	set(Stefn::LOOP_PARAM, 1.f);
	trigger(Stefn::SPEAK_INPUT);
	seconds(4.0);
	const long rounds = ends;
	set(Stefn::LOOP_PARAM, 0.f);
	done();
	seconds(0.3);
	check(rounds >= 2 && volts(Stefn::OUT_OUTPUT) == 0.f, string::f("LOOP: SPEAK goes round (%ld times in four seconds) until LOOP is off", rounds));

	// which phrase
	fresh(three);
	set(Stefn::PHRASE_PARAM, 2.f);
	trigger(Stefn::SPEAK_INPUT);
	const int byKnob = m->voice.phraseInHand();
	done();
	set(Stefn::PHRASE_PARAM, 1.f);
	plug(Stefn::CV_INPUT + 8, 1.4f);
	trigger(Stefn::SPEAK_INPUT);
	const int byCv = m->voice.phraseInHand();
	done();
	plug(Stefn::CV_INPUT + 8, 10.f);
	trigger(Stefn::SPEAK_INPUT);
	const int wrapped = m->voice.phraseInHand();
	done();
	check(byKnob == 1 && byCv == 2 && wrapped == 0 && syls == 2 + 3 + 6, string::f("PHRASE: the knob at 2 says the second line, 1.4 V at its CV the third, and 10 V the sixteenth, which of three is the first (%d, %d, %d)", byKnob + 1, byCv + 1, wrapped + 1));
	fresh(three);
	trigger(Stefn::NEXT_INPUT);
	seconds(0.01);
	const int one = m->voice.phraseInHand();
	trigger(Stefn::NEXT_INPUT);
	trigger(Stefn::NEXT_INPUT);
	seconds(0.01);
	check(one == 1 && m->voice.phraseInHand() == 0 && m->next.load() == 0, "NEXT moves on a line, and round to the first");

	// pitch, and the knobs' CVs
	fresh("[AA]");
	plug(Stefn::STEP_INPUT, 10.f);
	seconds(0.2);
	const float base = m->voice.pitchNow();
	plug(Stefn::VOCT_INPUT, 1.f);
	run(2);
	const float octave = m->voice.pitchNow();
	plug(Stefn::VOCT_INPUT, 0.f);
	set(Stefn::PITCH_PARAM, 0.f);
	plug(Stefn::CV_INPUT + 1, 10.f);
	run(2);
	check(std::fabs(base - pitchOf(0.44f)) < 0.01f && std::fabs(octave / base - 2.f) < 1e-4f && std::fabs(m->voice.pitchNow() - 400.f) < 0.1f, string::f("the pitch is PITCH (%.1f Hz), an octave up for 1 V at V/OCT (%.1f Hz), and 10 V at PITCH's CV covers the knob (%.1f Hz)", base, octave, m->voice.pitchNow()));
	fresh(three);
	set(Stefn::RATE_PARAM, 1.f);
	trigger(Stefn::SPEAK_INPUT);
	const double fast = done();
	set(Stefn::RATE_PARAM, 0.f);
	plug(Stefn::CV_INPUT + 0, 10.f);
	trigger(Stefn::SPEAK_INPUT);
	const double byVolts = done();
	check(std::fabs(fast / took - 0.25) < 0.02 && std::fabs(byVolts - fast) < 0.002, string::f("RATE at full says it in a quarter of the time (%.2f s), and so does 10 V at its CV (%.2f s)", fast, byVolts));

	// a carrier
	fresh("[AA]");
	plug(Stefn::CARRIER_INPUT, 0.f);
	plug(Stefn::STEP_INPUT, 10.f);
	seconds(0.2);
	forget();
	seconds(0.2);
	const double nothing = std::sqrt(energy / 9600.0);
	carrierHz = 1090.f;
	seconds(0.1);
	forget();
	seconds(0.2);
	const double through = std::sqrt(energy / 9600.0);
	carrierHz = 0.f;
	unplug(Stefn::CARRIER_INPUT);
	seconds(0.1);
	forget();
	seconds(0.2);
	check(nothing < 1e-4 && through > 1.0 && std::sqrt(energy / 9600.0) > 0.5, string::f("CARRIER: with a cable in and 0 V a vowel is silent (%.2g V); a sine at one of its resonances comes through (%.2f V rms); with the cable out the buzz is back (%.2f V rms)", nothing, through, std::sqrt(energy / 9600.0)));

	// the text changed while it speaks, typed, saved and loaded
	fresh(three);
	trigger(Stefn::SPEAK_INPUT);
	seconds(0.4);
	text("one");
	done();
	seconds(0.3);
	forget();
	trigger(Stefn::SPEAK_INPUT);
	done();
	check(wrong == 0 && syls == 1 && ends == 1, "a new text while it speaks does no harm, and the next SPEAK says the new one");
	if (field) {
		field->text = "typed here";
		ChangeEvent e;
		field->onChange(e);
		run(2);
		forget();
		trigger(Stefn::SPEAK_INPUT);
		done();
		check(m->text == "typed here" && syls == 2 && words == 2, "what is typed on the screen is what is said");
	}
	fresh("save me\nplease");
	trigger(Stefn::NEXT_INPUT);
	json_t* saved = m->dataToJson();
	m->onReset();
	run(4);
	const bool cleared = m->text == STEFN_TEXT && m->next.load() == 0;
	m->dataFromJson(saved);
	json_decref(saved);
	run(4);
	if (field)
		field->step();
	forget();
	trigger(Stefn::SPEAK_INPUT);
	const int loaded = m->voice.phraseInHand();
	done();
	check(cleared && m->text == "save me\nplease" && m->next.load() == 1 && loaded == 1 && syls == 1 && (!field || field->text == m->text), "the text and how far NEXT has moved are saved with the patch, and the screen shows the text again");
	std::string big;
	for (int i = 0; i < 2000; i++)
		big += "word ";
	text(big);
	check(m->text.size() == STEFN_MOST, string::f("a text of ten thousand characters is kept to its first %d", (int) STEFN_MOST));

	// lights
	fresh(three);
	trigger(Stefn::SPEAK_INPUT);
	seconds(0.5);
	const float word = m->lights[Stefn::WORD_LIGHT].getBrightness();
	set(Stefn::LOOP_PARAM, 1.f);
	seconds(0.1);
	const float loop = m->lights[Stefn::LOOP_LIGHT].getBrightness();
	set(Stefn::LOOP_PARAM, 0.f);
	done();
	seconds(0.02);
	check(word > 0.5f && loop == 1.f && m->lights[Stefn::END_LIGHT].getBrightness() > 0.2f, string::f("the lights at WORD, LOOP and END come on with them (%.2f, %.2f, %.2f)", word, loop, m->lights[Stefn::END_LIGHT].getBrightness()));

	// everything at once
	fresh(three);
	for (int k = 0; k < 3000; k++) {
		for (int i = 0; i < Stefn::INPUTS_LEN; i++)
			plug(i, k % 2 ? 10.f : (k % 7 ? 0.f : -10.f));
		for (int i = 0; i < 9; i++)
			set(Stefn::RATE_PARAM + i, i == 8 ? 1.f + k % 16 : (k % 11) / 10.f);
		set(Stefn::WORDS_PARAM, (k / 300) % 2);
		set(Stefn::LOOP_PARAM, (k / 500) % 2);
		run(13);
	}
	check(wrong == 0, string::f("10 V pulsing at every jack at once with the knobs moving: OUT stays a number within 10 V, MOUTH between 0 and 10 V, the gates 0 or 10 V (peak %.1f V)", peak));

	// put back as it was found
	fresh(STEFN_TEXT);
	m->voice.seed(random::u32());
	std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
	std::fclose(log);
}
#endif

Model* modelStefn = createModel<Stefn, StefnWidget>("Stefn");
