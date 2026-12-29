/*
 * PluginPackage.cpp
 */

#include "PluginPackage.h"
#include "Bundles.h"
#include "Debug.h"
#include "utils/TarArchive.h"
#include <algorithm>
#include <fmt/format.h>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <unistd.h>

namespace UI::Xml::PluginPackage
{
	namespace
	{
		namespace fs = std::filesystem;

		constexpr std::string_view STAGING = ".staging";
		constexpr std::string_view OLD = ".old";

		bool isFile(const TarArchive::Entry& entry)
		{
			return entry.type == '0' || entry.type == '\0';
		}

		/** Whether `name` is UTF-8 without control characters: it is shown, and noted in a JSON file */
		bool isText(std::string_view name)
		{
			if (std::ranges::any_of(name, [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == 0x7f; }))
			{
				return false;
			}
			const std::string quoted =
				nlohmann::json(name).dump(-1, ' ', false, nlohmann::json::error_handler_t::ignore);
			return nlohmann::json::parse(quoted) == name;
		}

		/** Why `entry` may not be in a package; empty if it may */
		std::string entryProblem(const TarArchive::Entry& entry)
		{
			if (!isText(entry.name))
			{
				return "a file in it has a name that isn't text";
			}
			if (!isFile(entry) && entry.type != '5')
			{
				return fmt::format("'{:s}' is a link or other special file", entry.name);
			}
			const fs::path path(entry.name);
			const bool leaves = path.is_absolute() || entry.name.find('\\') != std::string::npos ||
								std::find(path.begin(), path.end(), "..") != path.end();
			if (leaves || (isFile(entry) && (entry.name.empty() || entry.name.ends_with('/'))))
			{
				return fmt::format("'{:s}' is outside the plugin", entry.name);
			}
			return {};
		}

		/** A manifest field that is text, or `missing` */
		std::string textField(const nlohmann::json& manifest, const char* key, std::string missing = {})
		{
			const auto it = manifest.find(key);
			return it != manifest.end() && it->is_string() ? it->get<std::string>() : std::move(missing);
		}

		/** Whether `id` names a folder in `plugins` that a plugin could be in: never `.`, `..` or a path */
		bool isPluginFolder(const fs::path& plugins, const std::string& id)
		{
			std::error_code ec;
			return !plugins.empty() && !id.empty() && !id.starts_with('.') && fs::path(id).filename() == id &&
				   fs::is_directory(plugins / id, ec);
		}

		/** What the manifest `text` says, or nullopt with `error` set */
		std::optional<Info> readInfo(const std::string& text, std::string& error)
		{
			const nlohmann::json manifest = nlohmann::json::parse(text, nullptr, false, true);
			if (manifest.is_discarded() || !manifest.is_object())
			{
				error = "manifest.json isn't valid JSON";
				return std::nullopt;
			}
			Info info;
			info.id = textField(manifest, "id");
			if (!Bundles::isPluginId(info.id))
			{
				error = "its id must be lower-case letters, digits and '-'";
				return std::nullopt;
			}
			const std::string api = textField(manifest, "ui_api");
			if (!Bundles::isSupportedApi(api) || Bundles::isNewerApi(api))
			{
				error =
					fmt::format("it needs UI API {:s}, which this firmware doesn't provide", api.empty() ? "?" : api);
				return std::nullopt;
			}
			info.name = textField(manifest, "name", info.id);
			info.version = textField(manifest, "version");
			info.author = textField(manifest, "author");
			info.description = textField(manifest, "description");
			info.license = textField(manifest, "license");
			info.homepage = textField(manifest, "homepage");
			return info;
		}
	} // namespace

	bool looksLikePlugin(std::string_view filename)
	{
		return filename.size() > EXTENSION.size() && filename.ends_with(EXTENSION);
	}

	std::optional<Info> inspect(const fs::path& path, std::string& error)
	{
		ZoneScoped;
		error.clear();
		uint64_t bytes = 0;
		size_t files = 0;
		std::set<std::string> names;
		std::optional<std::string> manifest;
		std::vector<std::string> macros;
		const bool whole = TarArchive::read(
			path,
			[&](const TarArchive::Entry& entry)
			{
				error = entryProblem(entry);
				if (error.empty() && isFile(entry))
				{
					files++;
					// Added without overflowing: a header can claim any size
					bytes += std::min(entry.size, MAX_BYTES + 1);
					if (bytes > MAX_BYTES || files > MAX_FILES)
					{
						error = "it is too large";
					}
					else if (!names.insert(fs::path(entry.name).lexically_normal().string()).second)
					{
						error = fmt::format("'{:s}' is in it twice", entry.name);
					}
				}
				if (!error.empty())
				{
					return TarArchive::Take::Stop;
				}
				if (isFile(entry) && entry.name.starts_with("macros/"))
				{
					macros.push_back(entry.name.substr(7));
				}
				return isFile(entry) && entry.name == "manifest.json" ? TarArchive::Take::Read : TarArchive::Take::Skip;
			},
			[&manifest](const TarArchive::Entry&, std::string&& data) { manifest = std::move(data); });
		if (!error.empty())
		{
			return std::nullopt;
		}
		if (!whole)
		{
			error = "the file is damaged or incomplete";
			return std::nullopt;
		}
		if (!manifest)
		{
			error = "it has no manifest.json";
			return std::nullopt;
		}
		std::optional<Info> info = readInfo(*manifest, error);
		if (info)
		{
			info->macros = std::move(macros);
		}
		return info;
	}

	std::string installedVersion(const fs::path& plugins, const std::string& id)
	{
		std::ifstream file(plugins / id / "manifest.json");
		const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		std::string error;
		const std::optional<Info> info = readInfo(text, error);
		return info ? info->version : std::string();
	}

	std::vector<Installed> list(const fs::path& plugins)
	{
		ZoneScoped;
		std::vector<Installed> found;
		std::error_code ec;
		if (plugins.empty())
		{
			return found;
		}
		for (auto it = fs::directory_iterator(plugins, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
		{
			const std::string id = it->path().filename().string();
			std::error_code lookError;
			if (!isPluginFolder(plugins, id) || !fs::exists(it->path() / "manifest.json", lookError))
			{
				continue;
			}
			std::ifstream file(it->path() / "manifest.json");
			const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
			std::string error;
			std::optional<Info> info = readInfo(text, error);
			if (!info || info->id != id)
			{
				info = Info{};
				info->id = id;
				info->name = id;
			}
			found.push_back({std::move(*info), fs::exists(it->path() / DISABLED_FILE, lookError)});
		}
		std::sort(
			found.begin(), found.end(), [](const Installed& a, const Installed& b) { return a.info.id < b.info.id; });
		return found;
	}

	bool setDisabled(const fs::path& plugins, const std::string& id, bool disabled)
	{
		if (!isPluginFolder(plugins, id))
		{
			return false;
		}
		const fs::path marker = plugins / id / DISABLED_FILE;
		std::error_code ec;
		if (!disabled)
		{
			fs::remove(marker, ec);
		}
		else if (!std::ofstream(marker))
		{
			return false;
		}
		::sync();
		return !ec;
	}

	bool remove(const fs::path& plugins, const std::string& id)
	{
		if (!isPluginFolder(plugins, id))
		{
			return false;
		}
		std::error_code ec;
		fs::remove_all(plugins / id, ec);
		::sync();
		return !ec;
	}

	std::optional<fs::path> unpack(const fs::path& path, const fs::path& plugins, std::string& error)
	{
		ZoneScoped;
		if (plugins.empty())
		{
			error = "this screen has no plugin folder";
			return std::nullopt;
		}
		// Checked again here: the file may have changed since it was offered
		const std::optional<Info> info = inspect(path, error);
		if (!info)
		{
			return std::nullopt;
		}

		std::error_code ec;
		const fs::path staging = plugins / STAGING;
		fs::remove_all(staging, ec);
		const fs::path folder = staging / info->id;
		fs::create_directories(folder, ec);
		const fs::space_info space = ec ? fs::space_info{} : fs::space(folder, ec);
		if (ec)
		{
			error = fmt::format("can't write to {:s}: {:s}", plugins.string(), ec.message());
			return std::nullopt;
		}
		if (space.available < MAX_BYTES)
		{
			error = "there isn't enough space on the screen";
			return std::nullopt;
		}

		const bool whole = TarArchive::read(
			path,
			[&error](const TarArchive::Entry& entry)
			{
				error = entryProblem(entry);
				if (!error.empty())
				{
					return TarArchive::Take::Stop;
				}
				return isFile(entry) ? TarArchive::Take::Read : TarArchive::Take::Skip;
			},
			[&error, &folder](const TarArchive::Entry& entry, std::string&& data)
			{
				const fs::path file = folder / entry.name;
				std::error_code writeError;
				fs::create_directories(file.parent_path(), writeError);
				std::ofstream out(file, std::ios::binary);
				out.write(data.data(), static_cast<std::streamsize>(data.size()));
				out.close();
				if (!out && error.empty())
				{
					error = fmt::format("can't write {:s}", entry.name);
				}
			});
		if (!whole && error.empty())
		{
			error = "the file is damaged or incomplete";
		}
		if (!error.empty())
		{
			fs::remove_all(staging, ec);
			return std::nullopt;
		}
		return folder;
	}

	std::string replace(const fs::path& staged, const fs::path& plugins)
	{
		ZoneScoped;
		const fs::path name = staged.filename();
		const fs::path current = plugins / name;
		const fs::path old = plugins / OLD / name;
		::sync(); // the files are on the card before anything points at them

		std::error_code ec;
		fs::remove_all(old, ec);
		const bool replacing = fs::exists(current, ec);
		if (replacing)
		{
			fs::create_directories(old.parent_path(), ec);
			if (!ec)
			{
				fs::rename(current, old, ec);
			}
			if (ec)
			{
				return fmt::format("the version installed can't be moved: {:s}", ec.message());
			}
		}
		fs::rename(staged, current, ec);
		if (ec)
		{
			const std::string why = ec.message();
			recover(plugins);
			return fmt::format("it can't be put in place: {:s}", why);
		}
		fs::remove_all(plugins / OLD, ec);
		fs::remove_all(plugins / STAGING, ec);
		::sync();
		return {};
	}

	void recover(const fs::path& plugins)
	{
		ZoneScoped;
		std::error_code ec;
		if (plugins.empty())
		{
			return;
		}
		for (auto it = fs::directory_iterator(plugins / OLD, ec); !ec && it != fs::directory_iterator();
			 it.increment(ec))
		{
			const fs::path current = plugins / it->path().filename();
			std::error_code moveError;
			if (!fs::exists(current, moveError))
			{
				LOG_WARN("Putting back {:s}, whose replacement was cut short", current.string());
				fs::rename(it->path(), current, moveError);
				if (moveError)
				{
					LOG_ERROR("Couldn't put back {:s}: {:s}", current.string(), moveError.message());
					return; // keep what there is in .old
				}
			}
		}
		fs::remove_all(plugins / OLD, ec);
		fs::remove_all(plugins / STAGING, ec);
	}
} // namespace UI::Xml::PluginPackage
