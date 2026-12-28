/*
 * BackupActions.cpp
 */

#include "BackupActions.h"
#include "UI/Xml/Data/BackupSource.h"
#include "UI/Xml/Data/DataSources.h"
#include "UI/Xml/Dialogs/Prompts.h"
#include "UI/Xml/View/Actions.h"
#include "i18n/i18n.h"

namespace UI::BackupActions
{
	namespace
	{
		/** Add the global action `backup.<name>`, which does `handler` with the source */
		void add(const char* name,
				 const char* what,
				 const char* tag,
				 void (*handler)(Xml::BackupSource&, const Xml::ActionArgs&))
		{
			Xml::Actions::addGlobal(name,
									what,
									tag,
									[handler](const Xml::ActionArgs& args)
									{
										if (auto* source = Xml::DataSources::find<Xml::BackupSource>())
										{
											handler(*source, args);
										}
									});
		}
	} // namespace

	void registerAll()
	{
		add("backup.email",
			"Store the text edited (`value_changed` on the email's text box) as the email to sign in with",
			"tr.actions.backup_email",
			[](Xml::BackupSource& source, const Xml::ActionArgs& args) { source.setEmail(args.text()); });
		add("backup.password",
			"Store the text edited (`value_changed` on the password's text box) as the password to sign in with",
			"tr.actions.backup_password",
			[](Xml::BackupSource& source, const Xml::ActionArgs& args) { source.setPassword(args.text()); });
		add("backup.sign_in",
			"Sign in to the Duet backup service with the email and password typed",
			"tr.actions.backup_sign_in",
			[](Xml::BackupSource& source, const Xml::ActionArgs&) { source.signIn(); });
		add("backup.sign_out",
			"Sign out of the Duet backup service",
			"tr.actions.backup_sign_out",
			[](Xml::BackupSource& source, const Xml::ActionArgs&) { source.signOut(); });
		add("backup.now",
			"Keep a backup of the screen's layouts and settings with the Duet backup service",
			"tr.actions.backup_now",
			[](Xml::BackupSource& source, const Xml::ActionArgs&) { source.backUp(); });
		add("backup.refresh",
			"List the backups the Duet backup service holds",
			"tr.actions.backup_refresh",
			[](Xml::BackupSource& source, const Xml::ActionArgs&) { source.refresh(); });
		add("backup.restore",
			"Ask whether to restore the backup of the row, of `source.backup.list`, and do so",
			"tr.actions.backup_restore",
			[](Xml::BackupSource&, const Xml::ActionArgs& args)
			{
				const auto* row = args.row<Xml::BackupRow>();
				if (row == nullptr)
				{
					return;
				}
				const int64_t id = row->id;
				Xml::Prompts::askQuestion({.title = _("backup.restore_title"),
										   .text = _("backup.restore_text", std::string(row->time.get())),
										   .onYes =
											   [id]
										   {
											   if (auto* source = Xml::DataSources::find<Xml::BackupSource>())
											   {
												   source->restore(id);
											   }
										   },
										   .asker = args.target});
			});
	}
} // namespace UI::BackupActions
