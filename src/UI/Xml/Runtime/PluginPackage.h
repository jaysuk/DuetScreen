/*
 * PluginPackage.h
 *
 * A plugin in one file, <id>-<version>.dsplugin: a .tar.gz of a plugin's folder (see Bundles.h), its manifest at the
 * top. This checks one, unpacks it and puts it in the plugin folder.
 *
 * It is unpacked into <plugins>/.staging/<id>/ and renamed to <plugins>/<id>/ once whole. The version it replaces
 * waits in <plugins>/.old/<id>/ while that happens, so recover() can put it back after a power cut.
 */

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace UI::Xml::PluginPackage
{
	inline constexpr std::string_view EXTENSION = ".dsplugin";
	inline constexpr uint64_t MAX_BYTES = 16 * 1024 * 1024; ///< Most a plugin may unpack to
	inline constexpr size_t MAX_FILES = 500;				///< Most files it may hold

	/** What a package says about itself */
	struct Info
	{
		std::string id;
		std::string name; ///< Name to show; the id if it gives none
		std::string version;
		std::string author;
		std::string description;
		std::string license;  ///< E.g. "GPL-3.0-or-later"
		std::string homepage; ///< Where it comes from, a web address
		std::vector<std::string> macros; ///< Files it copies to the printer; only inspect() fills this in
	};

	/** A file in a plugin's folder that turns it off */
	inline constexpr std::string_view DISABLED_FILE = "DISABLED";

	/** A plugin in the plugin folder */
	struct Installed
	{
		Info info; ///< Its manifest; only the id, the folder's name, if that can't be read
		bool disabled = false;
	};

	/** The plugins in `plugins`, in id order */
	std::vector<Installed> list(const std::filesystem::path& plugins);

	/** Turn plugin `id` on or off, from the next load; false if it couldn't be */
	bool setDisabled(const std::filesystem::path& plugins, const std::string& id, bool disabled);

	/** Delete plugin `id`; false if it couldn't be */
	bool remove(const std::filesystem::path& plugins, const std::string& id);

	/** Whether a file called `filename` is offered as a plugin */
	bool looksLikePlugin(std::string_view filename);

	/**
	 * Read the package at `path` through without unpacking it
	 * @return what it says about itself, or nullopt with `error` set if it can't be installed
	 */
	std::optional<Info> inspect(const std::filesystem::path& path, std::string& error);

	/** The version of plugin `id` installed in `plugins`, or empty */
	std::string installedVersion(const std::filesystem::path& plugins, const std::string& id);

	/**
	 * Unpack the package at `path` under `plugins`, ready for replace()
	 * @return the folder unpacked to, or nullopt with `error` set
	 */
	std::optional<std::filesystem::path>
	unpack(const std::filesystem::path& path, const std::filesystem::path& plugins, std::string& error);

	/**
	 * Put the unpacked folder `staged` in place in `plugins`, over any version there
	 * @return why it couldn't be, leaving what was there; empty once done
	 */
	std::string replace(const std::filesystem::path& staged, const std::filesystem::path& plugins);

	/** Finish with an install cut short: put back the version it was replacing, and remove what it left */
	void recover(const std::filesystem::path& plugins);
} // namespace UI::Xml::PluginPackage
