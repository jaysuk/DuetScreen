# Questions

Decisions that are the maintainer's, recorded when they came up while the maintainer wasn't there (see [AGENTS.md](../../AGENTS.md#questions-to-the-maintainer)). Each is numbered after the last one and gives its context, the options, the answer assumed, and how difficult that answer is to implement and how fragile it would be. Once answered, a question moves to [DECISIONS.md](DECISIONS.md).

## 1. How should user bundles bring fonts, icons and theme names?

Context: bundles could add themes, but not typefaces or icons, and a user theme was listed as `theme.id.<name>`.

Options: (a) `fonts` and `icons` file lists in the manifest, like `themes`, and a `title` attribute on `<theme>`; (b) fixed `fonts/` and `icons/` folders that are picked up without being listed; (c) leave these to the built-in assets.

Assumed: (a), plus `typeface` and `icon_set` attributes on `<theme>`, selected when the user picks the theme and kept until they choose others. `ui_api` is left at 1.0. Older firmware ignores the new keys, so whether this should raise the minor version is also the maintainer's call.

Difficulty: small; done on this branch. Fragility: low. A typeface stays loaded until restart, so removing a font file takes effect only then.
