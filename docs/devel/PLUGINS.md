# Plugins (proposal)

Status: the XML plugins described here are built, with pages and widget rules; scripting is not. The extension points still need the maintainer's agreement before they go upstream. To write a plugin, see [Writing a plugin](../PLUGIN_GUIDE.md).

## Aim

Install an add-on on the screen from a USB drive in its USB-A port, with no computer, network or Duet Web Control needed. An add-on can bring widgets, pages, themes, fonts and icons, and the macros it calls, and can be turned off or removed on the screen.

## What a plugin is

A plugin is a [UI bundle](../XML_UI.md#bundles) in one file, plus the means to install and manage it. It runs no code of its own: logic stays in macros on the printer (or a DSF plugin on an SBC), which publish values the bundle shows from the object model.

## The plugin file

A gzipped tar archive named `<id>-<version>.dsplugin`:

```
manifest.json                    the bundle manifest, plus author and description
components/  widgets/  themes/  fonts/  icons/
macros/                          macros for the printer, if any
```

The extension is not `.tar.gz`, so a plugin is never offered as a screen update: **Files → USB drive** treats every `.tar.gz` as one.

## Installing

1. Plug the drive in, open **Files → USB drive** and tap the plugin. It is the same dialog that offers to update the screen or upload a file.
2. The screen reads the archive all the way through and checks it: it is whole, it has a manifest for this `ui_api`, no path leaves the plugin's folder, and it is within the size limits. If not, the dialog says why.
3. The dialog shows the name, author, version and description, lists the macros it will copy to the printer, and warns that a plugin can send G-code. If the plugin is already installed it shows both versions.
4. On **Install**, the files are unpacked to a temporary folder and renamed to `/boot/ui-plugins/<id>/` when complete, so a drive pulled out or a power cut leaves the old version or none.
5. Macros are uploaded to `0:/macros/<id>/`. Over USB and UART this waits until the printer is idle, as other uploads do.
6. The UI reloads. The drive can then be removed.

The screen already reads `.tar.gz` archives with zlib to check an update before installing it, and already uploads files from a drive to the printer. Unpacking is the new part.

## Managing

A **Settings → Plugins** page lists what is installed, with each plugin's version and whether it loaded, and offers enable, disable and remove. **Details** shows the rest of what the plugin's manifest says: its description, author, licence, macros and web page, the last as a QR code too, as the screen has no browser. Removing one asks whether to delete its macros from the printer too.

Plugins load after the built-in bundle and before the user's own bundles, so a user's files still win. `SAFE_MODE` turns plugins off too. A font stays loaded until the screen restarts, so removing a plugin with a font takes full effect then.

## What a plugin may not do

- Replace a built-in component, or another plugin's: every component and widget name starts with `<id>_`. Changing the built-in UI stays the job of a user bundle.
- Use `actions.system.*`: a plugin whose XML names one is not installed. Whether an action's name can be put together at run time, getting round this check, has to be settled before relying on it.
- Write anywhere but its own folders on the screen and the printer.
- Restrict G-code: it can't usefully be filtered, which is why the user is asked first.

## Test case: a screen version of Flexible Layouts

[Flexible Layouts](https://github.com/jaysuk/Flexible-Layouts) is a DWC plugin that lets the user build their own interface. It does that with its own code, which a plugin on the screen can't bring. So a screen version is two things: additions to DuetScreen's own editor, and a plugin of widgets.

The screen already has, under *Settings › Display › Customise*: free placing and resizing of widgets on the dashboard, sidebar and status bar, snapping, undo, widget settings, gauges for any object model value, G-code buttons, text, and layouts saved by name.

| Flexible Layouts feature | On the screen | Where it belongs |
| --- | --- | --- |
| Sliders, toggles, steppers, progress bars, status lights, macro grids, heater tiles | The elements to build them appear to exist (`ds_slider`, `ds_toggle`, `ds_bar`, `ds_list`); untested | Widget plugin |
| Button colour, icon, confirm before sending | G-code button has only a label and G-code | Widget plugin for colour and icon; confirm needs checking |
| Create, name, reorder and delete pages | Not there: the user can't add pages | DuetScreen |
| Show, hide or recolour a widget by an object model condition | Not there for placed widgets | DuetScreen |
| Groups and tabs of widgets | Not there: widgets don't hold other widgets | DuetScreen |
| Export and import one page or widget | Whole layouts only, and only on the screen | DuetScreen (to and from USB) |
| Non-rectangular and overlapping buttons | Not there: rectangles may not overlap | DuetScreen, a large change; leave out at first |
| Webcam, web embeds, HTTP buttons | No way to do them from XML | DuetScreen, or leave out |
| Config backup, TLS setup, G-code editor, firmware browsing, CAM | Poor fit for a small touch screen | Leave in DWC |

Suggested order: a widget plugin first, as it needs only stages 1 and 2 below and shows what XML can't do; then user pages, then conditions, in DuetScreen.

Reading a `.dwclayout.json` into a screen layout is possible only for the widgets both have, and positions would have to be worked out again for 1024x600. It is not proposed.

## Stages

| Stage | What | Depends on |
| --- | --- | --- |
| 1 | A plugin folder on the screen: its own load root, name prefixes and the `system.*` rule. Tried by copying files by hand | Nothing |
| 2 | Install from USB: check, confirm, unpack | Stage 1 |
| 3 | The settings page: list, enable, disable, remove | Stage 1 |
| 4 | Macros: upload on install, delete on removal | Stage 2 |
| 5 | Pages: a `pages` list in the manifest (component, title, icon), added after the built-in ones | Stage 1 |
| 6 | A packing script and an example plugin | Stage 2 |
| Later | Translations in plugins | |

## Things to know

- The USB-A port is also one of the two ports the Duet can be connected to. A screen connected that way needs the Duet moved to USB-C, or a USB hub, to take a drive.
- `/boot` has to have room for plugins and be safe to write while the screen may lose power. Check before stage 2.

## Questions for the maintainer

- Are bundle pages and name prefixes acceptable additions to the UI API, and at which `ui_api` version?
- Should macros ship in the plugin and be uploaded by the screen, or be left for the user to install?
