; probe-inside-corner.g: find an inside corner of a pocket with NXT's G6509, after asking for its values. NXT has no guided
; version. It sets X and Y of the work offset in use to the corner and moves there.
;
; Each wall is touched once, so no angle is measured. G6509 in NXT 0.7.0-dev places more than one touch along a wall
; towards the other wall instead of away from it, which can put the probe outside the pocket. With one touch, 2 mm along
; from where the probe is jogged, it stays inside as long as it is jogged as far from both walls as it is told to.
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
    M291 P"The probe isn''t loaded. Load it now? The mill moves to change tools." R"Inside corner" S4 K{"Load probe", "Cancel"} F1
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

M98 P"nxt-m291-corners.g" R"Inside corner"
var corner = { input }
var names = { "front left", "front right", "back right", "back left" }

M291 P{"How far may the probe go towards each wall from where you jog it, in mm? NXT then sets X and Y of " ^ var.name ^ " to the corner."} R"Inside corner" S6 J2 L5 H50 F10
if { result != 0 }
    M99
var over = { input }

M291 P"How far should it move away from a wall before it touches it, in mm? The pocket must have room for that." R"Inside corner" S6 J2 L0.5 H50 F2
if { result != 0 }
    M99
var back = { input }

M291 P"How far down should it go from where you jog it to, in mm? It must end below the top of the pocket." R"Inside corner" S6 J2 L0.5 F10
if { result != 0 }
    M99
var depth = { input }

; The touch on one wall is 2 mm nearer the other wall than the probe is jogged to (G6509's E)
var inset = 2
var least = { ceil(var.inset + var.tip + 1) }
var most = { floor(var.over - 1) }
if { var.least > var.most }
    abort { "The probe can''t reach the walls: allow it to go further" }

var room = { ceil(var.most + var.back + var.tip) }
var where = { "Jog over the pocket near its " ^ var.names[var.corner] ^ " corner, above the stock, " ^ var.least ^ " to " ^ var.most ^ " mm from each wall there." }
var warn = { " Pocket at least " ^ var.room ^ " mm each way. Jogging does NOT stop on a touch." }
M291 P{var.where ^ var.warn} R"Inside corner" X1 Y1 Z1 J2 T0 S3
if { result != 0 }
    M99

var face = { var.inset * 1.5 }
G6509 U{var.w} N{var.corner} L{var.depth} H{var.face} I{var.face} C{var.back} O{var.over} E{var.inset}
