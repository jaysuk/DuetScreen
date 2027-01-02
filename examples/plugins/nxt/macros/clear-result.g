; clear-result.g: empty probe result S, 0 to 8, or all of them without S, after asking.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
if { exists(param.S) }
    M291 P{"Clear probe result " ^ (param.S + 1) ^ "?"} R"Clear probe result" S4 K{"Clear", "Cancel"} F1
else
    M291 P"Clear all nine probe results?" R"Clear probe results" S4 K{"Clear", "Cancel"} F1
if { input != 0 }
    M99
if { exists(param.S) }
    M6521 P{param.S}
else
    M6521
