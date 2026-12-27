# Example plugins

Each folder is one plugin. Pack one with `scripts/pack_plugin.py examples/plugins/<name>`, copy the `.dsplugin` file to a USB drive, and install it on the screen from **Files > USB drive**.

| Plugin | What it shows |
| --- | --- |
| `starter` | Widgets of its own (slider, switch, status light, button grid), a theme and a macro |
| `chamber` | A page made of built-in widgets, with a rule that hides the preheat button while printing |
| `service` | A page of buttons that run the plugin's macros, hidden while printing, with the console |
| `monitor` | A page to watch a print, with a rule that marks the speed when it is above 100% |

A page plugin adds its page but no sidebar button, which is the user's to add: *Settings > Customise*, tap a sidebar button, **Add**, **Page button**, then its **Settings** to choose the page. Each also has a dashboard widget, **Open <page>**, that does the same.

The macros move the printer and heat it. Read them before installing, and change them to suit the machine.
