/*
 * BackupSource.h
 *
 * `source.backup.*`: Settings > Backup, which keeps the screen's layouts and settings with the Duet backup service
 * (src/Backup). Each request runs on a thread of its own.
 */

#pragma once

#include "Backup/DuetBackupClient.h"
#include "DataSource.h"
#include "UI/Xml/Binding/List.h"
#include "UI/Xml/Binding/Subjects.h"
#include <functional>
#include <string>

namespace UI::Xml
{
	/** One backup the service holds */
	class BackupRow : public Row
	{
	  public:
		/** Declare the row's fields */
		void fields(FieldVisitor& f) override;

		StringSubject<32> time;	  // When it was made, e.g. "2026-12-28 10:15" (UTC)
		StringSubject<64> detail; // The name of the printer the screen was on
		int64_t id = 0;			  // The service's
	};

	/** Publishes `source.backup.*` */
	class BackupSource : public DataSource
	{
	  public:
		/** Create the source. Nothing is published until DataSources::start(). */
		BackupSource();

		/** Declare `source.backup.*` */
		void fields(FieldVisitor& f) override;

		/** Show who is signed in */
		void update() override;

		/** Nothing to clear: the backups are the user's, not the printer's */
		void clear() override {}

		/** Store what the sign-in's text boxes hold */
		void setEmail(std::string_view email);
		void setPassword(std::string_view password);

		/** Sign in with the email and password typed, then list the backups */
		void signIn();

		/** Forget the sign-in */
		void signOut();

		/** Keep a backup of the screen's layouts and settings with the service */
		void backUp();

		/** List the backups again */
		void refresh();

		/** Put back the backup `id` */
		void restore(int64_t id);

		/** Use the service at `url`, checked against the certificates in `caFile`; for the tests */
		static void setService(std::string url, std::filesystem::path caFile);

	  private:
		/** What a request's thread leaves to be done with the source, on success or not */
		using Result = std::function<void(BackupSource&)>;

		/**
		 * Run `request` on a thread of its own, then what it returns under the UI lock, unless the user has signed out
		 * meanwhile; nothing while busy
		 */
		void start(std::function<Result(const Backup::DuetBackupClient&)> request);

		/** Say why a request failed, signing out if the sign-in is no longer good */
		void failed(const Backup::ServiceError& error);

		/** Show the backups listed */
		void show(const std::vector<Backup::StoredBackup>& backups);

		IntSubject m_signedIn;			  // `signed_in`
		StringSubject<64> m_user;		  // `user`
		IntSubject m_busy;				  // `busy`
		StringSubject<128> m_message;	  // `message`
		StringSubject<128> m_email;		  // `email`
		StringSubject<128> m_password;	  // `password`
		uint64_t m_signOuts = 0;		  // How often the user has signed out: a request from before is dropped
		List<BackupRow> m_list;			  // `list`
		IntSubject m_count;				  // `count`
	};
} // namespace UI::Xml
