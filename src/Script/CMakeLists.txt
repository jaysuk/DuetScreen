# Experiment: Lua scripting. Lua's sources are unpacked into libraries/lua (not committed).
set(LUA_DIR ${CMAKE_SOURCE_DIR}/libraries/lua/src)
file(GLOB LUA_SOURCES ${LUA_DIR}/*.c)
list(REMOVE_ITEM LUA_SOURCES ${LUA_DIR}/lua.c ${LUA_DIR}/luac.c)

add_library(lua_vendored STATIC ${LUA_SOURCES})
target_include_directories(lua_vendored SYSTEM PUBLIC ${LUA_DIR})
target_compile_options(lua_vendored PRIVATE -w)

target_link_libraries(DuetScreen.lib PRIVATE lua_vendored)
target_sources(DuetScreen.lib PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Sandbox.cpp
                                      ${CMAKE_CURRENT_SOURCE_DIR}/ScriptRunner.cpp
                                      ${CMAKE_CURRENT_SOURCE_DIR}/LuaPresenter.cpp)
