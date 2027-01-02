# Writing a plugin

A plugin adds widgets, pages, themes, fonts, icons and macros to a screen. It is a folder of XML and JSON files, packed into one `.dsplugin` file and installed from a USB drive. It has no code of its own: what it does is send G-code, so anything with logic goes in a macro.

This guide builds [examples/plugins/hello](../examples/plugins/hello): a button that runs a macro, on the dashboard and on a page of its own.

## The folder

```
hello/
  manifest.json
  components/hello_card.xml    what the widget looks like and does
  widgets/hello_card.json      how the widget is offered and set up
  layouts/page.json            a page
  macros/hello.g               copied to the printer
```

Only `manifest.json` has a fixed name and place. Start from a copy of the example, and pick an id: lower-case letters, digits and `-`. The folder has that name, and **every component, widget, page, theme and icon set is called `<id>` or starts with `<id>_`**, so that plugins can't clash. A plugin that breaks this is refused whole.

## The manifest

```json
{
  "id": "hello",
  "name": "Hello",
  "version": "1.0",
  "author": "Your name",
  "description": "A button for the dashboard and a page, to start your own plugin from.",
  "license": "MIT",
  "homepage": "https://github.com/you/hello",
  "ui_api": "1.1",
  "components": ["components/*.xml"],
  "widgets": ["widgets/*.json"],
  "layouts": ["layouts/*.json"]
}
```

`ui_api` is the version of the UI your plugin needs. Say `1.0` unless you have pages or rules, which need `1.1`. A screen with an older one refuses to install the plugin. `version` is required to pack it, and is how the screen tells a newer file from an older one.

`name`, `version`, `author`, `description`, `license` and `homepage` are shown before the plugin is installed, and afterwards by its **Details** button under *Settings > Plugins*, where the homepage is also a QR code to open on a phone (a web address of up to 200 characters). `license` and `homepage` are the same fields a DWC plugin's `plugin.json` has, and like `author` and `description` are optional.

`components`, `widgets`, `layouts`, `themes`, `fonts` and `icons` list files, with one `*` wildcard; a `**` folder before the file name searches every folder below.

## A component

The XML that draws the widget. Its name is its file name.

```xml
<!--
  A button that runs the plugin's macro.

  Props:    label  the text on it
-->
<component>
	<api>
		<prop name="label" type="string" default="Say hello"/>
	</api>
	<view extends="lv_obj" width="100%" height="100%" scrollable="false">
		<style name="pad_zero"/>
		<ds_button name="button" text="$label" width="100%" height="100%">
			<action trigger="clicked" name="actions.gcode.send" arg="M98 P&quot;0:/macros/hello/hello.g&quot;"/>
		</ds_button>
	</view>
</component>
```

The root is a plain `lv_obj`, which fills the rectangle it is placed in. `api` lists what the user can change, used as `$label`. An `action` says what a touch does: `actions.gcode.send` sends its `arg`. A plugin may not use `actions.system`.

See [Writing XML](XML_UI.md#writing-xml) for the elements, and the [UI API reference](XML_UI_API.md) for every name, data value and action there is. To show a value from the printer, bind to it, e.g. `bind_text="om.state.status"`. The [starter example](../examples/plugins/starter) has a slider, a switch and a status light.

## A widget

The widget file, named like the component, is what puts it in the list shown when customising. Tapping it there previews your component with the default settings and size, so give defaults that look right with nothing set up.

```json
{
  "component": "hello_card",
  "title": "Hello button",
  "description": "Runs the Hello macro",
  "category": "Hello",
  "icon": "send.png",
  "slots": ["dashboard", "hello"],
  "size": {"default": [180, 89], "min": [88, 89]},
  "settings": [
    {"name": "label", "kind": "text", "title": "Label", "default": "Say hello", "max_length": 24}
  ]
}
```

`slots` is where it can go: `dashboard`, and any page's slot. Sizes are in pixels. Each entry in `settings` is a prop of the component that the user can change on the screen; see [Writing a widget](XML_UI.md#writing-a-widget) for the kinds. You don't need a widget file for a component you only use inside another.

## A page

A layout with a `page` entry is a page, with a sidebar button to open it. It can place your widgets and any built-in one; their ids and settings are in the [UI API reference](XML_UI_API.md).

```json
{
  "format": 1,
  "slot": "hello",
  "kind": "free",
  "width": 920,
  "height": 561,
  "page": {"title": "Hello", "icon": "send.png"},
  "items": [
    {"id": "button", "widget": "hello_card", "x": 0, "y": 0, "w": 225, "h": 90},
    {"id": "log", "widget": "console_log", "x": 0, "y": 100, "w": 920, "h": 461}
  ]
}
```

A plugin's layouts must all be pages, and none may lock a widget. The screen is 920 × 561 here; it is scaled to other shapes.

An item can hide itself, or be marked, by the printer's state. This hides it while printing:

```json
"rules": [{"value": "state.status", "test": "eq", "to": "processing", "then": "hide"}]
```

The easiest way to lay a page out is on a screen or the simulator: add a page under *Customise*, arrange it, save the layout under a name, and copy the items from that file.

## Macros

Every file under `macros/` is copied to `0:/macros/<id>/` on the printer when the plugin is installed, so run them by their full path, as the button above does.

```gcode
; What the button runs
M117 "Hello from a plugin"
```

If the printer is busy or not connected at the time, *Settings > Plugins > Copy macros* copies them later. The screen records what it writes, and offers to delete it when the plugin is removed.

## Try it on a PC

Copy the folder to `var/ui-plugins/hello/` and start the [simulator](devel/SIMULATOR.md). It rebuilds as you save a file it has loaded; after fixing a plugin that was refused, save its `manifest.json` too. A plugin that is refused shows a warning with the file and line, and says why under *Settings > Plugins*. An unknown XML attribute is only logged, so read the log when something has no effect.

## Pack and install

```
python scripts/pack_plugin.py examples/plugins/hello
```

This writes `hello-1.0.dsplugin`. Copy it to a USB drive, plug that into the screen, and tap **Install** under *Settings > Plugins*. A package is at most 16 MiB and 500 files, without links.

To release a change, raise `version` in the manifest, pack again and install the new file over the old. The user's own changes to your page are kept.

## When it is refused

| Message is about | Fix |
| --- | --- |
| the id | Lower-case letters, digits and `-`, and the same as the folder's name |
| a name already in use, or not starting with the id | Rename the file, slot or theme to `<id>_something` |
| `ui_api` | Ask for a version the screen has, or update the screen |
| `actions.system` | Remove it: plugins may not use it |
| a layout that isn't a page | Give it a `page` entry, or leave it out |

## More to copy

- [starter](../examples/plugins/starter): widgets with settings, a theme and a macro
- [chamber](../examples/plugins/chamber), [service](../examples/plugins/service) and [monitor](../examples/plugins/monitor): pages with rules
- [nxt](../examples/plugins/nxt): three pages of widgets of its own that read a CNC's `global` values and run its macros, each page also laid out for portrait
- [Themes](XML_UI.md#themes): what a theme can set
- [Bundles](XML_UI.md#bundles): the full rules for fonts, icons and loading
