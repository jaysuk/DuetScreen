/*
 * ScriptRunner.h
 *
 * Experiment: a script on a thread of its own. Nothing here waits for the script, so one that is stuck holds up only
 * itself: the caller asks for update() to be run and collects what came of it later.
 */

#pragma once

#include "Script/Sandbox.h"
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace UI::Script
{
	/** What a script has done since it was last asked */
	struct Outcome
	{
		std::optional<std::string> text;  ///< What the last run of update() returned, or why it couldn't
		std::vector<std::string> gcodes;  ///< What it asked to have sent, in order
	};

	class ScriptRunner
	{
	  public:
		/** The most G-code lines kept until they are taken: more are dropped */
		static constexpr size_t MAX_GCODES = 16;

		/**
		 * Start a thread for `source`.
		 * @param reader What printer(path) answers with. It is called on the script's thread.
		 */
		ScriptRunner(std::string source, std::function<Value(std::string_view)> reader, Limits limits = {});

		/** Tell the thread to finish. Never waits for it: a stuck script ends when its call does. */
		~ScriptRunner();

		ScriptRunner(const ScriptRunner&) = delete;
		ScriptRunner& operator=(const ScriptRunner&) = delete;

		/** Run update() soon. Requests made while it runs add up to one more run. */
		void request();

		/** What has happened since the last take() */
		Outcome take();

		/** How long the run going on has taken; zero when none is */
		std::chrono::milliseconds busyFor() const;

	  private:
		struct State; // Shared with the thread, which may outlive the runner

		static void work(std::shared_ptr<State> state);

		std::shared_ptr<State> m_state;
	};
} // namespace UI::Script
