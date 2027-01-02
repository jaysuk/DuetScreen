; check-probe.g: measure how well the touch probe (B0) or the toolsetter (B1) repeats, with NXT's M6523, after asking.
; M6523 moves in X and Y at the height it starts at, so Z is raised first. It writes its result to the console.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
while { iterations < #move.axes }
    if { !move.axes[iterations].homed }
        abort { "Home all axes first" }
if { param.B == 0 }
    if { !global.nxtFeatureTouchProbe }
        abort { "NXT''s touch probe isn''t turned on" }
    if { global.nxtTouchProbeRefPos == null }
        abort { "NXT has no reference surface: run datum setup" }
    M291 P"Check the touch probe? Z is raised, the probe is loaded if needed, then it touches the reference surface 10 times." R"Check probe" S4 K{"Check", "Cancel"} F1
else
    if { !global.nxtFeatureToolSetter }
        abort { "NXT''s toolsetter isn''t turned on" }
    if { global.nxtToolSetterPos == null }
        abort { "NXT has no toolsetter position: run datum setup" }
    if { state.currentTool < 0 }
        abort { "Load a tool first: it is what touches the toolsetter" }
    if { state.currentTool == global.nxtProbeToolID }
        abort { "Unload the probe and load a tool first" }
    M291 P"Check the toolsetter? The loaded tool touches it 10 times. It must be short enough to pass over it with Z raised." R"Check toolsetter" S4 K{"Check", "Cancel"} F1
if { input != 0 }
    M99
G90
G53 G0 Z{move.axes[2].max}
M6523 B{param.B} C10
G53 G0 Z{move.axes[2].max}
M291 P"The check is done. The console shows how far apart the 10 touches were." R"Check done" S2
