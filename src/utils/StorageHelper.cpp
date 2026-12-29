#include "StorageHelper.h"
#include "utils/SafeFile.h"
#include <algorithm>
#include <mutex>

#if T113
static std::string filename_ = "/etc/duetscreen.json";
#elif SIMULATION
static std::string filename_ = "config.json";
#endif

bool StorageHelper::setConfigFile(std::string_view filename)
{
	ZoneScoped;
	filename_ = filename;
	if (!load())
	{
		LOG_ERROR("Failed to load config file: {:s}", filename_.c_str());
		return false;
	}

	LOG_INFO("Loaded config file: {:s}", filename_.c_str());
	return true;
}

bool StorageHelper::save()
{
	ZoneScoped;
	// An update installed from a USB drive saves from its own thread: one file is written at a time
	static std::mutex saving;
	const std::lock_guard lock(saving);
	const std::string json_string = data_.dump(2);
	LOG_DBG("Saving {:s}", filename_); // Not what it holds: passwords and a sign-in are in it

	std::string error;
	if (!utils::replaceFile(filename_, json_string, error))
	{
		LOG_ERROR("Couldn't save the settings: {:s}", error);
		return false;
	}
	return true;
}

bool StorageHelper::load()
{
	ZoneScoped;
	std::ifstream file(filename_);
	if (!file.is_open())
	{
		return false;
	}
	nlohmann::json j = nlohmann::json::parse(file, nullptr, false);
	file.close();
	if (!j.is_object()) // Not JSON (which is "discarded"), or something else, such as a list
	{
		LOG_ERROR("{:s} doesn't hold settings: starting with the defaults", filename_);
		return clear();
	}
	data_ = std::move(j);
	return true;
}

bool StorageHelper::clear()
{
	ZoneScoped;
	data_ = nlohmann::json::object();
	return save();
}

std::string StorageHelper::dumpToShare()
{
	ZoneScoped;
	nlohmann::json shared(data_);
	std::string path = "/" + std::string(ID_DUET_PASSWORD.id);
	std::ranges::replace(path, ':', '/');
	const nlohmann::json::json_pointer password(path);
	if (shared.contains(password))
	{
		shared.at(password.parent_pointer()).erase(password.back());
	}
	if (shared.is_object())
	{
		shared.erase("backup"); // Its token signs in as the user (ID_BACKUP_TOKEN)
	}
	return shared.dump(2);
}
