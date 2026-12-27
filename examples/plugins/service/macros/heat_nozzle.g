; Heat the selected tool to 200 C, for a nozzle change or a cold pull
if state.currentTool < 0
  abort "Select a tool first"
M568 P{state.currentTool} S200 R200 A2
