/*
 * LvKeyboard.cpp
 *
 *  Created on: 2025-06-16
 *      Author: Andy Everitt
 */

#include "LvKeyboard.h"
#include "Debug.h"

namespace UI
{
	LvKeyboard::LvKeyboard(const std::string& name, LvObj& parent)
		: LvKeyboardGen(name, parent)
	{
	}

	void LvKeyboard::setTextarea(LvTextarea* ta)
	{
		UI_LOCK();
		LvKeyboardGen::setTextarea(ta ? ta->getRootPtr() : nullptr);
	}

	LvTextarea* LvKeyboard::getTextarea() const
	{
		UI_LOCK();
		return static_cast<LvTextarea*>(LvObj::fromPtr(lv_keyboard_get_textarea(getRootPtr())));
	}
} // namespace UI
