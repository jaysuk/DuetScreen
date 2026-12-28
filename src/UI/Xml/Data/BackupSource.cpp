/*
 * BackupSource.cpp
 */

#include "BackupSource.h"
#include "Backup/ScreenBackup.h"
#include "Debug.h"
#include "ObjectModel/PrinterStatus.h"
#include "PrinterModel.h"
#include "Storage.h"
#include "UI/Core/Model.h"
#include "UI/Styles/Styles.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "i18n/i18n.h"
#include "utils/StorageHelper.h"
#include <thread>

namespace UI::Xml
{
	namespace
	{
		std::string s_url{Backup::DuetBackupClient::SERVICE};
		std::filesystem::path s_caFile = ASSETS_FOLDER "certs/isrg_roots.pem";

		/** "2026-12-28T10:15:00.000Z" as "2026-12-28 10:15" */
		std::string shortTime(std::string time)
		{
			if (time.size() >= 16 && time[10] == 'T')
			{
				time[10] = ' ';
				time.resize(16);
			}
			return time;
		}
	} // namespace

	void BackupRow::fields(FieldVisitor& f)
	{
		f.field("time", time, "When the backup was made, UTC, e.g. \"2026-12-28 10:15\"");
		f.field("detail", detail, "The name of the printer the screen was on");
	}

	BackupSource::BackupSource()
		: DataSource("backup")
	{
	}

	void BackupSource::fields(FieldVisitor& f)
	{
		f.field("signed_in", m_signedIn, "1 while signed in to the Duet backup service");
		f.field("user", m_user, "Who is signed in");
		f.field("busy", m_busy, "1 while a request is under way");
		f.field("message", m_message, "How the last request went, or empty");
		f.field("email", m_email, "The email typed to sign in (actions.backup.email)");
		f.field("password", m_password, "The password typed to sign in (actions.backup.password)");
		f.list("list", m_list, "The screen backups the service holds, newest first");
		f.field("count", m_count, "How many there are");
	}

	void BackupSource::update()
	{
		ZoneScoped;
		UI_LOCK();
		const bool signedIn = !StorageHelper::getData(ID_BACKUP_TOKEN).empty();
		m_signedIn.set(signedIn ? 1 : 0);
		m_user.set(signedIn ? std::string(StorageHelper::getData(ID_BACKUP_USER)) : std::string());
	}

	void BackupSource::setService(std::string url, std::filesystem::path caFile)
	{
		s_url = std::move(url);
		s_caFile = std::move(caFile);
	}

	void BackupSource::setEmail(std::string_view email)
	{
		m_email.set(std::string(email));
	}

	void BackupSource::setPassword(std::string_view password)
	{
		m_password.set(std::string(password));
	}

	void BackupSource::start(std::function<Result(const Backup::DuetBackupClient&)> request)
	{
		if (m_busy.get())
		{
			return;
		}
		m_busy.set(1);
		m_message.set("");
		std::weak_ptr<DataSource> self = weak_from_this();
		std::thread(
			[self,
			 signOuts = m_signOuts,
			 request = std::move(request),
			 client = Backup::DuetBackupClient(s_url, s_caFile)]
			{
				tracy::SetThreadName("Backup");
				const Result result = request(client);
				UI_LOCK();
				if (const auto source = std::static_pointer_cast<BackupSource>(self.lock()))
				{
					source->m_busy.set(0);
					if (signOuts == source->m_signOuts)
					{
						result(*source);
					}
				}
			})
			.detach();
	}

	void BackupSource::failed(const Backup::ServiceError& error)
	{
		LOG_WARN("Backup service: {:s}", error.detail);
		using Kind = Backup::ServiceError::Kind;
		switch (error.kind)
		{
		case Kind::unreachable:
			m_message.set(_("backup.unreachable"));
			break;
		case Kind::signedOut:
			signOut();
			m_message.set(_("backup.signed_out"));
			break;
		case Kind::refused:
			m_message.set(std::string(_("backup.refused")) + " " + error.detail);
			break;
		}
	}

	void BackupSource::show(const std::vector<Backup::StoredBackup>& backups)
	{
		m_list.sync(backups.size(),
					[&](BackupRow& row, size_t i)
					{
						row.time.set(shortTime(backups[i].time));
						row.detail.set(backups[i].hostname);
						row.id = backups[i].id;
					});
		m_count.set(static_cast<int32_t>(backups.size()));
	}

	void BackupSource::signIn()
	{
		const std::string email(m_email.get());
		const std::string password(m_password.get());
		if (email.empty() || password.empty())
		{
			m_message.set(_("backup.need_both"));
			return;
		}
		start(
			[email, password](const Backup::DuetBackupClient& client) -> Result
			{
				const auto session = client.login(email, password);
				if (!session)
				{
					return [error = session.error()](BackupSource& source)
					{
						// A refused sign-in: nothing to sign out of
						if (error.kind == Backup::ServiceError::Kind::signedOut)
						{
							source.m_message.set(_("backup.wrong_sign_in"));
						}
						else
						{
							source.failed(error);
						}
					};
				}
				return [session = *session](BackupSource& source)
				{
					StorageHelper::setData(ID_BACKUP_TOKEN, std::string_view(session.token));
					StorageHelper::setData(ID_BACKUP_USER, std::string_view(session.user));
					source.m_password.set("");
					source.update();
					source.refresh();
				};
			});
	}

	void BackupSource::signOut()
	{
		++m_signOuts;
		StorageHelper::setData(ID_BACKUP_TOKEN, std::string_view());
		StorageHelper::setData(ID_BACKUP_USER, std::string_view());
		m_password.set("");
		m_message.set("");
		show({});
		update();
	}

	void BackupSource::refresh()
	{
		const std::string token(StorageHelper::getData(ID_BACKUP_TOKEN));
		if (token.empty())
		{
			return;
		}
		start(
			[token](const Backup::DuetBackupClient& client) -> Result
			{
				const auto backups = client.list(token);
				if (!backups)
				{
					return [error = backups.error()](BackupSource& source) { source.failed(error); };
				}
				return [backups = *backups](BackupSource& source) { source.show(backups); };
			});
	}

	void BackupSource::backUp()
	{
		const std::string token(StorageHelper::getData(ID_BACKUP_TOKEN));
		if (token.empty())
		{
			return;
		}
		std::string hostname;
		{
			MODEL_LOCK();
			hostname = PrinterModel::root()["network"]["name"].text();
		}
		const std::string board = OM::GetPrinterUniqueId();
		// Read here, on the UI thread, where the layouts and settings are changed
		const std::string zip = Backup::ScreenBackup::create(userFolder());
		start(
			[token,
			 zip,
			 hostname = hostname.empty() ? std::string("DuetScreen") : hostname,
			 board = board.empty() ? std::string("unknown") : board](const Backup::DuetBackupClient& client) -> Result
			{
				const auto sent = client.upload(token, zip, hostname, board);
				if (!sent)
				{
					return [error = sent.error()](BackupSource& source) { source.failed(error); };
				}
				return [](BackupSource& source)
				{
					source.refresh();
					source.m_message.set(_("backup.saved"));
				};
			});
	}

	void BackupSource::restore(int64_t id)
	{
		const std::string token(StorageHelper::getData(ID_BACKUP_TOKEN));
		if (token.empty())
		{
			return;
		}
		start(
			[token, id](const Backup::DuetBackupClient& client) -> Result
			{
				const auto zip = client.download(token, id);
				if (!zip)
				{
					return [error = zip.error()](BackupSource& source) { source.failed(error); };
				}
				return [zip = *zip](BackupSource& source)
				{
					const auto restored = Backup::ScreenBackup::restore(zip, userFolder());
					if (!restored)
					{
						LOG_WARN("Restoring a backup: {:s}", restored.error());
						source.m_message.set(_("backup.not_restored"));
						return;
					}
					source.m_message.set(_("backup.restored"));
					lv_async_call([](void*) { reload(); }, nullptr);
				};
			});
	}
} // namespace UI::Xml
