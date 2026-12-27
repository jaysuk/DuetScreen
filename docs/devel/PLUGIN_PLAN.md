# Plugin implementation plan

How to build what [the plugin proposal](PLUGINS.md) describes, informed by [the Lua experiment](LUA_SPIKE.md). Built so far: steps 1 to 5 (the plugin folder, installing from USB, the Settings page, macros, and a packing script with an example widget pack), on a branch each, from `feat/plugin-folder` to `feat/plugin-starter`, then step 7 on `feat/widget-rules` and step 6 on `feat/user-pages`. None of it has run on a real screen.

## What is assumed

- Plugins install from a USB drive in the USB-A port.
- Plugins start as XML only: widgets, pages, themes, fonts, icons and macros. Lua comes later, and only if real plugins need it.
- Page editing and conditions, which a screen version of Flexible Layouts needs, are built into DuetScreen.
- The experiment's code is not merged. What is wanted from it is written again, with its tests.

## Rules that shape the work

From [AGENTS.md](../../AGENTS.md): framework changes are agreed with the maintainer before they go upstream; tests come first; each commit is one change that builds and passes on its own; existing code is reused or moved, never duplicated; docs change with the code. Each step below is its own branch from `dev`.

## Step 0: before building

| Task | Why | Done when |
| --- | --- | --- |
| Put the design to the maintainer | Steps 1, 6, 7 and 8 change the XML UI engine, a public, versioned API. Disagreement found late means carrying a fork | An answer on the questions at the end |
| Offer the theme work (`feat/bundle-theme-assets`, 3 commits) | It is finished, small and a fair test of how changes are received | Pull request merged or declined |
| Fix the screen image build | It failed building glibc (no rule to make `elf/interp.c`), so nothing can yet be built for the screen | An image boots on the screen |

## Part 1: installable XML plugins

| Step | Work | Reuses | Tests show | Size |
| --- | --- | --- | --- | --- |
| 1. Plugin folder | Load `/boot/ui-plugins/<id>/` after the built-in bundle, before user bundles. Refuse a plugin whose names lack the `<id>_` prefix or that uses `actions.system.*`. `SAFE_MODE` turns plugins off | `Bundles` loader | Load order; both refusals; a bad plugin leaves the screen working | Small |
| 2. Install from USB | Offer `.dsplugin` files in the USB file dialog. Check, confirm, unpack to a temporary folder, rename, reload | Move the tar reading out of `UpgradeHelper` into a shared reader used by both | Paths leaving the folder, links, truncated and oversized archives are refused; an interrupted install leaves the old version | Medium |
| 3. Manage | *Settings > Plugins*: list, enable, disable, remove, and why one didn't load | Settings pages, load issues | Each action survives a restart | Medium |
| 4. Macros | Upload a plugin's macros on install, offer to delete them on removal | `Connection::writeFile`, upload progress | Waits while printing over USB and UART; a failed upload is reported and can be retried | Small |
| 5. Widget pack | A packing script, then your first plugin: sliders, toggles, progress bars, status lights, macro grid | `ds_slider`, `ds_toggle`, `ds_bar`, the widget catalogue | It installs on a real screen from a drive | Medium |

**Milestone:** a plugin you made, installed on your screen from a USB drive. Keep a list of everything step 5 could not do. It decides what happens in part 3.

## Part 2: what Flexible Layouts needs from DuetScreen

Planned in detail in [User pages and widget rules](PAGES_AND_RULES.md), which builds step 7 before step 6.

| Step | Work | Notes | Size |
| --- | --- | --- | --- |
| 6. Pages | Pages listed in layout files and not fixed in `home.xml`; create, name, reorder and delete them under *Customise*; plugins can add one | The hardest step: home screen, sidebar buttons, navigation and saved layouts all assume a fixed set. Needs its own design first | Large |
| 7. Conditions | Show, hide or recolour a placed widget by an object model value | Reuse the XML expression engine. Picking a value on a small screen needs design | Medium to large |

Groups and tabs of widgets, and overlapping or shaped buttons, are left out until the rest is in use.

## Part 3: Lua, only if wanted

Start only if the step 5 list contains things that XML, macros and part 2 cannot do.

| Step | Work | Open problem | Size |
| --- | --- | --- | --- |
| 8a. Runtime | Vendor Lua as a submodule; sandbox and one thread per script, as in the experiment; run ThreadSanitizer | A stuck thread cannot be killed: cap how many may be stuck, then stop starting that plugin | Medium |
| 8b. Data | A plugin declares the object model paths it reads, so the screen fetches them | Where the declaration lives | Medium |
| 8c. Values and actions | A widget binds to values a script sets and calls its functions | Which actions a script may call | Medium |
| 8d. Building widgets | A script creates and changes controls | The largest unknown. Prototype before committing to an API | Large |
| 8e. Network | HTTP requests with timeouts | Which addresses a script may reach, and what it can leak | Large |

## Risks

| Risk | What limits it |
| --- | --- |
| The maintainer declines a step | Step 0, and keeping each step small enough to carry in a fork |
| A plugin makes the screen unusable | Refuse bad plugins at load, `SAFE_MODE`, disable from settings |
| A plugin sends harmful G-code | Confirmation before install. It cannot be filtered |
| `/boot` fills up or is corrupted by power loss | Size limits, unpack then rename; measure free space in step 2 |
| The screen is too slow for larger plugins | Test each step on hardware, which needs step 0's image |

## Questions for the maintainer

1. Are a plugin folder, name prefixes and `.dsplugin` install from USB acceptable, and at which `ui_api` version?
2. Would pages defined in layouts be accepted, or is a fixed set of pages intentional?
3. Are conditions on placed widgets wanted?
4. Is scripting something the project would take at all?
