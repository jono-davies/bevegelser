// Movements — scripted UI self-test. Only compiled in with `make SELFTEST=1`.
// Runs inside Rack: drives the timeline display with simulated mouse and key
// events, checks the song after each step, saves window pictures, then quits.
// Results go to selftest.log in the Rack user folder.
#ifdef MOVEMENTS_SELFTEST

#include <cstdio>
#include "Movements.hpp"
#include "Expander.hpp"
#include "TimelineDisplay.hpp"
#include "core/DefaultSong.hpp"
#include "core/DemoSong.hpp"
#include "core/SongJson.hpp"

using namespace mv;
using namespace tl;

TimelineDisplay* movementsExpanderDisplay(ModuleWidget* w);

struct MovementsSelfTest {
	Movements* m;
	TimelineDisplay* d;
	FILE* log = NULL;
	int failures = 0;
	int checks = 0;
	int frame = 0;
	size_t next = 0;
	int waitUntil = 20;
	double mark = 0.0;
	int64_t sampleFrame = 0;
	float peak[PANEL_LANES] = {};
	float peakX[MAX_EXPANDERS][PANEL_LANES] = {}; // highest voltage seen on each expander output
	TimelineDisplay* mainD = NULL;
	MovementsExpander* x1 = NULL;
	MovementsExpander* x2 = NULL;
	TimelineDisplay* xd1 = NULL;
	TimelineDisplay* xd2 = NULL;

	struct Step {
		int wait; // frames to let pass after this step
		std::function<void()> run;
	};
	std::vector<Step> steps;

	void check(bool ok, const char* what) {
		checks++;
		if (!ok)
			failures++;
		std::fprintf(log, "%s  %s\n", ok ? "ok  " : "FAIL", what);
		std::fflush(log);
	}
	void note(const std::string& s) {
		std::fprintf(log, "--- %s\n", s.c_str());
		std::fflush(log);
	}

	// ---- simulated input ----
	float laneY(int lane) { return d->laneTop(lane) + 13.5f; }
	float stripY() { return STRIP_Y + 7.f; }

	void press(Vec p, int button = GLFW_MOUSE_BUTTON_LEFT) {
		widget::EventContext ctx;
		widget::Widget::ButtonEvent e;
		e.context = &ctx;
		e.pos = p;
		e.button = button;
		e.action = GLFW_PRESS;
		e.mods = 0;
		d->onButton(e);
	}
	void doubleClick(Vec p) {
		press(p);
		widget::EventContext ctx;
		widget::Widget::DoubleClickEvent e;
		e.context = &ctx;
		d->onDoubleClick(e);
	}
	void drag(Vec p, Vec delta) {
		press(p);
		widget::EventContext ctx;
		widget::Widget::DragStartEvent ds;
		ds.context = &ctx;
		ds.button = GLFW_MOUSE_BUTTON_LEFT;
		d->onDragStart(ds);
		float zoom = d->getAbsoluteZoom();
		for (int i = 0; i < 5; i++) {
			widget::Widget::DragMoveEvent dm;
			dm.context = &ctx;
			dm.button = GLFW_MOUSE_BUTTON_LEFT;
			dm.mouseDelta = delta.mult(zoom / 5.f);
			d->onDragMove(dm);
		}
		widget::Widget::DragEndEvent de;
		de.context = &ctx;
		de.button = GLFW_MOUSE_BUTTON_LEFT;
		d->onDragEnd(de);
	}
	void key(int k, const std::string& name, int mods) {
		widget::EventContext ctx;
		widget::Widget::HoverKeyEvent e;
		e.context = &ctx;
		e.pos = d->mousePos;
		e.key = k;
		e.scancode = 0;
		e.keyName = name;
		e.action = GLFW_PRESS;
		e.mods = mods;
		d->onHoverKey(e);
	}

	// ---- menus ----
	ui::Menu* topMenu() {
		for (auto it = APP->scene->children.rbegin(); it != APP->scene->children.rend(); ++it) {
			ui::MenuOverlay* o = dynamic_cast<ui::MenuOverlay*>(*it);
			if (!o)
				continue;
			for (widget::Widget* c : o->children) {
				ui::Menu* menu = dynamic_cast<ui::Menu*>(c);
				if (menu)
					return menu;
			}
		}
		return NULL;
	}
	void closeMenus() {
		for (widget::Widget* c : APP->scene->children) {
			ui::MenuOverlay* o = dynamic_cast<ui::MenuOverlay*>(c);
			if (o)
				o->requestDelete();
		}
	}
	ui::MenuItem* findItem(ui::Menu* menu, const std::string& text) {
		if (!menu)
			return NULL;
		for (widget::Widget* c : menu->children) {
			ui::MenuItem* item = dynamic_cast<ui::MenuItem*>(c);
			if (item && item->text == text)
				return item;
		}
		return NULL;
	}
	// Build every submenu once, to make sure none of them crash.
	int openAllSubmenus(ui::Menu* menu) {
		int n = 0;
		if (!menu)
			return 0;
		for (widget::Widget* c : menu->children) {
			ui::MenuItem* item = dynamic_cast<ui::MenuItem*>(c);
			if (!item)
				continue;
			ui::Menu* child = item->createChildMenu();
			if (child) {
				n++;
				delete child;
			}
		}
		return n;
	}
	// Choose `leaf` inside the submenu `parent` of the open menu.
	bool chooseSub(const std::string& parent, const std::string& leaf) {
		ui::MenuItem* item = findItem(topMenu(), parent);
		if (!item)
			return false;
		ui::Menu* child = item->createChildMenu();
		if (!child)
			return false;
		ui::MenuItem* target = findItem(child, leaf);
		bool ok = target != NULL;
		if (target)
			target->doAction();
		delete child;
		return ok;
	}
	bool choose(const std::string& text) {
		ui::MenuItem* item = findItem(topMenu(), text);
		if (!item)
			return false;
		item->doAction();
		return true;
	}

	void shot(const std::string& name) {
		APP->window->screenshot(asset::user(name + ".png"));
	}
	void pulse(int param) {
		m->params[param].setValue(1.f);
		int p = param;
		Movements* mod = m;
		pending.push_back([=]() { mod->params[p].setValue(0.f); });
	}
	std::vector<std::function<void()>> pending;

	std::string songDump() {
		json_t* j = songToJson(m->song);
		char* s = json_dumps(j, JSON_SORT_KEYS);
		std::string out = s ? s : "";
		std::free(s);
		json_decref(j);
		return out;
	}

	void add(int wait, std::function<void()> fn) {
		Step s;
		s.wait = wait;
		s.run = fn;
		steps.push_back(s);
	}

	MovementsSelfTest(Movements* module, TimelineDisplay* display) : m(module), d(display) {
		log = std::fopen(asset::user("selftest.log").c_str(), "w");
		build();
	}

	// ---- cells ----
	// A point inside a cell: `frac` of the way across the section.
	Vec cellPos(int section, int lane, float frac = 0.5f) {
		const CompiledSong* c = m->compiled.get();
		const Span& sp = c->spans[section];
		return Vec(d->xOf((double) sp.start + (double) (sp.end() - sp.start) * frac), laneY(lane));
	}
	Event cell(int part, int lane) { return cellValue(m->song, part, lane); }
	bool near(float a, float b, float eps = 0.011f) { return std::fabs(a - b) < eps; }
	void rightClickCell(int section, int lane) { press(cellPos(section, lane), GLFW_MOUSE_BUTTON_RIGHT); }

	void build() {
		const int BAR = 384;

		add(3, [=]() {
			note("a new module: five lettered sections, eight numbered lanes at 0 V");
			check(m->song.parts.size() == 5 && m->song.sections.size() == 5, "five sections");
			bool blank = true, named = false, numbered = true;
			for (int p = 0; p < 5; p++) {
				named = named || !m->song.parts[p].name.empty();
				for (int l = 0; l < NUM_LANES; l++)
					blank = blank && cellType(cell(p, l)) == CellType::Hold && cell(p, l).to == 0.f;
			}
			for (int l = 0; l < NUM_LANES; l++)
				numbered = numbered && m->song.lanes[l].name == std::to_string(l + 1) && m->song.lanes[l].kind == LaneKind::CV;
			check(blank, "every lane is flat at 0 V in every section");
			check(!named, "sections have letters only, no names");
			check(numbered, "lanes are labelled 1 to 8");
			check(m->compiled->total == 40 * BAR, "the song is 40 bars");
			shot("shot-1-blank");
		});

		add(2, [=]() {
			note("quick min / max: double-click a cell");
			doubleClick(cellPos(1, 1));
			check(cell(1, 1).to == 1.f && cellType(cell(1, 1)) == CellType::Hold, "double-click sets B lane 2 to max");
			check(near(m->compiled->cvAt(1, 10.0 * BAR), 1.f) && near(m->compiled->cvAt(1, 4.0 * BAR), 0.f) && near(m->compiled->cvAt(1, 17.0 * BAR), 0.f),
				"only section B changes");
			check(d->selCellSection == 1 && d->selCellLane == 1, "the cell is selected");
			doubleClick(cellPos(1, 1));
			check(cell(1, 1).to == 0.f, "double-click again mutes it (back to min)");
			APP->history->undo();
			check(cell(1, 1).to == 1.f, "undo");
			APP->history->redo();
			check(cell(1, 1).to == 0.f, "redo");
		});
		add(2, [=]() {
			note("drag a cell up and down to set its value");
			drag(cellPos(0, 0), Vec(0.f, -10.5f));
			check(near(cell(0, 0).to, 0.5f), "dragging up half the lane height sets 5 V");
			check(near(m->compiled->cvAt(0, 2.0 * BAR), 0.5f), "and the output follows");
			drag(cellPos(0, 0), Vec(30.f, 0.f));
			check(near(cell(0, 0).to, 0.5f), "sideways dragging does nothing");
			APP->history->undo();
			check(cell(0, 0).to == 0.f, "undo restores 0 V");
			APP->history->redo();
		});
		add(2, [=]() {
			note("cell menu: Min, Max, type");
			rightClickCell(2, 0);
			check(topMenu() != NULL, "right-click on a cell opens its menu");
			check(openAllSubmenus(topMenu()) >= 1, "its submenus build");
			check(choose("Max"), "Max exists");
			check(cell(2, 0).to == 1.f, "Max sets the top of the range");
			check(choose("Min"), "Min exists");
			check(cell(2, 0).to == 0.f, "Min sets the bottom of the range");
			check(choose("Ramp"), "Ramp exists");
			Event e = cell(2, 0);
			check(cellType(e) == CellType::Ramp && e.from == 0.f && e.to == 1.f, "a ramp from 0 V goes up to max");
			check(e.start == 0 && e.length == WHOLE_LENGTH, "it spans the whole section");
			check(near(m->compiled->cvAt(0, 20.0 * BAR), 0.5f), "half way through C the ramp is half way up");
			closeMenus();
		});
		add(2, [=]() {
			note("ramp: start, end, curve");
			rightClickCell(2, 0);
			check(openAllSubmenus(topMenu()) >= 4, "a ramp's menu has start, end and curve");
			check(chooseSub("Curve", "S-curve"), "Curve > S-curve exists");
			check(cell(2, 0).sCurve, "S-curve is applied");
			check(curveText(cell(2, 0)) == "S-curve", "and is named S-curve");
			check(chooseSub("Curve", "Logarithmic"), "Curve > Logarithmic exists");
			check(!cell(2, 0).sCurve && near(cell(2, 0).curve, -0.5f), "logarithmic is applied, at the medium setting");
			check(m->compiled->cvAt(0, 20.0 * BAR) > 0.6f, "half way through, a logarithmic ramp is well past half way up (fast start)");
			check(chooseSub("Curve", "Exponential"), "Curve > Exponential exists");
			check(!cell(2, 0).sCurve && near(cell(2, 0).curve, 0.5f), "exponential is applied, keeping how steep it was");
			check(m->compiled->cvAt(0, 20.0 * BAR) < 0.15f, "half way through, an exponential ramp has barely risen (slow start)");
			check(curveText(cell(2, 0)) == "Exponential 50%", "and is named Exponential 50%");
			closeMenus();
			rightClickCell(2, 0);
			check(chooseSub("Curve", "Steep"), "an exponential ramp's Curve menu offers how steep");
			check(near(cell(2, 0).curve, 0.75f), "Steep is 75%");
			check(chooseSub("Curve", "Linear"), "Curve > Linear exists");
			check(cell(2, 0).curve == 0.f && near(m->compiled->cvAt(0, 20.0 * BAR), 0.5f), "linear is a straight line again");
			check(chooseSub("Curve", "Exponential"), "back to exponential");
			check(choose("Swap start and end"), "Swap exists");
			check(cell(2, 0).from == 1.f && cell(2, 0).to == 0.f, "start and end swap");
			closeMenus();
		});
		add(2, [=]() {
			drag(cellPos(2, 0, 0.2f), Vec(0.f, 10.5f));
			check(near(cell(2, 0).from, 0.5f) && cell(2, 0).to == 0.f, "dragging the left half sets the start value");
			drag(cellPos(2, 0, 0.8f), Vec(0.f, -21.f));
			check(near(cell(2, 0).to, 1.f) && near(cell(2, 0).from, 0.5f), "dragging the right half sets the end value");
			check(cellType(cell(2, 0)) == CellType::Ramp, "it is still a ramp");
		});
		add(2, [=]() {
			note("a new ramp joins the sections either side of it");
			const Event b0 = cell(1, 2), c0 = cell(2, 2), d0 = cell(3, 2);
			auto back = [=]() {
				auto same = [](const Event& a, const Event& b) { return a.type == b.type && a.from == b.from && a.to == b.to; };
				return same(cell(1, 2), b0) && same(cell(2, 2), c0) && same(cell(3, 2), d0);
			};
			auto hold = [=](int section, float pixels) {
				rightClickCell(section, 2);
				choose("Min");
				closeMenus();
				drag(cellPos(section, 2), Vec(0.f, -pixels));
			};
			auto ramp = [=]() {
				rightClickCell(2, 2);
				choose("Min");
				closeMenus();
				rightClickCell(2, 2);
				bool chosen = choose("Ramp");
				closeMenus();
				return chosen;
			};
			hold(1, 6.3f);
			hold(3, 14.7f);
			check(near(cell(1, 2).to, 0.3f) && near(cell(3, 2).to, 0.7f), "B and D of lane 3 hold 3 V and 7 V");
			check(ramp() && cellType(cell(2, 2)) == CellType::Ramp && near(cell(2, 2).from, 0.3f) && near(cell(2, 2).to, 0.7f), "a ramp added in C between them goes from B's voltage to D's");
			hold(3, 0.f);
			check(ramp() && near(cell(2, 2).from, 0.3f) && cell(2, 2).to == 0.f, "with 0 V after it, it comes down from B's voltage to 0 V");
			hold(1, 0.f);
			check(ramp() && cell(2, 2).from == 0.f && cell(2, 2).to == 1.f, "with 0 V either side it goes up from 0 V to max");
			hold(3, 14.7f);
			check(ramp() && cell(2, 2).from == 0.f && near(cell(2, 2).to, 0.7f), "with a voltage only after it, it goes up from 0 V to that");
			for (int i = 0; i < 40 && !back(); i++)
				APP->history->undo();
			check(back(), "undo puts the three cells back");
		});
		add(2, [=]() {
			note("trigger");
			rightClickCell(3, 4);
			check(choose("Trigger"), "Trigger exists");
			check(cellType(cell(3, 4)) == CellType::Trigger, "D lane 5 is a trigger");
			const std::vector<int64_t>& t = m->compiled->lanes[4].triggers;
			check(t.size() == 1 && t[0] == 24 * BAR, "one pulse, as section D starts");
			closeMenus();
		});
		add(2, [=]() {
			drag(cellPos(3, 4), Vec(0.f, -15.f));
			check(cellType(cell(3, 4)) == CellType::Trigger, "dragging a trigger leaves it alone");
			rightClickCell(3, 4);
			check(choose("Gate"), "Gate exists");
			check(cellType(cell(3, 4)) == CellType::Hold && cell(3, 4).to == 0.f, "back to a gate at 0 V");
			check(m->compiled->lanes[4].triggers.empty(), "no pulse any more");
			check(choose("Trigger"), "and to a trigger again");
			closeMenus();
		});
		add(2, [=]() {
			note("random cells");
			rightClickCell(4, 6);
			check(choose("Random"), "Random exists");
			Event e = cell(4, 6);
			check(cellType(e) == CellType::Random && e.from == 0.f && e.to == 1.f && e.randomEvery == 1 && !e.randomSmooth &&
				e.quantise == Quantise::Off && !e.randomRepeat,
				"a new random cell covers the lane's range, stepped, a new value every clock pulse");
			closeMenus();
		});
		add(2, [=]() {
			rightClickCell(4, 6);
			check(openAllSubmenus(topMenu()) >= 5, "a random cell's menu has lowest, highest, rate, movement and quantise");
			const mv::CompiledSong* c = m->compiled.get();
			double start = (double) c->spans[4].start;
			uint32_t salt = m->uiRandomSalt;
			int changes = 0;
			for (int p = 1; p < 32; p++)
				if (c->cvAt(6, start + p * 24.0, nullptr, salt) != c->cvAt(6, start + (p - 1) * 24.0, nullptr, salt))
					changes++;
			check(changes >= 29, "it gives a new value on every clock pulse");
			check(chooseSub("New value", "Every 4 clock pulses"), "New value > Every 4 clock pulses exists");
			check(cell(4, 6).randomEvery == 4, "the rate is applied");
			c = m->compiled.get();
			check(c->cvAt(6, start + 1.0, nullptr, salt) == c->cvAt(6, start + 95.0, nullptr, salt) &&
				c->cvAt(6, start + 1.0, nullptr, salt) != c->cvAt(6, start + 97.0, nullptr, salt),
				"now one value lasts four pulses (a quarter note)");
			check(chooseSub("Quantise", "Octaves"), "Quantise > Octaves exists");
			c = m->compiled.get();
			bool whole = true;
			for (int p = 0; p < 64; p++) {
				float volts = 10.f * c->cvAt(6, start + p * 24.0, nullptr, salt);
				whole = whole && std::fabs(volts - std::round(volts)) < 1e-3f;
			}
			check(whole, "every value is now a whole number of volts");
			check(choose("Same values every time"), "Same values every time exists");
			check(cell(4, 6).randomRepeat, "and is switched on");
			c = m->compiled.get();
			check(c->cvAt(6, start + 1.0, nullptr, 1) == c->cvAt(6, start + 1.0, nullptr, 2), "then the values no longer depend on which play it is");
			closeMenus();
		});
		add(2, [=]() {
			drag(cellPos(4, 6, 0.2f), Vec(0.f, -10.5f));
			check(near(cell(4, 6).from, 0.5f) && cell(4, 6).to == 1.f, "dragging the left half of a random cell sets its lowest value");
			drag(cellPos(4, 6, 0.8f), Vec(0.f, 4.2f));
			check(near(cell(4, 6).to, 0.8f) && cellType(cell(4, 6)) == CellType::Random, "and the right half its highest");
			rightClickCell(4, 7);
			check(choose("Random"), "a second random cell");
			closeMenus();
			rightClickCell(4, 7);
			check(chooseSub("Movement", "Smooth"), "Movement > Smooth exists");
			check(chooseSub("New value", "Every 8 clock pulses"), "(every 8 pulses)");
			const mv::CompiledSong* c = m->compiled.get();
			double start = (double) c->spans[4].start;
			float biggest = 0.f;
			for (double t = 0.0; t < 8.0 * BAR - 1.0; t += 1.0)
				biggest = std::max(biggest, std::fabs(c->cvAt(7, start + t + 1.0, nullptr, 5) - c->cvAt(7, start + t, nullptr, 5)));
			check(cell(4, 7).randomSmooth && biggest < 0.02f && biggest > 0.f, "a smooth one glides: no jumps");
			closeMenus();
		});
		add(2, [=]() {
			note("keyboard: copy, paste, reset");
			press(cellPos(0, 0));
			check(d->selCellSection == 0 && d->selCellLane == 0, "click selects a cell");
			key(GLFW_KEY_C, "c", RACK_MOD_CTRL);
			d->mousePos = cellPos(4, 2);
			key(GLFW_KEY_V, "v", RACK_MOD_CTRL);
			check(near(cell(4, 2).to, 0.5f), "paste puts the copied value in the cell under the mouse");
			check(d->selCellSection == 4 && d->selCellLane == 2, "and selects it");
			key(GLFW_KEY_DELETE, "", 0);
			check(cell(4, 2).to == 0.f, "Delete resets the cell to 0 V");
			check(m->song.sections.size() == 5, "without deleting anything else");
		});
		add(2, [=]() {
			// bring the display into the window, so that a place in it is a place Rack can send a key to
			const Vec at = d->getAbsoluteOffset(cellPos(0, 0));
			APP->scene->rackScroll->offset = APP->scene->rackScroll->offset.plus(at.minus(Vec(300.f, 300.f)));
		});
		add(4, [=]() {
			note("keyboard, by Rack's own routing: the key goes to whatever is under the mouse");
			// Whatever is on the clipboard is put back after, in case a key goes to the module and not the display.
			const char* held = glfwGetClipboardString(APP->window->win);
			const std::string clip = held ? held : "";
			const Vec from = d->getAbsoluteOffset(cellPos(0, 0)), to = d->getAbsoluteOffset(cellPos(4, 2));
			d->selCellSection = d->selCellLane = -1;
			d->clipboardFull = false;
			APP->event->handleHover(from, Vec(0.f, 0.f));
			APP->event->handleButton(from, GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0);
			APP->event->handleButton(from, GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 0);
			const bool selected = d->selCellSection == 0 && d->selCellLane == 0;
			check(selected, string::f("a real click at (%.0f, %.0f) in the window selects the cell", from.x, from.y).c_str());
			const bool copied = APP->event->handleKey(from, GLFW_KEY_C, glfwGetKeyScancode(GLFW_KEY_C), GLFW_PRESS, RACK_MOD_CTRL);
			check(copied && d->clipboardFull, "the copy key, sent through Rack, reaches the display and copies the cell");
			APP->event->handleHover(to, Vec(0.f, 0.f));
			const bool pasted = APP->event->handleKey(to, GLFW_KEY_V, glfwGetKeyScancode(GLFW_KEY_V), GLFW_PRESS, RACK_MOD_CTRL);
			check(pasted && near(cell(4, 2).to, cell(0, 0).to) && cell(0, 0).to > 0.1f, string::f("the paste key, sent through Rack, pastes into the cell under the mouse (%.2f there, %.2f copied)", cell(4, 2).to, cell(0, 0).to).c_str());
			const char* now = glfwGetClipboardString(APP->window->win);
			const bool untouched = clip == (now ? now : "");
			check(untouched, "and the system clipboard is as it was: the module did not take the keys");
			if (!untouched)
				glfwSetClipboardString(APP->window->win, clip.c_str());
			// Delete, only if the keys are reaching the display: Rack's module would take it as "delete me"
			if (copied && pasted) {
				const int64_t id = m->id;
				APP->event->handleKey(to, GLFW_KEY_C, glfwGetKeyScancode(GLFW_KEY_C), GLFW_RELEASE, RACK_MOD_CTRL);
				APP->event->handleKey(to, GLFW_KEY_V, glfwGetKeyScancode(GLFW_KEY_V), GLFW_RELEASE, RACK_MOD_CTRL);
				const bool deleted = APP->event->handleKey(to, GLFW_KEY_DELETE, glfwGetKeyScancode(GLFW_KEY_DELETE), GLFW_PRESS, 0);
				const bool held = APP->event->handleKey(to, GLFW_KEY_DELETE, glfwGetKeyScancode(GLFW_KEY_DELETE), GLFW_REPEAT, 0);
				const bool here = APP->engine->getModule(id) == m;
				if (here)
					APP->event->handleKey(to, GLFW_KEY_DELETE, glfwGetKeyScancode(GLFW_KEY_DELETE), GLFW_RELEASE, 0);
				check(deleted && held && here && cell(4, 2).to == 0.f && m->song.sections.size() == 5, "Delete, sent through Rack and held, resets the pasted cell and the module is still there");
				// with the mouse off the display the keys are not the display's
				widget::EventContext ctx;
				widget::Widget::LeaveEvent leave;
				leave.context = &ctx;
				d->onLeave(leave);
				widget::Widget::SelectKeyEvent sk;
				sk.context = &ctx;
				sk.key = GLFW_KEY_DELETE;
				sk.action = GLFW_PRESS;
				sk.mods = 0;
				d->selectCell(0, 0);
				d->onSelectKey(sk);
				check(!sk.isConsumed() && cell(0, 0).to > 0.1f, "with the mouse off the display, Delete is left for whatever the mouse is over");
			}
			d->mousePos = cellPos(4, 2);
			d->selectCell(4, 2);
			key(GLFW_KEY_DELETE, "", 0);
			check(cell(4, 2).to == 0.f && m->song.sections.size() == 5, "the cell is put back");
		});
		add(2, [=]() {
			note("sixty-four sections");
			for (int i = 0; i < 70; i++)
				d->insertNewSection((int) m->song.sections.size(), (int) m->song.sections.size() - 1);
			check(m->song.sections.size() == 64 && m->song.parts.size() == 64, string::f("sections can be added up to sixty-four, each with a letter, and no further (%d sections, %d letters)", (int) m->song.sections.size(), (int) m->song.parts.size()).c_str());
			check(partLabel(m->song, 15) == "P" && partLabel(m->song, 16) == "Q" && partLabel(m->song, 26) == "AA" && partLabel(m->song, 63) == "BL", "after P comes Q, after Z comes AA, and the last is BL");
		});
		add(4, [=]() {
			check(m->compiled && m->compiled->spans.size() == 64 && m->compiled->spans[63].part == 63, "the song of sixty-four is what plays");
			shot("shot-9-sixty-four");
		});
		add(3, [=]() {
			for (int i = 0; i < 200 && m->song.sections.size() > 5; i++)
				APP->history->undo();
			check(m->song.sections.size() == 5 && m->song.parts.size() == 5, "undo takes them away again");
		});
		add(2, [=]() {
			rightClickCell(0, 0);
			check(choose("Use this in every section"), "Use this in every section exists");
			bool all = true;
			for (int p = 0; p < 5; p++)
				all = all && cellType(cell(p, 0)) == CellType::Hold && near(cell(p, 0).to, 0.5f);
			check(all, "lane 1 is 5 V in all five sections");
			APP->history->undo();
			check(cellType(cell(2, 0)) == CellType::Ramp, "undo brings the ramp in C back");
			closeMenus();
		});
		add(2, [=]() {
			note("lane menu");
			press(Vec(10.f, laneY(0)), GLFW_MOUSE_BUTTON_RIGHT);
			check(topMenu() != NULL, "right-click on a lane label opens a menu");
			check(openAllSubmenus(topMenu()) >= 3, "lane submenus build");
			check(chooseSub("Range", "-5 to +5 V"), "Range > -5 to +5 V exists");
			check(m->song.lanes[0].min == -5.f && m->song.lanes[0].max == 5.f, "range is applied");
			check(near(cell(0, 0).to, 1.f), "the 5 V cell is still 5 V");
			check(near(cell(1, 0).to, 0.5f), "untouched cells are still 0 V");
			APP->history->undo();
			check(m->song.lanes[0].max == 10.f && near(cell(0, 0).to, 0.5f), "undo restores the range");
			closeMenus();
		});
		add(2, [=]() {
			press(Vec(10.f, laneY(7)), GLFW_MOUSE_BUTTON_RIGHT);
			check(choose("Set all to Max"), "Set all to Max exists");
			bool all = true;
			for (int p = 0; p < 5; p++)
				all = all && cell(p, 7).to == 1.f;
			check(all, "lane 8 is at max in every section");
			check(choose("Set all to Min"), "Set all to Min exists");
			check(cell(3, 7).to == 0.f, "and back to min");
			closeMenus();
			doubleClick(Vec(10.f, laneY(2)));
			check(topMenu() != NULL, "double-click on a lane label opens the rename box");
			closeMenus();
		});
		add(3, [=]() { shot("shot-2-edited"); });

		add(2, [=]() {
			note("sections");
			press(Vec(cellPos(1, 0).x, stripY()), GLFW_MOUSE_BUTTON_RIGHT);
			check(topMenu() != NULL, "right-click on a section opens a menu");
			check(d->selSection == 1, "the section is selected");
			check(openAllSubmenus(topMenu()) >= 5, "section submenus build");
			check(chooseSub("Repeats", "x2"), "Repeats > x2 exists");
			check(m->song.sections[1].repeats == 2 && m->compiled->total == 48 * BAR, "B plays twice: 48 bars");
			check(chooseSub("Length", "1/2 bar"), "Length > 1/2 bar exists");
			check(partQuarters(m->song.parts[1]) == 2 && m->compiled->total == 33 * BAR, "B is half a bar, twice: 33 bars");
			check(chooseSub("Length", "1/4 bar"), "Length > 1/4 bar exists");
			check(partQuarters(m->song.parts[1]) == 1 && m->compiled->total == 32 * BAR + BAR / 2 && m->compiled->barCount == 34,
				"B is a quarter of a bar, twice: 32 1/2 bars, and a bar line at the start of each");
			check(chooseSub("Length", "4 bars"), "Length > 4 bars exists");
			check(m->song.parts[1].bars == 4 && m->compiled->total == 40 * BAR, "B is 4 bars: 40 bars again");
			// Copy settings from A: a one-time copy that keeps this section's own letter and name.
			m->song.parts[0].name = "INTRO";
			setCellHold(cellRef(m->song, 0, 5), 0.75f);
			m->songChanged();
			press(Vec(cellPos(1, 0).x, stripY()), GLFW_MOUSE_BUTTON_RIGHT);
			check(chooseSub("Copy settings from", "A  INTRO"), "Copy settings from > A exists");
			check(cellValue(m->song, 1, 5).to == 0.75f, "B now has A's settings");
			check(m->song.sections[1].part == 1 && m->song.parts.size() == 5 && m->song.parts[1].name.empty()
				&& m->song.parts[1].bars == 4, "B keeps its own letter, has no name, and keeps its length");
			closeMenus();
		});
		add(2, [=]() {
			doubleClick(cellPos(1, 5));
			check(cellValue(m->song, 1, 5).to == 0.f && cellValue(m->song, 0, 5).to == 0.75f,
				"changing B afterwards leaves A alone");
			APP->history->undo();
			APP->history->undo();
			check(cellValue(m->song, 1, 5).to == 0.f, "undo");
			m->song.parts[0].name = "";
			setCellHold(cellRef(m->song, 0, 5), 0.f);
			m->songChanged();
			closeMenus();
		});
		add(2, [=]() {
			doubleClick(Vec(cellPos(0, 0).x, stripY()));
			check(topMenu() != NULL, "double-click on a section opens the name box");
			closeMenus();
			float from = cellPos(0, 0).x, to = cellPos(2, 0).x;
			drag(Vec(from, stripY()), Vec(to - from, 0.f));
			bool inOrder = true;
			for (int i = 0; i < 5; i++)
				inOrder &= m->song.sections[i].part == i;
			check(m->song.parts[0].bars == 4 && m->song.parts[2].bars == 8 && inOrder,
				"dragging a section reorders the song, and the letters still run A to E");
			APP->history->undo();
			check(m->song.parts[0].bars == 8 && m->song.parts[1].bars == 4, "undo restores the order");
		});
		add(2, [=]() {
			// Insert before and after: each new section has its own letter and is independent.
			press(Vec(cellPos(1, 0).x, stripY()), GLFW_MOUSE_BUTTON_RIGHT);
			check(choose("Insert section after"), "Insert section after exists");
			bool inOrder = m->song.sections.size() == 6 && m->song.parts.size() == 6;
			for (int i = 0; i < 6 && inOrder; i++)
				inOrder = m->song.sections[i].part == i;
			check(inOrder, "six sections lettered A to F, none twice");
			check(m->song.parts[2].bars == 4 && m->song.parts[1].bars == 4, "the new C is as long as B");
			check(d->selSection == 2, "and it is selected");
		});
		add(2, [=]() {
			doubleClick(cellPos(2, 3));
			check(cellValue(m->song, 2, 3).to == 1.f, "double-click sets lane 4 to max in the new section");
			bool others = true;
			for (int p = 0; p < 6; p++) {
				if (p != 2)
					others &= cellValue(m->song, p, 3).to == 0.f;
			}
			check(others, "and no other section changes");
			APP->history->undo();
			press(Vec(cellPos(0, 0).x, stripY()), GLFW_MOUSE_BUTTON_RIGHT);
			check(choose("Insert section before"), "Insert section before exists");
			check(m->song.sections.size() == 7 && m->song.sections[0].part == 0 && m->song.sections[6].part == 6
				&& m->song.parts[1].bars == 8, "inserted at the front as A; the old A is now B");
			APP->history->undo();
			APP->history->undo();
			check(m->song.sections.size() == 5 && m->song.parts.size() == 5, "undo twice: five sections again");
		});
		add(2, [=]() {
			// With a custom name in the song, letters are left alone.
			m->song.parts[3].name = "DROP";
			m->songChanged();
			press(Vec(cellPos(0, 0).x, stripY()), GLFW_MOUSE_BUTTON_RIGHT);
			check(choose("Insert section after"), "insert with a named section in the song");
			check(m->song.sections[1].part == 5 && m->song.sections[2].part == 1 && m->song.parts[3].name == "DROP",
				"the new section is F; nothing else is re-lettered");
			APP->history->undo();
			m->song.parts[3].name = "";
			m->songChanged();
			check(m->song.sections.size() == 5, "back to five");
		});
		add(2, [=]() {
			press(Vec(cellPos(4, 0).x, stripY()), GLFW_MOUSE_BUTTON_RIGHT);
			// An older song where two sections share a letter: A B C D A.
			m->song.sections[4].part = 0;
			relabelParts(m->song);
			m->songChanged();
			closeMenus();
			press(Vec(cellPos(4, 0).x, stripY()), GLFW_MOUSE_BUTTON_RIGHT);
			check(choose("Copy to a new letter"), "Copy to a new letter exists");
			check(m->song.parts.size() == 5 && m->song.sections[4].part == 4, "the last section becomes E again");
			check(m->song.parts[4].events.size() == (size_t) NUM_LANES, "with its own full set of cells");
			press(Vec(cellPos(4, 0).x, stripY()), GLFW_MOUSE_BUTTON_RIGHT);
			check(choose("Delete section"), "Delete section exists");
			check(m->song.sections.size() == 4 && m->song.parts.size() == 4, "the section is removed");
			closeMenus();
		});

		add(4, [=]() {
			note("transport, on the example song");
			m->song = makeExampleSong();
			m->songChanged();
			d->selSection = d->selCellSection = d->selCellLane = -1;
		});
		add(6, [=]() {
			check(m->compiled->total == 40 * BAR, "example song is 40 bars");
			press(Vec(d->xOf(8 * BAR), RULER_Y + 6.f));
		});
		add(6, [=]() {
			check(m->uiPos == 8.0 * BAR, "clicking the ruler moves the playhead when stopped");
			check(!m->uiRunning, "still stopped");
			pulse(Movements::RUN_PARAM);
		});
		add(40, [=]() {});
		add(3, [=]() {
			check(m->uiRunning && m->uiStarted, "RUN starts playback on the internal tempo");
			check(m->uiPos > 8.0 * BAR + 100.0, "the playhead advances");
			mark = m->uiPos;
			check(m->uiSection == 1, "playing section B");
			check(near(m->outputs[Movements::LANE_OUTPUT + 0].getVoltage(), 8.f), "VOL holds 8 V");
			check(near(m->outputs[Movements::LANE_OUTPUT + 2].getVoltage(), 10.f), "DRUM is at max");
			check(near(m->outputs[Movements::LANE_OUTPUT + 7].getVoltage(), -2.f), "PAN is -2 V");
			check(near(m->outputs[Movements::LANE_OUTPUT + 5].getVoltage(), 0.f), "FILL is 0 V");
			check(near(m->outputs[Movements::POLY_OUTPUT].getVoltage(0), 8.f) && near(m->outputs[Movements::POLY_OUTPUT].getVoltage(7), -2.f),
				"POLY matches the lanes");
			check(m->lights[Movements::RUN_LIGHT].getBrightness() > 0.5f, "RUN light is on");
			check(near(m->lights[Movements::LANE_LIGHT + 0].getBrightness(), 0.8f, 0.05f), "lane 1 light shows the level");
			check(std::fabs(m->uiSecPerTick - 60.f / (120.f * 96.f)) < 1e-7f, "tempo is known, so times can be shown");
			shot("shot-3-playing");
			pulse(Movements::LOOP_PARAM);
			pulse(Movements::NEXT_PARAM);
		});
		add(6, [=]() {});
		add(3, [=]() {
			check(m->uiPos > mark, "still advancing");
			check(m->uiLoop, "LOOP button holds the section");
			check(m->uiCue == 2, "PART > cues the next section");
			doubleClick(cellPos(3, 5));
			check(cell(3, 5).to == 1.f, "cells can be edited while playing");
			pulse(Movements::LOOP_PARAM);
			for (int k = 0; k < PANEL_LANES; k++)
				peak[k] = 0.f;
			pulse(Movements::RESET_PARAM);
		});
		add(8, [=]() {});
		add(3, [=]() {
			check(m->uiPos < 300.0, "RESET returns to the start");
			check(m->uiCue == -1 && !m->uiLoop, "and clears the cue; LOOP is off");
			check(near(peak[4], 10.f), "the SWCH trigger pulsed to 10 V as section A started");
			check(peak[5] == 0.f, "FILL, with no trigger in A, did not");
			check(near(m->outputs[Movements::LANE_OUTPUT + 4].getVoltage(), 0.f), "SWCH is back at 0 V after the pulse");
			pulse(Movements::RUN_PARAM);
		});
		add(6, [=]() {});
		add(2, [=]() {
			check(!m->uiRunning, "RUN stops playback");
		});

		// A clock source with a start/stop button, patched to CLOCK, RESET and RUN,
		// sending RUN in each of the three ways such modules do. Played sample by
		// sample here, so the timing is exact.
		add(4, [=]() {
			note("RUN input from a clock module's start/stop button");
			check(m->runMode == Movements::RUN_AUTO, "RUN input is automatic by default");
			const float SR = 44100.f;
			Module::ProcessArgs args;
			args.sampleRate = SR;
			args.sampleTime = 1.f / SR;
			Input& clockIn = m->inputs[Movements::CLOCK_INPUT];
			Input& resetIn = m->inputs[Movements::RESET_INPUT];
			Input& runIn = m->inputs[Movements::RUN_INPUT];
			clockIn.channels = resetIn.channels = runIn.channels = 1;
			clockIn.setVoltage(0.f);
			resetIn.setVoltage(0.f);
			runIn.setVoltage(0.f);

			// style 0: gate high while running. 1: one 200 ms pulse on start only.
			// 2: a 5 ms pulse on start and another on stop.
			// lead: how many samples the clock's first pulse arrives before (+) or after (-) RUN and RESET.
			auto play = [&](int style, bool running, float seconds, bool edgeNow, int lead) {
				int runDelay = lead > 0 ? lead : 0;
				int clockDelay = lead < 0 ? -lead : 0;
				int n = (int) (seconds * SR);
				int period = (int) (0.125f * SR); // 4 pulses per quarter at 120 BPM
				for (int i = 0; i < n; i++) {
					float t = (i - runDelay) / SR; // time since the run / reset edge
					bool after = i >= runDelay;
					float run = 0.f;
					if (style == 0)
						run = (running && after) ? 10.f : 0.f;
					else if (style == 1)
						run = (running && edgeNow && after && t < 0.2f) ? 10.f : 0.f;
					else
						run = (edgeNow && after && t < 0.005f) ? 10.f : 0.f;
					runIn.setVoltage(run);
					int ci = i - clockDelay;
					bool pulse = running && ci >= 0 && (ci % period) < 220;
					clockIn.setVoltage(pulse ? 10.f : 0.f);
					resetIn.setVoltage((running && edgeNow && after && t < 0.005f) ? 10.f : 0.f);
					args.frame = sampleFrame++;
					m->process(args);
				}
			};
			const char* names[3] = {"run gate", "start pulse only", "start and stop pulses"};
			for (int style = 0; style < 3; style++) {
				play(style, false, 1.f, false, 0); // everything at rest
				// Clock and start pulse together; start 1 sample late; start early; start 10 ms late; 100 ms late.
				const int leads[5] = {0, 1, -2, 441, 4410};
				for (int press = 0; press < 5; press++) {
					int lead = leads[press];
					play(style, true, 1.f, true, lead); // start pressed; one second of clock
					double pos = m->uiPos;
					// Pulse n of this run must be tick 24n: 1 s after the first pulse is tick 192 to 216.
					double want = 192.0 + (lead > 0 ? lead : 0) / SR * 192.0;
					bool ok = m->uiRunning && pos > want - 26.0 && pos < want + 26.0;
					check(ok, string::f("%s: start press %d plays in step (running %d, at tick %.0f, expected about %.0f)",
						names[style], press + 1, (int) m->uiRunning.load(), pos, want).c_str());
					play(style, false, 1.f, true, 0); // stop pressed; the clock stops
					if (style == 2)
						check(!m->uiRunning, "start and stop pulses: the stop pulse stops it");
				}
				// Leave it stopped for the next style.
				if (m->uiRunning) {
					m->setRunMode(Movements::RUN_TRIGGER);
					play(2, false, 0.1f, true, 0);
					m->setRunMode(Movements::RUN_AUTO);
					play(2, false, 0.1f, false, 0);
				}
				check(!m->uiRunning, string::f("%s: stopped before the next test", names[style]).c_str());
			}

			// "Start pulse: always starts" never stops on an edge, whatever the clock is doing.
			m->setRunMode(Movements::RUN_START);
			play(2, true, 0.5f, true, 0);
			check(m->uiRunning, "start-pulse mode: a pulse starts it");
			play(2, true, 0.5f, true, 0);
			check(m->uiRunning, "start-pulse mode: another pulse while the clock ticks does not stop it");
			m->setRunMode(Movements::RUN_TRIGGER);
			play(2, false, 0.1f, true, 0);
			m->setRunMode(Movements::RUN_AUTO);
			play(2, false, 0.1f, false, 0);
			check(!m->uiRunning, "stopped again");

			// With no clock patched (internal tempo), each rising edge simply toggles.
			clockIn.channels = 0;
			resetIn.channels = 0;
			play(2, false, 0.3f, true, 0);
			check(m->uiRunning, "no clock patched: a pulse starts it");
			play(2, false, 0.3f, true, 0);
			check(!m->uiRunning, "no clock patched: the next pulse stops it");
			play(0, true, 0.3f, true, 0);
			play(0, false, 0.3f, true, 0);
			check(m->uiRunning, "no clock patched: a gate's falling edge is ignored");
			play(2, false, 0.3f, true, 0);
			check(!m->uiRunning, "and the next rise stops it");
			runIn.channels = 0;
			runIn.setVoltage(0.f);
			m->params[Movements::RESET_PARAM].setValue(1.f);
		});
		add(4, [=]() { m->params[Movements::RESET_PARAM].setValue(0.f); });

		add(6, [=]() {
			note("ZOOM, save and load, older songs, empty song");
			d->selectCell(3, 0);
			pulse(Movements::VIEW_PARAM);
		});
		add(3, [=]() {
			const Span& sp = m->compiled->spans[3];
			check(m->partView, "ZOOM button is on");
			check(!d->songView.fit && d->songView.start == (double) sp.start
				&& std::fabs(d->songView.ticksPerPx - (double) (sp.end() - sp.start) / TL_W) < 1e-6, "the display shows just the selected section");
			shot("shot-4-zoomed");
			pulse(Movements::VIEW_PARAM);
		});
		add(3, [=]() {
			check(!m->partView && d->songView.fit, "ZOOM again shows the whole song");

			std::string a = songDump();
			json_t* j = m->dataToJson();
			m->song = Song();
			m->dataFromJson(j);
			json_decref(j);
			check(songDump() == a, "the song survives save and load");
			if (songDump() != a) {
				std::string b = songDump();
				size_t i = 0;
				while (i < a.size() && i < b.size() && a[i] == b[i])
					i++;
				size_t from = i > 160 ? i - 160 : 0;
				note("before: " + a.substr(from, 260));
				note("after:  " + b.substr(from, 260));
			}

			// A song saved by the earlier, event-based version.
			json_t* root = json_object();
			json_object_set_new(root, "song", songToJson(makeDemoSong()));
			m->dataFromJson(root);
			json_decref(root);
			bool ok = m->song.songEvents.empty();
			for (size_t p = 0; p < m->song.parts.size(); p++)
				ok = ok && m->song.parts[p].events.size() == (size_t) NUM_LANES;
			for (int l = 0; l < NUM_LANES; l++)
				ok = ok && m->song.lanes[l].kind == LaneKind::CV;
			check(ok, "an older song loads as one setting per lane per section");
		});
		add(3, [=]() {
			shot("shot-5-converted");
			m->song = Song();
			m->songChanged();
		});
		add(4, [=]() {
			check(m->compiled->total == 0, "an empty song draws without trouble");
			press(Vec(100.f, stripY()), GLFW_MOUSE_BUTTON_RIGHT);
			check(choose("New section"), "the strip menu can add the first section");
			check(m->song.parts.size() == 1 && m->song.sections.size() == 1 && m->song.parts[0].events.size() == (size_t) NUM_LANES,
				"song has one section with a cell per lane");
			closeMenus();
		});
		add(2, [=]() {
			doubleClick(cellPos(0, 0));
			check(cell(0, 0).to == 1.f, "and its cells can be edited");
		});
		// ---- expanders: two of them sit to the right of the main module ----
		add(3, [=]() {
			note("expanders");
			m->song = makeDefaultSong();
			m->songChanged();
			mainD = d;
			x1 = dynamic_cast<MovementsExpander*>(m->rightExpander.module);
			x2 = x1 ? dynamic_cast<MovementsExpander*>(x1->rightExpander.module) : NULL;
			check(x1 && x2, "two expanders are linked to the right of the main module");
			if (!x1 || !x2)
				return;
			xd1 = movementsExpanderDisplay(APP->scene->rack->getModule(x1->id));
			xd2 = movementsExpanderDisplay(APP->scene->rack->getModule(x2->id));
			check(xd1 && xd2, "each has a display");
		});
		add(3, [=]() {
			if (!xd1 || !xd2)
				return;
			int p1 = 0, p2 = 0;
			check(x1->findMain(&p1) == m && p1 == 1 && x2->findMain(&p2) == m && p2 == 2, "they find the main module, in order");
			check(xd1->module == m && xd1->laneOffset == 8 && xd1->notice.empty(), "the first shows lanes 9-16 of the same song");
			check(xd2->module == m && xd2->laneOffset == 16, "the second shows lanes 17-24");
			check(m->uiExpanders == 2, "the main module counts two expanders");
			check(x1->outputInfos[0]->name == "Lane 9" && x2->outputInfos[7]->name == "Lane 24", "jacks are named after their lanes");
			d = xd1;
			doubleClick(cellPos(0, 8));
			check(cell(0, 8).to == 1.f && cell(0, 0).to == 0.f && cell(0, 16).to == 0.f, "double-click on the expander sets lane 9 to max in A, and nothing else");
			check(d->selCellLane == 8 && mainD->selCellLane != 8, "the selection belongs to that display");
		});
		add(2, [=]() {
			press(Vec(10.f, laneY(10)), GLFW_MOUSE_BUTTON_RIGHT);
			check(topMenu() != NULL, "right-click on an expander lane label opens its menu");
			check(chooseSub("Range", "-5 to +5 V"), "Range > -5 to +5 V");
			check(m->song.lanes[10].min == -5.f && m->song.lanes[0].min == 0.f, "lane 11 is now bipolar; lane 1 is not");
			closeMenus();
		});
		add(2, [=]() {
			press(Vec(cellPos(1, 8).x, stripY()), GLFW_MOUSE_BUTTON_RIGHT);
			check(choose("Insert section after"), "sections can be edited from the expander");
			check(m->song.sections.size() == 6 && cell(0, 8).to == 1.f, "six sections; lane 9 keeps its setting");
			APP->history->undo();
			check(m->song.sections.size() == 5, "undo");
			closeMenus();
			d = xd2;
			doubleClick(cellPos(0, 16));
			rightClickCell(0, 17);
			check(choose("Trigger"), "set lane 18 to a trigger from the second expander");
			check(cell(0, 16).to == 1.f && cellType(cell(0, 17)) == CellType::Trigger, "lanes 17 and 18 are set in A");
			closeMenus();
			d = mainD;
			for (int i = 0; i < MAX_EXPANDERS; i++)
				for (int k = 0; k < PANEL_LANES; k++)
					peakX[i][k] = 0.f;
			pulse(Movements::RESET_PARAM);
		});
		add(3, [=]() { pulse(Movements::RUN_PARAM); });
		add(8, [=]() {});
		add(2, [=]() {
			if (!x1 || !x2)
				return;
			check(m->uiRunning, "playing");
			check(near(x1->outputs[MovementsExpander::LANE_OUTPUT + 0].getVoltage(), 10.f), "expander 1, output 1 (lane 9) is at 10 V");
			check(near(x1->outputs[MovementsExpander::LANE_OUTPUT + 1].getVoltage(), 0.f), "its output 2 is at 0 V");
			// (An unpatched output reports no channels, so only the voltage can be checked here.)
			check(near(x1->outputs[MovementsExpander::POLY_OUTPUT].getVoltage(0), 10.f), "its POLY output carries the same lanes");
			check(near(x2->outputs[MovementsExpander::LANE_OUTPUT + 0].getVoltage(), 10.f), "expander 2, output 1 (lane 17) is at 10 V");
			check(near(peakX[1][1], 10.f), "lane 18's trigger pulsed to 10 V on expander 2");
			check(near(m->outputs[Movements::LANE_OUTPUT + 0].getVoltage(), 0.f), "the main module's lane 1 is still 0 V");
			check(x1->lights[MovementsExpander::LINK_LIGHT].getBrightness() > 0.5f
				&& x1->lights[MovementsExpander::LANE_LIGHT + 0].getBrightness() > 0.5f, "link light and lane light are lit");
			shot("shot-6-expanders");
		});
		add(3, [=]() { pulse(Movements::RUN_PARAM); });
		add(3, [=]() {
			if (!x2)
				return;
			// Pull the second expander away: it unlinks and goes quiet.
			ModuleWidget* w = APP->scene->rack->getModule(x2->id);
			APP->scene->rack->setModulePosForce(w, w->box.pos.plus(Vec(20.f * RACK_GRID_WIDTH, 0.f)));
		});
		add(3, [=]() {
			if (!x2)
				return;
			check(x2->findMain() == NULL, "moved away, the second expander is no longer linked");
			check(xd2->module == NULL && !xd2->notice.empty(), "its display says where to put it");
			check(m->uiExpanders == 1, "the main module counts one expander");
			Module::ProcessArgs args;
			args.sampleRate = 44100.f;
			args.sampleTime = 1.f / 44100.f;
			for (int i = 0; i < 4410; i++)
				x2->process(args);
			check(x2->outputs[MovementsExpander::LANE_OUTPUT + 0].getVoltage() == 0.f, "and its outputs are at 0 V");
			check(x2->lights[MovementsExpander::LINK_LIGHT].getBrightness() == 0.f
				&& x2->lights[MovementsExpander::LANE_LIGHT + 0].getBrightness() == 0.f, "its link light and lane lights are off");
			check(cell(0, 16).to == 1.f, "lane 17's settings are kept in the song");
			shot("shot-7-unlinked");
			ModuleWidget* w = APP->scene->rack->getModule(x2->id);
			APP->scene->rack->setModulePosForce(w, w->box.pos.minus(Vec(20.f * RACK_GRID_WIDTH, 0.f)));
		});
		add(3, [=]() {
			if (!x2)
				return;
			check(x2->findMain() == m && xd2->module == m && xd2->notice.empty(), "put back, it links again");
		});

		// Short sections: two bars, half a bar, a quarter of a bar twice, a bar
		// and a half, two bars. The ruler's bars start again with each section.
		add(3, [=]() {
			note("short sections");
			m->onReset();
		});
		add(3, [=]() {
			static const int quarters[5] = {8, 2, 1, 6, 8};
			for (int i = 0; i < 5; i++)
				setPartQuarters(m->song.parts[i], quarters[i]);
			m->song.sections[2].repeats = 2;
			m->songChanged();
			check(m->compiled->total == 6 * BAR + BAR / 2 && m->compiled->barCount == 9,
				"2, 1/2, 1/4 twice, 1 1/2 and 2 bars: six and a half bars, with nine bar lines");
			check(m->compiled->barAt(2.0 * BAR + BAR / 2).index == 3 && m->compiled->barAt(3.0 * BAR).start == 3 * BAR,
				"the bar after the half bar starts where the half bar ends");
		});
		add(3, [=]() { shot("shot-8-short"); });

		add(3, [=]() {
			m->onReset();
		});
		add(3, [=]() {
			check(m->song.parts.size() == 5 && cell(0, 0).to == 0.f, "Initialize returns to the blank five-section song");
		});
	}

	// Rack's engine resolves each module's neighbour pointers as it runs. It is
	// idle here, so do the same from the neighbour ids the rack has assigned.
	void resolveNeighbours() {
		std::vector<int64_t> ids = APP->engine->getModuleIds();
		for (size_t i = 0; i < ids.size(); i++) {
			Module* mod = APP->engine->getModule(ids[i]);
			if (!mod)
				continue;
			mod->leftExpander.module = mod->leftExpander.moduleId >= 0 ? APP->engine->getModule(mod->leftExpander.moduleId) : NULL;
			mod->rightExpander.module = mod->rightExpander.moduleId >= 0 ? APP->engine->getModule(mod->rightExpander.moduleId) : NULL;
		}
	}

	// Called once per frame. Returns false when finished.
	bool step() {
		frame++;
		if (APP->engine->getBlock() == 0)
			resolveNeighbours();
		// With no audio device Rack's engine is idle, so run it from here:
		// one display frame's worth of samples (30 fps at 44.1 kHz).
		if (APP->engine->getBlock() == 0) {
			Module::ProcessArgs args;
			args.sampleRate = 44100.f;
			args.sampleTime = 1.f / 44100.f;
			args.frame = 0;
			for (int i = 0; i < 1470; i++) {
				args.frame = sampleFrame++;
				m->process(args);
				for (int k = 0; k < PANEL_LANES; k++)
					peak[k] = std::max(peak[k], m->outputs[Movements::LANE_OUTPUT + k].getVoltage());
				// Expanders: do what Rack's engine does between samples (swap the
				// message buffers), then run them.
				int xi = 0;
				for (Module* e = m->rightExpander.module; e && e->model == modelMovementsExpander && xi < MAX_EXPANDERS; e = e->rightExpander.module, xi++) {
					if (e->leftExpander.messageFlipRequested) {
						std::swap(e->leftExpander.producerMessage, e->leftExpander.consumerMessage);
						e->leftExpander.messageFlipRequested = false;
					}
					e->process(args);
					for (int k = 0; k < PANEL_LANES; k++)
						peakX[xi][k] = std::max(peakX[xi][k], e->outputs[MovementsExpander::LANE_OUTPUT + k].getVoltage());
				}
			}
		}
		if (!pending.empty()) {
			// Release buttons pressed on the previous frame.
			std::vector<std::function<void()>> p;
			p.swap(pending);
			if (frame % 2 == 0) {
				for (size_t i = 0; i < p.size(); i++)
					p[i]();
			}
			else {
				pending.swap(p);
			}
		}
		if (frame < waitUntil)
			return true;
		if (next >= steps.size()) {
			std::fprintf(log, "SELFTEST DONE: %d checks, %d failed\n", checks, failures);
			std::fclose(log);
			APP->window->close();
			return false;
		}
		steps[next].run();
		waitUntil = frame + steps[next].wait;
		next++;
		return true;
	}
};

void movementsSelfTestStep(Movements* module, TimelineDisplay* display) {
	static MovementsSelfTest* test = NULL;
	static bool done = false;
	if (done || !module || !display)
		return;
	if (!test)
		test = new MovementsSelfTest(module, display);
	if (!test->step())
		done = true;
}

#endif
