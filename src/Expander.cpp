#include "Expander.hpp"
#include "Movements.hpp"
#include "TimelineDisplay.hpp"

using namespace mv;

MovementsExpander::MovementsExpander() {
	config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
	for (int i = 0; i < PANEL_LANES; i++)
		configOutput(LANE_OUTPUT + i, string::f("Lane %d", PANEL_LANES + i + 1));
	configOutput(POLY_OUTPUT, "These 8 lanes (polyphonic)");
	configLight(LINK_LIGHT, "Linked to Bevegelser");
	leftExpander.producerMessage = &messages[0];
	leftExpander.consumerMessage = &messages[1];
	lightDivider.setDivision(32);
}

Movements* MovementsExpander::findMain(int* position) const {
	int n = 1;
	const Module* m = leftExpander.module;
	while (m && m->model == modelMovementsExpander && n <= MAX_EXPANDERS) {
		m = m->leftExpander.module;
		n++;
	}
	if (position)
		*position = n;
	if (!m || m->model != modelMovements || n > MAX_EXPANDERS)
		return NULL;
	return static_cast<Movements*>(const_cast<Module*>(m));
}

void MovementsExpander::process(const ProcessArgs& args) {
	bool linked = findMain() != NULL;
	const ExpanderMessage* msg = (const ExpanderMessage*) leftExpander.consumerMessage;

	outputs[POLY_OUTPUT].setChannels(PANEL_LANES);
	for (int i = 0; i < PANEL_LANES; i++) {
		float v = (linked && msg) ? msg->lane[i] : 0.f;
		outputs[LANE_OUTPUT + i].setVoltage(v);
		outputs[POLY_OUTPUT].setVoltage(v, i);
		if (linked && msg && msg->trig[i])
			trigFlash[i] = 0.05f;
	}

	if (lightDivider.process()) {
		float dt = args.sampleTime * lightDivider.getDivision();
		for (int i = 0; i < PANEL_LANES; i++) {
			float flash = 0.f;
			if (trigFlash[i] > 0.f) {
				trigFlash[i] -= dt;
				flash = linked ? 1.f : 0.f;
			}
			lights[LANE_LIGHT + i * 2].setBrightness((linked && msg) ? msg->level[i] : 0.f);
			lights[LANE_LIGHT + i * 2 + 1].setBrightness(flash);
		}
		lights[LINK_LIGHT].setBrightness(linked ? 1.f : 0.f);
	}
}

// ---------------------------------------------------------------- widget

namespace {

template <typename TBase = GrayModuleLightWidget>
struct TXLaneLight : TBase {
	TXLaneLight() {
		this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2));
		this->addBaseColor(nvgRGB(0xe0, 0x1c, 0x26));
	}
};

template <typename TBase = GrayModuleLightWidget>
struct TXBoneLight : TBase {
	TXBoneLight() {
		this->addBaseColor(nvgRGB(0xf2, 0xee, 0xe2));
	}
};

struct ExpanderLabels : TransparentWidget {
	int* position = NULL; // 0 when not linked
	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (!font || font->handle < 0)
			return;
		nvgSave(vg);
		nvgFontFaceId(vg, font->handle);
		const NVGcolor bone = nvgRGB(0xd8, 0xd3, 0xc6);
		const NVGcolor ash = nvgRGB(0x7a, 0x76, 0x6c);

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

		int pos = position ? *position : 1;
		std::string sub = "EXPANDER";
		if (pos >= 1 && pos <= MAX_EXPANDERS)
			sub += string::f("   LANES %d-%d", PANEL_LANES * pos + 1, PANEL_LANES * (pos + 1));
		nvgFontSize(vg, 6.2f);
		nvgTextLetterSpacing(vg, 2.2f);
		nvgFillColor(vg, ash);
		nvgText(vg, end + 8.f, 21.f, sub.c_str(), NULL);
		nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_BASELINE);
		nvgText(vg, 556.f, 21.f, "RASKELD MODULAR", NULL);

		nvgFillColor(vg, bone);
		nvgFontSize(vg, 6.4f);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BASELINE);
		nvgText(vg, 536.5f, 76.f, "OUT", NULL);
		nvgFillColor(vg, nvgRGB(0x0b, 0x0b, 0x0b));
		nvgTextLetterSpacing(vg, 1.f);
		nvgText(vg, 532.5f, 328.5f, "POLY", NULL); // on its bone plate, in ink
		nvgFillColor(vg, bone);
		nvgTextLetterSpacing(vg, 1.5f);
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		nvgText(vg, 40.f, 346.5f, "LINK", NULL);
		nvgRestore(vg);
	}
};

} // namespace

#ifdef MOVEMENTS_SELFTEST
TimelineDisplay* movementsExpanderDisplay(ModuleWidget* w);
#endif

struct MovementsExpanderWidget : ModuleWidget {
	TimelineDisplay* display = NULL;
	int position = 1;      // place in the chain, for the lettering
	int namedFor = -1;     // position the output names were last set for

	MovementsExpanderWidget(MovementsExpander* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Expander.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		ExpanderLabels* labels = new ExpanderLabels;
		labels->position = &position;
		addChild(labels);

		display = new TimelineDisplay;
		display->module = NULL;
		display->laneOffset = PANEL_LANES;
		display->box.pos = Vec(14.f, 36.f);
		addChild(display);

		for (int i = 0; i < PANEL_LANES; i++) {
			float y = 99.5f + 27.f * i;
			addChild(createLightCentered<SmallLight<TXLaneLight<>>>(Vec(504.f, y), module, MovementsExpander::LANE_LIGHT + i * 2));
			addOutput(createOutputCentered<PJ301MPort>(Vec(536.f, y), module, MovementsExpander::LANE_OUTPUT + i));
		}
		addChild(createLightCentered<SmallLight<TXBoneLight<>>>(Vec(30.f, 346.f), module, MovementsExpander::LINK_LIGHT));
		addOutput(createOutputCentered<PJ301MPort>(Vec(532.f, 346.f), module, MovementsExpander::POLY_OUTPUT));
	}

	void step() override {
		MovementsExpander* x = dynamic_cast<MovementsExpander*>(module);
		if (x) {
			int pos = 1;
			Movements* main = x->findMain(&pos);
			position = main ? pos : (pos > MAX_EXPANDERS ? pos : 0);
			if (main) {
				display->notice.clear();
				display->setSource(main, PANEL_LANES * pos);
			}
			else {
				display->setSource(NULL, PANEL_LANES);
				display->notice = pos > MAX_EXPANDERS
					? "Bevegelser takes up to three expanders"
					: "Place this touching the right-hand side of Bevegelser";
			}
			// Name the jacks after the lanes they carry.
			int named = main ? pos : 1;
			if (named != namedFor) {
				namedFor = named;
				for (int i = 0; i < PANEL_LANES; i++) {
					if (i < (int) x->outputInfos.size() && x->outputInfos[i])
						x->outputInfos[i]->name = string::f("Lane %d", PANEL_LANES * named + i + 1);
				}
			}
		}
		ModuleWidget::step();
	}
};

#ifdef MOVEMENTS_SELFTEST
TimelineDisplay* movementsExpanderDisplay(ModuleWidget* w) {
	MovementsExpanderWidget* x = dynamic_cast<MovementsExpanderWidget*>(w);
	return x ? x->display : NULL;
}
#endif

Model* modelMovementsExpander = createModel<MovementsExpander, MovementsExpanderWidget>("BevegelserExpander");
