// Movements — small helpers for building context menus.
#pragma once
#include "plugin.hpp"

// A text box inside a menu. Enter applies the text and closes the menu.
struct MenuTextField : ui::TextField {
	std::function<void(std::string)> apply;

	MenuTextField() {
		box.size.x = 130.f;
	}

	void onSelectKey(const SelectKeyEvent& e) override {
		if (e.action == GLFW_PRESS && (e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER)) {
			if (apply)
				apply(text);
			ui::MenuOverlay* overlay = getAncestorOfType<ui::MenuOverlay>();
			if (overlay)
				overlay->requestDelete();
			e.consume(this);
			return;
		}
		ui::TextField::onSelectKey(e);
	}
};

// Adds a text box to a menu. With `focus`, it is ready to type into straight away.
inline MenuTextField* addMenuTextField(ui::Menu* menu, const std::string& initial,
		std::function<void(std::string)> apply, bool focus = false) {
	MenuTextField* field = new MenuTextField;
	field->text = initial;
	field->apply = apply;
	menu->addChild(field);
	if (focus) {
		APP->event->setSelectedWidget(field);
		field->selectAll();
	}
	return field;
}

// A submenu holding a text box, e.g. "Start ▸ [5.1]".
inline ui::MenuItem* createTextSubmenu(const std::string& label, const std::string& rightText,
		const std::string& hint, std::function<std::string()> initial, std::function<void(std::string)> apply) {
	return createSubmenuItem(label, rightText, [=](ui::Menu* menu) {
		if (!hint.empty())
			menu->addChild(createMenuLabel(hint));
		addMenuTextField(menu, initial(), apply, true);
	});
}

inline bool parseFloat(const std::string& text, float& out) {
	char* end = NULL;
	float v = std::strtof(text.c_str(), &end);
	if (end == text.c_str() || !std::isfinite(v))
		return false;
	out = v;
	return true;
}
