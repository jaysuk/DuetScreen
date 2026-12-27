/*
 * PagesSource.cpp
 */

#include "PagesSource.h"
#include "Debug.h"

namespace UI::Xml
{
	void PageRow::fields(FieldVisitor& f)
	{
		f.field("slot", slot, "The page's slot, which is also the name it is opened by");
		f.field("title", title, "Its title");
	}

	PagesSource::PagesSource()
		: DataSource("pages")
	{
		Layouts::addListener(this);
	}

	PagesSource::~PagesSource()
	{
		Layouts::removeListener(this);
	}

	void PagesSource::fields(FieldVisitor& f)
	{
		f.field("count", m_count, "How many pages there are besides the built-in ones");
		f.list("list", m_list, "The pages the user or a plugin added, in slot order");
	}

	void PagesSource::update()
	{
		ZoneScoped;
		const std::vector<std::string> pages = Layouts::pages();
		m_count.set(static_cast<int32_t>(pages.size()));
		m_list.sync(pages.size(),
					[&pages](PageRow& row, size_t i)
					{
						row.slot.set(pages[i]);
						const Layout* layout = Layouts::find(pages[i]);
						row.title.set(layout && layout->page ? layout->page->title : pages[i]);
					});
	}
} // namespace UI::Xml
