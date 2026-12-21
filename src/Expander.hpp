// Movements expander: eight more lanes for a Movements module on its left.
// It holds no song of its own. The main module plays every lane and sends this
// module's eight values across each sample; the display edits the main module's song.
#pragma once
#include "plugin.hpp"
#include "core/Song.hpp"

struct Movements;

// What the main module sends each expander, every sample.
struct ExpanderMessage {
	float lane[mv::PANEL_LANES] = {};  // volts
	float level[mv::PANEL_LANES] = {}; // 0..1 within the lane's range, for the light
	bool trig[mv::PANEL_LANES] = {};   // a trigger fired this sample
};

struct MovementsExpander : Module {
	enum ParamId { PARAMS_LEN };
	enum InputId { INPUTS_LEN };
	enum OutputId {
		ENUMS(LANE_OUTPUT, mv::PANEL_LANES),
		POLY_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		ENUMS(LANE_LIGHT, mv::PANEL_LANES * 2), // per lane: level (bone), trigger flash (red)
		LINK_LIGHT,
		LIGHTS_LEN
	};

	MovementsExpander();
	void process(const ProcessArgs& args) override;

	// The Movements module this expander is chained to, and this expander's
	// place in the chain (1 = touching the main module). NULL if there is none;
	// `position` is still set if the chain is just too long.
	Movements* findMain(int* position = NULL) const;

private:
	ExpanderMessage messages[2];
	float trigFlash[mv::PANEL_LANES] = {};
	dsp::ClockDivider lightDivider;
};
