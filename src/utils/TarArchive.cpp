/*
 * TarArchive.cpp
 */

#include "TarArchive.h"
#include "Debug.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <optional>
#include <zlib.h>

namespace TarArchive
{
	namespace
	{
		constexpr uint64_t maxEntrySize = 1ULL << 40; ///< The largest file an archive may say it holds: 1 TiB, far over

		/** A tar header's number at `field`, `length` bytes: octal, or GNU's base-256 for a large one; none if it is
		 * neither, or too large */
		std::optional<uint64_t> tarNumber(const char* field, size_t length)
		{
			if ((static_cast<unsigned char>(field[0]) & 0x80) != 0)
			{
				uint64_t value = static_cast<unsigned char>(field[0]) & 0x7F;
				for (size_t i = 1; i < length; i++)
				{
					if (value >> 56 != 0)
					{
						return std::nullopt; // Larger than can be held
					}
					value = (value << 8) | static_cast<unsigned char>(field[i]);
				}
				return value;
			}
			uint64_t value = 0;
			size_t i = 0;
			while (i < length && field[i] == ' ')
			{
				i++;
			}
			if (i == length || field[i] < '0' || field[i] > '7')
			{
				return std::nullopt;
			}
			for (; i < length && field[i] >= '0' && field[i] <= '7'; i++)
			{
				value = value * 8 + static_cast<uint64_t>(field[i] - '0');
			}
			return value;
		}

		/** Whether the 512-byte tar header `header` is whole: its checksum matches */
		bool tarHeaderValid(const std::array<char, 512>& header)
		{
			const std::optional<uint64_t> stated = tarNumber(header.data() + 148, 8);
			uint64_t sum = 0;
			for (size_t i = 0; i < header.size(); i++)
			{
				sum += i >= 148 && i < 156 ? ' ' : static_cast<unsigned char>(header[i]);
			}
			return stated && *stated == sum;
		}

		/** A tar header's text field at `field`, up to `length` bytes or its terminating zero */
		std::string tarText(const char* field, size_t length)
		{
			return std::string(field, strnlen(field, length));
		}

		/** Read the next `length` bytes of `archive`, or skip them (`into` null); false if it ends first */
		bool readArchive(gzFile archive, uint64_t length, std::string* into)
		{
			std::array<char, 64 * 1024> buffer{};
			while (length > 0)
			{
				const auto piece = static_cast<unsigned>(std::min<uint64_t>(length, buffer.size()));
				if (gzread(archive, buffer.data(), piece) != static_cast<int>(piece))
				{
					return false;
				}
				if (into != nullptr)
				{
					into->append(buffer.data(), piece);
				}
				length -= piece;
			}
			return true;
		}

		/** The path a pax header sets for the entry after it, or empty */
		std::string paxPath(const std::string& records)
		{
			// Records are "<length> <key>=<value>\n"
			for (size_t at = 0; at < records.size();)
			{
				const size_t space = records.find(' ', at);
				if (space == std::string::npos)
				{
					break;
				}
				const unsigned long length = std::strtoul(records.c_str() + at, nullptr, 10);
				if (length <= space - at + 1 || length > records.size() - at)
				{
					break;
				}
				const std::string record = records.substr(space + 1, at + length - space - 2);
				if (record.starts_with("path="))
				{
					return record.substr(5);
				}
				at += length;
			}
			return {};
		}
	} // namespace

	bool read(const std::filesystem::path& path,
			  const std::function<Take(const Entry&)>& choose,
			  const std::function<void(const Entry&, std::string&&)>& receive)
	{
		ZoneScoped;
		const std::unique_ptr<gzFile_s, int (*)(gzFile)> archive(gzopen(path.c_str(), "rb"), &gzclose);
		if (!archive)
		{
			return false;
		}
		gzbuffer(archive.get(), 128 * 1024);
		std::array<char, 512> header{};
		std::string longName; // The next entry's name, from a GNU or pax entry before it
		while (gzread(archive.get(), header.data(), header.size()) == static_cast<int>(header.size()))
		{
			if (std::all_of(header.begin(), header.end(), [](char c) { return c == 0; }))
			{
				return true; // the end
			}
			const std::optional<uint64_t> size = tarNumber(header.data() + 124, 12);
			// A size that can't be is refused before it is rounded up, which would wrap around to a small one
			if (!tarHeaderValid(header) || !size || *size > maxEntrySize)
			{
				return false;
			}
			const uint64_t padded = (*size + 511) / 512 * 512;
			const char type = header[156];
			if (type == 'L' || type == 'x' || type == 'g')
			{
				std::string data;
				// A name is short: anything larger here is not one
				if (*size > 64 * 1024 || !readArchive(archive.get(), padded, &data))
				{
					return false;
				}
				data.resize(static_cast<size_t>(*size));
				if (type == 'L')
				{
					longName = tarText(data.data(), data.size());
				}
				else if (type == 'x')
				{
					longName = paxPath(data);
				}
				continue;
			}

			Entry entry{.name = longName, .type = type, .size = *size};
			longName.clear();
			if (entry.name.empty())
			{
				const std::string prefix = tarText(header.data() + 345, 155);
				entry.name = tarText(header.data(), 100);
				entry.name = prefix.empty() ? entry.name : prefix + "/" + entry.name;
			}
			if (entry.name.starts_with("./"))
			{
				entry.name.erase(0, 2);
			}

			const Take take = choose(entry);
			if (take == Take::Stop)
			{
				return false;
			}
			std::string data;
			const bool wanted = take == Take::Read && receive;
			if (!readArchive(archive.get(), padded, wanted ? &data : nullptr))
			{
				return false;
			}
			if (wanted)
			{
				data.resize(static_cast<size_t>(*size));
				receive(entry, std::move(data));
			}
		}
		return false;
	}
} // namespace TarArchive
