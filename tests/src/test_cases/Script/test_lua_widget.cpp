/*
 * test_lua_widget.cpp
 *
 * Experiment: a view from a user bundle whose text comes from a Lua script, following the object model.
 */

#include "Script/LuaPresenter.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "UI/Xml/View/XmlView.h"
#include "test_utils/UiTestSuite.h"
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <gtest/gtest.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;

class TestLuaWidget : public UiTestSuite
{
  protected:
	TestLuaWidget()
	{
		m_dir = fs::temp_directory_path() / fmt::format("duetscreen-lua-{:d}", getpid());
		fs::remove_all(m_dir);
		fs::create_directories(m_dir / "test/components");
		std::ofstream(m_dir / "test/manifest.json")
			<< R"({"id": "test", "ui_api": "1.0", "components": ["components/*.xml"]})";
		std::ofstream(m_dir / "test/components/lua_fan.xml")
			<< R"(<component presenter="lua_demo"><view extends="lv_obj" width="100%" height="100%">
				<lv_label name="out" bind_text="presenter.text"/></view></component>)";
		UI::Xml::Presenters::add<UI::Script::LuaPresenter>("lua_demo");
		UI::Xml::deinit();
		UI::Xml::init(UI::Xml::Paths{.builtin = "assets/ui", .user = m_dir});
	}

	~TestLuaWidget() override { fs::remove_all(m_dir); }

	fs::path m_dir;

	/** Run the screen's timers until `label` shows `text`, for two seconds at most */
	std::string waitForText(lv_obj_t* label, std::string_view text)
	{
		const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		while (lv_label_get_text(label) != text && std::chrono::steady_clock::now() < until)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
			runTimers();
		}
		return lv_label_get_text(label);
	}
};

TEST_F(TestLuaWidget, ALabelShowsWhatTheScriptWorksOutFromThePrinter)
{
	UI::Script::LuaPresenter::setScript(R"(
		function update()
			local speed = printer("fans[0].actualValue")
			if speed == nil then return "no fan" end
			return string.format("Fan %d%%", math.floor(speed * 100 + 0.5))
		end)");
	UI::Xml::XmlView view("lua", screen, "lua_fan");
	view.show();
	lv_obj_t* label = lv_obj_find_by_name(view.getRootPtr(), "out");
	ASSERT_NE(label, nullptr);

	load_model_data(R"({"key":"fans","flags":"v","result":[{"actualValue":0.3,"requestedValue":0.3}]})");
	deliverModelEvents();
	EXPECT_EQ(waitForText(label, "Fan 30%"), "Fan 30%");

	load_model_data(R"({"key":"fans","flags":"v","result":[{"actualValue":0.8,"requestedValue":0.8}]})");
	deliverModelEvents();
	EXPECT_EQ(waitForText(label, "Fan 80%"), "Fan 80%");
}

/* One call into C that outruns the time limit: it must not hold up the thread that draws and answers touch */
TEST_F(TestLuaWidget, AStuckScriptDoesNotHoldUpTheScreen)
{
	UI::Script::LuaPresenter::setScript(
		"function update() return tostring(string.find(string.rep('a', 300), '.-.-.-b')) end");
	const auto start = std::chrono::steady_clock::now();
	UI::Xml::XmlView view("lua", screen, "lua_fan");
	view.show();
	load_model_data(R"({"key":"fans","flags":"v","result":[{"actualValue":0.3,"requestedValue":0.3}]})");
	deliverModelEvents();
	runTimers();
	const auto held = std::chrono::steady_clock::now() - start;
	EXPECT_LT(std::chrono::duration_cast<std::chrono::milliseconds>(held).count(), 500);

	// And the widget says so, rather than showing nothing
	lv_obj_t* label = lv_obj_find_by_name(view.getRootPtr(), "out");
	EXPECT_EQ(waitForText(label, "script not responding"), "script not responding");
}
