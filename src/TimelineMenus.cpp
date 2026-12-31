// Movements — right-click menus for the timeline display.
#include "MenuHelpers.hpp"
#include "TimelineDisplay.hpp"

using namespace mv;

namespace {

const char* const COLOUR_LABELS[] = {"Bone", "Ash", "Blood", "Slate", "Parchment", "Lichen", "Dried rose", "Steel"};

float toVolts(const Lane& l, float norm) {
	return l.min + norm * (l.max - l.min);
}
float toNorm(const Lane& l, float volts) {
	float range = l.max - l.min;
	return range != 0.f ? clamp((volts - l.min) / range, 0.f, 1.f) : 0.f;
}
std::string voltsText(const Lane& l, float norm) {
	return string::f("%.2f", toVolts(l, norm));
}

// "Gate at 8.00 V", "Ramp 0.00 V to 8.00 V, exponential 50%", "Trigger",
// "Random 0.00 V to 5.00 V, stepped, every clock pulse"
std::string describeCell(const Event& e, const Lane& l) {
	switch (cellType(e)) {
		case CellType::Ramp:
			return "Ramp " + voltsText(l, e.from) + " V to " + voltsText(l, e.to) + " V, " + string::lowercase(curveText(e));
		case CellType::Random:
			return "Random " + voltsText(l, std::min(e.from, e.to)) + " V to " + voltsText(l, std::max(e.from, e.to)) + " V, "
				+ (e.randomSmooth ? "smooth, " : "stepped, ") + randomEveryText(e.randomEvery);
		case CellType::Trigger:
			return "Trigger at the start";
		default:
			return "Gate at " + voltsText(l, e.to) + " V";
	}
}

} // namespace

// ---------------------------------------------------------------- cells

void TimelineDisplay::openCellMenu(int section, int lane) {
	const Song& s0 = song();
	int part = partOfSection(section);
	if (part < 0 || lane < 0 || lane >= NUM_LANES)
		return;
	const Lane l = s0.lanes[lane];
	const Event cell = cellValue(s0, part, lane);
	CellType type = cellType(cell);

	ui::Menu* menu = createMenu();
	menu->addChild(createMenuLabel(partLabel(s0, part) + ", lane " + l.name));
	menu->addChild(createMenuLabel(describeCell(cell, l)));

	// Quick values. Each makes the cell a gate held at that value.
	menu->addChild(createMenuItem("Min", string::f("%g V", l.min), [=]() {
		editCell("set to min", part, lane, [](Event& e, const Lane&) { setCellHold(e, 0.f); });
	}));
	menu->addChild(createMenuItem("Max", string::f("%g V", l.max), [=]() {
		editCell("set to max", part, lane, [](Event& e, const Lane&) { setCellHold(e, 1.f); });
	}));
	if (l.min < 0.f && l.max > 0.f) {
		menu->addChild(createMenuItem("Zero", "0 V", [=]() {
			editCell("set to 0 V", part, lane, [](Event& e, const Lane& ln) { setCellHold(e, zeroNorm(ln)); });
		}));
	}
	menu->addChild(createTextSubmenu("Value", type == CellType::Hold ? voltsText(l, cell.to) + " V" : "", "Volts, then Enter",
		[=]() { return voltsText(l, type == CellType::Trigger ? zeroNorm(l) : cell.to); },
		[=](std::string text) {
			float volts;
			if (parseFloat(text, volts))
				editCell("set value", part, lane, [=](Event& e, const Lane& ln) { setCellHold(e, toNorm(ln, volts)); });
		}));

	menu->addChild(new ui::MenuSeparator);
	struct TypeItem { const char* label; const char* note; CellType type; };
	static const TypeItem types[] = {
		{"Gate", "hold one value", CellType::Hold},
		{"Ramp", "slide between two values", CellType::Ramp},
		{"Trigger", "pulse at the start", CellType::Trigger},
		{"Random", "new values on the clock", CellType::Random}};
	for (int i = 0; i < 4; i++) {
		CellType t = types[i].type;
		menu->addChild(createCheckMenuItem(types[i].label, types[i].note,
			[=]() { return cellType(cellValue(song(), part, lane)) == t; },
			[=]() {
				// a new ramp joins the sections either side of it
				float before = NAN, after = NAN;
				if (t == CellType::Ramp)
					cellNeighbours(song(), section, lane, before, after);
				editCell("change type", part, lane, [=](Event& e, const Lane& ln) {
					if (t == CellType::Ramp)
						setCellRampBetween(e, ln, before, after);
					else
						setCellType(e, t, ln);
				});
			}));
	}

	if (type == CellType::Ramp) {
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createTextSubmenu("Start value", voltsText(l, cell.from) + " V", "Volts, then Enter",
			[=]() { return voltsText(l, cell.from); },
			[=](std::string text) {
				float volts;
				if (parseFloat(text, volts))
					editCell("set ramp start", part, lane, [=](Event& e, const Lane& ln) { e.from = toNorm(ln, volts); });
			}));
		menu->addChild(createTextSubmenu("End value", voltsText(l, cell.to) + " V", "Volts, then Enter",
			[=]() { return voltsText(l, cell.to); },
			[=](std::string text) {
				float volts;
				if (parseFloat(text, volts))
					editCell("set ramp end", part, lane, [=](Event& e, const Lane& ln) { e.to = toNorm(ln, volts); });
			}));
		menu->addChild(createSubmenuItem("Curve", curveText(cell), [=](ui::Menu* m) {
			for (int i = 0; i < NUM_CURVE_KINDS; i++) {
				CurveKind kind = (CurveKind) i;
				m->addChild(createCheckMenuItem(curveKindName(kind), curveKindNote(kind),
					[=]() { return curveKind(cellValue(song(), part, lane)) == kind; },
					[=]() { editCell("change curve", part, lane, [=](Event& e, const Lane&) { setCurveKind(e, kind); }); }));
			}
			Event now = cellValue(song(), part, lane);
			CurveKind kindNow = curveKind(now);
			if (kindNow == CurveKind::Exponential || kindNow == CurveKind::Logarithmic) {
				m->addChild(new ui::MenuSeparator);
				m->addChild(createMenuLabel("How steep"));
				static const int steeps[] = {25, 50, 75, 100};
				static const char* const steepNames[] = {"Gentle", "Medium", "Steep", "Very steep"};
				for (int i = 0; i < 4; i++) {
					float amount = steeps[i] / 100.f;
					m->addChild(createCheckMenuItem(steepNames[i], string::f("%d%%", steeps[i]),
						[=]() { return std::fabs(std::fabs(cellValue(song(), part, lane).curve) - amount) < 0.005f; },
						[=]() {
							editCell("change curve", part, lane, [=](Event& e, const Lane&) { e.curve = e.curve < 0.f ? -amount : amount; });
						}));
				}
			}
			m->addChild(new ui::MenuSeparator);
			m->addChild(createMenuLabel("Or Alt-drag the ramp: down for exponential, up for logarithmic"));
		}));
		menu->addChild(createMenuItem("Swap start and end", "", [=]() {
			editCell("swap ramp", part, lane, [](Event& e, const Lane&) { std::swap(e.from, e.to); });
		}));
	}

	if (type == CellType::Random) {
		float lowNow = std::min(cell.from, cell.to), highNow = std::max(cell.from, cell.to);
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createTextSubmenu("Lowest value", voltsText(l, lowNow) + " V", "Volts, then Enter",
			[=]() { return voltsText(l, lowNow); },
			[=](std::string text) {
				float volts;
				if (parseFloat(text, volts))
					editCell("set random lowest", part, lane, [=](Event& e, const Lane& ln) {
						float high = std::max(e.from, e.to);
						e.from = std::min(toNorm(ln, volts), high);
						e.to = high;
					});
			}));
		menu->addChild(createTextSubmenu("Highest value", voltsText(l, highNow) + " V", "Volts, then Enter",
			[=]() { return voltsText(l, highNow); },
			[=](std::string text) {
				float volts;
				if (parseFloat(text, volts))
					editCell("set random highest", part, lane, [=](Event& e, const Lane& ln) {
						float low = std::min(e.from, e.to);
						e.from = low;
						e.to = std::max(toNorm(ln, volts), low);
					});
			}));
		menu->addChild(createSubmenuItem("New value", randomEveryText(cell.randomEvery), [=](ui::Menu* m) {
			for (int i = 0; i < NUM_RANDOM_EVERY_CHOICES; i++) {
				int every = RANDOM_EVERY_CHOICES[i];
				std::string label = every == 1 ? "Every clock pulse" : string::f("Every %d clock pulses", every);
				m->addChild(createCheckMenuItem(label, randomEveryNote(song(), every),
					[=]() { return cellValue(song(), part, lane).randomEvery == every; },
					[=]() { editCell("change random rate", part, lane, [=](Event& e, const Lane&) { e.randomEvery = every; }); }));
			}
		}));
		menu->addChild(createSubmenuItem("Movement", cell.randomSmooth ? "Smooth" : "Stepped", [=](ui::Menu* m) {
			m->addChild(createCheckMenuItem("Stepped", "jumps to each new value",
				[=]() { return !cellValue(song(), part, lane).randomSmooth; },
				[=]() { editCell("random stepped", part, lane, [](Event& e, const Lane&) { e.randomSmooth = false; }); }));
			m->addChild(createCheckMenuItem("Smooth", "glides to each new value",
				[=]() { return cellValue(song(), part, lane).randomSmooth; },
				[=]() { editCell("random smooth", part, lane, [](Event& e, const Lane&) { e.randomSmooth = true; }); }));
		}));
		menu->addChild(createSubmenuItem("Quantise", quantiseName(cell.quantise), [=](ui::Menu* m) {
			for (int i = 0; i < NUM_QUANTISE; i++) {
				Quantise q = (Quantise) i;
				m->addChild(createCheckMenuItem(quantiseName(q), "",
					[=]() { return cellValue(song(), part, lane).quantise == q; },
					[=]() { editCell("change quantise", part, lane, [=](Event& e, const Lane&) { e.quantise = q; }); }));
			}
			m->addChild(new ui::MenuSeparator);
			m->addChild(createMenuLabel("1 V per octave, with C at 0 V"));
		}));
		menu->addChild(createCheckMenuItem("Same values every time", "",
			[=]() { return cellValue(song(), part, lane).randomRepeat; },
			[=]() { editCell("random repeat", part, lane, [](Event& e, const Lane&) { e.randomRepeat = !e.randomRepeat; }); }));
	}

	menu->addChild(new ui::MenuSeparator);
	menu->addChild(createMenuItem("Copy", RACK_MOD_CTRL_NAME "+C", [=]() { copyCell(section, lane); }));
	menu->addChild(createMenuItem("Paste", RACK_MOD_CTRL_NAME "+V", [=]() { pasteCell(section, lane); }, !clipboardFull));
	menu->addChild(createMenuItem("Use this in every section", "", [=]() {
		edit("use in every section", [=](Song& s) {
			if (part >= (int) s.parts.size())
				return;
			Event src = cellRef(s, part, lane);
			for (int p = 0; p < (int) s.parts.size(); p++)
				cellRef(s, p, lane) = src;
		});
	}));
	menu->addChild(createMenuItem("Reset to 0 V", "Del", [=]() { resetCell(section, lane); }));
}

// ---------------------------------------------------------------- lanes

void TimelineDisplay::openLaneRename(int lane) {
	ui::Menu* menu = createMenu();
	menu->addChild(createMenuLabel(string::f("Lane %d label (up to 5 characters), then Enter", lane + 1)));
	addMenuTextField(menu, song().lanes[lane].name, [=](std::string text) {
		edit("rename lane", [=](Song& s) {
			s.lanes[lane].name = text.empty() ? std::string(1, char('1' + lane)) : text.substr(0, 5);
		});
	}, true);
}

void TimelineDisplay::openLaneMenu(int lane) {
	const Lane l = song().lanes[lane];
	ui::Menu* menu = createMenu();
	menu->addChild(createMenuLabel(string::f("Lane %d", lane + 1)));

	menu->addChild(createTextSubmenu("Label", l.name, "Up to 5 characters, then Enter",
		[=]() { return song().lanes[lane].name; },
		[=](std::string text) {
			edit("rename lane", [=](Song& s) {
				s.lanes[lane].name = text.empty() ? std::string(1, char('1' + lane)) : text.substr(0, 5);
			});
		}));

	menu->addChild(createSubmenuItem("Range", string::f("%g to %g V", l.min, l.max), [=](ui::Menu* m) {
		struct Preset { const char* label; float min, max; };
		static const Preset presets[] = {{"0 to 10 V", 0.f, 10.f}, {"0 to 5 V", 0.f, 5.f}, {"0 to 1 V", 0.f, 1.f},
			{"-5 to +5 V", -5.f, 5.f}, {"-10 to +10 V", -10.f, 10.f}};
		for (size_t i = 0; i < sizeof(presets) / sizeof(presets[0]); i++) {
			float lo = presets[i].min, hi = presets[i].max;
			m->addChild(createCheckMenuItem(presets[i].label, "",
				[=]() { return song().lanes[lane].min == lo && song().lanes[lane].max == hi; },
				[=]() { edit("change lane range", [=](Song& s) { setLaneRange(s, lane, lo, hi); }); }));
		}
		m->addChild(new ui::MenuSeparator);
		m->addChild(createMenuLabel("Custom minimum (V), then Enter"));
		addMenuTextField(m, string::f("%g", l.min), [=](std::string text) {
			float v;
			if (parseFloat(text, v))
				edit("change lane range", [=](Song& s) { setLaneRange(s, lane, clamp(v, -10.f, 10.f), s.lanes[lane].max); });
		});
		m->addChild(createMenuLabel("Custom maximum (V), then Enter"));
		addMenuTextField(m, string::f("%g", l.max), [=](std::string text) {
			float v;
			if (parseFloat(text, v))
				edit("change lane range", [=](Song& s) { setLaneRange(s, lane, s.lanes[lane].min, clamp(v, -10.f, 10.f)); });
		});
	}));

	menu->addChild(createSubmenuItem("Slew", l.slew > 0.f ? string::f("%g s", l.slew) : "Off", [=](ui::Menu* m) {
		m->addChild(createMenuLabel("Smooths jumps: time to cross the full range"));
		static const float times[] = {0.f, 0.01f, 0.05f, 0.1f, 0.25f, 0.5f, 1.f, 2.f};
		for (size_t i = 0; i < sizeof(times) / sizeof(times[0]); i++) {
			float t = times[i];
			std::string label = t == 0.f ? "Off" : (t < 1.f ? string::f("%g ms", t * 1000.f) : string::f("%g s", t));
			m->addChild(createCheckMenuItem(label, "",
				[=]() { return song().lanes[lane].slew == t; },
				[=]() { edit("change slew", [=](Song& s) { s.lanes[lane].slew = t; }); }));
		}
	}));

	menu->addChild(createCheckMenuItem("Mute", "",
		[=]() { return song().lanes[lane].mute; },
		[=]() { edit("mute lane", [=](Song& s) { s.lanes[lane].mute = !s.lanes[lane].mute; }); }));

	menu->addChild(new ui::MenuSeparator);
	menu->addChild(createMenuLabel("Every section"));
	struct All { const char* label; int mode; };
	static const All all[] = {{"Set all to Min", 0}, {"Set all to Max", 1}, {"Reset all to 0 V", 2}};
	for (int i = 0; i < 3; i++) {
		int mode = all[i].mode;
		menu->addChild(createMenuItem(all[i].label, "", [=]() {
			edit("set every section", [=](Song& s) {
				for (int p = 0; p < (int) s.parts.size(); p++) {
					Event& e = cellRef(s, p, lane);
					if (mode == 2)
						e = defaultCell(s.lanes[lane], lane);
					else
						setCellHold(e, mode == 1 ? 1.f : 0.f);
				}
			});
		}));
	}
}

// ---------------------------------------------------------------- sections

void TimelineDisplay::addPartProperties(ui::Menu* menu, int part) {
	const Part p = song().parts[part];

	menu->addChild(createTextSubmenu("Name", p.name.empty() ? "(none)" : p.name, "Optional, up to 8 characters, then Enter",
		[=]() { return song().parts[part].name; },
		[=](std::string text) {
			edit("rename section", [=](Song& s) { s.parts[part].name = text.substr(0, 8); });
		}));

	menu->addChild(createSubmenuItem("Length", formatBars(partQuarters(p)), [=](ui::Menu* m) {
		// in quarters of a bar: 1/4 and 1/2 a bar, then whole bars
		static const int options[] = {1, 2, 4, 8, 16, 32, 48, 64, 96, 128, 256};
		for (size_t i = 0; i < sizeof(options) / sizeof(options[0]); i++) {
			int n = options[i];
			m->addChild(createCheckMenuItem(formatBars(n), "",
				[=]() { return partQuarters(song().parts[part]) == n; },
				[=]() { edit("change section length", [=](Song& s) { setPartQuarters(s.parts[part], n); }); }));
		}
		m->addChild(new ui::MenuSeparator);
		m->addChild(createMenuLabel("Bars (0.25 to 64, in quarters), then Enter"));
		addMenuTextField(m, barsAsNumber(partQuarters(p)), [=](std::string text) {
			int n;
			if (parseBars(text, n))
				edit("change section length", [=](Song& s) { setPartQuarters(s.parts[part], n); });
		});
	}));

	menu->addChild(createSubmenuItem("Colour", COLOUR_LABELS[p.colour & 7], [=](ui::Menu* m) {
		for (int i = 0; i < 8; i++) {
			m->addChild(createCheckMenuItem(COLOUR_LABELS[i], "",
				[=]() { return (song().parts[part].colour & 7) == i; },
				[=]() { edit("change section colour", [=](Song& s) { s.parts[part].colour = i; }); }));
		}
	}));
}

void TimelineDisplay::openSectionRename(int section) {
	int part = partOfSection(section);
	if (part < 0)
		return;
	ui::Menu* menu = createMenu();
	menu->addChild(createMenuLabel("Name for " + partLetter(part) + " (optional, up to 8 characters), then Enter"));
	addMenuTextField(menu, song().parts[part].name, [=](std::string text) {
		edit("rename section", [=](Song& s) {
			if (part < (int) s.parts.size())
				s.parts[part].name = text.substr(0, 8);
		});
	}, true);
}

void TimelineDisplay::openSectionMenu(int section) {
	const Song& s0 = song();
	int part = partOfSection(section);
	if (part < 0)
		return;
	const Section sec = s0.sections[section];
	int uses = 0;
	for (size_t i = 0; i < s0.sections.size(); i++) {
		if (s0.sections[i].part == part)
			uses++;
	}

	ui::Menu* menu = createMenu();
	menu->addChild(createMenuLabel(string::f("Section %d: %s", section + 1, partLabel(s0, part).c_str())));
	{
		int repeats = std::max(1, sec.repeats);
		std::string info = formatBars((int64_t) partQuarters(s0.parts[part]) * repeats);
		double spt = secPerTick();
		if (spt > 0.0)
			info += string::f(", %s at %.0f bpm", formatDuration((double) s0.partTicks(s0.parts[part]) * repeats * spt).c_str(),
				60.0 / (spt * TICKS_PER_QUARTER));
		else
			info += ", time unknown until the clock runs";
		menu->addChild(createMenuLabel(info));
	}
	if (uses > 1)
		menu->addChild(createMenuLabel(string::f("%s appears %d times; they share settings", partLetter(part).c_str(), uses)));

	addPartProperties(menu, part);
	menu->addChild(createSubmenuItem("Repeats", string::f("x%d", sec.repeats), [=](ui::Menu* m) {
		static const int options[] = {1, 2, 3, 4, 6, 8, 12, 16, 24, 32};
		for (size_t i = 0; i < sizeof(options) / sizeof(options[0]); i++) {
			int n = options[i];
			m->addChild(createCheckMenuItem(string::f("x%d", n), "",
				[=]() { return section < (int) song().sections.size() && song().sections[section].repeats == n; },
				[=]() { edit("change repeats", [=](Song& x) { x.sections[section].repeats = n; }); }));
		}
	}));

	menu->addChild(new ui::MenuSeparator);
	menu->addChild(createMenuItem("Insert section before", "", [=]() { insertNewSection(section, section); }));
	menu->addChild(createMenuItem("Insert section after", "", [=]() { insertNewSection(section + 1, section); }));
	menu->addChild(createSubmenuItem("Copy settings from", "", [=](ui::Menu* m) {
		m->addChild(createMenuLabel("Copy what each lane does; the sections stay separate"));
		const Song& s = song();
		for (int i = 0; i < (int) s.parts.size(); i++) {
			if (i == part)
				continue;
			m->addChild(createMenuItem(partLabel(s, i, "  "), "", [=]() {
				editSections("copy section settings", [=](Song& x) { copySettingsToSection(x, i, section); });
			}));
		}
	}, s0.parts.size() < 2));
	menu->addChild(createMenuItem("Copy to a new letter", "", [=]() {
		editSections("copy to a new letter", [=](Song& x) {
			int p = duplicatePart(x, part);
			if (p >= 0 && section < (int) x.sections.size())
				x.sections[section].part = p;
		});
	}, uses < 2 || (int) s0.parts.size() >= MAX_PARTS));
	menu->addChild(createMenuItem("Move left", "", [=]() {
		editSections("move section", [=](Song& x) { moveSection(x, section, section - 1); });
		selSection = std::max(0, section - 1);
	}, section == 0));
	menu->addChild(createMenuItem("Move right", "", [=]() {
		editSections("move section", [=](Song& x) { moveSection(x, section, section + 1); });
		selSection = std::min((int) song().sections.size() - 1, section + 1);
	}, section == (int) s0.sections.size() - 1));
	menu->addChild(createMenuItem("Delete section", "Del", [=]() { deleteSection(section); }));
}

void TimelineDisplay::openStripMenu() {
	ui::Menu* menu = createMenu();
	menu->addChild(createMenuLabel("Add a section at the end"));
	const Song& s = song();
	menu->addChild(createMenuItem("New section", "", [=]() {
		insertNewSection((int) song().sections.size(), (int) song().sections.size() - 1);
	}));
	menu->addChild(new ui::MenuSeparator);
	for (int i = 0; i < (int) s.parts.size(); i++) {
		menu->addChild(createMenuItem("New copy of " + partLabel(s, i, "  "), "", [=]() {
			editSections("add section", [=](Song& x) {
				if (i >= (int) x.parts.size())
					return;
				int p = mv::insertNewSection(x, (int) x.sections.size(), x.parts[i].bars, x.parts[i].division);
				if (p >= 0)
					copySettingsToSection(x, i, (int) x.sections.size() - 1);
			});
		}));
	}
}
