; use-result.g: make the work offset in use start at probe result S, 0 to 8, after asking.
;
; NXT keeps 0 for what a cycle didn't measure, so only the axes that aren't 0 are set, as its web page suggests. NXT moves
; to the point when both X and Y are set.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
var r = { global.nxtProbeResults[param.S] }
if { var.r == null }
    abort { "This probe result is empty" }
var w = { move.motionSystems[0].workplaceNumber + 1 }
var name = { var.w <= 6 ? "G" ^ (53 + var.w) : "G59." ^ (var.w - 6) }
var x = { var.r[0] != 0 }
var y = { var.r[1] != 0 }
var z = { var.r[2] != 0 }
if { !var.x && !var.y && !var.z }
    abort { "This probe result has no measurements" }
var axes = { (var.x ? "X " : "") ^ (var.y ? "Y " : "") ^ (var.z ? "Z " : "") }
var moves = { var.x && var.y ? "The mill then moves there in X and Y, at its current height." : "The mill doesn''t move." }
M291 P{"Set " ^ var.axes ^ "of " ^ var.name ^ " from result " ^ (param.S + 1) ^ "? " ^ var.moves} R"Use probe result" S4 K{"Use", "Cancel"} F1
if { input != 0 }
    M99
if { var.x && var.y && var.z }
    M6520 P{param.S} W{var.w} X1 Y1 Z1
elif { var.x && var.y }
    M6520 P{param.S} W{var.w} X1 Y1
elif { var.x && var.z }
    M6520 P{param.S} W{var.w} X1 Z1
elif { var.y && var.z }
    M6520 P{param.S} W{var.w} Y1 Z1
elif { var.x }
    M6520 P{param.S} W{var.w} X1
elif { var.y }
    M6520 P{param.S} W{var.w} Y1
elif { var.z }
    M6520 P{param.S} W{var.w} Z1
