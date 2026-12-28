/*
 * ZipStore.cpp
 */

#include "ZipStore.h"
#include <cstdint>
#include <zlib.h>

namespace Backup::ZipStore
{
	namespace
	{
		constexpr uint32_t LOCAL_SIGNATURE = 0x04034b50;
		constexpr uint32_t CENTRAL_SIGNATURE = 0x02014b50;
		constexpr uint32_t END_SIGNATURE = 0x06054b50;
		constexpr uint16_t VERSION = 20;
		constexpr uint16_t DATE_1980 = 0x21; // Entries are undated: the service dates each backup
		constexpr size_t LOCAL_SIZE = 30;

		void put16(std::string& out, uint32_t value)
		{
			out += static_cast<char>(value & 0xff);
			out += static_cast<char>((value >> 8) & 0xff);
		}

		void put32(std::string& out, uint32_t value)
		{
			put16(out, value);
			put16(out, value >> 16);
		}

		uint32_t get16(std::string_view in, size_t at)
		{
			return static_cast<uint8_t>(in[at]) | static_cast<uint32_t>(static_cast<uint8_t>(in[at + 1])) << 8;
		}

		uint32_t get32(std::string_view in, size_t at)
		{
			return get16(in, at) | get16(in, at + 2) << 16;
		}

		uint32_t checksum(std::string_view data)
		{
			return static_cast<uint32_t>(
				::crc32(0, reinterpret_cast<const Bytef*>(data.data()), static_cast<uInt>(data.size())));
		}

		/** The fields a file's local and central headers share, from "version needed" to the extra field's length */
		void putCommon(std::string& out, const Entry& entry)
		{
			put16(out, VERSION);
			put16(out, 0); // flags
			put16(out, 0); // stored
			put16(out, 0); // time
			put16(out, DATE_1980);
			put32(out, checksum(entry.data));
			put32(out, static_cast<uint32_t>(entry.data.size()));
			put32(out, static_cast<uint32_t>(entry.data.size()));
			put16(out, static_cast<uint32_t>(entry.name.size()));
			put16(out, 0); // extra field
		}
	} // namespace

	std::string write(const std::vector<Entry>& entries)
	{
		std::string out;
		std::string central;
		for (const Entry& entry : entries)
		{
			const auto offset = static_cast<uint32_t>(out.size());
			put32(out, LOCAL_SIGNATURE);
			putCommon(out, entry);
			out += entry.name;
			out += entry.data;

			put32(central, CENTRAL_SIGNATURE);
			put16(central, VERSION);
			putCommon(central, entry);
			put16(central, 0); // comment
			put16(central, 0); // disk
			put16(central, 0); // internal attributes
			put32(central, 0); // external attributes
			put32(central, offset);
			central += entry.name;
		}
		const auto start = static_cast<uint32_t>(out.size());
		out += central;
		put32(out, END_SIGNATURE);
		put16(out, 0);
		put16(out, 0);
		put16(out, static_cast<uint32_t>(entries.size()));
		put16(out, static_cast<uint32_t>(entries.size()));
		put32(out, static_cast<uint32_t>(central.size()));
		put32(out, start);
		put16(out, 0);
		return out;
	}

	std::expected<std::vector<Entry>, std::string> read(std::string_view zip)
	{
		std::vector<Entry> entries;
		size_t at = 0;
		while (at + 4 <= zip.size() && get32(zip, at) == LOCAL_SIGNATURE)
		{
			if (zip.size() - at < LOCAL_SIZE || get16(zip, at + 6) != 0 || get16(zip, at + 8) != 0)
			{
				return std::unexpected("not an archive this firmware reads");
			}
			const uint32_t crc = get32(zip, at + 14);
			const size_t size = get32(zip, at + 18);
			const size_t nameSize = get16(zip, at + 26);
			const size_t extra = get16(zip, at + 28);
			const size_t data = at + LOCAL_SIZE + nameSize + extra;
			if (data > zip.size() || size > zip.size() - data)
			{
				return std::unexpected("the archive is cut short");
			}
			Entry entry{std::string(zip.substr(at + LOCAL_SIZE, nameSize)), std::string(zip.substr(data, size))};
			if (checksum(entry.data) != crc)
			{
				return std::unexpected("the archive is damaged");
			}
			entries.push_back(std::move(entry));
			at = data + size;
		}
		if (at + 4 > zip.size() || get32(zip, at) != CENTRAL_SIGNATURE)
		{
			return std::unexpected("not an archive this firmware reads");
		}
		return entries;
	}
} // namespace Backup::ZipStore
