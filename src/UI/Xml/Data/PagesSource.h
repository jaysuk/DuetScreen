/*
 * PagesSource.h
 *
 * The pages there are (layouts with a "page" object), for the sidebar's page button to choose from. The names it
 * publishes are declared in fields(), and listed in the UI API reference (docs/XML_UI_API.md).
 */

#pragma once

#include "DataSource.h"
#include "UI/Xml/Binding/List.h"
#include "UI/Xml/Binding/Subjects.h"
#include "UI/Xml/Layout/LayoutStore.h"

namespace UI::Xml
{
	/** A row of the pages list */
	class PageRow : public Row
	{
	  public:
		/** Declare the row's fields */
		void fields(FieldVisitor& f) override;

		StringSubject<64> slot;	 ///< `slot`
		StringSubject<96> title; ///< `title`
	};

	class PagesSource : public DataSource, public LayoutListener
	{
	  public:
		/** Create the source, following the layouts. Nothing is published until DataSources::start(). */
		PagesSource();

		/** Stop following the layouts */
		~PagesSource() override;

		/** Declare `source.pages.*` */
		void fields(FieldVisitor& f) override;

		/** Read the pages again */
		void update() override;

		/** Nothing to clear: the pages are the screen's, not the printer's */
		void clear() override {}

		/** A layout changed: it may be a page that was added, renamed or deleted */
		void onLayoutChanged(std::string_view) override { update(); }

	  private:
		IntSubject m_count;	  ///< `count`
		List<PageRow> m_list; ///< `list`
	};
} // namespace UI::Xml
