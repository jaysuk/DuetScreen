/*
 * DsQrCode.cpp
 */

#include "DsQrCode.h"
#include "UI/Widgets/WidgetSupport.h"
#include "UI/Widgets/Widgets.h"
#include "src/xml/parsers/lv_xml_obj_parser.h"
#include <cstring>

namespace UI::Xml
{
	using namespace WidgetSupport;

	DsQrCode::DsQrCode(const std::string& name, lv_obj_t* parent)
		: LvObj(lv_qrcode_create, name, parent)
	{
		// Black on white with a margin whatever the theme, as phones need
		lv_qrcode_set_quiet_zone(getRootPtr(), true);
		lv_obj_add_flag(getRootPtr(), LV_OBJ_FLAG_HIDDEN);
	}

	void DsQrCode::registerXml()
	{
		Widgets::add({.name = "ds_qrcode",
					  .extends = "lv_obj",
					  .description =
						  "A text, such as a web address, as a QR code to scan with a phone: black on white in any "
						  "theme, so that it can be read. Hidden while there is no text, or too much for a code.",
					  .example = R"(<ds_qrcode size="140" data="https://docs.duet3d.com"/>)",
					  .attributes = {{"size", "How wide and high it is (default 140)"},
									 {"data", "The text, if there is no `bind_data`"},
									 {"bind_data", "Follow a text subject for the text", AttributeKind::Subject}}},
					 xmlCreate,
					 xmlApply);
	}

	void DsQrCode::setData(const char* data)
	{
		const size_t length = data != nullptr ? std::strlen(data) : 0;
		const bool shown =
			length > 0 && lv_qrcode_update(getRootPtr(), data, static_cast<uint32_t>(length)) == LV_RESULT_OK;
		lv_obj_set_flag(getRootPtr(), LV_OBJ_FLAG_HIDDEN, !shown);
	}

	void DsQrCode::dataObserverCb(lv_observer_t* observer, lv_subject_t* subject)
	{
		static_cast<DsQrCode*>(lv_observer_get_user_data(observer))->setData(lv_subject_get_string(subject));
	}

	void* DsQrCode::xmlCreate(lv_xml_parser_state_t* state, const char** attrs)
	{
		auto* code = new DsQrCode(attrOr(attrs, "name", "qrcode"), parentOf(state));
		deleteWith(code->getRootPtr(), code);
		return code->getRootPtr();
	}

	void DsQrCode::xmlApply(lv_xml_parser_state_t* state, const char** attrs)
	{
		lv_xml_obj_apply(state, attrs);

		lv_obj_t* root = itemOf(state);
		auto& code = static_cast<DsQrCode&>(*LvObj::fromPtr(root));
		// A code is drawn for its size, so that comes first
		lv_qrcode_set_size(root, lv_xml_to_length(attrOr(attrs, "size", "140")));
		if (const char* data = lv_xml_get_value_of(attrs, "data"))
		{
			code.setData(data);
		}
		if (lv_subject_t* subject = findSubject(state, attrs, "bind_data"))
		{
			lv_subject_add_observer_obj(subject, dataObserverCb, root, &code);
		}
	}
} // namespace UI::Xml
