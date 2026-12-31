/*
 * test_customise.cpp
 *
 * The customisable screen: <ds_layout> showing a slot's layout and following its changes. The widget pool and layout
 * files themselves are tested in test_layouts.cpp.
 */

#include "ObjectModel/Tree/Json.h"
#include "ObjectModel/Tree/Patch.h"
#include "ObjectModel/Tree/Tree.h"
#include "UI/Core/Model.h"
#include "UI/Core/Navigation.h"
#include "UI/Styles/Font.h"
#include "UI/Styles/UiSize.h"
#include "UI/Widgets/Layout/DsFit.h"
#include "UI/Widgets/Layout/DsLayout.h"
#include "UI/Xml/Layout/LayoutEditor.h"
#include "UI/Xml/Layout/LayoutStore.h"
#include "UI/Xml/Layout/WidgetCatalogue.h"
#include "UI/Xml/Om/OmBindings.h"
#include "UI/Xml/Runtime/Services.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include "UI/Xml/View/Actions.h"
#include "UI/Xml/View/XmlView.h"
#include "i18n/i18n.h"
#include "test_utils/Dialogs.h"
#include "test_utils/Touch.h"
#include "test_utils/UiTestSuite.h"
#include <array>
#include <filesystem>
#include <fmt/format.h>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <unistd.h>

namespace fs = std::filesystem;
using TestTouch::drag;
using TestTouch::middleOf;
using TestTouch::read;
using TestTouch::tap;
namespace Layouts = UI::Xml::Layouts;
using UI::Xml::Layout;

namespace
{
	void writeFile(const fs::path& path, std::string_view text)
	{
		fs::create_directories(path.parent_path());
		std::ofstream(path) << text;
	}

	/* A bundle with a `test` slot: a label widget whose text is a setting, and a free layout of two labels */
	constexpr std::string_view MANIFEST = R"({"id": "test", "ui_api": "1.0", "components": ["*.xml"],
		"widgets": ["widgets/*.json"], "layouts": ["*.layout.json"], "themes": ["themes/*.xml"]})";

	constexpr std::string_view LABEL = R"(
		<component>
			<api><prop name="text" type="string"/></api>
			<view extends="lv_label" text="$text"/>
		</component>)";

	constexpr std::string_view LABEL_WIDGET =
		R"({"component": "test_label", "slots": ["test"], "settings": [{"name": "text", "kind": "text", "default": "Hi"}]})";

	/* A widget showing its shape: `upright` while it is portrait */
	constexpr std::string_view SIZED = R"(
		<component>
			<view extends="lv_obj">
				<lv_obj name="upright"><bind_flag_if cond="size.portrait" flag="hidden" invert="true"/></lv_obj>
			</view>
		</component>)";

	constexpr std::string_view SIZED_WIDGET = R"({"component": "test_sized", "slots": ["test"]})";

	constexpr std::string_view LAYOUT = R"({"format": 1, "slot": "test", "kind": "free", "width": 400, "height": 200,
		"items": [{"id": "a", "widget": "label", "x": 0, "y": 0, "w": 200, "h": 100},
				  {"id": "b", "widget": "label", "x": 200, "y": 100, "w": 200, "h": 100, "settings": {"text": "Bye"}}]})";

	constexpr std::string_view SCREEN = R"(
		<component>
			<view extends="lv_obj" width="100%" height="100%" style_pad_all="0">
				<ds_layout name="layout" slot="test" width="400" height="200" style_pad_all="0" style_pad_gap="0"/>
			</view>
		</component>)";
} // namespace

class TestCustomise : public UiTestSuite
{
  protected:
	TestCustomise()
	{
		m_userDir = fs::temp_directory_path() / fmt::format("duetscreen-customise-{:d}", getpid());
		fs::remove_all(m_userDir);
		writeFile(m_userDir / "test/manifest.json", MANIFEST);
		writeFile(m_userDir / "test/test_label.xml", LABEL);
		writeFile(m_userDir / "test/test_screen.xml", SCREEN);
		writeFile(m_userDir / "test/widgets/label.json", LABEL_WIDGET);
		writeFile(m_userDir / "test/test_sized.xml", SIZED);
		writeFile(m_userDir / "test/widgets/sized.json", SIZED_WIDGET);
		writeFile(m_userDir / "test/test.layout.json", LAYOUT);
		m_view.reset();
		UI::Xml::deinit();
		UI::Xml::init(UI::Xml::Paths{.builtin = "assets/ui", .user = m_userDir});
		EXPECT_TRUE(UI::Xml::getIssues().empty());
		m_view = std::make_unique<UI::Xml::XmlView>("screen", screen, "test_screen");
		m_view->show();
		lv_obj_update_layout(m_view->getRootPtr());
	}

	~TestCustomise() override
	{
		m_view.reset();
		fs::remove_all(m_userDir);
	}

	/** The ds_layout widget */
	lv_obj_t* layout() const { return lv_obj_find_by_name(m_view->getRootPtr(), "layout"); }

	/** The widget placed as item `id` */
	lv_obj_t* item(const char* id) const { return lv_obj_find_by_name(layout(), id); }

	/** Whether the child `name` of `widget` is shown */
	static bool shown(lv_obj_t* widget, const char* name)
	{
		lv_obj_t* child = lv_obj_find_by_name(widget, name);
		EXPECT_NE(child, nullptr) << name;
		return child != nullptr && !lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN);
	}

	/** The text of the label placed as item `id` */
	std::string text(const char* id) const { return lv_label_get_text(item(id)); }

	/** The printer reports its `state` object as `result` */
	static void reportState(std::string_view result)
	{
		auto reply = OM::parseJson(fmt::format(R"({{"key":"state","flags":"v","result":{:s}}})", result));
		ASSERT_TRUE(reply);
		{
			MODEL_LOCK();
			auto patch = OM::Patch::fromReply(*reply);
			ASSERT_TRUE(patch);
			OM::Tree::get().apply(*patch);
		}
		// The screen's event loop, which isn't running here, would do this
		UI::Xml::OmBindings::current()->flush();
		runTimers();
	}

	/** Give item "a" a rule: `then` while the printer's status is `status` */
	static void giveRule(const char* status, const char* then)
	{
		Layout layout = *Layouts::find("test");
		layout.find("a")->rules = {{.value = "state.status", .test = "eq", .to = status, .then = then}};
		save(layout);
	}

	/** The box item "a" is placed in */
	lv_obj_t* box() const { return lv_obj_get_parent(item("a")); }

	/** Save `layout` as the user's own */
	static void save(const Layout& layout)
	{
		std::string error;
		EXPECT_TRUE(Layouts::save(layout, error)) << error;
	}

	fs::path m_userDir;
	std::unique_ptr<UI::Xml::XmlView> m_view;
};

TEST_F(TestCustomise, LayoutShowsItsWidgetsWithTheirSettings)
{
	ASSERT_EQ(lv_obj_get_child_count(layout()), 2u);
	EXPECT_EQ(text("a"), "Hi"); // The setting's default
	EXPECT_EQ(text("b"), "Bye");

	// At its rectangle, in pixels
	lv_area_t area;
	lv_obj_get_coords(item("b"), &area);
	lv_area_t parent;
	lv_obj_get_coords(layout(), &parent);
	EXPECT_EQ(area.x1 - parent.x1, 200);
	EXPECT_EQ(area.y1 - parent.y1, 100);
	EXPECT_EQ(lv_area_get_width(&area), 200);
	EXPECT_EQ(lv_area_get_height(&area), 100);
}

TEST_F(TestCustomise, LayoutRebuildsOnlyWhatChanged)
{
	// Built again is told by deletion, not by address: a new widget can be given the old one's memory
	const auto watchDeleted = [](lv_obj_t* obj, bool& deleted)
	{
		lv_obj_add_event_cb(
			obj,
			[](lv_event_t* e) { *static_cast<bool*>(lv_event_get_user_data(e)) = true; },
			LV_EVENT_DELETE,
			&deleted);
	};
	lv_obj_t* a = item("a");
	bool aDeleted = false;
	watchDeleted(a, aDeleted);
	bool bDeleted = false;
	watchDeleted(item("b"), bDeleted);

	Layout changed = *Layouts::find("test");
	changed.items[0].x = 200; // Above b
	changed.items[1].settings["text"] = "Again";
	save(changed);
	lv_obj_update_layout(layout());

	EXPECT_FALSE(aDeleted); // Moved, so kept
	EXPECT_EQ(item("a"), a);
	EXPECT_TRUE(bDeleted); // Its settings changed, so built again
	EXPECT_EQ(text("b"), "Again");
	lv_area_t area;
	lv_obj_get_coords(item("a"), &area);
	lv_area_t parent;
	lv_obj_get_coords(layout(), &parent);
	EXPECT_EQ(area.x1 - parent.x1, 200);

	changed.items.erase(changed.items.begin());
	save(changed);
	EXPECT_EQ(item("a"), nullptr);
	EXPECT_EQ(lv_obj_get_child_count(layout()), 1u);
}

TEST_F(TestCustomise, WidgetsFollowTheShapeOfTheirPlace)
{
	Layout changed = *Layouts::find("test");
	changed.items[0].widget = "sized"; // 200x100
	save(changed);
	lv_obj_update_layout(layout());
	lv_obj_t* sized = item("a");
	EXPECT_FALSE(shown(sized, "upright"));

	// Resized, it is kept, and follows its new shape: 100x200
	changed.items[0].w = 100;
	changed.items[0].h = 200;
	save(changed);
	lv_obj_update_layout(layout());
	EXPECT_EQ(item("a"), sized);
	EXPECT_TRUE(shown(sized, "upright"));
}

TEST_F(TestCustomise, StripWidgetsHaveTheirOwnShape)
{
	// Like any view, a widget in a strip has the shape of its root, wherever the strip puts it
	Layout strip{.slot = "test", .kind = UI::Xml::LayoutKind::Strip};
	strip.items = {{.id = "x", .widget = "sized"}};
	save(strip);
	lv_obj_update_layout(layout());
	lv_obj_t* x = item("x");
	EXPECT_EQ(shown(x, "upright"), lv_obj_get_height(x) > lv_obj_get_width(x));
}

TEST_F(TestCustomise, StripKeepsTheLayoutsOrder)
{
	Layout strip{.slot = "test", .kind = UI::Xml::LayoutKind::Strip};
	strip.items = {{.id = "x", .widget = "label"}, {.id = "y", .widget = "label"}};
	save(strip);
	lv_obj_t* x = item("x");
	EXPECT_EQ(lv_obj_get_index(x), 0);

	std::swap(strip.items[0], strip.items[1]);
	save(strip);
	EXPECT_EQ(item("x"), x);
	EXPECT_EQ(lv_obj_get_index(x), 1);
}

TEST_F(TestCustomise, MissingWidgetKeepsItsPlace)
{
	Layout changed = *Layouts::find("test");
	changed.items[0].widget = "gone";
	save(changed);

	lv_obj_t* placeholder = item("a");
	ASSERT_NE(placeholder, nullptr);
	ASSERT_EQ(lv_obj_get_child_count(placeholder), 2u);
	EXPECT_STREQ(lv_label_get_text(lv_obj_get_child(placeholder, 1)), "gone");
}

TEST_F(TestCustomise, SidebarIsALayoutWithItsSettingsAndEstopLocked)
{
	const Layout* sidebar = Layouts::find("sidebar");
	ASSERT_NE(sidebar, nullptr);
	std::vector<std::string> ids;
	for (const auto& item : sidebar->items)
	{
		ids.push_back(item.id);
	}
	EXPECT_EQ(ids, (std::vector<std::string>{"home", "control", "files", "console", "settings", "estop"}));
	EXPECT_TRUE(sidebar->find("settings")->locked);
	EXPECT_TRUE(sidebar->find("estop")->locked);
	EXPECT_FALSE(sidebar->find("home")->locked);
}

/**
 * Customising the home screen as the user does: from Settings, with touches on the widgets and the toolbar. The
 * changes are saved in a user bundle folder of the test's own.
 */
TEST_F(TestCustomise, ARuleHidesItsWidgetWhileItHolds)
{
	giveRule("busy", "hide");
	EXPECT_FALSE(lv_obj_has_flag(box(), LV_OBJ_FLAG_HIDDEN)) << "no value yet";
	reportState(R"({"status":"busy"})");
	EXPECT_TRUE(lv_obj_has_flag(box(), LV_OBJ_FLAG_HIDDEN));
	reportState(R"({"status":"idle"})");
	EXPECT_FALSE(lv_obj_has_flag(box(), LV_OBJ_FLAG_HIDDEN));
}

TEST_F(TestCustomise, ARuleFramesItsWidgetWhileItHolds)
{
	reportState(R"({"status":"busy"})");
	giveRule("busy", "warning");
	EXPECT_NE(lv_obj_find_by_name(box(), "rule_frame"), nullptr);
	EXPECT_FALSE(lv_obj_has_flag(box(), LV_OBJ_FLAG_HIDDEN));
	giveRule("busy", "error");
	EXPECT_NE(lv_obj_find_by_name(box(), "rule_frame"), nullptr);
	reportState(R"({"status":"idle"})");
	EXPECT_EQ(lv_obj_find_by_name(box(), "rule_frame"), nullptr);
}

TEST_F(TestCustomise, RulesArentAppliedWhileCustomising)
{
	giveRule("busy", "hide");
	reportState(R"({"status":"busy"})");
	UI::Xml::LayoutEditor::get().begin();
	EXPECT_FALSE(lv_obj_has_flag(box(), LV_OBJ_FLAG_HIDDEN));
	EXPECT_NE(lv_obj_find_by_name(box(), "rule_mark"), nullptr);
	UI::Xml::LayoutEditor::get().cancel();
	EXPECT_TRUE(lv_obj_has_flag(box(), LV_OBJ_FLAG_HIDDEN));
}

TEST_F(TestCustomise, TheEditorGivesTheSelectedWidgetARule)
{
	auto& editor = UI::Xml::LayoutEditor::get();
	const UI::Xml::WidgetRule rule{.value = "state.status", .test = "eq", .to = "busy", .then = "hide"};
	editor.begin();
	EXPECT_FALSE(editor.setRule(rule)) << "nothing is selected";
	editor.select("test", "a");
	EXPECT_FALSE(
		editor.setRule(UI::Xml::WidgetRule{.value = "state.status", .test = "like", .to = "", .then = "hide"}));
	ASSERT_TRUE(editor.setRule(rule));
	EXPECT_EQ(editor.selectedItem()->rules, std::vector{rule});
	editor.undo();
	EXPECT_TRUE(editor.draft("test")->find("a")->rules.empty());
	editor.select("test", "a");
	ASSERT_TRUE(editor.setRule(rule));
	ASSERT_TRUE(editor.setRule(std::nullopt));
	EXPECT_TRUE(editor.selectedItem()->rules.empty());
	ASSERT_TRUE(editor.setRule(rule));
	std::string error;
	ASSERT_TRUE(editor.done(error)) << error;
	EXPECT_EQ(Layouts::find("test")->find("a")->rules, std::vector{rule});
	editor.cancel();
}

class TestCustomiseHome : public UiTestSuite
{
  protected:
	TestCustomiseHome()
	{
		m_userDir = fs::temp_directory_path() / fmt::format("duetscreen-customise-home-{:d}", getpid());
		fs::remove_all(m_userDir);
		UI::Xml::deinit();
		UI::Xml::init(UI::Xml::Paths{.builtin = "assets/ui", .user = m_userDir});
		m_home = std::make_unique<UI::Xml::XmlView>("home", lv_screen_active(), "home");
		m_home->show();
		update();
	}

	~TestCustomiseHome() override
	{
		lv_test_mouse_release();
		read();
		UI::Xml::LayoutEditor::get().cancel();
		m_home.reset();
		fs::remove_all(m_userDir);
	}

	/** Lay the screen out */
	static void update() { lv_obj_update_layout(lv_screen_active()); }

	/** Tap the toolbar's button called `name` */
	void tapToolbar(const char* name) const { tap(middleOf(lv_obj_find_by_name(toolbar(), name))); }

	/** The toolbar, which shows while customising */
	lv_obj_t* toolbar() const { return lv_obj_find_by_name(UI::findView("customise")->getRootPtr(), "toolbar"); }

	/** The placed widget `id` in `slot` */
	static lv_obj_t* placed(const char* slot, const char* id)
	{
		const auto* layout = UI::Xml::DsLayout::find(slot);
		return layout ? layout->findItem(id) : nullptr;
	}

	/** The label in `root` showing `text`, or nullptr */
	static lv_obj_t* labelWithText(lv_obj_t* root, std::string_view text)
	{
		for (uint32_t i = 0; i < lv_obj_get_child_count(root); i++)
		{
			lv_obj_t* child = lv_obj_get_child(root, static_cast<int32_t>(i));
			if (lv_obj_check_type(child, &lv_label_class) && std::string_view(lv_label_get_text(child)) == text)
			{
				return child;
			}
			if (lv_obj_t* found = labelWithText(child, text))
			{
				return found;
			}
		}
		return nullptr;
	}

	/** The widget pool's item whose title is `title`, or nullptr */
	static lv_obj_t* itemTitled(lv_obj_t* pool, std::string_view title)
	{
		lv_obj_t* label = labelWithText(pool, title);
		return label ? lv_obj_get_parent(label) : nullptr;
	}

	/** The edit overlay over the placed widget `id` in `slot`: in its box in a free layout, else in the widget */
	static lv_obj_t* overlayOf(const char* slot, const char* id)
	{
		lv_obj_t* widget = placed(slot, id);
		if (widget == nullptr)
		{
			return nullptr;
		}
		const Layout* layout = Layouts::find(slot);
		lv_obj_t* holder = layout && layout->kind == UI::Xml::LayoutKind::Free ? lv_obj_get_parent(widget) : widget;
		return lv_obj_find_by_name(holder, "customise_overlay");
	}

	/** The item `id` of `slot` being edited */
	static const UI::Xml::LayoutItem* draftItem(const char* slot, const char* id)
	{
		const Layout* layout = UI::Xml::LayoutEditor::get().draft(slot);
		return layout ? layout->find(id) : nullptr;
	}

	/** Whether `obj` and every widget it is in are shown */
	static bool shownOnScreen(lv_obj_t* obj)
	{
		for (; obj != nullptr; obj = lv_obj_get_parent(obj))
		{
			if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN))
			{
				return false;
			}
		}
		return true;
	}

	/** Start customising, as the Settings button does */
	void start() const
	{
		UI::Xml::Actions::dispatch(m_home->getRootPtr(), "actions.customise.start", "");
		update();
	}

	/** Turn the screen to `width` by `height`, at the UI size `size` */
	static void turn(int32_t width, int32_t height, const char* size)
	{
		lv_display_set_resolution(nullptr, width, height);
		UI::UiSize::set(size);
		runTimers();
	}

	/** Where `obj` is on the screen */
	static lv_area_t areaOf(lv_obj_t* obj)
	{
		lv_area_t area;
		lv_obj_get_coords(obj, &area);
		return area;
	}

	/** Whether all of `obj` is in `area` */
	static bool inside(lv_obj_t* obj, lv_obj_t* area)
	{
		const lv_area_t inner = areaOf(obj);
		const lv_area_t outer = areaOf(area);
		return inner.x1 >= outer.x1 && inner.y1 >= outer.y1 && inner.x2 <= outer.x2 && inner.y2 <= outer.y2;
	}

	/** Every button of the dialog shown is whole: on its card, with room for its text */
	static void expectButtonsWhole()
	{
		lv_refr_now(nullptr);
		ASSERT_NE(TestDialogs::shown(), nullptr);
		lv_obj_t* card = lv_obj_find_by_name(TestDialogs::host().root(), "card");
		EXPECT_TRUE(inside(card, lv_screen_active()));
		const std::function<void(lv_obj_t*)> check = [&](lv_obj_t* obj)
		{
			if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN))
			{
				return;
			}
			if (lv_obj_check_type(obj, &lv_button_class))
			{
				const std::string name = lv_obj_get_name(obj) ? lv_obj_get_name(obj) : "?";
				EXPECT_TRUE(inside(obj, card)) << name;
				if (name != "back" && name != "close") // The header's have an icon alone
				{
					EXPECT_LE(lv_obj_get_scroll_right(obj), 0) << name;
				}
				return;
			}
			for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
			{
				check(lv_obj_get_child(obj, static_cast<int32_t>(i)));
			}
		};
		check(card);
	}

	fs::path m_userDir;
	std::unique_ptr<UI::Xml::XmlView> m_home;
};

TEST_F(TestCustomiseHome, CustomisingCoversEveryWidgetAndShowsTheToolbar)
{
	EXPECT_FALSE(shownOnScreen(toolbar()));
	EXPECT_EQ(overlayOf("dashboard", "tools"), nullptr);

	start();
	EXPECT_TRUE(UI::Xml::LayoutEditor::get().isEditing());
	EXPECT_TRUE(shownOnScreen(toolbar()));
	for (const auto& [slot, id] : std::vector<std::pair<const char*, const char*>>{
			 {"dashboard", "tools"}, {"dashboard", "job"}, {"sidebar", "home"}, {"sidebar", "estop"}})
	{
		EXPECT_NE(overlayOf(slot, id), nullptr) << slot << "/" << id;
	}
	tap(middleOf(placed("dashboard", "temperature_graph")));
	EXPECT_EQ(UI::Xml::LayoutEditor::get().selection().item, "temperature_graph");
	EXPECT_EQUAL_SCREENSHOT("customise/editing.png")

	tapToolbar("cancel");
	EXPECT_FALSE(UI::Xml::LayoutEditor::get().isEditing());
	EXPECT_FALSE(shownOnScreen(toolbar()));
	EXPECT_EQ(overlayOf("dashboard", "tools"), nullptr);
}

TEST_F(TestCustomiseHome, WidgetsAreRemovedMovedAndResizedByTouch)
{
	start();
	tap(middleOf(placed("dashboard", "temperature_graph")));
	tapToolbar("remove");
	EXPECT_EQ(draftItem("dashboard", "temperature_graph"), nullptr);
	EXPECT_EQ(placed("dashboard", "temperature_graph"), nullptr);

	// Down 150 pixels, as the dashboard is shown at the size its layout was made for; nothing is near to snap to
	const lv_point_t middle = middleOf(placed("dashboard", "tools"));
	drag(middle, {middle.x, middle.y + 150});
	ASSERT_NE(draftItem("dashboard", "tools"), nullptr);
	EXPECT_EQ(draftItem("dashboard", "tools")->y, 150);

	// The selected widget has a handle on each corner and edge; the bottom one makes it 100 pixels taller
	lv_obj_t* overlay = overlayOf("dashboard", "tools");
	for (const char* handle :
		 {"handle_nw", "handle_n", "handle_ne", "handle_e", "handle_se", "handle_s", "handle_sw", "handle_w"})
	{
		ASSERT_NE(lv_obj_find_by_name(overlay, handle), nullptr) << handle;
		EXPECT_FALSE(lv_obj_has_flag(lv_obj_find_by_name(overlay, handle), LV_OBJ_FLAG_HIDDEN)) << handle;
	}
	const lv_point_t bottom = middleOf(lv_obj_find_by_name(overlay, "handle_s"));
	drag(bottom, {bottom.x, bottom.y + 100});
	EXPECT_EQ(draftItem("dashboard", "tools")->y, 150);
	EXPECT_EQ(draftItem("dashboard", "tools")->h, 377);

	tapToolbar("undo");
	EXPECT_EQ(draftItem("dashboard", "tools")->h, 277);

	// The top one moves the top edge, so it starts higher and is taller
	const lv_point_t top = middleOf(lv_obj_find_by_name(overlayOf("dashboard", "tools"), "handle_n"));
	drag(top, {top.x, top.y - 100});
	EXPECT_EQ(draftItem("dashboard", "tools")->y, 50);
	EXPECT_EQ(draftItem("dashboard", "tools")->h, 377);
	EXPECT_EQUAL_SCREENSHOT("customise/handles.png")

	// Other widgets show no handles
	EXPECT_TRUE(lv_obj_has_flag(lv_obj_find_by_name(overlayOf("dashboard", "job"), "handle_n"), LV_OBJ_FLAG_HIDDEN));
}

TEST_F(TestCustomiseHome, WidgetsAreAddedFromThePoolWhereTheUserTapped)
{
	start();
	tap(middleOf(placed("dashboard", "temperature_graph")));
	tapToolbar("remove");

	// Near the bottom left corner, where the graph was
	lv_obj_t* dashboard = UI::Xml::DsLayout::find("dashboard")->getContainer();
	lv_area_t area;
	lv_obj_get_content_coords(dashboard, &area);
	tap({area.x1 + 10, area.y1 + 400});
	EXPECT_EQ(UI::Xml::LayoutEditor::get().selection().point, (UI::Xml::Point{10, 400}));
	ASSERT_NE(lv_obj_find_by_name(dashboard, "customise_place"), nullptr);

	tap(middleOf(lv_obj_find_by_name(dashboard, "customise_place")));
	lv_obj_t* pool = lv_obj_find_by_name(lv_screen_active(), "catalogue_dialog");
	ASSERT_TRUE(shownOnScreen(pool));
	EXPECT_EQUAL_SCREENSHOT("customise/widget_pool.png")

	// The pool lists the dashboard's widgets by category, then name
	lv_obj_t* axes = itemTitled(pool, "Axis positions");
	EXPECT_NE(labelWithText(pool, "Motion"), nullptr);
	ASSERT_NE(axes, nullptr);
	lv_obj_scroll_to_view_recursive(axes, LV_ANIM_OFF); // As the user scrolls to it
	update();
	tap(middleOf(axes));
	// Tapping previews it; the button under the preview adds it
	EXPECT_TRUE(shownOnScreen(pool));
	lv_obj_t* preview = lv_obj_find_by_name(pool, "preview");
	ASSERT_NE(lv_obj_find_by_name(preview, "preview_widget"), nullptr);
	EXPECT_EQUAL_SCREENSHOT("customise/widget_preview.png")
	tap(middleOf(lv_obj_find_by_name(preview, "add")));
	EXPECT_FALSE(shownOnScreen(pool));
	const auto* added = draftItem("dashboard", "axes");
	ASSERT_NE(added, nullptr);
	EXPECT_EQ(added->rect(), (UI::Xml::Rect{.x = 10, .y = 400, .w = 365, .h = 89})); // At its default size
	EXPECT_NE(placed("dashboard", "axes"), nullptr);
}

TEST_F(TestCustomiseHome, ThePoolIsBrowsedOnEveryShapeOfScreen)
{
	struct Screen
	{
		const char* name; // Its picture's
		int32_t width;	  // Its resolution
		int32_t height;	  // Its resolution
		const char* size; // The UI size
	};
	for (const Screen& s : {Screen{"portrait", 600, 1024, "standard"},
							Screen{"large_portrait", 600, 1024, "large"},
							Screen{"large_landscape", 1024, 600, "large"}})
	{
		SCOPED_TRACE(s.name);
		lv_display_set_resolution(nullptr, s.width, s.height);
		UI::UiSize::set(s.size);
		runTimers();
		start();
		UI::Xml::LayoutEditor::get().selectPlace("dashboard");
		tapToolbar("add");
		lv_obj_t* pool = lv_obj_find_by_name(lv_screen_active(), "catalogue_dialog");
		ASSERT_TRUE(shownOnScreen(pool));
		lv_refr_now(nullptr);

		// The list and the preview share the dialog, one beside or above the other
		lv_obj_t* list = lv_obj_find_by_name(pool, "list");
		lv_obj_t* preview = lv_obj_find_by_name(pool, "preview");
		lv_area_t body;
		lv_area_t listArea;
		lv_area_t previewArea;
		lv_obj_get_content_coords(lv_obj_find_by_name(pool, "body"), &body);
		lv_obj_get_coords(list, &listArea);
		lv_obj_get_coords(preview, &previewArea);
		const bool portrait = s.height > s.width;
		EXPECT_GE(lv_area_get_width(&listArea), lv_area_get_width(&body) * (portrait ? 95 : 40) / 100);
		EXPECT_GE(lv_area_get_height(&listArea), lv_area_get_height(&body) * (portrait ? 35 : 95) / 100);
		EXPECT_LT(portrait ? listArea.y2 : listArea.x2, portrait ? previewArea.y1 : previewArea.x1);
		EXPECT_LE(previewArea.x2, body.x2);
		EXPECT_LE(previewArea.y2, body.y2);

		// A finger scrolls it, and a tap on a widget previews it
		const lv_point_t middle = middleOf(list);
		drag(middle, {middle.x, middle.y - 120});
		EXPECT_GT(lv_obj_get_scroll_top(list), 0);
		lv_obj_t* axes = itemTitled(pool, "Axis positions");
		ASSERT_NE(axes, nullptr);
		lv_obj_scroll_to_view_recursive(axes, LV_ANIM_OFF);
		update();
		tap(middleOf(axes));
		EXPECT_STREQ(lv_label_get_text(lv_obj_find_by_name(preview, "title")), "Axis positions");
		EXPECT_EQUAL_PICTURE(fmt::format("customise/widget_pool_{:s}.png", s.name).c_str());
		UI::Xml::LayoutEditor::get().cancel();
	}
	UI::UiSize::set("standard");
	lv_display_set_resolution(nullptr, 1024, 600);
	runTimers();
}

TEST_F(TestCustomiseHome, SettingsAreChangedInTheirDialogs)
{
	start();
	tap(middleOf(placed("dashboard", "temperature_graph")));
	tapToolbar("configure");
	lv_obj_t* dialog = lv_obj_find_by_name(lv_screen_active(), "settings_dialog");
	ASSERT_TRUE(shownOnScreen(dialog));
	EXPECT_EQUAL_SCREENSHOT("customise/settings.png")

	// The time shown: its values, the settings' next step, then 5 minutes, which goes back to the settings
	tap(middleOf(lv_obj_find_by_name(dialog, "value")));
	lv_obj_t* options = TestDialogs::shownNamed("dialog_choice");
	ASSERT_NE(options, nullptr);
	EXPECT_EQ(TestDialogs::title(), _("widget.temperature_graph_seconds"));
	lv_obj_t* list = lv_obj_find_by_name(options, "list");
	ASSERT_EQ(lv_obj_get_child_count(list), 5u);
	EXPECT_EQUAL_SCREENSHOT("customise/setting_choices.png")
	tap(middleOf(lv_obj_get_child(list, 3)));
	EXPECT_EQ(TestDialogs::shown(), dialog);
	EXPECT_EQ(draftItem("dashboard", "temperature_graph")->settings["seconds"], "300");
	EXPECT_STREQ(lv_label_get_text(lv_obj_get_child(lv_obj_find_by_name(dialog, "value"), -1)), "5 min");
}

TEST_F(TestCustomiseHome, ARuleIsMadeAndRemovedByTouch)
{
	start();
	tap(middleOf(placed("dashboard", "temperature_graph")));
	tapToolbar("configure");
	TestDialogs::tap("rule");
	update();
	lv_obj_t* dialog = TestDialogs::shownNamed("rule_dialog");
	ASSERT_NE(dialog, nullptr);
	const auto row = [dialog](int index) { return lv_obj_get_child(lv_obj_find_by_name(dialog, "list"), index); };
	const auto choose = [&row](int index, int option)
	{
		lv_obj_send_event(lv_obj_find_by_name(row(index), "value"), LV_EVENT_CLICKED, nullptr);
		update();
		lv_obj_t* choices = TestDialogs::shownNamed("dialog_choice");
		ASSERT_NE(choices, nullptr);
		tap(middleOf(lv_obj_get_child(lv_obj_find_by_name(choices, "list"), option)));
		update();
	};

	choose(0, 0); // The printer's status
	EXPECT_TRUE(draftItem("dashboard", "temperature_graph")->rules.empty()) << "nothing to compare with yet";
	choose(3, 3); // Printing
	EXPECT_EQUAL_SCREENSHOT("customise/rule.png")
	const std::vector<UI::Xml::WidgetRule> rules{
		{.value = "state.status", .test = "eq", .to = "processing", .then = "hide"}};
	EXPECT_EQ(draftItem("dashboard", "temperature_graph")->rules, rules);
	choose(4, 1); // A warning
	ASSERT_EQ(draftItem("dashboard", "temperature_graph")->rules.size(), 1u);
	EXPECT_EQ(draftItem("dashboard", "temperature_graph")->rules.front().then, "warning");

	TestDialogs::tap("remove_rule");
	update();
	EXPECT_TRUE(draftItem("dashboard", "temperature_graph")->rules.empty());
	EXPECT_EQ(TestDialogs::shown(), nullptr);
}

TEST_F(TestCustomiseHome, SelectingAnotherWidgetClosesTheSettingsAndTheirKeyboard)
{
	auto& editor = UI::Xml::LayoutEditor::get();
	start();
	editor.select("dashboard", "temperature_graph");
	editor.removeSelected();
	editor.selectPlace("dashboard", UI::Xml::Point{0, 470});
	ASSERT_EQ(editor.add("gcode_button"), "gcode_button");
	update();
	tapToolbar("configure");
	ASSERT_NE(TestDialogs::shownNamed("settings_dialog"), nullptr);

	// The label typed in: the keyboard is up
	lv_obj_t* label = lv_obj_find_by_name(lv_obj_get_child(TestDialogs::find("list"), 0), "text");
	ASSERT_NE(label, nullptr);
	lv_obj_send_event(label, LV_EVENT_FOCUSED, nullptr);
	lv_obj_t* keyboard = lv_obj_find_by_name(lv_screen_active(), "keyboard");
	ASSERT_FALSE(lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN));

	// A sidebar button tapped beside the dialog is selected: the settings, which were the G-code button's, close,
	// and the keyboard goes with the box it typed into
	tap(middleOf(placed("sidebar", "files")));
	EXPECT_EQ(editor.selection().item, "files");
	EXPECT_EQ(TestDialogs::shown(), nullptr);
	EXPECT_TRUE(lv_obj_has_flag(keyboard, LV_OBJ_FLAG_HIDDEN));
}

TEST_F(TestCustomiseHome, TheSidebarIsReorderedButKeepsSettingsAndTheEstop)
{
	start();
	tap(middleOf(placed("sidebar", "settings")));
	EXPECT_TRUE(lv_obj_has_state(lv_obj_find_by_name(toolbar(), "remove"), LV_STATE_DISABLED));

	// Home dragged past the middle of Files
	const lv_point_t files = middleOf(placed("sidebar", "files"));
	drag(middleOf(placed("sidebar", "home")), {files.x, files.y + 10});
	const Layout* sidebar = UI::Xml::LayoutEditor::get().draft("sidebar");
	ASSERT_NE(sidebar, nullptr);
	EXPECT_EQ(sidebar->items[0].id, "control");
	EXPECT_EQ(sidebar->items[2].id, "home");
}

TEST_F(TestCustomiseHome, DoneKeepsTheChangesAndCancelDoesNot)
{
	start();
	tap(middleOf(placed("dashboard", "temperature_graph")));
	tapToolbar("remove");
	tapToolbar("cancel");
	EXPECT_NE(placed("dashboard", "temperature_graph"), nullptr);
	EXPECT_FALSE(fs::exists(m_userDir / "local"));

	start();
	tap(middleOf(placed("dashboard", "temperature_graph")));
	tapToolbar("remove");
	tapToolbar("done");
	EXPECT_EQ(placed("dashboard", "temperature_graph"), nullptr);
	EXPECT_TRUE(fs::exists(m_userDir / "local" / "layouts" / "dashboard.json"));

	// It is there after a restart
	m_home.reset();
	UI::Xml::deinit();
	UI::Xml::init(UI::Xml::Paths{.builtin = "assets/ui", .user = m_userDir});
	EXPECT_EQ(Layouts::find("dashboard")->find("temperature_graph"), nullptr);
}

TEST_F(TestCustomiseHome, EveryWidgetCanBeAddedToEverySlotItFits)
{
	// With printer data, so the widgets show something; the dashboard emptied, to make room
	load_model_data_from_file("tests/object_model/test_bench/model_sensors_v.json");
	load_model_data_from_file("tests/object_model/test_bench/model_heat_v.json");
	load_model_data_from_file("tests/object_model/test_bench/model_tools_v.json");
	auto& editor = UI::Xml::LayoutEditor::get();
	for (const auto& [width, height] : {std::pair{1024, 600}, std::pair{600, 1024}})
	{
		SCOPED_TRACE(fmt::format("{:d}x{:d}", width, height));
		turn(width, height, "standard");
		start();
		while (!editor.draft("dashboard")->items.empty())
		{
			editor.select("dashboard", std::string(editor.draft("dashboard")->items.front().id));
			ASSERT_TRUE(editor.removeSelected());
		}

		// Each is added, lays out and settles (a widget sized 100% once kept the layout from ever settling, see
		// DsLayout.h), and is removed again, so the next has the room
		for (const auto& [id, widget] : UI::Xml::WidgetCatalogue::all())
		{
			for (const auto& slot : widget.slots)
			{
				editor.selectPlace(slot);
				const auto added = editor.add(id);
				update();
				ASSERT_TRUE(added.has_value()) << id << " in " << slot;
				EXPECT_NE(placed(slot.c_str(), added->c_str()), nullptr) << id << " in " << slot;
				editor.select(slot, *added);
				EXPECT_TRUE(editor.removeSelected()) << id << " in " << slot;
				update();
			}
		}
		editor.cancel();
	}
	turn(1024, 600, "standard");
}

TEST_F(TestCustomiseHome, ThePortraitToolbarLeavesTheSidebarUncovered)
{
	for (const char* size : {"standard", "large"})
	{
		SCOPED_TRACE(size);
		turn(600, 1024, size);
		start();
		lv_refr_now(nullptr);
		lv_obj_t* bar = lv_obj_find_by_name(toolbar(), "bar");
		lv_obj_t* sidebar = UI::findView("sidebar")->getRootPtr();
		EXPECT_LT(areaOf(bar).y2, areaOf(sidebar).y1);

		// Wherever it is dragged, so the E-stop is never under it
		const lv_point_t grip = middleOf(lv_obj_find_by_name(bar, "grip"));
		drag(grip, {grip.x - 1000, grip.y + 1000});
		EXPECT_EQ(areaOf(bar).x1, areaOf(toolbar()).x1 + lv_obj_get_style_pad_left(toolbar(), LV_PART_MAIN));
		EXPECT_LT(areaOf(bar).y2, areaOf(sidebar).y1);
		UI::Xml::LayoutEditor::get().cancel();
	}
	turn(1024, 600, "standard");
}

TEST_F(TestCustomiseHome, APortraitScreenIsCustomisedByTouch)
{
	auto& editor = UI::Xml::LayoutEditor::get();
	for (const char* size : {"standard", "large"})
	{
		SCOPED_TRACE(size);
		turn(600, 1024, size);
		start();
		lv_refr_now(nullptr);
		const auto job = [] { return draftItem("dashboard", "job")->rect(); };
		const auto disabled = [this](const char* name)
		{ return lv_obj_has_state(lv_obj_find_by_name(toolbar(), name), LV_STATE_DISABLED); };
		ASSERT_NE(draftItem("dashboard", "job"), nullptr);
		const UI::Xml::Rect before = job();

		// The job, chosen by its left end, clear of the toolbar, made shorter by its bottom edge, then moved
		EXPECT_TRUE(disabled("remove"));
		const lv_point_t left{60, middleOf(placed("dashboard", "job")).y};
		tap(left);
		EXPECT_EQ(editor.selection().item, "job");
		EXPECT_FALSE(disabled("remove"));
		EXPECT_EQUAL_PICTURE(fmt::format("customise/editing_{:s}_portrait.png", size).c_str());
		tapToolbar("snap");
		EXPECT_FALSE(editor.draft("dashboard")->snap);
		const lv_point_t bottom = middleOf(lv_obj_find_by_name(overlayOf("dashboard", "job"), "handle_s"));
		drag(bottom, {bottom.x, bottom.y - 200});
		EXPECT_NEAR(job().h, before.h - 200, 20);
		EXPECT_EQ(job().y, before.y);
		const UI::Xml::Rect shorter = job();
		drag(left, {left.x, left.y + 100});
		EXPECT_NEAR(job().y, before.y + 100, 20);
		tapToolbar("undo");
		EXPECT_EQ(job(), shorter);

		// A widget from the pool goes in the room left, and out again
		const auto count = editor.draft("dashboard")->items.size();
		lv_area_t dashboard;
		lv_obj_get_content_coords(UI::Xml::DsLayout::find("dashboard")->getContainer(), &dashboard);
		tap({60, dashboard.y2 - 80});
		ASSERT_TRUE(editor.selection().point.has_value());
		tapToolbar("add");
		lv_obj_t* pool = TestDialogs::shownNamed("catalogue_dialog");
		ASSERT_NE(pool, nullptr);
		lv_obj_t* axes = itemTitled(pool, "Axis positions");
		ASSERT_NE(axes, nullptr);
		lv_obj_scroll_to_view_recursive(axes, LV_ANIM_OFF);
		update();
		tap(middleOf(axes));
		tap(middleOf(lv_obj_find_by_name(lv_obj_find_by_name(pool, "preview"), "add")));
		EXPECT_EQ(editor.draft("dashboard")->items.size(), count + 1);
		EXPECT_EQ(editor.selection().item, "axes");
		tapToolbar("remove");
		EXPECT_EQ(editor.draft("dashboard")->items.size(), count);

		// The sidebar's buttons change places along it
		drag(middleOf(placed("sidebar", "home")), middleOf(placed("sidebar", "control")), 20);
		drag(middleOf(placed("sidebar", "home")), {middleOf(placed("sidebar", "files")).x + 5, 1000}, 20);
		EXPECT_EQ(editor.draft("sidebar")->items[0].id, "control");
		EXPECT_EQ(editor.draft("sidebar")->items[2].id, "home");

		tapToolbar("reset");
		EXPECT_EQ(editor.draft("sidebar")->items[0].id, "home");
		tapToolbar("cancel");
		EXPECT_FALSE(editor.isEditing());
	}
	turn(1024, 600, "standard");
}

TEST_F(TestCustomiseHome, EveryDialogFitsAPortraitScreen)
{
	auto& editor = UI::Xml::LayoutEditor::get();
	std::string error;
	ASSERT_TRUE(
		UI::Xml::Layouts::save({.slot = "user_1", .width = 920, .height = 561, .page = {{.title = "Chamber"}}}, error))
		<< error;
	for (const char* size : {"standard", "large"})
	{
		SCOPED_TRACE(size);
		turn(600, 1024, size);
		const auto picture = [&](const char* name)
		{ EXPECT_EQUAL_PICTURE(fmt::format("customise/{:s}_{:s}_portrait.png", name, size).c_str()); };
		const auto press = [](const char* name)
		{
			lv_obj_t* button = TestDialogs::find(name);
			ASSERT_NE(button, nullptr) << name;
			tap(middleOf(button));
			update();
		};
		const auto dismiss = []
		{
			UI::closeDialogs();
			update();
		};
		UI::openScreen(std::string_view("dashboard"), false);
		start();

		// A widget's settings, the choices of one, and its rule
		ASSERT_NE(draftItem("dashboard", "tools"), nullptr);
		editor.select("dashboard", "tools");
		editor.removeSelected();
		editor.selectPlace("dashboard");
		const auto graph = editor.add("temperature_graph");
		ASSERT_TRUE(graph.has_value());
		update();
		editor.select("dashboard", *graph);
		tapToolbar("configure");
		ASSERT_NE(TestDialogs::shownNamed("settings_dialog"), nullptr);
		expectButtonsWhole();
		picture("settings");
		press("value");
		ASSERT_NE(TestDialogs::shownNamed("dialog_choice"), nullptr);
		expectButtonsWhole();
		TestDialogs::host().back();
		update();
		ASSERT_TRUE(editor.setRule(
			UI::Xml::WidgetRule{.value = "state.status", .test = "eq", .to = "paused", .then = "warning"}));
		press("rule");
		ASSERT_NE(TestDialogs::shownNamed("rule_dialog"), nullptr);
		expectButtonsWhole();
		picture("rule");
		dismiss();

		// Saving under a name, and what was saved
		tapToolbar("save");
		ASSERT_NE(TestDialogs::shownNamed("save_dialog"), nullptr);
		expectButtonsWhole();
		lv_textarea_set_text(TestDialogs::find("name"), "The layout of the workshop");
		press("ok");
		tapToolbar("load");
		ASSERT_NE(TestDialogs::shownNamed("load_dialog"), nullptr);
		expectButtonsWhole();
		picture("load");
		dismiss();

		// The pages, with all three buttons, and a page's name and icon
		UI::openScreen(std::string_view("user_1"), false);
		update();
		tapToolbar("pages");
		ASSERT_NE(TestDialogs::shownNamed("pages_dialog"), nullptr);
		ASSERT_TRUE(shownOnScreen(TestDialogs::find("delete_page")));
		expectButtonsWhole();
		picture("pages");
		press("rename_page");
		ASSERT_NE(TestDialogs::shownNamed("page_edit_dialog"), nullptr);
		expectButtonsWhole();
		picture("page_edit");
		dismiss();
		editor.cancel();
	}
	turn(1024, 600, "standard");
}

TEST_F(TestCustomiseHome, ThePortraitSidebarHasRoomForEveryPagesButton)
{
	auto& editor = UI::Xml::LayoutEditor::get();
	for (const char* size : {"standard", "large"})
	{
		SCOPED_TRACE(size);
		turn(600, 1024, size);
		start();
		for (const char* title : {"Chamber", "Workshop lights", "Spindle"})
		{
			ASSERT_TRUE(editor.addPage(title, "fan.png").has_value());
			lv_refr_now(nullptr);
			SCOPED_TRACE(title);
			for (const auto& item : editor.draft("sidebar")->items)
			{
				lv_obj_t* button = placed("sidebar", item.id.c_str());
				ASSERT_NE(button, nullptr) << item.id;
				EXPECT_TRUE(inside(button, lv_screen_active())) << item.id;
				EXPECT_GE(lv_obj_get_width(button), 48) << item.id << " is too narrow to tap";
			}
		}
		EXPECT_EQUAL_PICTURE(fmt::format("customise/sidebar_pages_{:s}_portrait.png", size).c_str());
		editor.cancel();
	}
	turn(1024, 600, "standard");
}

TEST_F(TestCustomiseHome, TheToolbarIsDraggedByItsGrip)
{
	start();
	lv_obj_t* bar = lv_obj_find_by_name(toolbar(), "bar");
	lv_area_t before;
	lv_obj_get_coords(bar, &before);

	// Up and left, out of the way
	const lv_point_t grip = middleOf(lv_obj_find_by_name(bar, "grip"));
	drag(grip, {grip.x - 100, grip.y - 300});
	lv_area_t after;
	lv_obj_get_coords(bar, &after);
	EXPECT_EQ(after.x1, before.x1 - 100);
	EXPECT_EQ(after.y1, before.y1 - 300);

	// It stays on the screen however far it is dragged
	const lv_point_t moved = middleOf(lv_obj_find_by_name(bar, "grip"));
	drag(moved, {moved.x - 2000, moved.y - 2000});
	lv_obj_get_coords(bar, &after);
	lv_area_t screenArea;
	lv_obj_get_content_coords(toolbar(), &screenArea);
	EXPECT_EQ(after.x1, screenArea.x1);
	EXPECT_EQ(after.y1, screenArea.y1);
	EXPECT_EQUAL_SCREENSHOT("customise/toolbar_moved.png")
}

TEST_F(TestCustomiseHome, TheToolbarFitsTheScreenInOneLineOrWrapped)
{
	struct Screen
	{
		const char* name;		 // Its picture's
		int32_t width;			 // Its resolution
		int32_t height;			 // Its resolution
		const char* size;		 // The UI size
		const char* language;	 // The language
		const char* arrangement; // How the bar's groups of buttons are laid out on it
	};
	const std::string typeface = UI::FontManager::getActiveTypefaceName();
	UI::FontManager::setActiveTypeface("GoogleSansCode"); // The widest
	for (const Screen& s : {Screen{"landscape", 1024, 600, "standard", "en-GB", "line"},
							Screen{"portrait", 600, 1024, "standard", "en-GB", "line"},
							Screen{"large_landscape", 1024, 600, "large", "en-GB", "line"},
							Screen{"large_portrait", 600, 1024, "large", "en-GB", "wrapped"},
							Screen{"large_landscape_german", 1024, 600, "large", "de-DE", "wrapped"},
							Screen{"small_portrait", 600, 640, "standard", "en-GB", "wrapped"}})
	{
		SCOPED_TRACE(s.name);
		lv_display_set_resolution(nullptr, s.width, s.height);
		UI::UiSize::set(s.size);
		EXPECT_TRUE(i18n::setLanguage(s.language));
		runTimers();
		start();
		lv_refr_now(nullptr);
		EXPECT_EQ(UI::Xml::DsFit::of(toolbar())->chosen(), s.arrangement);

		// Its groups run along the screen's longer side in one line, and beside each other across it wrapped
		lv_obj_t* bar = lv_obj_find_by_name(toolbar(), "bar");
		EXPECT_EQ(lv_obj_get_height(bar) > lv_obj_get_width(bar), s.height > s.width);

		// Every button is whole, in the bar, and the bar in the screen
		EXPECT_TRUE(inside(bar, toolbar()));
		for (const char* name :
			 {"grip", "add", "configure", "remove", "snap", "undo", "reset", "save", "load", "cancel", "done"})
		{
			lv_obj_t* button = lv_obj_find_by_name(bar, name);
			EXPECT_TRUE(inside(button, bar)) << name;
			EXPECT_EQ(lv_obj_get_scroll_right(button), 0) << name;
			EXPECT_EQ(lv_obj_get_scroll_bottom(button), 0) << name;
		}
		EXPECT_EQUAL_PICTURE(fmt::format("customise/toolbar_{:s}.png", s.name).c_str());
		UI::Xml::LayoutEditor::get().cancel();
	}
	EXPECT_TRUE(i18n::setLanguage("en-GB"));
	UI::UiSize::set("standard");
	UI::FontManager::setActiveTypeface(typeface);
	lv_display_set_resolution(nullptr, 1024, 600);
	runTimers();
}

TEST_F(TestCustomiseHome, ADraggedToolbarStaysOnTheScreenWhenItTurns)
{
	start();
	lv_obj_t* bar = lv_obj_find_by_name(toolbar(), "bar");
	const auto area = [bar]
	{
		lv_refr_now(nullptr);
		lv_area_t coords;
		lv_obj_get_coords(bar, &coords);
		return coords;
	};
	const auto expectOnScreen = [&area]
	{
		const lv_area_t bounds = area();
		EXPECT_GE(bounds.x1, 0);
		EXPECT_GE(bounds.y1, 0);
		EXPECT_LT(bounds.x2, lv_display_get_horizontal_resolution(nullptr));
		EXPECT_LT(bounds.y2, lv_display_get_vertical_resolution(nullptr));
	};

	// Into the bottom right corner, then the screen turned, and back: where it was dragged to
	const lv_point_t grip = middleOf(lv_obj_find_by_name(bar, "grip"));
	drag(grip, {grip.x + 1000, grip.y + 1000});
	const lv_area_t dragged = area();
	lv_display_set_resolution(nullptr, 600, 1024); // Which ends customising
	update();
	start();
	expectOnScreen();
	EXPECT_GT(lv_obj_get_height(bar), lv_obj_get_width(bar));
	lv_display_set_resolution(nullptr, 1024, 600);
	update();
	start();
	const lv_area_t back = area();
	EXPECT_EQ(back.x1, dragged.x1);
	EXPECT_EQ(back.y1, dragged.y1);
	EXPECT_EQ(back.x2, dragged.x2);
	EXPECT_EQ(back.y2, dragged.y2);
}

TEST_F(TestCustomiseHome, TextSettingsAreTypedInTheSettingsAboveTheKeyboard)
{
	auto& editor = UI::Xml::LayoutEditor::get();
	start();
	editor.select("dashboard", "temperature_graph");
	editor.removeSelected();
	editor.selectPlace("dashboard", UI::Xml::Point{0, 470});
	ASSERT_EQ(editor.add("gcode_button"), "gcode_button");
	update();
	tapToolbar("configure");
	lv_obj_t* dialog = lv_obj_find_by_name(lv_screen_active(), "settings_dialog");
	ASSERT_TRUE(shownOnScreen(dialog));

	// The label is typed in its row: the dialog moves above the keyboard while it is
	lv_obj_t* label = lv_obj_find_by_name(lv_obj_get_child(lv_obj_find_by_name(dialog, "list"), 0), "text");
	ASSERT_NE(label, nullptr);
	ASSERT_TRUE(shownOnScreen(label));
	lv_area_t before;
	lv_obj_get_coords(dialog, &before);
	lv_obj_send_event(label, LV_EVENT_FOCUSED, nullptr);
	update();
	lv_area_t above;
	lv_obj_get_coords(dialog, &above);
	EXPECT_LT(above.y1, before.y1);
	lv_textarea_set_text(label, "Level");
	EXPECT_EQUAL_SCREENSHOT("customise/text_setting.png")
	lv_obj_send_event(label, LV_EVENT_READY, nullptr);
	update();
	EXPECT_EQ(draftItem("dashboard", "gcode_button")->settings["label"], "Level");
	lv_area_t after;
	lv_obj_get_coords(dialog, &after);
	EXPECT_EQ(after.y1, before.y1);
}

TEST_F(TestCustomiseHome, EdgesAreGrabbedAnywhereNearThemEvenOnASmallWidget)
{
	auto& editor = UI::Xml::LayoutEditor::get();
	start();
	editor.select("dashboard", "temperature_graph");
	editor.removeSelected();
	editor.selectPlace("dashboard", UI::Xml::Point{185, 376});
	ASSERT_EQ(editor.add("gcode_button"), "gcode_button"); // 180x89, the smallest default
	update();
	const auto area = [&]
	{
		lv_area_t coords;
		lv_obj_get_coords(overlayOf("dashboard", "gcode_button"), &coords);
		return coords;
	};
	const auto rect = [] { return draftItem("dashboard", "gcode_button")->rect(); };
	ASSERT_EQ(rect(), (UI::Xml::Rect{.x = 185, .y = 376, .w = 180, .h = 89}));

	// Near the top right corner, but not on its bracket: both edges move
	lv_area_t a = area();
	drag({a.x2 - 20, a.y1 + 20}, {a.x2 - 20 + 50, a.y1 + 20 - 50});
	EXPECT_EQ(rect(), (UI::Xml::Rect{.x = 185, .y = 326, .w = 230, .h = 139}));

	// Near the bottom edge, well away from its bar: only the bottom moves
	a = area();
	drag({a.x1 + 30, a.y2 - 10}, {a.x1 + 30, a.y2 - 10 + 50});
	EXPECT_EQ(rect(), (UI::Xml::Rect{.x = 185, .y = 326, .w = 230, .h = 189}));

	// The middle moves the whole widget
	a = area();
	const lv_point_t middle = {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
	drag(middle, {middle.x + 50, middle.y});
	EXPECT_EQ(rect(), (UI::Xml::Rect{.x = 235, .y = 326, .w = 230, .h = 189}));

	// A first touch near an edge of a widget not yet selected selects it; a drag moves it
	const lv_point_t tools = middleOf(placed("dashboard", "tools"));
	lv_area_t toolsArea;
	lv_obj_get_coords(overlayOf("dashboard", "tools"), &toolsArea);
	drag({tools.x, toolsArea.y2 - 10}, {tools.x, toolsArea.y2 - 10 + 30});
	EXPECT_EQ(editor.selection().item, "tools");
	EXPECT_EQ(draftItem("dashboard", "tools")->h, 277);
	EXPECT_EQ(draftItem("dashboard", "tools")->y, 30);
}

TEST_F(TestCustomiseHome, DraggedWidgetsSnapToTheEdgesNearThem)
{
	auto& editor = UI::Xml::LayoutEditor::get();
	start();
	editor.select("dashboard", "temperature_graph");
	editor.removeSelected();
	editor.select("dashboard", "tools");
	update();

	// Its bottom dragged to a pixel short of the area's: it snaps there
	lv_obj_t* overlay = overlayOf("dashboard", "tools");
	const lv_point_t bottom = middleOf(lv_obj_find_by_name(overlay, "handle_s"));
	drag(bottom, {bottom.x, bottom.y + 280});
	EXPECT_EQ(draftItem("dashboard", "tools")->h, 561);

	// Moved near the files, it keeps the gap from them
	editor.select("dashboard", "tools");
	tapToolbar("undo");
	update();
	const lv_point_t middle = middleOf(placed("dashboard", "tools"));
	drag(middle, {middle.x - 8, middle.y + 30});
	EXPECT_EQ(draftItem("dashboard", "tools")->x, 0); // Back to the area's edge
	EXPECT_EQ(draftItem("dashboard", "tools")->y, 30);

	// With snapping off, it goes where it is dragged
	tapToolbar("snap");
	EXPECT_FALSE(editor.draft("dashboard")->snap);
	const lv_point_t again = middleOf(placed("dashboard", "tools"));
	drag(again, {again.x + 3, again.y});
	EXPECT_EQ(draftItem("dashboard", "tools")->x, 3);
}

TEST_F(TestCustomiseHome, LayoutsAreSavedUnderANameLoadedAndDeleted)
{
	auto& editor = UI::Xml::LayoutEditor::get();
	start();
	lv_obj_t* screen = lv_screen_active();
	lv_obj_t* loadDialog = lv_obj_find_by_name(screen, "load_dialog");
	tapToolbar("load");
	ASSERT_TRUE(shownOnScreen(loadDialog));
	EXPECT_TRUE(shownOnScreen(lv_obj_find_by_name(loadDialog, "none"))); // Nothing saved yet
	UI::Xml::Actions::dispatch(lv_obj_find_by_name(loadDialog, "none"), "actions.dialog.close", "");
	update();

	editor.select("dashboard", "temperature_graph");
	editor.removeSelected();
	update();

	// Saving asks for a name, and says what is wrong with one it can't use
	tapToolbar("save");
	lv_obj_t* saveDialog = lv_obj_find_by_name(screen, "save_dialog");
	ASSERT_TRUE(shownOnScreen(saveDialog));
	lv_obj_t* name = lv_obj_find_by_name(saveDialog, "name");
	EXPECT_STREQ(lv_textarea_get_text(name), "");
	lv_textarea_set_text(name, "no/graph");
	tap(middleOf(TestDialogs::find("ok")));
	EXPECT_TRUE(shownOnScreen(saveDialog));
	EXPECT_TRUE(shownOnScreen(lv_obj_find_by_name(saveDialog, "problem")));
	EXPECT_FALSE(fs::exists(m_userDir / "saved"));

	lv_textarea_set_text(name, "No graph");
	EXPECT_EQUAL_SCREENSHOT("customise/save.png")
	lv_obj_send_event(name, LV_EVENT_READY, nullptr);
	update();
	EXPECT_FALSE(shownOnScreen(saveDialog));
	EXPECT_TRUE(fs::exists(m_userDir / "saved" / "No graph.json"));

	// Loading puts back what was saved, as one change
	editor.undo();
	update();
	ASSERT_NE(draftItem("dashboard", "temperature_graph"), nullptr);
	tapToolbar("load");
	ASSERT_TRUE(shownOnScreen(loadDialog));
	EXPECT_FALSE(shownOnScreen(lv_obj_find_by_name(loadDialog, "none")));
	lv_obj_t* row = lv_obj_get_child(lv_obj_find_by_name(loadDialog, "list"), 0);
	ASSERT_NE(row, nullptr);
	EXPECT_STREQ(lv_label_get_text(lv_obj_find_by_name(row, "name")), "No graph");
	EXPECT_EQUAL_SCREENSHOT("customise/load.png")
	tap(middleOf(lv_obj_find_by_name(row, "load")));
	EXPECT_FALSE(shownOnScreen(loadDialog));
	EXPECT_EQ(draftItem("dashboard", "temperature_graph"), nullptr);
	tapToolbar("undo");
	EXPECT_NE(draftItem("dashboard", "temperature_graph"), nullptr);

	// Deleting asks first
	tapToolbar("load");
	row = lv_obj_get_child(lv_obj_find_by_name(loadDialog, "list"), 0);
	tap(middleOf(lv_obj_find_by_name(row, "delete")));
	lv_obj_t* question = TestDialogs::shownNamed("dialog_question");
	ASSERT_NE(question, nullptr);
	tap(middleOf(TestDialogs::find("yes")));
	EXPECT_EQ(TestDialogs::shown(), loadDialog) << "back to the saved layouts";
	EXPECT_FALSE(fs::exists(m_userDir / "saved" / "No graph.json"));
	EXPECT_TRUE(shownOnScreen(lv_obj_find_by_name(loadDialog, "none")));
}

namespace
{
	/** Save an empty page called "Chamber" in slot "user_1" */
	void savePage()
	{
		std::string error;
		ASSERT_TRUE(UI::Xml::Layouts::save(
			{.slot = "user_1", .width = 920, .height = 561, .page = {{.title = "Chamber"}}}, error))
			<< error;
	}
} // namespace

TEST_F(TestCustomiseHome, APageIsAScreenNamedAfterItsSlot)
{
	EXPECT_EQ(UI::findView("user_1"), nullptr);
	savePage();
	ASSERT_NE(UI::findView("user_1"), nullptr);
	EXPECT_TRUE(UI::findView("user_1")->hasFlag(LV_OBJ_FLAG_HIDDEN));

	ASSERT_TRUE(UI::openScreen("user_1"));
	update();
	EXPECT_EQ(UI::getCurrentScreenName(), "user_1");
	EXPECT_NE(UI::Xml::DsLayout::find("user_1"), nullptr);
	UI::home();
	EXPECT_EQ(UI::getCurrentScreenName(), "");
}

TEST_F(TestCustomiseHome, TheOpenPageSurvivesAReload)
{
	savePage();
	ASSERT_TRUE(UI::openScreen("user_1"));
	UI::Xml::reload();
	update();
	ASSERT_NE(UI::findView("user_1"), nullptr);
	EXPECT_EQ(UI::getCurrentScreenName(), "user_1");
}

TEST_F(TestCustomiseHome, DeletingTheOpenPageGoesHome)
{
	savePage();
	ASSERT_TRUE(UI::openScreen("user_1"));
	update();
	std::string error;
	ASSERT_TRUE(UI::Xml::Layouts::removePage("user_1", error)) << error;
	update();
	EXPECT_EQ(UI::findView("user_1"), nullptr);
	EXPECT_EQ(UI::getCurrentScreenName(), "");
	EXPECT_FALSE(UI::findView("dashboard")->hasFlag(LV_OBJ_FLAG_HIDDEN));
}

TEST_F(TestCustomiseHome, AWidgetCanBePlacedOnAPage)
{
	savePage();
	UI::Xml::LayoutEditor& editor = UI::Xml::LayoutEditor::get();
	editor.begin();
	editor.select("user_1", "");
	ASSERT_TRUE(editor.add("temperature_graph").has_value());
	std::string error;
	ASSERT_TRUE(editor.done(error)) << error;
	ASSERT_EQ(UI::Xml::Layouts::find("user_1")->items.size(), 1u);
}

TEST_F(TestCustomiseHome, APageButtonFollowsItsPage)
{
	savePage();
	UI::Xml::Layout sidebar = *UI::Xml::Layouts::find("sidebar");
	sidebar.items.push_back({.id = "mine", .widget = "page_button"});
	std::string error;
	ASSERT_TRUE(UI::Xml::Layouts::save(sidebar, error)) << error;
	update();
	lv_obj_t* button = placed("sidebar", "mine");
	ASSERT_NE(button, nullptr);
	EXPECT_NE(labelWithText(button, "Chamber"), nullptr);

	tap(middleOf(button));
	EXPECT_EQ(UI::getCurrentScreenName(), "user_1");

	UI::Xml::Layout renamed = *UI::Xml::Layouts::find("user_1");
	renamed.page->title = "Warm";
	ASSERT_TRUE(UI::Xml::Layouts::save(renamed, error)) << error;
	EXPECT_NE(labelWithText(button, "Warm"), nullptr);

	ASSERT_TRUE(UI::Xml::Layouts::removePage("user_1", error)) << error;
	EXPECT_NE(labelWithText(button, "Page missing"), nullptr);
}

TEST_F(TestCustomiseHome, APageIsMadeRenamedAndDeletedByTouch)
{
	UI::Xml::Actions::dispatch(m_home->getRootPtr(), "actions.customise.start", "");
	UI::Xml::LayoutEditor& editor = UI::Xml::LayoutEditor::get();
	ASSERT_TRUE(editor.isEditing());
	update();
	const auto press = [](const char* name)
	{
		lv_obj_t* button = TestDialogs::find(name);
		ASSERT_NE(button, nullptr) << name;
		tap(middleOf(button));
		update();
	};

	tapToolbar("pages");
	update();
	press("new_page");
	ASSERT_NE(TestDialogs::shownNamed("page_edit_dialog"), nullptr);
	press("ok"); // No name yet
	ASSERT_NE(TestDialogs::shownNamed("page_edit_dialog"), nullptr);
	lv_obj_t* name = TestDialogs::find("name");
	lv_textarea_set_text(name, "Chamber");
	lv_obj_send_event(name, LV_EVENT_VALUE_CHANGED, nullptr);
	EXPECT_EQUAL_SCREENSHOT("customise/new_page.png")
	press("ok");
	EXPECT_EQ(UI::getCurrentScreenName(), "user_1");
	ASSERT_NE(UI::Xml::Layouts::find("user_1"), nullptr);
	EXPECT_EQUAL_SCREENSHOT("customise/page.png")

	tapToolbar("pages");
	update();
	EXPECT_EQUAL_SCREENSHOT("customise/pages.png")
	press("rename_page");
	name = TestDialogs::find("name");
	lv_textarea_set_text(name, "Warm");
	lv_obj_send_event(name, LV_EVENT_VALUE_CHANGED, nullptr);
	press("ok");
	EXPECT_EQ(UI::Xml::Layouts::find("user_1")->page->title, "Warm");

	tapToolbar("pages");
	update();
	press("delete_page");
	ASSERT_NE(TestDialogs::shown(), nullptr);
	TestDialogs::tap("yes");
	update();
	EXPECT_EQ(UI::Xml::Layouts::find("user_1"), nullptr);
	EXPECT_EQ(UI::getCurrentScreenName(), "");

	tapToolbar("undo");
	update();
	EXPECT_NE(UI::Xml::Layouts::find("user_1"), nullptr);
	tapToolbar("cancel");
	update();
	EXPECT_EQ(UI::findView("user_1"), nullptr);
}

TEST_F(TestCustomiseHome, ThePagesListIsAboutThePageOnScreenWhateverIsSelected)
{
	UI::Xml::Actions::dispatch(m_home->getRootPtr(), "actions.customise.start", "");
	UI::Xml::LayoutEditor& editor = UI::Xml::LayoutEditor::get();
	const auto slot = editor.addPage("Chamber", "");
	ASSERT_TRUE(slot.has_value());
	UI::openScreen(*slot);
	update();
	editor.select("sidebar", editor.draft("sidebar")->items.front().id);
	tapToolbar("pages");
	update();
	lv_obj_t* rename = TestDialogs::find("rename_page");
	ASSERT_NE(rename, nullptr);
	EXPECT_TRUE(lv_obj_is_visible(rename));
	editor.cancel();
}

TEST_F(TestCustomiseHome, AWidgetTakesSeveralRules)
{
	UI::Xml::Actions::dispatch(m_home->getRootPtr(), "actions.customise.start", "");
	UI::Xml::LayoutEditor& editor = UI::Xml::LayoutEditor::get();
	update();
	editor.select("dashboard", "temperature_graph");
	const UI::Xml::WidgetRule hide{.value = "state.status", .test = "eq", .to = "processing", .then = "hide"};
	const UI::Xml::WidgetRule mark{.value = "state.status", .test = "eq", .to = "paused", .then = "warning"};
	const auto rules = [&editor] { return editor.draft("dashboard")->find("temperature_graph")->rules; };

	EXPECT_FALSE(editor.setRule(mark, 1)) << "there is no first one yet";
	ASSERT_TRUE(editor.setRule(hide));
	ASSERT_TRUE(editor.setRule(mark, 1));
	EXPECT_EQ(rules(), (std::vector<UI::Xml::WidgetRule>{hide, mark}));
	ASSERT_TRUE(editor.setRule(std::nullopt, 0));
	EXPECT_EQ(rules(), (std::vector<UI::Xml::WidgetRule>{mark}));
	for (size_t i = 1; i < UI::Xml::LayoutEditor::MAX_RULES; i++)
	{
		ASSERT_TRUE(editor.setRule(hide, i));
	}
	EXPECT_FALSE(editor.setRule(hide, UI::Xml::LayoutEditor::MAX_RULES));
	ASSERT_TRUE(editor.setRule(std::nullopt, 3));
	ASSERT_TRUE(editor.setRule(std::nullopt, 2));

	// In the dialog: two rules, so which one is shown is chosen, and another can be added
	tapToolbar("configure");
	update();
	const auto press = [](const char* name)
	{
		lv_obj_t* button = TestDialogs::find(name);
		ASSERT_NE(button, nullptr) << name;
		tap(middleOf(button));
		update();
	};
	press("rule");
	ASSERT_NE(TestDialogs::shownNamed("rule_dialog"), nullptr);
	EXPECT_EQUAL_SCREENSHOT("customise/rules.png")
	press("add_rule");
	EXPECT_EQ(rules().size(), 2u) << "not until it says everything";
	press("done");
}
