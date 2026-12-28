/*
 * ScreenBackup.cpp
 */

#include "ScreenBackup.h"
#include "Debug.h"
#include "Storage.h"
#include "UI/Xml/Layout/LayoutLibrary.h"
#include "UI/Xml/Layout/LayoutStore.h"
#include "ZipStore.h"
#include "utils/StorageHelper.h"
#include <algorithm>
#include <array>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace Backup::ScreenBackup
{
	namespace
	{
		constexpr std::string_view MANIFEST = "manifest.json";
		constexpr std::string_view SETTINGS = "settings.json";

		/** The folders of the user bundle folder that are backed up */
		constexpr std::array<std::string_view, 2> FOLDERS = {UI::Xml::Layouts::LOCAL_BUNDLE,
															 UI::Xml::LayoutLibrary::SAVED_FOLDER};

		/** Whether `name` is a file of one of FOLDERS that stays inside it */
		bool isBackedUp(std::string_view name)
		{
			const fs::path path(name);
			if (path.is_absolute() || path.extension() != ".json" || name.find('\\') != std::string_view::npos ||
				std::any_of(path.begin(), path.end(), [](const fs::path& part) { return part == ".."; }))
			{
				return false;
			}
			return std::any_of(FOLDERS.begin(),
							   FOLDERS.end(),
							   [&](std::string_view folder) { return *path.begin() == fs::path(folder); });
		}

		/** The settings a backup holds, of all those in `all` */
		nlohmann::json screenSettings(const nlohmann::json& all)
		{
			nlohmann::json kept = nlohmann::json::object();
			if (all.contains("ui") && all["ui"].is_object())
			{
				kept["ui"] = all["ui"];
			}
			for (const char* key : {"lang_code", "brightness"})
			{
				if (all.contains("sys") && all["sys"].contains(key))
				{
					kept["sys"][key] = all["sys"][key];
				}
			}
			return kept;
		}
	} // namespace

	std::string create(const fs::path& userDir)
	{
		nlohmann::json manifest = {{"kind", KIND}, {"format", FORMAT}};
		std::vector<ZipStore::Entry> entries{
			{std::string(MANIFEST), manifest.dump(2) + "\n"},
			{std::string(SETTINGS), screenSettings(StorageHelper::all()).dump(2) + "\n"}};

		std::vector<std::string> names;
		for (const std::string_view folder : FOLDERS)
		{
			std::error_code ec;
			for (fs::recursive_directory_iterator it(userDir / folder, ec), end; !ec && it != end; it.increment(ec))
			{
				std::error_code look;
				const std::string name = it->path().lexically_relative(userDir).generic_string();
				if (it->is_regular_file(look) && isBackedUp(name))
				{
					names.push_back(name);
				}
			}
		}
		std::ranges::sort(names);
		for (const std::string& name : names)
		{
			std::ifstream file(userDir / name, std::ios::binary);
			std::stringstream text;
			text << file.rdbuf();
			entries.push_back({name, text.str()});
		}
		return ZipStore::write(entries);
	}

	std::expected<void, std::string> restore(std::string_view zip, const fs::path& userDir)
	{
		const auto entries = ZipStore::read(zip);
		if (!entries)
		{
			return std::unexpected(entries.error());
		}
		const auto parse = [&](std::string_view name) -> nlohmann::json
		{
			for (const auto& entry : *entries)
			{
				if (entry.name == name)
				{
					return nlohmann::json::parse(entry.data, nullptr, false);
				}
			}
			return nlohmann::json(nlohmann::json::value_t::discarded);
		};
		const nlohmann::json manifest = parse(MANIFEST);
		const nlohmann::json settings = parse(SETTINGS);
		if (!manifest.is_object() || manifest.value("kind", nlohmann::json()) != KIND ||
			manifest.value("format", nlohmann::json()) != FORMAT || !settings.is_object())
		{
			return std::unexpected("not a screen backup this firmware reads");
		}

		// The layouts made on the screen become the backup's, so those it doesn't have go: only once all of the
		// backup's are written, so that a full or failing card loses none
		std::string error;
		std::set<fs::path> written;
		for (const auto& entry : *entries)
		{
			if (!isBackedUp(entry.name))
			{
				continue;
			}
			const fs::path file = (userDir / entry.name).lexically_normal();
			if (!UI::Xml::Layouts::writeSafely(file, entry.data, error))
			{
				return std::unexpected(error);
			}
			written.insert(file);
		}
		std::vector<fs::path> extra;
		std::error_code ec;
		for (fs::recursive_directory_iterator it(userDir / UI::Xml::Layouts::LOCAL_BUNDLE, ec), end; !ec && it != end;
			 it.increment(ec))
		{
			std::error_code look;
			if (!it->is_directory(look) && !written.contains(it->path().lexically_normal()))
			{
				extra.push_back(it->path());
			}
		}
		for (const fs::path& file : extra)
		{
			if (!UI::Xml::Layouts::removeSafely(file, error))
			{
				return std::unexpected(error);
			}
		}
		StorageHelper::merge(screenSettings(settings));
		return {};
	}
} // namespace Backup::ScreenBackup
