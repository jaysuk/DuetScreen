# Backing up the screen's settings and layouts to the Duet backup service
target_sources(
  DuetScreen.lib
  PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/DuetBackupClient.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ScreenBackup.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ZipStore.cpp
)
