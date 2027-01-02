; start-spindle.g: ask for a speed, then start NXT's spindle at it, clockwise.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
var id = { global.nxtSpindleID }
var speed = { spindles[var.id].active }
if { var.speed < spindles[var.id].min || var.speed > spindles[var.id].max }
    set var.speed = { spindles[var.id].min }
M291 P"Speed in rpm. The spindle starts when you press OK." R"Start spindle" S5 J2 L{spindles[var.id].min} H{spindles[var.id].max} F{var.speed}
if { result != 0 }
    M99
M3.9 P{var.id} S{input}
