/*
 * LayoutEditor.cpp
 */

#include "LayoutEditor.h"
#include "LayoutStore.h"
#include "PageButtons.h"
#include "UI/Core/Navigation.h"
#include "WidgetCatalogue.h"
#include <algorithm>

namespace UI::Xml
{
	namespace
	{
		constexpr std::string_view DASHBOARD = "dashboard";
	} // namespace

	LayoutEditor& LayoutEditor::get()
	{
		static LayoutEditor editor;
		return editor;
	}

	void LayoutEditor::begin()
	{
		m_drafts.clear();
		for (const auto& slot : Layouts::slots())
		{
			if (const Layout* layout = Layouts::find(slot))
			{
				Layout& draft = m_drafts.emplace(slot, *layout).first->second;
				if (draft.kind == LayoutKind::Free)
				{
					draft.orientation = Layouts::orientation(); // The other shape's, if it has none for this one
				}
			}
		}
		m_editing = true;
		m_selection = {};
		m_undo.clear();
		m_gestureStart.reset();
		notify();
	}

	void LayoutEditor::cancel()
	{
		if (!m_editing)
		{
			return;
		}
		m_editing = false;
		// Every slot: a page the edit deleted has no draft
		for (const auto& slot : Layouts::slots())
		{
			Layouts::revert(slot);
		}
		m_drafts.clear();
		m_selection = {};
		m_undo.clear();
		m_gestureStart.reset();
		notify();
	}

	bool LayoutEditor::done(std::string& error)
	{
		error.clear();
		if (!m_editing)
		{
			return true;
		}
		m_editing = false;
		bool saved = true;
		for (const auto& [slot, draft] : m_drafts)
		{
			const Layout* current = Layouts::saved(slot);
			if (current != nullptr && draft.sameButForShape(*current))
			{
				Layouts::revert(slot);
				continue;
			}
			std::string problem;
			if (!Layouts::save(draft, problem) && saved)
			{
				error = problem;
				saved = false;
			}
		}
		for (const auto& slot : Layouts::slots())
		{
			const Layout* kept = Layouts::saved(slot);
			std::string problem;
			if (!m_drafts.contains(slot) && kept != nullptr && kept->page && !Layouts::removePage(slot, problem) &&
				saved)
			{
				error = problem;
				saved = false;
			}
		}
		m_drafts.clear();
		m_selection = {};
		m_undo.clear();
		m_gestureStart.reset();
		notify();
		return saved;
	}

	const Layout* LayoutEditor::draft(std::string_view slot) const
	{
		const auto it = m_drafts.find(slot);
		return it == m_drafts.end() ? nullptr : &it->second;
	}

	const LayoutItem* LayoutEditor::selectedItem() const
	{
		const Layout* layout = draft(m_selection.slot);
		return layout == nullptr || m_selection.item.empty() ? nullptr : layout->find(m_selection.item);
	}

	void LayoutEditor::select(const std::string& slot, const std::string& id)
	{
		const Selection selection{.slot = slot, .item = id, .point = std::nullopt};
		if (m_editing && selection != m_selection)
		{
			m_selection = selection;
			notify();
		}
	}

	void LayoutEditor::selectPlace(const std::string& slot, std::optional<Point> point)
	{
		const Selection selection{.slot = slot, .item = {}, .point = point};
		if (m_editing && selection != m_selection)
		{
			m_selection = selection;
			notify();
		}
	}

	void LayoutEditor::clearSelection()
	{
		if (m_selection != Selection{})
		{
			m_selection = {};
			notify();
		}
	}

	bool LayoutEditor::canRemove() const
	{
		const LayoutItem* item = selectedItem();
		return item != nullptr && !item->locked;
	}

	bool LayoutEditor::canConfigure() const
	{
		const LayoutItem* item = selectedItem();
		return item != nullptr && !item->locked; // Its settings, and its rule
	}

	std::string LayoutEditor::targetSlot() const
	{
		if (!m_selection.slot.empty())
		{
			return m_selection.slot;
		}
		// Else the page on screen; the home screen is the dashboard
		const std::string_view screen = getCurrentScreenName();
		const auto shown = m_drafts.find(screen.empty() ? std::string_view("dashboard") : screen);
		if (shown != m_drafts.end() && shown->second.kind == LayoutKind::Free)
		{
			return shown->first;
		}
		for (const auto& [slot, layout] : m_drafts)
		{
			if (layout.kind == LayoutKind::Free)
			{
				return slot;
			}
		}
		return m_drafts.empty() ? std::string() : m_drafts.begin()->first;
	}

	void LayoutEditor::beginGesture()
	{
		if (m_editing)
		{
			m_gestureStart = m_drafts;
		}
	}

	void LayoutEditor::endGesture()
	{
		if (!m_gestureStart)
		{
			return;
		}
		const bool changedAnything = *m_gestureStart != m_drafts;
		if (changedAnything)
		{
			m_undo.push_back(std::move(*m_gestureStart));
		}
		m_gestureStart.reset();
		if (changedAnything)
		{
			notify();
		}
	}

	bool LayoutEditor::place(const std::string& slot, const std::string& id, const Rect& rect)
	{
		Layout* layout = editable(slot);
		LayoutItem* item = layout && layout->kind == LayoutKind::Free ? layout->find(id) : nullptr;
		if (item == nullptr || item->rect() == rect)
		{
			return false;
		}
		if (const WidgetDef* widget = WidgetCatalogue::find(item->widget))
		{
			if (rect.w < widget->minSize.width || rect.h < widget->minSize.height || rect.w > widget->maxSize.width ||
				rect.h > widget->maxSize.height)
			{
				return false;
			}
		}
		const std::vector<Rect> others = layout->taken(id);
		if (!Geometry::isFree(rect, layout->area(), others))
		{
			return false;
		}
		record();
		item->setRect(rect);
		changed(slot);
		return true;
	}

	bool LayoutEditor::moveTo(const std::string& slot, const std::string& id, size_t index)
	{
		Layout* layout = editable(slot);
		if (layout == nullptr || layout->kind != LayoutKind::Strip)
		{
			return false;
		}
		auto& items = layout->items;
		const auto it =
			std::find_if(items.begin(), items.end(), [&id](const LayoutItem& item) { return item.id == id; });
		if (it == items.end())
		{
			return false;
		}
		const auto from = static_cast<size_t>(it - items.begin());
		index = std::min(index, items.size() - 1);
		if (from == index)
		{
			return false;
		}
		record();
		LayoutItem moving = std::move(*it);
		items.erase(it);
		items.insert(items.begin() + static_cast<std::ptrdiff_t>(index), std::move(moving));
		changed(slot);
		return true;
	}

	std::optional<std::string> LayoutEditor::add(const std::string& widgetId)
	{
		const std::string slot = targetSlot();
		Layout* layout = editable(slot);
		const WidgetDef* widget = WidgetCatalogue::find(widgetId);
		if (layout == nullptr || widget == nullptr || !widget->fits(*layout) ||
			(widgetId == PageButtons::WIDGET && !canAddPageButton()))
		{
			return std::nullopt;
		}

		LayoutItem item{.id = layout->newId(widgetId), .widget = widgetId};
		auto at = layout->items.end();
		if (layout->kind == LayoutKind::Free)
		{
			// At the selected point (or the area's corner), or as near to it as there is room, at the default size or
			// else the smallest
			const Point near = m_selection.slot == slot && m_selection.point ? *m_selection.point : Point{};
			const std::vector<Rect> taken = layout->taken();
			std::optional<Rect> place;
			for (const Size& size : {widget->defaultSize, widget->minSize})
			{
				const Size fitted{std::min(size.width, layout->width), std::min(size.height, layout->height)};
				place = Geometry::findFree(layout->area(), taken, fitted, near, Geometry::gap());
				if (place)
				{
					break;
				}
			}
			if (!place || place->w < widget->minSize.width || place->h < widget->minSize.height)
			{
				return std::nullopt;
			}
			item.setRect(*place);
		}
		else if (const LayoutItem* selected = selectedItem(); selected != nullptr && m_selection.slot == slot)
		{
			// After the selected item
			at = std::find_if(layout->items.begin(),
							  layout->items.end(),
							  [selected](const LayoutItem& other) { return other.id == selected->id; }) +
				 1;
		}

		record();
		const std::string id = item.id;
		layout->items.insert(at, std::move(item));
		m_selection = {.slot = slot, .item = id, .point = std::nullopt};
		changed(slot);
		return id;
	}

	bool LayoutEditor::removeSelected()
	{
		if (!canRemove())
		{
			return false;
		}
		record();
		const std::string slot = m_selection.slot;
		std::erase_if(m_drafts.at(slot).items, [this](const LayoutItem& item) { return item.id == m_selection.item; });
		m_selection = {};
		changed(slot);
		return true;
	}

	bool LayoutEditor::setSetting(const std::string& name, const nlohmann::json& value)
	{
		if (!canConfigure())
		{
			return false;
		}
		LayoutItem* item = m_drafts.at(m_selection.slot).find(m_selection.item);
		const WidgetDef* widget = WidgetCatalogue::find(item->widget);
		const SettingDef* setting = widget ? widget->setting(name) : nullptr;
		const auto accepted = setting ? setting->accept(value) : std::nullopt;
		if (!accepted)
		{
			return false;
		}
		if (item->settings.contains(name) && item->settings[name] == *accepted)
		{
			return true;
		}
		record();
		item->settings[name] = *accepted;
		changed(m_selection.slot);
		return true;
	}

	bool LayoutEditor::canRule() const
	{
		const LayoutItem* item = selectedItem();
		return item != nullptr && !item->locked;
	}

	bool LayoutEditor::setRule(const std::optional<WidgetRule>& rule, size_t index)
	{
		if (!canRule() || (rule && !rule->problem().empty()))
		{
			return false;
		}
		LayoutItem* item = m_drafts.at(m_selection.slot).find(m_selection.item);
		std::vector<WidgetRule> rules = item->rules;
		if (index > rules.size() || (rule && index >= MAX_RULES))
		{
			return false;
		}
		if (!rule)
		{
			if (index < rules.size())
			{
				rules.erase(rules.begin() + static_cast<std::ptrdiff_t>(index));
			}
		}
		else if (index == rules.size())
		{
			rules.push_back(*rule);
		}
		else
		{
			rules[index] = *rule;
		}
		if (item->rules == rules)
		{
			return true;
		}
		record();
		item->rules = rules;
		changed(m_selection.slot);
		return true;
	}

	bool LayoutEditor::setSnap(const std::string& slot, bool snap)
	{
		Layout* layout = editable(slot);
		if (layout == nullptr || layout->kind != LayoutKind::Free)
		{
			return false;
		}
		if (layout->snap != snap)
		{
			record();
			layout->snap = snap;
			changed(slot);
		}
		return true;
	}

	size_t LayoutEditor::apply(const std::vector<Layout>& layouts)
	{
		std::vector<Layout> usable;
		size_t room = 0; // For pages deleted since the layouts were saved
		if (m_editing && m_drafts.contains(DASHBOARD))
		{
			const std::vector<std::string> names = pages();
			const auto own = static_cast<size_t>(std::count_if(
				names.begin(), names.end(), [this](const std::string& slot) { return isUserPage(slot); }));
			room = MAX_USER_PAGES - std::min(own, MAX_USER_PAGES);
		}
		for (Layout layout : layouts)
		{
			const Layout* current = draft(layout.slot);
			if (current != nullptr && layout.slot == PageButtons::SIDEBAR)
			{
				keepButtonsOfNewerPages(layout, *current, layouts);
			}
			if (current == nullptr && layout.page && layout.slot.starts_with(Layouts::USER_PAGE_PREFIX) && room > 0)
			{
				room--;
				layout.orientation = Layouts::orientation();
				usable.push_back(std::move(layout));
				continue;
			}
			if (current == nullptr || current->kind != layout.kind)
			{
				continue;
			}
			layout.orientation = current->orientation;
			if (*current != layout)
			{
				usable.push_back(std::move(layout));
			}
		}
		if (usable.empty())
		{
			return 0;
		}
		record();
		for (Layout& layout : usable)
		{
			const std::string slot = layout.slot;
			m_drafts.insert_or_assign(slot, std::move(layout));
			Layouts::preview(m_drafts.at(slot)); // A page brought back has nothing shown yet
			if (m_selection.slot == slot)
			{
				m_selection = {};
			}
			// Repaired as it is shown: locked items are put back, and what doesn't fit is moved
			changed(slot);
		}
		return usable.size();
	}

	bool LayoutEditor::canAddPageButton() const
	{
		const Layout* sidebar = draft(PageButtons::SIDEBAR);
		return sidebar != nullptr && PageButtons::count(*sidebar) < PageButtons::MAX;
	}

	void LayoutEditor::keepButtonsOfNewerPages(Layout& loaded,
											   const Layout& current,
											   const std::vector<Layout>& layouts) const
	{
		for (const auto& slot : pages())
		{
			const bool saved = std::any_of(
				layouts.begin(), layouts.end(), [&slot](const Layout& layout) { return layout.slot == slot; });
			if (!saved && PageButtons::has(current, slot))
			{
				PageButtons::add(loaded, slot);
			}
		}
	}

	std::vector<Layout> LayoutEditor::drafts() const
	{
		std::vector<Layout> result;
		for (const auto& [slot, layout] : m_drafts)
		{
			result.push_back(layout);
		}
		return result;
	}

	void LayoutEditor::reset(const std::string& slot)
	{
		Layout* layout = editable(slot);
		const Layout* fallback = Layouts::defaultFor(slot);
		if (layout == nullptr)
		{
			return;
		}
		// The user's own page has no default: it goes back to empty
		std::optional<Layout> target = fallback ? std::optional(*fallback) : std::nullopt;
		if (target)
		{
			target->orientation = layout->orientation;
		}
		if (!target && layout->page)
		{
			target = *layout;
			target->items.clear();
		}
		if (!target || *layout == *target)
		{
			return;
		}
		record();
		*layout = std::move(*target);
		if (m_selection.slot == slot)
		{
			m_selection = {};
		}
		changed(slot);
	}

	void LayoutEditor::undo()
	{
		if (!m_editing || m_undo.empty())
		{
			return;
		}
		Drafts before = std::move(m_undo.back());
		m_undo.pop_back();
		std::swap(before, m_drafts);
		if ((selectedItem() == nullptr && !m_selection.item.empty()) ||
			(!m_selection.slot.empty() && !m_drafts.contains(m_selection.slot)))
		{
			m_selection = {};
		}
		// A page the undone change added goes again
		for (const auto& [slot, old] : before)
		{
			if (!m_drafts.contains(slot))
			{
				Layouts::hide(slot);
			}
		}
		for (const auto& [slot, draft] : m_drafts)
		{
			const auto old = before.find(slot);
			if (old == before.end() || old->second != draft)
			{
				Layouts::preview(draft);
			}
		}
		notify();
	}

	std::vector<std::string> LayoutEditor::pages() const
	{
		std::vector<std::string> names;
		for (const auto& [slot, layout] : m_drafts)
		{
			if (layout.page)
			{
				names.push_back(slot);
			}
		}
		return names;
	}

	bool LayoutEditor::isUserPage(std::string_view slot) const
	{
		const Layout* layout = draft(slot);
		return layout != nullptr && layout->page && Layouts::defaultFor(slot) == nullptr;
	}

	bool LayoutEditor::canAddPage() const
	{
		const std::vector<std::string> names = pages();
		const auto own =
			std::count_if(names.begin(), names.end(), [this](const std::string& slot) { return isUserPage(slot); });
		return m_editing && m_drafts.contains(DASHBOARD) && static_cast<size_t>(own) < MAX_USER_PAGES;
	}

	std::optional<std::string> LayoutEditor::addPage(const std::string& title, const std::string& icon)
	{
		if (!canAddPage() || title.empty())
		{
			return std::nullopt;
		}
		std::string slot;
		for (int n = 1; slot.empty() || m_drafts.contains(slot) || Layouts::saved(slot) != nullptr; n++)
		{
			slot = fmt::format("{:s}{:d}", Layouts::USER_PAGE_PREFIX, n);
		}
		record();
		// The dashboard's size: a page is edited and shown like it
		const Layout& dashboard = m_drafts.find(DASHBOARD)->second;
		m_drafts.emplace(slot,
						 Layout{.slot = slot,
								.orientation = dashboard.orientation,
								.width = dashboard.width,
								.height = dashboard.height,
								.page = LayoutPage{.title = title, .icon = icon}});
		Layouts::preview(m_drafts.at(slot));

		// With its button, if the sidebar has room; else it is reached from the list of pages
		if (const auto it = m_drafts.find(PageButtons::SIDEBAR);
			it != m_drafts.end() && PageButtons::add(it->second, slot))
		{
			changed(it->first);
		}
		else
		{
			notify();
		}
		return slot;
	}

	bool LayoutEditor::renamePage(const std::string& slot, const std::string& title, const std::string& icon)
	{
		const LayoutPage page{.title = title, .icon = icon};
		if (!isUserPage(slot) || title.empty() || *m_drafts.at(slot).page == page)
		{
			return false;
		}
		record();
		m_drafts.at(slot).page = page;
		changed(slot);
		return true;
	}

	bool LayoutEditor::removePage(const std::string& slot)
	{
		if (!isUserPage(slot))
		{
			return false;
		}
		record();
		m_drafts.erase(slot);
		if (m_selection.slot == slot || m_selection.slot == PageButtons::SIDEBAR)
		{
			m_selection = {};
		}
		if (const auto it = m_drafts.find(PageButtons::SIDEBAR); it != m_drafts.end())
		{
			PageButtons::remove(it->second, slot);
			changed(it->first);
		}
		Layouts::hide(slot);
		notify();
		return true;
	}

	void LayoutEditor::addListener(EditorListener* listener)
	{
		m_listeners.push_back(listener);
	}

	void LayoutEditor::removeListener(EditorListener* listener)
	{
		std::erase(m_listeners, listener);
	}

	Layout* LayoutEditor::editable(std::string_view slot)
	{
		if (!m_editing)
		{
			return nullptr;
		}
		const auto it = m_drafts.find(slot);
		return it == m_drafts.end() ? nullptr : &it->second;
	}

	void LayoutEditor::record()
	{
		if (!m_gestureStart)
		{
			m_undo.push_back(m_drafts);
		}
	}

	void LayoutEditor::changed(const std::string& slot)
	{
		Layouts::preview(m_drafts.at(slot));
		// The store repairs what it is shown, so the draft is what is really shown
		if (const Layout* shown = Layouts::find(slot))
		{
			m_drafts.at(slot) = *shown;
		}
		notify();
	}

	void LayoutEditor::notify()
	{
		const std::vector<EditorListener*> listeners = m_listeners;
		for (EditorListener* listener : listeners)
		{
			if (std::find(m_listeners.begin(), m_listeners.end(), listener) != m_listeners.end())
			{
				listener->onEditorChanged();
			}
		}
	}
} // namespace UI::Xml
