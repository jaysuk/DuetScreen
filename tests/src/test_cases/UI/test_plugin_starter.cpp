/*
 * test_plugin_starter.cpp
 *
 * The example plugin, examples/plugins/starter: it installs, its widgets can be placed, and its controls send G-code.
 */

#include "UI/Styles/Theme.h"
#include "UI/Xml/Layout/LayoutStore.h"
#include "UI/Xml/Layout/WidgetCatalogue.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "helix_xml.h"
#include "test_utils/ScriptedPrinter.h"
#include "test_utils/UiTestSuite.h"
#include <filesystem>
#include <gtest/gtest.h>

namespace fs = std::filesystem;

class TestPluginStarter : public UiTestSuite
{
  protected:
	TestPluginStarter()
	{
		const fs::path plugins = cacheFolder() / "starter-plugins";
		fs::remove_all(plugins);
		fs::create_directories(plugins);
		fs::copy("examples/plugins/starter", plugins / "starter", fs::copy_options::recursive);
		UI::Xml::deinit();
		UI::Xml::init(UI::Xml::Paths{.builtin = "assets/ui", .user = {}, .plugins = plugins});
	}
};

TEST_F(TestPluginStarter, ItLoadsWithItsWidgetsAndTheme)
{
	for (const auto& issue : UI::Xml::getIssues())
	{
		ADD_FAILURE() << issue.file << ": " << issue.message;
	}
	EXPECT_NE(UI::Themes::getThemeByName("starter_amber"), nullptr);
	for (const char* name : {"starter_slider", "starter_toggle", "starter_light", "starter_buttons"})
	{
		EXPECT_NE(UI::Xml::WidgetCatalogue::find(name), nullptr) << name;
		EXPECT_NE(lv_xml_create(lv_screen_active(), name, nullptr), nullptr) << name;
	}
	runTimers();
}

TEST_F(TestPluginStarter, ItsSwitchSendsItsGcodeWithTheValue)
{
	ScriptedPrinter& printer = connectScriptedPrinter();
	auto* widget = static_cast<lv_obj_t*>(lv_xml_create(lv_screen_active(), "starter_toggle", nullptr));
	ASSERT_NE(widget, nullptr);
	runTimers();
	lv_obj_t* toggle = lv_obj_find_by_name(widget, "switch");
	ASSERT_NE(toggle, nullptr);
	lv_obj_add_state(toggle, LV_STATE_CHECKED);
	lv_obj_send_event(toggle, LV_EVENT_VALUE_CHANGED, nullptr);
	EXPECT_TRUE(printer.answer("M42 P0 S1", "{}"));
}

TEST_F(TestPluginStarter, TheExamplePagePluginsLoadWithEveryWidgetPlaced)
{
	const fs::path plugins = cacheFolder() / "example-pages";
	fs::remove_all(plugins);
	fs::create_directories(plugins);
	const std::vector<std::pair<const char*, size_t>> examples{{"chamber", 5}, {"monitor", 6}, {"service", 6}};
	for (const auto& [name, count] : examples)
	{
		fs::copy(fs::path("examples/plugins") / name, plugins / name, fs::copy_options::recursive);
	}
	UI::Xml::deinit();
	UI::Xml::init(UI::Xml::Paths{.builtin = "assets/ui", .user = {}, .plugins = plugins});

	for (const auto& issue : UI::Xml::getIssues())
	{
		ADD_FAILURE() << issue.file << ": " << issue.message;
	}
	for (const auto& [name, count] : examples)
	{
		const UI::Xml::Layout* page = UI::Xml::Layouts::find(name);
		ASSERT_NE(page, nullptr) << name;
		EXPECT_EQ(page->items.size(), count) << name;
		for (const auto& item : page->items)
		{
			EXPECT_NE(UI::Xml::WidgetCatalogue::find(item.widget), nullptr) << name << ": " << item.widget;
		}
	}
}
