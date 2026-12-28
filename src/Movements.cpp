#include "Movements.hpp"
#include "Expander.hpp"
#include "core/DefaultSong.hpp"
#include "core/SongJson.hpp"

using namespace mv;

namespace {

// Undo step holding the whole song before and after an edit.
struct SongAction : history::ModuleAction {
	Song before, after;

	void apply(const Song& s) {
		Movements* m = dynamic_cast<Movements*>(APP->engine->getModule(moduleId));
		if (!m)
			return;
		m->song = s;
		m->songChanged();
	}
	void undo() override { apply(before); }
	void redo() override { apply(after); }
};

} // namespace

Movements::Movements() {
	config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
	engine.setRandomSeed(random::u32());
	configButton(RUN_PARAM, "Run");
	configButton(RESET_PARAM, "Reset");
	configButton(LOOP_PARAM, "Loop current section");
	configButton(PREV_PARAM, "Cue previous section");
	configButton(NEXT_PARAM, "Cue next section");
	configButton(VIEW_PARAM, "Zoom to the current section");
	configInput(CLOCK_INPUT, "Clock");
	configInput(RESET_INPUT, "Reset");
	configInput(RUN_INPUT, "Run");
	configInput(CUE_INPUT, "Cue");
	for (int i = 0; i < PANEL_LANES; i++)
		configOutput(LANE_OUTPUT + i, string::f("Lane %d", i + 1));
	configOutput(BAR_OUTPUT, "Bar trigger");
	configOutput(PART_OUTPUT, "Part trigger");
	configOutput(END_OUTPUT, "End of song trigger");
	configOutput(INDEX_OUTPUT, "Part index");
	configOutput(PHASE_OUTPUT, "Phase");
	configOutput(POLY_OUTPUT, "All lanes (polyphonic)");
	lightDivider.setDivision(32);

	song = makeDefaultSong();
	songChanged();
}

int Movements::gridTicks() const {
	int bar = song.barTicks();
	if (grid == GRID_BAR)
		return bar;
	if (grid == GRID_BEAT)
		return std::max(1, bar / std::max(1, song.beatsPerBar));
	return TICKS_PER_QUARTER / 4;
}

void Movements::songChanged() {
	if (editPart >= (int) song.parts.size())
		editPart = std::max(0, (int) song.parts.size() - 1);
	compiled = compile(song);
	revision++;
	{
		std::lock_guard<std::mutex> lock(handoffMutex);
		retiredSong.reset(); // freed here, on the UI thread
		pendingSong = compiled;
		hasPending = true;
	}
}

void Movements::pushHistory(const std::string& name, const Song& before) {
	SongAction* a = new SongAction;
	a->name = name;
	a->moduleId = id;
	a->before = before;
	a->after = song;
	APP->history->push(a);
}

void Movements::send(const Command& c) {
	if (!commands.full())
		commands.push(c);
}

void Movements::settingsChanged() {
	Command c;
	c.type = Command::SETTINGS;
	c.settings = settings;
	send(c);
}

void Movements::setRunMode(int mode) {
	runMode = clamp(mode, 0, 3);
	Command c;
	c.type = Command::RUN_MODE;
	c.value = runMode;
	send(c);
}

void Movements::setCueAddress(bool address) {
	cueAddress = address;
	Command c;
	c.type = Command::CUE_MODE;
	c.value = address;
	send(c);
}

void Movements::requestLocate(int64_t tick) {
	Command c;
	c.type = Command::LOCATE;
	c.value = tick;
	send(c);
}

void Movements::requestCue(int section) {
	Command c;
	c.type = Command::CUE;
	c.value = section;
	send(c);
}

void Movements::onReset() {
	song = makeDefaultSong();
	settings = EngineSettings();
	grid = GRID_BEAT;
	follow = true;
	editPart = 0;
	partView = false;
	songChanged();
	settingsChanged();
	setRunMode(RUN_AUTO);
	setCueAddress(false);
	Command c;
	c.type = Command::STATE;
	send(c);
	Command l;
	l.type = Command::LOOP;
	l.value = 0;
	send(l);
}

void Movements::process(const ProcessArgs& args) {
	// Take a newly compiled song if there is one. Never wait for the UI thread.
	if (hasPending.load(std::memory_order_relaxed) && handoffMutex.try_lock()) {
		if (pendingSong) {
			retiredSong = engine.getSongPtr();
			engine.setSong(pendingSong);
			pendingSong.reset();
		}
		hasPending = false;
		handoffMutex.unlock();
	}
	if (!hasPending.load(std::memory_order_relaxed)) {
		while (!commands.empty()) {
			Command c = commands.shift();
			switch (c.type) {
				case Command::LOCATE: engine.locate(c.value); break;
				case Command::CUE: engine.cueSection((int) c.value); break;
				case Command::SETTINGS: engine.settings = c.settings; break;
				case Command::STATE: engine.setState(c.state); break;
				case Command::RUN_MODE: audioRunMode = (int) c.value; break;
				case Command::CUE_MODE: audioCueAddress = c.value != 0; lastAddress = -1; break;
				case Command::LOOP: engine.setLoop(c.value != 0); break;
			}
		}
	}

	// Transport controls.
	if (runButton.process(params[RUN_PARAM].getValue() > 0.5f))
		engine.setRunning(!engine.isRunning());
	if (inputs[RUN_INPUT].isConnected()) {
		bool wasHigh = runTrigger.isHigh();
		bool rose = runTrigger.process(inputs[RUN_INPUT].getVoltage(), 0.1f, 1.f);
		bool high = runTrigger.isHigh();
		if (audioRunMode == RUN_GATE) {
			if (high != wasHigh)
				engine.setRunning(high);
		}
		else if (audioRunMode == RUN_START) {
			if (rose)
				engine.setRunning(true);
		}
		else if (audioRunMode == RUN_TRIGGER) {
			if (rose)
				engine.setRunning(!engine.isRunning());
		}
		else {
			// Auto: only rising edges matter, so pulse width and gates are all the same.
			// Not playing: start. Playing with the clock ticking: stop. "Playing" but
			// the clock has stopped (the transport was stopped at the clock source):
			// this edge is the transport starting again, so carry on playing.
			if (rose) {
				// The clock's first pulse and this edge arrive together, in either order,
				// and the start pulse can trail the first clock pulse by some milliseconds.
				bool stalled = inputs[CLOCK_INPUT].isConnected() && engine.clockJustStarted();
				if (!engine.isRunning())
					engine.setRunning(true);
				else if (!stalled)
					engine.setRunning(false);
			}
		}
	}
	bool reset = resetButton.process(params[RESET_PARAM].getValue() > 0.5f);
	reset |= resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f);
	if (reset)
		engine.reset();
	if (loopButton.process(params[LOOP_PARAM].getValue() > 0.5f))
		engine.setLoop(!engine.isLooping());
	if (prevButton.process(params[PREV_PARAM].getValue() > 0.5f))
		engine.cuePrev();
	if (nextButton.process(params[NEXT_PARAM].getValue() > 0.5f))
		engine.cueNext();
	if (viewButton.process(params[VIEW_PARAM].getValue() > 0.5f))
		partView = !partView;

	if (inputs[CUE_INPUT].isConnected()) {
		if (audioCueAddress) {
			// 0-10 V picks a section; act when the choice changes.
			const CompiledSong* s = engine.getSong();
			int n = s ? (int) s->spans.size() : 0;
			if (n > 0) {
				float v = clamp(inputs[CUE_INPUT].getVoltage() / 10.f, 0.f, 1.f);
				int index = std::min(n - 1, (int) (v * n));
				if (index != lastAddress) {
					if (lastAddress >= 0 || index != engine.section())
						engine.cueSection(index);
					lastAddress = index;
				}
			}
		}
		else if (cueTrigger.process(inputs[CUE_INPUT].getVoltage(), 0.1f, 1.f)) {
			engine.cueNext();
		}
	}

	bool clockConnected = inputs[CLOCK_INPUT].isConnected();
	bool clockEdge = clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 1.f);

	EngineOutput out;
	engine.process(args.sampleTime, clockConnected, clockEdge, out);

	// Expanders touching on the right each take the next 8 lanes. Their values
	// are written straight into each one's message buffer (one sample behind).
	{
		int n = 0;
		const CompiledSong* cs = engine.getSong();
		Module* e = rightExpander.module;
		while (e && e->model == modelMovementsExpander && n < MAX_EXPANDERS) {
			ExpanderMessage* msg = (ExpanderMessage*) e->leftExpander.producerMessage;
			if (msg) {
				int base = PANEL_LANES * (n + 1);
				for (int i = 0; i < PANEL_LANES; i++) {
					float v = out.lane[base + i];
					msg->lane[i] = v;
					msg->trig[i] = out.laneTrig[base + i];
					float level = 0.f;
					if (cs) {
						const CompiledLane& l = cs->lanes[base + i];
						float range = l.max - l.min;
						level = range != 0.f ? clamp((v - l.min) / range, 0.f, 1.f) : 0.f;
					}
					msg->level[i] = level;
				}
				e->leftExpander.requestMessageFlip();
			}
			e = e->rightExpander.module;
			n++;
		}
		engine.setActiveLanes(PANEL_LANES * (1 + n));
		uiExpanders.store(n, std::memory_order_relaxed);
	}

	outputs[POLY_OUTPUT].setChannels(PANEL_LANES);
	for (int i = 0; i < PANEL_LANES; i++) {
		outputs[LANE_OUTPUT + i].setVoltage(out.lane[i]);
		outputs[POLY_OUTPUT].setVoltage(out.lane[i], i);
		if (out.laneTrig[i])
			trigFlash[i] = 0.05f; // keep trigger flashes visible
	}
	outputs[BAR_OUTPUT].setVoltage(out.bar);
	outputs[PART_OUTPUT].setVoltage(out.part);
	outputs[END_OUTPUT].setVoltage(out.end);
	outputs[INDEX_OUTPUT].setVoltage(out.index);
	outputs[PHASE_OUTPUT].setVoltage(out.phase);

	if (lightDivider.process()) {
		float dt = args.sampleTime * lightDivider.getDivision();
		const CompiledSong* s = engine.getSong();
		for (int i = 0; i < PANEL_LANES; i++) {
			float cv = 0.f, gate = 0.f;
			if (s) {
				const CompiledLane& l = s->lanes[i];
				if (l.kind == LaneKind::CV) {
					float range = l.max - l.min;
					cv = range != 0.f ? clamp((out.lane[i] - l.min) / range, 0.f, 1.f) : 0.f;
				}
				else {
					gate = (out.lane[i] > 0.5f * l.gateLevel) != l.invert ? 1.f : 0.f;
				}
				// Triggers flash red on any lane.
				if (trigFlash[i] > 0.f) {
					trigFlash[i] -= dt;
					gate = 1.f;
				}
			}
			lights[LANE_LIGHT + i * 2].setBrightness(cv);
			lights[LANE_LIGHT + i * 2 + 1].setBrightness(gate);
		}
		// Dim while waiting for a clock that has stopped.
		bool waiting = inputs[CLOCK_INPUT].isConnected() && engine.clockStalled();
		lights[RUN_LIGHT].setBrightness(engine.isRunning() ? (waiting ? 0.25f : 1.f) : 0.f);
		lights[LOOP_LIGHT].setBrightness(engine.isLooping() ? 1.f : 0.f);
		lights[VIEW_LIGHT].setBrightness(partView ? 1.f : 0.f);

		uiPos = engine.position();
		uiRandomSalt = engine.randomSalt();
		uiSection = engine.section();
		uiPass = engine.pass();
		uiCue = engine.cuedSection();
		uiRunning = engine.isRunning();
		uiStarted = engine.hasStarted();
		uiLoop = engine.isLooping();
		uiSecPerTick = engine.secondsPerTick(inputs[CLOCK_INPUT].isConnected());
	}
}

json_t* Movements::dataToJson() {
	json_t* rootJ = json_object();
	json_object_set_new(rootJ, "song", songToJson(song));

	PlayState st;
	st.pos = uiPos;
	st.running = uiRunning;
	st.started = uiStarted;
	json_object_set_new(rootJ, "play", playStateToJson(st));
	json_object_set_new(rootJ, "loop", json_boolean(uiLoop));

	json_t* s = json_object();
	json_object_set_new(s, "cueBoundary", json_integer((int) settings.cueBoundary));
	json_object_set_new(s, "holdWhenStopped", json_boolean(settings.holdWhenStopped));
	json_object_set_new(s, "triggerSeconds", json_real(settings.triggerSeconds));
	json_object_set_new(s, "retriggerGates", json_boolean(settings.retriggerGates));
	json_object_set_new(s, "partTrigOnChangeOnly", json_boolean(settings.partTrigOnChangeOnly));
	json_object_set_new(s, "indexVoltPerPart", json_boolean(settings.indexVoltPerPart));
	json_object_set_new(s, "phaseWholeSong", json_boolean(settings.phaseWholeSong));
	json_object_set_new(s, "internalBpm", json_real(settings.internalBpm));
	json_object_set_new(s, "runMode", json_integer(runMode));
	json_object_set_new(s, "cueAddress", json_boolean(cueAddress));
	json_object_set_new(s, "grid", json_integer(grid));
	json_object_set_new(s, "follow", json_boolean(follow));
	json_object_set_new(s, "partView", json_boolean(partView));
	json_object_set_new(s, "editPart", json_integer(editPart));
	json_object_set_new(rootJ, "settings", s);
	return rootJ;
}

void Movements::dataFromJson(json_t* rootJ) {
	json_t* songJ = json_object_get(rootJ, "song");
	Song loaded;
	if (songJ && songFromJson(songJ, loaded)) {
		// Songs from before the one-setting-per-section model are converted here.
		normaliseSong(loaded);
		song = loaded;
	}

	json_t* s = json_object_get(rootJ, "settings");
	if (json_is_object(s)) {
		json_t* j;
		if ((j = json_object_get(s, "cueBoundary")) && json_is_integer(j))
			settings.cueBoundary = (CueBoundary) clamp((int) json_integer_value(j), 0, 2);
		// (Patches from before 0 V was how it comes carry "restWhenStopped", which is no longer read.)
		if ((j = json_object_get(s, "holdWhenStopped")))
			settings.holdWhenStopped = json_is_true(j);
		if ((j = json_object_get(s, "triggerSeconds")) && json_is_number(j))
			settings.triggerSeconds = clamp((float) json_number_value(j), 1e-4f, 0.1f);
		if ((j = json_object_get(s, "retriggerGates")))
			settings.retriggerGates = json_is_true(j);
		if ((j = json_object_get(s, "partTrigOnChangeOnly")))
			settings.partTrigOnChangeOnly = json_is_true(j);
		if ((j = json_object_get(s, "indexVoltPerPart")))
			settings.indexVoltPerPart = json_is_true(j);
		if ((j = json_object_get(s, "phaseWholeSong")))
			settings.phaseWholeSong = json_is_true(j);
		if ((j = json_object_get(s, "internalBpm")) && json_is_number(j))
			settings.internalBpm = clamp((float) json_number_value(j), 20.f, 300.f);
		// "runIsGate" is from before the automatic mode: true meant gate, false becomes automatic.
		if ((j = json_object_get(s, "runIsGate")))
			runMode = json_is_true(j) ? RUN_GATE : RUN_AUTO;
		if ((j = json_object_get(s, "runMode")) && json_is_integer(j))
			runMode = clamp((int) json_integer_value(j), 0, 3);
		if ((j = json_object_get(s, "cueAddress")))
			cueAddress = json_is_true(j);
		if ((j = json_object_get(s, "grid")) && json_is_integer(j))
			grid = clamp((int) json_integer_value(j), 0, 2);
		if ((j = json_object_get(s, "follow")))
			follow = json_is_true(j);
		if ((j = json_object_get(s, "partView")))
			partView = json_is_true(j);
		if ((j = json_object_get(s, "editPart")) && json_is_integer(j))
			editPart = std::max(0, (int) json_integer_value(j));
	}

	songChanged();
	settingsChanged();
	setRunMode(runMode);
	setCueAddress(cueAddress);

	Command c;
	c.type = Command::STATE;
	playStateFromJson(json_object_get(rootJ, "play"), c.state);
	send(c);
	Command l;
	l.type = Command::LOOP;
	l.value = json_is_true(json_object_get(rootJ, "loop"));
	send(l);
}
