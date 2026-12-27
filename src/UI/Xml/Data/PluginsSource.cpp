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
#include <fmt/format.h>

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
		/** The most plugins listed from the drives */
		constexpr size_t MAX_FOUND = 50;

		/** The plugins in `folder`, and in its folders `depth` deep, added to `found` */
		void findIn(const std::filesystem::path& folder, int depth, std::vector<std::filesystem::path>& found)
		{
			std::error_code ec;
			for (auto it = std::filesystem::directory_iterator(folder, ec);
				 !ec && it != std::filesystem::directory_iterator() && found.size() < MAX_FOUND;
				 it.increment(ec))
			{
				const std::string name = it->path().filename().string();
				std::error_code look;
				if (name.starts_with('.'))
				{
					continue;
				}
				if (it->is_directory(look) && depth > 0)
				{
					findIn(it->path(), depth - 1, found);
				}
				else if (it->is_regular_file(look) && PluginPackage::looksLikePlugin(name))
				{
					found.push_back(it->path());
				}
			}
		}
	} // namespace

	void PluginFileRow::fields(FieldVisitor& f)
	{
		f.field("path", path, "The file (actions.plugins.install)");
		f.field("title", title, "Its name, e.g. \"monitor-1.0.dsplugin\"");
		f.field("detail", detail, "The folder on the drive it is in; empty at the top");
	}

	PluginsSource::PluginsSource()
		: DataSource("plugins")
	{
	}

	void PluginsSource::fields(FieldVisitor& f)
	{
		f.field("drives", m_drives, "How many USB drives are plugged into the screen");
		f.field("found_count", m_foundCount, "How many plugin files are on them");
		f.list("found", m_found, "The plugin files on the drives, at the top or one folder down, by name");
		f.field("count", m_count, "How many plugins are installed");
		f.list("list", m_list, "The plugins installed, in id order");
	}

	void PluginsSource::onInit()
	{
		registerEventListener<EventType::UsbDrive>([this](const std::string&, bool) { findOnDrives(); });
		update();
	}

	void PluginsSource::findOnDrives()
	{
		ZoneScoped;
		const std::vector<std::string> drives = USB::UsbMonitor::getInstance().getMountedDrives();
		m_drives.set(static_cast<int32_t>(drives.size()));
		std::vector<std::pair<std::filesystem::path, std::string>> found; // Each with its folder on the drive
		for (const std::string& drive : drives)
		{
			std::vector<std::filesystem::path> files;
			findIn(drive, 1, files);
			for (const auto& file : files)
			{
				const std::string folder = file.parent_path().lexically_relative(drive).generic_string();
				found.emplace_back(file, folder == "." ? std::string() : folder);
			}
		}
		std::ranges::sort(found, {}, [](const auto& entry) { return entry.first.filename(); });
		m_foundCount.set(static_cast<int32_t>(found.size()));
		m_found.sync(found.size(),
					 [&found](PluginFileRow& row, size_t i)
					 {
						 row.path.set(found[i].first.string());
						 row.title.set(found[i].first.filename().string());
						 row.detail.set(found[i].second);
					 });
	}

	void PluginsSource::update()
	{
		ZoneScoped;
		findOnDrives();
		const std::vector<PluginPackage::Installed> plugins = PluginPackage::list(pluginsFolder());
		m_count.set(static_cast<int32_t>(plugins.size()));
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
