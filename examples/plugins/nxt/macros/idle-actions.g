; idle-actions.g: what NXT does once the mill has been idle: dim the light and slow the fan. Nothing changes until
; "Save", which sets NXT's globals and saves them with its own macro.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
var on = { global.nxtFeatIdleActions }
var minutes = { max(1, floor(global.nxtIdleAfter / 60 + 0.5)) }
var fan = { floor(global.nxtIdleFanLow * 100 + 0.5) }
var dim = { global.nxtIdleDimBri }
var choice = -1
while { var.choice != 0 }
    var ko = { var.on ? "Idle actions: on" : "Idle actions: off" }
    M291 P"What NXT does once the mill has been idle." R"Idle actions" S4 K{"Save", var.ko, "After " ^ var.minutes ^ " minutes", "Fan " ^ var.fan ^ "%", "Light brightness " ^ var.dim, "Cancel"}
    set var.choice = { input }
    if { var.choice == 1 }
        set var.on = { !var.on }
    elif { var.choice == 2 }
        M291 P"Idle after how many minutes?" R"Idle actions" S5 J2 L1 F{var.minutes}
        if { result == 0 }
            set var.minutes = { input }
    elif { var.choice == 3 }
        M291 P"Fan speed while idle, in %" R"Idle actions" S5 J2 L0 H100 F{var.fan}
        if { result == 0 }
            set var.fan = { input }
    elif { var.choice == 4 }
        M291 P"Light brightness while idle, 0 to 255" R"Idle actions" S5 J2 L0 H255 F{var.dim}
        if { result == 0 }
            set var.dim = { input }
    elif { var.choice == 5 }
        M99
set global.nxtFeatIdleActions = { var.on }
set global.nxtIdleAfter = { var.minutes * 60 }
set global.nxtIdleFanLow = { var.fan / 100 }
set global.nxtIdleDimBri = { var.dim }
M98 P"nxt/nxt-save-maintenance.g"
