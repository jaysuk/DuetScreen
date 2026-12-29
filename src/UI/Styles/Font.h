/*
 * Font.h
 *
 *  Created on: 2025-10-23
 *      Author: Andy Everitt
 */

#pragma once

#include "lvgl/lvgl.h"
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace UI::FontManager
{
	class Font
	{
	  public:
		Font(const lv_font_t* font = LV_FONT_DEFAULT);
		~Font();

		Font(const Font&) = delete;
		Font& operator=(const Font&) = delete;

		Font(Font&& other) noexcept;
		Font& operator=(Font&& other) noexcept;

		const lv_font_t* get() const { return m_font; }

	  private:
		const lv_font_t* m_font = nullptr;
	};

	void init();

	/**
	 * Load a font file (.ttf or .bin) as a typeface named after the file. Loading the same file again does nothing.
	 * A typeface stays loaded until the program ends, as styles may be using it.
	 *
	 * @param path The font file
	 * @return Nothing, or why the font wasn't added
	 */
	[[nodiscard]] std::expected<void, std::string> addFont(const std::filesystem::path& path);

	/** Make the stored typeface the active one if it is loaded, without redrawing: for before the themes are built. */
	void restoreStoredTypeface();

	/**
	 * Make a font of a typeface, with LVGL's symbols (LV_SYMBOL_*) in the size nearest it.
	 *
	 * @param typeface A loaded typeface, or several separated by commas, each for what the ones before lack
	 * @param size Its size in pixels
	 * @param style Its weight or LV_FREETYPE_FONT_STYLE_*
	 * @return The font; LVGL's default font if there is no such typeface
	 */
	Font createFont(const std::string& typeface, uint32_t size, uint32_t style = LV_FREETYPE_FONT_STYLE_NORMAL);

	const std::vector<std::string>& getLoadedFontNames();
	bool isFontLoaded(const std::string& name);
	const std::string& getActiveTypefaceName();
	void setActiveTypeface(const std::string& name);
} // namespace UI::FontManager
