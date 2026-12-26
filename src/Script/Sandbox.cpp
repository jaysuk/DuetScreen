/*
 * Sandbox.cpp
 *
 * Lua is built as C, so its errors are long jumps: nothing with a destructor may be alive across a call that can raise
 * one.
 */

#include "Sandbox.h"
#include <cstdlib>

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

namespace UI::Script
{
	namespace
	{
		constexpr int INSTRUCTIONS_PER_CHECK = 1000;

		/** The sandbox a state belongs to */
		Sandbox* owner(lua_State* state)
		{
			return *static_cast<Sandbox**>(lua_getextraspace(state));
		}
	} // namespace

	Sandbox::Sandbox(Limits limits)
		: m_limits(limits)
	{
		m_state = lua_newstate(&Sandbox::allocate, this);
		if (m_state != nullptr)
		{
			*static_cast<Sandbox**>(lua_getextraspace(m_state)) = this;
		}
	}

	Sandbox::~Sandbox()
	{
		if (m_state != nullptr)
		{
			lua_close(m_state);
		}
	}

	void* Sandbox::allocate(void* self, void* pointer, size_t oldSize, size_t newSize)
	{
		auto* sandbox = static_cast<Sandbox*>(self);
		// With no old block, oldSize says what kind of object is wanted, not a size
		const size_t held = pointer != nullptr ? oldSize : 0;
		if (newSize == 0)
		{
			std::free(pointer);
			sandbox->m_used -= held;
			return nullptr;
		}
		if (newSize > held && sandbox->m_used + (newSize - held) > sandbox->m_limits.memory)
		{
			return nullptr;
		}
		void* block = std::realloc(pointer, newSize);
		if (block != nullptr)
		{
			sandbox->m_used = sandbox->m_used - held + newSize;
		}
		return block;
	}

	void Sandbox::onCount(lua_State* state, lua_Debug*)
	{
		Sandbox* sandbox = owner(state);
		if (std::chrono::steady_clock::now() < sandbox->m_until)
		{
			return;
		}
		sandbox->m_stopped = true;
		// From now on every instruction raises, so a script that catches the error gets no further
		lua_sethook(state, &Sandbox::onCount, LUA_MASKCOUNT, 1);
		luaL_error(state, "the script ran too long");
	}

	int Sandbox::readPrinter(lua_State* state)
	{
		size_t length = 0;
		const char* path = luaL_checklstring(state, 1, &length);
		Sandbox* sandbox = owner(state);
		if (!sandbox->m_reader)
		{
			lua_pushnil(state);
			return 1;
		}
		const Value value = sandbox->m_reader({path, length});
		if (const bool* flag = std::get_if<bool>(&value))
		{
			lua_pushboolean(state, *flag);
		}
		else if (const double* number = std::get_if<double>(&value))
		{
			lua_pushnumber(state, *number);
		}
		else if (const std::string* text = std::get_if<std::string>(&value))
		{
			// Experiment only: running out of memory here would leak `value`
			lua_pushlstring(state, text->data(), text->size());
		}
		else
		{
			lua_pushnil(state);
		}
		return 1;
	}

	int Sandbox::sendGcode(lua_State* state)
	{
		size_t length = 0;
		const char* gcode = luaL_checklstring(state, 1, &length);
		if (Sandbox* sandbox = owner(state); sandbox->m_sender)
		{
			sandbox->m_sender({gcode, length});
		}
		return 0;
	}

	int Sandbox::entry(lua_State* state)
	{
		auto* request = static_cast<Request*>(lua_touserdata(state, 1));
		Sandbox* sandbox = owner(state);
		if (!sandbox->m_ready)
		{
			for (const luaL_Reg& library : {luaL_Reg{LUA_GNAME, luaopen_base},
											luaL_Reg{LUA_STRLIBNAME, luaopen_string},
											luaL_Reg{LUA_TABLIBNAME, luaopen_table},
											luaL_Reg{LUA_MATHLIBNAME, luaopen_math}})
			{
				luaL_requiref(state, library.name, library.func, 1);
				lua_pop(state, 1);
			}
			// Loading code, finalisers (which run unwatched) and message handlers (which run unwatched) are out
			for (const char* name : {"load",
									 "loadfile",
									 "dofile",
									 "require",
									 "print",
									 "collectgarbage",
									 "setmetatable",
									 "getmetatable",
									 "xpcall"})
			{
				lua_pushnil(state);
				lua_setglobal(state, name);
			}
			lua_register(state, "printer", &Sandbox::readPrinter);
			lua_register(state, "gcode", &Sandbox::sendGcode);
			sandbox->m_ready = true;
		}

		if (request->function == nullptr)
		{
			// "t": source text only, as bytecode isn't checked
			if (luaL_loadbufferx(state, request->source.data(), request->source.size(), "=script", "t") != LUA_OK)
			{
				return lua_error(state);
			}
			lua_call(state, 0, 0);
			return 0;
		}
		lua_getglobal(state, request->function);
		lua_call(state, 0, 1);
		size_t length = 0;
		if (const char* text = lua_tolstring(state, -1, &length))
		{
			request->result.assign(text, length);
		}
		return 0;
	}

	std::expected<std::string, std::string> Sandbox::protectedRun(Request& request)
	{
		if (m_state == nullptr)
		{
			return std::unexpected("there isn't memory for an interpreter");
		}
		if (m_stopped)
		{
			return std::unexpected("the script was stopped");
		}
		m_until = std::chrono::steady_clock::now() + m_limits.time;
		lua_sethook(m_state, &Sandbox::onCount, LUA_MASKCOUNT, INSTRUCTIONS_PER_CHECK);
		// Neither push allocates, so neither can raise outside the protected call
		lua_pushcfunction(m_state, &Sandbox::entry);
		lua_pushlightuserdata(m_state, &request);
		const int status = lua_pcall(m_state, 1, 0, 0);
		lua_sethook(m_state, nullptr, 0, 0);
		if (status != LUA_OK)
		{
			const char* message = lua_type(m_state, -1) == LUA_TSTRING ? lua_tostring(m_state, -1) : "failed";
			std::string error = m_stopped ? "the script ran too long" : message;
			lua_settop(m_state, 0);
			return std::unexpected(std::move(error));
		}
		return std::move(request.result);
	}

	std::expected<void, std::string> Sandbox::load(std::string_view source)
	{
		Request request{.source = source, .function = nullptr};
		auto result = protectedRun(request);
		if (!result)
		{
			return std::unexpected(std::move(result.error()));
		}
		return {};
	}

	std::expected<std::string, std::string> Sandbox::call(const char* function)
	{
		Request request{.source = {}, .function = function};
		return protectedRun(request);
	}
} // namespace UI::Script
