/*
 * ZipStore.h
 *
 * The little of the ZIP format a screen backup needs: the backup service takes ZIP files, and a backup is small, so
 * its files are stored uncompressed. Only such archives are read back.
 */

#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace Backup::ZipStore
{
	/** One file of an archive */
	struct Entry
	{
		std::string name{}; // Its path in the archive, with `/` between folders
		std::string data{}; // Its contents
	};

	/** A ZIP archive holding `entries`, stored as they are */
	std::string write(const std::vector<Entry>& entries);

	/** The files of the archive `zip`, or why it can't be read: damaged, or one that compresses its files */
	std::expected<std::vector<Entry>, std::string> read(std::string_view zip);
} // namespace Backup::ZipStore
