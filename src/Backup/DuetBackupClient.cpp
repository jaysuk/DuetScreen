/*
 * DuetBackupClient.cpp
 */

#include "DuetBackupClient.h"
#include "Debug.h"
#include <algorithm>
#include <arpa/inet.h>
#include <hv/HttpClient.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>

namespace Backup
{
	namespace
	{
		constexpr int TIMEOUT_S = 30;
		constexpr std::string_view BOUNDARY = "duetscreen-backup-boundary-7d1f3c";

		/** The host of `url`, without its port */
		std::string hostOf(std::string_view url)
		{
			const size_t start = url.find("://");
			url.remove_prefix(start == std::string_view::npos ? 0 : start + 3);
			return std::string(url.substr(0, url.find_first_of(":/")));
		}

		/**
		 * Send `request` to the service, checking who answers
		 * @return the response, or why there is none
		 */
		std::expected<HttpResponse, ServiceError> send(HttpRequest& request, const std::filesystem::path& caFile)
		{
			using Kind = ServiceError::Kind;
			const std::string host = hostOf(request.url);
			std::unique_ptr<SSL_CTX, void (*)(SSL_CTX*)> context(nullptr, SSL_CTX_free);
			if (request.url.starts_with("https://"))
			{
				context.reset(SSL_CTX_new(TLS_client_method()));
				if (!context || SSL_CTX_load_verify_locations(context.get(), caFile.c_str(), nullptr) != 1)
				{
					return std::unexpected(ServiceError{Kind::unreachable, "no certificates to check the server with"});
				}
				SSL_CTX_set_verify(context.get(), SSL_VERIFY_PEER, nullptr);
				X509_VERIFY_PARAM* check = SSL_CTX_get0_param(context.get());
				in6_addr address{};
				const bool isAddress = inet_pton(AF_INET, host.c_str(), &address) == 1;
				if ((isAddress ? X509_VERIFY_PARAM_set1_ip_asc(check, host.c_str())
							   : X509_VERIFY_PARAM_set1_host(check, host.c_str(), 0)) != 1)
				{
					return std::unexpected(ServiceError{Kind::unreachable, "can't check the server's name"});
				}
			}
			else if (host != "127.0.0.1" && host != "localhost")
			{
				return std::unexpected(ServiceError{Kind::unreachable, "only a secure connection is used"});
			}

			request.timeout = TIMEOUT_S;
			request.redirect = 0; // A redirect could send the token elsewhere
			request.headers["User-Agent"] = "DuetScreen";
			HttpResponse response;
			{
				hv::HttpClient client;
				if (context)
				{
					client.setSslCtx(context.get());
				}
				const int result = client.send(&request, &response);
				if (result != 0)
				{
					return std::unexpected(ServiceError{Kind::unreachable, http_client_strerror(result)});
				}
			}
			if (response.status_code == HTTP_STATUS_UNAUTHORIZED || response.status_code == HTTP_STATUS_FORBIDDEN)
			{
				return std::unexpected(ServiceError{Kind::signedOut, "the service refused the sign-in"});
			}
			if (response.status_code < 200 || response.status_code >= 300)
			{
				const auto json = nlohmann::json::parse(response.body, nullptr, false);
				const bool says = json.is_object() && json.contains("message") && json["message"].is_string();
				return std::unexpected(ServiceError{Kind::refused,
													says ? json["message"].get<std::string>()
														 : fmt::format("error {:d}", (int)response.status_code)});
			}
			return response;
		}

		/** `value` of `object` if it is a string */
		std::string text(const nlohmann::json& object, const char* key)
		{
			const auto it = object.find(key);
			return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
		}

		/** A field of a multipart body */
		void addPart(std::string& body, std::string_view disposition, std::string_view type, std::string_view value)
		{
			body += fmt::format("--{:s}\r\nContent-Disposition: form-data; {:s}\r\n", BOUNDARY, disposition);
			if (!type.empty())
			{
				body += fmt::format("Content-Type: {:s}\r\n", type);
			}
			body += "\r\n";
			body += value;
			body += "\r\n";
		}
	} // namespace

	DuetBackupClient::DuetBackupClient(std::string url, std::filesystem::path caFile)
		: m_url(std::move(url))
		, m_caFile(std::move(caFile))
	{
	}

	std::expected<Session, ServiceError> DuetBackupClient::login(const std::string& email,
																 const std::string& password) const
	{
		HttpRequest request;
		request.method = HTTP_POST;
		request.url = m_url + "/api/auth/connect/login";
		request.headers["Content-Type"] = "application/json";
		request.body = nlohmann::json{{"email", email}, {"password", password}}.dump();
		const auto response = send(request, m_caFile);
		if (!response)
		{
			return std::unexpected(response.error());
		}
		const auto json = nlohmann::json::parse(response->body, nullptr, false);
		if (!json.is_object() || json.value("logged_in", nlohmann::json()) != true || text(json, "token").empty())
		{
			return std::unexpected(ServiceError{ServiceError::Kind::signedOut, "the sign-in was refused"});
		}
		const std::string user = text(json, "username");
		return Session{text(json, "token"), user.empty() ? email : user};
	}

	std::expected<void, ServiceError> DuetBackupClient::upload(const std::string& token,
															   std::string_view zip,
															   const std::string& hostname,
															   const std::string& boardId) const
	{
		if (zip.size() > MAX_BYTES)
		{
			return std::unexpected(ServiceError{ServiceError::Kind::refused, "the backup is over 2 MB"});
		}
		HttpRequest request;
		request.method = HTTP_POST;
		request.url = m_url + "/api/upload-backup-zip";
		request.headers["Authorization"] = "Bearer " + token;
		request.headers["Content-Type"] = fmt::format("multipart/form-data; boundary={:s}", BOUNDARY);
		std::string body;
		addPart(body, "name=\"file\"; filename=\"backup.zip\"", "application/zip", zip);
		addPart(body, "name=\"machine\"", {}, "DuetScreen");
		addPart(body, "name=\"hostname\"", {}, hostname);
		addPart(body, "name=\"guid\"", {}, boardId + std::string(SCREEN_SUFFIX));
		body += fmt::format("--{:s}--\r\n", BOUNDARY);
		request.body = std::move(body);
		const auto response = send(request, m_caFile);
		if (!response)
		{
			return std::unexpected(response.error());
		}
		return {};
	}

	std::expected<std::vector<StoredBackup>, ServiceError> DuetBackupClient::list(const std::string& token) const
	{
		HttpRequest request;
		request.method = HTTP_GET;
		request.url = m_url + "/api/get-backup-list";
		request.headers["Authorization"] = "Bearer " + token;
		const auto response = send(request, m_caFile);
		if (!response)
		{
			return std::unexpected(response.error());
		}
		const auto json = nlohmann::json::parse(response->body, nullptr, false);
		if (!json.is_array())
		{
			return std::unexpected(ServiceError{ServiceError::Kind::refused, "the list can't be read"});
		}
		std::vector<StoredBackup> backups;
		for (const auto& entry : json)
		{
			if (!entry.is_object() || !entry.contains("incr_id") || !entry["incr_id"].is_number_integer())
			{
				continue;
			}
			StoredBackup backup{entry["incr_id"].get<int64_t>(),
								text(entry, "timestamp"),
								text(entry, "machine_hostname"),
								text(entry, "board_guid")};
			// The account's other backups are the printers' own, for DWC
			if (backup.guid.ends_with(SCREEN_SUFFIX))
			{
				backups.push_back(std::move(backup));
			}
		}
		std::ranges::sort(backups, std::greater<>(), &StoredBackup::time);
		return backups;
	}

	std::expected<std::string, ServiceError> DuetBackupClient::download(const std::string& token, int64_t id) const
	{
		HttpRequest request;
		request.method = HTTP_GET;
		request.url = fmt::format("{:s}/api/download-backup-zip-by-id/{:d}", m_url, id);
		request.headers["Authorization"] = "Bearer " + token;
		auto response = send(request, m_caFile);
		if (!response)
		{
			return std::unexpected(response.error());
		}
		return std::move(response->body);
	}
} // namespace Backup
