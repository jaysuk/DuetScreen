/*
 * PluginMacros.cpp
 */

#include "PluginMacros.h"
#include "Comm/Connection.h"
#include "ObjectModel/Directories.h"
#include "ObjectModel/PrinterStatus.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "i18n/i18n.h"
#include <algorithm>
#include <memory>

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

		/** Write the macros from `next` on, each once the one before is written */
		void copyFrom(std::shared_ptr<const std::vector<std::string>> macros,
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
			Comm::Connection::get().writeFile(
				target + name,
				std::move(*contents),
				[macros, next, source, target, done](std::expected<void, Comm::ReplyError> written)
				{
					if (!written)
					{
						done(written.error().message);
						return;
					}
					copyFrom(macros, next + 1, source, target, done);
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
		copyFrom(std::make_shared<const std::vector<std::string>>(of(id)),
				 0,
				 pluginsFolder() / id / "macros",
				 folderOf(id),
				 std::move(done));
	}

	void erase(const std::string& id, const std::vector<std::string>& macros, Done done)
	{
		if (std::string reason = blocked(); !reason.empty())
		{
			done(std::move(reason));
			return;
		}
		const std::string folder = folderOf(id);
		for (const std::string& name : macros)
		{
			Comm::Connection::get().deleteFile(folder + name);
		}
		Comm::Connection::get().deleteFile(folder.substr(0, folder.size() - 1),
										   [done](std::expected<void, Comm::ReplyError> deleted)
										   { done(deleted ? "" : deleted.error().message); });
	}
} // namespace UI::Xml::PluginMacros
