/*
 * KeyboardKeys.h
 *
 * The keys of <ds_keyboard> (DsKeyboard.h): which are on each of its pages, in the form LVGL's button matrix takes.
 */

#pragma once

#include "lvgl/lvgl.h"
#include <string_view>
#include <vector>

namespace UI::Xml::KeyboardKeys
{
	/** What a keyboard shows */
	enum class Page
	{
		Lower,	 ///< Small letters
		Once,	 ///< Capitals, for one letter (Options::shift)
		Locked,	 ///< Capitals, until changed
		Symbols, ///< Digits and symbols
		Number,	 ///< Digits only
		Gcode	 ///< The letters G-code uses beside a number pad
	};

	/** How the letters are arranged; their order is the setting's */
	enum class Letters
	{
		Qwerty, ///< As in English
		Qwertz, ///< As in German
		Azerty	///< As in French
	};

	/** How the keyboard's pages are made */
	struct Options
	{
		Letters letters = Letters::Qwerty; ///< How the letters are arranged
		bool numberRow = true;			   ///< Digits above the letters
		bool shift = false;				   ///< The capitals key is for one letter first, and stays on pressed again
		bool caseInUse = false;			   ///< The capitals key shows the letters in use, not those it changes to
		bool popovers = false;			   ///< A key pressed is shown above the finger
		bool gcode = false;				   ///< The other pages have a key back to the G-code page
		Page lettersPage = Page::Lower;	   ///< The page of letters the symbols go back to
	};

	/** A page's keys, as lv_buttonmatrix_set_map() and lv_buttonmatrix_set_ctrl_map() take them */
	struct Keys
	{
		std::vector<const char*> map;			  ///< Each key's text, "\n" between rows, "" at the end
		std::vector<lv_buttonmatrix_ctrl_t> ctrl; ///< Each key's width and flags
	};

	/** The key that opens the symbols */
	inline constexpr std::string_view SYMBOLS_KEY = "1#";
	/** The key that opens the G-code page */
	inline constexpr std::string_view GCODE_KEY = "G1";

	/**
	 * The keys of @p page.
	 *
	 * @param page The page
	 * @param options How it is made
	 * @return Its keys; their texts are never freed
	 */
	Keys make(Page page, const Options& options);

	/**
	 * The page after @p page when its capitals key is pressed.
	 *
	 * @param page A page of letters
	 * @param shift Whether capitals are for one letter first (Options::shift)
	 * @return Another page of letters
	 */
	Page nextCase(Page page, bool shift);

	/** Whether @p key is the capitals key, whatever it shows. */
	bool isCaseKey(std::string_view key);

	/** Whether @p page is one of letters, small or capital. */
	bool isLetters(Page page);
} // namespace UI::Xml::KeyboardKeys
