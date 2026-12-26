/*
 * PluginsActions.cpp
 */

#include "PluginsActions.h"
#include "UI/Xml/Data/DataSources.h"
#include "UI/Xml/Data/PluginsSource.h"
#include "UI/Xml/Dialogs/Prompts.h"
#include "UI/Xml/View/Actions.h"
#include "i18n/i18n.h"

namespace UI::PluginsActions
{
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
		Xml::Actions::addGlobal("plugins.remove",
								"Ask whether to delete the plugin whose id is `arg`, then delete it and build the UI "
								"again",
								[](const Xml::ActionArgs& args)
								{
									Xml::Prompts::askQuestion(
										{.title = _("plugins.remove_title"),
										 .text = _("plugins.remove_text", args.arg),
										 .yes = _("plugins.remove"),
										 .no = _("common.cancel"),
										 .onYes =
											 [id = args.arg]
										 {
											 if (auto* source = Xml::DataSources::find<Xml::PluginsSource>())
											 {
												 source->remove(id);
											 }
										 },
										 .asker = args.target});
								});
	}
} // namespace UI::PluginsActions
