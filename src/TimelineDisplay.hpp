// Movements — the timeline display: draws the arrangement and handles mouse editing.
// Editing works on cells: one setting per lane per section (see SongEdit.hpp).
#pragma once
#include "Movements.hpp"
#include "core/SongEdit.hpp"

// Layout, in px relative to the display widget (478 x 270).
namespace tl {
static const float STRIP_Y = 17.f;
static const float STRIP_H = 15.f;
static const float RULER_Y = 34.f;
static const float LANES_Y = 50.f;
static const float LANE_H = 27.f;
static const float GUTTER_W = 35.f;
static const float TL_X = 38.f;
static const float TL_W = 432.f;
static const float VALUE_H = 21.f; // height a lane's 0..1 range is drawn over
}

struct TimelineDisplay : OpaqueWidget {
	friend struct MovementsSelfTest;
	Movements* module = NULL;
	// First lane shown: 0 on the main module, 8, 16 or 24 on an expander.
	// Lane numbers everywhere else in this class are song lanes (0-31).
	int laneOffset = 0;
	// Shown in place of the timeline when set (an expander with nothing to show).
	std::string notice;
	// Point the display at a module and block of lanes; clears the selection if either changed.
	void setSource(Movements* m, int offset);

	struct View {
		double start = 0.0;      // tick at the left edge
		double ticksPerPx = 1.0;
		bool fit = true;         // show the whole song
	};

	enum DragMode { DRAG_NONE, DRAG_PENDING, DRAG_VALUE, DRAG_FROM, DRAG_TO, DRAG_CURVE, DRAG_SECTION };

	TimelineDisplay();

	void step() override;
	void drawLayer(const DrawArgs& args, int layer) override;
	void onHover(const HoverEvent& e) override;
	void onLeave(const LeaveEvent& e) override;
	void onButton(const ButtonEvent& e) override;
	void onDoubleClick(const DoubleClickEvent& e) override;
	void onDragStart(const DragStartEvent& e) override;
	void onDragMove(const DragMoveEvent& e) override;
	void onDragEnd(const DragEndEvent& e) override;
	void onHoverScroll(const HoverScrollEvent& e) override;
	void onHoverKey(const HoverKeyEvent& e) override;
	void onSelectKey(const SelectKeyEvent& e) override;
	bool takeKey(int key, const std::string& keyName, int mods);
	int tookKey = -1; // a key taken and not yet let go

private:
	View songView;
	int seenRevision = -1;
	bool zoomed = false; // the view is being driven by the ZOOM button

	// Selection: a cell (section + lane), or a section in the song strip.
	int selCellSection = -1;
	int selCellLane = -1;
	int selSection = -1;

	math::Vec mousePos;
	math::Vec pressPos;
	bool hovering = false;

	struct {
		DragMode mode = DRAG_NONE;
		math::Vec pos;
		bool leftHalf = false;
		bool changed = false;
		mv::Event orig;
		mv::Song before;
		int section = -1;
		int part = -1;
		int lane = -1;
	} drag;

	std::string tip;

	// One copied cell, shared by every Movements module.
	static mv::Event clipboard;
	static bool clipboardFull;

	// --- state helpers ---
	const mv::Song& song() const;
	const mv::CompiledSong* songCompiled() const;
	int64_t scopeLen() const;
	View& view() { return songView; }
	void fitView(View& v);
	void clampView(View& v);
	float xOf(double tick);
	double tickAt(float x);
	int laneAt(float y) const;
	float laneTop(int lane) const { return tl::LANES_Y + tl::LANE_H * (lane - laneOffset); }
	float valueY(int lane, float norm) const { return laneTop(lane) + 24.f - norm * tl::VALUE_H; }
	int partOfSection(int section) const; // -1 if there is no such section
	void selectCell(int section, int lane);

	// --- hit testing ---
	bool hitCell(math::Vec pos, int& section, int& lane, bool* leftHalf = NULL);
	int hitSection(math::Vec pos);

	// --- editing ---
	void edit(const std::string& name, std::function<void(mv::Song&)> fn);
	void editCell(const std::string& name, int part, int lane, std::function<void(mv::Event&, const mv::Lane&)> fn);
	void toggleCell(int section, int lane); // quick switch between min and max
	void resetCell(int section, int lane);
	void copyCell(int section, int lane);
	void pasteCell(int section, int lane);
	void deleteSection(int section);
	// Like edit(), for changes to the row of sections: letters are tidied afterwards.
	void editSections(const std::string& name, std::function<void(mv::Song&)> fn);
	// Add a blank section with its own letter at position `at`, as long as section `like`.
	void insertNewSection(int at, int like);
	void applyDrag();

	// --- menus ---
	void openCellMenu(int section, int lane);
	void openLaneMenu(int lane);
	void openLaneRename(int lane);
	void openSectionMenu(int section);
	void openSectionRename(int section);
	void openStripMenu();
	void addPartProperties(ui::Menu* menu, int part);

	// --- drawing ---
	// Seconds per tick at the current tempo, or 0 while the clock's rate is unknown.
	double secPerTick() const;
	void drawStatus(NVGcontext* vg);
	void drawStrip(NVGcontext* vg);
	void drawRuler(NVGcontext* vg);
	void drawLanes(NVGcontext* vg);
	void drawCellOverlays(NVGcontext* vg);
	void drawPlayhead(NVGcontext* vg);
	void drawTip(NVGcontext* vg);
};
