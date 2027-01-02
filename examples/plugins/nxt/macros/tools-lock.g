; tools-lock.g: lock NXT's tool table against changes, or unlock it. NXT's own macro saves it.
if { !exists(global.nxtLoaded) || !global.nxtLoaded }
    abort { "NXT hasn''t started" }
if { !exists(global.nxtTTLocked) }
    abort { "This NXT has no tool table lock" }
set global.nxtTTLocked = { !global.nxtTTLocked }
M98 P"nxt-user-tools-sync.g"
