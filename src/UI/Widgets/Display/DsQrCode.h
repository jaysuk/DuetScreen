/*
 * DsQrCode.h
 *
 * <ds_qrcode>: a text, such as a web address, as a QR code to scan with a phone. Its attributes are in registerXml().
 */

#pragma once

#include "UI/Lvgl/LvObj.h"
#include "helix_xml.h"
#include <string>

namespace UI::Xml
{
	/** A QR code: LVGL's, hidden while it has nothing to show. */
	class DsQrCode : public LvObj
	{
	  public:
		/**
		 * Create a QR code with no text.
		 *
		 * @param name The widget's name
		 * @param parent What it is in
		 */
		DsQrCode(const std::string& name, lv_obj_t* parent);

		/** Register `<ds_qrcode>` with the XML engine. */
		static void registerXml();

		/**
		 * Show @p data, or hide the code if it is empty or too long for one.
		 *
		 * @param data The text to encode
		 */
		void setData(const char* data);

	  private:
		/** `bind_data` observer: show the subject's text. */
		static void dataObserverCb(lv_observer_t* observer, lv_subject_t* subject);

		/** `<ds_qrcode>` create callback: create the C++ code, deleted with its widget. */
		static void* xmlCreate(lv_xml_parser_state_t* state, const char** attrs);

		/** `<ds_qrcode>` apply callback: lv_obj attributes, then the code's own. */
		static void xmlApply(lv_xml_parser_state_t* state, const char** attrs);
	};
} // namespace UI::Xml
