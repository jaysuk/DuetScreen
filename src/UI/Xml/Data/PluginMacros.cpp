/*
 * PluginMacros.cpp
 */

#include "PluginMacros.h"
#include "Comm/Connection.h"
#include "Debug.h"
#include "UI/Xml/Layout/LayoutStore.h"
#include "ObjectModel/Directories.h"
#include "ObjectModel/PrinterStatus.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "i18n/i18n.h"
#include <algorithm>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>

namespace UI::Xml::PluginMacros
{
	namespace
	{
		namespace fs = std::filesystem;

		/** The printer's folder for plugin `id`'s macros, ending in '/'; empty while unknown */
		std::string folderOf(const std::string& id)
		{
			const std::string macros = OM::Directories::GetDirectory(OM::Directories::DirectoryType::MACROS);
			if (macros.empty())
			{
				return {};
			}
			return macros + (macros.ends_with('/') ? "" : "/") + id + "/";
		}

		/**
		 * Where plugin `id`'s record is: beside the plugin folder, not in it, so that it outlasts the plugin when its
		 * files are left on the printer
		 */
		fs::path recordOf(const std::string& id)
		{
			return fs::path(pluginsFolder().string() + "-files") / (id + ".json");
		}

		/** The paths recorded for plugin `id`, or nullopt if it has no record */
		std::optional<std::set<std::string>> readRecord(const std::string& id)
		{
			std::ifstream file(recordOf(id), std::ios::binary);
			if (!file)
			{
				return std::nullopt;
			}
			std::set<std::string> paths;
			const nlohmann::json record = nlohmann::json::parse(file, nullptr, false);
			for (const auto& path : record.is_array() ? record : nlohmann::json::array())
			{
				// Only what can be a plugin's is ever deleted
				if (path.is_string() && path.get<std::string>().find("/" + id + "/") != std::string::npos &&
					path.get<std::string>().find("..") == std::string::npos)
				{
					paths.insert(path.get<std::string>());
				}
			}
			return paths;
		}

		void writeRecord(const std::string& id, const std::set<std::string>& paths)
		{
			std::string error;
			if (!Layouts::writeSafely(recordOf(id), nlohmann::json(paths).dump(2) + "\n", error))
			{
				LOG_WARN("Recording the files of plugin {:s}: {:s}", id, error);
			}
		}

		/** Write the macros from `next` on, each once the one before is written */
		void copyFrom(const std::string& id,
					  std::shared_ptr<const std::vector<std::string>> macros,
					  size_t next,
					  fs::path source,
					  std::string target,
					  Done done)
		{
			if (next >= macros->size())
			{
				done({});
				return;
			}
			const std::string name = (*macros)[next];
			auto contents = Comm::FileContents::file((source / name).string(), std::make_shared<std::atomic_bool>(false));
			if (!contents)
			{
				done(contents.error().message);
				return;
			}
			// Noted before it is written: a write cut short can leave it there
			std::set<std::string> written = readRecord(id).value_or(std::set<std::string>{});
			if (written.insert(target + name).second)
			{
				writeRecord(id, written);
			}
			Comm::Connection::get().writeFile(
				target + name,
				std::move(*contents),
				[id, macros, next, source, target, done](std::expected<void, Comm::ReplyError> written)
				{
					if (!written)
					{
						done(written.error().message);
						return;
					}
					copyFrom(id, macros, next + 1, source, target, done);
				});
		}
	} // namespace

	std::vector<std::string> of(const std::string& id)
	{
		std::vector<std::string> macros;
		const fs::path folder = pluginsFolder() / id / "macros";
		std::error_code ec;
		for (auto it = fs::recursive_directory_iterator(folder, ec); !ec && it != fs::recursive_directory_iterator();
			 it.increment(ec))
		{
			std::error_code lookError;
			if (it->is_regular_file(lookError))
			{
				macros.push_back(it->path().lexically_relative(folder).generic_string());
			}
		}
		std::sort(macros.begin(), macros.end());
		return macros;
	}

	void startRecord(const std::string& id)
	{
		// One there already is of files left on the printer when the plugin was removed
		if (!readRecord(id))
		{
			writeRecord(id, {});
		}
	}

	std::vector<std::string> onPrinter(const std::string& id)
	{
		if (const auto record = readRecord(id))
		{
			return {record->begin(), record->end()};
		}
		std::string folder = folderOf(id);
		if (folder.empty())
		{
			folder = "0:/macros/" + id + "/";
		}
		std::vector<std::string> paths;
		for (const std::string& name : of(id))
		{
			paths.push_back(folder + name);
		}
		return paths;
	}

	std::string blocked()
	{
		const Comm::Connection& connection = Comm::Connection::get();
		if (!connection.isConnected())
		{
			return std::string(_("usb.not_connected"));
		}
		// Over USB and UART a file takes over the printer's channel until it is whole
		if (!connection.writesFilesAlongside() && OM::GetStatus() != OM::PrinterStatus::idle)
		{
			return std::string(_("plugins.not_idle"));
		}
		if (folderOf("x").empty())
		{
			return std::string(_("usb.no_folder"));
		}
		return {};
	}

	void copy(const std::string& id, Done done)
	{
		if (std::string reason = blocked(); !reason.empty())
		{
			done(std::move(reason));
			return;
		}
		copyFrom(id,
				 std::make_shared<const std::vector<std::string>>(of(id)),
				 0,
				 pluginsFolder() / id / "macros",
				 folderOf(id),
				 std::move(done));
	}

	void erase(const std::string& id, const std::vector<std::string>& files, Done done)
	{
		if (std::string reason = blocked(); !reason.empty())
		{
			done(std::move(reason));
			return;
		}
		// The files, then the folders they were in, the deepest (which sort last) first; the plugin's own last of all
		std::set<std::string> folders;
		for (const std::string& file : files)
		{
			Comm::Connection::get().deleteFile(file);
			const std::string own = "/" + id + "/";
			const size_t top = file.find(own) + own.size() - 1;
			for (size_t end = file.rfind('/'); end != std::string::npos && end >= top; end = file.rfind('/', end - 1))
			{
				folders.insert(file.substr(0, end));
			}
		}
		if (folders.empty())
		{
			done({});
			return;
		}
		for (auto it = folders.rbegin(); std::next(it) != folders.rend(); ++it)
		{
			Comm::Connection::get().deleteFile(*it);
		}
		Comm::Connection::get().deleteFile(*folders.begin(),
										   [id, done](std::expected<void, Comm::ReplyError> deleted)
										   {
											   if (deleted)
											   {
												   std::error_code ec;
												   fs::remove(recordOf(id), ec);
											   }
											   done(deleted ? "" : deleted.error().message);
										   });
	}
} // namespace UI::Xml::PluginMacros
