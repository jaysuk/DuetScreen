/*
 * DsUserPages.h
 *
 * <ds_user_pages/>: the pages the user made (layouts with a "page" object, see Layout.h), as views of the parent it is
 * written in. Its description is in registerXml().
 */

#pragma once

#include "helix_xml.h"

namespace UI::Xml::DsUserPages
{
	/** Register `<ds_user_pages>` with the XML engine */
	void registerXml();
} // namespace UI::Xml::DsUserPages
