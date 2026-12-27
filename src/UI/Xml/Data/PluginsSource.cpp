/*
 * PluginsSource.cpp
 */

#include "PluginsSource.h"
#include "Hardware/Usb.h"
#include "Comm/Responses.h"
#include "Debug.h"
#include "PluginMacros.h"
#include "UI/Core/Model.h"
#include "UI/Xml/Layout/PageButtons.h"
#include "UI/Xml/Runtime/PluginPackage.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "i18n/i18n.h"
#include "utils/VersionNumber.h"
#include <algorithm>
#include <fmt/format.h>
#include <thread>

namespace UI::Xml
{
	namespace
	{
		/** Load the bundles again once the event being handled is over: that takes down the widget it came from */
		void reloadLater()
		{
			lv_async_call([](void*) { reload(); }, nullptr);
		}

		/** As reloadLater(), with sidebar buttons for the pages of plugin `id`, just turned on */
		void loadLater(const std::string& id)
		{
			lv_async_call(
				[](void* data)
				{
					const std::unique_ptr<std::string> plugin(static_cast<std::string*>(data));
					loadInstalledPlugin(*plugin);
				},
				new std::string(id));
		}

		/** Tell the user `text`; from any thread */
		void tell(ResponseType type, std::string text)
		{
			Model::get().post<EventType::Response>(type, std::move(text));
		}

		/** Why plugin `id` didn't load, or empty */
		std::string loadProblem(const std::string& id)
		{
			const std::string folder = (pluginsFolder() / id / "").string();
			for (const auto& issue : getIssues())
			{
				if (issue.file.string().starts_with(folder))
				{
					return issue.message;
				}
			}
			return {};
		}
	} // namespace

	void PluginRow::fields(FieldVisitor& f)
	{
		f.field("id", id, "The plugin's id (actions.plugins.toggle, actions.plugins.remove)");
		f.field("title", title, "Its name and version, e.g. \"Sliders 1.0\"");
		f.field("detail", detail, "Its author, or why it didn't load");
		f.field("enabled", enabled, "1 if it is turned on, else 0");
		f.field("macros", macros, "How many macros it has (actions.plugins.copy_macros)");
	}

	namespace
	{
		constexpr size_t MAX_FOUND = 100;	 ///< The most plugins listed from the drives
		constexpr int MAX_DEPTH = 8;		 ///< How many folders deep they are looked for
		constexpr size_t MAX_LOOKED = 20000; ///< The most files and folders looked at on a drive

		/** The plugin files on `drive`, added to `found` */
		void findIn(const std::filesystem::path& drive, std::vector<std::filesystem::path>& found)
		{
			std::error_code ec;
			size_t looked = 0;
			for (auto it = std::filesystem::recursive_directory_iterator(
					 drive, std::filesystem::directory_options::skip_permission_denied, ec);
				 !ec && it != std::filesystem::recursive_directory_iterator() && ++looked <= MAX_LOOKED;
				 it.increment(ec))
			{
				const std::string name = it->path().filename().string();
				std::error_code look;
				const bool folder = it->is_directory(look);
				if (name.starts_with('.') || (folder && it.depth() >= MAX_DEPTH))
				{
					if (folder)
					{
						it.disable_recursion_pending();
					}
				}
				else if (it->is_regular_file(look) && PluginPackage::looksLikePlugin(name))
				{
					found.push_back(it->path());
				}
			}
		}

		/** The version of the package at `path`, and how it stands to what is installed in `plugins` */
		std::string standing(const std::filesystem::path& path, const std::filesystem::path& plugins)
		{
			std::string error;
			const std::optional<PluginPackage::Info> info = PluginPackage::inspect(path, error);
			if (!info)
			{
				return std::string(_("plugins.unusable"));
			}
			const std::string version =
				info->version.empty() ? std::string() : std::string(_("plugins.version", info->version));
			const std::string installed = PluginPackage::installedVersion(plugins, info->id);
			if (installed.empty())
			{
				return version;
			}
			std::string is;
			if (installed == info->version)
			{
				is = _("plugins.same_version");
			}
			else
			{
				const auto offered = Version::parse(info->version);
				const auto had = Version::parse(installed);
				const int order = offered && had ? Version::compare(*offered, *had) : 0;
				is = order == 0	 ? _("plugins.other_version", installed)
					 : order > 0 ? _("plugins.newer_version", installed)
								 : _("plugins.older_version", installed);
			}
			return version.empty() ? is : version + " · " + is;
		}
	} // namespace

	void PluginFileRow::fields(FieldVisitor& f)
	{
		f.field("path", path, "The file (actions.plugins.install)");
		f.field("title", title, "Its name, e.g. \"monitor-1.0.dsplugin\"");
		f.field("detail", detail, "The folder on the drive it is in, its version, and whether it is installed");
	}

	void PluginLeftRow::fields(FieldVisitor& f)
	{
		f.field("id", id, "The plugin's id (actions.plugins.delete_files, actions.plugins.forget)");
		f.field("detail", detail, "How many files it has left, and where");
		f.field("here", here, "1 if any are on the connected printer, else 0");
	}

	PluginsSource::PluginsSource()
		: DataSource("plugins")
	{
	}

	void PluginsSource::fields(FieldVisitor& f)
	{
		f.field("drives", m_drives, "How many USB drives are plugged into the screen");
		f.field("found_count", m_foundCount, "How many plugin files are on them");
		f.field("found_more", m_foundMore, "1 if there are more plugin files than are listed, else 0");
		f.list("found", m_found, "The plugin files on the drives, by name");
		f.field("left_count", m_leftCount, "How many plugins not installed have files left on a printer");
		f.list("left", m_left, "Those plugins, in id order");
		f.field("count", m_count, "How many plugins are installed");
		f.list("list", m_list, "The plugins installed, in id order");
	}

	void PluginsSource::onInit()
	{
		registerEventListener<EventType::UsbDrive>([this](const std::string&, bool) { findOnDrives(); });
		registerEventListener<EventType::PrinterUniqueId>([this]() { update(); });
		update();
	}

	void PluginsSource::findOnDrives()
	{
		ZoneScoped;
		const std::vector<std::string> drives = USB::UsbMonitor::getInstance().getMountedDrives();
		m_drives.set(static_cast<int32_t>(drives.size()));
		const uint64_t search = ++m_search;
		if (drives.empty())
		{
			showFound({}, false);
			return;
		}
		std::weak_ptr<DataSource> self = weak_from_this();
		std::thread(
			[self, search, drives, plugins = pluginsFolder()]
			{
				tracy::SetThreadName("Plugin search");
				std::vector<std::pair<std::filesystem::path, std::string>> files; // Each with its folder on the drive
				for (const std::string& drive : drives)
				{
					std::vector<std::filesystem::path> onDrive;
					findIn(drive, onDrive);
					for (const auto& file : onDrive)
					{
						const std::string folder = file.parent_path().lexically_relative(drive).generic_string();
						files.emplace_back(file, folder == "." ? std::string() : folder);
					}
				}
				std::ranges::sort(files, {}, [](const auto& entry) { return entry.first.filename(); });
				const bool more = files.size() > MAX_FOUND;
				files.resize(std::min(files.size(), MAX_FOUND));
				std::vector<FoundPlugin> found;
				for (const auto& [file, folder] : files)
				{
					const std::string is = standing(file, plugins);
					const std::string between = folder.empty() || is.empty() ? "" : " · ";
					found.push_back({file.string(), file.filename().string(), folder + between + is});
				}
				auto source = self.lock();
				if (!source)
				{
					return;
				}
				UI_LOCK();
				auto& plugin = static_cast<PluginsSource&>(*source);
				if (search == plugin.m_search)
				{
					plugin.showFound(found, more);
				}
			})
			.detach();
	}

	void PluginsSource::showFound(const std::vector<FoundPlugin>& found, bool more)
	{
		m_foundCount.set(static_cast<int32_t>(found.size()));
		m_foundMore.set(more ? 1 : 0);
		m_found.sync(found.size(),
					 [&found](PluginFileRow& row, size_t i)
					 {
						 row.path.set(found[i].path);
						 row.title.set(found[i].title);
						 row.detail.set(found[i].detail);
					 });
	}

	void PluginsSource::listLeft(const std::vector<std::string>& installed)
	{
		std::vector<std::string> left = PluginMacros::recorded();
		std::erase_if(left, [&installed](const std::string& id)
					  { return std::ranges::find(installed, id) != installed.end(); });
		m_leftCount.set(static_cast<int32_t>(left.size()));
		m_left.sync(left.size(),
					[&left](PluginLeftRow& row, size_t i)
					{
						const size_t here = PluginMacros::onPrinter(left[i]).size();
						const size_t elsewhere = PluginMacros::elsewhere(left[i]);
						std::string detail;
						if (here > 0)
						{
							detail = _("plugins.left_here", static_cast<int>(here));
						}
						if (elsewhere > 0)
						{
							detail += detail.empty() ? "" : " · ";
							detail += _("plugins.left_elsewhere", static_cast<int>(elsewhere));
						}
						row.id.set(left[i]);
						row.detail.set(detail);
						row.here.set(here > 0 ? 1 : 0);
					});
	}

	void PluginsSource::update()
	{
		ZoneScoped;
		findOnDrives();
		const std::vector<PluginPackage::Installed> plugins = PluginPackage::list(pluginsFolder());
		m_count.set(static_cast<int32_t>(plugins.size()));
		std::vector<std::string> installed;
		for (const auto& plugin : plugins)
		{
			installed.push_back(plugin.info.id);
		}
		listLeft(installed);
		m_list.sync(plugins.size(),
					[&plugins](PluginRow& row, size_t i)
					{
						const auto& [info, disabled] = plugins[i];
						row.id.set(info.id);
						row.title.set(info.version.empty() ? info.name
														   : fmt::format("{:s} {:s}", info.name, info.version));
						const std::string problem = disabled ? std::string() : loadProblem(info.id);
						row.detail.set(problem.empty() ? info.author : std::string(_("plugins.not_loaded", problem)));
						row.enabled.set(disabled ? 0 : 1);
						row.macros.set(static_cast<int32_t>(PluginMacros::of(info.id).size()));
					});
	}

	void PluginsSource::toggle(const std::string& id)
	{
		for (const auto& [info, disabled] : PluginPackage::list(pluginsFolder()))
		{
			if (info.id != id)
			{
				continue;
			}
			if (!PluginPackage::setDisabled(pluginsFolder(), id, !disabled))
			{
				LOG_WARN("Couldn't turn plugin {:s} {:s}", id, disabled ? "on" : "off");
				reloadLater();
			}
			else if (disabled)
			{
				loadLater(id);
			}
			else
			{
				// Its pages go with it, so their buttons would open nothing
				PageButtons::removeForPlugin(id);
				reloadLater();
			}
		}
		update();
	}

	void PluginsSource::copyMacros(const std::string& id)
	{
		PluginMacros::copy(id,
						   [id](const std::string& error)
						   {
							   if (error.empty())
							   {
								   tell(ResponseType::SUCCESS, std::string(_("plugins.macros_copied", id)));
								   return;
							   }
							   tell(ResponseType::WARNING, std::string(_("plugins.macros_failed", id, error)));
						   });
	}

	void PluginsSource::eraseFiles(const std::string& id, const std::vector<std::string>& files)
	{
		std::weak_ptr<DataSource> self = weak_from_this();
		PluginMacros::erase(id,
							files,
							[self, id](const std::string& error)
							{
								if (error.empty())
								{
									tell(ResponseType::SUCCESS, std::string(_("plugins.files_deleted", id)));
								}
								else
								{
									tell(ResponseType::WARNING, std::string(_("plugins.files_left", id, error)));
								}
								if (auto source = self.lock())
								{
									UI_LOCK();
									source->update();
								}
							});
	}

	void PluginsSource::remove(const std::string& id)
	{
		if (PluginPackage::remove(pluginsFolder(), id))
		{
			PageButtons::removeForPlugin(id);
		}
		else
		{
			LOG_WARN("Couldn't remove plugin {:s}", id);
		}
		reloadLater();
		update();
	}
} // namespace UI::Xml
