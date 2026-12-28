/*
 * test_plugins.cpp
 *
 * Plugins (UI/Xml/Runtime/Bundles.h): bundles in the plugin folder, which may only add to the UI. They load after the
 * built-in bundle and before the user's, and one that breaks a rule isn't loaded at all.
 */

#include "UI/Styles/Theme.h"
#include "UI/Xml/Data/DataSources.h"
#include "UI/Xml/Data/PluginsSource.h"
#include "UI/Xml/Layout/LayoutStore.h"
#include "UI/Xml/Layout/PageButtons.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "test_utils/UiTestSuite.h"
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <gtest/gtest.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace
{
	constexpr std::string_view CARD = R"(<component><view extends="lv_obj"/></component>)";
} // namespace

/** A page layout file for `slot`, holding `item` if given */
std::string pageFile(std::string_view slot, std::string_view item = "")
{
	return fmt::format(
		R"({{"format": 1, "slot": "{:s}", "kind": "free", "width": 920, "height": 561, "page": {{"title": "Demo"}}, "items": [{:s}]}})",
		slot,
		item);
}

class TestPlugins : public UiTestSuite
{
  protected:
	TestPlugins()
	{
		m_dir = fs::temp_directory_path() / fmt::format("duetscreen-plugins-{:d}", getpid());
		fs::remove_all(m_dir);
	}

	~TestPlugins() override { fs::remove_all(m_dir); }

	static void write(const fs::path& path, std::string_view text)
	{
		fs::create_directories(path.parent_path());
		std::ofstream(path) << text;
	}

	fs::path plugin(std::string_view relative, std::string_view id = "demo") const
	{
		return m_dir / "plugins" / id / relative;
	}

	fs::path user(std::string_view relative) const { return m_dir / "user" / relative; }

	/** A plugin manifest, with `extra` as further fields */
	void manifest(std::string_view id = "demo",
				  std::string_view extra = R"("components": ["components/*.xml"])",
				  std::string_view folder = "")
	{
		write(plugin("manifest.json", folder.empty() ? id : folder),
			  fmt::format(R"({{"id": "{:s}", "ui_api": "1.0", {:s}}})", id, extra));
	}

	void restart()
	{
		UI::Xml::deinit();
		UI::Xml::init(UI::Xml::Paths{.builtin = "assets/ui", .user = m_dir / "user", .plugins = m_dir / "plugins"});
	}

	/** The one problem reported says `expected` */
	static void expectRefused(std::string_view expected)
	{
		const auto& issues = UI::Xml::getIssues();
		ASSERT_EQ(issues.size(), 1u) << expected;
		EXPECT_NE(issues[0].message.find(expected), std::string::npos) << issues[0].message;
	}

	static std::string bundleOf(std::string_view component)
	{
		const auto* info = UI::Xml::findComponent(component);
		return info != nullptr ? info->bundle : std::string();
	}

	fs::path m_dir;
};

TEST_F(TestPlugins, APluginAddsItsComponentsAndThemes)
{
	manifest("demo", R"("components": ["components/*.xml"], "themes": ["themes/*.xml"])");
	write(plugin("components/demo_card.xml"), CARD);
	write(plugin("themes/dark.xml"), R"(<theme name="demo_dark" extends="duetscreen"/>)");
	restart();

	EXPECT_TRUE(UI::Xml::getIssues().empty());
	EXPECT_EQ(bundleOf("demo_card"), "demo");
	EXPECT_NE(UI::Themes::getThemeByName("demo_dark"), nullptr);
}

TEST_F(TestPlugins, TheUsersOwnBundleStillWins)
{
	manifest();
	write(plugin("components/demo_card.xml"), CARD);
	write(user("test/manifest.json"), R"({"id": "test", "ui_api": "1.0", "components": ["components/*.xml"]})");
	write(user("test/components/demo_card.xml"), CARD);
	restart();

	EXPECT_EQ(bundleOf("demo_card"), "test");
}

TEST_F(TestPlugins, SafeModeLeavesPluginsOut)
{
	manifest();
	write(plugin("components/demo_card.xml"), CARD);
	write(user("SAFE_MODE"), "");
	restart();

	EXPECT_EQ(bundleOf("demo_card"), "");
}

TEST_F(TestPlugins, NoPluginFolderIsNoProblem)
{
	restart();
	EXPECT_TRUE(UI::Xml::getIssues().empty());
}

TEST_F(TestPlugins, AComponentWithoutThePluginsPrefixRefusesTheWholePlugin)
{
	manifest();
	write(plugin("components/demo_card.xml"), CARD);
	write(plugin("components/card.xml"), CARD);
	restart();

	expectRefused("'card' must be named 'demo' or start with 'demo_'");
	EXPECT_EQ(bundleOf("demo_card"), "") << "nothing of a refused plugin is loaded";
}

TEST_F(TestPlugins, APluginCannotReplaceABuiltInComponent)
{
	// An id that would make a built-in name look like the plugin's own
	manifest("fan");
	write(plugin("components/fan_row.xml", "fan"), CARD);
	restart();

	expectRefused("'fan_row' is already in use");
	EXPECT_EQ(bundleOf("fan_row"), "duetscreen");
}

TEST_F(TestPlugins, AThemeMustCarryThePrefixToo)
{
	manifest("demo", R"("themes": ["themes/*.xml"])");
	write(plugin("themes/neon.xml"), R"(<theme name="neon" extends="duetscreen"/>)");
	restart();

	expectRefused("'neon' must be named");
}

TEST_F(TestPlugins, SystemActionsAreRefused)
{
	for (const std::string_view action : {"actions.system.reboot", "actions.&#115;ystem.erase_and_restart"})
	{
		manifest();
		write(plugin("components/demo_card.xml"),
			  fmt::format(
				  R"(<component><view extends="lv_obj"><action trigger="clicked" name="{:s}"/></view></component>)",
				  action));
		restart();

		expectRefused("actions.system");
		EXPECT_EQ(bundleOf("demo_card"), "") << action;
	}
}

TEST_F(TestPlugins, SystemActionsInAWidgetFileAreRefused)
{
	manifest("demo", R"("widgets": ["widgets/*.json"])");
	write(plugin("widgets/demo_off.json"),
		  R"({"component": "dashboard_button", "props": {"tap_action": "actions.\u0073ystem.reboot"}})");
	restart();

	expectRefused("actions.system");
}

TEST_F(TestPlugins, APluginAddsAPage)
{
	manifest("demo", R"("layouts": ["layouts/*.json"])");
	write(plugin("layouts/main.json"), pageFile("demo_main"));
	restart();

	EXPECT_TRUE(UI::Xml::getIssues().empty());
	EXPECT_EQ(UI::Xml::Layouts::pages(), (std::vector<std::string>{"demo_main"}));
}

TEST_F(TestPlugins, LayoutsThatArentThePluginsOwnPagesAreRefused)
{
	const std::vector<std::pair<std::string, std::string_view>> cases{
		{R"({"format": 1, "slot": "dashboard", "kind": "free", "width": 9, "height": 9, "items": []})", "isn't a page"},
		{pageFile("other_main"), "must be named"},
		{pageFile("demo", R"({"id": "a", "widget": "fan", "locked": true})"), "locks a widget"},
		{pageFile("demo", R"({"id": "a", "widget": "x", "settings": {"do": "actions.system.reboot"}})"),
		 "actions.system"},
	};
	for (const auto& [layout, problem] : cases)
	{
		manifest("demo", R"("layouts": ["layouts/*.json"])");
		write(plugin("layouts/main.json"), layout);
		restart();

		expectRefused(problem);
		EXPECT_TRUE(UI::Xml::Layouts::pages().empty()) << problem;
	}
}

TEST_F(TestPlugins, AChangedPluginPageGoesAndComesBackWithThePlugin)
{
	manifest("demo", R"("layouts": ["layouts/*.json"])");
	write(plugin("layouts/main.json"), pageFile("demo_main"));
	restart();
	UI::Xml::Layout mine = *UI::Xml::Layouts::find("demo_main");
	mine.page->title = "Mine";
	std::string error;
	ASSERT_TRUE(UI::Xml::Layouts::save(mine, error)) << error;

	fs::rename(m_dir / "plugins" / "demo", m_dir / "away");
	restart();
	EXPECT_TRUE(UI::Xml::Layouts::pages().empty());

	fs::rename(m_dir / "away", m_dir / "plugins" / "demo");
	restart();
	ASSERT_NE(UI::Xml::Layouts::find("demo_main"), nullptr);
	EXPECT_EQ(UI::Xml::Layouts::find("demo_main")->page->title, "Mine");
}

TEST_F(TestPlugins, IconsBelongInASetOfThePluginsOwn)
{
	manifest("demo", R"("icons": ["icons/**/*.png"])");
	write(plugin("icons/material/folder.png"), "png");
	restart();

	expectRefused("'material' must be named");
}

TEST_F(TestPlugins, TheIdIsTheFolderAndHasNoUnderscore)
{
	manifest("other", R"("components": [])", "demo");
	restart();
	expectRefused("folder");

	fs::remove_all(m_dir);
	manifest("de_mo", R"("components": [])");
	restart();
	expectRefused("lower-case letters, digits and '-'");
}

TEST_F(TestPlugins, AFilePatternMayNotLeaveThePlugin)
{
	manifest("demo", R"("components": ["../*.xml"])");
	restart();

	expectRefused("outside the plugin");
}

TEST_F(TestPlugins, NoKindOfFileMayBeOutsideThePlugin)
{
	for (const char* kind : {"components", "themes", "widgets", "layouts", "fonts", "icons"})
	{
		for (const char* pattern : {"../outside.x", "/outside.x"})
		{
			manifest("demo", fmt::format(R"("{:s}": ["{:s}"])", kind, pattern));
			restart();
			const auto& issues = UI::Xml::getIssues();
			ASSERT_EQ(issues.size(), 1u) << kind;
			EXPECT_NE(issues[0].message.find("outside the plugin"), std::string::npos)
				<< kind << ": " << issues[0].message;
		}
	}
}

TEST_F(TestPlugins, APluginsPagesGetSidebarButtonsWhichGoWhileItIsOff)
{
	using namespace UI::Xml;
	const auto hasButton = [](const char* page) { return PageButtons::has(*Layouts::find("sidebar"), page); };
	restart();
	manifest("demo", R"("layouts": ["layouts/*.json"])");
	write(plugin("layouts/main.json"), pageFile("demo_main"));
	loadInstalledPlugin("demo");
	EXPECT_TRUE(hasButton("demo_main"));

	// An update gives only its new page a button
	PageButtons::removeForPlugin("demo");
	write(plugin("layouts/more.json"), pageFile("demo_more"));
	loadInstalledPlugin("demo");
	EXPECT_FALSE(hasButton("demo_main")) << "taken away by the user";
	EXPECT_TRUE(hasButton("demo_more"));

	auto* plugins = DataSources::find<PluginsSource>();
	ASSERT_NE(plugins, nullptr);
	plugins->toggle("demo");
	runTimers();
	EXPECT_FALSE(hasButton("demo_more"));
	plugins->toggle("demo");
	runTimers();
	EXPECT_TRUE(hasButton("demo_main"));
	EXPECT_TRUE(hasButton("demo_more"));
}
