/*
 * DsWidgetPreview.cpp
 */

#include "DsWidgetPreview.h"
#include "DsView.h"
#include "UI/Widgets/WidgetSupport.h"
#include "UI/Widgets/Widgets.h"
#include "UI/Xml/Layout/WidgetCatalogue.h"
#include "UI/Xml/View/XmlView.h"
#include "src/xml/parsers/lv_xml_obj_parser.h"
#include <algorithm>

namespace UI::Xml
{
	using namespace WidgetSupport;

	DsWidgetPreview::DsWidgetPreview(lv_obj_t* container, lv_subject_t* id)
		: m_container(container)
		, m_id(id)
	{
		lv_obj_remove_flag(container, LV_OBJ_FLAG_SCROLLABLE);
		lv_obj_add_event_cb(
			container,
			[](lv_event_t* e) { static_cast<DsWidgetPreview*>(lv_event_get_user_data(e))->fit(); },
			LV_EVENT_SIZE_CHANGED,
			this);
		lv_subject_add_observer_obj(
			id,
			[](lv_observer_t* observer, lv_subject_t*)
			{ static_cast<DsWidgetPreview*>(lv_observer_get_user_data(observer))->show(); },
			container,
			this);
	}

	void DsWidgetPreview::registerXml()
	{
		Widgets::add({.name = "ds_widget_preview",
					  .extends = "lv_obj",
					  .description = "A widget of the pool as it would look once added: built with its default "
									 "settings at its default size, scaled down to fit. It can't be touched.",
					  .example = R"(<ds_widget_preview bind_widget="presenter.picked" width="300" height="200"/>)",
					  .attributes = {{"bind_widget",
									  "Follow a text subject naming the widget to show; nothing while it is empty",
									  AttributeKind::Subject}},
					  .exampleSubjects = {{"presenter.picked", "string", "axes"}}},
					 xmlCreate,
					 xmlApply);
	}

	Size DsWidgetPreview::naturalSize(const WidgetDef& widget)
	{
		// A widget file gives a size where it can go on the dashboard; the sidebar's and status bar's don't
		if (widget.defaultSize.width > 40 || widget.defaultSize.height > 40)
		{
			return widget.defaultSize;
		}
		const bool statusBar = std::find(widget.slots.begin(), widget.slots.end(), "status_bar") != widget.slots.end();
		return statusBar ? Size{160, 40} : Size{92, 96};
	}

	void* DsWidgetPreview::xmlCreate(lv_xml_parser_state_t* state, const char** /* attrs */)
	{
		return lv_obj_create(parentOf(state));
	}

	void DsWidgetPreview::xmlApply(lv_xml_parser_state_t* state, const char** attrs)
	{
		lv_xml_obj_apply(state, attrs);
		lv_obj_t* container = itemOf(state);
		if (ownerOf<DsWidgetPreview>(container) != nullptr)
		{
			return;
		}
		lv_subject_t* id = findSubject(state, attrs, "bind_widget");
		if (id != nullptr)
		{
			deleteWith(container, new DsWidgetPreview(container, id));
		}
	}

	void DsWidgetPreview::show()
	{
		const std::string id = lv_subject_get_string(m_id);
		if (id == m_shown)
		{
			return;
		}
		m_shown = id;
		lv_obj_clean(m_container);
		m_box = nullptr;
		const WidgetDef* widget = WidgetCatalogue::find(id);
		if (widget == nullptr)
		{
			return;
		}
		const Size size = naturalSize(*widget);
		m_box = lv_obj_create(m_container);
		lv_obj_remove_style_all(m_box);
		lv_obj_remove_flag(m_box, LV_OBJ_FLAG_SCROLLABLE);
		lv_obj_set_size(m_box, size.width, size.height);
		lv_obj_align(m_box, LV_ALIGN_CENTER, 0, 0);

		auto* view = new XmlView("preview_widget", m_box, widget->component, nullptr, widget->propsFor({}));
		lv_obj_set_size(view->getRootPtr(), LV_PCT(100), LV_PCT(100));
		deleteWith(view->getRootPtr(), view);
		DsView::showWithParent(*view, m_container);

		// Over the widget, so that nothing in it can be pressed
		lv_obj_t* shield = lv_obj_create(m_container);
		lv_obj_remove_style_all(shield);
		lv_obj_set_name(shield, "shield");
		lv_obj_set_size(shield, LV_PCT(100), LV_PCT(100));
		lv_obj_add_flag(shield, LV_OBJ_FLAG_CLICKABLE);
		fit();
	}

	void DsWidgetPreview::fit()
	{
		if (m_box == nullptr)
		{
			return;
		}
		lv_obj_update_layout(m_container);
		const int32_t width = lv_obj_get_content_width(m_container);
		const int32_t height = lv_obj_get_content_height(m_container);
		const int32_t boxWidth = lv_obj_get_width(m_box);
		const int32_t boxHeight = lv_obj_get_height(m_box);
		if (width <= 0 || height <= 0 || boxWidth <= 0 || boxHeight <= 0)
		{
			return;
		}
		const int32_t scale = std::min({static_cast<int32_t>(LV_SCALE_NONE),
										width * LV_SCALE_NONE / boxWidth,
										height * LV_SCALE_NONE / boxHeight});
		lv_obj_set_style_transform_pivot_x(m_box, boxWidth / 2, LV_PART_MAIN);
		lv_obj_set_style_transform_pivot_y(m_box, boxHeight / 2, LV_PART_MAIN);
		lv_obj_set_style_transform_scale(m_box, scale, LV_PART_MAIN);
	}
} // namespace UI::Xml
