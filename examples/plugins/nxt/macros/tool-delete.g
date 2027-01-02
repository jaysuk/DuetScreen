; tool-delete.g: remove tool P from NXT's tool table, after asking. NXT's own macro saves it.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
if { exists(global.nxtTTLocked) }
    if { global.nxtTTLocked }
        abort { "The tool table is locked" }
var probe = -1
if { exists(global.nxtProbeToolID) }
    if { global.nxtProbeToolID != null }
        set var.probe = { global.nxtProbeToolID }
if { param.P == var.probe }
    abort { "T" ^ param.P ^ " is the probe''s tool" }
if { param.P == state.currentTool }
    abort { "T" ^ param.P ^ " is loaded: unload it first" }
var there = false
if { #tools > param.P }
    if { tools[param.P] != null }
        set var.there = { tools[param.P].name != "Unknown Tool" }
if { !var.there }
    abort { "There is no tool T" ^ param.P }
M291 P{"Delete T" ^ param.P ^ " " ^ tools[param.P].name ^ " from the tool table?"} R"Delete tool" S4 K{"Delete", "Cancel"} F1
if { input != 0 }
    M99
M4001 P{param.P}
