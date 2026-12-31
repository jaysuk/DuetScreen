/*
 * NavigationSource.cpp
 */

#include "NavigationSource.h"
#include "UI/Core/Navigation.h"
#include "UI/Xml/Layout/PageButtons.h"
#include <algorithm>

namespace UI::Xml
{
	NavigationSource::NavigationSource()
		: DataSource("navigation")
	{
	}

	NavigationSource::~NavigationSource()
	{
		Layouts::removeListener(this);
	}

	void NavigationSource::fields(FieldVisitor& f)
	{
		f.field("screen", m_screen, "Name of the open screen, or empty when the home screens are showing");
		f.field("added_buttons",
				m_addedButtons,
				"How many buttons the sidebar has besides the built-in ones, e.g. for the user's pages");
	}

	void NavigationSource::onInit()
	{
		registerEventListener<EventType::NavigationCurrentScreen>(this, &NavigationSource::screenChanged);
		Layouts::addListener(this);
	}

	void NavigationSource::update()
	{
		m_screen.set(getCurrentScreenName());
		onLayoutChanged(PageButtons::SIDEBAR);
	}

	void NavigationSource::onLayoutChanged(std::string_view slot)
	{
		if (slot != PageButtons::SIDEBAR)
		{
			return;
		}
		const Layout* shown = Layouts::find(slot);
		const Layout* builtin = Layouts::locksFor(slot);
		if (shown == nullptr || builtin == nullptr)
		{
			m_addedButtons.set(0);
			return;
		}
		m_addedButtons.set(static_cast<int32_t>(std::count_if(shown->items.begin(),
															  shown->items.end(),
															  [builtin](const LayoutItem& item)
															  { return builtin->find(item.id) == nullptr; })));
	}

	void NavigationSource::screenChanged(LvObj* screen)
	{
		m_screen.set(getViewName(screen));
	}
} // namespace UI::Xml
