/*
 * KeyboardSettings.h
 *
 * The settings of the Keyboard page (settings_keyboard.xml): the on-screen keyboard's keys, and the layout of USB
 * keyboards. Each is declared once, in registerAll(), and published as source.settings.<name>
 * (src/UI/Xml/Data/SettingsSource.h); actions.settings.set changes it.
 */

#pragma once

namespace UI::KeyboardSettings
{
	/** Add the settings. Call once, before the XML UI starts. */
	void registerAll();
} // namespace UI::KeyboardSettings
