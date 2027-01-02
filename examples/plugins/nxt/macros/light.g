; light.g: NXT's light. "On" and "Off" set it now, with NXT's M6524, until the mill's state next changes. The brightness
; and the colour of each state are NXT's globals, saved with its own macro.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
if { !exists(global.nxtFeatureRgbLight) }
    abort { "NXT''s light isn''t turned on" }
if { !global.nxtFeatureRgbLight }
    abort { "NXT''s light isn''t turned on" }
var choice = -1
while { var.choice != 10 }
    var ask = { "Brightness " ^ global.nxtRGBBri ^ " of 255. On and Off last until its state changes. Tap a state for its colour." }
    M291 P{var.ask} R"Light" S4 K{"On (white)", "Off", "Brightness", "Idle", "Homing", "Probing", "Tool change", "Running", "Paused", "Error", "Close"} F10
    set var.choice = { input }
    if { var.choice == 0 }
        var b = { global.nxtRGBBri }
        M6524 R{var.b} U{var.b} B{var.b}
    elif { var.choice == 1 }
        M6524 R0 U0 B0
    elif { var.choice == 2 }
        M291 P"Brightness, 0 to 255" R"Light" S5 J2 L0 H255 F{global.nxtRGBBri}
        if { result == 0 }
            set global.nxtRGBBri = { input }
            set global.nxtRGBLast = "none"
            M98 P"nxt/nxt-save-rgb.g"
    elif { var.choice >= 3 && var.choice <= 9 }
        var state = { var.choice - 3 }
        M291 P"Which colour?" R"Light" S4 K{"White", "Warm", "Red", "Amber", "Green", "Blue", "Cyan", "Off", "Cancel"}
        if { input < 8 }
            var colours = { {255, 255, 255, 255}, {255, 180, 80, 0}, {255, 0, 0, 0}, {255, 150, 0, 0}, {0, 255, 0, 0}, {0, 0, 255, 0}, {0, 255, 255, 0}, {0, 0, 0, 0} }
            set global.nxtRGBCol[var.state] = { var.colours[input] }
            set global.nxtRGBLast = "none"
            M98 P"nxt/nxt-save-rgb.g"
