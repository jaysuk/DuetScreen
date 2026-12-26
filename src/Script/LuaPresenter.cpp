/*
 * LuaPresenter.cpp
 */

#include "LuaPresenter.h"
#include "Debug.h"
#include "ObjectModel/Tree/Tree.h"
#include "UI/Core/Model.h"
#include "UI/Lvgl/LvObj.h"
#include "UI/Xml/Runtime/Services.h"

namespace UI::Script
{
	namespace
	{
		std::string s_script;
		constexpr uint32_t COLLECT_PERIOD_MS = 50;
		constexpr std::chrono::milliseconds NOT_RESPONDING{1000};

		Value readModel(std::string_view path)
		{
			MODEL_LOCK();
			const OM::Node& node = OM::Tree::get().root().at(path);
			if (!node.isValue())
			{
				return std::monostate{};
			}
			switch (node.kind())
			{
			case OM::Node::Kind::boolean: return node.integer() != 0;
			case OM::Node::Kind::number: return node.number();
			default: return std::string(node.text());
			}
		}
	} // namespace

	LuaPresenter::LuaPresenter()
		: XmlPresenter("lua_demo")
	{
	}

	void LuaPresenter::setScript(std::string source)
	{
		s_script = std::move(source);
	}

	void LuaPresenter::fields(UI::Xml::FieldVisitor& f)
	{
		f.field("text", m_text, "What the script's update() returned");
	}

	LuaPresenter::~LuaPresenter()
	{
		if (m_timer != nullptr)
		{
			UI_LOCK();
			lv_timer_delete(m_timer);
		}
	}

	void LuaPresenter::onInit()
	{
		m_runner.emplace(s_script, &readModel);
		m_timer = lv_timer_create(
			[](lv_timer_t* timer) { static_cast<LuaPresenter*>(lv_timer_get_user_data(timer))->collect(); },
			COLLECT_PERIOD_MS,
			this);
		registerEventListener<EventType::ObjectModelChanged>([this]() { m_runner->request(); });
		m_runner->request();
	}

	void LuaPresenter::collect()
	{
		const Outcome outcome = m_runner->take();
		for (const auto& gcode : outcome.gcodes)
		{
			UI::Xml::Services::sendGcode(gcode);
		}
		if (m_runner->busyFor() > NOT_RESPONDING)
		{
			m_text.set("script not responding");
		}
		else if (outcome.text)
		{
			m_text.set(*outcome.text);
		}
	}
} // namespace UI::Script
