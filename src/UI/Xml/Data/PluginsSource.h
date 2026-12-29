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
#include <vector>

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
		IntSubject hasUpdate;		///< `has_update`
		StringSubject<256> update;	///< `update_path`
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

	/** A row of the plugins, not installed, whose files are still on a printer */
	class PluginLeftRow : public Row
	{
	  public:
		/** Declare the row's fields */
		void fields(FieldVisitor& f) override;

		StringSubject<64> id;	   ///< `id`
		StringSubject<128> detail; ///< `detail`
		IntSubject here;		   ///< `here`
	};

	/** A plugin file found on a USB drive */
	struct FoundPlugin
	{
		std::string path;
		std::string folder; ///< On the drive; empty at the top
		std::string id;		///< Empty if it can't be installed
		std::string name;	///< The plugin's, or the file's if it can't be installed
		std::string version;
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

		/** Open the dialog about the installed plugin @p id, with all its manifest says. */
		void showDetails(const std::string& id);

		/** Delete plugin `id` and build the UI again */
		void remove(const std::string& id);

		/** Write the macros of plugin `id` to the printer, saying how it went */
		void copyMacros(const std::string& id);

		/** Delete `files` of plugin `id` from the printer, saying how it went */
		void eraseFiles(const std::string& id, const std::vector<std::string>& files);

	  protected:
		/** Follow the USB drives coming and going */
		void onInit() override;

	  private:
		/** List the plugins on the USB drives, looked for on a thread of its own */
		void findOnDrives();

		/**
		 * List what is installed, with the newer file there is for each, and the drives' plugins that aren't: each
		 * plugin once
		 */
		void publish();

		/** List the plugins that are gone and have left files on a printer */
		void listLeft(const std::vector<std::string>& installed);

		IntSubject m_drives;		  ///< `drives`
		IntSubject m_foundCount;	  ///< `found_count`
		IntSubject m_foundMore;		  ///< `found_more`
		IntSubject m_readyCount;	  ///< `ready_count`
		IntSubject m_updateCount;	  ///< `update_count`
		IntSubject m_currentCount;	  ///< `current_count`
		List<PluginRow> m_updates;	  ///< `updates`
		std::vector<FoundPlugin> m_scanned; ///< What the last search of the drives found
		List<PluginFileRow> m_found;  ///< `found`
		IntSubject m_leftCount;		  ///< `left_count`
		List<PluginLeftRow> m_left;	  ///< `left`
		IntSubject m_count;			  ///< `count`
		List<PluginRow> m_list;		  ///< `list`
		StringSubject<64> m_details;			   ///< `details`
		StringSubject<96> m_detailsTitle;		   ///< `details_title`
		StringSubject<1024> m_detailsDescription; ///< `details_description`
		StringSubject<512> m_detailsProblem;	   ///< `details_problem`
		StringSubject<64> m_detailsVersion;		   ///< `details_version`
		StringSubject<128> m_detailsAuthor;		   ///< `details_author`
		StringSubject<128> m_detailsLicense;	   ///< `details_license`
		StringSubject<512> m_detailsMacros;		   ///< `details_macros`
		StringSubject<256> m_detailsHomepage;	   ///< `details_homepage`
		StringSubject<256> m_detailsLink;		   ///< `details_link`
		uint64_t m_search = 0;		  ///< Which search of the drives is wanted
	};
} // namespace UI::Xml
