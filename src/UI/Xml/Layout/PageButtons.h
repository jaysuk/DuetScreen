/*
 * PageButtons.h
 *
 * The sidebar's buttons for the pages the user or a plugin added (the `page_button` widget, whose `page` setting is
 * the page's slot).
 */

#pragma once

#include "Layout.h"
#include <string>
#include <string_view>
#include <vector>

namespace UI::Xml::PageButtons
{
	/** The slot of the sidebar's layout */
	inline constexpr std::string_view SIDEBAR = "sidebar";

	/** The id of the button's widget */
	inline constexpr std::string_view WIDGET = "page_button";

	/** The most there can be: the built-in buttons and the E-stop leave the sidebar no room for more */
	inline constexpr size_t MAX = 3;

	/** How many `sidebar` has */
	size_t count(const Layout& sidebar);

	/** Whether `sidebar` has a button for the page in `slot` */
	bool has(const Layout& sidebar, std::string_view slot);

	/**
	 * Put a button for the page in `slot` before the locked ones, unless there is one or there are MAX already
	 * @return whether one was added
	 */
	bool add(Layout& sidebar, const std::string& slot);

	/** Take away every button for the page in `slot`. @return whether there was one */
	bool remove(Layout& sidebar, std::string_view slot);

	/** Whether `slot` is a page of plugin `id`: `<id>`, or starting with `<id>_` */
	bool belongsTo(std::string_view slot, std::string_view id);

	/** The slots of the pages plugin `id` has loaded */
	std::vector<std::string> pagesOf(std::string_view id);

	/** Give each page of plugin `id` but those in `except` a button in the saved sidebar, as far as there is room */
	void addForPlugin(std::string_view id, const std::vector<std::string>& except = {});

	/** Take the buttons of plugin `id`'s pages out of the saved sidebar */
	void removeForPlugin(std::string_view id);
} // namespace UI::Xml::PageButtons
