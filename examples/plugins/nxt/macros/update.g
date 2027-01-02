; update.g: pause NXT's background tasks before an NXT update, or start them again with S1, after asking. NXT's M6525
; does it.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
if { exists(param.S) }
    M291 P"Finish the NXT update? NXT''s background tasks start again." R"Finish update" S4 K{"Finish", "Cancel"} F1
    if { input != 0 }
        M99
    M6525 S1
else
    M291 P"Prepare for an NXT update? NXT stops counting, idle actions and light changes until you finish or restart." R"Prepare for update" S4 K{"Prepare", "Cancel"} F1
    if { input != 0 }
        M99
    M6525
