/*
 * DsKeyboard.cpp
 */

#include "DsKeyboard.h"
#include "Debug.h"
#include "Storage.h"
#include "UI/Widgets/WidgetSupport.h"
#include "UI/Widgets/Widgets.h"
#include "lvgl/src/lvgl_private.h" // lv_buttonmatrix_t::button_areas
#include "src/xml/parsers/lv_xml_obj_parser.h"
#include "utils/StorageHelper.h"
#include <algorithm>
#include <array>

namespace UI::Xml
{
	using namespace WidgetSupport;
	using KeyboardKeys::Page;

	namespace
	{
		/** The least room beside a key's text, on each side, in pixels */
		constexpr int32_t KEY_MARGIN = 2;

		/** The nearest text box called `name` around `obj`, or nullptr */
		lv_obj_t* findTextarea(lv_obj_t* obj, const char* name)
		{
			for (lv_obj_t* scope = lv_obj_get_parent(obj); scope != nullptr; scope = lv_obj_get_parent(scope))
			{
				lv_obj_t* found = lv_obj_find_by_name(scope, name);
				if (found != nullptr && lv_obj_check_type(found, &lv_textarea_class))
				{
					return found;
				}
			}
			return nullptr;
		}

		/** Whether `key` types one letter */
		bool isLetter(std::string_view key)
		{
			return key.size() == 1 && ((key[0] >= 'a' && key[0] <= 'z') || (key[0] >= 'A' && key[0] <= 'Z'));
		}
	} // namespace

	DsKeyboard::DsKeyboard(const std::string& name, lv_obj_t* parent)
		: DsKeyboard(name, LvObjRef(parent))
	{
	}

	DsKeyboard::DsKeyboard(const std::string& name, LvObjRef&& parent)
		: LvKeyboard(name, parent)
	{
		lv_obj_t* root = getRootPtr();
		// LVGL's own handling of a key is keyCb()'s to call, for the keys that don't change page
		lv_obj_remove_event_cb(root, lv_keyboard_def_event_cb);
		lv_obj_add_event_cb(root, keyCb, LV_EVENT_VALUE_CHANGED, this);
		lv_obj_add_event_cb(root, releasedCb, LV_EVENT_RELEASED, this);
		lv_obj_add_event_cb(root, releasedCb, LV_EVENT_PRESS_LOST, this);
		lv_obj_add_event_cb(root, fitCb, LV_EVENT_SIZE_CHANGED, this);
		lv_obj_add_event_cb(root, fitCb, LV_EVENT_STYLE_CHANGED, this);
		lv_obj_add_event_cb(root, drawCb, LV_EVENT_DRAW_TASK_ADDED, this);
		lv_obj_add_flag(root, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
		open(Mode::Text);
	}

	void DsKeyboard::registerXml()
	{
		Widgets::add(
			{.name = "ds_keyboard",
			 .extends = "lv_obj",
			 .description = "An on-screen keyboard, its keys as the user has set them under Settings > Keyboard, their "
							"text as large as fits. A `<ds_textarea>` brings it up and "
							"types into it, so it is usually written `hidden=\"true\"`; or, with `textarea`, it always "
							"types into one box. Its OK key raises `ready`.",
			 .example = R"(<ds_keyboard name="serial_keyboard" mode="text_upper" width="100%" height="200"/>)",
			 .attributes = {{"mode",
							 "What is typed: `text` (default), `text_upper` (capitals first), `number`, or `gcode` "
							 "(G-code's letters beside a number pad if the user has that on, else as `text_upper`)"},
							{"textarea",
							 "Always type into the text box of this name: the nearest one around the keyboard, written "
							 "before it"}}},
			xmlCreate,
			xmlApply);
	}

	DsKeyboard::Mode DsKeyboard::modeCalled(std::string_view name)
	{
		return name == "text_upper" ? Mode::TextUpper
			   : name == "number"	? Mode::Number
			   : name == "gcode"	? Mode::Gcode
									: Mode::Text;
	}

	void DsKeyboard::open(lv_obj_t* keyboard, Mode mode)
	{
		auto* ours =
			lv_obj_get_user_data(keyboard) != nullptr ? dynamic_cast<DsKeyboard*>(LvObj::fromPtr(keyboard)) : nullptr;
		if (ours != nullptr)
		{
			ours->open(mode);
			return;
		}
		lv_keyboard_set_mode(keyboard,
							 mode == Mode::Number ? LV_KEYBOARD_MODE_NUMBER
							 : mode == Mode::Text ? LV_KEYBOARD_MODE_TEXT_LOWER
												  : LV_KEYBOARD_MODE_TEXT_UPPER);
	}

	void DsKeyboard::open(Mode mode)
	{
		const std::string_view letters = StorageHelper::getData(ID_KEYBOARD_LETTERS);
		m_options.letters = letters == "qwertz"	  ? KeyboardKeys::Letters::Qwertz
							: letters == "azerty" ? KeyboardKeys::Letters::Azerty
												  : KeyboardKeys::Letters::Qwerty;
		m_options.numberRow = StorageHelper::getData(ID_KEYBOARD_NUMBER_ROW);
		m_options.shift = StorageHelper::getData(ID_KEYBOARD_SHIFT);
		m_options.caseInUse = StorageHelper::getData(ID_KEYBOARD_CASE_IN_USE);
		m_options.popovers = StorageHelper::getData(ID_KEYBOARD_POPOVERS);
		m_options.gcode = mode == Mode::Gcode && StorageHelper::getData(ID_KEYBOARD_GCODE);
		m_options.lettersPage = mode == Mode::Text ? Page::Lower : Page::Locked;
		m_largestText = static_cast<size_t>(std::max(StorageHelper::getData(ID_KEYBOARD_TEXT), 0));
		showPage(mode == Mode::Number ? Page::Number : m_options.gcode ? Page::Gcode : m_options.lettersPage);
	}

	void DsKeyboard::showPage(Page page)
	{
		m_page = page;
		m_typedOnce = false;
		if (KeyboardKeys::isLetters(page))
		{
			m_options.lettersPage = page;
		}
		KeyboardKeys::Keys keys = KeyboardKeys::make(page, m_options);
		lv_obj_t* root = getRootPtr();
		if (const uint32_t selected = lv_buttonmatrix_get_selected_button(root);
			selected != LV_BUTTONMATRIX_BUTTON_NONE && selected >= keys.ctrl.size())
		{
			lv_buttonmatrix_set_selected_button(root, LV_BUTTONMATRIX_BUTTON_NONE);
		}
		// LVGL reads the old map no more once it has the new one, whose buffer moving it keeps
		lv_buttonmatrix_set_map(root, keys.map.data());
		lv_buttonmatrix_set_ctrl_map(root, keys.ctrl.data());
		m_keys = std::move(keys);
		fitText();
	}

	void DsKeyboard::fitText()
	{
		if (m_fitting)
		{
			return;
		}
		m_fitting = true;
		const auto& styles = Themes::getComponentStyles();
		const std::array<const Themes::Style*, 3> sizes = {
			&styles.keyboard_text_large, &styles.keyboard_text_medium, &styles.keyboard_text_small};
		const Themes::Style* chosen = sizes.back();
		for (size_t i = m_largestText; i < sizes.size(); i++)
		{
			lv_style_value_t font;
			if (sizes[i]->getProp(LV_STYLE_TEXT_FONT, &font) == LV_STYLE_RES_FOUND &&
				fits(static_cast<const lv_font_t*>(font.ptr)))
			{
				chosen = sizes[i];
				break;
			}
		}
		if (chosen != m_textStyle)
		{
			if (m_textStyle != nullptr)
			{
				lv_obj_remove_style(getRootPtr(), *m_textStyle, LV_PART_ITEMS);
			}
			lv_obj_add_style(getRootPtr(), *chosen, LV_PART_ITEMS);
			m_textStyle = chosen;
		}
		m_fitting = false;
	}

	bool DsKeyboard::fits(const lv_font_t* font) const
	{
		const auto* matrix = reinterpret_cast<const lv_buttonmatrix_t*>(getRootPtr());
		// A line has room above for accents, which no key has
		const int32_t height = lv_font_get_line_height(font) * 7 / 8;
		size_t key = 0;
		for (const char* text : m_keys.map)
		{
			if (std::string_view(text) == "\n" || *text == '\0')
			{
				continue;
			}
			const lv_area_t& area = matrix->button_areas[key++];
			lv_point_t size;
			lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
			if (size.x + 2 * KEY_MARGIN > lv_area_get_width(&area) || height > lv_area_get_height(&area))
			{
				return false;
			}
		}
		return true;
	}

	void DsKeyboard::drawCb(lv_event_t* e)
	{
		lv_draw_task_t* task = lv_event_get_draw_task(e);
		const lv_draw_label_dsc_t* label = lv_draw_task_get_label_dsc(task);
		if (label == nullptr || label->text == nullptr)
		{
			return;
		}
		const std::string_view text = label->text;
		if (text != "_" && text != "," && text != ".")
		{
			return;
		}
		// The point goes with the comma, whose tail is lower, so that they stay level
		lv_font_glyph_dsc_t glyph;
		if (!lv_font_get_glyph_dsc(label->font, &glyph, text == "_" ? '_' : ',', 0))
		{
			return;
		}
		// LVGL puts the line in the middle of the key; the mark is to end at least a fifth of the key above its edge
		const auto* matrix = reinterpret_cast<const lv_buttonmatrix_t*>(lv_event_get_target_obj(e));
		const int32_t height = lv_area_get_height(&matrix->button_areas[label->base.id1]);
		const int32_t under =
			(height - lv_font_get_line_height(label->font)) / 2 + label->font->base_line + glyph.ofs_y;
		if (const int32_t raise = height / 5 - under; raise > 0)
		{
			lv_area_move(&task->area, 0, -raise);
			lv_area_move(&task->_real_area, 0, -raise);
		}
	}

	void DsKeyboard::keyCb(lv_event_t* e)
	{
		auto* keyboard = static_cast<DsKeyboard*>(lv_event_get_user_data(e));
		lv_obj_t* root = keyboard->getRootPtr();
		const uint32_t button = lv_buttonmatrix_get_selected_button(root);
		const char* text =
			button != LV_BUTTONMATRIX_BUTTON_NONE ? lv_buttonmatrix_get_button_text(root, button) : nullptr;
		if (text == nullptr)
		{
			return;
		}
		const std::string_view key = text;
		if (KeyboardKeys::isCaseKey(key))
		{
			keyboard->showPage(KeyboardKeys::isLetters(keyboard->m_page)
								   ? KeyboardKeys::nextCase(keyboard->m_page, keyboard->m_options.shift)
								   : keyboard->m_options.lettersPage);
			return;
		}
		if (key == KeyboardKeys::SYMBOLS_KEY)
		{
			keyboard->showPage(Page::Symbols);
			return;
		}
		if (key == KeyboardKeys::GCODE_KEY)
		{
			keyboard->showPage(Page::Gcode);
			return;
		}
		if (keyboard->m_page == Page::Once && isLetter(key))
		{
			// The page changes once the key is let go, so that it shows pressed until then
			keyboard->m_typedOnce = true;
		}
		// Last: OK can delete the keyboard
		lv_keyboard_def_event_cb(e);
	}

	void DsKeyboard::releasedCb(lv_event_t* e)
	{
		auto* keyboard = static_cast<DsKeyboard*>(lv_event_get_user_data(e));
		if (keyboard->m_typedOnce)
		{
			keyboard->showPage(Page::Lower);
		}
	}

	void DsKeyboard::fitCb(lv_event_t* e)
	{
		static_cast<DsKeyboard*>(lv_event_get_user_data(e))->fitText();
	}

	void* DsKeyboard::xmlCreate(lv_xml_parser_state_t* state, const char** attrs)
	{
		auto* keyboard = new DsKeyboard(attrOr(attrs, "name", "keyboard"), parentOf(state));
		deleteWith(keyboard->getRootPtr(), keyboard);
		return keyboard->getRootPtr();
	}

	void DsKeyboard::xmlApply(lv_xml_parser_state_t* state, const char** attrs)
	{
		lv_xml_obj_apply(state, attrs);

		lv_obj_t* root = itemOf(state);
		open(root, modeCalled(attrOr(attrs, "mode", "text")));

		if (const char* name = lv_xml_get_value_of(attrs, "textarea"))
		{
			if (lv_obj_t* textarea = findTextarea(root, name))
			{
				lv_keyboard_set_textarea(root, textarea);
			}
			else
			{
				LOG_WARN("<ds_keyboard textarea=\"{:s}\">: no text box of that name before it", name);
			}
		}
	}
} // namespace UI::Xml
