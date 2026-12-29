/*
 * KeyboardKeys.cpp
 */

#include "KeyboardKeys.h"
#include <array>

namespace UI::Xml::KeyboardKeys
{
	namespace
	{
		/** The capitals key's text for small letters, a capital for one letter, and capitals */
		constexpr const char* LOWER_KEY = "abc";
		constexpr const char* ONCE_KEY = "Abc";
		constexpr const char* LOCKED_KEY = "ABC";

		/** The text of the key for each printable ASCII character: LVGL keeps pointers to them */
		const char* textOf(char c)
		{
			static const auto s_texts = []
			{
				std::array<std::array<char, 2>, 128> texts{};
				for (size_t i = 0; i < texts.size(); i++)
				{
					texts[i][0] = static_cast<char>(i);
				}
				return texts;
			}();
			return s_texts[static_cast<unsigned char>(c) & 0x7f].data();
		}

		/** The three rows of letters of an arrangement */
		struct Rows
		{
			std::string_view top;
			std::string_view middle;
			std::string_view bottom;
		};

		Rows rowsOf(Letters letters)
		{
			switch (letters)
			{
			case Letters::Qwertz:
				return {.top = "qwertzuiop", .middle = "asdfghjkl", .bottom = "yxcvbnm"};
			case Letters::Azerty:
				return {.top = "azertyuiop", .middle = "qsdfghjklm", .bottom = "wxcvbn'"};
			case Letters::Qwerty:
				break;
			}
			return {.top = "qwertyuiop", .middle = "asdfghjkl", .bottom = "zxcvbnm"};
		}

		const char* caseText(Page page)
		{
			return page == Page::Locked ? LOCKED_KEY : page == Page::Once ? ONCE_KEY : LOWER_KEY;
		}

		/** Builds a page a key at a time */
		class Builder
		{
		  public:
			explicit Builder(const Options& options)
				: m_options(options)
			{
			}

			/** A key that types, `width` wide in shares of its row */
			void type(const char* text, int width = 1) { key(text, width | popover()); }

			/** A key that types, in the colour of those that don't, for what isn't a letter or digit */
			void side(const char* text) { key(text, 1 | popover() | LV_BUTTONMATRIX_CTRL_CHECKED); }

			/** A key that edits, again and again while it is held */
			void edit(const char* text, int width) { key(text, width | LV_BUTTONMATRIX_CTRL_CHECKED); }

			/** A key that does something once, as it is let go */
			void act(const char* text, int width)
			{
				key(text, width | static_cast<int>(LV_KEYBOARD_CTRL_BUTTON_FLAGS));
			}

			/** A key for each of `characters` */
			void typeEach(std::string_view characters, int width = 1)
			{
				for (const char c : characters)
				{
					type(textOf(c), width);
				}
			}

			/** As typeEach(), with side() */
			void sideEach(std::string_view characters)
			{
				for (const char c : characters)
				{
					side(textOf(c));
				}
			}

			/** End the row */
			void row() { m_keys.map.push_back("\n"); }

			/** The last row: putting the keyboard away, the space bar between the arrows, and OK */
			Keys finish(bool gcodeKey)
			{
				act(LV_SYMBOL_KEYBOARD, 2);
				if (gcodeKey)
				{
					act(GCODE_KEY.data(), 2);
				}
				edit(LV_SYMBOL_LEFT, 2);
				type(" ", 6);
				edit(LV_SYMBOL_RIGHT, 2);
				act(LV_SYMBOL_OK, 2);
				return end();
			}

			/** The page, whose last row is made */
			Keys end()
			{
				m_keys.map.push_back("");
				return std::move(m_keys);
			}

		  private:
			int popover() const { return m_options.popovers ? static_cast<int>(LV_BUTTONMATRIX_CTRL_POPOVER) : 0; }

			void key(const char* text, int ctrl)
			{
				m_keys.map.push_back(text);
				m_keys.ctrl.push_back(static_cast<lv_buttonmatrix_ctrl_t>(ctrl));
			}

			const Options& m_options;
			Keys m_keys;
		};

		Keys letters(Page page, const Options& options)
		{
			Builder keys(options);
			const auto typeRow = [&](std::string_view row, int width)
			{
				for (const char c : row)
				{
					const bool capital = page != Page::Lower && c >= 'a' && c <= 'z';
					keys.type(textOf(capital ? static_cast<char>(c - 'a' + 'A') : c), width);
				}
			};
			const Rows rows = rowsOf(options.letters);
			if (options.numberRow)
			{
				keys.typeEach("1234567890");
				keys.row();
			}
			keys.act(SYMBOLS_KEY.data(), 5);
			typeRow(rows.top, 4);
			keys.edit(LV_SYMBOL_BACKSPACE, 7);
			keys.row();
			keys.act(caseText(options.caseInUse ? page : nextCase(page, options.shift)), 6);
			typeRow(rows.middle, 3);
			keys.edit(LV_SYMBOL_NEW_LINE, 7);
			keys.row();
			keys.sideEach("_-");
			typeRow(rows.bottom, 1);
			keys.sideEach(".,:");
			keys.row();
			return keys.finish(options.gcode);
		}

		Keys symbols(const Options& options)
		{
			Builder keys(options);
			keys.typeEach("1234567890");
			keys.edit(LV_SYMBOL_BACKSPACE, 2);
			keys.row();
			keys.act(caseText(options.lettersPage), 2);
			keys.typeEach("+&/*=%!?#<>");
			keys.row();
			keys.typeEach("\\@$(){}[];\"'");
			keys.row();
			return keys.finish(options.gcode);
		}

		Keys number(const Options& options)
		{
			Builder keys(options);
			keys.typeEach("123");
			keys.act(LV_SYMBOL_KEYBOARD, 2);
			keys.row();
			keys.typeEach("456");
			keys.act(LV_SYMBOL_OK, 2);
			keys.row();
			keys.typeEach("789");
			keys.edit(LV_SYMBOL_BACKSPACE, 2);
			keys.row();
			keys.type("+/-");
			keys.typeEach("0.");
			keys.edit(LV_SYMBOL_LEFT, 1);
			keys.edit(LV_SYMBOL_RIGHT, 1);
			return keys.end();
		}

		Keys gcode(const Options& options)
		{
			Builder keys(options);
			keys.typeEach("GXYZE");
			keys.typeEach("789");
			keys.edit(LV_SYMBOL_BACKSPACE, 1);
			keys.row();
			keys.typeEach("MABCU");
			keys.typeEach("456");
			keys.side("-");
			keys.row();
			keys.typeEach("TFSPR");
			keys.typeEach("123");
			keys.side(".");
			keys.row();
			keys.typeEach("DHIJK");
			keys.side(":");
			keys.type("0");
			keys.side("\"");
			keys.edit(LV_SYMBOL_NEW_LINE, 1);
			keys.row();
			keys.act(LV_SYMBOL_KEYBOARD, 2);
			keys.act(LOCKED_KEY, 2);
			keys.edit(LV_SYMBOL_LEFT, 1);
			keys.type(" ", 5);
			keys.edit(LV_SYMBOL_RIGHT, 1);
			keys.act(LV_SYMBOL_OK, 2);
			return keys.end();
		}
	} // namespace

	Keys make(Page page, const Options& options)
	{
		switch (page)
		{
		case Page::Symbols:
			return symbols(options);
		case Page::Number:
			return number(options);
		case Page::Gcode:
			return gcode(options);
		case Page::Lower:
		case Page::Once:
		case Page::Locked:
			break;
		}
		return letters(page, options);
	}

	Page nextCase(Page page, bool shift)
	{
		if (page == Page::Lower)
		{
			return shift ? Page::Once : Page::Locked;
		}
		return page == Page::Once ? Page::Locked : Page::Lower;
	}

	bool isCaseKey(std::string_view key)
	{
		return key == LOWER_KEY || key == ONCE_KEY || key == LOCKED_KEY;
	}

	bool isLetters(Page page)
	{
		return page == Page::Lower || page == Page::Once || page == Page::Locked;
	}
} // namespace UI::Xml::KeyboardKeys
