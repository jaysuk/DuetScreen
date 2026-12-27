/*
 * Bundles.h
 *
 * Loads UI bundles: directories of XML components with a manifest.json.
 *
 *     {
 *       "id": "my-dashboard",
 *       "name": "My dashboard",
 *       "version": "1.0.0",
 *       "ui_api": "1.0",
 *       "components": ["components/fan_row.xml", "screens/main.xml"],
 *       "themes": ["themes/midnight.xml"],
 *       "widgets": ["widgets/fan.json"],
 *       "layouts": ["layouts/dashboard.json"],
 *       "fonts": ["fonts/Marker.ttf"],
 *       "icons": ["icons/mine/folder.png"]
 *     }
 *
 * A font is offered as a typeface named after its file, and an icon belongs to the icon set named by its folder (see
 * docs/XML_UI.md).
 *
 * A component's name is its file name without `.xml`, wherever it is in the bundle, so it must be unique in the
 * bundle; a theme's is its `name` attribute (see UI/Styles/Theme.h); a widget's is its file name without
 * `.json` (see Layout/WidgetCatalogue.h); a layout's is the slot it is for (see Layout/Layout.h). An entry may use one `*` wildcard in its file
 * name, e.g. "components/" followed by "*.xml"; and the folder just before that may be `**`, to look in its parent
 * folder and every folder below (the built-in manifest lists "components", "**" and "*.xml" joined by slashes).
 *
 * `ui_api` is the major.minor version of the UI API (data, actions, widgets) the bundle was written for; a bundle
 * for a different major version is not loaded.
 *
 * Bundles load in order: the built-in bundle, then each user bundle in name order, then the local bundle (`local/`,
 * the changes made on the screen; see Layout/LayoutStore.h). A component, theme or widget in a later bundle replaces
 * the one of the same name from an earlier bundle. A component that fails to load (malformed XML, an unknown
 * presenter) leaves the earlier definition in place and is reported as a LoadIssue.
 *
 * Safe mode: while the user bundle folder holds a file called SAFE_MODE, only the built-in bundle is loaded, so a
 * user bundle that makes the screen unusable can be undone from a computer.
 */

#pragma once

#include "UI/Styles/ThemeFile.h"
#include "UI/Xml/Layout/Layout.h"
#include "UI/Xml/Layout/WidgetCatalogue.h"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace UI::Xml
{
	/** Where bundles are loaded from */
	struct Paths
	{
		std::filesystem::path builtin; // The built-in bundle directory (contains manifest.json)
		std::filesystem::path user;	   // Directory of user bundle directories; empty for none
		std::filesystem::path plugins{}; ///< Directory of plugin directories (see loadAll()); empty for none
	};

	/** An icon a bundle brings */
	struct IconFile
	{
		std::filesystem::path file; ///< The image; its folder names the icon set, its file name the icon
	};

	/** A problem found while loading */
	struct LoadIssue
	{
		std::filesystem::path file; // File with the problem
		std::string message;		// What is wrong, e.g. "line 3: mismatched tag"
	};

	/** A loaded component */
	struct ComponentInfo
	{
		std::string name;			  // Component name
		std::string presenter;		  // Presenter named on its root element, or empty
		std::filesystem::path source; // File it was loaded from
		std::string bundle;			  // Id of the bundle it came from
	};

	namespace Bundles
	{
		/** What a load produced */
		struct Result
		{
			std::map<std::string, ComponentInfo, std::less<>> components; // Loaded components by name
			std::vector<Themes::ThemeFile> themes;						  // Themes read, in load order
			std::vector<WidgetDef> widgets;								  // Widgets read, in load order
			std::vector<LayoutFile> layouts;							  // Layouts read, in load order
			std::vector<std::filesystem::path> fonts; ///< Font files, in load order
			std::vector<IconFile> icons;			  ///< Icon files, in load order
			std::vector<LoadIssue> issues;								  // Problems found
			std::vector<std::filesystem::path> files; // Every file read (manifests and components), for hot reload
		};

		/** The name of the file that, in the user bundle folder, turns safe mode on */
		inline constexpr std::string_view SAFE_MODE_FILE = "SAFE_MODE";

		/**
		 * Load the built-in bundle, then the plugins, then the user bundles, registering their components with the XML
		 * engine.
		 *
		 * A plugin is a bundle that may only add to the UI, so it is refused whole if: its id isn't its folder's name,
		 * or isn't lower-case letters, digits and '-'; a component, widget, theme or icon set of its isn't named `<id>`
		 * or `<id>_…`, or is already in use; it brings layouts; a file pattern leaves its folder; or one of its XML or
		 * widget files names an `actions.system` action. The last looks at the files as written, so it doesn't catch a
		 * name a view puts together from parts while it runs.
		 */
		Result loadAll(const Paths& paths);

		/** Whether `id` can be a plugin's: lower-case letters, digits and '-' */
		bool isPluginId(std::string_view id);

		/** Whether a bundle whose "ui_api" is `api` can be loaded by this firmware */
		bool isSupportedApi(const std::string& api);

		/** Whether `api` is a later minor version than this firmware provides, so may use what it lacks */
		bool isNewerApi(const std::string& api);

		/**
		 * Why the plugin unpacked at `dir` would be refused, given what `loaded` holds; empty if it wouldn't. What came
		 * from the user bundles, or from the version of this plugin installed, doesn't count as in use.
		 */
		std::string checkPlugin(const std::filesystem::path& dir, const Result& loaded, const Paths& paths);

		/** Whether safe mode is on: only the built-in bundle is loaded */
		bool isSafeMode(const Paths& paths);
	} // namespace Bundles
} // namespace UI::Xml
