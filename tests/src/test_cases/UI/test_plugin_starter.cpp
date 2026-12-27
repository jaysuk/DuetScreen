/*
 * test_plugin_starter.cpp
 *
 * The example plugin, examples/plugins/starter: it installs, its widgets can be placed, and its controls send G-code.
 */

#include "UI/Styles/Theme.h"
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
