; average-results.g: ask for two probe results, and replace the first with their average.
;
; This doesn't use NXT's own M6522, which in NXT 0.7.0-dev stops with an error when both results have a rotation. What only
; one of them measured is kept as it is, as M6522 does.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
var slots = { vector(9, 0) }
var n = 0
while { iterations < 9 }
    if { global.nxtProbeResults[iterations] != null }
        set var.slots[var.n] = { iterations }
        set var.n = { var.n + 1 }
if { var.n < 2 }
    abort { "Averaging needs two probe results" }

var names = { vector(var.n + 1, "Cancel") }
while { iterations < var.n }
    set var.names[iterations] = { "Result " ^ (var.slots[iterations] + 1) }
M291 P"Which result should become the average?" R"Average two results" S4 K{var.names}
if { input == var.n }
    M99
var first = { var.slots[input] }

var others = { vector(var.n, "Cancel") }
var m = 0
while { iterations < var.n }
    if { var.slots[iterations] != var.first }
        set var.slots[var.m] = { var.slots[iterations] }
        set var.others[var.m] = { "Result " ^ (var.slots[iterations] + 1) }
        set var.m = { var.m + 1 }
M291 P{"Average result " ^ (var.first + 1) ^ " with which one?"} R"Average two results" S4 K{var.others}
if { input == var.m }
    M99
var second = { var.slots[input] }

var r1 = { global.nxtProbeResults[var.first] }
var r2 = { global.nxtProbeResults[var.second] }
if { #var.r1 != #var.r2 }
    abort { "These results can''t be averaged" }
var sum = { vector(#var.r1, 0.0) }
var both = 0
while { iterations < #var.r1 }
    if { var.r1[iterations] != 0 && var.r2[iterations] != 0 }
        set var.sum[iterations] = { (var.r1[iterations] + var.r2[iterations]) / 2 }
        set var.both = { var.both + 1 }
    else
        set var.sum[iterations] = { var.r1[iterations] + var.r2[iterations] }
if { var.both == 0 }
    abort { "These results have no axis in common" }
set global.nxtProbeResults[var.first] = { var.sum }
