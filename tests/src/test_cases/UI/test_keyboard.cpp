/*
 * test_keyboard.cpp
 *
 * The on-screen keyboard (src/UI/Widgets/Inputs/DsKeyboard.h): what its keys show and type, as its settings have it.
 */

#include "Storage.h"
#include "UI/Styles/Styles.h"
#include "helix_xml.h"
#include "lvgl/src/lvgl_private.h" // lv_buttonmatrix_t::button_areas
#include "test_utils/Touch.h"
#include "test_utils/UiTestSuite.h"
#include "utils/StorageHelper.h"
#include <gtest/gtest.h>
#include <map>
#include <string>
#include <string_view>

class TestKeyboard : public UiTestSuite
{
  protected:
	TestKeyboard() { reset(); }
	~TestKeyboard() override { reset(); }

	/** The settings as DuetScreen comes */
	static void reset()
	{
		StorageHelper::setData(ID_KEYBOARD_LETTERS, "qwerty");
		StorageHelper::setData(ID_KEYBOARD_NUMBER_ROW, true);
		StorageHelper::setData(ID_KEYBOARD_SHIFT, false);
		StorageHelper::setData(ID_KEYBOARD_CASE_IN_USE, true);
		StorageHelper::setData(ID_KEYBOARD_POPOVERS, false);
		StorageHelper::setData(ID_KEYBOARD_GCODE, false);
		StorageHelper::setData(ID_KEYBOARD_TEXT, 0);
	}

	/** A keyboard `width` by `height` for `mode`, typing into box() */
	void open(const char* mode = "text", const char* width = "900", const char* height = "230")
	{
		const char* boxAttrs[] = {"name", "box", nullptr};
		m_box = static_cast<lv_obj_t*>(lv_xml_create(screen.getRootPtr(), "lv_textarea", boxAttrs));
		const char* attrs[] = {
			"name", "test_keyboard", "mode", mode, "width", width, "height", height, "textarea", "box", nullptr};
		m_keyboard = static_cast<lv_obj_t*>(lv_xml_create(screen.getRootPtr(), "ds_keyboard", attrs));
		ASSERT_NE(m_box, nullptr);
		ASSERT_NE(m_keyboard, nullptr);
		lv_obj_update_layout(m_keyboard);
	}

	/** The index of the key showing `text`, or LV_BUTTONMATRIX_BUTTON_NONE */
	uint32_t keyOf(std::string_view text) const
	{
		const auto* matrix = reinterpret_cast<const lv_buttonmatrix_t*>(m_keyboard);
		for (uint32_t i = 0; i < matrix->btn_cnt; i++)
		{
			if (text == lv_buttonmatrix_get_button_text(m_keyboard, i))
			{
				return i;
			}
		}
		return LV_BUTTONMATRIX_BUTTON_NONE;
	}

	/** Whether a key shows `text` */
	bool has(std::string_view text) const { return keyOf(text) != LV_BUTTONMATRIX_BUTTON_NONE; }

	/** Tap the key showing `text` */
	void press(std::string_view text)
	{
		const uint32_t key = keyOf(text);
		ASSERT_NE(key, LV_BUTTONMATRIX_BUTTON_NONE) << "no key " << text;
		// Each key's area is relative to the keyboard
		const lv_area_t& area = reinterpret_cast<const lv_buttonmatrix_t*>(m_keyboard)->button_areas[key];
		lv_area_t on;
		lv_obj_get_coords(m_keyboard, &on);
		TestTouch::tap({on.x1 + (area.x1 + area.x2) / 2, on.y1 + (area.y1 + area.y2) / 2});
	}

	/** What has been typed */
	std::string typed() const { return lv_textarea_get_text(m_box); }

	/** The font of the keys' text */
	const lv_font_t* font() const { return lv_obj_get_style_text_font(m_keyboard, LV_PART_ITEMS); }

	/** The font a style sets */
	static const lv_font_t* fontOf(const UI::Themes::Style& style)
	{
		lv_style_value_t value{};
		style.getProp(LV_STYLE_TEXT_FONT, &value);
		return static_cast<const lv_font_t*>(value.ptr);
	}

	lv_obj_t* m_box = nullptr;
	lv_obj_t* m_keyboard = nullptr;
};

TEST_F(TestKeyboard, CapitalsKeyShowsTheLettersInUse)
{
	open();
	EXPECT_TRUE(has("q"));
	EXPECT_TRUE(has("abc"));
	EXPECT_FALSE(has("ABC"));
	press("abc");
	EXPECT_TRUE(has("Q"));
	EXPECT_TRUE(has("ABC"));
	press("Q");
	press("W");
	EXPECT_EQ(typed(), "QW") << "capitals stay on";
	press("ABC");
	press("q");
	EXPECT_EQ(typed(), "QWq");
}

TEST_F(TestKeyboard, CapitalsKeyCanShowTheNextLetters)
{
	StorageHelper::setData(ID_KEYBOARD_CASE_IN_USE, false);
	open();
	EXPECT_TRUE(has("q"));
	EXPECT_TRUE(has("ABC"));
	press("ABC");
	EXPECT_TRUE(has("Q"));
	EXPECT_TRUE(has("abc"));
}

TEST_F(TestKeyboard, CapitalsKeyCanWorkAsShift)
{
	StorageHelper::setData(ID_KEYBOARD_SHIFT, true);
	open();
	// Once: one capital
	press("abc");
	EXPECT_TRUE(has("Abc"));
	press("1");
	EXPECT_TRUE(has("Q")) << "a digit doesn't use it up";
	press("Q");
	EXPECT_TRUE(has("abc"));
	press("w");
	EXPECT_EQ(typed(), "1Qw");

	// Twice: capitals until pressed again
	press("abc");
	press("Abc");
	EXPECT_TRUE(has("ABC"));
	press("E");
	press("R");
	EXPECT_EQ(typed(), "1QwER");
	press("ABC");
	EXPECT_TRUE(has("q"));
}

TEST_F(TestKeyboard, SymbolsGoBackToTheLettersInUse)
{
	open("text_upper");
	EXPECT_TRUE(has("Q"));
	press("1#");
	press("$");
	EXPECT_EQ(typed(), "$");
	press("ABC");
	EXPECT_TRUE(has("Q"));
}

TEST_F(TestKeyboard, LettersAndNumberRowAsSet)
{
	StorageHelper::setData(ID_KEYBOARD_LETTERS, "azerty");
	StorageHelper::setData(ID_KEYBOARD_NUMBER_ROW, false);
	open();
	EXPECT_LT(keyOf("a"), keyOf("z"));
	EXPECT_LT(keyOf("z"), keyOf("q"));
	EXPECT_FALSE(has("1"));
	for (char c = 'a'; c <= 'z'; c++)
	{
		EXPECT_TRUE(has(std::string(1, c))) << c;
	}
}

TEST_F(TestKeyboard, GcodeHasKeysOfItsOwnIfSet)
{
	open("gcode");
	EXPECT_FALSE(has("G1"));
	EXPECT_TRUE(has("W")) << "off, it is typed on capitals";
	lv_obj_delete(m_keyboard);
	lv_obj_delete(m_box);

	StorageHelper::setData(ID_KEYBOARD_GCODE, true);
	open("gcode");
	for (const char* key : {"G", "2", "8", " ", "X"})
	{
		press(key);
	}
	EXPECT_EQ(typed(), "G28 X");
	EXPECT_FALSE(has("W"));
	press("ABC");
	EXPECT_TRUE(has("W")) << "the other letters are a key away";
	press("G1");
	EXPECT_FALSE(has("W"));
}

TEST_F(TestKeyboard, NumbersHaveOnlyTheirKeys)
{
	open("number");
	press("4");
	press(".");
	press("2");
	press(LV_SYMBOL_BACKSPACE);
	EXPECT_EQ(typed(), "4.");
	press("+/-");
	EXPECT_EQ(typed(), "-4.");
	EXPECT_FALSE(has("q"));
}

TEST_F(TestKeyboard, TextIsTheLargestThatFits)
{
	const auto& styles = UI::Themes::getComponentStyles();
	open();
	EXPECT_EQ(font(), fontOf(styles.keyboard_text_large));

	// Keys too small for it: smaller, and large again with room
	lv_obj_set_size(m_keyboard, 300, 110);
	lv_obj_update_layout(m_keyboard);
	EXPECT_EQ(font(), fontOf(styles.keyboard_text_small));
	lv_obj_set_size(m_keyboard, 900, 230);
	lv_obj_update_layout(m_keyboard);
	EXPECT_EQ(font(), fontOf(styles.keyboard_text_large));
}

TEST_F(TestKeyboard, TextNoLargerThanSet)
{
	StorageHelper::setData(ID_KEYBOARD_TEXT, 1);
	open();
	EXPECT_EQ(font(), fontOf(UI::Themes::getComponentStyles().keyboard_text_medium));
}

TEST_F(TestKeyboard, OnlyKeysThatTypeAreEnlarged)
{
	StorageHelper::setData(ID_KEYBOARD_POPOVERS, true);
	open();
	EXPECT_TRUE(lv_buttonmatrix_has_button_ctrl(m_keyboard, keyOf("q"), LV_BUTTONMATRIX_CTRL_POPOVER));
	EXPECT_FALSE(lv_buttonmatrix_has_button_ctrl(m_keyboard, keyOf("abc"), LV_BUTTONMATRIX_CTRL_POPOVER));
	EXPECT_FALSE(lv_buttonmatrix_has_button_ctrl(m_keyboard, keyOf(LV_SYMBOL_BACKSPACE), LV_BUTTONMATRIX_CTRL_POPOVER));
}

TEST_F(TestKeyboard, MarksKeepOffTheEdgeOfALowKey)
{
	open("text", "900", "186");			  // As low as Settings > Keyboard makes it
	std::map<std::string, int32_t> under; // How far above its key's edge each mark ends
	lv_obj_add_flag(m_keyboard, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
	const auto record = [](lv_event_t* e)
	{
		lv_draw_task_t* task = lv_event_get_draw_task(e);
		const lv_draw_label_dsc_t* label = lv_draw_task_get_label_dsc(task);
		if (label == nullptr || label->text == nullptr ||
			std::string_view("_,.").find(label->text) == std::string::npos)
		{
			return;
		}
		lv_font_glyph_dsc_t glyph;
		ASSERT_TRUE(lv_font_get_glyph_dsc(label->font, &glyph, static_cast<uint32_t>(label->text[0]), 0));
		const lv_obj_t* keyboard = lv_event_get_target_obj(e);
		const auto* matrix = reinterpret_cast<const lv_buttonmatrix_t*>(keyboard);
		const int32_t edge = keyboard->coords.y1 + matrix->button_areas[label->base.id1].y2;
		const int32_t end = task->area.y1 + lv_font_get_line_height(label->font) - label->font->base_line - glyph.ofs_y;
		(*static_cast<std::map<std::string, int32_t>*>(lv_event_get_user_data(e)))[label->text] = edge - end;
	};
	lv_obj_add_event_cb(m_keyboard, record, LV_EVENT_DRAW_TASK_ADDED, &under);
	lv_obj_invalidate(m_keyboard);
	lv_refr_now(nullptr);
	ASSERT_EQ(under.size(), 3u);
	for (const auto& [mark, room] : under)
	{
		EXPECT_GE(room, 5) << mark;
	}
}
