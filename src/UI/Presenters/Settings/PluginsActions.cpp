/*
 * PluginsActions.cpp
 */

#include "PluginsActions.h"
#include "Debug.h"
#include "UI/Xml/Data/PluginMacros.h"
#include "UI/Xml/Data/DataSources.h"
#include "UI/Xml/Data/PluginsSource.h"
#include "UI/Xml/Data/UsbSource.h"
#include "UI/Xml/Dialogs/Prompts.h"
#include "UI/Xml/View/Actions.h"
#include "i18n/i18n.h"

namespace UI::PluginsActions
{
	namespace
	{
		/** The most files named in a question: more wouldn't fit on the screen */
		constexpr size_t MAX_LISTED = 6;

		/** `files`, a line each, as they are in the printer's folders, the rest counted */
		std::string listed(const std::vector<std::string>& files)
		{
			std::string text;
			for (size_t i = 0; i < std::min(files.size(), MAX_LISTED); i++)
			{
				text += "\n" + files[i];
			}
			if (files.size() > MAX_LISTED)
			{
				text += "\n" + std::string(_("plugins.more_files", files.size() - MAX_LISTED));
			}
			return text;
		}

		void removeFromScreen(const std::string& id)
		{
			if (auto* source = Xml::DataSources::find<Xml::PluginsSource>())
			{
				source->remove(id);
			}
		}

		/** Ask what to do with the files plugin `id` put on the printer, if any, and delete the plugin */
		void removePlugin(const std::string& id, lv_obj_t* asker)
		{
			const std::vector<std::string> files = Xml::PluginMacros::onPrinter(id);
			if (files.empty())
			{
				removeFromScreen(id);
				return;
			}
			if (const std::string reason = Xml::PluginMacros::blocked(); !reason.empty())
			{
				Xml::Prompts::askQuestion({.title = _("plugins.remove_title"),
										   .text = std::string(_("plugins.files_unreachable", reason)) + listed(files),
										   .yes = _("plugins.remove_keep"),
										   .no = _("common.cancel"),
										   .onYes = [id] { removeFromScreen(id); },
										   .asker = asker});
				return;
			}
			Xml::Prompts::askQuestion({.title = _("plugins.remove_title"),
									   .text = std::string(_("plugins.delete_files", id)) + listed(files),
									   .yes = _("plugins.delete"),
									   .no = _("plugins.keep"),
									   .onYes =
										   [id, files]
									   {
										   Xml::PluginMacros::erase(id,
																	files,
																	[](const std::string& error)
																	{
																		if (!error.empty())
																		{
																			LOG_WARN("Couldn't delete macros: {:s}", error);
																		}
																	});
										   removeFromScreen(id);
									   },
									   .onNo = [id] { removeFromScreen(id); },
									   .asker = asker});
		}
	} // namespace

	void registerAll()
	{
		Xml::Actions::addGlobal("plugins.install",
								"Ask about installing the plugin in the file `arg`, on a USB drive",
								[](const Xml::ActionArgs& args)
								{
									if (auto* usb = Xml::DataSources::find<Xml::UsbSource>())
									{
										usb->askPlugin(args.arg);
									}
								});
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
								"again; if it has put files on the printer, ask whether to delete those too",
								[](const Xml::ActionArgs& args)
								{
									Xml::Prompts::askQuestion({.title = _("plugins.remove_title"),
															   .text = _("plugins.remove_text", args.arg),
															   .yes = _("plugins.remove"),
															   .no = _("common.cancel"),
															   .onYes = [id = args.arg, asker = args.target]
															   { removePlugin(id, asker); },
															   .asker = args.target});
								});
	}
} // namespace UI::PluginsActions
