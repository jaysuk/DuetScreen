; service-limit.g: how much axis A may travel, in metres, or the coolant may run, with C1, in hours, before it is due for
; service. 0 is no limit. NXT's own macros set and save it.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
if { !exists(global.nxtAxisTravel) || !exists(global.nxtCoolantServiceAt) }
    abort { "NXT isn''t counting for service" }
if { exists(param.A) }
    var now = 0.0
    if { exists(global.nxtAxisServiceAt) }
        if { #global.nxtAxisServiceAt > param.A }
            set var.now = { global.nxtAxisServiceAt[param.A] / 1000 }
    var ask = { "Service the " ^ move.axes[param.A].letter ^ " axis every how many metres of travel? 0 for no limit." }
    M291 P{var.ask} R"Service limit" S6 J2 L0 F{var.now}
    if { result != 0 }
        M99
    M5013 A{param.A} S{input * 1000}
else
    M291 P"Service the coolant every how many hours of running? 0 for no limit." R"Service limit" S6 J2 L0 F{global.nxtCoolantServiceAt / 3600}
    if { result != 0 }
        M99
    set global.nxtCoolantServiceAt = { floor(input * 3600 + 0.5) }
M98 P"nxt/nxt-save-maintenance.g"
