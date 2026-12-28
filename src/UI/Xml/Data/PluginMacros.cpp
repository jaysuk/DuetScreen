/*
 * PluginMacros.cpp
 */

#include "PluginMacros.h"
#include "Comm/Connection.h"
#include "Comm/Replies.h"
#include "Debug.h"
#include "ObjectModel/Directories.h"
#include "ObjectModel/PrinterStatus.h"
#include "UI/Xml/Layout/LayoutStore.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "i18n/i18n.h"
#include <algorithm>
#include <fmt/format.h>
#include <fstream>
#include <map>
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

		/** A plugin's record: the paths on each printer, by the printer's id */
		using Record = std::map<std::string, std::set<std::string>>;

		/** The record of plugin `id`, or nullopt if it has none */
		std::optional<Record> readRecord(const std::string& id)
		{
			std::ifstream file(recordOf(id), std::ios::binary);
			if (!file)
			{
				return std::nullopt;
			}
			Record record;
			const nlohmann::json json = nlohmann::json::parse(file, nullptr, false);
			const auto add = [&record, &id](const std::string& printer, const nlohmann::json& paths)
			{
				for (const auto& path : paths.is_array() ? paths : nlohmann::json::array())
				{
					// Only what can be a plugin's is ever deleted
					if (path.is_string() && path.get<std::string>().find("/" + id + "/") != std::string::npos &&
						path.get<std::string>().find("..") == std::string::npos)
					{
						record[printer].insert(path.get<std::string>());
					}
				}
			};
			// An array is a record from before printers were told apart
			if (json.is_array())
			{
				add("", json);
			}
			else if (json.is_object())
			{
				for (const auto& [printer, paths] : json.items())
				{
					add(printer, paths);
				}
			}
			return record;
		}

		void writeRecord(const std::string& id, const Record& record)
		{
			nlohmann::json json = nlohmann::json::object();
			for (const auto& [printer, paths] : record)
			{
				if (!paths.empty())
				{
					json[printer] = paths;
				}
			}
			std::string error;
			if (!Layouts::writeSafely(recordOf(id), json.dump(2) + "\n", error))
			{
				LOG_WARN("Recording the files of plugin {:s}: {:s}", id, error);
			}
		}

		/** Whether files recorded under `printer` are on the connected one, as far as can be told */
		bool isConnectedPrinter(const std::string& printer)
		{
			return printer.empty() || printer == OM::GetPrinterUniqueId();
		}

		/** Delete `file`, then call `next` */
		void eraseEach(std::shared_ptr<const std::vector<std::string>> paths,
					   size_t next,
					   std::shared_ptr<std::map<std::string, std::string>> failed,
					   std::function<void()> then)
		{
			if (next >= paths->size())
			{
				then();
				return;
			}
			Comm::Connection::get().deleteFile(
				(*paths)[next],
				[paths, next, failed, then](std::expected<void, Comm::ReplyError> deleted)
				{
					if (!deleted)
					{
						failed->emplace((*paths)[next], deleted.error().message);
					}
					eraseEach(paths, next + 1, failed, then);
				});
		}

		/** Take what was deleted of `files` out of the record of plugin `id`, and `kept` of them not */
		void noteErased(const std::string& id, const std::vector<std::string>& files, const std::set<std::string>& kept)
		{
			Record record = readRecord(id).value_or(Record{});
			for (auto& [printer, paths] : record)
			{
				if (!isConnectedPrinter(printer))
				{
					continue;
				}
				for (const std::string& file : files)
				{
					if (!kept.contains(file))
					{
						paths.erase(file);
					}
				}
			}
			writeRecord(id, record);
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
			auto contents =
				Comm::FileContents::file((source / name).string(), std::make_shared<std::atomic_bool>(false));
			if (!contents)
			{
				done(contents.error().message);
				return;
			}
			// Noted before it is written: a write cut short can leave it there
			Record written = readRecord(id).value_or(Record{});
			if (written[OM::GetPrinterUniqueId()].insert(target + name).second)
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
			writeRecord(id, Record{});
		}
	}

	std::vector<std::string> onPrinter(const std::string& id)
	{
		if (const auto record = readRecord(id))
		{
			std::set<std::string> paths;
			for (const auto& [printer, files] : *record)
			{
				if (isConnectedPrinter(printer))
				{
					paths.insert(files.begin(), files.end());
				}
			}
			return {paths.begin(), paths.end()};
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

	size_t elsewhere(const std::string& id)
	{
		size_t count = 0;
		for (const auto& [printer, paths] : readRecord(id).value_or(Record{}))
		{
			count += isConnectedPrinter(printer) ? 0 : paths.size();
		}
		return count;
	}

	std::vector<std::string> recorded()
	{
		std::vector<std::string> ids;
		std::error_code ec;
		for (auto it = fs::directory_iterator(recordOf("x").parent_path(), ec); !ec && it != fs::directory_iterator();
			 it.increment(ec))
		{
			const std::string id = it->path().stem().string();
			if (it->path().extension() == ".json" && !readRecord(id).value_or(Record{}).empty())
			{
				ids.push_back(id);
			}
		}
		std::sort(ids.begin(), ids.end());
		return ids;
	}

	void forget(const std::string& id)
	{
		std::error_code ec;
		fs::remove(recordOf(id), ec);
	}

	void note(const std::string& id, const std::vector<std::string>& files)
	{
		Record record = readRecord(id).value_or(Record{});
		std::set<std::string>& paths = record[OM::GetPrinterUniqueId()];
		for (const std::string& file : files)
		{
			// One from before printers were told apart is left where it is
			if (!record[""].contains(file))
			{
				paths.insert(file);
			}
		}
		writeRecord(id, record);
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
		const std::string own = *folders.begin();
		auto paths = std::make_shared<std::vector<std::string>>(files);
		paths->insert(paths->end(), folders.rbegin(), folders.rend());
		auto failed = std::make_shared<std::map<std::string, std::string>>();
		eraseEach(paths,
				  0,
				  failed,
				  [id, files, own, failed, done]
				  {
					  const auto ownFailed = failed->find(own);
					  if (ownFailed == failed->end())
					  {
						  noteErased(id, files, {});
						  done({});
						  return;
					  }
					  // Deleting fails for what isn't there too, so see what is
					  Comm::Connection::get().listFiles(
						  own,
						  0,
						  [id, files, own, failed, done, reason = ownFailed->second](
							  std::expected<Comm::FileList, Comm::ReplyError> listed)
						  {
							  if (!listed && !listed.error().unanswered)
							  {
								  noteErased(id, files, {});
								  done({});
								  return;
							  }
							  std::set<std::string> kept;
							  for (const std::string& file : files)
							  {
								  if (failed->contains(file))
								  {
									  kept.insert(file);
								  }
							  }
							  std::string left;
							  for (const auto& entry : listed ? listed->files : decltype(listed->files){})
							  {
								  left += (left.empty() ? "" : ", ") + entry.name;
							  }
							  noteErased(id, files, kept);
							  done(left.empty() ? reason : fmt::format("{:s}/: {:s}", own, left));
						  });
				  });
	}
} // namespace UI::Xml::PluginMacros
