; use-result.g: make a work offset start at probe result S, 0 to 8. Its menu starts with the work offset in use and every
; axis the result measured; the offset, the axes and what a job does with the rotation can be changed before "Set".
;
; NXT keeps 0 for what a cycle didn't measure, so an axis that is 0 can't be chosen. NXT moves to the point when both X and
; Y are set. A isn't measured: it is set to where it is now.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
var r = { global.nxtProbeResults[param.S] }
if { var.r == null }
    abort { "This probe result is empty" }
var w = { move.motionSystems[0].workplaceNumber + 1 }
var x = { var.r[0] != 0 }
var y = { var.r[1] != 0 }
var z = { var.r[2] != 0 }
if { !var.x && !var.y && !var.z }
    abort { "This probe result has no measurements" }
var a = false
var hasA = { #move.axes > 3 }
if { var.hasA }
    set var.hasA = { move.axes[3].letter == "A" && move.axes[3].homed }
var job = 0
var choice = -1
while { var.choice != 0 }
    var name = { var.w <= 6 ? "G" ^ (53 + var.w) : "G59." ^ (var.w - 6) }
    var axes = { (var.x ? "X " : "") ^ (var.y ? "Y " : "") ^ (var.z ? "Z " : "") ^ (var.a ? "A " : "") }
    var ask = { "Set " ^ var.axes ^ "of " ^ var.name ^ " from result " ^ (param.S + 1) ^ "? " }
    var moves = "The mill doesn''t move."
    if { var.x && var.y }
        set var.moves = "The mill then moves there in X and Y, at its current height."
    if { var.axes == "" }
        set var.ask = "Choose at least one axis. "
    var kx = { var.r[0] == 0 ? "X: not measured" : (var.x ? "X: yes" : "X: no") }
    var ky = { var.r[1] == 0 ? "Y: not measured" : (var.y ? "Y: yes" : "Y: no") }
    var kz = { var.r[2] == 0 ? "Z: not measured" : (var.z ? "Z: yes" : "Z: no") }
    var ka = { var.a ? "A, where it is now: yes" : "A, where it is now: no" }
    var kj = { "Rotate jobs: " ^ (var.job == 0 ? "ask" : (var.job == 1 ? "always" : "never")) }
    var title = "Use probe result"
    if { var.hasA }
        M291 P{var.ask ^ var.moves} R{var.title} S4 K{"Set", "Offset: " ^ var.name, var.kx, var.ky, var.kz, var.kj, "Cancel", var.ka}
    else
        M291 P{var.ask ^ var.moves} R{var.title} S4 K{"Set", "Offset: " ^ var.name, var.kx, var.ky, var.kz, var.kj, "Cancel"}
    set var.choice = { input }
    if { var.choice == 0 && var.axes == "" }
        set var.choice = -1
    elif { var.choice == 1 }
        M291 P"Which work offset?" R{var.title} S4 K{"G54", "G55", "G56", "G57", "G58", "G59", "G59.1", "G59.2", "G59.3"} F{var.w - 1}
        set var.w = { input + 1 }
    elif { var.choice == 2 }
        set var.x = { var.r[0] != 0 && !var.x }
    elif { var.choice == 3 }
        set var.y = { var.r[1] != 0 && !var.y }
    elif { var.choice == 4 }
        set var.z = { var.r[2] != 0 && !var.z }
    elif { var.choice == 5 }
        set var.job = { mod(var.job + 1, 3) }
    elif { var.choice == 6 }
        M99
    elif { var.choice == 7 }
        set var.a = { !var.a }

if { var.a }
    M6520 P{param.S} W{var.w} A1 Q{var.job}
if { var.x && var.y && var.z }
    M6520 P{param.S} W{var.w} X1 Y1 Z1 Q{var.job}
elif { var.x && var.y }
    M6520 P{param.S} W{var.w} X1 Y1 Q{var.job}
elif { var.x && var.z }
    M6520 P{param.S} W{var.w} X1 Z1 Q{var.job}
elif { var.y && var.z }
    M6520 P{param.S} W{var.w} Y1 Z1 Q{var.job}
elif { var.x }
    M6520 P{param.S} W{var.w} X1 Q{var.job}
elif { var.y }
    M6520 P{param.S} W{var.w} Y1 Q{var.job}
elif { var.z }
    M6520 P{param.S} W{var.w} Z1 Q{var.job}
