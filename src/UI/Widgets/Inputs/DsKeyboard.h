/*
 * DsKeyboard.h
 *
 * <ds_keyboard>: DuetScreen's on-screen keyboard (LVGL's, with its own keys: KeyboardKeys.h) in XML, made as the user
 * has set it under Settings > Keyboard. Its attributes are in registerXml().
 */

#pragma once

#include "KeyboardKeys.h"
#include "UI/Lvgl/LvKeyboard.h"
#include "UI/Styles/Styles.h"
#include "helix_xml.h"
#include <string>
#include <string_view>

namespace UI::Xml
{
	/** The on-screen keyboard: its pages of keys, and which of them it shows. */
	class DsKeyboard : public LvKeyboard
	{
	  public:
		/** What is to be typed, which picks the page it opens on */
		enum class Mode
		{
			Text,	   ///< Any text, small letters first
			TextUpper, ///< Any text, capitals first
			Number,	   ///< A number
			Gcode	   ///< G-code: its own page if the user has that on, else as TextUpper
		};

		/** Create a keyboard inside `parent` */
		DsKeyboard(const std::string& name, lv_obj_t* parent);

		/** Register `<ds_keyboard>` with the XML engine */
		static void registerXml();

		/**
		 * The mode called @p name in XML.
		 *
		 * @param name `text`, `text_upper`, `number` or `gcode`
		 * @return The mode; Mode::Text for any other name
		 */
		static Mode modeCalled(std::string_view name);

		/**
		 * Open @p keyboard for @p mode: a `<ds_keyboard>` as the user has it set now, or a plain `<lv_keyboard>`.
		 *
		 * @param keyboard Any LVGL keyboard
		 * @param mode What is to be typed
		 */
		static void open(lv_obj_t* keyboard, Mode mode);

	  private:
		/** Pass a temporary C++ wrapper for `parent` to LvKeyboard, which only uses it during construction */
		DsKeyboard(const std::string& name, LvObjRef&& parent);

		/** Read the settings and show the first page for @p mode. */
		void open(Mode mode);

		/** Show @p page. */
		void showPage(KeyboardKeys::Page page);

		/** Draw the keys' text in the largest style, of those the user's setting allows, that fits every key. */
		void fitText();

		/** Whether every key's text fits it in @p font. */
		bool fits(const lv_font_t* font) const;

		/** A key's text is about to be drawn: raise a mark low on the line (`_`, `,`, `.`) off the edge of the key. */
		static void drawCb(lv_event_t* e);

		/** A key was pressed: change page if it does that, else leave it to LVGL. */
		static void keyCb(lv_event_t* e);

		/** A key was let go: small letters again after a capital for one letter. */
		static void releasedCb(lv_event_t* e);

		/** The keys changed size, or the theme its fonts: fit the text again. */
		static void fitCb(lv_event_t* e);

		/** `<ds_keyboard>` create callback: create the C++ keyboard, deleted with its widget */
		static void* xmlCreate(lv_xml_parser_state_t* state, const char** attrs);

		/** `<ds_keyboard>` apply callback: lv_obj attributes, then the keyboard's own */
		static void xmlApply(lv_xml_parser_state_t* state, const char** attrs);

		KeyboardKeys::Options m_options;						 ///< The settings, as when it was opened
		KeyboardKeys::Page m_page = KeyboardKeys::Page::Lower; ///< The page shown
		KeyboardKeys::Keys m_keys;								 ///< Its keys, which LVGL points into
		bool m_typedOnce = false;								 ///< The capital for one letter has been typed
		size_t m_largestText = 0;								 ///< The largest text allowed: 0 large, 1 medium, 2 small
		const Themes::Style* m_textStyle = nullptr;				 ///< The text style on the keys, or nullptr
		bool m_fitting = false;									 ///< In fitText(), whose own change is no news
	};
} // namespace UI::Xml
