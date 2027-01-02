; restart.g: restart the Duet, after asking. It works when NXT hasn't started too: that is when a restart may help.
M291 P"Restart the Duet? The spindle and coolant stop, and the mill must be homed again." R"Restart" S4 K{"Restart", "Cancel"} F1
if { input != 0 }
    M99
M999
