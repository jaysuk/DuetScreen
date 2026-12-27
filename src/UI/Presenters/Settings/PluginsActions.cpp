/*
 * PluginsActions.cpp
 */

#include "PluginsActions.h"
#include "Debug.h"
#include "UI/Xml/Data/PluginMacros.h"
#include "UI/Xml/Data/DataSources.h"
#include "UI/Xml/Data/PluginsSource.h"
#include "UI/Xml/Dialogs/Prompts.h"
#include "UI/Xml/View/Actions.h"
#include "i18n/i18n.h"

namespace UI::PluginsActions
{
	namespace
	{
		/** Delete plugin `id`, first noting its macros, to offer to delete them from the printer too */
		void removePlugin(const std::string& id)
		{
			auto* source = Xml::DataSources::find<Xml::PluginsSource>();
			if (source == nullptr)
			{
				return;
			}
			const std::vector<std::string> macros = Xml::PluginMacros::of(id);
			source->remove(id);
			if (macros.empty() || !Xml::PluginMacros::blocked().empty())
			{
				return;
			}
			Xml::Prompts::askQuestion({.title = _("plugins.remove_title"),
									   .text = _("plugins.remove_macros", id),
									   .yes = _("plugins.remove"),
									   .no = _("plugins.keep"),
									   .onYes =
										   [id, macros]
									   {
										   Xml::PluginMacros::erase(id,
																	macros,
																	[](const std::string& error)
																	{
																		if (!error.empty())
																		{
																			LOG_WARN("Couldn't delete macros: {:s}", error);
																		}
																	});
									   }});
		}
	} // namespace

	void registerAll()
	{
		Xml::Actions::addGlobal("plugins.toggle",
								"Turn the plugin whose id is `arg` on or off, and build the UI again",
								[](const Xml::ActionArgs& args)
								{
									if (auto* source = Xml::DataSources::find<Xml::PluginsSource>())
									{
										source->toggle(args.arg);
									}
								});
		Xml::Actions::addGlobal("plugins.copy_macros",
								"Write the macros of the plugin whose id is `arg` to the printer, and say how it went",
								[](const Xml::ActionArgs& args)
								{
									if (auto* source = Xml::DataSources::find<Xml::PluginsSource>())
									{
										source->copyMacros(args.arg);
									}
								});
		Xml::Actions::addGlobal("plugins.remove",
								"Ask whether to delete the plugin whose id is `arg`, then delete it and build the UI "
								"again; if it has macros, ask whether to delete those from the printer too",
								[](const Xml::ActionArgs& args)
								{
									Xml::Prompts::askQuestion({.title = _("plugins.remove_title"),
															   .text = _("plugins.remove_text", args.arg),
															   .yes = _("plugins.remove"),
															   .no = _("common.cancel"),
															   .onYes = [id = args.arg] { removePlugin(id); },
															   .asker = args.target});
								});
	}
} // namespace UI::PluginsActions
