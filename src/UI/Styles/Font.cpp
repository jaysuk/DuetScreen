/*
 * Font.cpp
 *
 *  Created on: 2025-10-23
 *      Author: Andy Everitt
 */

#include "Font.h"
#include "Debug.h"
#include "Theme.h"
#include "UI/Styles/Styles.h"
#include "utils/StorageHelper.h"
#include <filesystem>
#include <fmt/format.h>
#include <map>

#define FONTS_FOLDER ASSETS_FOLDER "fonts/"
#define FONT_MANAGER_STATIC_BOLD 0

namespace UI::FontManager
{
	static lv_font_manager_t* s_fontManager = nullptr;
	static std::vector<std::string> s_loadedFontNames;
	static std::string s_activeTypeface;
	static std::map<std::string, std::filesystem::path> s_fontPaths; // Where each loaded typeface came from

	Font::Font(const lv_font_t* font)
		: m_font(font)
	{
		ZoneScoped;
	}

	Font::~Font()
	{
		ZoneScoped;
		if (m_font && m_font != LV_FONT_DEFAULT && s_fontManager)
		{
			lv_font_manager_delete_font(s_fontManager, const_cast<lv_font_t*>(m_font));
			m_font = nullptr;
		}
	}

	Font::Font(Font&& other) noexcept
		: m_font(other.m_font)
	{
		ZoneScoped;
		other.m_font = nullptr;
	}

	Font& Font::operator=(Font&& other) noexcept
	{
		ZoneScoped;
		if (this != &other)
		{
			if (m_font && m_font != LV_FONT_DEFAULT && s_fontManager)
			{
				lv_font_manager_delete_font(s_fontManager, const_cast<lv_font_t*>(m_font));
			}
			m_font = other.m_font;
			other.m_font = nullptr;
		}
		return *this;
	}

	/**
	 * @brief Load all fonts from the fonts directory
	 */
	void init()
	{
		ZoneScoped;
		LOG_INFO("Initializing Font Manager...");
		s_fontManager = lv_font_manager_create(8);

		// Error codes: a font that can't be looked at (a failing SD card) is left out, not a crash at startup
		std::error_code ec;
		for (auto it = std::filesystem::directory_iterator(FONTS_FOLDER, ec);
			 !ec && it != std::filesystem::directory_iterator();
			 it.increment(ec))
		{
			std::error_code typeError;
			if (!it->is_regular_file(typeError))
			{
				continue;
			}
			const auto& path = it->path();
			if (path.extension() != ".bin" && path.extension() != ".ttf")
			{
				LOG_VERBOSE("Skipping unsupported font file: {:s}", path.filename().c_str());
				continue;
			}
			if (auto added = addFont(path); !added)
			{
				LOG_ERROR("Failed to load font: {:s}: {:s}", path.c_str(), added.error());
			}
		}
		if (ec)
		{
			LOG_ERROR("Couldn't read all of {:s}: {:s}", FONTS_FOLDER, ec.message());
		}

		restoreStoredTypeface();
	}

	std::expected<void, std::string> addFont(const std::filesystem::path& path)
	{
		ZoneScoped;
		if (!s_fontManager)
		{
			return std::unexpected("the font manager isn't running");
		}
		const std::string name = path.stem().string();
		if (const auto it = s_fontPaths.find(name); it != s_fontPaths.end())
		{
			if (it->second == path)
			{
				return {};
			}
			return std::unexpected(fmt::format("there is already a typeface called '{:s}'", name));
		}

		std::error_code ec;
		if (!std::filesystem::is_regular_file(path, ec))
		{
			return std::unexpected("can't be read");
		}
		const lv_font_class_t* fontClass = nullptr;
		if (path.extension() == ".bin")
		{
			fontClass = &lv_binfont_font_class;
		}
		else if (path.extension() == ".ttf")
		{
			fontClass = &lv_freetype_font_class;
		}
		else
		{
			return std::unexpected("a font is a .ttf or .bin file");
		}
		if (!lv_font_manager_add_src(s_fontManager, name.c_str(), path.c_str(), fontClass))
		{
			return std::unexpected("isn't a font that can be loaded");
		}

		LOG_VERBOSE("Loaded font: {:s}", name);
		s_loadedFontNames.push_back(name);
		s_fontPaths.emplace(name, path);
		return {};
	}

	void restoreStoredTypeface()
	{
		ZoneScoped;
		std::string stored(StorageHelper::getData(ID_FONT));
		if (isFontLoaded(stored))
		{
			s_activeTypeface = stored;
		}
	}

	/** The font whose symbols (LV_SYMBOL_*) go with text of `size`: typefaces have none of their own */
	static const lv_font_t* symbolsFor(uint32_t size)
	{
		return size >= 28 ? &lv_font_montserrat_28 : size >= 20 ? &lv_font_montserrat_20 : LV_FONT_DEFAULT;
	}

	Font createFont(const std::string& typeface, uint32_t size, uint32_t style)
	{
		ZoneScoped;
		if (!s_fontManager)
		{
			LOG_ERROR("Font manager not initialized");
			return nullptr;
		}

#if FONT_MANAGER_STATIC_BOLD
		// Choose the best available face variant based on style
		std::string chosenName = typeface;
		const bool wantBold = (style & LV_FREETYPE_FONT_STYLE_BOLD) != 0;
		if (wantBold)
		{
			std::string boldName = typeface + "-Bold";
			if (isFontLoaded(boldName))
			{
				chosenName = boldName;
			}
			else
			{
				std::string regularName = typeface + "-Regular";
				if (isFontLoaded(regularName))
				{
					chosenName = regularName;
				}
				else if (!isFontLoaded(typeface))
				{
					// Neither bold nor regular (nor base) loaded, fall back to default
					return LV_FONT_DEFAULT;
				}
			}
		}
		else
		{
			std::string regularName = typeface + "-Regular";
			if (isFontLoaded(regularName))
			{
				chosenName = regularName;
			}
			else if (!isFontLoaded(typeface))
			{
				// Neither regular nor base loaded, fall back to default
				return LV_FONT_DEFAULT;
			}
		}

		Font font(lv_font_manager_create_font(
			s_fontManager, chosenName.c_str(), LV_FREETYPE_FONT_RENDER_MODE_BITMAP, size, style, LV_FONT_KERNING_NONE));
		if (!font.get())
		{
			LOG_ERROR("Failed to create font '{:s}' with size {}", chosenName, size);
		}
#else
		lv_font_t* font = lv_font_manager_create_font(
			s_fontManager, typeface.c_str(), LV_FREETYPE_FONT_RENDER_MODE_BITMAP, size, style, LV_FONT_KERNING_NONE);
		if (!font)
		{
			LOG_ERROR("Failed to create font '{:s}' with size {}", typeface, size);
			return LV_FONT_DEFAULT;
		}
		// LVGL ends the fallbacks with the default font, whose symbols are one size
		lv_font_t* last = font;
		while (last->fallback != nullptr && last->fallback != LV_FONT_DEFAULT &&
			   last->fallback != &lv_font_montserrat_20 && last->fallback != &lv_font_montserrat_28)
		{
			last = const_cast<lv_font_t*>(last->fallback);
		}
		last->fallback = symbolsFor(size);
#endif
		return font;
	}

	const std::vector<std::string>& getLoadedFontNames()
	{
		ZoneScoped;
		return s_loadedFontNames;
	}

	bool isFontLoaded(const std::string& name)
	{
		ZoneScoped;
		return std::find(s_loadedFontNames.begin(), s_loadedFontNames.end(), name) != s_loadedFontNames.end();
	}

	const std::string& getActiveTypefaceName()
	{
		ZoneScoped;
		return s_activeTypeface;
	}

	void setActiveTypeface(const std::string& name)
	{
		ZoneScoped;
		if (name == s_activeTypeface)
		{
			return;
		}

		if (!isFontLoaded(name))
		{
			LOG_ERROR("Font '{:s}' not loaded, cannot set as active typeface", name);
			return;
		}
		LOG_DBG("Setting typeface to '{:s}'", name);

		s_activeTypeface = name;
		Themes::setTypeface(name);

		lv_obj_refresh_style(lv_screen_active(), LV_PART_ANY, LV_STYLE_PROP_ANY);

		StorageHelper::setData(ID_FONT, s_activeTypeface);
		LOG_INFO("Active typeface set to '{:s}'", name);
	}
} // namespace UI::FontManager
