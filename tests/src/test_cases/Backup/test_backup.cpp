/*
 * test_backup.cpp
 *
 * Backing up the screen (src/Backup): the archive, what goes in it and comes back, and the backup service, played by
 * a local server, over plain HTTP and over HTTPS with certificates to accept and refuse.
 */

#include "Backup/DuetBackupClient.h"
#include "Backup/ScreenBackup.h"
#include "Backup/ZipStore.h"
#include "Storage.h"
#include "UI/Styles/Styles.h"
#include "test_utils/LocalServer.h"
#include "utils/StorageHelper.h"
#include <cstdlib>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <gtest/gtest.h>
#include <hv/HttpServer.h>
#include <hv/hssl.h>
#include <nlohmann/json.hpp>
#include <sstream>
#include <unistd.h>

namespace fs = std::filesystem;
using Backup::DuetBackupClient;
using Kind = Backup::ServiceError::Kind;

namespace
{
	std::string readFile(const fs::path& path)
	{
		std::ifstream file(path, std::ios::binary);
		std::stringstream text;
		text << file.rdbuf();
		return text.str();
	}

	void writeFile(const fs::path& path, std::string_view text)
	{
		fs::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << text;
	}

	class TestBackup : public ::testing::Test
	{
	  protected:
		TestBackup()
		{
			m_dir = fs::temp_directory_path() / fmt::format("duetscreen-backup-{:d}", getpid());
			fs::remove_all(m_dir);
			fs::create_directories(m_dir);
			StorageHelper::setConfigFile((m_dir / "config.json").string());
			StorageHelper::clear();
		}

		~TestBackup() override { fs::remove_all(m_dir); }

		fs::path m_dir;
	};

	/** The backup service: one account, and what it was given */
	class Service
	{
	  public:
		explicit Service(const fs::path& certificate = {}, const fs::path& key = {})
		{
			m_http.POST("/api/auth/connect/login",
						[](HttpRequest* request, HttpResponse* response)
						{
							const auto json = nlohmann::json::parse(request->body, nullptr, false);
							const bool right = json.value("email", "") == "a@b.c" && json.value("password", "") == "pw";
							response->body =
								right ? R"({"logged_in":true,"token":"T","username":"jay"})" : R"({"logged_in":false})";
							return right ? 200 : 401;
						});
			m_http.GET(
				"/api/get-backup-list",
				[](HttpRequest* request, HttpResponse* response)
				{
					if (request->GetHeader("Authorization") != "Bearer T")
					{
						return 401;
					}
					response->body =
						R"([{"incr_id":1,"timestamp":"2026-12-01T08:00:00.000Z","machine_hostname":"Mill","board_guid":"X-screen"},)"
						R"({"incr_id":2,"timestamp":"2026-12-02T09:30:00.000Z","machine_hostname":"Mill","board_guid":"X"},)"
						R"({"incr_id":3,"timestamp":"2026-12-03T10:00:00.000Z","machine_hostname":"Printer","board_guid":"Y-screen"}])";
					return 200;
				});
			m_http.POST("/api/upload-backup-zip",
						[this](HttpRequest* request, HttpResponse* response)
						{
							uploaded = request->body;
							response->body = R"({"entry":{"incr_id":4}})";
							return 200;
						});
			m_http.GET("/api/download-backup-zip-by-id/:id",
					   [this](HttpRequest* request, HttpResponse* response)
					   {
						   response->body = held;
						   return request->GetParam("id") == "3" ? 200 : 404;
					   });
			m_server.registerHttpService(&m_http);
			m_server.setHost("127.0.0.1");
			port = LocalServer::freePort();
			if (certificate.empty())
			{
				m_server.setPort(port);
			}
			else
			{
				m_certificate = certificate.string();
				m_key = key.string();
				hssl_ctx_opt_t options{};
				options.crt_file = m_certificate.c_str();
				options.key_file = m_key.c_str();
				options.endpoint = HSSL_SERVER;
				m_server.setPort(0, port);
				m_server.newSslCtx(&options);
			}
			m_server.start();
			usleep(100'000);
		}

		~Service() { m_server.stop(); }

		int port = 0;
		std::string uploaded;
		std::string held;

	  private:
		std::string m_certificate;
		std::string m_key;
		hv::HttpService m_http;
		hv::HttpServer m_server;
	};
} // namespace

TEST_F(TestBackup, AnArchiveReadsBackAsItWasWritten)
{
	const std::string zip = Backup::ZipStore::write({{"a.json", "{}"}, {"folder/b", std::string("\0\1", 2)}});
	EXPECT_EQ(zip.substr(0, 4), "PK\x03\x04");
	const auto entries = Backup::ZipStore::read(zip);
	ASSERT_TRUE(entries) << entries.error();
	ASSERT_EQ(entries->size(), 2u);
	EXPECT_EQ((*entries)[1].name, "folder/b");
	EXPECT_EQ((*entries)[1].data, std::string("\0\1", 2));

	EXPECT_FALSE(Backup::ZipStore::read("not a zip"));
	EXPECT_FALSE(Backup::ZipStore::read(zip.substr(0, 40)));
	std::string damaged = zip;
	damaged[36] ^= 1; // In the first file's contents
	EXPECT_FALSE(Backup::ZipStore::read(damaged));
}

TEST_F(TestBackup, ABackupHoldsTheLayoutsAndTheScreensSettingsOnly)
{
	const fs::path user = m_dir / "ui";
	writeFile(user / "local" / "layouts" / "dashboard.json", "{\"mine\":1}");
	writeFile(user / "saved" / "Milling.json", "{\"saved\":1}");
	writeFile(user / "other" / "secret.json", "{}");
	StorageHelper::merge({{"ui", {{"theme", "neon"}}},
						  {"sys", {{"brightness", 40}, {"usb_mode", 1}}},
						  {"duet", {{"password", "hunter2"}}},
						  {"backup", {{"token", "T"}}}});

	const std::string zip = Backup::ScreenBackup::create(user);
	EXPECT_EQ(zip.find("hunter2"), std::string::npos);
	EXPECT_EQ(zip.find("token"), std::string::npos);
	EXPECT_EQ(zip.find("usb_mode"), std::string::npos);
	EXPECT_EQ(zip.find("secret.json"), std::string::npos);

	// Since then: another theme, a layout changed and one added, and a saved layout deleted
	StorageHelper::merge({{"ui", {{"theme", "flat"}}}, {"duet", {{"password", "new"}}}});
	writeFile(user / "local" / "layouts" / "dashboard.json", "{\"mine\":2}");
	writeFile(user / "local" / "layouts" / "sidebar.json", "{}");
	fs::remove(user / "saved" / "Milling.json");

	const auto restored = Backup::ScreenBackup::restore(zip, user);
	ASSERT_TRUE(restored) << restored.error();
	EXPECT_EQ(readFile(user / "local" / "layouts" / "dashboard.json"), "{\"mine\":1}");
	EXPECT_FALSE(fs::exists(user / "local" / "layouts" / "sidebar.json"));
	EXPECT_EQ(readFile(user / "saved" / "Milling.json"), "{\"saved\":1}");
	const auto settings = StorageHelper::all();
	EXPECT_EQ(settings["ui"]["theme"], "neon");
	EXPECT_EQ(settings["duet"]["password"], "new");
}

TEST_F(TestBackup, ABackupCanOnlyWriteLayoutsAndScreenSettings)
{
	const fs::path user = m_dir / "ui";
	const std::string zip =
		Backup::ZipStore::write({{"manifest.json", R"({"kind":"duetscreen-screen-backup","format":1})"},
								 {"settings.json", R"({"duet":{"password":"x"}})"},
								 {"../outside.json", "{}"},
								 {"local/../../outside.json", "{}"},
								 {"plugins/a.json", "{}"}});
	ASSERT_TRUE(Backup::ScreenBackup::restore(zip, user));
	EXPECT_FALSE(fs::exists(m_dir / "outside.json"));
	EXPECT_FALSE(fs::exists(user / "plugins"));
	EXPECT_FALSE(StorageHelper::all().contains("duet"));

	EXPECT_FALSE(Backup::ScreenBackup::restore(Backup::ZipStore::write({{"manifest.json", "{}"}}), user));
}

TEST_F(TestBackup, ARestoreThatFailsLeavesTheLayoutsThere)
{
	const fs::path user = m_dir / "ui";
	writeFile(user / "local" / "manifest.json", "{\"mine\":0}");
	writeFile(user / "local" / "layouts" / "sidebar.json", "{\"mine\":1}");
	// "saved" is a file here, so what goes in that folder can't be written
	writeFile(user / "saved", "");
	const std::string zip =
		Backup::ZipStore::write({{"manifest.json", R"({"kind":"duetscreen-screen-backup","format":1})"},
								 {"settings.json", "{}"},
								 {"local/layouts/dashboard.json", "{}"},
								 {"saved/Milling.json", "{}"}});
	EXPECT_FALSE(Backup::ScreenBackup::restore(zip, user));
	EXPECT_EQ(readFile(user / "local" / "manifest.json"), "{\"mine\":0}");
	EXPECT_EQ(readFile(user / "local" / "layouts" / "sidebar.json"), "{\"mine\":1}");
}

TEST_F(TestBackup, TheSignInIsntInTheSettingsSentToThePrinter)
{
	StorageHelper::merge({{"ui", {{"theme", "neon"}}}, {"backup", {{"token", "secret-token"}, {"user", "jay"}}}});
	const std::string sent = StorageHelper::dumpToShare();
	EXPECT_NE(sent.find("neon"), std::string::npos);
	EXPECT_EQ(sent.find("secret-token"), std::string::npos);
	EXPECT_NE(readFile(m_dir / "config.json").find("secret-token"), std::string::npos) << "but it is stored";
}

TEST_F(TestBackup, TheServiceSignsInListsKeepsAndReturnsScreenBackups)
{
	Service service;
	const DuetBackupClient client(fmt::format("http://127.0.0.1:{:d}", service.port), {});

	const auto refused = client.login("a@b.c", "wrong");
	ASSERT_FALSE(refused);
	EXPECT_EQ(refused.error().kind, Kind::signedOut);
	const auto session = client.login("a@b.c", "pw");
	ASSERT_TRUE(session) << session.error().detail;
	EXPECT_EQ(session->token, "T");
	EXPECT_EQ(session->user, "jay");

	const auto backups = client.list("T");
	ASSERT_TRUE(backups) << backups.error().detail;
	ASSERT_EQ(backups->size(), 2u) << "the printer's own backups are left out";
	EXPECT_EQ((*backups)[0].id, 3) << "newest first";
	EXPECT_EQ(client.list("stale").error().kind, Kind::signedOut);

	ASSERT_TRUE(client.upload("T", "PKzip", "Mill", "X"));
	for (const char* part : {"name=\"file\"; filename=\"backup.zip\"",
							 "Content-Type: application/zip",
							 "PKzip",
							 "name=\"guid\"\r\n\r\nX-screen",
							 "name=\"hostname\"\r\n\r\nMill"})
	{
		EXPECT_NE(service.uploaded.find(part), std::string::npos) << part;
	}
	EXPECT_FALSE(client.upload("T", std::string(DuetBackupClient::MAX_BYTES + 1, 'x'), "Mill", "X"));

	service.held = "held";
	EXPECT_EQ(client.download("T", 3).value_or(""), "held");
	EXPECT_EQ(client.download("T", 9).error().kind, Kind::refused);
}

TEST_F(TestBackup, NothingIsSentToAServerThatCantBeTrusted)
{
	const fs::path certificate = m_dir / "cert.pem";
	const fs::path key = m_dir / "key.pem";
	ASSERT_EQ(std::system(fmt::format("openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj /CN=localhost "
									  "-addext subjectAltName=DNS:localhost -keyout {:s} -out {:s} 2>/dev/null",
									  key.string(),
									  certificate.string())
							  .c_str()),
			  0);
	Service service(certificate, key);
	const std::string named = fmt::format("https://localhost:{:d}", service.port);

	const auto trusted = DuetBackupClient(named, certificate).login("a@b.c", "pw");
	EXPECT_TRUE(trusted) << trusted.error().detail;

	// A certificate none of the roots signed
	const auto unknown = DuetBackupClient(named, ASSETS_FOLDER "certs/isrg_roots.pem").login("a@b.c", "pw");
	ASSERT_FALSE(unknown);
	EXPECT_EQ(unknown.error().kind, Kind::unreachable);
	// Another server's certificate
	const auto other =
		DuetBackupClient(fmt::format("https://127.0.0.1:{:d}", service.port), certificate).login("a@b.c", "pw");
	EXPECT_FALSE(other);
	// No roots, or no encryption to anything but this machine
	EXPECT_FALSE(DuetBackupClient(named, m_dir / "missing.pem").login("a@b.c", "pw"));
	EXPECT_FALSE(DuetBackupClient("http://example.invalid", certificate).login("a@b.c", "pw"));
}
