; Lift the head 10 mm and move it to the front left
if !move.axes[0].homed || !move.axes[1].homed || !move.axes[2].homed
  abort "Home all axes first"
G91
G1 Z10 F600
G90
G1 X{move.axes[0].min + 10} Y{move.axes[1].min + 10} F6000
