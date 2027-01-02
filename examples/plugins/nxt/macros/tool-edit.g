; tool-edit.g: add a tool to NXT's tool table, or change tool P. A menu shows its values, each changed before "Save",
; which hands them to NXT's M4000. That asks its own question if the tool is loaded, and saves the table.
;
; M4000 keeps the flutes and flute length a tool had when they aren't given, and they aren't while they aren't set.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
if { !exists(global.nxtTT) }
    abort { "NXT has no tool table" }
if { exists(global.nxtTTLocked) }
    if { global.nxtTTLocked }
        abort { "The tool table is locked" }
var probe = -1
if { exists(global.nxtProbeToolID) }
    if { global.nxtProbeToolID != null }
        set var.probe = { global.nxtProbeToolID }
var n = -1
var title = "Edit tool"
if { exists(param.P) }
    set var.n = { param.P }
    if { var.n == var.probe }
        abort { "T" ^ var.n ^ " is the probe''s tool" }
    var there = false
    if { #tools > var.n }
        if { tools[var.n] != null }
            set var.there = { tools[var.n].name != "Unknown Tool" }
    if { !var.there }
        abort { "There is no tool T" ^ var.n }
else
    set var.title = "Add tool"
    var free = -1
    while { iterations < limits.tools && var.free < 0 }
        var used = { iterations == var.probe }
        if { !var.used && iterations < #tools }
            if { tools[iterations] != null }
                set var.used = { tools[iterations].name != "Unknown Tool" }
        if { !var.used }
            set var.free = { iterations }
    if { var.free < 0 }
        abort { "The tool table is full" }
    M291 P{"Number for the new tool, 0 to " ^ (limits.tools - 1) ^ "?"} R{var.title} S5 J2 L0 H{limits.tools - 1} F{var.free}
    if { result != 0 }
        M99
    set var.n = { input }
    if { var.n == var.probe }
        abort { "T" ^ var.n ^ " is kept for the probe" }
    if { var.n < 0 || var.n >= limits.tools }
        abort { "Tool numbers are 0 to " ^ (limits.tools - 1) }
    if { var.n < #tools }
        if { tools[var.n] != null }
            if { tools[var.n].name != "Unknown Tool" }
                abort { "T" ^ var.n ^ " is already " ^ tools[var.n].name }

var toolName = ""
var radius = 0.0
var flutes = -1
var length = -1.0
var spindle = -1
if { exists(param.P) }
    set var.toolName = { tools[var.n].name }
    set var.spindle = { tools[var.n].spindle }
    if { global.nxtTT[var.n] != null }
        set var.radius = { global.nxtTT[var.n][0] }
        if { #global.nxtTT[var.n] > 3 }
            set var.flutes = { global.nxtTT[var.n][2] }
            set var.length = { global.nxtTT[var.n][3] }

var choice = -1
while { var.choice != 0 }
    var label = { #var.toolName > 40 ? "(long)" : var.toolName }
    var kn = { var.toolName == "" ? "Name: not set" : "Name: " ^ var.label }
    var kr = { var.radius > 0 ? "Radius: " ^ var.radius ^ " mm (" ^ (var.radius * 2) ^ " mm across)" : "Radius: not set" }
    var kf = { var.flutes < 0 ? "Flutes: not set" : "Flutes: " ^ var.flutes }
    var kl = { var.length < 0 ? "Flute length: not set" : "Flute length: " ^ var.length ^ " mm" }
    var ask = { "T" ^ var.n ^ ": tap a value to change it. A name and a radius are needed to save." }
    M291 P{var.ask} R{var.title} S4 K{"Save", var.kn, var.kr, var.kf, var.kl, "Cancel"}
    set var.choice = { input }
    if { var.choice == 0 && (var.toolName == "" || var.radius <= 0) }
        set var.choice = -1
    elif { var.choice == 1 }
        M291 P"Name, e.g. 6mm flat end mill" R{var.title} S7 J2 L1 H32 F{var.toolName}
        if { result == 0 }
            ; The file that NXT saves the table in would lose them, or stop being read there
            if { find(input, """") >= 0 || find(input, "''") >= 0 }
                M291 P"A name can''t have a quote mark or an apostrophe in it." R{var.title} S2
            else
                set var.toolName = { input }
    elif { var.choice == 2 }
        M291 P"Radius in mm: half the diameter. A 6 mm cutter has a radius of 3." R{var.title} S6 J2 L0.001 H250 F{var.radius > 0 ? var.radius : 3.0}
        if { result == 0 }
            set var.radius = { input }
    elif { var.choice == 3 }
        M291 P"Number of flutes" R{var.title} S5 J2 L1 H20 F{var.flutes > 0 ? var.flutes : 2}
        if { result == 0 }
            set var.flutes = { input }
    elif { var.choice == 4 }
        M291 P"Flute length in mm" R{var.title} S6 J2 L0.1 H500 F{var.length > 0 ? var.length : 10.0}
        if { result == 0 }
            set var.length = { input }
    elif { var.choice == 5 }
        M99

; The tool keeps its spindle; a new one gets NXT's
var extra = { var.spindle >= 0 ? var.spindle : global.nxtSpindleID }
if { var.flutes >= 0 && var.length >= 0 }
    M4000 P{var.n} R{var.radius} S{var.toolName} I{var.extra} F{var.flutes} L{var.length}
elif { var.flutes >= 0 }
    M4000 P{var.n} R{var.radius} S{var.toolName} I{var.extra} F{var.flutes}
elif { var.length >= 0 }
    M4000 P{var.n} R{var.radius} S{var.toolName} I{var.extra} L{var.length}
else
    M4000 P{var.n} R{var.radius} S{var.toolName} I{var.extra}
