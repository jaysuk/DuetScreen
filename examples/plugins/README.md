# Example plugins

Each folder is one plugin. Pack one with `scripts/pack_plugin.py examples/plugins/<name>`, copy the `.dsplugin` file to a USB drive, and install it on the screen from **Settings > Plugins**.

| Plugin | What it shows |
| --- | --- |
| `hello` | The smallest one, built step by step in [Writing a plugin](../../docs/PLUGIN_GUIDE.md) |
| `starter` | Widgets of its own (slider, switch, status light, button grid), a theme and a macro |
| `chamber` | A page made of built-in widgets, with a rule that hides the preheat button while printing |
| `service` | A page of buttons that run the plugin's macros, hidden while printing, with the console |
| `monitor` | A page to watch a print, with a rule that marks the speed when it is above 100% |
| `nxt` | Four pages for a CNC mill running Millennium Machines' NXT: probing, work offsets, the machine, probe results, service, tools and setup. See [its README](nxt/README.md) |

Installing a page plugin adds its page and a sidebar button for it, while the sidebar has fewer than three page buttons. To add one later: *Settings > Customise*, tap a sidebar button, **Add**, **Page button**, then its **Settings** to choose the page. The `chamber`, `service` and `monitor` plugins also have a dashboard widget, **Open <page>**.

The macros move the machine, and can heat it or start its spindle. Read them before installing, and change them to suit the machine.
