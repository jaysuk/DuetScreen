/*
 * ScriptRunner.cpp
 */

#include "ScriptRunner.h"
#include <condition_variable>
#include <mutex>
#include <thread>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace UI::Script
{
	struct ScriptRunner::State
	{
		std::string source;
		std::function<Value(std::string_view)> reader;
		Limits limits;

		std::mutex mutex; // Guards everything below. Never held while the script runs.
		std::condition_variable wake;
		bool wanted = false;
		bool quit = false;
		std::optional<std::chrono::steady_clock::time_point> started; // Of the run going on
		Outcome outcome;
	};

	ScriptRunner::ScriptRunner(std::string source, std::function<Value(std::string_view)> reader, Limits limits)
		: m_state(std::make_shared<State>())
	{
		m_state->source = std::move(source);
		m_state->reader = std::move(reader);
		m_state->limits = limits;
		// Detached: joining would make the caller wait for a stuck script
		std::thread(&ScriptRunner::work, m_state).detach();
	}

	ScriptRunner::~ScriptRunner()
	{
		{
			std::lock_guard lock(m_state->mutex);
			m_state->quit = true;
		}
		m_state->wake.notify_one();
	}

	void ScriptRunner::request()
	{
		{
			std::lock_guard lock(m_state->mutex);
			m_state->wanted = true;
		}
		m_state->wake.notify_one();
	}

	Outcome ScriptRunner::take()
	{
		std::lock_guard lock(m_state->mutex);
		return std::exchange(m_state->outcome, {});
	}

	std::chrono::milliseconds ScriptRunner::busyFor() const
	{
		std::lock_guard lock(m_state->mutex);
		if (!m_state->started)
		{
			return std::chrono::milliseconds(0);
		}
		return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()
																	  - *m_state->started);
	}

	void ScriptRunner::work(std::shared_ptr<State> state)
	{
#ifdef __linux__
		// Below the screen's own threads, so a stuck script takes only the time they leave
		setpriority(PRIO_PROCESS, static_cast<id_t>(syscall(SYS_gettid)), 10);
#endif
		Sandbox sandbox(state->limits);
		sandbox.setReader(state->reader);
		sandbox.setGcodeSender(
			[raw = state.get()](std::string_view gcode)
			{
				std::lock_guard lock(raw->mutex);
				if (raw->outcome.gcodes.size() < MAX_GCODES)
				{
					raw->outcome.gcodes.emplace_back(gcode);
				}
			});

		std::optional<std::expected<void, std::string>> loaded;
		std::unique_lock lock(state->mutex);
		while (true)
		{
			state->wake.wait(lock, [&] { return state->wanted || state->quit; });
			if (state->quit)
			{
				return;
			}
			state->wanted = false;
			state->started = std::chrono::steady_clock::now();
			lock.unlock();

			if (!loaded)
			{
				loaded = sandbox.load(state->source);
			}
			std::string text;
			if (*loaded)
			{
				const auto result = sandbox.call("update");
				text = result ? *result : result.error();
			}
			else
			{
				text = loaded->error();
			}

			lock.lock();
			state->started.reset();
			state->outcome.text = std::move(text);
		}
	}
} // namespace UI::Script
