; service-done.g: start counting again after a service, after asking: of axis A, from 0, or of the coolant with C1. NXT's
; own macro saves it.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
if { !exists(global.nxtAxisTravel) || !exists(global.nxtCoolantRuntime) }
    abort { "NXT isn''t counting for service" }
var what = { exists(param.A) ? "the " ^ move.axes[param.A].letter ^ " axis" : "the coolant" }
M291 P{"Has " ^ var.what ^ " been serviced? Its count starts again from 0."} R"Service done" S4 K{"Done", "Cancel"} F1
if { input != 0 }
    M99
if { exists(param.A) }
    set global.nxtAxisTravel[param.A] = 0.0
else
    set global.nxtCoolantRuntime = 0
M98 P"nxt/nxt-save-maintenance.g"
