// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Stilk: a stem recorder that stands beside Blandan. Each strip in use, the
// two effect returns and the mix, each to a file of its own, all starting on
// the same sample. The recording is in src/recorder; this file is the panel,
// the screen and what joins it to the mixer.
#include "plugin.hpp"
#include "StilkLink.hpp"
#include <osdialog.h>
#ifdef MOVEMENTS_SELFTEST
#include "sampler/SampleFile.hpp"
bool stilkDirect = false;
#endif

struct Stilk : Module {
	enum ParamId { REC_PARAM, MIX_ONLY_PARAM, ARM_PARAM, PARAMS_LEN };
	enum InputId { REC_INPUT, STOP_INPUT, INPUTS_LEN };
	enum OutputId { RUNNING_OUTPUT, OUTPUTS_LEN };
	enum LightId { REC_LIGHT, MIXER_LIGHT, DROPPED_LIGHT, MIX_ONLY_LIGHT, ARM_LIGHT, LIGHTS_LEN };

	StilkLink links[4]; // what the mixer writes and this reads, for a mixer on either side
	stilk::Recorder recorder;
	stilk::Settings settings; // as the menu has them; the recorder takes a copy when asked
	bool gate = false;        // the REC jack records while it is high, where a trigger starts and stops
	bool running = false;     // a take this module began and has not asked to end
	bool takeMixOnly = false; // that take is of the mix and nothing else
	bool joined = false;      // a Blandan beside it, handing over
	bool wired = false;       // a cable in the REC jack
	float takeRate = 0.f;
	uint32_t seen[2] = {0, 0};
	dsp::SchmittTrigger recIn, stopIn;
	bool high = false;
	int lightDivider = 0;

	Stilk() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(REC_PARAM, 0.f, 1.f, 0.f, "Record", {"Off", "On"});
		getParamQuantity(REC_PARAM)->randomizeEnabled = false;
		configSwitch(MIX_ONLY_PARAM, 0.f, 1.f, 0.f, "Mix only", {"Off: a take records the strips and returns as the menu says", "On: a take records the mix and nothing else"});
		getParamQuantity(MIX_ONLY_PARAM)->randomizeEnabled = false;
		configSwitch(ARM_PARAM, 0.f, 1.f, 0.f, "Arm", {"Off: the REC jack cannot start a take", "On: the REC jack starts takes"});
		getParamQuantity(ARM_PARAM)->randomizeEnabled = false;
		configInput(REC_INPUT, "Record, while ARM is lit: a trigger starts a take and the next stops it (or, by the menu, a gate records while it is high)");
		configInput(STOP_INPUT, "Stop: a trigger ends the take, however it was begun. With a cable here a trigger at REC only starts a take, and does not end one");
		configOutput(RUNNING_OUTPUT, "Running: 10 V while a take is being recorded");
		configLight(REC_LIGHT, "Recording");
		configLight(MIXER_LIGHT, "A Blandan beside it");
		configLight(DROPPED_LIGHT, "The disk could not keep up: part of this take is silence");
		leftExpander.producerMessage = &links[0];
		leftExpander.consumerMessage = &links[1];
		rightExpander.producerMessage = &links[2];
		rightExpander.consumerMessage = &links[3];
		settings.folder = asset::user("recordings");
		recorder.set(settings);
	}

	// Gives the menu's settings to the recorder. Refused while a take runs.
	bool apply() { return !running && recorder.set(settings); }

	void end() {
		recorder.stop();
		running = false;
		params[REC_PARAM].setValue(0.f);
	}

	void onReset() override {
		end();
		gate = false;
		settings = stilk::Settings();
		settings.folder = asset::user("recordings");
		recorder.set(settings);
	}

	void onBypass(const BypassEvent& e) override { end(); }

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "folder", json_string(settings.folder.c_str()));
		json_object_set_new(root, "stems", json_integer(settings.stems));
		json_object_set_new(root, "bits", json_integer(settings.bits));
		json_object_set_new(root, "returns", json_boolean(settings.returns));
		json_object_set_new(root, "mix", json_boolean(settings.mix));
		json_object_set_new(root, "gate", json_boolean(gate));
		return root;
	}

	void dataFromJson(json_t* root) override {
		if (json_t* j = json_object_get(root, "folder"))
			if (json_is_string(j) && json_string_value(j)[0])
				settings.folder = json_string_value(j);
		if (json_t* j = json_object_get(root, "stems"))
			settings.stems = clamp((int) json_integer_value(j), 0, stilk::NUM_STEMS - 1);
		if (json_t* j = json_object_get(root, "bits")) {
			int bits = (int) json_integer_value(j);
			settings.bits = bits == 16 || bits == 32 ? bits : 24;
		}
		if (json_t* j = json_object_get(root, "returns"))
			settings.returns = json_boolean_value(j);
		if (json_t* j = json_object_get(root, "mix"))
			settings.mix = json_boolean_value(j);
		if (json_t* j = json_object_get(root, "gate"))
			gate = json_boolean_value(j);
		// A take is never under way when a patch opens: the button starts off.
		end();
		recorder.set(settings);
	}

	void process(const ProcessArgs& args) override {
		// The mixer, if there is one beside it and it is handing over: what
		// it made a sample ago.
		const StilkLink* link = NULL;
		for (int side = 0; side < 2 && !link; side++) {
			Expander& e = side ? rightExpander : leftExpander;
			if (!e.module || e.module->model != modelBlandan)
				continue;
			const StilkLink* l = (const StilkLink*) e.consumerMessage;
			if (l->count != seen[side]) {
				seen[side] = l->count;
				link = l;
			}
		}
		joined = link != NULL;

		// REC: the button, and the jacks that press it.
		const bool stopWired = inputs[STOP_INPUT].isConnected();
		if (inputs[REC_INPUT].isConnected()) {
			bool rose = recIn.process(inputs[REC_INPUT].getVoltage(), 0.1f, 1.f);
			bool now = recIn.isHigh();
			// Only while ARM is lit can the jack start a take. It can always
			// stop one, so that a take is never left running by letting ARM go.
			const bool armed = params[ARM_PARAM].getValue() > 0.5f;
			if (gate) {
				if (rose) {
					if (armed)
						params[REC_PARAM].setValue(1.f);
				}
				else if (high && !now)
					params[REC_PARAM].setValue(0.f);
			}
			else if (rose) {
				// With a cable in STOP, ending a take is left to it: a second
				// trigger here cannot cut a take short.
				if (params[REC_PARAM].getValue() > 0.5f) {
					if (!stopWired)
						params[REC_PARAM].setValue(0.f);
				}
				else if (armed)
					params[REC_PARAM].setValue(1.f);
			}
			high = now;
			wired = true;
		}
		else {
			high = false;
			wired = false;
		}
		// STOP ends a take whether armed or not, and wins over a REC that
		// comes on the same sample.
		if (stopIn.process(stopWired ? inputs[STOP_INPUT].getVoltage() : 0.f, 0.1f, 1.f))
			params[REC_PARAM].setValue(0.f);
		const bool want = params[REC_PARAM].getValue() > 0.5f;

		recorder.tick();
		if (running && !recorder.recording()) {
			// The recorder ended the take itself: the disk is full, or it
			// cannot be written to.
			running = false;
			params[REC_PARAM].setValue(0.f);
		}
		else if (want && !running) {
			if (!recorder.recording()) {
				// MIX ONLY is read as a take begins: pressed during one, it
				// is for the next.
				const bool only = params[MIX_ONLY_PARAM].getValue() > 0.5f;
				if (link && recorder.start(link->sampleRate, only)) {
					running = true;
					takeMixOnly = only;
					takeRate = link->sampleRate;
				}
				else {
					params[REC_PARAM].setValue(0.f); // nothing to record, or nowhere to put it
				}
			}
		}
		else if (!want && running) {
			end();
		}
		if (running) {
			// A take ends with the mixer taken away, or the sample rate changed.
			if (!link || link->sampleRate != takeRate)
				end();
			else
				recorder.give(link->moment);
		}
		outputs[RUNNING_OUTPUT].setVoltage(running ? 10.f : 0.f);

		if (++lightDivider >= 64) {
			lightDivider = 0;
			lights[REC_LIGHT].setBrightness(running ? 1.f : 0.f);
			lights[MIXER_LIGHT].setBrightness(joined ? 1.f : 0.f);
			lights[MIX_ONLY_LIGHT].setBrightness(params[MIX_ONLY_PARAM].getValue() > 0.5f ? 1.f : 0.f);
			lights[ARM_LIGHT].setBrightness(params[ARM_PARAM].getValue() > 0.5f ? 1.f : 0.f);
			lights[DROPPED_LIGHT].setBrightness(recorder.status().dropped > 0 ? 1.f : 0.f);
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

// Where things sit, in pixels (the panel is 120 by 380, 8 HP).
const float MIDDLE = 60.f;
const float SCREEN_X = 8.f, SCREEN_Y = 48.f, SCREEN_W = 104.f, SCREEN_H = 86.f;
const float Y_REC = 168.f, Y_ARM = 214.f, Y_MIXER = 207.f, Y_DROPPED = 221.f, Y_LOGO = 266.f, ROW_IO = 346.f;
const float X_IN = 21.f, X_STOP = 59.f, X_OUT = 97.f, X_LIGHT = 64.f, X_REC = 34.f, X_ONLY = 84.f;

std::string room(double seconds) {
	if (seconds < 60.0)
		return "<1m LEFT";
	uint64_t minutes = (uint64_t) (seconds / 60.0);
	if (minutes >= 6000)
		return string::f("%lluh LEFT", (unsigned long long) (minutes / 60));
	if (minutes >= 60)
		return string::f("%lluh %02llum LEFT", (unsigned long long) (minutes / 60), (unsigned long long) (minutes % 60));
	return string::f("%llum LEFT", (unsigned long long) minutes);
}

// The screen: whether it is recording and for how long, how many files, how
// much room the disk has, and what is wrong when something is.
struct StilkScreen : TransparentWidget {
	Stilk* module = NULL;
	double freeIdle = -1.0;
	int sinceLook = 1000;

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
		nvgStrokeColor(vg, nvgRGB(0x3a, 0x38, 0x32));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);

		// what the browser shows, with no module behind it
		std::string state = "REC", time = "00:03:12", files = "27 FILES", left = "5h 12m LEFT", kind = "48k 24 WET";
		bool red = true, filesRed = false;
		if (module) {
			stilk::Status s = module->recorder.status();
			const stilk::Settings& set = module->settings;
			const bool taking = s.state == stilk::RECORDING;
			red = taking;
			if (taking)
				state = "REC";
			else if (!module->joined)
				state = "NO MIXER";
			else if (s.state == stilk::FAILED) {
				state = s.trouble == stilk::NO_FOLDER ? "NO FOLDER" : s.trouble == stilk::DISK_FULL ? "DISK FULL" : "CAN'T WRITE";
				red = true;
			}
			else if (module->wired && module->params[Stilk::ARM_PARAM].getValue() > 0.5f) {
				state = "ARMED"; // waiting on the REC jack
				red = true;
			}
			else
				state = s.state == stilk::SAVED ? "SAVED" : "READY";
			const float rate = taking || s.state == stilk::SAVED || s.frames > 0 ? s.sampleRate : 0.f;
			time = stilk::clockTime(rate > 0.f ? (double) s.frames / rate : 0.0);
			if (s.dropped > 0) {
				files = string::f("LOST %.1fs", rate > 0.f ? (double) s.dropped / rate : 0.0);
				filesRed = true;
			}
			else {
				files = s.files == 1 ? "1 FILE" : string::f("%d FILES", s.files);
			}
			// The room on the disk: as time while a take says how fast it is
			// being used, as size otherwise. Looked at about once a second.
			if (++sinceLook >= 60) {
				sinceLook = 0;
				freeIdle = stilk::freeBytes(set.folder);
				if (freeIdle < 0.0)
					freeIdle = stilk::freeBytes(system::getDirectory(set.folder));
			}
			if (taking && s.rate > 0.0 && s.free >= 0.0)
				left = room(std::max(0.0, s.free - stilk::RESERVE_BYTES) / s.rate);
			else if (freeIdle >= 0.0)
				left = freeIdle >= 1e12 ? string::f("%.1f TB FREE", freeIdle / 1e12) : string::f("%.0f GB FREE", freeIdle / 1e9);
			else
				left = "";
			const float sr = taking ? s.sampleRate : APP->engine->getSampleRate();
			const bool only = taking ? module->takeMixOnly : module->params[Stilk::MIX_ONLY_PARAM].getValue() > 0.5f;
			kind = string::f("%.4gk %s %s", sr / 1000.f, set.bits == 32 ? "32F" : set.bits == 16 ? "16" : "24", only ? "MIX" : stilk::stemsName(set.stems));
		}

		std::shared_ptr<window::Font> mono = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
		if (mono && mono->handle >= 0) {
			nvgFontFaceId(vg, mono->handle);
			nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
			nvgTextLetterSpacing(vg, 0.6f);
			nvgFontSize(vg, 13.f);
			nvgFillColor(vg, red ? blood : bone);
			nvgText(vg, 7.f, 6.f, state.c_str(), NULL);
			nvgFillColor(vg, bone);
			nvgText(vg, 7.f, 23.f, time.c_str(), NULL);
			nvgFontSize(vg, 9.f);
			nvgTextLetterSpacing(vg, 0.4f);
			nvgFillColor(vg, filesRed ? blood : ash);
			nvgText(vg, 7.f, 44.f, files.c_str(), NULL);
			nvgFillColor(vg, ash);
			nvgText(vg, 7.f, 57.f, left.c_str(), NULL);
			nvgText(vg, 7.f, 70.f, kind.c_str(), NULL);
		}
		nvgRestore(vg);
	}
};

struct StilkLabels : TransparentWidget {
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
				const float x = MIDDLE - w / 2.f, y = Y_LOGO - h / 2.f;
				nvgBeginPath(vg);
				nvgRect(vg, x, y, w, h);
				nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, h, 0.f, logo->handle, 0.92f));
				nvgFill(vg);
			}
		}

		// The panel is too narrow for the subtitle beside the name: it goes under.
		nvgFillColor(vg, bone);
		nvgFontSize(vg, 13.f);
		nvgTextLetterSpacing(vg, 6.f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
		nvgText(vg, 14.f, 21.f, "STILK", NULL);
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, 14.f, 32.f, "STEM RECORDER", NULL);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgText(vg, X_REC + 0.75f, Y_REC - 16.f, "REC", NULL);
		nvgText(vg, X_ONLY + 0.75f, Y_REC - 16.f, "MIX ONLY", NULL);
		nvgText(vg, X_REC + 0.75f, Y_ARM - 16.f, "ARM", NULL);
		nvgText(vg, X_IN + 0.75f, ROW_IO - 17.5f, "REC", NULL);
		nvgText(vg, X_STOP + 0.75f, ROW_IO - 17.5f, "STOP", NULL);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgFillColor(vg, ash);
		nvgFontSize(vg, 5.8f);
		nvgTextLetterSpacing(vg, 1.6f);
		nvgText(vg, X_LIGHT + 8.f, Y_MIXER + 0.5f, "MIXER", NULL);
		nvgText(vg, X_LIGHT + 8.f, Y_DROPPED + 0.5f, "DROPPED", NULL);

		// The output, on its bone plate.
		nvgFillColor(vg, ink);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgText(vg, X_OUT + 0.5f, ROW_IO - 17.5f, "RUN", NULL);
		nvgRestore(vg);
	}
};

} // namespace

struct StilkWidget : ModuleWidget {
	StilkWidget(Stilk* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Stilk.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		StilkLabels* labels = new StilkLabels;
		labels->box.size = box.size;
		addChild(labels);

		StilkScreen* screen = new StilkScreen;
		screen->module = module;
		screen->box.pos = Vec(SCREEN_X, SCREEN_Y);
		screen->box.size = Vec(SCREEN_W, SCREEN_H);
		addChild(screen);

		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBloodLight<>>>>(Vec(X_REC, Y_REC), module, Stilk::REC_PARAM, Stilk::REC_LIGHT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBoneLight<>>>>(Vec(X_ONLY, Y_REC), module, Stilk::MIX_ONLY_PARAM, Stilk::MIX_ONLY_LIGHT));
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TRBloodLight<>>>>(Vec(X_REC, Y_ARM), module, Stilk::ARM_PARAM, Stilk::ARM_LIGHT));
		addChild(createLightCentered<SmallSimpleLight<TRBoneLight<>>>(Vec(X_LIGHT, Y_MIXER), module, Stilk::MIXER_LIGHT));
		addChild(createLightCentered<SmallSimpleLight<TRBloodLight<>>>(Vec(X_LIGHT, Y_DROPPED), module, Stilk::DROPPED_LIGHT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_IN, ROW_IO), module, Stilk::REC_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(X_STOP, ROW_IO), module, Stilk::STOP_INPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(X_OUT, ROW_IO), module, Stilk::RUNNING_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		Stilk* m = dynamic_cast<Stilk*>(module);
		if (!m)
			return;
		const bool busy = m->running;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel(busy ? "A take is running: these wait until it stops" : "Takes go to"));
		menu->addChild(createMenuLabel(m->settings.folder));
		menu->addChild(createMenuItem("Choose the folder", "", [=]() {
			char* chosen = osdialog_file(OSDIALOG_OPEN_DIR, system::isDirectory(m->settings.folder) ? m->settings.folder.c_str() : NULL, NULL, NULL);
			if (chosen) {
				m->settings.folder = chosen;
				std::free(chosen);
				m->apply();
			}
		}, busy));
		menu->addChild(createMenuItem("Open the folder", "", [=]() {
			system::createDirectories(m->settings.folder);
			system::openDirectory(m->settings.folder);
		}));
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel(m->params[Stilk::MIX_ONLY_PARAM].getValue() > 0.5f ? "Stems (MIX ONLY is on: none are recorded)" : "Stems"));
		static const char* const stems[stilk::NUM_STEMS] = {"Wet: each strip as it goes into the mix", "Dry: each strip as it arrives", "Both"};
		for (int i = 0; i < stilk::NUM_STEMS; i++)
			menu->addChild(createCheckMenuItem(stems[i], "", [=]() { return m->settings.stems == i; }, [=]() {
				m->settings.stems = i;
				m->apply();
			}, busy));
		menu->addChild(createCheckMenuItem("Record the two returns", "", [=]() { return m->settings.returns; }, [=]() {
			m->settings.returns = !m->settings.returns;
			m->apply();
		}, busy));
		menu->addChild(createCheckMenuItem("Record the mix", "", [=]() { return m->settings.mix; }, [=]() {
			m->settings.mix = !m->settings.mix;
			m->apply();
		}, busy));
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Bit depth (10 V is full scale)"));
		static const struct { int bits; const char* text; } depths[] = {{16, "16"}, {24, "24"}, {32, "32, floating point"}};
		for (const auto& d : depths) {
			const int bits = d.bits;
			menu->addChild(createCheckMenuItem(d.text, "", [=]() { return m->settings.bits == bits; }, [=]() {
				m->settings.bits = bits;
				m->apply();
			}, busy));
		}
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("The REC jack (it starts a take only while ARM is lit)"));
		menu->addChild(createCheckMenuItem("A trigger starts a take, the next stops it", "", [=]() { return !m->gate; }, [=]() { m->gate = false; }));
		menu->addChild(createCheckMenuItem("A gate records while it is high", "", [=]() { return m->gate; }, [=]() { m->gate = true; }));
	}

#ifdef MOVEMENTS_SELFTEST
	// As for the other modules, but with the mixer beside it: both are taken
	// off the engine and run from here, takes are made and read back, and
	// what is found is logged to stilk-selftest.log in the Rack user folder.
	bool tested = false;
	int waited = 0;
	void step() override {
		ModuleWidget::step();
		Stilk* m = dynamic_cast<Stilk*>(module);
		if (!m || tested)
			return;
		// Rack's engine finds each module's neighbours as it runs. With no
		// audio device it is idle, so do the same from the ids the rack gave.
		for (Module::Expander* e : {&m->leftExpander, &m->rightExpander})
			if (!e->module && e->moduleId >= 0)
				e->module = APP->engine->getModule(e->moduleId);
		Module* mixer = m->leftExpander.module && m->leftExpander.module->model == modelBlandan ? m->leftExpander.module : m->rightExpander.module && m->rightExpander.module->model == modelBlandan ? m->rightExpander.module : NULL;
		if (mixer)
			(m->leftExpander.module == mixer ? mixer->rightExpander : mixer->leftExpander).module = m;
		if (!mixer && ++waited < 300)
			return;
		tested = true;
		FILE* log = std::fopen(asset::user("stilk-selftest.log").c_str(), "w");
		if (!log)
			return;
		int checks = 0, failures = 0;
		auto check = [&](bool ok, const std::string& what) {
			checks++;
			if (!ok)
				failures++;
			std::fprintf(log, "%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
		};
		if (!mixer) {
			check(false, "there is no Blandan beside it to test with");
			std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
			std::fclose(log);
			return;
		}
		const bool onLeft = m->leftExpander.module == mixer;
		Module::Expander& side = onLeft ? m->leftExpander : m->rightExpander;
		APP->engine->bypassModule(mixer, true);
		APP->engine->bypassModule(m, true);
		stilkDirect = true;

		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		args.frame = 0;
		const double PI = 3.14159265358979323846;
		const std::string home = asset::user("stilk-selftest");
		system::removeRecursively(home);

		// Blandan's jacks, by number: four to a strip (left, right, VCA, CV),
		// then the desk's; its outs are the two sends and then the mix.
		auto stripIn = [](int strip, int which) { return strip * 4 + which; };
		const int RETURN_A_L = 24 * 4 + 1, OUT_L = 4, OUT_R = 5;
		auto plug = [&](Module* at, int input, float volts) {
			at->inputs[input].channels = 1;
			at->inputs[input].setVoltage(volts);
		};
		auto unplug = [&](Module* at, int input) {
			at->inputs[input].setVoltage(0.f);
			at->inputs[input].channels = 0;
		};
		auto tone = [&](int which, long i) { return (float) ((1.5 + 0.5 * which) * std::sin(2.0 * PI * (110.0 + 70.0 * which) * (double) i / 48000.0)); };
		std::vector<float> outL, outR, in0, in1l, in1r;
		long at = 0;
		bool sound = true, asEngine = false;
		// Strip 1 has one cable, strip 2 has two, and return A has one.
		auto run = [&](int samples) {
			outL.clear(), outR.clear(), in0.clear(), in1l.clear(), in1r.clear();
			for (int i = 0; i < samples; i++, at++) {
				if (sound) {
					plug(mixer, stripIn(0, 0), tone(0, at));
					plug(mixer, stripIn(1, 0), tone(1, at));
					plug(mixer, stripIn(1, 1), tone(2, at));
					plug(mixer, RETURN_A_L, tone(3, at));
				}
				in0.push_back(mixer->inputs[stripIn(0, 0)].getVoltage());
				in1l.push_back(mixer->inputs[stripIn(1, 0)].getVoltage());
				in1r.push_back(mixer->inputs[stripIn(1, 1)].getVoltage());
				mixer->process(args);
				m->process(args);
				args.frame++;
				// What Rack's engine does once every module has run a sample.
				if (asEngine && side.messageFlipRequested) {
					std::swap(side.producerMessage, side.consumerMessage);
					side.messageFlipRequested = false;
				}
				outL.push_back(mixer->outputs[OUT_L].getVoltage());
				outR.push_back(mixer->outputs[OUT_R].getVoltage());
			}
		};
		auto read = [&](const std::string& path, snaed::Sample& s) {
			std::vector<uint8_t> bytes;
			try {
				bytes = system::readFile(path);
			}
			catch (Exception& e) {
				return false;
			}
			std::string why;
			if (!snaed::decode(bytes.data(), bytes.size(), s, why))
				return false;
			for (int ch = 0; ch < s.channels; ch++)
				for (float& v : s.data[ch])
					v *= stilk::FULL_SCALE;
			return true;
		};
		auto apart = [](const std::vector<float>& a, const std::vector<float>& b) {
			if (a.size() != b.size() || a.empty())
				return 1e9;
			double worst = 0.0;
			for (size_t i = 0; i < a.size(); i++)
				worst = std::max(worst, (double) std::fabs(a[i] - b[i]));
			return worst;
		};
		auto last = [&]() {
			std::vector<std::string> takes = m->recorder.takes();
			return takes.empty() ? std::string() : takes.back();
		};
		auto names = [&](const std::string& folder) {
			std::vector<std::string> all;
			for (const std::string& path : system::getEntries(folder))
				all.push_back(system::getFilename(path));
			std::sort(all.begin(), all.end());
			return string::join(all, ", ");
		};
		auto press = [&](bool on) { m->params[Stilk::REC_PARAM].setValue(on ? 1.f : 0.f); };

		// as it starts
		for (int i = 0; i < (int) mixer->paramQuantities.size(); i++)
			mixer->params[i].setValue(mixer->paramQuantities[i]->getDefaultValue());
		m->onReset();
		check(system::getFilename(m->settings.folder) == "recordings" && m->settings.stems == stilk::WET && m->settings.bits == 24 && m->settings.returns && m->settings.mix && !m->gate,
			"a new one: wet, 24 bits, the returns and the mix recorded, into a folder called recordings");
		m->settings.folder = home;
		check(m->apply(), "a folder is chosen");
		for (int p : {(int) Stilk::REC_PARAM, (int) Stilk::MIX_ONLY_PARAM, (int) Stilk::ARM_PARAM})
			m->params[p].setValue(0.f);

		// with no mixer
		Module* const really = side.module;
		side.module = NULL;
		press(true);
		run(200);
		check(!m->running && m->params[Stilk::REC_PARAM].getValue() == 0.f && !m->joined && m->outputs[Stilk::RUNNING_OUTPUT].getVoltage() == 0.f && m->lights[Stilk::MIXER_LIGHT].getBrightness() == 0.f,
			"with no mixer beside it REC does nothing, and the button comes back up");
		side.module = really;

		// a take
		run(4800);
		check(m->joined && m->lights[Stilk::MIXER_LIGHT].getBrightness() == 1.f, onLeft ? "a Blandan on its left: joined" : "a Blandan on its right: joined");
		press(true);
		const int N = 24000;
		run(N);
		const std::vector<float> heardL = outL, heardR = outR;
		stilk::Status during = m->recorder.status();
		check(m->running && during.state == stilk::RECORDING && during.frames == (uint64_t) N && m->outputs[Stilk::RUNNING_OUTPUT].getVoltage() == 10.f && m->lights[Stilk::REC_LIGHT].getBrightness() == 1.f,
			"REC: a take runs, RUNNING is high and the light is on");
		check(!m->apply(), "its settings wait while it runs");
		press(false);
		run(10);
		m->recorder.wait();
		stilk::Status after = m->recorder.status();
		std::string take = last();
		check(!m->running && after.state == stilk::SAVED && after.files == 4 && after.dropped == 0 && m->outputs[Stilk::RUNNING_OUTPUT].getVoltage() == 0.f, "REC again: saved, four files, nothing lost");
		check(names(take) == "mix.wav, return A.wav, strip 01.wav, strip 02.wav, take.txt", "the two strips in use, the return in use and the mix (" + names(take) + ")");
		snaed::Sample mix, one, two, back;
		bool all = read(take + "/mix.wav", mix) && read(take + "/strip 01.wav", one) && read(take + "/strip 02.wav", two) && read(take + "/return A.wav", back);
		all = all && mix.frames == (size_t) N && one.frames == (size_t) N && two.frames == (size_t) N && back.frames == (size_t) N && mix.channels == 2 && one.channels == 2;
		check(all && mix.sampleRate == 48000.f, "every file is as long as the take, to the sample");
		if (all) {
			check(apart(mix.data[0], heardL) < 2e-6 && apart(mix.data[1], heardR) < 2e-6, string::f("the mix file is what came out of OUT L and OUT R (out by %.7f V at most)", std::max(apart(mix.data[0], heardL), apart(mix.data[1], heardR))));
			double worst = 0.0, loud = 0.0;
			for (int ch = 0; ch < 2; ch++) {
				for (int i = 0; i < N; i++) {
					worst = std::max(worst, (double) std::fabs(one.data[ch][i] + two.data[ch][i] + back.data[ch][i] - mix.data[ch][i]));
					loud = std::max(loud, (double) std::fabs(mix.data[ch][i]));
				}
			}
			check(worst < 2e-5 && loud > 2.0, string::f("the strips and the return add up to the mix (out by %.7f V at most, in a mix as loud as %.1f V)", worst, loud));
			check(apart(two.data[0], two.data[1]) > 0.5 && apart(one.data[0], one.data[1]) < 1e-6, "the strip with two cables is two-sided, the one with a single cable is in the middle");
		}

		// The same by the road Rack's engine takes: the mixer writes, the
		// engine swaps, and the recorder reads it a sample later.
		stilkDirect = false;
		asEngine = true;
		run(200);
		press(true);
		run(N);
		const std::vector<float> lateL = outL, lateR = outR;
		press(false);
		run(10);
		m->recorder.wait();
		take = last();
		double late = 1e9;
		if (read(take + "/mix.wav", mix) && mix.frames == (size_t) N) {
			late = 0.0;
			for (int i = 1; i < N; i++)
				late = std::max(late, (double) std::max(std::fabs(mix.data[0][i] - lateL[i - 1]), std::fabs(mix.data[1][i] - lateR[i - 1])));
		}
		check(m->recorder.status().state == stilk::SAVED && m->recorder.status().frames == (uint64_t) N && late < 2e-6, string::f("handed over as Rack's engine does it: the same take, one sample later (out by %.7f V at most)", late));
		asEngine = false;
		stilkDirect = true;
		run(200);

		// the mix and nothing else
		m->params[Stilk::MIX_ONLY_PARAM].setValue(1.f);
		press(true);
		run(4800);
		std::vector<float> onlyL2 = outL, onlyR2 = outR;
		auto onlyOut = [&](const std::vector<float>& l, const std::vector<float>& r) {
			onlyL2.insert(onlyL2.end(), l.begin(), l.end());
			onlyR2.insert(onlyR2.end(), r.begin(), r.end());
		};
		m->recorder.wait();
		const bool said = m->takeMixOnly && m->recorder.status().files == 1 && m->lights[Stilk::MIX_ONLY_LIGHT].getBrightness() == 1.f;
		m->params[Stilk::MIX_ONLY_PARAM].setValue(0.f); // let go during the take: this take stays as it began
		run(4800);
		onlyOut(outL, outR);
		press(false);
		run(10);
		m->recorder.wait();
		take = last();
		check(said && names(take) == "mix.wav, take.txt" && read(take + "/mix.wav", mix) && mix.frames == 9600 && apart(mix.data[0], onlyL2) < 2e-6 && apart(mix.data[1], onlyR2) < 2e-6,
			"MIX ONLY: the take is the mix file and nothing else, though two strips and a return are patched (" + names(take) + ")");
		press(true);
		run(1000);
		press(false);
		run(10);
		m->recorder.wait();
		check(m->recorder.status().files == 4 && !m->takeMixOnly, "MIX ONLY off again: the next take has its stems");

		// dry, in floating point
		m->settings.stems = stilk::DRY;
		m->settings.bits = 32;
		check(m->apply(), "stopped, the settings can be changed: dry, 32-bit");
		press(true);
		run(4800);
		const std::vector<float> gave0 = in0, gave1l = in1l, gave1r = in1r;
		press(false);
		run(10);
		m->recorder.wait();
		take = last();
		check(names(take) == "mix.wav, return A dry.wav, strip 01 dry.wav, strip 02 dry.wav, take.txt", "dry: the files say so (" + names(take) + ")");
		snaed::Sample dry1, dry2;
		bool both = read(take + "/strip 01 dry.wav", dry1) && read(take + "/strip 02 dry.wav", dry2);
		check(both && dry1.channels == 1 && dry2.channels == 2 && apart(dry1.data[0], gave0) < 1e-6 && apart(dry2.data[0], gave1l) < 1e-6 && apart(dry2.data[1], gave1r) < 1e-6,
			"each is what came in at its jacks, one channel for one cable and two for two");

		// both, without the returns or the mix, and with a strip muted
		m->settings.stems = stilk::BOTH;
		m->settings.returns = m->settings.mix = false;
		m->apply();
		mixer->params[0 * 12 + 10].setValue(1.f); // strip 1's MUTE
		run(4800);
		press(true);
		run(4800);
		const std::vector<float> muted0 = in0;
		press(false);
		run(10);
		m->recorder.wait();
		take = last();
		snaed::Sample wet1;
		bool have = read(take + "/strip 01.wav", wet1) && read(take + "/strip 01 dry.wav", dry1);
		float most = 0.f;
		if (have)
			for (float v : wet1.data[0])
				most = std::max(most, std::fabs(v));
		check(names(take) == "strip 01 dry.wav, strip 01.wav, strip 02 dry.wav, strip 02.wav, take.txt", "both, with the returns and the mix left out (" + names(take) + ")");
		check(have && most == 0.f && apart(dry1.data[0], muted0) < 1e-6, mixer->paramQuantities[10]->name + " on: the strip's wet file is silence, its dry file still what came in");
		mixer->params[10].setValue(0.f);
		m->settings = stilk::Settings();
		m->settings.folder = home;
		m->apply();

		// the REC jack, which starts nothing until ARM is lit (every take
		// before this was begun by the button, with ARM off)
		auto trigger = [&]() {
			plug(m, Stilk::REC_INPUT, 10.f);
			run(100);
			plug(m, Stilk::REC_INPUT, 0.f);
		};
		const size_t before = m->recorder.takes().size();
		run(100);
		plug(m, Stilk::REC_INPUT, 0.f);
		run(10);
		trigger();
		run(500);
		check(!m->running && m->params[Stilk::REC_PARAM].getValue() == 0.f && m->lights[Stilk::ARM_LIGHT].getBrightness() == 0.f && m->recorder.takes().size() == before,
			"not armed: a trigger at REC starts nothing");
		m->params[Stilk::ARM_PARAM].setValue(1.f);
		run(500);
		check(!m->running && m->wired && m->lights[Stilk::ARM_LIGHT].getBrightness() == 1.f, "ARM pressed: lit, and waiting for the next trigger");
		trigger();
		run(2000);
		bool began = m->running && m->params[Stilk::REC_PARAM].getValue() == 1.f;
		m->params[Stilk::ARM_PARAM].setValue(0.f); // let go during the take
		trigger();
		run(10);
		m->recorder.wait();
		check(began && !m->running && m->params[Stilk::REC_PARAM].getValue() == 0.f && m->recorder.status().frames == 2100, "armed, a trigger starts a take; the next stops it, though ARM was let go meanwhile");
		trigger();
		run(500);
		check(!m->running && m->recorder.takes().size() == before + 1, "and the one after that, not armed, starts nothing");
		m->gate = true;
		plug(m, Stilk::REC_INPUT, 10.f);
		run(500);
		bool held = !m->running;
		m->params[Stilk::ARM_PARAM].setValue(1.f); // armed with the gate already high: not until it next rises
		run(500);
		held = held && !m->running;
		plug(m, Stilk::REC_INPUT, 0.f);
		run(10);
		check(held, "as a gate, not armed: nothing; and armed while the gate is high, nothing until it next rises");
		plug(m, Stilk::REC_INPUT, 10.f);
		run(3000);
		began = m->running;
		plug(m, Stilk::REC_INPUT, 0.f);
		run(10);
		m->recorder.wait();
		check(began && !m->running && m->recorder.status().frames == 3000 && m->recorder.status().state == stilk::SAVED, "as a gate, it records while the gate is high");
		m->gate = false;
		m->params[Stilk::ARM_PARAM].setValue(0.f);

		// the STOP jack
		auto stop = [&]() {
			plug(m, Stilk::STOP_INPUT, 10.f);
			run(100);
			plug(m, Stilk::STOP_INPUT, 0.f);
		};
		plug(m, Stilk::STOP_INPUT, 0.f);
		run(10);
		const size_t sofar = m->recorder.takes().size();
		stop();
		run(100);
		check(!m->running && m->recorder.takes().size() == sofar, "a trigger at STOP with nothing running does nothing");
		press(true);
		run(2000);
		stop();
		run(10);
		m->recorder.wait();
		check(!m->running && m->params[Stilk::REC_PARAM].getValue() == 0.f && m->recorder.status().frames == 2000 && m->recorder.status().state == stilk::SAVED, "a trigger at STOP ends a take begun by the button, on that sample");
		m->params[Stilk::ARM_PARAM].setValue(1.f);
		trigger();
		run(1000);
		trigger(); // REC again, with a cable in STOP: the take goes on
		run(1000);
		const bool still = m->running;
		m->params[Stilk::ARM_PARAM].setValue(0.f);
		stop();
		run(10);
		m->recorder.wait();
		check(still && !m->running && m->recorder.status().frames == 2200, "with a cable in STOP a second trigger at REC does not end the take; STOP does, armed or not");
		m->gate = true;
		m->params[Stilk::ARM_PARAM].setValue(1.f);
		plug(m, Stilk::REC_INPUT, 10.f);
		run(1000);
		began = m->running;
		stop();
		run(500);
		m->recorder.wait();
		check(began && !m->running && m->recorder.status().frames == 1000, "as a gate: STOP ends the take while the gate is still high, and nothing starts until it next rises");
		plug(m, Stilk::REC_INPUT, 0.f);
		run(10);
		m->gate = false;
		m->params[Stilk::ARM_PARAM].setValue(0.f);
		unplug(m, Stilk::STOP_INPUT);
		unplug(m, Stilk::REC_INPUT);

		// a take that has to end by itself
		press(true);
		run(3000);
		args.sampleRate = 44100.f;
		args.sampleTime = 1.f / 44100.f;
		run(10);
		m->recorder.wait();
		check(!m->running && m->params[Stilk::REC_PARAM].getValue() == 0.f && m->recorder.status().state == stilk::SAVED && m->recorder.status().frames == 3000, "the sample rate changed during a take: the take is closed");
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		run(100);
		press(true);
		run(3000);
		side.module = NULL;
		run(10);
		m->recorder.wait();
		take = last();
		check(!m->running && m->params[Stilk::REC_PARAM].getValue() == 0.f && m->recorder.status().state == stilk::SAVED && read(take + "/mix.wav", mix) && mix.frames == 3000, "the mixer taken away during a take: the take is closed, whole");
		side.module = really;
		run(100);
		press(true);
		run(1000);
		m->onBypass(Module::BypassEvent());
		m->recorder.wait();
		check(!m->running && m->recorder.status().state == stilk::SAVED && m->recorder.status().frames == 1000, "the recorder bypassed during a take: the take is closed");

		// nowhere to put it
		m->settings.folder = "";
		m->apply();
		run(100);
		press(true);
		run(100);
		check(!m->running && m->params[Stilk::REC_PARAM].getValue() == 0.f && m->recorder.status().trouble == stilk::NO_FOLDER, "with no folder it will not start, and says why");

		// the patch
		m->settings.folder = home;
		m->settings.stems = stilk::BOTH;
		m->settings.bits = 16;
		m->settings.mix = false;
		m->gate = true;
		m->apply();
		json_t* saved = m->dataToJson();
		m->onReset();
		m->dataFromJson(saved);
		json_decref(saved);
		check(m->settings.folder == home && m->settings.stems == stilk::BOTH && m->settings.bits == 16 && !m->settings.mix && m->settings.returns && m->gate && m->recorder.settings().bits == 16,
			"the patch keeps the folder and the settings");

		// Put everything back as it was found.
		sound = false;
		for (int i : {stripIn(0, 0), stripIn(1, 0), stripIn(1, 1), RETURN_A_L})
			unplug(mixer, i);
		m->onReset();
		run(100);
		system::removeRecursively(home);
		stilkDirect = false;
		APP->engine->bypassModule(mixer, false);
		APP->engine->bypassModule(m, false);
		std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
		std::fclose(log);
	}
#endif
};

Model* modelStilk = createModel<Stilk, StilkWidget>("Stilk");
