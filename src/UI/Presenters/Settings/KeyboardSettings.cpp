/*
 * KeyboardSettings.cpp
 */

#include "KeyboardSettings.h"
#include "Debug.h"
#include "Storage.h"
#include "UI/Xml/Data/SettingsSource.h"
#include "i18n/i18n.h"
#include "utils/StorageHelper.h"
#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace UI::KeyboardSettings
{
	namespace
	{
		/** A USB keyboard layout: XKB layout code and variant */
		struct KeyboardLayout
		{
			std::string_view name;		   // Shown, in the layout's own language, so not translated
			std::string_view code;		   // XKB layout
			const char* variant = nullptr; // XKB variant, or none
		};

		/** The keyboard layouts offered */
		constexpr std::array KEYBOARD_LAYOUTS = {
			KeyboardLayout{.name = "US (QWERTY)", .code = "us"},
			KeyboardLayout{.name = "UK (QWERTY)", .code = "gb"},
			KeyboardLayout{.name = "Deutsch (QWERTZ)", .code = "de"},
			KeyboardLayout{.name = "Français (AZERTY)", .code = "fr"},
			KeyboardLayout{.name = "Español", .code = "es"},
			KeyboardLayout{.name = "Italiano", .code = "it"},
			KeyboardLayout{.name = "Svenska", .code = "se"},
			KeyboardLayout{.name = "Norsk", .code = "no"},
			KeyboardLayout{.name = "Dansk", .code = "dk"},
			KeyboardLayout{.name = "Nederlands", .code = "nl"},
			KeyboardLayout{.name = "Português", .code = "pt"},
			KeyboardLayout{.name = "Polski", .code = "pl"},
			KeyboardLayout{.name = "Čeština", .code = "cz"},
			KeyboardLayout{.name = "US Dvorak", .code = "us", .variant = "dvorak"},
		};

		/** The arrangements of the on-screen keyboard's letters, as stored; in capitals, as shown */
		constexpr std::array<std::string_view, 3> LETTERS = {"qwerty", "qwertz", "azerty"};

		/** How large the on-screen keyboard's text may be, in ID_KEYBOARD_TEXT order */
		constexpr std::array<std::string_view, 3> TEXT_SIZES = {
			"settings.keyboard.text_options.largest",
			"settings.keyboard.text_options.medium",
			"settings.keyboard.text_options.small",
		};

		/** How high it is, in ID_KEYBOARD_HEIGHT order */
		constexpr std::array<std::string_view, 3> HEIGHTS = {
			"settings.keyboard.height_options.low",
			"settings.keyboard.height_options.standard",
			"settings.keyboard.height_options.tall",
		};

		/** What its capitals key shows, in ID_KEYBOARD_CASE_IN_USE order */
		constexpr std::array<std::string_view, 2> CASE_KEY = {
			"settings.keyboard.case_key_options.next",
			"settings.keyboard.case_key_options.in_use",
		};

		/** The translations of `keys`, one per line, as a setting's options are written */
		template <size_t N>
		std::string translated(const std::array<std::string_view, N>& keys)
		{
			std::vector<std::string> names;
			for (const auto key : keys)
			{
				names.push_back(_(key));
			}
			return Xml::Settings::lines(names);
		}

		/** Add a setting that is on or off, stored as `key` */
		void addSwitch(const char* name, const char* description, const StorageKey<bool>& key)
		{
			Xml::Settings::add({.name = name,
								.description = description,
								.read = [&key] { return StorageHelper::getData(key) ? 1 : 0; },
								.write = [&key](int32_t on) { StorageHelper::setData(key, on != 0); }});
		}

		/** Add a setting that is the index of one of the options at `keys`, stored as `key` */
		template <size_t N>
		void addIndex(const char* name,
					  const char* description,
					  const StorageKey<int32_t>& key,
					  const std::array<std::string_view, N>& keys)
		{
			Xml::Settings::add(
				{.name = name,
				 .description = description,
				 .read = [&key]
				 { return std::clamp<int32_t>(StorageHelper::getData(key), 0, static_cast<int32_t>(N) - 1); },
				 .write =
					 [&key](int32_t index)
				 {
					 if (index >= 0 && static_cast<size_t>(index) < N)
					 {
						 StorageHelper::setData(key, index);
					 }
				 },
				 .options = [&keys] { return translated(keys); }});
		}

		/** Use `layout` for every USB keyboard */
		void applyKeyboardLayout(const KeyboardLayout& layout)
		{
#if LV_USE_EVDEV && LV_EVDEV_XKB
			struct xkb_rule_names names = {.rules = nullptr,
										   .model = "pc105",
										   .layout = layout.code.data(),
										   .variant = layout.variant,
										   .options = nullptr};
			lv_indev_t* indev = nullptr;
			while ((indev = lv_indev_get_next(indev)) != nullptr)
			{
				if (lv_indev_get_type(indev) == LV_INDEV_TYPE_KEYPAD)
				{
					lv_evdev_set_keymap(indev, names);
				}
			}
#else
			UNUSED(layout);
#endif
		}
	} // namespace

	void registerAll()
	{
		Xml::Settings::add({.name = "keyboard_letters",
							.description = "Index of how the on-screen keyboard's letters are arranged",
							.read =
								[]
							{
								const auto* it = std::ranges::find(
									LETTERS, std::string_view(StorageHelper::getData(ID_KEYBOARD_LETTERS)));
								return it != LETTERS.end() ? static_cast<int32_t>(it - LETTERS.begin()) : 0;
							},
							.write =
								[](int32_t index)
							{
								if (index >= 0 && static_cast<size_t>(index) < LETTERS.size())
								{
									StorageHelper::setData(ID_KEYBOARD_LETTERS, LETTERS[static_cast<size_t>(index)]);
								}
							},
							.options = [] { return Xml::Settings::lines({"QWERTY", "QWERTZ", "AZERTY"}); }});
		Xml::Settings::add(
			{.name = "keyboard_case_key",
			 .description =
				 "What the on-screen keyboard's capitals key shows: 0 the letters it changes to, 1 those in use",
			 .read = [] { return StorageHelper::getData(ID_KEYBOARD_CASE_IN_USE) ? 1 : 0; },
			 .write = [](int32_t index) { StorageHelper::setData(ID_KEYBOARD_CASE_IN_USE, index != 0); },
			 .options = [] { return translated(CASE_KEY); }});
		addSwitch("keyboard_shift",
				  "1 if the on-screen keyboard's capitals key is for one letter, and pressed twice for more",
				  ID_KEYBOARD_SHIFT);
		addIndex(
			"keyboard_text", "Index of how large the on-screen keyboard's text may be", ID_KEYBOARD_TEXT, TEXT_SIZES);
		addIndex("keyboard_height",
				 "How high the on-screen keyboard is: 0 low, 1 standard, 2 tall",
				 ID_KEYBOARD_HEIGHT,
				 HEIGHTS);
		addSwitch(
			"keyboard_number_row", "1 if the on-screen keyboard has digits above its letters", ID_KEYBOARD_NUMBER_ROW);
		addSwitch("keyboard_popovers", "1 if a key pressed is shown above the finger", ID_KEYBOARD_POPOVERS);
		addSwitch("keyboard_gcode",
				  "1 if G-code is typed on keys of its own: the letters it uses beside a number pad",
				  ID_KEYBOARD_GCODE);
		Xml::Settings::add({.name = "keyboard_layout",
							.description = "Index of the USB keyboard layout in use",
							.read =
								[]
							{
								const std::string_view code = StorageHelper::getData(ID_KEYBOARD_LAYOUT);
								for (size_t i = 0; i < KEYBOARD_LAYOUTS.size(); i++)
								{
									if (KEYBOARD_LAYOUTS[i].code == code)
									{
										return static_cast<int32_t>(i);
									}
								}
								return 0;
							},
							.write =
								[](int32_t index)
							{
								if (index < 0 || static_cast<size_t>(index) >= KEYBOARD_LAYOUTS.size())
								{
									return;
								}
								const KeyboardLayout& layout = KEYBOARD_LAYOUTS[static_cast<size_t>(index)];
								StorageHelper::setData(ID_KEYBOARD_LAYOUT, layout.code);
								applyKeyboardLayout(layout);
							},
							.options =
								[]
							{
								std::vector<std::string> names;
								for (const auto& layout : KEYBOARD_LAYOUTS)
								{
									names.emplace_back(layout.name);
								}
								return Xml::Settings::lines(names);
							}});
	}
} // namespace UI::KeyboardSettings
