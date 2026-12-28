/*
 * PageButtons.cpp
 */

#include "PageButtons.h"
#include "Debug.h"
#include "LayoutStore.h"
#include <algorithm>

namespace UI::Xml::PageButtons
{
	namespace
	{
		/** The slot of the page `item` opens, if it is a page button */
		std::string pageOf(const LayoutItem& item)
		{
			if (item.widget != WIDGET)
			{
				return {};
			}
			// "user_1" is the widget's default, also used for what isn't text: a layout just loaded isn't repaired yet
			const auto page = item.settings.find("page");
			return page != item.settings.end() && page->is_string() ? page->get<std::string>() : "user_1";
		}

		/** Save `sidebar`, logging why it couldn't be */
		void keep(const Layout& sidebar)
		{
			std::string error;
			if (!Layouts::save(sidebar, error))
			{
				LOG_WARN("Saving the sidebar: {:s}", error);
			}
		}
	} // namespace

	size_t count(const Layout& sidebar)
	{
		return static_cast<size_t>(std::count_if(
			sidebar.items.begin(), sidebar.items.end(), [](const LayoutItem& item) { return item.widget == WIDGET; }));
	}

	bool has(const Layout& sidebar, std::string_view slot)
	{
		return std::any_of(sidebar.items.begin(),
						   sidebar.items.end(),
						   [slot](const LayoutItem& item) { return pageOf(item) == slot; });
	}

	bool add(Layout& sidebar, const std::string& slot)
	{
		if (has(sidebar, slot) || count(sidebar) >= MAX)
		{
			return false;
		}
		LayoutItem button{.id = sidebar.newId(WIDGET), .widget = std::string(WIDGET)};
		button.settings["page"] = slot;
		const auto at = std::find_if(
			sidebar.items.begin(), sidebar.items.end(), [](const LayoutItem& item) { return item.locked; });
		sidebar.items.insert(at, std::move(button));
		return true;
	}

	bool remove(Layout& sidebar, std::string_view slot)
	{
		return std::erase_if(sidebar.items, [slot](const LayoutItem& item) { return pageOf(item) == slot; }) > 0;
	}

	bool belongsTo(std::string_view slot, std::string_view id)
	{
		// A user's page is nobody else's, even a plugin called "user"
		return !slot.starts_with(Layouts::USER_PAGE_PREFIX) &&
			   (slot == id || (slot.starts_with(id) && slot.substr(id.size()).starts_with('_')));
	}

	std::vector<std::string> pagesOf(std::string_view id)
	{
		std::vector<std::string> pages = Layouts::pages();
		std::erase_if(pages, [id](const std::string& slot) { return !belongsTo(slot, id); });
		return pages;
	}

	void addForPlugin(std::string_view id, const std::vector<std::string>& except)
	{
		const Layout* saved = Layouts::saved(SIDEBAR);
		if (saved == nullptr)
		{
			return;
		}
		Layout sidebar = *saved;
		bool changed = false;
		for (const auto& slot : pagesOf(id))
		{
			if (std::find(except.begin(), except.end(), slot) == except.end())
			{
				changed |= add(sidebar, slot);
			}
		}
		if (changed)
		{
			keep(sidebar);
		}
	}

	void removeForPlugin(std::string_view id)
	{
		const Layout* saved = Layouts::saved(SIDEBAR);
		if (saved == nullptr)
		{
			return;
		}
		Layout sidebar = *saved;
		bool changed = false;
		// By what the buttons name, not the pages loaded: a plugin that is off has none
		for (const auto& item : saved->items)
		{
			if (const std::string slot = pageOf(item); !slot.empty() && belongsTo(slot, id))
			{
				changed |= remove(sidebar, slot);
			}
		}
		if (changed)
		{
			keep(sidebar);
		}
	}
} // namespace UI::Xml::PageButtons
