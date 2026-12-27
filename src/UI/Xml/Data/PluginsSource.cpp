/*
 * PluginsSource.cpp
 */

#include "PluginsSource.h"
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

	PluginsSource::PluginsSource()
		: DataSource("plugins")
	{
	}

	void PluginsSource::fields(FieldVisitor& f)
	{
		f.field("count", m_count, "How many plugins are installed");
		f.list("list", m_list, "The plugins installed, in id order");
	}

	void PluginsSource::update()
	{
		ZoneScoped;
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
