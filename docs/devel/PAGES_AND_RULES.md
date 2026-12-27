# User pages and widget rules (plan)

A plan for steps 6 and 7 of [the plugin plan](PLUGIN_PLAN.md): pages the user makes, and widgets that hide or stand out according to the printer's state. They are what a screen version of [Flexible Layouts](https://github.com/jaysuk/Flexible-Layouts) needs from DuetScreen itself. Both are built (step 7 on `feat/widget-rules`, step 6 on `feat/user-pages`) and neither has run on a screen. Both change the XML UI's public files, so they need the maintainer's agreement before going upstream.

## Order

Build rules (step 7) first. It is smaller, needs nothing from pages, and touches one part of the UI. Pages change navigation, the sidebar, the editor and saved layouts. The step numbers are kept so the other documents still match.

Before either, try the plugin build on a screen. Both steps add to what has not yet run on hardware.

## Step 7: widget rules

### What the user gets

In *Customise*, a selected widget's **Settings** dialog has a **Rule** button, rather than a toolbar button, so that the toolbar, already ten buttons wide, does not grow. A rule reads "when *value* *is / is not / is above / is below* *something*, *hide the widget / mark it as a warning / mark it as an error*". A widget has up to four rules: it hides if any that hides applies, and an error frame wins over a warning. A rule can't hide a locked widget, so the E-stop and Settings stay on screen.

### Format

A new optional key on a layout item:

```json
{"id": "fan1", "widget": "fan", "x": 0, "y": 0, "w": 367, "h": 95,
 "rules": [{"value": "state.status", "test": "ne", "to": "processing", "then": "hide"}]}
```

`value` is an object model path, `test` is `eq`, `ne`, `gt` or `lt`, and `then` is `hide`, `warning` or `error`. It is a list so more rules can be added without a new format. `format` stays 1: firmware without rules ignores the key, but drops it if the user saves that layout there. Raising `format` instead would make older firmware reject the whole layout.

### How it works

The rules are evaluated in C++ by `<ds_layout>`, not with the XML expression engine as the plugin plan first said: that engine compares integers only, and rules need text (`state.status`) and decimals (temperatures). Each rule takes the value's text subject from `OmBindings::subject()`, which also makes the screen fetch that part of the object model, and observes it. `gt` and `lt` compare as numbers, `eq` and `ne` as numbers when both sides are numbers and as text otherwise.

A rule with no value to test (not connected, no such heater, not a number) does nothing, so the widget shows. While customising, rules are not applied, and a widget with one carries a small mark.

`warning` and `error` add a border in the theme's colour for that meaning, as two new styles in `base.xml`.

### Choosing a value on the screen

Typing an object model path is the last resort. The dialog offers a list (printer status, each heater's temperature, each fan's speed, each sensor, each general purpose output, whether each axis is homed) built from what the printer reports now, and **Other** to type a path. The test and the effect are choices. The value compared with is picked from a list where the values are known (printer status) and typed otherwise.

### Commits

| Commit | Work | Tests show |
| --- | --- | --- |
| 7.1 | `rules` read, written and repaired in `Layout`; dropped from locked items | Round trip; a bad rule is removed and reported; a locked item can't have one |
| 7.2 | Evaluate them in `DsLayout` | Each test and effect; text and decimals; a missing value shows the widget; rules follow model changes; off while customising |
| 7.3 | `LayoutEditor::setRule()`, with undo | Undo and cancel |
| 7.4 | The Rules dialog, translations, documentation | Choosing a rule by touch |

Size: medium. 7.4 is the largest part.

## Step 6: user pages

### What the user gets

In *Customise*, **New page** asks for a name and an icon, adds an empty page and puts its button in the sidebar. The page is edited like the dashboard and takes the same widgets. Pages can be renamed and deleted. A button's order is changed by dragging it along the sidebar, as now.

### Format

A page is a free layout with a `page` object. There is no separate list of pages.

```json
{"format": 1, "slot": "user_1", "kind": "free", "width": 920, "height": 561,
 "page": {"title": "Chamber", "icon": "control.png"},
 "items": []}
```

The user's pages are saved in the local bundle like any layout. Deleting one deletes its file, after asking.

### How it works

| Part | Change |
| --- | --- |
| `Layout`, `LayoutStore` | Keep `page`; list the pages; delete one. *Reset* on a page with no bundled default empties it |
| Views | `home.xml` lists its pages by hand. C++ adds a view per page beside them, showing one generic component holding `<ds_layout slot="…">`, registered under the slot's name, so `actions.navigation.open` and the back button work unchanged |
| Widgets | A widget that fits `dashboard` also fits a page |
| Sidebar | One new widget, `page_button`, with a `row` setting listing the pages, built on `sidebar_page_button` |
| Customise | It now goes to the home screen first: it must stay on the current page, and the toolbar needs a way to switch page, because a tap on a sidebar button selects the button |
| Saved layouts | Loading one brings back pages it holds that no longer exist |

A button whose page has gone shows as missing, as a widget that isn't installed does.

### Room in the sidebar

The sidebar already holds five buttons and the E-stop in 600 pixels, and its buttons share the height. The plan caps user pages at three and checks on a screen that eight buttons can be tapped comfortably. If they can't, the choice is a scrolling sidebar or a page switcher on the dashboard.

### Pages from a plugin

A plugin may then have layouts, but only page layouts whose `slot` is its `id` or starts with `<id>_`, with no locked widgets and no system actions. A widget that isn't installed shows as missing. The user can change one and reset it, and removing the plugin removes it: the user's changes are kept on the card, unread, until it is installed again. This replaces the "`pages` list in the manifest" in the proposal.

### Commits

| Commit | Work | Tests show |
| --- | --- | --- |
| 6.1 | `page` in layout files; list and delete | Round trip; a bad page object; delete survives a restart |
| 6.2 | Create the views from the pages; rebuild on change and reload | Open by name; back and home; the open page survives a reload; deleting the open page goes home |
| 6.3 | Widgets fit pages; `page_button` | Placing a widget; a button to a missing page |
| 6.4 | New, rename and delete under *Customise*; switch page while editing | The whole flow by touch, with cancel and undo |
| 6.5 | Saved layouts with pages | Load after the page was deleted |
| 6.6 | Plugin pages | Accepted and refused slots; removal |

Size: large. 6.2 and 6.4 carry the risk, so 6.2 starts with a spike on creating and destroying views while navigation holds them.

Whether creating and deleting a page can be undone with *Undo* and *Cancel*, like other edits, has to be settled in 6.4. The plan is that *Cancel* undoes both.

## Left out

Rules combined with "and", groups and tabs of widgets, overlapping or shaped widgets, and importing `.dwclayout.json` files.
