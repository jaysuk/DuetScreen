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
	 * The files plugin `id` has put on the connected printer, in every version installed, as their paths there, in
	 * order. For a plugin installed before records were kept, where its macros would be.
	 */
	std::vector<std::string> onPrinter(const std::string& id);

	/** How many files plugin `id` has put on printers other than the connected one */
	size_t elsewhere(const std::string& id);

	/** The plugins with files recorded on any printer, installed or not, in id order */
	std::vector<std::string> recorded();

	/** Stop keeping track of the files of plugin `id`, leaving them where they are */
	void forget(const std::string& id);

	/** Keep track of `files` as plugin `id`'s on the connected printer */
	void note(const std::string& id, const std::vector<std::string>& files);

	/** Write the macros of plugin `id` to the printer, one at a time, stopping at the first that fails */
	void copy(const std::string& id, Done done);

	/**
	 * Delete `files` (onPrinter()) of plugin `id` from the printer, then its folders there. What is gone is taken out
	 * of the record; what couldn't be deleted stays in it, and `done` says what was left.
	 */
	void erase(const std::string& id, const std::vector<std::string>& files, Done done);
} // namespace UI::Xml::PluginMacros
