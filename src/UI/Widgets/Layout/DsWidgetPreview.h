/*
 * DsWidgetPreview.h
 *
 * `<ds_widget_preview bind_widget="…">`: a widget of the pool (UI/Xml/Layout/WidgetCatalogue.h) as it would look once
 * added, built with its default settings at its default size and scaled down to fit. It can't be touched, so nothing
 * in it sends anything to the printer.
 */

#pragma once

#include "UI/Xml/Layout/Geometry.h"
#include "helix_xml.h"
#include "lvgl/lvgl.h"
#include <string>

namespace UI::Xml
{
	struct WidgetDef;

	class DsWidgetPreview
	{
	  public:
		/** Show in `container` the widget `id` names, following it */
		DsWidgetPreview(lv_obj_t* container, lv_subject_t* id);

		/** Make `<ds_widget_preview>` available to XML */
		static void registerXml();

		/** The size `widget` is shown at before it is scaled: its default, or one that suits where it goes */
		static Size naturalSize(const WidgetDef& widget);

	  private:
		/** XML: create the container */
		static void* xmlCreate(lv_xml_parser_state_t* state, const char** attrs);

		/** XML: apply the attributes */
		static void xmlApply(lv_xml_parser_state_t* state, const char** attrs);

		/** Build the widget named now, replacing the one shown */
		void show();

		/** Scale the widget to what room there is */
		void fit();

		lv_obj_t* m_container;		 // What the preview fills
		lv_subject_t* m_id;			 // The id of the widget to show; empty for none
		lv_obj_t* m_box = nullptr;	 // The widget's natural size, scaled
		std::string m_shown;		 // The id shown
	};
} // namespace UI::Xml
