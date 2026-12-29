/*
 * UpgradeHelper.cpp
 *
 *  Created on: 2025-03-04
 *      Author: Andy Everitt
 */

#include "UpgradeHelper.h"
#include "Comm/Connection.h"
#include "Configuration.h"
#include "Debug.h"
#include "Hardware/Reset.h"
#include "Hardware/Usb.h"
#include "UI/Core/Model.h"
#include "utils/StorageHelper.h"
#include "utils/SystemHelper.h"
#include "utils/TarArchive.h"
#include "utils/VersionNumber.h"
#include "version.h"
#include <sys/stat.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <optional>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>
#include <vector>

#define UPGRADE_EXT ".tar.gz"
static constexpr size_t UPGRADE_EXT_SIZE = sizeof(UPGRADE_EXT) - 1;
#define UPGRADE_FILE UPGRADE_FILE_NAME UPGRADE_EXT
#define TMP_FILEPATH "/tmp/" UPGRADE_FILE
#define BOOT_FILEPATH "/boot/update.tar.gz"

namespace UpgradeHelper
{
	static std::string readFileToString(const char* path);
	static void postUpdateResult(UpgradeResult result, const std::string& updateBuildrootVersion);

	namespace
	{
		struct GithubReleaseInfo
		{
			std::string tag;
			std::string downloadUrl;
			std::string digest; ///< Its hash, e.g. "sha256:<hexadecimal>"; empty if GitHub gives none
		};

		/**
		 * The newest release (or prerelease) with an update for the screen.
		 *
		 * @param source Where releases are listed
		 * @return The release, or none if there isn't one or the list can't be had
		 */
		static std::optional<GithubReleaseInfo> getNewestGithubReleaseWithUpgradeAsset(const ReleaseSource& source)
		{
			const std::expected<std::string, std::string> list =
				Https::get(source.releases, {.timeout = std::chrono::seconds(HTTP_TIMEOUT), .trusted = source.trusted});
			if (!list)
			{
				LOG_WARN("Failed to fetch GitHub releases list: {:s}", list.error());
				return std::nullopt;
			}

			auto payload = nlohmann::json::parse(*list, nullptr, false);
			if (payload.is_discarded() || !payload.is_array())
			{
				LOG_WARN("Failed to parse GitHub releases response or unexpected format");
				return std::nullopt;
			}

			for (const auto& release : payload)
			{
				if (!release.is_object())
				{
					continue;
				}

				if (!release.contains("tag_name") || !release["tag_name"].is_string())
				{
					continue;
				}

				if (!release.contains("assets") || !release["assets"].is_array())
				{
					continue;
				}

				for (const auto& asset : release["assets"])
				{
					if (!asset.is_object() || !asset.contains("name") || !asset["name"].is_string())
					{
						continue;
					}

					if (asset["name"].get<std::string>() != UPGRADE_FILE)
					{
						continue;
					}

					if (!asset.contains("browser_download_url") || !asset["browser_download_url"].is_string())
					{
						continue;
					}

					GithubReleaseInfo info;
					info.tag = release["tag_name"].get<std::string>();
					info.downloadUrl = asset["browser_download_url"].get<std::string>();
					if (const auto digest = asset.find("digest"); digest != asset.end() && digest->is_string())
					{
						info.digest = digest->get<std::string>();
					}
					return info;
				}
			}

			LOG_WARN("No release asset named {:s} found in GitHub releases", UPGRADE_FILE);
			return std::nullopt;
		}

		constexpr const char* kBuildrootVersionFile = "/etc/buildroot_version";
		constexpr std::string_view kUpgradeStatusFileName = "upgrade_status.json";
#if SIMULATION
		constexpr const char* kUpgradeStatusSocketPath = "/tmp/duetscreen_upgrade.sock";
#else
		constexpr const char* kUpgradeStatusSocketPath = "/run/duetscreen/upgrade.sock";
#endif
		std::atomic<bool> g_monitoring{false};
		std::thread g_monitorThread;
		std::atomic<uint64_t> g_lastProcessedSequence{0};

		struct UpgradeStatusMessage
		{
			UpgradeResult result;
			std::string updateBuildrootVersion;
			uint64_t sequence;
		};

		static bool parseUpgradeStatusMessage(const nlohmann::json& payload, UpgradeStatusMessage& msg)
		{
			if (!payload.is_object())
			{
				return false;
			}

			const std::string result = payload.value("result", "");
			if (result == "success")
			{
				msg.result = UpgradeResult::Success;
			}
			else if (result == "warning")
			{
				msg.result = UpgradeResult::BuildrootVersionWarning;
			}
			else if (result == "error")
			{
				msg.result = UpgradeResult::BuildrootVersionError;
			}
			else
			{
				LOG_ERROR("Invalid upgrade status result '{:s}'", result);
				return false;
			}

			msg.sequence = payload.value("sequence", 0ULL);
			msg.updateBuildrootVersion =
				payload.value("target_buildroot", payload.value("update_buildroot_version", std::string{}));
			return true;
		}

		static void postUpdateResultFromMessage(const UpgradeStatusMessage& msg)
		{
			if (msg.sequence != 0)
			{
				const uint64_t lastSeq = g_lastProcessedSequence.load();
				if (msg.sequence <= lastSeq)
				{
					LOG_DBG("Ignoring stale upgrade status message, sequence {:d} <= {:d}", msg.sequence, lastSeq);
					return;
				}
				g_lastProcessedSequence.store(msg.sequence);
			}

			postUpdateResult(msg.result, msg.updateBuildrootVersion);
		}

		static void checkAndPostExistingUpgradeStatus()
		{
			ZoneScoped;
			const std::filesystem::path statusPath = std::filesystem::path(NVS_FOLDER) / kUpgradeStatusFileName;
			std::ifstream statusFile(statusPath);
			if (!statusFile.is_open())
			{
				return;
			}

			const std::string content{std::istreambuf_iterator<char>(statusFile), std::istreambuf_iterator<char>()};
			nlohmann::json statusJson = nlohmann::json::parse(content, nullptr, false);
			std::error_code ec; // One that can't be removed is shown again at the next start, not a crash
			std::filesystem::remove(statusPath, ec);
			if (statusJson.is_discarded())
			{
				LOG_ERROR("Failed to parse upgrade status file: {:s}", statusPath.string());
				return;
			}

			UpgradeStatusMessage msg{};
			if (!parseUpgradeStatusMessage(statusJson, msg))
			{
				LOG_ERROR("Invalid upgrade status file: {:s}", statusPath.string());
				return;
			}

			postUpdateResultFromMessage(msg);
		}

		/** What scanning an update archive found */
		struct ArchiveContents
		{
			bool readable = false;						 // It is a whole, readable tar.gz archive
			bool hooks = false;							 // It holds an update's scripts (pre-update, post-update)
			std::optional<std::string> buildrootVersion; // Its buildroot_version, if it has one
		};

		/** What the tar.gz archive at `path` holds of an update; read all through, as its end shows it is whole */
		ArchiveContents scanArchive(const std::filesystem::path& path)
		{
			ZoneScoped;
			ArchiveContents contents;
			contents.readable = TarArchive::read(
				path,
				[&contents](const TarArchive::Entry& entry)
				{
					contents.hooks |= entry.name == "pre-update" || entry.name == "post-update";
					const bool regular = entry.type == '0' || entry.type == '\0';
					if (entry.name != "buildroot_version" || !regular)
					{
						return TarArchive::Take::Skip;
					}
					// Read into memory whole: a version is short
					return entry.size > 64 * 1024 ? TarArchive::Take::Stop : TarArchive::Take::Read;
				},
				[&contents](const TarArchive::Entry&, std::string&& data)
				{
					std::erase_if(data, [](char c) { return c == '\r' || c == '\n'; });
					contents.buildrootVersion = std::move(data);
				});
			return contents;
		}

		/** The first `fields` dot-separated fields of `version`, as `cut -d. -f1,2` gives them for 2 */
		std::string_view versionFields(std::string_view version, size_t fields)
		{
			size_t end = 0;
			for (size_t i = 0; i < fields; i++)
			{
				end = version.find('.', i == 0 ? 0 : end + 1);
				if (end == std::string_view::npos)
				{
					return version;
				}
			}
			return version.substr(0, end);
		}

		/** The third dot-separated field of `version` (its patch), or empty */
		std::string_view versionPatch(std::string_view version)
		{
			const std::string_view majorMinor = versionFields(version, 2);
			if (majorMinor.size() >= version.size())
			{
				return {};
			}
			const std::string_view rest = version.substr(majorMinor.size() + 1);
			return rest.substr(0, rest.find('.'));
		}

		/** Whether `path` is on a USB drive that is plugged in */
		bool onUsbDrive(const std::string& path)
		{
			const std::vector<std::string> drives = USB::UsbMonitor::getInstance().getMountedDrives();
			return std::any_of(drives.begin(),
							   drives.end(),
							   [&path](const std::string& drive) { return path.starts_with(drive + "/"); });
		}
	} // namespace

	void startMonitoringUpgradeStatus()
	{
		if (g_monitoring.exchange(true))
		{
			// Already running
			return;
		}

		checkAndPostExistingUpgradeStatus();

#if T113
		g_monitorThread = std::thread(
			[]
			{
				tracy::SetThreadName("Upgrade Result Monitor");

				std::filesystem::path socketPath = kUpgradeStatusSocketPath;
				std::error_code ec;
				std::filesystem::create_directories(socketPath.parent_path(), ec);
				if (ec)
				{
					LOG_ERROR("Failed to create upgrade status socket directory {:s}: {:s}",
							  socketPath.parent_path().string(),
							  ec.message());
					g_monitoring.store(false);
					return;
				}

				std::filesystem::remove(socketPath, ec);

				const int socketFd = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0);
				if (socketFd < 0)
				{
					LOG_ERROR(
						"Failed to create upgrade status socket {:s}: {:s}", kUpgradeStatusSocketPath, strerror(errno));
					g_monitoring.store(false);
					return;
				}

				sockaddr_un addr{};
				addr.sun_family = AF_UNIX;
				if (socketPath.string().size() >= sizeof(addr.sun_path))
				{
					LOG_ERROR("Upgrade status socket path too long: {:s}", socketPath.string());
					close(socketFd);
					g_monitoring.store(false);
					return;
				}
				std::strncpy(addr.sun_path, socketPath.c_str(), sizeof(addr.sun_path) - 1);

				if (bind(socketFd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0)
				{
					LOG_ERROR("Failed to bind upgrade status socket {:s}: {:s}", socketPath.string(), strerror(errno));
					close(socketFd);
					g_monitoring.store(false);
					return;
				}

				constexpr size_t bufLen = 2048;
				char buf[bufLen]{};
				while (g_monitoring.load())
				{
					pollfd pfd{};
					pfd.fd = socketFd;
					pfd.events = POLLIN;
					const int pollResult = poll(&pfd, 1, 250);
					if (pollResult <= 0 || (pfd.revents & POLLIN) == 0)
					{
						continue;
					}

					const ssize_t len = recv(socketFd, buf, bufLen - 1, 0);
					if (len <= 0)
					{
						continue;
					}

					buf[len] = '\0';
					nlohmann::json statusJson = nlohmann::json::parse(buf, nullptr, false);
					if (statusJson.is_discarded())
					{
						LOG_ERROR("Failed to parse upgrade status socket payload: {:s}", buf);
						continue;
					}

					UpgradeStatusMessage msg{};
					if (!parseUpgradeStatusMessage(statusJson, msg))
					{
						continue;
					}

					ZoneScopedN("Upgrade Result Monitor - status message");
					postUpdateResultFromMessage(msg);
				}

				close(socketFd);
				std::filesystem::remove(socketPath, ec);
				if (ec)
				{
					LOG_ERROR("Failed to remove upgrade status socket {:s}: {:s}", socketPath.string(), ec.message());
				}
				g_monitoring.store(false);
			});
		g_monitorThread.detach();

#endif
	}

	std::string_view getBuildrootVersion()
	{
#if SIMULATION
		return "Simulation";
#endif

		static std::string version;
		if (!version.empty())
		{
			return version;
		}

		version = readFileToString(kBuildrootVersionFile);
		return version;
	}

	static std::string readFileToString(const char* path)
	{
		std::ifstream f(path);
		if (!f.is_open())
			return {};
		std::string s;
		std::getline(f, s);
		return s;
	}

	static void postUpdateResult(UpgradeResult result, const std::string& updateBuildrootVersion)
	{
		UpgradeInfo info;
		info.result = result;
		info.currentVersion = FIRMWARE_VERSION;
		info.currentBuildrootVersion = getBuildrootVersion();
		if (!updateBuildrootVersion.empty())
		{
			info.updateBuildrootVersion = updateBuildrootVersion;
		}
		LOG_DBG("Upgrade result: '{:s}', current version: '{:s}', current buildroot version: '{:s}', update buildroot "
				"version: '{:s}'",
				nameof::nameof_enum(result),
				info.currentVersion,
				info.currentBuildrootVersion,
				info.updateBuildrootVersion);
		Model::get().post<EventType::UpdateResult>(std::move(info));
	}

	static bool removeTmpFile()
	{
		ZoneScoped;
		std::error_code ec;
		std::filesystem::remove(TMP_FILEPATH, ec);
		if (ec)
		{
			LOG_ERROR("Failed to remove temporary upgrade file " TMP_FILEPATH ": {:s}", ec.message());
			return false;
		}
		return true;
	}

	/** Write `contents` to `file`; what went wrong if it isn't all there, as when the disk is full */
	static std::expected<void, std::string> writeWhole(const std::filesystem::path& file, const std::string& contents)
	{
		std::ofstream out(file, std::ios::binary);
		out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
		out.close(); // Fails if the last of it couldn't be written
		if (!out)
		{
			return std::unexpected(fmt::format("{:s} couldn't be written: the disk may be full", file.string()));
		}
		return {};
	}

	static bool copyFileFromUsb(const std::string& filePath)
	{
		ZoneScoped;
		if (!onUsbDrive(filePath))
		{
			LOG_ERROR("File path {:s} is not on USB", filePath.c_str());
			return false;
		}

		if (!looksLikeUpdate(filePath))
		{
			LOG_ERROR("File {:s} does not have the required " UPGRADE_EXT " extension", filePath);
			return false;
		}

		struct stat sb;
		if (stat(filePath.c_str(), &sb) == -1)
		{
			LOG_ERROR("Failed to get file stats for {:s}", filePath);
			return false;
		}

		removeTmpFile(); // Remove any previous upgrade file
		// An error code: a drive pulled out while it is copied (EIO), or /tmp full, fails the install, not a crash
		std::error_code ec;
		if (!std::filesystem::copy_file(filePath, TMP_FILEPATH, ec))
		{
			LOG_ERROR("Failed to copy file \"{:s}\" to /tmp: {:s}", filePath, ec.message());
			return false;
		}
		LOG_DBG("File \"{:s}\" copied to " TMP_FILEPATH, filePath);
		return true;
	}

	static bool moveTmpFileToBoot()
	{
		ZoneScoped;
		// Error codes: a boot partition that is full (ENOSPC) or can't be written fails the install, not a crash
		std::error_code ec;
		std::filesystem::remove(BOOT_FILEPATH, ec);
		if (!std::filesystem::exists(TMP_FILEPATH, ec))
		{
			LOG_ERROR("Temporary upgrade file " TMP_FILEPATH " does not exist{:s}", ec ? ": " + ec.message() : "");
			return false;
		}
		if (!std::filesystem::copy_file(TMP_FILEPATH, BOOT_FILEPATH, ec))
		{
			LOG_ERROR("Failed to copy " TMP_FILEPATH " to " BOOT_FILEPATH ": {:s}", ec.message());
			std::filesystem::remove(BOOT_FILEPATH, ec); // Not half an update for the update service to find
			return false;
		}
		removeTmpFile();
		LOG_DBG("File moved from " TMP_FILEPATH " to " BOOT_FILEPATH);
		return true;
	}

	static bool createUpgradeCompleteFile(const std::string& usbPath)
	{
		ZoneScoped;
		if (!onUsbDrive(usbPath + "/"))
		{
			LOG_ERROR("File path {:s} is not on USB", usbPath.c_str());
			return false;
		}

		FILE* file = fopen((usbPath + "/upgraded").c_str(), "w");
		if (file == nullptr)
		{
			LOG_ERROR("Failed to create upgrade complete file");
			return false;
		}
		fclose(file);
		return true;
	}

	static bool upgradeFromTmp()
	{
		ZoneScoped;
#if SIMULATION
		LOG_INFO("Simulating upgrade...");
		std::this_thread::sleep_for(std::chrono::seconds(2));
		postUpdateResult(UpgradeResult::Success, {});
		return true;
#endif
		if (!moveTmpFileToBoot())
		{
			LOG_ERROR("Failed to move file to boot partition");
			return false;
		}

		return SystemHelper::restartService(SystemHelper::Services::UPGRADE);
	}

	bool looksLikeUpdate(std::string_view name)
	{
		return name.size() > UPGRADE_EXT_SIZE && name.ends_with(UPGRADE_EXT);
	}

	UpdateCheck checkUpdate(const std::filesystem::path& path, std::string_view installed)
	{
		ZoneScoped;
		UpdateCheck check;
		check.installedBuildrootVersion = installed;
		const ArchiveContents contents = scanArchive(path);
		if (!contents.readable || !contents.hooks)
		{
			LOG_INFO("{:s} isn't a screen update", path.string());
			return check;
		}
		check.updateBuildrootVersion = contents.buildrootVersion.value_or("");
		const std::string_view update = check.updateBuildrootVersion;
		if (update.empty() || installed.empty())
		{
			check.verdict = UpdateCheck::Verdict::Installable; // as the update service: nothing to compare
		}
		else if (versionFields(update, 2) != versionFields(installed, 2))
		{
			check.verdict = UpdateCheck::Verdict::WrongSystem;
		}
		else
		{
			const std::string_view updatePatch = versionPatch(update);
			const std::string_view installedPatch = versionPatch(installed);
			check.verdict = !updatePatch.empty() && !installedPatch.empty() && updatePatch != installedPatch
								? UpdateCheck::Verdict::PatchDiffers
								: UpdateCheck::Verdict::Installable;
		}
		LOG_INFO("{:s} is a screen update for system {:s} (this screen's: {:s}): {:s}",
				 path.string(),
				 update,
				 installed,
				 nameof::nameof_enum(check.verdict));
		return check;
	}

	UpdateCheck checkUpdate(const std::filesystem::path& path)
	{
#if SIMULATION
		return checkUpdate(path, "");
#else
		return checkUpdate(path, getBuildrootVersion());
#endif
	}

	void installFromUsb(std::string path, std::function<void(std::string why)> failed)
	{
		ZoneScoped;
		std::thread(
			[path = std::move(path), failed = std::move(failed)]
			{
				tracy::SetThreadName("Update install");
				LOG_INFO("Attempting upgrade from USB file {:s}", path);
				const auto fail = [&failed](std::string why)
				{
					LOG_ERROR("Couldn't install the update: {:s}", why);
					if (failed)
					{
						failed(std::move(why));
					}
				};
				struct stat fileStat{};
				if (stat(path.c_str(), &fileStat) != 0)
				{
					fail(fmt::format("{:s} can't be read", path));
					return;
				}
				if (!copyFileFromUsb(path))
				{
					fail(fmt::format("{:s} couldn't be copied from the USB drive", path));
					return;
				}
				StorageHelper::setData(ID_UPGRADE_FILE_LAST_MODIFIED, fileStat.st_mtime);
				createUpgradeCompleteFile(path.substr(0, path.find_last_of('/')));
				if (!upgradeFromTmp())
				{
					fail("the update service couldn't be started");
				}
			})
			.detach();
	}

	void offerUpdatesOnUsbDrives()
	{
		USB::UsbMonitor::getInstance().registerCallback(
			[](const std::string& drive, bool mounted)
			{
				ZoneScopedN("Upgrade USB Callback"); // on the monitor's thread
				const std::string path = drive + "/" UPGRADE_FILE;
				struct stat fileStat{};
				if (!mounted || stat(path.c_str(), &fileStat) != 0)
				{
					return;
				}
				if (fileStat.st_mtime == StorageHelper::getData(ID_UPGRADE_FILE_LAST_MODIFIED))
				{
					return; // installed already
				}
				if (!checkUpdate(path).installable())
				{
					return;
				}
				Model::get().post<EventType::UpdateAvailable>(path);
			});
	}

	bool upgradeFromDuet()
	{
		ZoneScoped;
		std::string filePath = "/firmware/" UPGRADE_FILE;

		LOG_INFO("Attempting upgrade from Duet file {:s}", filePath.c_str());
		removeTmpFile(); // Remove any previous upgrade file

		Comm::Connection::get().readFile(
			filePath,
			[filePath](std::expected<std::string, Comm::ReplyError> contents)
			{
				if (!contents)
				{
					LOG_ERROR("Failed to download file \"{:s}\" from Duet: {:s}", filePath, contents.error().message);
					return;
				}
				if (const std::expected<void, std::string> written = writeWhole(TMP_FILEPATH, *contents); !written)
				{
					LOG_ERROR("Couldn't save the update from the Duet: {:s}", written.error());
					removeTmpFile();
					return;
				}
				upgradeFromTmp();
			});
		return true;
	}

	std::expected<void, std::string> downloadLatestRelease(const std::filesystem::path& to, const ReleaseSource& source)
	{
		ZoneScoped;
		const std::optional<GithubReleaseInfo> release = getNewestGithubReleaseWithUpgradeAsset(source);
		if (!release)
		{
			return std::unexpected("the latest release can't be found");
		}
		const std::expected<std::string, std::string> update = Https::get(
			release->downloadUrl, {.timeout = std::chrono::seconds(HTTP_TIMEOUT * 6), .trusted = source.trusted});
		if (!update)
		{
			return std::unexpected(update.error());
		}
		if (release->digest.empty())
		{
			LOG_WARN("GitHub gives no hash of {:s}'s update: not checking it", release->tag);
		}
		else if (release->digest != "sha256:" + Https::sha256(*update))
		{
			return std::unexpected("what was downloaded isn't what was released");
		}

		if (std::expected<void, std::string> written = writeWhole(to, *update); !written)
		{
			return written;
		}
		// One made for another system is left to the update service, which refuses it and says what to do
		if (checkUpdate(to).verdict == UpdateCheck::Verdict::NotAnUpdate)
		{
			return std::unexpected("what was downloaded isn't an update");
		}
		LOG_DBG("Downloaded {:s} to {:s}", release->tag, to.string());
		return {};
	}

	bool installFromGithub(std::function<void(std::string why)> failed, ReleaseSource source)
	{
		ZoneScoped;
		static std::atomic<bool> installing{false};
		if (installing.exchange(true))
		{
			LOG_INFO("The update from GitHub is being installed already");
			return false;
		}
		std::thread(
			[failed = std::move(failed), source = std::move(source)]
			{
				tracy::SetThreadName("GitHub update");
				LOG_INFO("Attempting upgrade from GitHub latest release");
				removeTmpFile();
				std::expected<void, std::string> started = downloadLatestRelease(TMP_FILEPATH, source);
				if (!started)
				{
					removeTmpFile();
				}
				else if (!upgradeFromTmp())
				{
					started = std::unexpected("the update service couldn't be started");
				}
				installing = false; // It can be tried again
				if (!started)
				{
					LOG_ERROR("Couldn't install the update from GitHub: {:s}", started.error());
					if (failed)
					{
						failed(std::move(started.error()));
					}
				}
			})
			.detach();
		return true;
	}

	std::optional<std::string> checkForUpdate()
	{
		ZoneScoped;

		auto releaseInfo = getNewestGithubReleaseWithUpgradeAsset({});
		if (!releaseInfo.has_value())
		{
			return std::nullopt;
		}

		const std::string& latestTag = releaseInfo->tag;
		auto installedVersion = Version::parse(FIRMWARE_VERSION);
		auto latestVersion = Version::parse(latestTag);
		if (!installedVersion.has_value() || !latestVersion.has_value())
		{
			LOG_WARN("Unable to compare versions, installed='{:s}', latest='{:s}'", FIRMWARE_VERSION, latestTag);
			return std::nullopt;
		}

		if (Version::compare(*latestVersion, *installedVersion) > 0)
		{
			return latestTag;
		}

		return std::nullopt;
	}
} // namespace UpgradeHelper
