/*
 * ScreenBackup.h
 *
 * A backup of what the user set up on the screen: the layouts made and saved on it (the local bundle and saved/ of the
 * user bundle folder), and the settings of the screen itself: everything under `ui`, the language and the brightness.
 * The printer's address and password, the networks, developer and debug settings are never in one.
 */

#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace Backup::ScreenBackup
{
	/** What a backup's manifest says it is */
	inline constexpr std::string_view KIND = "duetscreen-screen-backup";

	/** The current format */
	inline constexpr int FORMAT = 1;

	/** A backup, as a ZIP, of the layouts in `userDir` and the screen's settings */
	std::string create(const std::filesystem::path& userDir);

	/**
	 * Put back a backup made by create(): the layouts made on the screen become the backup's, its saved layouts are
	 * added, and its settings replace those they name
	 */
	std::expected<void, std::string> restore(std::string_view zip, const std::filesystem::path& userDir);
} // namespace Backup::ScreenBackup
