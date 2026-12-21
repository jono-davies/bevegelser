// Movements — the Rack module. Owns the editable song (UI thread) and the
// playback engine (audio thread), and passes changes between them.
#pragma once
#include <atomic>
#include <mutex>
#include "plugin.hpp"
#include "core/Compiled.hpp"
#include "core/Engine.hpp"
#include "core/Song.hpp"

struct Movements : Module {
	enum ParamId {
		RUN_PARAM,
		RESET_PARAM,
		LOOP_PARAM,
		PREV_PARAM,
		NEXT_PARAM,
		VIEW_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		CLOCK_INPUT,
		RESET_INPUT,
		RUN_INPUT,
		CUE_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		ENUMS(LANE_OUTPUT, mv::PANEL_LANES),
		BAR_OUTPUT,
		PART_OUTPUT,
		END_OUTPUT,
		INDEX_OUTPUT,
		PHASE_OUTPUT,
		POLY_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		ENUMS(LANE_LIGHT, mv::PANEL_LANES * 2), // per lane: level (bone), trigger flash (red)
		RUN_LIGHT,
		LOOP_LIGHT,
		VIEW_LIGHT,
		LIGHTS_LEN
	};

	enum Grid { GRID_BAR, GRID_BEAT, GRID_SIXTEENTH };

	// ---- UI thread ----
	mv::Song song;                                  // the editable arrangement
	std::shared_ptr<const mv::CompiledSong> compiled; // what `song` compiles to
	int revision = 0;                               // bumped whenever `song` changes
	mv::EngineSettings settings;
	// How the RUN input is read.
	//   AUTO:    a rising edge starts playback, or stops it if it is playing. A rising
	//            edge after the clock has stopped is the transport starting again, so
	//            it never stops playback. Works with a start pulse, start and stop
	//            pulses, or a run gate, whenever the clock stops with the transport.
	//   TRIGGER: every rising edge toggles run.
	//   GATE:    runs while the input is high.
	//   START:   every rising edge starts playback and none stops it; it pauses
	//            when the clock stops. For a clock module's start pulse.
	enum RunMode { RUN_AUTO, RUN_TRIGGER, RUN_GATE, RUN_START };
	int runMode = RUN_AUTO;
	bool cueAddress = false;
	int grid = GRID_BEAT;
	bool follow = true;
	int editPart = 0;                               // unused since the single-view editor; kept for old patches
	std::atomic<bool> partView{false};              // ZOOM button: show one section instead of the whole song

	// Call after changing `song`: recompiles and hands the result to the audio thread.
	void songChanged();
	// Call after changing `song` to make the change undoable.
	void pushHistory(const std::string& name, const mv::Song& before);
	void settingsChanged();
	void setRunMode(int mode);
	void setCueAddress(bool address);
	// Transport requests from the display.
	void requestLocate(int64_t tick);
	void requestCue(int section);
	int gridTicks() const;

	// Playback state published by the audio thread for the display.
	std::atomic<double> uiPos{0.0};
	// Which run of random values the engine is playing, so the display can draw them.
	std::atomic<uint32_t> uiRandomSalt{0};
	std::atomic<int> uiSection{0};
	std::atomic<int> uiPass{0};
	std::atomic<int> uiCue{-1};
	std::atomic<bool> uiRunning{false};
	std::atomic<bool> uiStarted{false};
	std::atomic<bool> uiLoop{false};
	// Seconds per tick at the current tempo; 0 while the clock's rate is unknown.
	std::atomic<float> uiSecPerTick{0.f};
	// How many expanders are linked on the right (0-3).
	std::atomic<int> uiExpanders{0};

	Movements();
	void process(const ProcessArgs& args) override;
	void onReset() override;
	json_t* dataToJson() override;
	void dataFromJson(json_t* rootJ) override;

private:
	struct Command {
		enum Type { LOCATE, CUE, SETTINGS, STATE, RUN_MODE, CUE_MODE, LOOP };
		Type type = LOCATE;
		int64_t value = 0;
		mv::EngineSettings settings;
		mv::PlayState state;
	};

	// ---- handoff ----
	std::mutex handoffMutex;
	std::shared_ptr<const mv::CompiledSong> pendingSong;
	std::shared_ptr<const mv::CompiledSong> retiredSong;
	std::atomic<bool> hasPending{false};
	dsp::RingBuffer<Command, 64> commands;
	void send(const Command& c);

	// ---- audio thread ----
	mv::Engine engine;
	int audioRunMode = RUN_AUTO;
	bool audioCueAddress = false;
	int lastAddress = -1;
	dsp::SchmittTrigger clockTrigger, resetTrigger, runTrigger, cueTrigger;
	dsp::BooleanTrigger runButton, resetButton, loopButton, prevButton, nextButton, viewButton;
	dsp::ClockDivider lightDivider;
	float trigFlash[mv::PANEL_LANES] = {};
};
