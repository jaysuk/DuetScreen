/*
 * PluginsSource.cpp
 */

#include "PluginsSource.h"
#include "Comm/Responses.h"
#include "Debug.h"
#include "Hardware/Usb.h"
#include "PluginMacros.h"
#include "UI/Core/Model.h"
#include "UI/Xml/Layout/PageButtons.h"
#include "UI/Xml/Runtime/PluginPackage.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "i18n/i18n.h"
#include "utils/VersionNumber.h"
#include <algorithm>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <map>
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
		f.field("has_update", hasUpdate, "1 if a newer version is on a USB drive, else 0");
		f.field("update_path", update, "That version's file (actions.plugins.install)");
	}

	namespace
	{
		constexpr size_t MAX_FOUND = 100;	 ///< The most plugins listed from the drives
		constexpr size_t MAX_LINK = 200;	 ///< The longest web address shown as a QR code a phone can still read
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

		/** The package at `path`, in `folder` of its drive */
		FoundPlugin read(const std::filesystem::path& path, const std::string& folder)
		{
			FoundPlugin found{
				.path = path.string(), .folder = folder, .id = {}, .name = path.filename().string(), .version = {}};
			std::string error;
			if (const std::optional<PluginPackage::Info> info = PluginPackage::inspect(path, error))
			{
				found.id = info->id;
				found.name = info->name;
				found.version = info->version;
			}
			return found;
		}

		/** Whether version `offered` is newer than `had` */
		bool isNewer(const std::string& offered, const std::string& had)
		{
			const auto a = Version::parse(offered);
			const auto b = Version::parse(had);
			return a && b && Version::compare(*a, *b) > 0;
		}
	} // namespace

	void PluginFileRow::fields(FieldVisitor& f)
	{
		f.field("path", path, "The file (actions.plugins.install)");
		f.field("title", title, "The plugin's name, or the file's if it can't be installed");
		f.field("detail", detail, "Its version and the folder on the drive it is in, or why it can't be installed");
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
		f.field("ready_count", m_readyCount, "How many plugins on the drives aren't installed");
		f.list("found", m_found, "The plugins on the drives that aren't installed, the newest of each, by name");
		f.field("update_count", m_updateCount, "How many installed plugins have a newer version on a drive");
		f.list("updates", m_updates, "Those plugins, in id order");
		f.field("current_count", m_currentCount, "How many installed plugins have no newer version on a drive");
		f.field("left_count", m_leftCount, "How many plugins not installed have files left on a printer");
		f.list("left", m_left, "Those plugins, in id order");
		f.field("count", m_count, "How many plugins are installed");
		f.list("list", m_list, "Those plugins, in id order");
		f.field("details",
				m_details,
				"The id of the plugin whose details dialog is open (actions.plugins.details); empty when it is closed");
		f.field("details_title", m_detailsTitle, "That plugin's name");
		f.field("details_description", m_detailsDescription, "What it says it does; empty if it doesn't say");
		f.field("details_problem", m_detailsProblem, "Why it didn't load; empty if it did, or is turned off");
		f.field("details_version", m_detailsVersion, "Its version, e.g. \"1.0\"; empty if it doesn't say");
		f.field("details_author", m_detailsAuthor, "Who made it; empty if it doesn't say");
		f.field("details_license", m_detailsLicense, "Its licence, e.g. \"MIT\"; empty if it doesn't say");
		f.field("details_macros", m_detailsMacros, "Its macros, e.g. \"on.g, off.g\"; empty if it has none");
		f.field("details_homepage", m_detailsHomepage, "Its web page; empty if it doesn't say");
		f.field("details_link", m_detailsLink, "The same if it is a web address a phone can open, else empty");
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
			m_scanned.clear();
			m_foundMore.set(0);
			publish();
			return;
		}
		std::weak_ptr<DataSource> self = weak_from_this();
		std::thread(
			[self, search, drives]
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
					found.push_back(read(file, folder));
				}
				auto source = self.lock();
				if (!source)
				{
					return;
				}
				UI_LOCK();
				auto& plugins = static_cast<PluginsSource&>(*source);
				if (search == plugins.m_search)
				{
					plugins.m_scanned = std::move(found);
					plugins.m_foundMore.set(more ? 1 : 0);
					plugins.publish();
				}
			})
			.detach();
	}

	void PluginsSource::publish()
	{
		ZoneScoped;
		m_foundCount.set(static_cast<int32_t>(m_scanned.size()));
		const std::vector<PluginPackage::Installed> plugins = PluginPackage::list(pluginsFolder());

		// The newest file of each plugin, by id; files that can't be installed are kept apart, by path
		std::map<std::string, const FoundPlugin*> offered;
		for (const FoundPlugin& file : m_scanned)
		{
			auto [it, added] = offered.try_emplace(file.id.empty() ? "/" + file.path : file.id, &file);
			if (!added && isNewer(file.version, it->second->version))
			{
				it->second = &file;
			}
		}

		std::vector<std::pair<PluginPackage::Installed, const FoundPlugin*>> updates;
		std::vector<std::pair<PluginPackage::Installed, const FoundPlugin*>> current;
		std::vector<std::string> installed;
		for (const auto& plugin : plugins)
		{
			installed.push_back(plugin.info.id);
			const auto file = offered.find(plugin.info.id);
			const bool update = file != offered.end() && isNewer(file->second->version, plugin.info.version);
			(update ? updates : current).emplace_back(plugin, update ? file->second : nullptr);
			if (file != offered.end())
			{
				offered.erase(file);
			}
		}

		const auto show = [](PluginRow& row, const PluginPackage::Installed& plugin, const FoundPlugin* update)
		{
			const auto& [info, disabled] = plugin;
			row.id.set(info.id);
			row.title.set(info.version.empty() ? info.name : fmt::format("{:s} {:s}", info.name, info.version));
			const std::string problem = disabled ? std::string() : loadProblem(info.id);
			std::string detail = problem.empty() ? info.author : std::string(_("plugins.not_loaded", problem));
			if (update != nullptr)
			{
				detail = _("plugins.on_drive", update->version);
			}
			row.detail.set(detail);
			row.enabled.set(disabled ? 0 : 1);
			row.macros.set(static_cast<int32_t>(PluginMacros::of(info.id).size()));
			row.hasUpdate.set(update != nullptr ? 1 : 0);
			row.update.set(update != nullptr ? update->path : "");
		};
		m_count.set(static_cast<int32_t>(plugins.size()));
		m_updateCount.set(static_cast<int32_t>(updates.size()));
		m_currentCount.set(static_cast<int32_t>(current.size()));
		m_updates.sync(updates.size(),
					   [&](PluginRow& row, size_t i) { show(row, updates[i].first, updates[i].second); });
		m_list.sync(current.size(), [&](PluginRow& row, size_t i) { show(row, current[i].first, nullptr); });

		std::vector<const FoundPlugin*> ready;
		for (const auto& [key, file] : offered)
		{
			ready.push_back(file);
		}
		std::ranges::sort(ready, {}, [](const FoundPlugin* file) { return file->name; });
		m_readyCount.set(static_cast<int32_t>(ready.size()));
		m_found.sync(ready.size(),
					 [&ready](PluginFileRow& row, size_t i)
					 {
						 const FoundPlugin& file = *ready[i];
						 std::string detail = file.id.empty()		 ? std::string(_("plugins.unusable"))
											  : file.version.empty() ? std::string()
																	 : std::string(_("plugins.version", file.version));
						 if (!file.folder.empty())
						 {
							 detail += (detail.empty() ? "" : " · ") + file.folder;
						 }
						 row.path.set(file.path);
						 row.title.set(file.name);
						 row.detail.set(detail);
					 });
		listLeft(installed);
	}

	void PluginsSource::listLeft(const std::vector<std::string>& installed)
	{
		std::vector<std::string> left = PluginMacros::recorded();
		std::erase_if(
			left, [&installed](const std::string& id) { return std::ranges::find(installed, id) != installed.end(); });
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
		UI_LOCK(); // A search of the drives publishes from its own thread
		findOnDrives();
		publish();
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

	void PluginsSource::showDetails(const std::string& id)
	{
		ZoneScoped;
		const std::vector<PluginPackage::Installed> plugins = PluginPackage::list(pluginsFolder());
		const auto it = std::ranges::find(plugins, id, [](const auto& plugin) { return plugin.info.id; });
		if (it == plugins.end())
		{
			return;
		}
		const auto& [info, disabled] = *it;
		const std::string problem = disabled ? std::string() : loadProblem(id);
		const bool link = (info.homepage.starts_with("https://") || info.homepage.starts_with("http://")) &&
						  info.homepage.size() <= MAX_LINK;
		m_detailsTitle.set(info.name);
		m_detailsDescription.set(info.description);
		m_detailsProblem.set(problem.empty() ? std::string() : std::string(_("plugins.not_loaded", problem)));
		m_detailsVersion.set(info.version);
		m_detailsAuthor.set(info.author);
		m_detailsLicense.set(info.license);
		m_detailsMacros.set(fmt::format("{}", fmt::join(PluginMacros::of(id), ", ")));
		m_detailsHomepage.set(info.homepage);
		m_detailsLink.set(link ? info.homepage : std::string());
		m_details.set(id);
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
