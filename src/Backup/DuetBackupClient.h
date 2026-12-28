/*
 * DuetBackupClient.h
 *
 * The Duet backup service (https://backup.duet3d.com), as the DWC backup plugins use it: signing in with a Duet3D
 * forum account, which gives a token, then keeping ZIP files of up to 2 MB under a machine. A screen's backups are
 * kept as a machine of their own, apart from the printer's configuration backups, and the screen never deletes any.
 *
 * The server's certificate and name are checked, against the roots in `caFile`: a password or a token is never sent
 * without that, except to a server on this machine, as the tests have.
 *
 * Each call blocks, so make them from a thread of their own.
 */

#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Backup
{
	/** Why a request failed */
	struct ServiceError
	{
		enum class Kind
		{
			unreachable, // No answer, or a certificate that can't be trusted
			signedOut,	 // The token or the sign-in was refused
			refused		 // The service wouldn't do it
		};
		Kind kind = Kind::unreachable;
		std::string detail{}; // For the log, or what the service said
	};

	/** A sign-in */
	struct Session
	{
		std::string token{};
		std::string user{};
	};

	/** A backup the service holds */
	struct StoredBackup
	{
		int64_t id = 0;
		std::string time{};		// As the service writes it, e.g. "2026-12-28T10:15:00.000Z"
		std::string hostname{}; // The name of the printer the screen was on
		std::string guid{};
	};

	/** The service at `url` */
	class DuetBackupClient
	{
	  public:
		/** The service's address */
		static constexpr std::string_view SERVICE = "https://backup.duet3d.com";

		/** What ends the id a screen's backups are kept under */
		static constexpr std::string_view SCREEN_SUFFIX = "-screen";

		/** The most the service takes in one backup */
		static constexpr size_t MAX_BYTES = 2 * 1024 * 1024;

		DuetBackupClient(std::string url, std::filesystem::path caFile);

		/** Sign in; the password is sent and forgotten */
		std::expected<Session, ServiceError> login(const std::string& email, const std::string& password) const;

		/** Keep `zip` under the screen's machine of the printer with the id `boardId`, called `hostname` */
		std::expected<void, ServiceError> upload(const std::string& token,
												 std::string_view zip,
												 const std::string& hostname,
												 const std::string& boardId) const;

		/** The signed-in user's screen backups, newest first */
		std::expected<std::vector<StoredBackup>, ServiceError> list(const std::string& token) const;

		/** The ZIP of the backup `id` */
		std::expected<std::string, ServiceError> download(const std::string& token, int64_t id) const;

	  private:
		std::string m_url;
		std::filesystem::path m_caFile;
	};
} // namespace Backup
