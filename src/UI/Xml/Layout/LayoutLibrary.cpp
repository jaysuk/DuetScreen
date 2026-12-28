/*
 * LayoutLibrary.cpp
 */

#include "LayoutLibrary.h"
#include "LayoutStore.h"
#include "UI/Xml/Runtime/JsonFields.h"
#include <algorithm>
#include <cctype>
#include <fmt/format.h>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace UI::Xml::LayoutLibrary
{
	namespace
	{
		std::filesystem::path s_folder; // Where saved layouts are kept; empty for none

		/** The file of the layout saved as `name` */
		std::filesystem::path fileOf(std::string_view name)
		{
			return s_folder / (std::string(name) + ".json");
		}
	} // namespace

	namespace
	{
		/** The layouts in the saved layout file `file`, called `name` in what went wrong */
		std::optional<std::vector<Layout>> read(const std::filesystem::path& path,
												std::string_view name,
												std::string& error)
		{
			constexpr std::uintmax_t MAX_BYTES = 1024 * 1024; // Far more than the layouts of every slot need
			std::error_code ec;
			std::ifstream file(path, std::ios::binary);
			if (!file || std::filesystem::file_size(path, ec) > MAX_BYTES)
			{
				error = fmt::format("there is no layout \"{:s}\"", name);
				return std::nullopt;
			}
			std::stringstream text;
			text << file.rdbuf();
			const nlohmann::json json = nlohmann::json::parse(text.str(), nullptr, false, true);
			if (json.is_discarded() || !json.is_object() || JsonFields::field<int32_t>(json, "format", 0) != FORMAT ||
				!json.contains("layouts") || !json["layouts"].is_array())
			{
				error = fmt::format("layout \"{:s}\" isn't a saved layout this firmware reads", name);
				return std::nullopt;
			}
			std::vector<Layout> layouts;
			for (const auto& entry : json["layouts"])
			{
				std::string problem;
				if (auto layout = Layout::fromJson(entry, problem))
				{
					layouts.push_back(std::move(*layout));
				}
				else
				{
					error = fmt::format("layout \"{:s}\": {:s}", name, problem);
					return std::nullopt;
				}
			}
			return layouts;
		}
	} // namespace

	void setFolder(std::filesystem::path dir)
	{
		s_folder = std::move(dir);
	}

	bool canSave()
	{
		return !s_folder.empty();
	}

	bool isValidName(std::string_view name)
	{
		const auto allowed = [](char c)
		{ return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == ' ' || c == '-' || c == '_'; };
		return !name.empty() && name.size() <= MAX_NAME && std::all_of(name.begin(), name.end(), allowed) &&
			   name.find_first_not_of(' ') != std::string_view::npos;
	}

	std::vector<std::string> names()
	{
		std::vector<std::string> result;
		std::error_code ec;
		if (s_folder.empty() || !std::filesystem::is_directory(s_folder, ec))
		{
			return result;
		}
		// Error codes throughout: a file that can't be looked at (a failing SD card) is left out, not a crash
		for (auto it = std::filesystem::directory_iterator(s_folder, ec);
			 !ec && it != std::filesystem::directory_iterator();
			 it.increment(ec))
		{
			std::error_code typeError;
			const std::string stem = it->path().stem().string();
			if (it->is_regular_file(typeError) && it->path().extension() == ".json" && isValidName(stem))
			{
				result.push_back(stem);
			}
		}
		std::sort(result.begin(), result.end());
		return result;
	}

	bool save(std::string_view name, const std::vector<Layout>& layouts, std::string& error)
	{
		error.clear();
		if (!canSave())
		{
			error = "layouts can't be saved (safe mode, or no user folder)";
			return false;
		}
		if (!isValidName(name))
		{
			error = fmt::format("\"{:s}\" can't name a layout", name);
			return false;
		}
		nlohmann::json json = nlohmann::json::object();
		json["format"] = FORMAT;
		json["name"] = name;
		json["layouts"] = nlohmann::json::array();
		for (const auto& layout : layouts)
		{
			json["layouts"].push_back(layout.toJson());
		}
		return Layouts::writeSafely(fileOf(name), json.dump(2) + "\n", error);
	}

	std::optional<std::vector<Layout>> load(std::string_view name, std::string& error)
	{
		error.clear();
		if (!isValidName(name))
		{
			error = fmt::format("\"{:s}\" can't name a layout", name);
			return std::nullopt;
		}
		return read(fileOf(name), name, error);
	}

	bool remove(std::string_view name)
	{
		if (!isValidName(name) || s_folder.empty())
		{
			return false;
		}
		std::error_code ec;
		const bool removed = std::filesystem::remove(fileOf(name), ec);
		std::filesystem::remove(std::filesystem::path(fileOf(name)) += ".bak", ec);
		return removed;
	}

	bool exportTo(std::string_view name, const std::filesystem::path& folder, std::string& error)
	{
		const auto layouts = load(name, error);
		if (!layouts)
		{
			return false;
		}
		std::ifstream file(fileOf(name), std::ios::binary);
		std::stringstream text;
		text << file.rdbuf();
		return Layouts::writeSafely(folder / (std::string(name) + std::string(EXPORT_EXTENSION)), text.str(), error);
	}

	std::vector<std::filesystem::path> exportsIn(const std::filesystem::path& folder)
	{
		std::vector<std::filesystem::path> found;
		std::error_code ec;
		for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
		{
			std::error_code look;
			const std::string file = it->path().filename().string();
			if (!file.starts_with('.') && it->path().extension() == EXPORT_EXTENSION && it->is_regular_file(look))
			{
				found.push_back(it->path());
			}
		}
		std::ranges::sort(found);
		return found;
	}

	std::optional<std::string> importFrom(const std::filesystem::path& file, std::string& error)
	{
		error.clear();
		const std::string stem = file.stem().string();
		const auto layouts = read(file, stem, error);
		if (!layouts)
		{
			return std::nullopt;
		}
		std::string name = stem;
		for (int number = 2; isValidName(name); number++)
		{
			std::string ignored;
			const auto held = load(name, ignored);
			std::error_code ec;
			if (!std::filesystem::exists(fileOf(name), ec))
			{
				return save(name, *layouts, error) ? std::optional(name) : std::nullopt;
			}
			if (held == layouts)
			{
				return name;
			}
			const std::string suffix = fmt::format(" {:d}", number);
			name = stem.substr(0, MAX_NAME - suffix.size()) + suffix;
		}
		error = fmt::format("\"{:s}\" can't name a layout: use letters, digits, spaces, - and _", name);
		return std::nullopt;
	}
} // namespace UI::Xml::LayoutLibrary
