#include "TimelineDisplay.hpp"
#include "core/DefaultSong.hpp"

using namespace mv;
using namespace tl;

namespace {

// Raskeld palette: bone on black, with blood red for triggers.
const NVGcolor COL_TEXT = nvgRGB(0xe6, 0xe2, 0xd8);
const NVGcolor COL_DIM = nvgRGB(0x9a, 0x96, 0x8c);
const NVGcolor COL_FAINT = nvgRGB(0x6a, 0x67, 0x5f);
const NVGcolor COL_GRID = nvgRGB(0x1a, 0x1a, 0x1a);
const NVGcolor COL_GRID2 = nvgRGB(0x34, 0x33, 0x30);
const NVGcolor COL_CV = nvgRGB(0xe6, 0xe2, 0xd8);
const NVGcolor COL_GATE = nvgRGB(0xc4, 0x1c, 0x26);
const NVGcolor COL_INK = nvgRGB(0x08, 0x08, 0x08);

// Bone, ash, blood, slate, parchment, lichen, dried rose, steel.
const NVGcolor PART_COLOURS[8] = {
	nvgRGB(0xd8, 0xd3, 0xc6), nvgRGB(0x8e, 0x8d, 0x89), nvgRGB(0xb0, 0x3a, 0x36), nvgRGB(0x7c, 0x88, 0x90),
	nvgRGB(0xb5, 0xa5, 0x84), nvgRGB(0x7f, 0x8b, 0x79), nvgRGB(0x96, 0x68, 0x68), nvgRGB(0xb2, 0xb6, 0xba)};

// Shown in the module browser, where there is no module.
const Song& exampleSong() {
	static Song s = makeExampleSong();
	return s;
}
const std::shared_ptr<const CompiledSong>& exampleCompiled() {
	static std::shared_ptr<const CompiledSong> c = compile(exampleSong());
	return c;
}

double clampD(double x, double lo, double hi) {
	return x < lo ? lo : (x > hi ? hi : x);
}

NVGcolor withAlpha(NVGcolor c, float a) {
	c.a = a;
	return c;
}

std::string formatVolts(float v) {
	return string::f("%.2f V", v);
}

} // namespace

Event TimelineDisplay::clipboard;
bool TimelineDisplay::clipboardFull = false;

TimelineDisplay::TimelineDisplay() {
	box.size = Vec(478.f, 270.f);
}

// ---------------------------------------------------------------- state

const Song& TimelineDisplay::song() const {
	return module ? module->song : exampleSong();
}

const CompiledSong* TimelineDisplay::songCompiled() const {
	return module ? module->compiled.get() : exampleCompiled().get();
}

int64_t TimelineDisplay::scopeLen() const {
	const CompiledSong* c = songCompiled();
	return c ? c->total : 0;
}

int TimelineDisplay::partOfSection(int section) const {
	const Song& s = song();
	if (section < 0 || section >= (int) s.sections.size())
		return -1;
	int part = s.sections[section].part;
	return part >= 0 && part < (int) s.parts.size() ? part : -1;
}

void TimelineDisplay::selectCell(int section, int lane) {
	selCellSection = section;
	selCellLane = lane;
	selSection = -1;
}

void TimelineDisplay::fitView(View& v) {
	int64_t len = scopeLen();
	v.start = 0.0;
	v.ticksPerPx = len > 0 ? (double) len / TL_W : 1.0;
	v.fit = true;
}

void TimelineDisplay::clampView(View& v) {
	int64_t len = scopeLen();
	double fitTpp = len > 0 ? (double) len / TL_W : 1.0;
	if (v.fit || v.ticksPerPx >= fitTpp) {
		fitView(v);
		return;
	}
	if (v.ticksPerPx < 0.25)
		v.ticksPerPx = 0.25;
	double maxStart = (double) len - TL_W * v.ticksPerPx;
	v.start = clampD(v.start, 0.0, std::max(0.0, maxStart));
}

float TimelineDisplay::xOf(double tick) {
	View& v = view();
	return TL_X + (float) ((tick - v.start) / v.ticksPerPx);
}

double TimelineDisplay::tickAt(float x) {
	View& v = view();
	return v.start + (double) (x - TL_X) * v.ticksPerPx;
}

int TimelineDisplay::laneAt(float y) const {
	if (y < LANES_Y)
		return -1;
	int lane = (int) ((y - LANES_Y) / LANE_H);
	return lane < PANEL_LANES ? lane + laneOffset : -1;
}

void TimelineDisplay::setSource(Movements* m, int offset) {
	if (m == module && offset == laneOffset)
		return;
	module = m;
	laneOffset = offset;
	selCellSection = selCellLane = selSection = -1;
	drag.mode = DRAG_NONE;
	seenRevision = -1;
	tip.clear();
}


void TimelineDisplay::step() {
	OpaqueWidget::step();
	clampView(songView);
	if (!module)
		return;

	int n = (int) module->song.sections.size();
	if (module->revision != seenRevision) {
		seenRevision = module->revision;
		if (selSection >= n)
			selSection = -1;
		if (selCellSection >= n)
			selCellSection = selCellLane = -1;
	}

	View& v = songView;
	const CompiledSong* c = songCompiled();
	if (module->partView && c && !c->spans.empty()) {
		// ZOOM: show one section. The one playing; when stopped, the selected one.
		int si = c->spanAt(module->uiPos);
		if (!module->uiRunning) {
			if (selCellSection >= 0)
				si = selCellSection;
			else if (selSection >= 0)
				si = selSection;
		}
		si = clamp(si, 0, (int) c->spans.size() - 1);
		const Span& sp = c->spans[si];
		v.fit = false;
		v.start = (double) sp.start;
		v.ticksPerPx = (double) (sp.end() - sp.start) / TL_W;
		zoomed = true;
	}
	else if (zoomed) {
		zoomed = false;
		v.fit = true;
	}
	clampView(v);

	// Keep the playhead in sight when zoomed in by hand.
	if (!zoomed && module->follow && module->uiRunning && !v.fit && drag.mode == DRAG_NONE) {
		double tick = module->uiPos;
		double width = TL_W * v.ticksPerPx;
		if (tick < v.start || tick > v.start + width * 0.92) {
			v.start = tick - width * 0.08;
			clampView(v);
		}
	}
}

// ---------------------------------------------------------------- hit testing

bool TimelineDisplay::hitCell(Vec pos, int& section, int& lane, bool* leftHalf) {
	lane = laneAt(pos.y);
	if (lane < 0 || pos.x < TL_X || pos.x > TL_X + TL_W)
		return false;
	const CompiledSong* c = songCompiled();
	if (!c || c->spans.empty())
		return false;
	double tick = tickAt(pos.x);
	if (tick < 0.0 || tick >= (double) c->total)
		return false;
	section = c->spanAt(tick);
	if (leftHalf) {
		// Halves are judged within one play-through of the part.
		const Span& sp = c->spans[section];
		double f = std::fmod(tick - (double) sp.start, (double) sp.partTicks) / (double) sp.partTicks;
		*leftHalf = f < 0.5;
	}
	return true;
}

int TimelineDisplay::hitSection(Vec pos) {
	if (pos.y < STRIP_Y || pos.y > STRIP_Y + STRIP_H)
		return -1;
	if (pos.x < TL_X || pos.x > TL_X + TL_W)
		return -1;
	const CompiledSong* c = songCompiled();
	if (!c || c->spans.empty())
		return -1;
	double tick = tickAt(pos.x);
	if (tick < 0.0 || tick >= (double) c->total)
		return -1;
	return c->spanAt(tick);
}

// ---------------------------------------------------------------- editing

void TimelineDisplay::edit(const std::string& name, std::function<void(Song&)> fn) {
	if (!module)
		return;
	Song before = module->song;
	fn(module->song);
	module->pushHistory(name, before);
	module->songChanged();
}

void TimelineDisplay::editSections(const std::string& name, std::function<void(Song&)> fn) {
	edit(name, [=](Song& s) {
		fn(s);
		relabelParts(s);
	});
}

void TimelineDisplay::insertNewSection(int at, int like) {
	int bars = 8, division = 1; // as long as the section it is put beside
	int part = partOfSection(like);
	if (part >= 0) {
		bars = song().parts[part].bars;
		division = song().parts[part].division;
	}
	editSections("insert section", [=](Song& s) { mv::insertNewSection(s, at, bars, division); });
	selSection = std::max(0, std::min(at, (int) song().sections.size() - 1));
	selCellSection = selCellLane = -1;
}

void TimelineDisplay::editCell(const std::string& name, int part, int lane, std::function<void(Event&, const Lane&)> fn) {
	if (lane < 0 || lane >= NUM_LANES)
		return;
	edit(name, [=](Song& s) {
		if (part >= 0 && part < (int) s.parts.size())
			fn(cellRef(s, part, lane), s.lanes[lane]);
	});
}

// Quick mute / unmute: anything above the bottom of the range drops to it;
// from the bottom it jumps to the top.
void TimelineDisplay::toggleCell(int section, int lane) {
	int part = partOfSection(section);
	if (part < 0)
		return;
	Event c = cellValue(song(), part, lane);
	bool toMax = cellType(c) == CellType::Hold && c.to <= 0.f;
	editCell(toMax ? "set to max" : "set to min", part, lane, [=](Event& e, const Lane&) {
		setCellHold(e, toMax ? 1.f : 0.f);
	});
}

void TimelineDisplay::resetCell(int section, int lane) {
	int part = partOfSection(section);
	if (part < 0)
		return;
	editCell("reset to 0 V", part, lane, [=](Event& e, const Lane& l) { e = defaultCell(l, lane); });
}

void TimelineDisplay::copyCell(int section, int lane) {
	int part = partOfSection(section);
	if (part < 0)
		return;
	clipboard = cellValue(song(), part, lane);
	clipboardFull = true;
}

void TimelineDisplay::pasteCell(int section, int lane) {
	int part = partOfSection(section);
	if (part < 0 || !clipboardFull)
		return;
	Event src = clipboard;
	editCell("paste", part, lane, [=](Event& e, const Lane& l) {
		e = defaultCell(l, lane);
		e.type = src.type;
		e.from = clampNorm(src.from);
		e.to = clampNorm(src.to);
		e.curve = src.curve;
		e.sCurve = src.sCurve;
		e.randomEvery = src.randomEvery;
		e.randomSmooth = src.randomSmooth;
		e.quantise = src.quantise;
		e.randomRepeat = src.randomRepeat;
	});
}

void TimelineDisplay::deleteSection(int section) {
	if (section < 0 || section >= (int) song().sections.size())
		return;
	editSections("delete section", [=](Song& s) {
		if (section < (int) s.sections.size())
			s.sections.erase(s.sections.begin() + section);
	});
	selSection = -1;
	selCellSection = selCellLane = -1;
}

// ---------------------------------------------------------------- mouse

void TimelineDisplay::onHover(const HoverEvent& e) {
	mousePos = e.pos;
	hovering = true;
	// A menu takes the keyboard and leaves it with nothing when it closes:
	// with something chosen here, the display takes it back.
	if (module && !APP->event->getSelectedWidget() && (selSection >= 0 || (selCellSection >= 0 && selCellLane >= 0)))
		APP->event->setSelectedWidget(this);
	OpaqueWidget::onHover(e);
}

void TimelineDisplay::onLeave(const LeaveEvent& e) {
	hovering = false;
	OpaqueWidget::onLeave(e);
}

void TimelineDisplay::onButton(const ButtonEvent& e) {
	if (!module) {
		OpaqueWidget::onButton(e);
		return;
	}
	mousePos = e.pos;
	if (e.action != GLFW_PRESS) {
		OpaqueWidget::onButton(e);
		return;
	}
	pressPos = e.pos;
	bool inStrip = e.pos.y >= STRIP_Y - 1.f && e.pos.y <= STRIP_Y + STRIP_H + 1.f;
	bool inRuler = e.pos.y > STRIP_Y + STRIP_H + 1.f && e.pos.y < LANES_Y;
	bool inGutter = e.pos.x < GUTTER_W && e.pos.y >= LANES_Y;
	int lane = laneAt(e.pos.y);
	int section = -1, cellLane = -1;
	bool left = false;
	bool onCell = !inGutter && hitCell(e.pos, section, cellLane, &left);

	if (e.button == GLFW_MOUSE_BUTTON_RIGHT) {
		if (inStrip) {
			int sec = hitSection(e.pos);
			if (sec >= 0) {
				selSection = sec;
				selCellSection = selCellLane = -1;
				openSectionMenu(sec);
			}
			else {
				openStripMenu();
			}
			e.consume(this);
		}
		else if (inGutter && lane >= 0) {
			openLaneMenu(lane);
			e.consume(this);
		}
		else if (onCell) {
			selectCell(section, cellLane);
			openCellMenu(section, cellLane);
			e.consume(this);
		}
		// Elsewhere: let the module's own menu open.
		return;
	}

	if (e.button != GLFW_MOUSE_BUTTON_LEFT)
		return;
	e.consume(this);
	drag.mode = DRAG_NONE;

	if (inStrip) {
		selSection = hitSection(e.pos);
		selCellSection = selCellLane = -1;
		if (selSection >= 0) {
			drag.mode = DRAG_SECTION;
			drag.section = selSection;
			drag.pos = e.pos;
		}
		return;
	}

	if (inRuler && e.pos.x >= TL_X) {
		double tick = tickAt(e.pos.x);
		const CompiledSong* c = songCompiled();
		bool playing = module->uiRunning && module->uiStarted;
		if (c && !c->spans.empty() && tick >= 0.0 && tick <= (double) c->total) {
			if (playing)
				module->requestCue(c->spanAt(tick));
			else {
				BarAt bar = c->barAt(tick); // to the nearer of the bar lines either side
				module->requestLocate(tick - (double) bar.start < (double) bar.end - tick ? bar.start : bar.end);
			}
		}
		return;
	}

	if (onCell) {
		selectCell(section, cellLane);
		int part = partOfSection(section);
		if (part >= 0) {
			drag.mode = DRAG_PENDING;
			drag.pos = e.pos;
			drag.leftHalf = left;
			drag.section = section;
			drag.part = part;
			drag.lane = cellLane;
			drag.orig = cellValue(song(), part, cellLane);
			drag.changed = false;
		}
	}
	else if (!inGutter) {
		selSection = -1;
		selCellSection = selCellLane = -1;
	}
}

void TimelineDisplay::onDoubleClick(const DoubleClickEvent& e) {
	if (!module)
		return;
	Vec p = pressPos;
	int lane = laneAt(p.y);
	int section = -1, cellLane = -1;
	if (p.x < GUTTER_W && lane >= 0) {
		openLaneRename(lane);
	}
	else if (p.y >= STRIP_Y && p.y <= STRIP_Y + STRIP_H) {
		int sec = hitSection(p);
		if (sec >= 0)
			openSectionRename(sec);
	}
	else if (hitCell(p, section, cellLane)) {
		drag.mode = DRAG_NONE;
		selectCell(section, cellLane);
		toggleCell(section, cellLane);
	}
	e.consume(this);
}

void TimelineDisplay::onDragStart(const DragStartEvent& e) {
	if (e.button != GLFW_MOUSE_BUTTON_LEFT || !module)
		return;
	if (drag.mode == DRAG_PENDING || drag.mode == DRAG_SECTION)
		drag.before = module->song;
}

void TimelineDisplay::onDragMove(const DragMoveEvent& e) {
	if (e.button != GLFW_MOUSE_BUTTON_LEFT || !module || drag.mode == DRAG_NONE)
		return;
	drag.pos = drag.pos.plus(e.mouseDelta.div(getAbsoluteZoom()));
	mousePos = drag.pos;
	if (drag.mode == DRAG_SECTION)
		return;

	if (drag.mode == DRAG_PENDING) {
		// Only up-and-down movement edits a cell.
		if (std::fabs(drag.pos.y - pressPos.y) < 3.f)
			return;
		CellType type = cellType(drag.orig);
		if (type == CellType::Trigger)
			return;
		if (type == CellType::Ramp) {
			int mods = APP->window->getMods();
			drag.mode = (mods & GLFW_MOD_ALT) ? DRAG_CURVE : (drag.leftHalf ? DRAG_FROM : DRAG_TO);
		}
		else if (type == CellType::Random) {
			// The left half sets the lowest value, the right half the highest.
			drag.mode = drag.leftHalf ? DRAG_FROM : DRAG_TO;
		}
		else {
			drag.mode = DRAG_VALUE;
		}
	}
	applyDrag();
}

void TimelineDisplay::applyDrag() {
	const Song& s = song();
	if (drag.part < 0 || drag.part >= (int) s.parts.size() || drag.lane < 0 || drag.lane >= NUM_LANES)
		return;
	Event e = drag.orig;
	float dy = drag.pos.y - pressPos.y;
	bool fine = (APP->window->getMods() & GLFW_MOD_SHIFT) != 0;
	const Lane& lane = s.lanes[drag.lane];
	tip.clear();

	switch (drag.mode) {
		case DRAG_VALUE:
		case DRAG_FROM:
		case DRAG_TO: {
			float base = drag.mode == DRAG_FROM ? drag.orig.from : drag.orig.to;
			float v = clamp(base - dy / VALUE_H * (fine ? 0.25f : 1.f), 0.f, 1.f);
			if (!fine)
				v = std::floor(v * 20.f + 0.5f) / 20.f; // twentieths of the range: 0.5 V steps on 0-10 V
			if (drag.mode == DRAG_VALUE)
				setCellHold(e, v);
			else if (drag.mode == DRAG_FROM)
				e.from = v;
			else
				e.to = v;
			tip = formatVolts(lane.min + v * (lane.max - lane.min));
		} break;
		case DRAG_CURVE: {
			e.sCurve = false;
			e.curve = clamp(drag.orig.curve + dy / 60.f, -1.f, 1.f);
			if (std::fabs(e.curve) < 0.03f)
				e.curve = 0.f; // a little room to find the straight line again
			tip = curveText(e);
		} break;
		default:
			return;
	}

	cellRef(module->song, drag.part, drag.lane) = e;
	drag.changed = true;
	module->songChanged();
}

void TimelineDisplay::onDragEnd(const DragEndEvent& e) {
	if (e.button != GLFW_MOUSE_BUTTON_LEFT || !module)
		return;
	if (drag.mode == DRAG_SECTION) {
		Vec d = drag.pos.minus(pressPos);
		const CompiledSong* c = songCompiled();
		if (std::fabs(d.x) > 6.f && c && !c->spans.empty()) {
			double tick = clampD(tickAt(drag.pos.x), 0.0, (double) c->total - 1.0);
			int to = c->spanAt(tick);
			int from = drag.section;
			if (to != from) {
				editSections("move section", [=](Song& s) { moveSection(s, from, to); });
				selSection = to;
			}
		}
	}
	else if (drag.changed) {
		module->pushHistory("change value", drag.before);
	}
	drag.mode = DRAG_NONE;
	drag.changed = false;
	tip.clear();
}

void TimelineDisplay::onHoverScroll(const HoverScrollEvent& e) {
	if (!module) {
		OpaqueWidget::onHoverScroll(e);
		return;
	}
	View& v = view();
	int mods = APP->window->getMods();
	if ((mods & RACK_MOD_MASK) == RACK_MOD_CTRL) {
		// Zoom around the mouse.
		double anchor = tickAt(e.pos.x);
		double tpp = v.ticksPerPx * std::exp(-(double) e.scrollDelta.y * 0.01);
		int64_t len = scopeLen();
		double fitTpp = len > 0 ? (double) len / TL_W : 1.0;
		if (tpp >= fitTpp) {
			fitView(v);
		}
		else {
			v.fit = false;
			v.ticksPerPx = std::max(0.25, tpp);
			v.start = anchor - (double) (e.pos.x - TL_X) * v.ticksPerPx;
			clampView(v);
		}
		e.consume(this);
		return;
	}
	if (v.fit) {
		// Nothing to scroll: let the rack scroll as usual.
		OpaqueWidget::onHoverScroll(e);
		return;
	}
	v.start -= (double) (e.scrollDelta.x + e.scrollDelta.y) * v.ticksPerPx;
	clampView(v);
	e.consume(this);
}

// The keys the display answers to: copy, paste and Delete. True if the key was
// one of them and has been acted on.
bool TimelineDisplay::takeKey(int key, const std::string& keyName, int mods) {
	mods &= RACK_MOD_MASK;
	bool cellSelected = selCellSection >= 0 && selCellLane >= 0;
	if ((key == GLFW_KEY_DELETE || key == GLFW_KEY_BACKSPACE) && mods == 0) {
		if (cellSelected) {
			resetCell(selCellSection, selCellLane);
			return true;
		}
		if (selSection >= 0) {
			deleteSection(selSection);
			return true;
		}
	}
	if (mods == RACK_MOD_CTRL) {
		if (keyName == "c" && cellSelected) {
			copyCell(selCellSection, selCellLane);
			return true;
		}
		if (keyName == "v" && clipboardFull) {
			// Paste into the cell under the mouse, else the selected one.
			int section = -1, lane = -1;
			if (hitCell(mousePos, section, lane)) {
				pasteCell(section, lane);
				selectCell(section, lane);
			}
			else if (cellSelected) {
				pasteCell(selCellSection, selCellLane);
			}
			return true;
		}
	}
	return false;
}

// Rack gives a key to the widget that was last clicked before anything under
// the mouse, and a module takes copy, paste and Delete for itself before the
// widgets on it are asked: left to onHoverKey, copy would copy the whole
// module and Delete would remove it. So the keys are taken here, while the
// mouse is over the display. A key that was taken is taken until it is let
// go, so that holding Delete does not go on to delete the module.
void TimelineDisplay::onSelectKey(const SelectKeyEvent& e) {
	if (!module || !hovering)
		return;
	if (e.action == GLFW_RELEASE) {
		if (e.key == tookKey)
			tookKey = -1;
		return;
	}
	if (e.action == GLFW_REPEAT) {
		if (e.key == tookKey)
			e.consume(this);
		return;
	}
	if (e.action == GLFW_PRESS && takeKey(e.key, e.keyName, e.mods)) {
		tookKey = e.key;
		e.consume(this);
	}
}

// And here, should a key come this way.
void TimelineDisplay::onHoverKey(const HoverKeyEvent& e) {
	if (module && e.action == GLFW_PRESS && takeKey(e.key, e.keyName, e.mods)) {
		e.consume(this);
		return;
	}
	OpaqueWidget::onHoverKey(e);
}

// ---------------------------------------------------------------- drawing

void TimelineDisplay::drawLayer(const DrawArgs& args, int layer) {
	if (layer == 1) {
		NVGcontext* vg = args.vg;
		std::shared_ptr<window::Font> mono = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
		if (mono && mono->handle >= 0) {
			nvgSave(vg);
			nvgScissor(vg, 0.f, 0.f, box.size.x, box.size.y);
			nvgFontFaceId(vg, mono->handle);
			nvgTextLetterSpacing(vg, 0.f);
			if (!notice.empty()) {
				nvgFontSize(vg, 11.f);
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, COL_DIM);
				nvgText(vg, box.size.x * 0.5f, box.size.y * 0.5f, notice.c_str(), NULL);
				nvgRestore(vg);
				OpaqueWidget::drawLayer(args, layer);
				return;
			}
			drawStatus(vg);
			drawStrip(vg);
			drawRuler(vg);
			drawLanes(vg);
			drawCellOverlays(vg);
			drawPlayhead(vg);
			drawTip(vg);
			nvgRestore(vg);
		}
	}
	OpaqueWidget::drawLayer(args, layer);
}

double TimelineDisplay::secPerTick() const {
	if (!module)
		return 60.0 / (120.0 * TICKS_PER_QUARTER); // module browser preview
	return (double) module->uiSecPerTick;
}

void TimelineDisplay::drawStatus(NVGcontext* vg) {
	const Song& s = song();
	const CompiledSong* c = songCompiled();
	bool running = module ? (bool) module->uiRunning : false;
	double pos = module ? (double) module->uiPos : 10.5 * 384.0;

	// Play state
	nvgBeginPath(vg);
	if (running) {
		nvgMoveTo(vg, 6.f, 5.5f);
		nvgLineTo(vg, 6.f, 12.5f);
		nvgLineTo(vg, 12.f, 9.f);
		nvgClosePath(vg);
		nvgFillColor(vg, COL_CV);
	}
	else {
		nvgRect(vg, 6.f, 6.f, 6.f, 6.f);
		nvgFillColor(vg, COL_FAINT);
	}
	nvgFill(vg);

	std::string left;
	if (c && !c->spans.empty()) {
		int si = c->spanAt(pos);
		const Span& sp = c->spans[si];
		int pass = clamp((int) ((pos - (double) sp.start) / (double) sp.partTicks), 0, sp.repeats - 1);
		int64_t tick = std::min((int64_t) pos, std::max((int64_t) 0, c->total - 1));
		BarAt bar = c->barAt((double) tick);
		int beatTicks = std::max(1, s.barTicks() / std::max(1, s.beatsPerBar));
		left = partLabel(s, sp.part) + string::f("  bar %d.%d", (int) bar.index + 1, (int) ((tick - bar.start) / beatTicks) + 1);
		if (sp.repeats > 1)
			left += string::f("  pass %d/%d", pass + 1, sp.repeats);
		if (module && module->uiLoop)
			left += "  LOOP";
		int cue = module ? (int) module->uiCue : -1;
		if (cue >= 0 && cue < (int) c->spans.size())
			left += "  > " + partLabel(s, c->spans[cue].part);
	}
	else {
		left = "empty song: right-click the strip below to add a section";
	}
	nvgFontSize(vg, 9.5f);
	nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
	nvgFillColor(vg, COL_TEXT);
	nvgText(vg, 17.f, 9.5f, left.c_str(), NULL);

	// Right side: time left in the song (bright), then tempo and length (faint).
	// Times follow the measured clock rate, so they show --:-- until it is known.
	double spt = secPerTick();
	bool timed = spt > 0.0;
	double total = c ? (double) c->total : 0.0;
	std::string remain;
	if (total > 0.0) {
		remain = timed ? "-" + formatDuration(std::max(0.0, total - pos) * spt) : "--:--";
		if (timed)
			remain += " of " + formatDuration(total * spt);
	}
	int64_t quarters = c && c->barTicks > 0 ? c->total * 4 / c->barTicks : 0;
	std::string right = (timed ? string::f("  %.0f bpm", 60.0 / (spt * TICKS_PER_QUARTER)) : std::string())
		+ "  " + (quarters == 0 ? std::string("0 bars") : formatBars(quarters)) + string::f("  %d/%d", s.beatsPerBar, s.beatUnit);
	nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
	nvgFillColor(vg, COL_FAINT);
	nvgText(vg, box.size.x - 6.f, 9.5f, right.c_str(), NULL);
	if (!remain.empty()) {
		float bounds[4];
		nvgTextBounds(vg, box.size.x - 6.f, 9.5f, right.c_str(), NULL, bounds);
		nvgFillColor(vg, COL_TEXT);
		nvgText(vg, bounds[0], 9.5f, remain.c_str(), NULL);
	}
}

void TimelineDisplay::drawStrip(NVGcontext* vg) {
	const Song& s = song();
	const CompiledSong* c = songCompiled();
	if (!c)
		return;
	std::shared_ptr<window::Font> bold = APP->window->loadFont(asset::system("res/fonts/Nunito-Bold.ttf"));
	nvgSave(vg);
	if (bold && bold->handle >= 0)
		nvgFontFaceId(vg, bold->handle);
	nvgFontSize(vg, 9.5f);
	nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);

	double pos = module ? (double) module->uiPos : 10.5 * 384.0;
	int current = c->spans.empty() ? -1 : c->spanAt(pos);
	int cue = module ? (int) module->uiCue : -1;
	bool blink = std::fmod(system::getTime(), 0.5) < 0.25;
	double spt = secPerTick();

	for (int i = 0; i < (int) c->spans.size(); i++) {
		const Span& sp = c->spans[i];
		float x0 = xOf((double) sp.start), x1 = xOf((double) sp.end());
		if (x1 < TL_X || x0 > TL_X + TL_W)
			continue;
		const Part& part = s.parts[sp.part];
		NVGcolor col = PART_COLOURS[part.colour & 7];
		float alpha = (module && i != current) ? 0.72f : 1.f;
		if (i == cue && blink)
			alpha = 0.3f;
		nvgSave(vg);
		nvgIntersectScissor(vg, TL_X, STRIP_Y - 1.f, TL_W, STRIP_H + 2.f);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, x0 + 0.5f, STRIP_Y, std::max(1.f, x1 - x0 - 1.f), STRIP_H, 2.f);
		nvgFillColor(vg, withAlpha(col, alpha));
		nvgFill(vg);
		if (i == selSection) {
			nvgStrokeColor(vg, nvgRGB(0xff, 0xff, 0xff));
			nvgStrokeWidth(vg, 1.2f);
			nvgStroke(vg);
		}
		// Repeat dividers
		for (int r = 1; r < sp.repeats; r++) {
			float rx = xOf((double) (sp.start + sp.partTicks * r));
			nvgBeginPath(vg);
			nvgRect(vg, rx - 0.5f, STRIP_Y + 2.f, 1.f, STRIP_H - 4.f);
			nvgFillColor(vg, withAlpha(COL_INK, 0.35f));
			nvgFill(vg);
		}
		nvgIntersectScissor(vg, x0, STRIP_Y, std::max(0.f, x1 - x0 - 3.f), STRIP_H);
		std::string label = partLabel(s, sp.part, "  ");
		if (sp.repeats > 1)
			label += string::f("  x%d", sp.repeats);
		nvgFillColor(vg, COL_INK);
		float labelEnd = nvgText(vg, std::max(x0, TL_X) + 4.5f, STRIP_Y + STRIP_H * 0.5f + 0.5f, label.c_str(), NULL);
		// How long the section lasts at the current tempo, when there is room for it.
		if (spt > 0.0) {
			std::string dur = formatDuration((double) (sp.end() - sp.start) * spt);
			nvgFontSize(vg, 8.5f);
			float tb[4];
			nvgTextBounds(vg, 0.f, 0.f, dur.c_str(), NULL, tb);
			float right = std::min(x1, TL_X + TL_W) - 5.f;
			if (right - (tb[2] - tb[0]) > labelEnd + 5.f) {
				nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, withAlpha(COL_INK, 0.62f));
				nvgText(vg, right, STRIP_Y + STRIP_H * 0.5f + 0.5f, dur.c_str(), NULL);
				nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
			}
			nvgFontSize(vg, 9.5f);
		}
		nvgRestore(vg);
	}
	nvgRestore(vg);
}

void TimelineDisplay::drawRuler(NVGcontext* vg) {
	const Song& s = song();
	View& v = view();
	int64_t len = scopeLen();
	int bar = s.barTicks();
	if (len <= 0 || bar <= 0)
		return;
	float pxPerBar = (float) (bar / v.ticksPerPx);
	int stepBars = 1;
	while (stepBars * pxPerBar < 40.f)
		stepBars *= 2;
	const CompiledSong* c = songCompiled();
	if (!c)
		return;

	nvgSave(vg);
	nvgIntersectScissor(vg, TL_X - 1.f, RULER_Y, TL_W + 2.f, LANES_Y - RULER_Y);
	nvgFontSize(vg, 8.5f);
	nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
	// A mark on each bar line (they start again with every section), then one at the song's end.
	auto mark = [&](int64_t b, int64_t tick, bool numbered) {
		float x = xOf((double) tick);
		bool major = b % stepBars == 0;
		if (!major && pxPerBar < 6.f)
			return;
		nvgBeginPath(vg);
		nvgRect(vg, x - 0.3f, major ? RULER_Y + 2.f : RULER_Y + 8.f, 0.6f, major ? 12.f : 6.f);
		nvgFillColor(vg, COL_GRID2);
		nvgFill(vg);
		if (major && numbered) {
			nvgFillColor(vg, COL_FAINT);
			nvgText(vg, x + 2.5f, RULER_Y + 7.5f, string::f("%d", (int) b + 1).c_str(), NULL);
		}
	};
	double last = tickAt(TL_X + TL_W + 1.f);
	c->eachBar(v.start, last, [&](int64_t b, int64_t tick) { mark(b, tick, true); });
	if ((double) len <= last)
		mark(c->barCount, len, false);
	nvgRestore(vg);
}

static const float TREE_STRENGTH = 0.12f; // how visible the picture behind the lanes is, 0 to 1

void TimelineDisplay::drawLanes(NVGcontext* vg) {
	const Song& s = song();
	const CompiledSong* c = songCompiled();
	View& v = view();
	int64_t len = scopeLen();
	float bottom = LANES_Y + LANE_H * PANEL_LANES;

	// The linoprint tree, pale and very faint, behind the lanes: the whole print,
	// as tall as the lanes, against their right-hand edge, and a second on the left.
	std::shared_ptr<window::Image> tree = APP->window->loadImage(asset::plugin(pluginInstance, "res/bevegelser-tree.png"));
	if (tree && tree->handle >= 0) {
		int iw = 0, ih = 0;
		nvgImageSize(vg, tree->handle, &iw, &ih);
		if (iw > 0 && ih > 0) {
			float ph = bottom - LANES_Y, pw = ph * iw / ih;
			float px = TL_X + TL_W - pw;
			nvgBeginPath(vg);
			nvgRect(vg, px, LANES_Y, pw, ph);
			nvgFillPaint(vg, nvgImagePattern(vg, px, LANES_Y, pw, ph, 0.f, tree->handle, TREE_STRENGTH));
			nvgFill(vg);
			// and again on the left: mirrored, half as big again and set lower, so
			// the two do not match and its foot runs off the bottom of the lanes
			const float grow = 1.5f, down = 46.f, inset = -26.f;
			nvgSave(vg);
			nvgIntersectScissor(vg, TL_X, LANES_Y, TL_W, bottom - LANES_Y);
			nvgTranslate(vg, TL_X + inset + pw * grow, LANES_Y + down);
			nvgScale(vg, -1.f, 1.f);
			nvgBeginPath(vg);
			nvgRect(vg, 0.f, 0.f, pw * grow, ph * grow);
			nvgFillPaint(vg, nvgImagePattern(vg, 0.f, 0.f, pw * grow, ph * grow, 0.f, tree->handle, TREE_STRENGTH));
			nvgFill(vg);
			nvgRestore(vg);
		}
	}

	// Lane separators and the gutter edge
	nvgBeginPath(vg);
	for (int i = laneOffset; i <= laneOffset + PANEL_LANES; i++)
		nvgRect(vg, 2.f, laneTop(i) - 0.3f, box.size.x - 4.f, 0.6f);
	nvgRect(vg, GUTTER_W - 0.3f, LANES_Y, 0.6f, bottom - LANES_Y);
	nvgFillColor(vg, COL_GRID);
	nvgFill(vg);

	// Labels
	nvgFontSize(vg, 9.f);
	nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
	for (int i = laneOffset; i < laneOffset + PANEL_LANES; i++) {
		const Lane& lane = s.lanes[i];
		nvgBeginPath(vg);
		nvgRect(vg, 3.f, laneTop(i) + 9.5f, 1.5f, 8.f);
		nvgFillColor(vg, withAlpha(COL_CV, lane.mute ? 0.25f : 0.8f));
		nvgFill(vg);
		nvgFillColor(vg, withAlpha(COL_DIM, lane.mute ? 0.4f : 1.f));
		nvgText(vg, 7.f, laneTop(i) + LANE_H * 0.5f, lane.name.c_str(), NULL);
	}

	if (!c || len <= 0)
		return;

	nvgSave(vg);
	nvgIntersectScissor(vg, TL_X, LANES_Y, TL_W, bottom - LANES_Y);

	float xStart = std::max(TL_X, xOf(0.0));
	float xEnd = std::min(TL_X + TL_W, xOf((double) len));
	double tickLo = tickAt(xStart), tickHi = tickAt(xEnd);

	// Bar lines, when zoomed in far enough to be useful.
	int bar = s.barTicks();
	if (bar / v.ticksPerPx >= 12.0) {
		nvgBeginPath(vg);
		c->eachBar(tickLo, tickHi, [&](int64_t, int64_t t) {
			if (t > 0)
				nvgRect(vg, xOf((double) t) - 0.3f, LANES_Y, 0.6f, bottom - LANES_Y);
		});
		nvgFillColor(vg, COL_GRID);
		nvgFill(vg);
	}
	// Section boundaries: these are the cell edges.
	nvgBeginPath(vg);
	for (size_t i = 1; i < c->spans.size(); i++) {
		float x = xOf((double) c->spans[i].start);
		for (float y = LANES_Y; y < bottom; y += 3.5f)
			nvgRect(vg, x - 0.3f, y, 0.6f, 1.5f);
	}
	nvgFillColor(vg, COL_GRID2);
	nvgFill(vg);

	for (int i = laneOffset; i < laneOffset + PANEL_LANES; i++) {
		const CompiledLane& l = c->lanes[i];
		float top = laneTop(i);
		float alpha = l.mute ? 0.3f : 1.f;
		if (xEnd <= xStart)
			continue;

		bool bipolar = l.min < 0.f && l.max > 0.f;
		if (bipolar) {
			float zero = -l.min / (l.max - l.min);
			nvgBeginPath(vg);
			nvgRect(vg, xStart, valueY(i, zero) - 0.3f, xEnd - xStart, 0.6f);
			nvgFillColor(vg, COL_GRID2);
			nvgFill(vg);
		}
		// Sample the lane once per pixel. Random cells are drawn as the values
		// the engine will actually play this time round.
		int hint = -1;
		uint32_t salt = module ? module->uiRandomSalt.load() : 0;
		std::vector<Vec> pts;
		pts.reserve((size_t) (xEnd - xStart) + 2);
		for (float x = xStart; x <= xEnd + 0.01f; x += 1.f) {
			// Stop just short of the right edge so the last pixel doesn't pick up the next section.
			double t = std::min(tickAt(x), tickHi - 1e-3);
			pts.push_back(Vec(x, valueY(i, c->cvAt(i, t, &hint, salt))));
		}
		if (pts.size() < 2)
			continue;

		// Shade between the line and the bottom of the lane (or the 0 V line),
		// as a run of simple four-sided pieces so that steps fill correctly.
		float base = bipolar ? valueY(i, -l.min / (l.max - l.min)) : top + 24.f;
		nvgShapeAntiAlias(vg, 0);
		nvgBeginPath(vg);
		size_t run = 0;
		for (size_t k = 1; k < pts.size(); k++) {
			bool flat = pts[k].y == pts[run].y;
			if (flat && k + 1 < pts.size())
				continue;
			// Flat stretch from `run` to k-1 (or to k, at the very end), then the sloping piece to k.
			size_t flatEnd = flat ? k : k - 1;
			if (flatEnd > run && pts[run].y != base) {
				nvgMoveTo(vg, pts[run].x, pts[run].y);
				nvgLineTo(vg, pts[flatEnd].x, pts[run].y);
				nvgLineTo(vg, pts[flatEnd].x, base);
				nvgLineTo(vg, pts[run].x, base);
				nvgClosePath(vg);
			}
			if (!flat) {
				nvgMoveTo(vg, pts[k - 1].x, pts[k - 1].y);
				nvgLineTo(vg, pts[k].x, pts[k].y);
				nvgLineTo(vg, pts[k].x, base);
				nvgLineTo(vg, pts[k - 1].x, base);
				nvgClosePath(vg);
			}
			run = k;
		}
		nvgFillColor(vg, withAlpha(COL_CV, 0.16f * alpha));
		nvgFill(vg);
		nvgShapeAntiAlias(vg, 1);

		nvgBeginPath(vg);
		nvgMoveTo(vg, pts[0].x, pts[0].y);
		for (size_t k = 1; k < pts.size(); k++)
			nvgLineTo(vg, pts[k].x, pts[k].y);
		nvgStrokeColor(vg, withAlpha(COL_CV, alpha));
		nvgStrokeWidth(vg, 1.3f);
		nvgLineJoin(vg, NVG_ROUND);
		nvgStroke(vg);

		// Triggers: a red tick where each pulse fires.
		bool any = false;
		nvgBeginPath(vg);
		for (size_t k = 0; k < l.triggers.size(); k++) {
			int64_t t = l.triggers[k];
			if ((double) t < tickLo - 1.0)
				continue;
			if ((double) t > tickHi)
				break;
			nvgRect(vg, xOf((double) t) + 0.5f, top + 4.f, 2.5f, 20.f);
			any = true;
		}
		if (any) {
			nvgFillColor(vg, withAlpha(COL_GATE, alpha));
			nvgFill(vg);
		}
	}
	nvgRestore(vg);
}

// Outlines the cell under the mouse and the selected cell; a selected ramp
// also gets a handle at each end.
void TimelineDisplay::drawCellOverlays(NVGcontext* vg) {
	const CompiledSong* c = songCompiled();
	if (!module || !c || c->spans.empty())
		return;
	const Song& s = song();
	float bottom = LANES_Y + LANE_H * PANEL_LANES;

	nvgSave(vg);
	nvgIntersectScissor(vg, TL_X - 1.f, LANES_Y, TL_W + 2.f, bottom - LANES_Y);

	int hs = -1, hl = -1;
	bool hover = hovering && drag.mode == DRAG_NONE && hitCell(mousePos, hs, hl);
	bool selected = selCellSection >= 0 && selCellSection < (int) c->spans.size() && selCellLane >= 0;
	if (hover && !(selected && hs == selCellSection && hl == selCellLane)) {
		const Span& sp = c->spans[hs];
		float x0 = xOf((double) sp.start), x1 = xOf((double) sp.end());
		nvgBeginPath(vg);
		nvgRect(vg, x0 + 1.f, laneTop(hl) + 1.5f, x1 - x0 - 2.f, LANE_H - 3.f);
		nvgStrokeColor(vg, nvgRGBA(0xff, 0xff, 0xff, 0x38));
		nvgStrokeWidth(vg, 0.8f);
		nvgStroke(vg);
	}
	if (selected) {
		const Span& sp = c->spans[selCellSection];
		int lane = selCellLane;
		float x0 = xOf((double) sp.start), x1 = xOf((double) sp.end());
		nvgBeginPath(vg);
		nvgRect(vg, x0 + 1.f, laneTop(lane) + 1.5f, x1 - x0 - 2.f, LANE_H - 3.f);
		nvgStrokeColor(vg, nvgRGBA(0xff, 0xff, 0xff, 0xd0));
		nvgStrokeWidth(vg, 0.9f);
		nvgStroke(vg);

		Event cell = cellValue(s, sp.part, lane);
		if (cellType(cell) == CellType::Ramp) {
			float xe = xOf((double) (sp.start + sp.partTicks));
			nvgBeginPath(vg);
			nvgRect(vg, x0 + 1.5f, valueY(lane, clampNorm(cell.from)) - 2.f, 4.f, 4.f);
			nvgRect(vg, xe - 5.5f, valueY(lane, clampNorm(cell.to)) - 2.f, 4.f, 4.f);
			nvgFillColor(vg, nvgRGB(0xff, 0xff, 0xff));
			nvgFill(vg);
		}
	}
	nvgRestore(vg);
}

void TimelineDisplay::drawPlayhead(NVGcontext* vg) {
	double tick = module ? (double) module->uiPos : 10.5 * 384.0;
	float x = xOf(tick);
	if (x < TL_X - 0.5f || x > TL_X + TL_W + 0.5f)
		return;
	float bottom = LANES_Y + LANE_H * PANEL_LANES;
	nvgBeginPath(vg);
	nvgRect(vg, x - 0.5f, RULER_Y, 1.f, bottom - RULER_Y);
	nvgMoveTo(vg, x - 3.75f, RULER_Y);
	nvgLineTo(vg, x + 3.75f, RULER_Y);
	nvgLineTo(vg, x, RULER_Y + 6.f);
	nvgClosePath(vg);
	nvgFillColor(vg, nvgRGB(0xff, 0xff, 0xff));
	nvgFill(vg);
}

void TimelineDisplay::drawTip(NVGcontext* vg) {
	if (tip.empty() || drag.mode == DRAG_NONE)
		return;
	nvgFontSize(vg, 9.5f);
	nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
	float bounds[4];
	nvgTextBounds(vg, 0.f, 0.f, tip.c_str(), NULL, bounds);
	float w = bounds[2] - bounds[0] + 8.f;
	float x = clamp(drag.pos.x + 10.f, 2.f, box.size.x - w - 2.f);
	float y = clamp(drag.pos.y - 16.f, 2.f, box.size.y - 14.f);
	nvgBeginPath(vg);
	nvgRoundedRect(vg, x, y, w, 13.f, 2.f);
	nvgFillColor(vg, nvgRGB(0xff, 0xff, 0xff));
	nvgFill(vg);
	nvgFillColor(vg, COL_INK);
	nvgText(vg, x + 4.f, y + 6.5f, tip.c_str(), NULL);
}
