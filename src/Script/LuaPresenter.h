/*
 * LuaPresenter.h
 *
 * Experiment: a presenter whose `presenter.text` is what a Lua script's update() returns, run again whenever the
 * object model changes. The script is given in code; a real one would come from a plugin.
 */

#pragma once

#include "Script/ScriptRunner.h"
#include "lvgl/lvgl.h"
#include "UI/Xml/Binding/Subjects.h"
#include "UI/Xml/View/XmlPresenter.h"
#include <optional>
#include <string>

namespace UI::Script
{
	class LuaPresenter : public UI::Xml::XmlPresenter
	{
	  public:
		LuaPresenter();

		~LuaPresenter() override;

		/** The script presenters made from now on run */
		static void setScript(std::string source);

		void fields(UI::Xml::FieldVisitor& f) override;

	  private:
		void onInit() override;

		/** Show what the script has done since the last time, or that it isn't answering */
		void collect();

		std::optional<ScriptRunner> m_runner;
		lv_timer_t* m_timer = nullptr; // Calls collect()
		UI::Xml::StringSubject<96> m_text{""};
	};
} // namespace UI::Script
