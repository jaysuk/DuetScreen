/*
 * test_plugin_nxt.cpp
 *
 * The NXT plugin, examples/plugins/nxt: its pages load, its buttons send NXT's commands, and they can only be used when
 * NXT can do what they ask.
 */

#include "UI/Core/Navigation.h"
#include "UI/Styles/UiSize.h"
#include "UI/Xml/Layout/LayoutStore.h"
#include "UI/Xml/Layout/WidgetCatalogue.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "UI/Xml/View/XmlView.h"
#include "helix_xml.h"
#include "test_utils/ScriptedPrinter.h"
#include "test_utils/UiTestSuite.h"
#include <algorithm>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <regex>
#include <set>
#include <string>

namespace fs = std::filesystem;
using nlohmann::json;

class TestPluginNxt : public UiTestSuite
{
  protected:
	TestPluginNxt()
	{
		const fs::path plugins = cacheFolder() / "nxt-plugins";
		fs::remove_all(plugins);
		fs::create_directories(plugins);
		fs::copy("examples/plugins/nxt", plugins / "nxt", fs::copy_options::recursive);
		UI::Xml::deinit();
		UI::Xml::init(UI::Xml::Paths{.builtin = "assets/ui", .user = {}, .plugins = plugins});
	}

	~TestPluginNxt() override { turn(1024, 600, "standard"); }

	/** Turn the screen to `width` by `height`, at the UI size `size` */
	static void turn(int32_t width, int32_t height, const char* size)
	{
		lv_display_set_resolution(nullptr, width, height);
		UI::UiSize::set(size);
		runTimers();
	}

	/** A mill with NXT running: every feature on, mist and the machine's power on, two probe results and three tools */
	static json mill()
	{
		const json axis = {{"homed", true}, {"workplaceOffsets", json::array({0, 0, 0, 0, 0, 0, 0, 0, 0})}};
		json axes = json::array({axis, axis, axis});
		axes[0]["letter"] = "X";
		axes[1]["letter"] = "Y";
		axes[2]["letter"] = "Z";
		json results = json::array();
		for (int i = 0; i < 9; i++)
		{
			results.push_back(nullptr);
		}
		results[0] = {-132.4567, -88.25, 0.0, 0.0, 0.0};
		results[0].erase(4);
		results[2] = {-210.5, -45.125, -61.337, 1.25};
		json global;
		global["nxtVersion"] = "0.7.0";
		global["nxtLoaded"] = true;
		global["nxtError"] = nullptr;
		global["nxtConfigPending"] = false;
		global["nxtFeatureTouchProbe"] = true;
		global["nxtFeatureToolSetter"] = true;
		global["nxtFeatureCoolantControl"] = true;
		global["nxtFeatureMachinePower"] = true;
		global["nxtProbeToolID"] = 49;
		global["nxtSpindleID"] = 0;
		global["nxtCoolantAirID"] = 0;
		global["nxtCoolantMistID"] = 1;
		global["nxtCoolantFloodID"] = nullptr;
		global["nxtCoolantMistRequested"] = true;
		global["nxtCoolantFloodRequested"] = false;
		global["nxtRelayID"] = 2;
		global["nxtEstopInput"] = 0;
		global["nxtEstopPressed"] = 1;
		global["nxtTouchProbeID"] = 0;
		global["nxtToolSetterID"] = 1;
		global["nxtWPDeg"] = {nullptr, 1.25, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
		global["nxtProbePointStep"] = 0;
		global["nxtProbeResults"] = results;
		global["nxtFeatMaint"] = true;
		global["nxtAxisTravel"] = {1250400.5, 820000.0, 310000.0, 0.0};
		global["nxtAxisServiceAt"] = {1000000.0, 1000000.0, 0.0, 0.0};
		global["nxtCoolantRuntime"] = 7320;
		global["nxtCoolantServiceAt"] = 36000;
		// Tool T's table row: radius, deflection, flutes, flute length, tool changer, toolsetter
		json table = json::array();
		json tools = json::array();
		for (int i = 0; i < 50; i++)
		{
			table.push_back(nullptr);
			tools.push_back(nullptr);
		}
		const auto tool = [&table, &tools](int number, const char* name, double length, json row)
		{
			tools[number] = {{"name", name}, {"spindle", 0}, {"offsets", json::array({0, 0, length})}};
			table[number] = std::move(row);
		};
		tool(1, "6mm flat end mill", -52.3, {3.0, {0.0, 0.0}, 2, 12.0, 1, 1});
		tool(3, "10mm flat end mill", -61.25, {5.0, {0.0, 0.0}, -1, -1.0, 1, 1});
		tool(49, "Touch Probe", -80.0, {1.0, {0.0, 0.0}, -1, -1.0, 1, 1});
		global["nxtTT"] = table;
		global["nxtTTLocked"] = false;
		global["nxtFeatureRgbLight"] = true;
		global["nxtFeatIdleActions"] = true;
		json model;
		model["global"] = global;
		model["tools"] = tools;
		model["move"] = {{"axes", axes}, {"workplaceNumber", 1}};
		const auto probe = [](int value) { return json{{"threshold", 500}, {"value", json::array({value})}}; };
		model["sensors"] = {{"gpIn", json::array({json{{"value", 0}}})}, {"probes", {probe(0), probe(1000)}}};
		model["spindles"] = json::array({json{{"active", 12000}, {"current", 12000}, {"min", 6000}, {"max", 24000}}});
		model["state"] = {{"status", "idle"},
						  {"currentTool", 3},
						  {"machineMode", "CNC"},
						  {"atxPowerPort", nullptr},
						  {"gpOut", json::array({json{{"pwm", 0}}, json{{"pwm", 0}}, json{{"pwm", 1}}})}};
		return model;
	}

	/** Show `model` */
	static void show(const json& model)
	{
		const json reply = {{"key", ""}, {"flags", "d99f"}, {"result", model}};
		ASSERT_TRUE(load_model_data(reply.dump() + "\n"));
		deliverModelEvents();
		runTimers();
	}

	/** Connect to a mill with the object model `model`, and place the widget `name` */
	void place(const char* name, const json& model)
	{
		m_printer = &connectScriptedPrinter();
		show(model);
		m_widget = static_cast<lv_obj_t*>(lv_xml_create(lv_screen_active(), name, nullptr));
		ASSERT_NE(m_widget, nullptr) << name;
		lv_obj_set_size(m_widget, 600, 500);
		runTimers();
	}

	/** The part called `name` of the widget placed */
	lv_obj_t* part(const char* name) const { return lv_obj_find_by_name(m_widget, name); }

	/** Whether the button called `name` can be used */
	bool usable(const char* name) const
	{
		lv_obj_t* button = part(name);
		EXPECT_NE(button, nullptr) << name;
		return button != nullptr && !lv_obj_has_state(button, LV_STATE_DISABLED);
	}

	/** Whether the button called `name` is marked */
	bool marked(const char* name) const { return lv_obj_has_state(part(name), LV_STATE_CHECKED); }

	/** Whether the part called `name` shows */
	bool shown(const char* name) const { return lv_obj_is_visible(part(name)); }

	/** What a tap on the button called `name`, in `row` if given, sends */
	bool tapSends(const char* name, std::string_view gcode, const char* row = nullptr) const
	{
		lv_obj_t* button = lv_obj_find_by_name(row == nullptr ? m_widget : part(row), name);
		if (button == nullptr || lv_obj_has_state(button, LV_STATE_DISABLED))
		{
			return false;
		}
		lv_obj_send_event(button, LV_EVENT_CLICKED, nullptr);
		return m_printer->answer(gcode, "{}");
	}

	ScriptedPrinter* m_printer = nullptr; // The mill
	lv_obj_t* m_widget = nullptr;		  // The widget place() made
};

TEST_F(TestPluginNxt, ItsPagesLoadWithEveryWidgetInBothShapes)
{
	for (const auto& issue : UI::Xml::getIssues())
	{
		ADD_FAILURE() << issue.file << ": " << issue.message;
	}
	for (const UI::Xml::Orientation orientation : {UI::Xml::Orientation::Landscape, UI::Xml::Orientation::Portrait})
	{
		UI::Xml::Layouts::setOrientation(orientation);
		for (const auto& [name, count] : {std::pair{"nxt", 4U},
										  std::pair{"nxt_results", 2U},
										  std::pair{"nxt_tools", 1U},
										  std::pair{"nxt_setup", 1U}})
		{
			const UI::Xml::Layout* page = UI::Xml::Layouts::find(name);
			ASSERT_NE(page, nullptr) << name;
			EXPECT_EQ(page->orientation, orientation) << name;
			EXPECT_EQ(page->items.size(), count) << name;
			for (const auto& item : page->items)
			{
				EXPECT_NE(UI::Xml::WidgetCatalogue::find(item.widget), nullptr) << name << ": " << item.widget;
				EXPECT_LE(item.x + item.w, page->width) << name << ": " << item.widget;
				EXPECT_LE(item.y + item.h, page->height) << name << ": " << item.widget;
			}
		}
	}
	UI::Xml::Layouts::setOrientation(UI::Xml::Orientation::Landscape);
}

TEST_F(TestPluginNxt, EveryMacroItsButtonsRunIsInThePlugin)
{
	const std::regex run(R"(0:/macros/nxt/([a-z-]+\.g))");
	std::set<std::string> macros{"use-result.g", "clear-result.g"}; // nxt_result_button.xml is given their names
	for (const auto& file : fs::directory_iterator("examples/plugins/nxt/components"))
	{
		std::ifstream in(file.path());
		const std::string xml{std::istreambuf_iterator<char>(in), {}};
		for (std::sregex_iterator it(xml.begin(), xml.end(), run), end; it != end; ++it)
		{
			macros.insert((*it)[1]);
		}
	}
	std::set<std::string> files;
	for (const auto& file : fs::directory_iterator("examples/plugins/nxt/macros"))
	{
		files.insert(file.path().filename().string());
	}
	EXPECT_EQ(macros, files);
}

TEST_F(TestPluginNxt, EachProbingButtonSendsItsGuidedCycle)
{
	place("nxt_probe", mill());
	EXPECT_TRUE(tapSends("fetch", R"(M98 P"0:/macros/nxt/fetch-probe.g")"));
	for (const auto& [name, gcode] : {std::pair{"bore", "G6500.1"},
									  std::pair{"boss", "G6501.1"},
									  std::pair{"pocket", "G6502.1"},
									  std::pair{"block", "G6503.1"},
									  std::pair{"web", "G6504.1"},
									  std::pair{"slot", "G6505.1"},
									  std::pair{"corner", "G6508.1"},
									  std::pair{"surface", "G6510.1"},
									  std::pair{"vise", "G6520.1"}})
	{
		// NXT counts a cycle's points up from where the last one ended, unless it is told to start again
		EXPECT_TRUE(tapSends(name, "M5012")) << name;
		EXPECT_TRUE(m_printer->answer(gcode, "{}")) << name;
	}
	for (const auto& [name, macro] : {std::pair{"edge", "probe-edge"}, std::pair{"inside", "probe-inside-corner"}})
	{
		EXPECT_TRUE(tapSends(name, "M5012")) << name;
		EXPECT_TRUE(m_printer->answer(fmt::format(R"(M98 P"0:/macros/nxt/{:s}.g")", macro), "{}")) << name;
	}
}

TEST_F(TestPluginNxt, NoProbingButtonCoversAnother)
{
	place("nxt_probe", mill());
	std::set<std::pair<int32_t, int32_t>> corners;
	for (const char* name : {"fetch",
							 "bore",
							 "boss",
							 "pocket",
							 "block",
							 "web",
							 "slot",
							 "corner",
							 "inside",
							 "edge",
							 "surface",
							 "vise",
							 "results"})
	{
		ASSERT_NE(part(name), nullptr) << name;
		lv_area_t area;
		lv_obj_get_coords(part(name), &area);
		EXPECT_TRUE(corners.emplace(area.x1, area.y1).second) << name;
	}
}

TEST_F(TestPluginNxt, ThePointOnlyShowsWhileACycleRuns)
{
	place("nxt_probe", mill());
	EXPECT_FALSE(shown("point"));
	show({{"state", {{"status", "busy"}}}, {"global", {{"nxtProbePointStep", 3}}}});
	EXPECT_TRUE(shown("point"));
	EXPECT_STREQ(lv_label_get_text(part("point")), "Point 3");
	show({{"state", {{"status", "idle"}}}});
	EXPECT_FALSE(shown("point")) << "NXT leaves the count as it was";
}

TEST_F(TestPluginNxt, TheProbeAndToolsetterSayWhetherTheyAreTriggered)
{
	place("nxt_probe", mill());
	const auto says = [this](const char* sensor, const char* state)
	{ return lv_obj_is_visible(lv_obj_find_by_name(part(sensor), state)); };
	EXPECT_TRUE(says("touch", "ready"));
	EXPECT_FALSE(says("touch", "triggered"));
	EXPECT_FALSE(says("setter", "ready"));
	EXPECT_TRUE(says("setter", "triggered"));

	show({{"global", {{"nxtFeatureTouchProbe", false}, {"nxtToolSetterID", nullptr}}}});
	EXPECT_FALSE(shown("touch"));
	EXPECT_FALSE(shown("setter"));
}

TEST_F(TestPluginNxt, NothingCanBeSentUnlessNxtIsReadyAndThePrinterFree)
{
	place("nxt_machine", mill());
	EXPECT_TRUE(usable("park"));

	// A command sent while a cycle runs would wait and run after it; stopping something may
	show({{"state", {{"status", "busy"}}}});
	EXPECT_FALSE(usable("park"));
	EXPECT_FALSE(usable("spindle_start"));
	EXPECT_TRUE(usable("spindle_stop"));
	EXPECT_TRUE(usable("coolant_off"));
	EXPECT_TRUE(usable("power_off"));

	// A job, running or paused
	for (const char* status : {"processing", "paused"})
	{
		show({{"state", {{"status", status}}}});
		EXPECT_FALSE(usable("park")) << status;
		EXPECT_FALSE(usable("spindle_stop")) << status;
	}

	show({{"state", {{"status", "idle"}}}});
	EXPECT_TRUE(usable("park"));
	show({{"global", {{"nxtLoaded", false}}}});
	EXPECT_FALSE(usable("park"));
	EXPECT_FALSE(usable("spindle_stop"));
}

TEST_F(TestPluginNxt, WithoutNxtItSaysSoAndNothingCanBeSent)
{
	json model = mill();
	model["global"] = json::object();
	place("nxt_status", model);
	EXPECT_TRUE(shown("missing"));
	EXPECT_FALSE(shown("version"));
	EXPECT_FALSE(shown("ready"));
	EXPECT_FALSE(shown("facts"));
	for (const char* name :
		 {"nxt_probe", "nxt_offsets", "nxt_machine", "nxt_results", "nxt_service", "nxt_tools", "nxt_setup"})
	{
		auto* widget = static_cast<lv_obj_t*>(lv_xml_create(lv_screen_active(), name, nullptr));
		runTimers();
		lv_obj_tree_walk(
			widget,
			[](lv_obj_t* obj, void* name)
			{
				const char* named = lv_obj_get_name(obj);
				const std::string_view button = named == nullptr ? "" : named;
				// The buttons that only open a page can always be used, and so can the one that restarts the Duet
				if (lv_obj_has_class(obj, &lv_button_class) && button != "results" && button != "tools" &&
					button != "setup" && std::string_view(lv_obj_get_name(lv_obj_get_parent(obj))) != "restart")
				{
					EXPECT_TRUE(lv_obj_has_state(obj, LV_STATE_DISABLED))
						<< static_cast<const char*>(name) << ": " << button;
				}
				return LV_OBJ_TREE_WALK_NEXT;
			},
			const_cast<char*>(name));
	}
}

TEST_F(TestPluginNxt, TheTopLineSaysWhatNxtIsDoing)
{
	place("nxt_status", mill());
	EXPECT_STREQ(lv_label_get_text(part("version")), "NXT 0.7.0");
	EXPECT_TRUE(shown("ready"));
	EXPECT_STREQ(lv_label_get_text(part("tool")), "T3");
	EXPECT_FALSE(shown("offset_1"));
	EXPECT_TRUE(shown("offset_2"));
	EXPECT_STREQ(lv_label_get_text(part("spindle")), "12000 rpm");

	show({{"state", {{"currentTool", -1}}}, {"global", {{"nxtConfigPending", true}}}});
	EXPECT_FALSE(shown("tool"));
	EXPECT_TRUE(shown("no_tool"));
	EXPECT_TRUE(shown("pending"));
	EXPECT_FALSE(shown("ready"));

	// NXT also starts like this while its probe has no datum, and its message says what to do
	show({{"global", {{"nxtError", "Run datum setup"}}}});
	EXPECT_FALSE(shown("pending"));
	EXPECT_TRUE(shown("error"));
	EXPECT_STREQ(lv_label_get_text(part("error")), "Run datum setup");
	EXPECT_FALSE(shown("facts")) << "the message needs the room";
	show({{"global", {{"nxtError", nullptr}}}});

	show({{"global", {{"nxtLoaded", false}}}});
	EXPECT_TRUE(shown("failed"));
	show({{"global", {{"nxtError", "No spindle"}}}});
	EXPECT_FALSE(shown("failed"));
	EXPECT_TRUE(shown("error"));
	EXPECT_STREQ(lv_label_get_text(part("error")), "No spindle");
}

TEST_F(TestPluginNxt, TheWorkOffsetInUseIsMarkedAndAnotherCanBeChosen)
{
	place("nxt_offsets", mill());
	EXPECT_FALSE(marked("offset_1"));
	EXPECT_TRUE(marked("offset_2"));
	EXPECT_TRUE(tapSends("offset_9", R"(M98 P"0:/macros/nxt/select-offset.g" W9)"));
	EXPECT_TRUE(tapSends("zero", R"(M98 P"nxt-workzero.g")"));
	EXPECT_TRUE(tapSends("clear", R"(M98 P"0:/macros/nxt/clear-offset.g")"));
	EXPECT_TRUE(shown("rotation"));
	EXPECT_STREQ(lv_label_get_text(part("rotation")), "Rotation 1.25°");
	show({{"move", {{"workplaceNumber", 0}}}});
	EXPECT_FALSE(shown("rotation")) << "none was probed";
}

TEST_F(TestPluginNxt, MachineButtonsFollowNxtsFeaturesAndShowWhatIsOn)
{
	place("nxt_machine", mill());
	EXPECT_FALSE(marked("air"));
	EXPECT_TRUE(marked("mist"));
	EXPECT_FALSE(usable("flood")) << "it has no output";
	EXPECT_TRUE(marked("power_on"));
	EXPECT_FALSE(shown("estop"));
	EXPECT_TRUE(tapSends("park", "G27"));
	EXPECT_TRUE(tapSends("measure", "G37"));
	EXPECT_TRUE(tapSends("spindle_start", R"(M98 P"0:/macros/nxt/start-spindle.g")"));
	EXPECT_TRUE(tapSends("spindle_stop", "M5.9"));
	EXPECT_TRUE(tapSends("air", "M7.1"));
	EXPECT_TRUE(tapSends("mist", "M7"));
	EXPECT_TRUE(tapSends("coolant_off", "M9"));
	EXPECT_TRUE(tapSends("power_on", "M80.9"));
	EXPECT_TRUE(tapSends("power_off", "M81.9"));

	// The firmware's own power control is used before the relay, where there is one
	show({{"state", {{"atxPowerPort", "pson"}, {"atxPower", false}}}});
	EXPECT_FALSE(marked("power_on"));
	show({{"state", {{"atxPower", true}}}, {"sensors", {{"gpIn", json::array({json{{"value", 1}}})}}}});
	EXPECT_TRUE(marked("power_on"));
	EXPECT_TRUE(shown("estop"));

	show({{"global",
		   {{"nxtFeatureCoolantControl", false}, {"nxtFeatureMachinePower", false}, {"nxtFeatureToolSetter", false}}}});
	for (const char* name : {"measure", "air", "mist", "coolant_off", "power_on", "power_off"})
	{
		EXPECT_FALSE(usable(name)) << name;
	}
}

TEST_F(TestPluginNxt, ProbeResultsShowWhatWasMeasuredAndCanBeUsed)
{
	place("nxt_results", mill());
	const auto value = [this](const char* row, const char* axis)
	{
		lv_obj_t* cell = lv_obj_find_by_name(part(row), axis);
		lv_obj_t* label = lv_obj_find_by_name(cell, "value");
		return std::string(lv_obj_is_visible(label) ? lv_label_get_text(label) : "-");
	};
	EXPECT_EQ(value("result_1", "x"), "-132.457");
	EXPECT_EQ(value("result_1", "y"), "-88.250");
	EXPECT_EQ(value("result_1", "z"), "-") << "not measured";
	EXPECT_EQ(value("result_3", "z"), "-61.337");
	EXPECT_EQ(value("result_3", "rotation"), "1.25°");
	EXPECT_TRUE(lv_obj_is_visible(lv_obj_find_by_name(part("result_2"), "empty")));
	EXPECT_FALSE(tapSends("use", "M98", "result_2"));
	EXPECT_TRUE(tapSends("use", R"(M98 P"0:/macros/nxt/use-result.g" S2)", "result_3"));
	EXPECT_TRUE(tapSends("clear", R"(M98 P"0:/macros/nxt/clear-result.g" S0)", "result_1"));
	EXPECT_TRUE(tapSends("average", R"(M98 P"0:/macros/nxt/average-results.g")"));
	EXPECT_TRUE(tapSends("clear_all", R"(M98 P"0:/macros/nxt/clear-result.g")"));
}

TEST_F(TestPluginNxt, ServiceSaysWhatIsDueAndCanBeMarkedDone)
{
	place("nxt_service", mill());
	lv_obj_t* axes = part("axes");
	const auto in = [axes](int row, const char* name)
	{ return lv_obj_find_by_name(lv_obj_get_child(axes, row), name); };
	ASSERT_EQ(lv_obj_get_child_count(axes), 3U);
	EXPECT_STREQ(lv_label_get_text(in(0, "used")), "1250 m");
	EXPECT_STREQ(lv_label_get_text(in(0, "limit")), "of 1000 m");
	EXPECT_TRUE(lv_obj_is_visible(in(0, "due")));
	EXPECT_FALSE(lv_obj_is_visible(in(1, "due")));
	EXPECT_FALSE(lv_obj_is_visible(in(2, "limit"))) << "no limit is set";
	EXPECT_FALSE(lv_obj_is_visible(in(2, "due")));
	lv_obj_send_event(in(1, "done"), LV_EVENT_CLICKED, nullptr);
	EXPECT_TRUE(m_printer->answer(R"(M98 P"0:/macros/nxt/service-done.g" A1)", "{}"));
	EXPECT_TRUE(tapSends("done", R"(M98 P"0:/macros/nxt/service-done.g" C1)", "coolant"));
}

TEST_F(TestPluginNxt, TheMachineOpensTheToolsAndSetupPagesEvenBeforeNxtIsReady)
{
	json model = mill();
	model["global"]["nxtLoaded"] = false;
	place("nxt_machine", model);
	EXPECT_TRUE(usable("tools"));
	EXPECT_TRUE(usable("setup"));
	EXPECT_FALSE(usable("face_stock"));
	show({{"global", {{"nxtLoaded", true}}}});
	EXPECT_TRUE(tapSends("face_stock", R"(M98 P"0:/macros/nxt/face-stock.g")"));
	show({{"state", {{"currentTool", 49}}}});
	EXPECT_FALSE(usable("face_stock")) << "the probe can't cut";
	show({{"state", {{"currentTool", -1}}}});
	EXPECT_FALSE(usable("face_stock")) << "nothing is loaded";
}

TEST_F(TestPluginNxt, TheToolsListShowsEachToolAndWhatCanBeDoneWithIt)
{
	place("nxt_tools", mill());
	lv_obj_t* list = part("tools");
	const auto row = [list](int number) { return lv_obj_get_child(list, number); };
	const auto in = [&row](int number, const char* name) { return lv_obj_find_by_name(row(number), name); };
	ASSERT_EQ(lv_obj_get_child_count(list), 50U);
	EXPECT_FALSE(lv_obj_is_visible(row(0))) << "there is no T0";
	EXPECT_TRUE(lv_obj_is_visible(row(1)));
	EXPECT_STREQ(lv_label_get_text(in(1, "number")), "T1");
	EXPECT_STREQ(lv_label_get_text(in(1, "tool_name")), "6mm flat end mill");
	EXPECT_STREQ(lv_label_get_text(in(1, "radius")), "Radius 3.000 mm");
	EXPECT_STREQ(lv_label_get_text(in(1, "flutes")), "2 flutes");
	EXPECT_STREQ(lv_label_get_text(in(1, "length")), "Length -52.300 mm");
	EXPECT_FALSE(lv_obj_is_visible(in(3, "flutes"))) << "not set";
	EXPECT_FALSE(lv_obj_is_visible(in(1, "loaded")));
	EXPECT_TRUE(lv_obj_is_visible(in(3, "loaded")));
	EXPECT_TRUE(lv_obj_is_visible(in(49, "probe")));
	EXPECT_FALSE(lv_obj_is_visible(in(49, "edit")));
	EXPECT_FALSE(lv_obj_is_visible(in(49, "delete")));
	EXPECT_FALSE(shown("empty"));
	EXPECT_FALSE(shown("locked"));

	const auto tap = [this, &in](int number, const char* name, std::string_view gcode)
	{
		lv_obj_t* button = in(number, name);
		if (lv_obj_has_state(button, LV_STATE_DISABLED))
		{
			return false;
		}
		lv_obj_send_event(button, LV_EVENT_CLICKED, nullptr);
		return m_printer->answer(gcode, "{}");
	};
	EXPECT_TRUE(tap(1, "edit", R"(M98 P"0:/macros/nxt/tool-edit.g" P1)"));
	EXPECT_TRUE(tap(1, "delete", R"(M98 P"0:/macros/nxt/tool-delete.g" P1)"));
	EXPECT_FALSE(tap(3, "delete", "M98")) << "it is loaded";
	EXPECT_TRUE(tapSends("add", R"(M98 P"0:/macros/nxt/tool-edit.g")"));
	EXPECT_TRUE(tapSends("lock", R"(M98 P"0:/macros/nxt/tools-lock.g")"));

	show({{"global", {{"nxtTTLocked", true}}}});
	EXPECT_TRUE(shown("locked"));
	EXPECT_FALSE(shown("lock"));
	EXPECT_FALSE(usable("add"));
	EXPECT_FALSE(tap(1, "edit", "M98"));
	EXPECT_FALSE(tap(1, "delete", "M98"));
	EXPECT_TRUE(tapSends("unlock", R"(M98 P"0:/macros/nxt/tools-lock.g")"));
}

TEST_F(TestPluginNxt, AnEmptyToolTableSaysSo)
{
	json model = mill();
	for (const int number : {1, 3})
	{
		model["global"]["nxtTT"][number] = nullptr;
		model["tools"][number] = nullptr;
	}
	place("nxt_tools", model);
	EXPECT_TRUE(shown("empty")) << "the probe's tool doesn't count";
}

TEST_F(TestPluginNxt, ADeletedToolIsNotListed)
{
	// M4001 leaves RRF's tool behind, renamed, with no spindle and no table row
	json model = mill();
	model["global"]["nxtTT"][1] = nullptr;
	model["tools"][1] = {{"name", "Unknown Tool"}, {"spindle", -1}, {"offsets", json::array({0, 0, 0})}};
	place("nxt_tools", model);
	EXPECT_FALSE(lv_obj_is_visible(lv_obj_get_child(part("tools"), 1)));
}

TEST_F(TestPluginNxt, SetupButtonsSendWhatTheySayAndFollowNxtsFeatures)
{
	place("nxt_setup", mill());
	const std::pair<const char*, const char*> buttons[] = {{"datum", "M5016"},
														   {"check_probe", R"(M98 P"0:/macros/nxt/check-probe.g" B0)"},
														   {"check_setter", R"(M98 P"0:/macros/nxt/check-probe.g" B1)"},
														   {"light", R"(M98 P"0:/macros/nxt/light.g")"},
														   {"idle", R"(M98 P"0:/macros/nxt/idle-actions.g")"},
														   {"prepare", R"(M98 P"0:/macros/nxt/update.g")"},
														   {"finish", R"(M98 P"0:/macros/nxt/update.g" S1)"},
														   {"restart", R"(M98 P"0:/macros/nxt/restart.g")"}};
	for (const auto& [name, gcode] : buttons)
	{
		EXPECT_TRUE(tapSends("button", gcode, name)) << name;
	}

	const auto off = [this](const char* name)
	{ return lv_obj_has_state(lv_obj_find_by_name(part(name), "button"), LV_STATE_DISABLED); };
	show({{"global", {{"nxtFeatureToolSetter", false}, {"nxtFeatureRgbLight", false}}}});
	EXPECT_TRUE(off("datum"));
	EXPECT_FALSE(off("check_probe"));
	EXPECT_TRUE(off("check_setter"));
	EXPECT_TRUE(off("light"));
	show({{"global", {{"nxtFeatureTouchProbe", false}}}});
	EXPECT_TRUE(off("check_probe"));
	show({{"state", {{"status", "processing"}}}});
	EXPECT_TRUE(off("restart"));
	EXPECT_TRUE(off("prepare"));
}

TEST_F(TestPluginNxt, TheDuetCanBeRestartedWhenNxtHasntStarted)
{
	json model = mill();
	model["global"] = json::object();
	place("nxt_setup", model);
	EXPECT_TRUE(tapSends("button", R"(M98 P"0:/macros/nxt/restart.g")", "restart"));
	EXPECT_TRUE(lv_obj_has_state(lv_obj_find_by_name(part("prepare"), "button"), LV_STATE_DISABLED));
	show({{"state", {{"status", "processing"}}}});
	EXPECT_TRUE(lv_obj_has_state(lv_obj_find_by_name(part("restart"), "button"), LV_STATE_DISABLED));
}

TEST_F(TestPluginNxt, AServiceLimitCanBeSet)
{
	place("nxt_service", mill());
	lv_obj_t* axis = lv_obj_get_child(part("axes"), 1);
	lv_obj_send_event(lv_obj_find_by_name(axis, "limit_set"), LV_EVENT_CLICKED, nullptr);
	EXPECT_TRUE(m_printer->answer(R"(M98 P"0:/macros/nxt/service-limit.g" A1)", "{}"));
	EXPECT_TRUE(tapSends("limit_set", R"(M98 P"0:/macros/nxt/service-limit.g" C1)", "coolant"));
}

// RepRapFirmware refuses a line of 200 characters or more, and a string whose quotes don't pair up
TEST_F(TestPluginNxt, ItsMacrosHaveNoLineTooLongOrQuoteUnpaired)
{
	for (const auto& file : fs::directory_iterator("examples/plugins/nxt/macros"))
	{
		std::ifstream in(file.path());
		std::string line;
		for (int number = 1; std::getline(in, line); number++)
		{
			SCOPED_TRACE(fmt::format("{:s}:{:d}", file.path().filename().string(), number));
			EXPECT_LT(line.size(), 200U);
			if (line.find_first_not_of(" ") == std::string::npos || line[line.find_first_not_of(" ")] == ';')
			{
				continue;
			}
			EXPECT_EQ(std::count(line.begin(), line.end(), '"') % 2, 0);
			EXPECT_EQ(std::count(line.begin(), line.end(), '\'') % 2, 0);
			EXPECT_EQ(std::count(line.begin(), line.end(), '{'), std::count(line.begin(), line.end(), '}'));
		}
	}
}

TEST_F(TestPluginNxt, PicturesOfItsPagesInBothShapesAndSizes)
{
	connectScriptedPrinter(); // Before there is a screen to say so over the page
	show(mill());
	const auto home = std::make_unique<UI::Xml::XmlView>("home", lv_screen_active(), "home");
	home->show();
	struct Screen
	{
		const char* name; // Its pictures'
		int32_t width;	  // Its resolution
		int32_t height;	  // Its resolution
		const char* size; // The UI size
	};
	for (const Screen& s : {Screen{"landscape", 1024, 600, "standard"},
							Screen{"portrait", 600, 1024, "standard"},
							Screen{"large_landscape", 1024, 600, "large"},
							Screen{"large_portrait", 600, 1024, "large"}})
	{
		SCOPED_TRACE(s.name);
		turn(s.width, s.height, s.size);
		for (const char* page : {"nxt", "nxt_results", "nxt_tools", "nxt_setup"})
		{
			UI::openScreen(std::string_view(page));
			runTimers();
			EXPECT_EQUAL_PICTURE(fmt::format("plugins/{:s}_{:s}.png", page, s.name).c_str());
		}
	}
}
