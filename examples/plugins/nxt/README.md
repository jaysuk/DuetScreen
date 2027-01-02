# NXT

Controls for a CNC mill running [NXT](https://github.com/MillenniumMachines/MOS-nxt), Millennium Machines' macros for RepRapFirmware. It adds four pages, **NXT**, **NXT results**, **NXT tools** and **NXT setup**. Each part is also a widget for other pages. The last two open from the machine widget, and the screen gives the first pages a sidebar button each while there are fewer than three, so add the fourth there yourself if you want one.

Written against NXT `v0.7.0-dev`, commit `d27b123`, which needs RepRapFirmware 3.7. **It has not been tried on a mill**: its screens are tested with made-up data, and its macros have only been checked against NXT's and the firmware's source. Try each button first with nothing clamped in the mill, and a hand on the E-stop.

## What it has

| Widget | What it does |
| --- | --- |
| NXT status | NXT's version and whether it is ready, the tool, the work offset and the spindle's speed |
| NXT probing | Fetches the probe, and runs each guided cycle, and asks for the values of the edge angle and inside corner cycles, which NXT doesn't guide. While a cycle counts its points, it shows the one it is on. Says whether the probe and toolsetter are triggered |
| NXT work offsets | Chooses G54 to G59.3, goes to zero, and clears the offset in use. Shows the rotation last probed for it |
| NXT machine | Parks, measures the tool, controls the spindle, coolant and machine power, writes a facing job, and opens the Tools and Setup pages. What is on is marked |
| NXT probe results | NXT's nine results. **Use** sets a work offset from one, **Clear** empties it, and **Average** makes one the average of two |
| NXT service | What each axis and the coolant have done since their last service, and when it is due. **Limit** sets when, and **Done** starts the count again |
| NXT tools | The tool table: each tool's number, name, radius, flutes and length offset, with the loaded one marked. Adds, changes and deletes tools, and locks the table |
| NXT setup | Datum setup, checking the probe and toolsetter, the light, idle actions, pausing NXT for an update, and restarting the Duet |

NXT shows its own questions as it does in Duet Web Control, and the screen shows them too.

## Good to know

- Buttons, except *Restart Duet* and the ones that open a page, are off until NXT has started, during a job (also while it is paused), and where NXT's feature is turned off. While the mill is busy, only *Stop spindle*, coolant *Off* and *Power off* can be pressed. They wait for the command that is running to end, so **use the E-stop to stop something at once**.
- **Use** asks before it sets anything. Tap *Set* to set the offset in use from every axis that was measured, or first choose another offset, which axes to set, and whether jobs follow the rotation. A can be set to where it is now, once it is homed.
- NXT keeps 0 for an axis it didn't measure, so an axis measured as exactly 0 can't be used.
- NXT saves the offsets that it sets. To have it also keep the ones you set on the screen's own pages, set *Settings > General > After changing an offset* to `M98 P"nxt-user-wcs-sync.g"`.
- When both X and Y are set, NXT moves the mill there at its current height after setting the offset. The screen says so before you confirm.
- *Start spindle* turns it clockwise, at the speed you enter.
- *Face stock* only writes `0:/gcodes/nxt-facing.g`, replacing the last one. Check it, then start it from the Jobs screen. It faces a rectangle in passes along X, uses the work offset in use when it was written, and takes work Z zero as the top of the stock. Keep clamps clear of the stock by the tool's diameter and 2 mm. It refuses a job that would leave the axes' travel or needs more than 2000 passes. That check doesn't allow for a rotation that NXT has probed, and writing a large job can take a minute.
- *Edge angle* measures the front or back edge only. NXT's `G6506` compares the angle of a left or right edge, about 90 degrees, with the largest skew it allows, so it always stops.
- *Inside corner* touches each wall once, so it measures no angle. NXT's `G6509` places its other touches towards the corner, which can put the probe outside the pocket.
- The probe's tool shows in the tool table but can't be changed or deleted there, and neither can any tool while the table is locked.

## Its macros

They are copied to `0:/macros/nxt/` when the plugin is installed. They ask for confirmation or a number where needed, and then call NXT's own macros. They add no globals and change none of NXT's files.
