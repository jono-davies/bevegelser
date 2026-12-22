// Movements — panel, components and the module's own context menu.
#include "MenuHelpers.hpp"
#include "Movements.hpp"
#include "TimelineDisplay.hpp"
#include "core/DefaultSong.hpp"
#include "core/SongJson.hpp"

using namespace mv;

namespace {

// Lane LED: bone white shows the level, blood red flashes on a trigger.
template <typename TBase = GrayModuleLightWidget>
struct TLaneLight : TBase {
	TLaneLight() {
		this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2));
		this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26));
	}
};
typedef TLaneLight<> LaneLight;

template <typename TBase = GrayModuleLightWidget>
struct TBloodLight : TBase {
	TBloodLight() {
		this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26));
	}
};
typedef TBloodLight<> BloodLight;

// Panel lettering, drawn in code so the panel SVG needs no text.
struct PanelLabels : TransparentWidget {
	void label(NVGcontext* vg, float x, float y, const char* text) {
		nvgText(vg, x, y, text, NULL);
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

		// Brand mark, top right above the lane outputs.
		std::shared_ptr<window::Image> logo = APP->window->loadImage(asset::plugin(pluginInstance, "res/raskeld-logo.png"));
		if (logo && logo->handle >= 0) {
			int iw = 0, ih = 0;
			nvgImageSize(vg, logo->handle, &iw, &ih);
			if (iw > 0 && ih > 0) {
				const float w = 40.f;
				const float h = w * ih / iw;
				const float x = 536.f - w / 2.f;
				const float y = 52.f - h / 2.f;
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
		float end = nvgText(vg, 16.f, 21.f, "BEVEGELSER", NULL);

		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 8.f, 21.f, "ARRANGEMENT AUTOMATION", NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, 556.f, 21.f, "RASKELD MODULAR", NULL);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		label(vg, 536.5f, 76.f, "OUT");
		static const struct { float x; const char* text; } row[] = {
			{30.f, "CLOCK"}, {64.f, "RESET"}, {98.f, "RUN"}, {132.f, "CUE"},
			{176.f, "RUN"}, {204.f, "RST"}, {232.f, "LOOP"}, {274.f, "PART"}, {316.f, "ZOOM"}};
		for (size_t i = 0; i < sizeof(row) / sizeof(row[0]); i++)
			label(vg, row[i].x + 0.8f, 328.5f, row[i].text);
		// the outputs' names are on their bone plate, in ink
		static const struct { float x; const char* text; } outs[] = {
			{362.f, "BAR"}, {396.f, "PART"}, {430.f, "END"}, {464.f, "INDEX"}, {498.f, "PHASE"}, {532.f, "POLY"}};
		nvgFillColor(vg, nvgRGB(0x0b, 0x0b, 0x0b));
		nvgTextLetterSpacing(vg, 1.f);
		for (size_t i = 0; i < sizeof(outs) / sizeof(outs[0]); i++)
			label(vg, outs[i].x + 0.5f, 328.5f, outs[i].text);
		nvgFillColor(vg, bone);

		// Arrows beside the two PART buttons
		nvgBeginPath(vg);
		nvgMoveTo(vg, 247.5f, 346.f);
		nvgLineTo(vg, 251.f, 343.5f);
		nvgLineTo(vg, 251.f, 348.5f);
		nvgClosePath(vg);
		nvgMoveTo(vg, 300.5f, 346.f);
		nvgLineTo(vg, 297.f, 343.5f);
		nvgLineTo(vg, 297.f, 348.5f);
		nvgClosePath(vg);
		nvgFill(vg);
		nvgRestore(vg);
	}
};

} // namespace

#ifdef MOVEMENTS_SELFTEST
void movementsSelfTestStep(Movements* module, TimelineDisplay* display);
#endif

struct MovementsWidget : ModuleWidget {
	TimelineDisplay* display = NULL;

#ifdef MOVEMENTS_SELFTEST
	void step() override {
		ModuleWidget::step();
		movementsSelfTestStep(dynamic_cast<Movements*>(module), display);
	}
#endif

	MovementsWidget(Movements* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Movements.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		addChild(new PanelLabels);

		display = new TimelineDisplay;
		display->module = module;
		display->box.pos = Vec(14.f, 36.f);
		addChild(display);

		// Lane outputs, each level with its lane in the display.
		for (int i = 0; i < PANEL_LANES; i++) {
			float y = 99.5f + 27.f * i;
			addChild(createLightCentered<SmallLight<LaneLight>>(Vec(504.f, y), module, Movements::LANE_LIGHT + i * 2));
			addOutput(createOutputCentered<PJ301MPort>(Vec(536.f, y), module, Movements::LANE_OUTPUT + i));
		}

		const float rowY = 346.f;
		addInput(createInputCentered<PJ301MPort>(Vec(30.f, rowY), module, Movements::CLOCK_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(64.f, rowY), module, Movements::RESET_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(98.f, rowY), module, Movements::RUN_INPUT));
		addInput(createInputCentered<PJ301MPort>(Vec(132.f, rowY), module, Movements::CUE_INPUT));

		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<BloodLight>>>(Vec(176.f, rowY), module, Movements::RUN_PARAM, Movements::RUN_LIGHT));
		addParam(createParamCentered<VCVButton>(Vec(204.f, rowY), module, Movements::RESET_PARAM));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<BloodLight>>>(Vec(232.f, rowY), module, Movements::LOOP_PARAM, Movements::LOOP_LIGHT));
		addParam(createParamCentered<VCVButton>(Vec(263.f, rowY), module, Movements::PREV_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(285.f, rowY), module, Movements::NEXT_PARAM));
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<BloodLight>>>(Vec(316.f, rowY), module, Movements::VIEW_PARAM, Movements::VIEW_LIGHT));

		addOutput(createOutputCentered<PJ301MPort>(Vec(362.f, rowY), module, Movements::BAR_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(396.f, rowY), module, Movements::PART_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(430.f, rowY), module, Movements::END_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(464.f, rowY), module, Movements::INDEX_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(498.f, rowY), module, Movements::PHASE_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(532.f, rowY), module, Movements::POLY_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		Movements* module = dynamic_cast<Movements*>(this->module);
		if (!module)
			return;

		// Changes to the song go through here so they can be undone.
		auto editSong = [=](const std::string& name, std::function<void(Song&)> fn) {
			Song before = module->song;
			fn(module->song);
			module->pushHistory(name, before);
			module->songChanged();
		};

		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Timing"));

		menu->addChild(createSubmenuItem("Clock resolution", string::f("%d PPQN", module->song.ppqn), [=](Menu* m) {
			m->addChild(createMenuLabel("Clock pulses per quarter note"));
			static const int options[] = {1, 2, 4, 8, 12, 24, 48, 96};
			for (size_t i = 0; i < sizeof(options) / sizeof(options[0]); i++) {
				int n = options[i];
				std::string note = n == 1 ? "quarter notes" : (n == 4 ? "16th notes" : (n == 24 ? "MIDI clock" : ""));
				m->addChild(createCheckMenuItem(string::f("%d", n), note,
					[=]() { return module->song.ppqn == n; },
					[=]() { editSong("change clock resolution", [=](Song& s) { s.ppqn = n; }); }));
			}
		}));

		menu->addChild(createSubmenuItem("Time signature", string::f("%d/%d", module->song.beatsPerBar, module->song.beatUnit), [=](Menu* m) {
			m->addChild(createMenuLabel("Beats per bar"));
			for (int n = 1; n <= 16; n++) {
				m->addChild(createCheckMenuItem(string::f("%d", n), "",
					[=]() { return module->song.beatsPerBar == n; },
					[=]() { editSong("change time signature", [=](Song& s) { s.beatsPerBar = n; }); }));
			}
			m->addChild(new MenuSeparator);
			m->addChild(createMenuLabel("Beat unit"));
			for (int u = 4; u <= 8; u += 4) {
				m->addChild(createCheckMenuItem(u == 4 ? "Quarter note (x/4)" : "Eighth note (x/8)", "",
					[=]() { return module->song.beatUnit == u; },
					[=]() { editSong("change time signature", [=](Song& s) { s.beatUnit = u; }); }));
			}
		}));

		menu->addChild(createSubmenuItem("Internal tempo", string::f("%g BPM", module->settings.internalBpm), [=](Menu* m) {
			m->addChild(createMenuLabel("Used when CLOCK is not patched"));
			static const float options[] = {60.f, 80.f, 90.f, 100.f, 110.f, 120.f, 128.f, 140.f, 160.f, 174.f};
			for (size_t i = 0; i < sizeof(options) / sizeof(options[0]); i++) {
				float bpm = options[i];
				m->addChild(createCheckMenuItem(string::f("%g", bpm), "",
					[=]() { return module->settings.internalBpm == bpm; },
					[=]() { module->settings.internalBpm = bpm; module->settingsChanged(); }));
			}
			m->addChild(new MenuSeparator);
			m->addChild(createMenuLabel("BPM (20-300), then Enter"));
			addMenuTextField(m, string::f("%g", module->settings.internalBpm), [=](std::string text) {
				float bpm;
				if (parseFloat(text, bpm)) {
					module->settings.internalBpm = clamp(bpm, 20.f, 300.f);
					module->settingsChanged();
				}
			});
		}));

		menu->addChild(createIndexSubmenuItem("At the end of the song", {"Stop", "Loop the song", "Loop the last section"},
			[=]() { return (size_t) module->song.endMode; },
			[=](size_t i) { editSong("change end behaviour", [=](Song& s) { s.endMode = (EndMode) i; }); }));

		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Inputs and outputs"));

		menu->addChild(createIndexSubmenuItem("RUN input", {"Automatic (start pulse, start/stop pulses or run gate)", "Trigger toggles run", "Gate: runs while high", "Start pulse: always starts"},
			[=]() { return (size_t) module->runMode; },
			[=](size_t i) { module->setRunMode((int) i); }));
		menu->addChild(createIndexSubmenuItem("CUE input", {"Trigger cues the next section", "0-10 V selects a section"},
			[=]() { return (size_t) (module->cueAddress ? 1 : 0); },
			[=](size_t i) { module->setCueAddress(i == 1); }));
		menu->addChild(createIndexSubmenuItem("Cued section starts", {"When the current part finishes", "At the next bar", "Immediately"},
			[=]() { return (size_t) module->settings.cueBoundary; },
			[=](size_t i) { module->settings.cueBoundary = (CueBoundary) i; module->settingsChanged(); }));
		menu->addChild(createIndexSubmenuItem("Outputs when stopped", {"Hold", "Go to 0 V"},
			[=]() { return (size_t) (module->settings.restWhenStopped ? 1 : 0); },
			[=](size_t i) { module->settings.restWhenStopped = i == 1; module->settingsChanged(); }));
		menu->addChild(createIndexSubmenuItem("Trigger length", {"1 ms", "5 ms", "10 ms"},
			[=]() { return (size_t) (module->settings.triggerSeconds < 0.003f ? 0 : (module->settings.triggerSeconds < 0.008f ? 1 : 2)); },
			[=](size_t i) {
				static const float lengths[] = {0.001f, 0.005f, 0.01f};
				module->settings.triggerSeconds = lengths[i];
				module->settingsChanged();
			}));

		auto setting = [=](const std::string& label, bool EngineSettings::* field) {
			return createCheckMenuItem(label, "",
				[=]() { return module->settings.*field; },
				[=]() { module->settings.*field = !(module->settings.*field); module->settingsChanged(); });
		};
		menu->addChild(setting("PART fires on section changes only", &EngineSettings::partTrigOnChangeOnly));
		menu->addChild(setting("INDEX: 1 V per part (not 1/12 V)", &EngineSettings::indexVoltPerPart));
		menu->addChild(setting("PHASE spans the whole song", &EngineSettings::phaseWholeSong));

		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Editing"));

		menu->addChild(createBoolPtrMenuItem("Follow the playhead when zoomed in", "", &module->follow));

		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Song"));

		menu->addChild(createMenuItem("New blank song", "", [=]() {
			editSong("new song", [](Song& s) {
				Song fresh = makeDefaultSong();
				fresh.ppqn = s.ppqn;
				s = fresh;
			});
		}));
		menu->addChild(createMenuItem("Load the example song", "", [=]() {
			editSong("load example song", [](Song& s) { s = makeExampleSong(); });
		}));
		menu->addChild(createMenuItem("Copy song to clipboard", "", [=]() {
			json_t* j = songToJson(module->song);
			char* text = json_dumps(j, JSON_INDENT(1));
			if (text) {
				glfwSetClipboardString(APP->window->win, text);
				std::free(text);
			}
			json_decref(j);
		}));
		menu->addChild(createMenuItem("Paste song from clipboard", "", [=]() {
			const char* text = glfwGetClipboardString(APP->window->win);
			if (!text)
				return;
			json_error_t err;
			json_t* j = json_loads(text, 0, &err);
			if (!j)
				return;
			Song loaded;
			// Only accept something that looks like a song.
			if (json_is_array(json_object_get(j, "parts")) && songFromJson(j, loaded) && (normaliseSong(loaded), true))
				editSong("paste song", [=](Song& s) { s = loaded; });
			json_decref(j);
		}));
	}
};

Model* modelMovements = createModel<Movements, MovementsWidget>("Bevegelser");
