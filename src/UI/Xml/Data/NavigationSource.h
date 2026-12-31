/*
 * NavigationSource.h
 *
 * Publishes which screen is open, so navigation controls can show it, e.g.
 * `<bind_state_if_eq subject="source.navigation.screen" state="checked" ref_value="control"/>`, and how many buttons
 * the sidebar has been given besides the built-in ones, so they can make room for them.
 *
 * The names it publishes are declared in fields(), and listed in the UI API reference (docs/XML_UI_API.md).
 */

#pragma once

#include "DataSource.h"
#include "UI/Xml/Binding/Subjects.h"
#include "UI/Xml/Layout/LayoutStore.h"
#include <string_view>

namespace UI
{
	class LvObj;
}

namespace UI::Xml
{
	class NavigationSource : public DataSource, public LayoutListener
	{
	  public:
		/** Create the source. Nothing is published until DataSources::start(). */
		NavigationSource();

		/** Stop following the sidebar's layout */
		~NavigationSource() override;

		/** Declare the `source.navigation.*` names */
		void fields(FieldVisitor& f) override;

		/** Read the open screen from Navigation, and the sidebar's layout */
		void update() override;

		/** The sidebar may have more buttons, or fewer */
		void onLayoutChanged(std::string_view slot) override;

		/** Navigation isn't printer data: nothing to forget */
		void clear() override {}

	  protected:
		/** Listen for screens opening and closing */
		void onInit() override;

	  private:
		/** A screen opened or closed */
		void screenChanged(LvObj* screen);

		StringSubject<32> m_screen; // Name of the open screen, or empty
		IntSubject m_addedButtons;	// Buttons in the sidebar besides the built-in ones
	};
} // namespace UI::Xml
