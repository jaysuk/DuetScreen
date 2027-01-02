; clear-offset.g: clear the work offset in use, after asking. NXT saves the change.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
var w = { move.motionSystems[0].workplaceNumber + 1 }
var name = { var.w <= 6 ? "G" ^ (53 + var.w) : "G59." ^ (var.w - 6) }
M291 P{"Set " ^ var.name ^ " back to machine zero and forget its probing?"} R"Clear work offset" S4 K{"Clear", "Cancel"} F1
if { input != 0 }
    M99
M98 P"nxt-wcs-clear.g" W{var.w}
