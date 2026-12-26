/*
 * test_lua_sandbox.cpp
 *
 * Experiment: what a Lua script can and can't do to the screen when it runs under UI::Script::Sandbox, and what it
 * costs. The measurements are printed with a "[measure]" prefix.
 */

#include "Script/Sandbox.h"
#include <chrono>
#include <cstdio>
#include <gtest/gtest.h>
#include <string>
#include <vector>

using UI::Script::Limits;
using UI::Script::Sandbox;
using UI::Script::Value;

namespace
{
	/** Load `source` and call its run() */
	std::expected<std::string, std::string> run(Sandbox& sandbox, std::string_view source)
	{
		if (auto loaded = sandbox.load(source); !loaded)
		{
			return std::unexpected(loaded.error());
		}
		return sandbox.call("run");
	}

	double millisecondsFor(const auto& work)
	{
		const auto start = std::chrono::steady_clock::now();
		work();
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
	}

	/** `body` runs for ever unless the sandbox stops it: it must, soon after the time limit */
	void expectStopped(std::string_view body)
	{
		Sandbox sandbox(Limits{.memory = 256 * 1024, .time = std::chrono::milliseconds(20)});
		std::expected<std::string, std::string> result;
		const double taken = millisecondsFor([&] { result = run(sandbox, body); });
		ASSERT_FALSE(result) << body;
		EXPECT_NE(result.error().find("ran too long"), std::string::npos) << result.error();
		EXPECT_LT(taken, 200.0) << body;
		std::printf("[measure] stopped after %.1f ms (limit 20): %.*s\n",
					taken,
					static_cast<int>(body.size()),
					body.data());
	}
} // namespace

TEST(TestLuaSandbox, AScriptReadsThePrinterAndReturnsText)
{
	Sandbox sandbox;
	sandbox.setReader(
		[](std::string_view path) -> Value
		{
			if (path == "heat.current")
				return 61.5;
			if (path == "state.status")
				return std::string("idle");
			return std::monostate{};
		});
	const auto result = run(sandbox, R"(
		function run()
			return string.format("%s %.1f %s", printer("state.status"), printer("heat.current"), tostring(printer("nope")))
		end)");
	ASSERT_TRUE(result) << result.error();
	EXPECT_EQ(*result, "idle 61.5 nil");
}

TEST(TestLuaSandbox, AScriptSendsGcodeThroughTheHost)
{
	Sandbox sandbox;
	std::vector<std::string> sent;
	sandbox.setGcodeSender([&](std::string_view gcode) { sent.emplace_back(gcode); });
	ASSERT_TRUE(run(sandbox, R"(function run() gcode("M106 S1") end)"));
	EXPECT_EQ(sent, std::vector<std::string>{"M106 S1"});
}

TEST(TestLuaSandbox, AScriptCannotReachFilesOrTheSystem)
{
	for (const char* name : {"io",
							 "os",
							 "require",
							 "package",
							 "debug",
							 "load",
							 "loadfile",
							 "dofile",
							 "coroutine",
							 "setmetatable",
							 "getmetatable",
							 "xpcall",
							 "collectgarbage",
							 "print"})
	{
		Sandbox sandbox;
		const auto result = run(sandbox, std::string("function run() return type(") + name + ") end");
		ASSERT_TRUE(result) << name << ": " << result.error();
		EXPECT_EQ(*result, "nil") << name;
	}
}

TEST(TestLuaSandbox, EndlessLoopsAreStopped)
{
	expectStopped("function run() while true do end end");
	// Catching the error must not keep it going
	expectStopped("function run() while true do pcall(function() while true do end end) end end");
	// Nor must a script that loops while it loads
	expectStopped("while true do end");
}

TEST(TestLuaSandbox, RunawayMemoryIsRefused)
{
	for (const char* body : {"function run() local t = {} while true do t[#t + 1] = string.rep('x', 1024) end end",
							 "function run() return string.rep('x', 100000000) end",
							 "function run() local function f() return f() + 1 end local function g() g() end g() end"})
	{
		Sandbox sandbox(Limits{.memory = 256 * 1024, .time = std::chrono::milliseconds(500)});
		const auto result = run(sandbox, body);
		ASSERT_FALSE(result) << body;
		EXPECT_LE(sandbox.memoryUsed(), 256u * 1024u) << body;
	}
}

TEST(TestLuaSandbox, AStoppedScriptIsNotRunAgain)
{
	Sandbox sandbox;
	ASSERT_FALSE(run(sandbox, "function run() while true do end end"));
	const auto again = sandbox.call("run");
	ASSERT_FALSE(again);
	EXPECT_NE(again.error().find("stopped"), std::string::npos) << again.error();
}

TEST(TestLuaSandbox, AnOrdinaryErrorIsReportedAndTheScriptStillRuns)
{
	Sandbox sandbox;
	ASSERT_TRUE(sandbox.load("n = 0 function run() n = n + 1 if n == 1 then error('oops') end return 'ok' end"));
	const auto first = sandbox.call("run");
	ASSERT_FALSE(first);
	EXPECT_NE(first.error().find("oops"), std::string::npos);
	const auto second = sandbox.call("run");
	ASSERT_TRUE(second) << second.error();
	EXPECT_EQ(*second, "ok");
}

TEST(TestLuaSandbox, MeasureCost)
{
	Sandbox sandbox;
	sandbox.setReader([](std::string_view) -> Value { return 42.0; });
	ASSERT_TRUE(sandbox.load(
		R"(function run() return string.format("Chamber %.1f C", (printer("a") + printer("b")) / 2) end)"));
	std::printf("[measure] memory with a small script loaded: %zu bytes\n", sandbox.memoryUsed());
	constexpr int CALLS = 10000;
	const double taken = millisecondsFor(
		[&]
		{
			for (int i = 0; i < CALLS; i++)
			{
				ASSERT_TRUE(sandbox.call("run"));
			}
		});
	std::printf("[measure] one update: %.2f microseconds\n", taken * 1000.0 / CALLS);
	std::printf("[measure] memory after %d updates: %zu bytes\n", CALLS, sandbox.memoryUsed());
}

/* The known hole: the limit is checked between Lua instructions, so one long call into C runs to its end */
TEST(TestLuaSandbox, MeasureAPatternThatOutrunsTheTimeLimit)
{
	for (const int length : {100, 200, 400})
	{
		Sandbox sandbox(Limits{.memory = 256 * 1024, .time = std::chrono::milliseconds(20)});
		const std::string body =
			"function run() return tostring(string.find(string.rep('a', " + std::to_string(length) + "), '.-.-.-b')) end";
		const double taken = millisecondsFor([&] { (void)run(sandbox, body); });
		std::printf("[measure] pattern search over %d characters took %.1f ms (limit 20)\n", length, taken);
	}
}
