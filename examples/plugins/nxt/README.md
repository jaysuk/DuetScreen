# NXT

Controls for a CNC mill running [NXT](https://github.com/MillenniumMachines/MOS-nxt), Millennium Machines' macros for RepRapFirmware. It adds two pages, **NXT** and **NXT results**. Each part is also a widget for other pages.

Written against NXT `v0.7.0-dev`, commit `d27b123`, which needs RepRapFirmware 3.7. **It has not been tried on a mill**: its screens are tested with made-up data, and its macros have only been checked against NXT's and the firmware's source. Try each button first with nothing clamped in the mill, and a hand on the E-stop.

## What it has

| Widget | What it does |
| --- | --- |
| NXT status | NXT's version and whether it is ready, the tool, the work offset and the spindle's speed |
| NXT probing | Fetches the probe, and runs each guided cycle. While a cycle counts its points, it shows the one it is on |
| NXT work offsets | Chooses G54 to G59.3, goes to zero, and clears the offset in use |
| NXT machine | Parks, measures the tool, and controls the spindle, coolant and machine power. What is on is marked |
| NXT probe results | NXT's nine results. **Use** sets the work offset in use from one, and **Clear** empties it |
| NXT service | What each axis and the coolant have done since their last service, and when it is due. **Done** starts the count again |

NXT shows its own questions as it does in Duet Web Control, and the screen shows them too.

## Good to know

- Buttons are off until NXT has started, during a job (also while it is paused), and where NXT's feature is turned off. While the mill is busy, only *Stop spindle*, coolant *Off* and *Power off* can be pressed. They wait for the command that is running to end, so **use the E-stop to stop something at once**.
- Setting an offset from a result only sets the axes that were measured. NXT keeps 0 for the others, so an axis measured as exactly 0 is left out too.
- When a result has both X and Y, NXT moves the mill there at its current height after setting the offset. The screen says so before you confirm.
- NXT saves the offsets that it sets. To have it also keep the ones you set on the screen's own pages, set *Settings > General > After changing an offset* to `M98 P"nxt-user-wcs-sync.g"`.
- *Start spindle* turns it clockwise, at the speed you enter.

## Its macros

They are copied to `0:/macros/nxt/` when the plugin is installed. They ask for confirmation or a number where needed, and then call NXT's own macros. They add no globals and change none of NXT's files.
