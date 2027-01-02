; probe-edge.g: find the angle of the front or back edge of the stock with NXT's G6506, after asking for its values. NXT
; has no guided version. It sets X and Y of the work offset in use to the middle of the edge and keeps the angle.
;
; G6506 can't measure the left and right edges in NXT 0.7.0-dev: it compares their angle, about 90 degrees, with the
; largest skew it allows, and stops. Only the front and back edges are offered.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
if { !global.nxtFeatureTouchProbe }
    abort { "NXT''s touch probe isn''t turned on" }
if { !exists(global.nxtProbeToolID) || global.nxtProbeToolID == null }
    abort { "NXT has no probe tool set" }
while { iterations < #move.axes }
    if { !move.axes[iterations].homed }
        abort { "Home all axes first" }
if { state.currentTool != global.nxtProbeToolID }
    M291 P"The probe isn''t loaded. Load it now? The mill moves to change tools." R"Edge angle" S4 K{"Load probe", "Cancel"} F1
    if { input != 0 }
        M99
    T T{global.nxtProbeToolID}
    if { state.currentTool != global.nxtProbeToolID }
        abort { "The probe wasn''t loaded" }

var tip = 0
if { exists(global.nxtTT) }
    if { global.nxtTT[global.nxtProbeToolID] != null }
        set var.tip = { global.nxtTT[global.nxtProbeToolID][0] }
var w = { move.motionSystems[0].workplaceNumber + 1 }
var name = { var.w <= 6 ? "G" ^ (53 + var.w) : "G59." ^ (var.w - 6) }

M291 P{"Which edge of the stock, seen from the front? NXT then sets X and Y of " ^ var.name ^ " to its middle and moves there."} R"Edge angle" S4 K{"Front", "Back", "Cancel"}
if { input == 2 }
    M99
; G6506's D: 0 probes an edge along X from the front of it, 1 from behind it
var side = { input }
var edge = { var.side == 0 ? "front" : "back" }

M291 P"How far apart should the two touches be, along the edge, in mm?" R"Edge angle" S6 J2 L1 F50
if { result != 0 }
    M99
var spacing = { input }

var far = { exists(global.nxtOvertravel) ? global.nxtOvertravel : 2.0 }
M291 P"How far past the edge may the probe go, in mm? It starts 1 mm further than this out from the edge." R"Edge angle" S6 J2 L0.5 H50 F{var.far}
if { result != 0 }
    M99
var over = { input }
var near = { min(var.over, var.over + 1 - var.tip) / 2 }
if { var.near <= 0 }
    abort { "That is too little for the probe''s tip" }

M291 P"How far down should it go from where you jog it to, in mm? It must end below the top of the stock." R"Edge angle" S6 J2 L0.5 F10
if { result != 0 }
    M99
var depth = { input }

var ask = { "Jog ABOVE the " ^ var.edge ^ " edge, clear of the stock, half way between the touches, within " ^ var.near ^ " mm of the edge." }
M291 P{var.ask ^ " Jogging does NOT stop if the probe touches. OK probes."} R"Edge angle" X1 Y1 Z1 J2 T0 S3
if { result != 0 }
    M99

G6506 U{var.w} N0 D{var.side} S{var.spacing} L{var.depth} O{var.over}
