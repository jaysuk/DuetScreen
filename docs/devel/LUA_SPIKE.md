# Lua scripting experiment

A throwaway experiment to answer whether plugins could run Lua on the screen safely. It is not meant to be merged; its code is on the branch `spike/lua-widget`. It goes with the [plugin proposal](PLUGINS.md).

## What was built

- `src/Script/Sandbox`: one interpreter per script, with a memory cap (256 KiB), a time limit per call (20 ms), and only the `string`, `table` and `math` libraries plus `printer(path)` and `gcode(text)`. Loading code, coroutines, metatables, `xpcall`, files and the system are not there.
- `src/Script/ScriptRunner`: each script on a thread of its own, at a lower priority. Nothing waits for it: the screen asks for `update()` to run and collects the text and G-code later.
- `src/Script/LuaPresenter`: a view from a user bundle shows what a script's `update()` returns, run again when the object model changes.
- Lua 5.4.8 from [lua.org](https://www.lua.org/ftp/lua-5.4.8.tar.gz), unpacked into `libraries/lua/` (not committed; the build needs it there). Its SHA-256, `4f18ddae154e793e46eeab727c59ef1c0c0c2b744e7b94219710d76f530629ae`, matches Buildroot's.

## Results

The full test suite passes (628 tests, 17 of them the experiment's, `--filter TestLua`), in a Release build on an x86-64 PC.

| Question | Result |
| --- | --- |
| Is an endless loop stopped? | Yes, at 20 ms, also when the script catches the error with `pcall` |
| Is runaway memory or recursion refused? | Yes, the script gets an error and stays under its cap |
| Are files and the system out of reach? | The names tested are `nil`. This is not a security review |
| Memory for a small script | About 13 KiB, steady over 10,000 calls |
| Time for a small update | About 0.4 µs |
| Size of Lua's code | About 230 KB on x86-64 with `-O2` |
| Can one script freeze the screen? | Yes on the UI thread; not on its own thread |
| From asking for an update to having its result, across threads | About 0.3 ms |

## The freeze

The time limit is checked between Lua instructions, so a single long call into C is not interrupted. `string.find(string.rep('a', n), '.-.-.-b')`, one line with no loop, took:

| n | Time |
| --- | --- |
| 100 | 25 ms |
| 200 | 362 ms |
| 400 | 5.6 s |

At 800 the test timed out. The screen's processor is slower than the PC's. Run on the UI thread, as the first version did, nothing redraws or answers touch for that long, **E-stop included**: the widget test measured 3.9 s.

## Scripts on their own threads

With each script on its own thread, the same stuck script leaves the screen working: its widget says "script not responding" after a second, other scripts keep running, and closing its view does not wait for it. It took about 200 lines, and the script needed no change.

It was less work than expected because the object model is already read from other threads under its own lock, and the script reaches nothing else on the screen: it returns text and queues G-code, and the UI thread applies both.

What it does not solve:

- A stuck thread cannot be killed. It runs until its call returns, which can be hours for a long enough string, using processor time at low priority. Reloading the UI starts a new one beside it, so they can pile up.
- A script that drives more than one label, or builds widgets, would need a larger message between the threads and a design for it. This is where most of the remaining work is.
- Thread safety was not checked with ThreadSanitizer.

## Not dealt with

- **The screen itself.** Nothing was built for or run on the ARM processor, so speed and size there are unknown.
- **Fetching the object model.** The screen asks the printer only for the parts the UI uses, and it cannot see what a script reads. A plugin would have to declare the paths it needs.
- **G-code.** `gcode()` sends anything.
- **Network access**, the main thing Lua would add. It needs its own design, with timeouts and a decision about what a script may connect to.
- A string from the object model leaks if the interpreter runs out of memory while taking it.

## Verdict

Running small scripts is cheap, loops and memory are easy to contain, and a thread per script keeps a bad one from freezing the screen. For scripts that read values, show text and send G-code, the route is practical. The larger unknowns are now the API a script gets for building widgets, network access, and speed on the screen itself.
