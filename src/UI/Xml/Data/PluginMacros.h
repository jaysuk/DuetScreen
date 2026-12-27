/*
 * PluginMacros.h
 *
 * A plugin's macros, the files in its macros/ folder, as they are on the printer: in a folder of the plugin's own in
 * the macros folder, e.g. 0:/macros/<id>/.
 */

#pragma once

#include <functional>
#include <string>
#include <vector>

namespace UI::Xml::PluginMacros
{
	/** Called once, from any thread, with why it failed, or empty */
	using Done = std::function<void(std::string error)>;

	/** The macros of the installed plugin `id`, their paths relative to its macros/ folder, in order */
	std::vector<std::string> of(const std::string& id);

	/** Why macros can't be written or deleted now; empty if they can */
	std::string blocked();

	/** A plugin was installed that wasn't there before: start its record of what it has put on the printer */
	void startRecord(const std::string& id);

	/**
	 * The files plugin `id` has put on the printer, in every version installed, as their paths there, in order. For a
	 * plugin installed before records were kept, where its macros would be.
	 */
	std::vector<std::string> onPrinter(const std::string& id);

	/** Write the macros of plugin `id` to the printer, one at a time, stopping at the first that fails */
	void copy(const std::string& id, Done done);

	/** Delete `files` (onPrinter()) of plugin `id` from the printer, then its folders there; once gone, its record */
	void erase(const std::string& id, const std::vector<std::string>& files, Done done);
} // namespace UI::Xml::PluginMacros
