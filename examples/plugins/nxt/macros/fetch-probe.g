; fetch-probe.g: raise Z and load NXT's probe, as NXT's web page does. NXT measures its reference surface itself.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
if { !exists(global.nxtProbeToolID) || global.nxtProbeToolID == null }
    abort { "NXT has no probe tool set" }
while { iterations < #move.axes }
    if { !move.axes[iterations].homed }
        abort { "Home all axes first" }

G90
M98 P"nxt-probe-tool-sync.g"
G53 G0 Z{move.axes[2].max}
T{global.nxtProbeToolID}
