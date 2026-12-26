/*
 * Sandbox.h
 *
 * Experiment: run an untrusted Lua script with a cap on its memory and on how long each call may take, and with
 * nothing to reach but what the host gives it: printer(path) and gcode(text).
 */

#pragma once

#include <chrono>
#include <cstddef>
#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <variant>

struct lua_State;
struct lua_Debug;

namespace UI::Script
{
	/** What a script may use */
	struct Limits
	{
		size_t memory = 256 * 1024;			///< Bytes the script and its interpreter may hold
		std::chrono::milliseconds time{20}; ///< How long loading, or one call, may take
	};

	/** A value of the printer's, as a script gets it: nothing, a flag, a number or text */
	using Value = std::variant<std::monostate, bool, double, std::string>;

	/** One script in an interpreter of its own */
	class Sandbox
	{
	  public:
		/** An interpreter that may use no more than `limits` */
		explicit Sandbox(Limits limits = {});
		~Sandbox();

		Sandbox(const Sandbox&) = delete;
		Sandbox& operator=(const Sandbox&) = delete;

		/** What printer(path) answers with */
		void setReader(std::function<Value(std::string_view)> reader) { m_reader = std::move(reader); }

		/** What gcode(text) does */
		void setGcodeSender(std::function<void(std::string_view)> sender) { m_sender = std::move(sender); }

		/** Compile and run `source`, which defines the script's functions. @return Nothing, or why it failed */
		[[nodiscard]] std::expected<void, std::string> load(std::string_view source);

		/** Call the script's global `function`. @return What it returned as text, or why it failed */
		[[nodiscard]] std::expected<std::string, std::string> call(const char* function);

		/** Bytes the interpreter holds */
		size_t memoryUsed() const { return m_used; }

	  private:
		/** What a protected run is given */
		struct Request
		{
			std::string_view source;	///< To compile and run, when `function` is null
			const char* function;		///< The global to call
			std::string result{};		///< What it returned
		};

		std::expected<std::string, std::string> protectedRun(Request& request);

		static void* allocate(void* self, void* pointer, size_t oldSize, size_t newSize);
		static void onCount(lua_State* state, lua_Debug* debug);
		static int entry(lua_State* state);
		static int readPrinter(lua_State* state);
		static int sendGcode(lua_State* state);

		Limits m_limits;
		lua_State* m_state = nullptr;
		size_t m_used = 0;								 // Bytes allocated to the interpreter
		std::chrono::steady_clock::time_point m_until{}; // When the running call must have finished
		bool m_stopped = false;							 // It overran: it is not run again
		bool m_ready = false;							 // The libraries are set up
		std::function<Value(std::string_view)> m_reader;
		std::function<void(std::string_view)> m_sender;
	};
} // namespace UI::Script
