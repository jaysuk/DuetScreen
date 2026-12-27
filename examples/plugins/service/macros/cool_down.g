; Turn the selected tool and the bed off
if state.currentTool >= 0
  M568 P{state.currentTool} A0
M140 S0
