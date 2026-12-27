/*
 * PluginsSource.h
 *
 * The plugins installed, for Settings > Plugins. The names it publishes are declared in fields(), and listed
 * in the UI API reference (docs/XML_UI_API.md).
 */

#pragma once

#include "DataSource.h"
#include "UI/Xml/Binding/List.h"
#include "UI/Xml/Binding/Subjects.h"
#include <string>

namespace UI::Xml
{
	/** A row of the plugins list */
	class PluginRow : public Row
	{
	  public:
		/** Declare the row's fields */
		void fields(FieldVisitor& f) override;

		StringSubject<64> id;		///< `id`
		StringSubject<96> title;	///< `title`
		StringSubject<256> detail; ///< `detail`
		IntSubject enabled;			///< `enabled`
		IntSubject macros;			///< `macros`
	};

	/** A row of the plugins found on USB drives */
	class PluginFileRow : public Row
	{
	  public:
		/** Declare the row's fields */
		void fields(FieldVisitor& f) override;

		StringSubject<256> path;   ///< `path`
		StringSubject<96> title;   ///< `title`
		StringSubject<256> detail; ///< `detail`
	};

	class PluginsSource : public DataSource
	{
	  public:
		/** Create the source. Nothing is published until DataSources::start(). */
		PluginsSource();

		/** Declare `source.plugins.*` */
		void fields(FieldVisitor& f) override;

		/** Read the plugin folder again */
		void update() override;

		/** Nothing to clear: the plugins are the screen's, not the printer's */
		void clear() override {}

		/** Turn plugin `id` on if it is off, else off, and build the UI again */
		void toggle(const std::string& id);

		/** Delete plugin `id` and build the UI again */
		void remove(const std::string& id);

		/** Write the macros of plugin `id` to the printer, saying how it went */
		void copyMacros(const std::string& id);

	  protected:
		/** Follow the USB drives coming and going */
		void onInit() override;

	  private:
		/** List the plugins on the USB drives */
		void findOnDrives();

		IntSubject m_drives;					///< `drives`
		IntSubject m_foundCount;				///< `found_count`
		List<PluginFileRow> m_found;			///< `found`
		IntSubject m_count;		///< `count`
		List<PluginRow> m_list; ///< `list`
	};
} // namespace UI::Xml
