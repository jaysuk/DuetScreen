; face-stock.g: write a job, 0:/gcodes/nxt-facing.g, that faces the top of a rectangular block with the loaded tool, after
; asking for its size and how to cut it. It moves nothing: the job is started from the Jobs screen.
;
; The job is set out as NXT's web page writes its own facing jobs (ui/src/utils/gcode.ts). Work Z zero is the top of the
; stock. Passes run along X, back and forth, from the front. Each starts and ends with the tool clear of the stock in X.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
if { state.currentTool < 0 }
    abort { "Load the cutter first" }
var tool = { state.currentTool }
if { exists(global.nxtProbeToolID) }
    if { var.tool == global.nxtProbeToolID }
        abort { "The probe is loaded: load a cutter first" }
var r = 0.0
if { exists(global.nxtTT) }
    if { global.nxtTT[var.tool] != null }
        set var.r = { global.nxtTT[var.tool][0] }
if { var.r <= 0 }
    abort { "T" ^ var.tool ^ " has no radius: set it on the Tools page" }
if { global.nxtSpindleID == null }
    abort { "NXT has no spindle set" }
var id = { global.nxtSpindleID }
var lo = { spindles[var.id].min }
var hi = { spindles[var.id].max }
var cooled = { global.nxtFeatureCoolantControl }
var mist = { var.cooled && global.nxtCoolantMistID != null }
var flood = { var.cooled && global.nxtCoolantFloodID != null }
var air = { var.cooled && global.nxtCoolantAirID != null }

var sx = 100.0
var sy = 100.0
var centre = false
var total = 0.5
var down = 0.5
var pct = 40
var feed = 600
var plunge = 150
var rpm = { max(var.lo, min(var.hi, 10000)) }
var cool = 0
var coolNames = { "off", "mist", "flood", "air" }
var passes = 0
var levels = 0
var step = 0.0
var x0 = 0.0
var y0 = 0.0
var xa = 0.0
var xb = 0.0
var saved = false

while { !var.saved }
    var kx = { "Size along X: " ^ var.sx ^ " mm" }
    var ky = { "Size along Y: " ^ var.sy ^ " mm" }
    var kz = { var.centre ? "Work zero: centre of the top" : "Work zero: front left corner" }
    var kd = { "Depth: " ^ var.total ^ " mm" }
    var kp = { "Per pass: " ^ var.down ^ " mm" }
    var ks = { "Stepover: " ^ var.pct ^ "% of the tool" }
    var kf = { "Feed: " ^ var.feed ^ " mm/min" }
    var ku = { "Plunge: " ^ var.plunge ^ " mm/min" }
    var kr = { "Spindle: " ^ var.rpm ^ " rpm" }
    var kc = { "Coolant: " ^ var.coolNames[var.cool] }
    var ask = { "Facing with T" ^ var.tool ^ ", radius " ^ var.r ^ " mm. Tap a value to change it." }
    M291 P{var.ask} R"Face stock" S4 K{"Save job", var.kx, var.ky, var.kz, var.kd, var.kp, var.ks, var.kf, var.ku, var.kr, var.kc, "Cancel"}
    var choice = { input }
    if { var.choice == 11 }
        M99
    elif { var.choice == 1 }
        M291 P"Size of the stock along X, left to right, in mm" R"Face stock" S6 J2 L1 H5000 F{var.sx}
        if { result == 0 }
            set var.sx = { input }
    elif { var.choice == 2 }
        M291 P"Size of the stock along Y, front to back, in mm" R"Face stock" S6 J2 L1 H5000 F{var.sy}
        if { result == 0 }
            set var.sy = { input }
    elif { var.choice == 3 }
        set var.centre = { !var.centre }
    elif { var.choice == 4 }
        M291 P"How much to take off the top, in mm" R"Face stock" S6 J2 L0.01 H100 F{var.total}
        if { result == 0 }
            set var.total = { input }
    elif { var.choice == 5 }
        M291 P"Depth of each pass, in mm" R"Face stock" S6 J2 L0.01 H20 F{var.down}
        if { result == 0 }
            set var.down = { input }
    elif { var.choice == 6 }
        M291 P"Stepover, in % of the tool''s diameter" R"Face stock" S5 J2 L5 H90 F{var.pct}
        if { result == 0 }
            set var.pct = { input }
    elif { var.choice == 7 }
        M291 P"Feed rate while cutting, in mm/min" R"Face stock" S5 J2 L10 H10000 F{var.feed}
        if { result == 0 }
            set var.feed = { input }
    elif { var.choice == 8 }
        M291 P"Feed rate going down, in mm/min" R"Face stock" S5 J2 L10 H5000 F{var.plunge}
        if { result == 0 }
            set var.plunge = { input }
    elif { var.choice == 9 }
        M291 P"Spindle speed in rpm" R"Face stock" S5 J2 L{var.lo} H{var.hi} F{var.rpm}
        if { result == 0 }
            set var.rpm = { input }
    elif { var.choice == 10 }
        var next = { var.cool + 1 }
        while { var.next < 4 && !((var.next == 1 && var.mist) || (var.next == 2 && var.flood) || (var.next == 3 && var.air)) }
            set var.next = { var.next + 1 }
        set var.cool = { mod(var.next, 4) }
    else
        set var.step = { var.r * 2 * var.pct / 100 }
        set var.passes = { max(1, ceil((var.sy - 0.001) / var.step)) }
        set var.levels = { max(1, ceil((var.total - 0.0005) / var.down)) }
        set var.x0 = { var.centre ? -var.sx / 2 : 0.0 }
        set var.y0 = { var.centre ? -var.sy / 2 : 0.0 }
        set var.xa = { var.x0 - var.r - 2 }
        set var.xb = { var.x0 + var.sx + var.r + 2 }
        ; Where the tool would be in machine coordinates, for the offset in use and this tool
        var w = { move.motionSystems[0].workplaceNumber }
        var ox = { move.axes[0].workplaceOffsets[var.w] - tools[var.tool].offsets[0] }
        var oy = { move.axes[1].workplaceOffsets[var.w] - tools[var.tool].offsets[1] }
        var oz = { move.axes[2].workplaceOffsets[var.w] - tools[var.tool].offsets[2] }
        var last = { var.y0 - var.r + var.passes * var.step }
        var out = ""
        if { var.xa + var.ox < move.axes[0].min || var.xb + var.ox > move.axes[0].max }
            set var.out = "X"
        if { var.y0 - var.r + var.step + var.oy < move.axes[1].min || var.last + var.oy > move.axes[1].max }
            set var.out = "Y"
        if { -var.total + var.oz < move.axes[2].min || 5 + var.oz > move.axes[2].max }
            set var.out = "Z"
        if { var.passes * var.levels > 2000 }
            M291 P"That is more than 2000 passes. Take a deeper or wider cut." R"Face stock" S2
        elif { var.out != "" }
            M291 P{"The job would leave the machine''s " ^ var.out ^ " travel. Move work zero or make the job smaller."} R"Face stock" S2
        else
            var sum = { var.levels ^ " levels of " ^ var.passes ^ " passes, " ^ var.total ^ " mm deep. " }
            var clear = { "Keep clamps " ^ (var.r * 2 + 2) ^ " mm clear all round the stock. Work Z zero is its top." }
            M291 P{var.sum ^ var.clear} R"Save facing job" S4 K{"Save", "Back"} F1
            if { input == 0 }
                set var.saved = true

var f = "0:/gcodes/nxt-facing.g"
var wcs = { move.motionSystems[0].workplaceNumber + 1 }
var code = { var.wcs <= 6 ? "G" ^ (53 + var.wcs) : "G59." ^ (var.wcs - 6) }
var xasv = { var.xa }
var xast = { floor(abs(var.xasv) * 1000 + 0.5) }
var xasm = { mod(var.xast, 1000) }
var xas = { (var.xasv < 0 && var.xast > 0 ? "-" : "") ^ floor(var.xast / 1000) ^ "." }
set var.xas = { var.xas ^ (var.xasm < 10 ? "00" : (var.xasm < 100 ? "0" : "")) ^ var.xasm }
var xbsv = { var.xb }
var xbst = { floor(abs(var.xbsv) * 1000 + 0.5) }
var xbsm = { mod(var.xbst, 1000) }
var xbs = { (var.xbsv < 0 && var.xbst > 0 ? "-" : "") ^ floor(var.xbst / 1000) ^ "." }
set var.xbs = { var.xbs ^ (var.xbsm < 10 ? "00" : (var.xbsm < 100 ? "0" : "")) ^ var.xbsm }
var y1sv = { var.y0 - var.r + var.step }
var y1st = { floor(abs(var.y1sv) * 1000 + 0.5) }
var y1sm = { mod(var.y1st, 1000) }
var y1s = { (var.y1sv < 0 && var.y1st > 0 ? "-" : "") ^ floor(var.y1st / 1000) ^ "." }
set var.y1s = { var.y1s ^ (var.y1sm < 10 ? "00" : (var.y1sm < 100 ? "0" : "")) ^ var.y1sm }

; Header and setup
echo >{var.f} "; nxt Stock Preparation - Generated Facing Operation"
echo >>{var.f} { "; Stock: Rectangular " ^ var.sx ^ "x" ^ var.sy ^ "mm" }
echo >>{var.f} "; Pattern: back and forth along X"
echo >>{var.f} { "; Tool: T" ^ var.tool ^ " R" ^ var.r ^ "mm" }
echo >>{var.f} { "; Feed: XY=" ^ var.feed ^ " Z=" ^ var.plunge ^ " mm/min" }
echo >>{var.f} { "; Spindle: " ^ var.rpm ^ " RPM" }
echo >>{var.f} ""
echo >>{var.f} "G21 ; Metric units"
echo >>{var.f} "G90 ; Absolute positioning"
echo >>{var.f} "G94 ; Feed rate per minute"
echo >>{var.f} ""
echo >>{var.f} "; Setup"
echo >>{var.f} "G53 G0 Z{move.axes[2].max} ; Raise Z"
echo >>{var.f} { var.code ^ " ; Use WCS " ^ var.wcs }
echo >>{var.f} "M5011 ; Probed rotation for this WCS, if any"
echo >>{var.f} { "T" ^ var.tool ^ " ; Changes tool only if another one is loaded" }
echo >>{var.f} { "M3.9 S" ^ var.rpm ^ " ; Start spindle and wait" }
if { var.cool == 1 }
    echo >>{var.f} "M7 ; Mist on"
elif { var.cool == 2 }
    echo >>{var.f} "M8 ; Flood on"
elif { var.cool == 3 }
    echo >>{var.f} "M7.1 ; Air blast on"
echo >>{var.f} { "G0 X" ^ var.xas ^ " Y" ^ var.y1s ^ " ; Above the first cut, with Z still raised" }
echo >>{var.f} ""

var k = 0
while { var.k < var.levels }
    set var.k = { var.k + 1 }
    var zsv = { -min(var.k * var.down, var.total) }
    var zst = { floor(abs(var.zsv) * 1000 + 0.5) }
    var zsm = { mod(var.zst, 1000) }
    var zs = { (var.zsv < 0 && var.zst > 0 ? "-" : "") ^ floor(var.zst / 1000) ^ "." }
    set var.zs = { var.zs ^ (var.zsm < 10 ? "00" : (var.zsm < 100 ? "0" : "")) ^ var.zsm }
    echo >>{var.f} { "; Level " ^ var.k ^ ": Z" ^ var.zs }
    echo >>{var.f} "G0 Z5"
    echo >>{var.f} { "G0 X" ^ var.xas ^ " Y" ^ var.y1s }
    echo >>{var.f} { "G1 Z" ^ var.zs ^ " F" ^ var.plunge }
    var i = 0
    while { var.i < var.passes }
        set var.i = { var.i + 1 }
        if { var.i > 1 }
            var ysv = { var.y0 - var.r + var.i * var.step }
            var yst = { floor(abs(var.ysv) * 1000 + 0.5) }
            var ysm = { mod(var.yst, 1000) }
            var ys = { (var.ysv < 0 && var.yst > 0 ? "-" : "") ^ floor(var.yst / 1000) ^ "." }
            set var.ys = { var.ys ^ (var.ysm < 10 ? "00" : (var.ysm < 100 ? "0" : "")) ^ var.ysm }
            echo >>{var.f} { "G1 Y" ^ var.ys ^ " F" ^ var.feed }
        var to = { mod(var.i, 2) == 1 ? var.xbs : var.xas }
        echo >>{var.f} { "G1 X" ^ var.to ^ " F" ^ var.feed }
    echo >>{var.f} ""

; Ending
echo >>{var.f} "; Cleanup"
echo >>{var.f} "G0 Z5 ; Final retract to safe height above stock top"
if { var.cool != 0 }
    echo >>{var.f} "M9 ; Coolant off"
echo >>{var.f} "M5.9 ; Stop spindle with safety wrapper"
echo >>{var.f} "G27 ; Park: raise Z fully, then move the table to its park position"
echo >>{var.f} "; Program ends automatically at end of file"
M291 P"Saved as nxt-facing.g. Check it, then start it from the Jobs screen." R"Facing job saved" S2
