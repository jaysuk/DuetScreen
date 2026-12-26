/*
 * test_lua_runner.cpp
 *
 * Experiment: a script on its own thread (UI::Script::ScriptRunner). A stuck one must hold up nothing else.
 */

#include "Script/ScriptRunner.h"
#include <cstdio>
#include <gtest/gtest.h>
#include <thread>

using namespace std::chrono_literals;
using UI::Script::Outcome;
using UI::Script::ScriptRunner;
using UI::Script::Value;

namespace
{
	/* One call into C that takes a second or two, which the time limit can't interrupt */
	constexpr const char* STUCK = "function update() return tostring(string.find(string.rep('a', 300), '.-.-.-b')) end";

	Value nothing(std::string_view)
	{
		return std::monostate{};
	}

	/** Wait for the runner's next text */
	Outcome waitFor(ScriptRunner& runner, std::chrono::milliseconds limit = 10s)
	{
		Outcome all;
		const auto until = std::chrono::steady_clock::now() + limit;
		while (!all.text && std::chrono::steady_clock::now() < until)
		{
			Outcome next = runner.take();
			all.text = std::move(next.text);
			all.gcodes.insert(all.gcodes.end(), next.gcodes.begin(), next.gcodes.end());
			std::this_thread::sleep_for(50us);
		}
		return all;
	}

	auto timed(const auto& work)
	{
		const auto start = std::chrono::steady_clock::now();
		work();
		return std::chrono::steady_clock::now() - start;
	}
} // namespace

TEST(TestLuaRunner, ResultsAndGcodeArriveLater)
{
	ScriptRunner runner("function update() gcode('M106 S1') return 'done' end", &nothing);
	runner.request();
	const auto outcome = waitFor(runner);
	EXPECT_EQ(outcome.text, "done");
	EXPECT_EQ(outcome.gcodes, std::vector<std::string>{"M106 S1"});
}

TEST(TestLuaRunner, AStuckScriptHoldsUpNeitherTheCallerNorAnotherScript)
{
	ScriptRunner stuck(STUCK, &nothing);
	ScriptRunner other("function update() return 'fine' end", &nothing);
	EXPECT_LT(timed([&] { stuck.request(); }), 10ms);
	std::this_thread::sleep_for(100ms);
	EXPECT_GE(stuck.busyFor(), 50ms);
	other.request();
	EXPECT_EQ(waitFor(other, 500ms).text, "fine");
	EXPECT_FALSE(stuck.take().text);
}

TEST(TestLuaRunner, ClosingAStuckScriptDoesNotWaitForIt)
{
	auto runner = std::make_unique<ScriptRunner>(STUCK, &nothing);
	runner->request();
	std::this_thread::sleep_for(100ms);
	EXPECT_LT(timed([&] { runner.reset(); }), 10ms);
}

TEST(TestLuaRunner, RequestsMadeDuringARunAddUpToOne)
{
	ScriptRunner runner("n = 0 function update() n = n + 1 local t = 0 for i = 1, 100000 do t = t + i end return n end",
						&nothing);
	for (int i = 0; i < 100; i++)
	{
		runner.request();
	}
	std::this_thread::sleep_for(500ms);
	const auto outcome = runner.take();
	ASSERT_TRUE(outcome.text);
	EXPECT_LE(std::stoi(*outcome.text), 2);
}

TEST(TestLuaRunner, AFloodOfGcodeIsCut)
{
	ScriptRunner runner("function update() for i = 1, 200 do gcode('G4 P0') end return 'ok' end", &nothing);
	runner.request();
	EXPECT_EQ(waitFor(runner).gcodes.size(), ScriptRunner::MAX_GCODES);
}

TEST(TestLuaRunner, MeasureTheCostOfAThread)
{
	ScriptRunner runner("function update() return 'x' end", &nothing);
	runner.request();
	waitFor(runner);
	constexpr int RUNS = 500;
	const auto taken = timed(
		[&]
		{
			for (int i = 0; i < RUNS; i++)
			{
				runner.request();
				ASSERT_TRUE(waitFor(runner).text);
			}
		});
	std::printf("[measure] request to result across threads: %.0f microseconds\n",
				std::chrono::duration<double, std::micro>(taken).count() / RUNS);
}
