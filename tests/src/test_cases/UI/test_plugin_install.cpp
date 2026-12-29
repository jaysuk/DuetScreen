/*
 * test_plugin_install.cpp
 *
 * Installing a .dsplugin (UI/Xml/Runtime/PluginPackage.h): what is refused, that a failed or interrupted install leaves
 * the version there, and offering one in the USB file dialog.
 */

#include "UI/Xml/Data/DataSources.h"
#include "UI/Xml/Data/UsbSource.h"
#include "UI/Xml/Runtime/PluginPackage.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "test_utils/UiTestSuite.h"
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <gtest/gtest.h>
#include <unistd.h>

namespace fs = std::filesystem;
namespace PluginPackage = UI::Xml::PluginPackage;

namespace
{
	using Files = std::vector<std::pair<std::string, std::string>>;

	constexpr const char* CARD = R"(<component><view extends="lv_obj"/></component>)";

	/** The files of a plugin "demo", at `version` */
	Files demo(std::string_view version = "1.0")
	{
		return {{"manifest.json",
				 fmt::format(R"({{"id": "demo", "name": "Demo", "version": "{:s}", "author": "Jay", "ui_api": "1.0",)"
							 R"( "components": ["components/*.xml"]}})",
							 version)},
				{"components/demo_card.xml", CARD}};
	}
} // namespace

class TestPluginInstall : public UiTestSuite
{
  protected:
	TestPluginInstall()
	{
		m_dir = fs::temp_directory_path() / fmt::format("duetscreen-install-{:d}", getpid());
		fs::remove_all(m_dir);
		fs::create_directories(m_dir);
	}

	~TestPluginInstall() override { fs::remove_all(m_dir); }

	fs::path plugins() const { return m_dir / "plugins"; }

	fs::path package(const Files& files, const std::vector<std::string>& links = {})
	{
		const fs::path path = m_dir / "demo.dsplugin";
		writeArchive(path, files, links);
		return path;
	}

	void start()
	{
		UI::Xml::deinit();
		UI::Xml::init(UI::Xml::Paths{.builtin = "assets/ui", .user = m_dir / "user", .plugins = plugins()});
	}

	/** Unpack and commit, returning why it failed, or empty */
	std::string install(const Files& files)
	{
		std::string error;
		const auto staged = PluginPackage::unpack(package(files), plugins(), error);
		return staged ? UI::Xml::commitPlugin(*staged) : error;
	}

	std::string installedVersion() const
	{
		std::ifstream manifest(plugins() / "demo" / "manifest.json");
		const std::string text((std::istreambuf_iterator<char>(manifest)), std::istreambuf_iterator<char>());
		const size_t at = text.find(R"("version": ")");
		return at == std::string::npos ? std::string() : text.substr(at + 12, text.find('"', at + 12) - at - 12);
	}

	static std::string refusal(const fs::path& path)
	{
		std::string error;
		EXPECT_FALSE(PluginPackage::inspect(path, error).has_value());
		return error;
	}

	fs::path m_dir;
};

TEST_F(TestPluginInstall, APackageSaysWhatItIs)
{
	std::string error;
	const auto info = PluginPackage::inspect(package(demo("2.1")), error);
	ASSERT_TRUE(info.has_value()) << error;
	EXPECT_EQ(info->id, "demo");
	EXPECT_EQ(info->name, "Demo");
	EXPECT_EQ(info->version, "2.1");
	EXPECT_EQ(info->author, "Jay");
}

TEST_F(TestPluginInstall, APackageGivesItsLicenceAndHomepageIfItHasThem)
{
	std::string error;
	auto info = PluginPackage::inspect(
		package({{"manifest.json",
				  R"({"id": "demo", "ui_api": "1.0", "license": "MIT", "homepage": "https://example.com/demo"})"}}),
		error);
	ASSERT_TRUE(info.has_value()) << error;
	EXPECT_EQ(info->license, "MIT");
	EXPECT_EQ(info->homepage, "https://example.com/demo");

	// Not text, as good as not there
	info =
		PluginPackage::inspect(package({{"manifest.json", R"({"id": "demo", "ui_api": "1.0", "license": 3})"}}), error);
	ASSERT_TRUE(info.has_value()) << error;
	EXPECT_EQ(info->license, "");
	EXPECT_EQ(info->homepage, "");
}

TEST_F(TestPluginInstall, PathsThatLeaveTheFolderAreRefused)
{
	for (const std::string name : {"../evil.sh", "components/../../evil.sh", "/etc/evil", "a\\..\\b"})
	{
		Files files = demo();
		files.emplace_back(name, "x");
		EXPECT_NE(refusal(package(files)).find("outside"), std::string::npos) << name;
	}
}

TEST_F(TestPluginInstall, NamesThatArentTextAreRefused)
{
	// Noted in a JSON file once copied to the printer, which holds nothing but UTF-8
	for (const char* name : {"macros/caf\xe9.g", "macros/cut\xc3", "macros/line\nbreak.g"})
	{
		Files files = demo();
		files.emplace_back(name, "G28");
		EXPECT_NE(refusal(package(files)).find("name"), std::string::npos) << name;
	}
	Files files = demo();
	files.emplace_back("macros/caf\u00e9.g", "G28");
	std::string error;
	EXPECT_TRUE(PluginPackage::inspect(package(files), error).has_value()) << error;
}

TEST_F(TestPluginInstall, LinksDuplicatesAndOversizeAreRefused)
{
	EXPECT_NE(refusal(package(demo(), {"components/demo_link.xml"})).find("link"), std::string::npos);

	Files twice = demo();
	twice.emplace_back("./components/demo_card.xml", CARD);
	EXPECT_NE(refusal(package(twice)).find("twice"), std::string::npos);

	Files big = demo();
	big.emplace_back("fonts/big.ttf", std::string(PluginPackage::MAX_BYTES, 'x'));
	EXPECT_NE(refusal(package(big)).find("too large"), std::string::npos);
}

TEST_F(TestPluginInstall, ATruncatedOrForeignFileIsRefused)
{
	const fs::path path = package(demo());
	fs::resize_file(path, fs::file_size(path) / 2);
	EXPECT_NE(refusal(path).find("damaged"), std::string::npos);

	EXPECT_NE(refusal(package({{"holiday.jpg", "jpeg"}})).find("manifest"), std::string::npos);
}

TEST_F(TestPluginInstall, InstallingPutsItInThePluginFolderAndUpdatesIt)
{
	start();
	EXPECT_EQ(install(demo("1.0")), "");
	EXPECT_EQ(installedVersion(), "1.0");

	start();
	EXPECT_EQ(install(demo("1.1")), "") << "its own names aren't taken";
	EXPECT_EQ(installedVersion(), "1.1");
	EXPECT_FALSE(fs::exists(plugins() / ".staging"));
	EXPECT_FALSE(fs::exists(plugins() / ".old"));
}

TEST_F(TestPluginInstall, APluginThatBreaksTheRulesLeavesTheVersionThere)
{
	start();
	ASSERT_EQ(install(demo("1.0")), "");
	start();

	Files bad = demo("2.0");
	bad.emplace_back("components/card.xml", CARD);
	EXPECT_NE(install(bad).find("'card' must be named"), std::string::npos);
	EXPECT_EQ(installedVersion(), "1.0");
	EXPECT_FALSE(fs::exists(plugins() / ".staging"));
}

TEST_F(TestPluginInstall, AnInterruptedReplaceIsPutBack)
{
	// As a power cut leaves it: the old version moved aside, the new one not in place yet
	fs::create_directories(plugins() / ".old" / "demo");
	std::ofstream(plugins() / ".old" / "demo" / "manifest.json")
		<< R"({"id": "demo", "version": "1.0", "ui_api": "1.0"})";
	fs::create_directories(plugins() / ".staging" / "demo");
	start();

	EXPECT_EQ(installedVersion(), "1.0");
	EXPECT_FALSE(fs::exists(plugins() / ".old"));
	EXPECT_FALSE(fs::exists(plugins() / ".staging"));
}

TEST_F(TestPluginInstall, PluginsAreListedTurnedOffAndRemoved)
{
	start();
	ASSERT_EQ(install(demo()), "");
	start();
	ASSERT_NE(UI::Xml::findComponent("demo_card"), nullptr);
	auto plugins_ = PluginPackage::list(plugins());
	ASSERT_EQ(plugins_.size(), 1u);
	EXPECT_EQ(plugins_[0].info.name, "Demo");
	EXPECT_FALSE(plugins_[0].disabled);

	ASSERT_TRUE(PluginPackage::setDisabled(plugins(), "demo", true));
	start();
	EXPECT_EQ(UI::Xml::findComponent("demo_card"), nullptr) << "off, and still off after a restart";
	EXPECT_TRUE(PluginPackage::list(plugins())[0].disabled);
	EXPECT_TRUE(UI::Xml::getIssues().empty());

	ASSERT_TRUE(PluginPackage::setDisabled(plugins(), "demo", false));
	start();
	EXPECT_NE(UI::Xml::findComponent("demo_card"), nullptr);

	EXPECT_FALSE(PluginPackage::remove(plugins(), ".."));
	EXPECT_FALSE(PluginPackage::remove(plugins(), "other"));
	ASSERT_TRUE(PluginPackage::remove(plugins(), "demo"));
	EXPECT_TRUE(PluginPackage::list(plugins()).empty());
	EXPECT_TRUE(fs::exists(m_dir));
}

TEST_F(TestPluginInstall, APluginNeedingANewerUiApiIsRefused)
{
	start();
	Files files = demo();
	for (auto& [name, text] : files)
	{
		if (const size_t at = text.find(R"("ui_api": "1.0")"); at != std::string::npos)
		{
			text.replace(at, 15, R"("ui_api": "1.99")");
		}
	}
	EXPECT_NE(install(files).find("UI API 1.99"), std::string::npos);
	EXPECT_EQ(installedVersion(), "");
}
