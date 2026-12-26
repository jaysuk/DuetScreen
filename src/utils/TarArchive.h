/*
 * TarArchive.h
 *
 * Reads a .tar.gz from start to end, without unpacking it: screen updates are checked with it, and plugins are checked
 * and unpacked with it.
 */

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace TarArchive
{
	/** One entry of an archive */
	struct Entry
	{
		std::string name;  ///< Its path, without a leading "./"
		char type = '0';   ///< The tar type: '0' or '\0' a file, '5' a folder, '2' a link, …
		uint64_t size = 0; ///< Bytes of data it holds
	};

	/** What to do with an entry's data */
	enum class Take
	{
		Skip, ///< Read past it
		Read, ///< Give it to the receiver
		Stop, ///< Read no further
	};

	/**
	 * Read the archive at `path` through. `choose` is asked about each entry, and `receive`, if given, is handed the
	 * data of those it chose.
	 * @return whether the archive was read to its end and is whole; false if it can't be read, is damaged or cut short,
	 * or `choose` stopped it
	 */
	bool read(const std::filesystem::path& path,
			  const std::function<Take(const Entry&)>& choose,
			  const std::function<void(const Entry&, std::string&&)>& receive = {});
} // namespace TarArchive
