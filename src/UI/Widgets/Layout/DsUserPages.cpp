/*
 * DsUserPages.cpp
 */

#include "DsUserPages.h"

#include "Debug.h"
#include "UI/Core/Navigation.h"
#include "UI/Widgets/Buttons/Button.h"
#include "UI/Widgets/WidgetSupport.h"
#include "UI/Widgets/Widgets.h"
#include "UI/Xml/Layout/LayoutStore.h"
#include "UI/Xml/View/XmlView.h"
#include "i18n/i18n.h"
#include <map>
#include <string>

namespace UI::Xml::DsUserPages
{
	namespace
	{
		/** The component every page shows */
		constexpr const char* PAGE_COMPONENT = "user_page";

		/** Keeps a view for each page of the layouts, in the parent of the <ds_user_pages> that owns it */
		class Pages : public LayoutListener
		{
		  public:
			explicit Pages(lv_obj_t* parent)
				: m_parent(parent)
			{
				for (const auto& slot : Layouts::pages())
				{
					add(slot);
				}
				Layouts::addListener(this);
			}

			~Pages() override
			{
				Layouts::removeListener(this);
				// The pages may outlive this, when their parent is deleted
				for (const auto& [slot, root] : m_views)
				{
					lv_obj_remove_event_cb_with_user_data(root, forgetCb, this);
				}
			}

			Pages(const Pages&) = delete;
			Pages& operator=(const Pages&) = delete;

			void onLayoutChanged(std::string_view slot) override
			{
				const Layout* layout = Layouts::find(slot);
				const bool isPage = layout != nullptr && layout->page.has_value();
				const auto it = m_views.find(slot);
				if (isPage && it == m_views.end())
				{
					add(std::string(slot));
				}
				else if (!isPage && it != m_views.end())
				{
					remove(it->first);
				}
			}

			/** A page's view is being deleted, with its parent or by remove() */
			void forget(lv_obj_t* root)
			{
				std::erase_if(m_views, [root](const auto& entry) { return entry.second == root; });
			}

		  private:
			/** Make the view of the page in `slot`, hidden until it is opened */
			void add(const std::string& slot)
			{
				if (findView(slot) != nullptr)
				{
					LOG_WARN("Page \"{:s}\": there is already a view of that name", slot);
					return;
				}
				auto* view = new XmlView(slot, m_parent, PAGE_COMPONENT, nullptr, {{"slot", slot}});
				lv_obj_t* root = view->getRootPtr();
				lv_obj_add_event_cb(root, viewDeletedCb, LV_EVENT_DELETE, view);
				lv_obj_add_event_cb(root, forgetCb, LV_EVENT_DELETE, this);
				registerView(slot, view);
				view->hide();
				m_views.emplace(slot, root);
			}

			/** Delete the page in `slot`, going home first if it is open */
			void remove(const std::string& slot)
			{
				const auto it = m_views.find(slot);
				lv_obj_t* root = it->second;
				if (getCurrentScreenName() == slot)
				{
					home();
				}
				lv_obj_delete(root); // Calls forgetCb, which erases the entry
			}

			static void viewDeletedCb(lv_event_t* e)
			{
				auto* view = static_cast<LvObj*>(lv_event_get_user_data(e));
				forgetView(view);
				delete view;
			}

			static void forgetCb(lv_event_t* e)
			{
				static_cast<Pages*>(lv_event_get_user_data(e))->forget(lv_event_get_target_obj(e));
			}

			lv_obj_t* m_parent;
			std::map<std::string, lv_obj_t*, std::less<>> m_views; // Each page's view's root, by slot
		};

		/** Gives a button the title and icon of the page in a slot, following both */
		class PageTitle : public LayoutListener
		{
		  public:
			PageTitle(std::string slot, Button& button)
				: m_slot(std::move(slot))
				, m_button(button)
			{
				show();
				Layouts::addListener(this);
			}

			~PageTitle() override { Layouts::removeListener(this); }

			PageTitle(const PageTitle&) = delete;
			PageTitle& operator=(const PageTitle&) = delete;

			void onLayoutChanged(std::string_view slot) override
			{
				if (slot == m_slot)
				{
					show();
				}
			}

		  private:
			/** Show the page's title and icon, or that there is no such page */
			void show()
			{
				const Layout* layout = Layouts::find(m_slot);
				if (layout == nullptr || !layout->page)
				{
					m_button.setText(_("customise.page_missing"));
					return;
				}
				m_button.setText(layout->page->title);
				if (!layout->page->icon.empty())
				{
					m_button.setIcon(layout->page->icon);
				}
			}

			std::string m_slot;
			Button& m_button; // Its sibling: the two are deleted together
		};

		/** The <ds_page_title>'s object is being deleted */
		void titleDeletedCb(lv_event_t* e)
		{
			delete static_cast<PageTitle*>(lv_event_get_user_data(e));
		}

		/** An object of no size that owns something, beside what it serves */
		lv_obj_t* makeAnchor(lv_obj_t* parent)
		{
			lv_obj_t* anchor = lv_obj_create(parent);
			lv_obj_remove_style_all(anchor);
			lv_obj_set_size(anchor, 0, 0);
			lv_obj_add_flag(anchor, LV_OBJ_FLAG_HIDDEN);
			return anchor;
		}

		/** Create <ds_page_title>: its attributes name the page and the sibling button */
		void* createTitle(lv_xml_parser_state_t* state, const char** attrs)
		{
			lv_obj_t* parent = WidgetSupport::parentOf(state);
			const char* page = lv_xml_get_value_of(attrs, "page");
			const char* name = lv_xml_get_value_of(attrs, "button");
			lv_obj_t* sibling = name ? lv_obj_get_child_by_name(parent, name) : nullptr;
			auto* button = sibling ? dynamic_cast<Button*>(LvObj::fromPtr(sibling)) : nullptr;
			lv_obj_t* anchor = makeAnchor(parent);
			if (page == nullptr || button == nullptr)
			{
				LOG_WARN("<ds_page_title> needs a page= and the name of a button before it");
				return anchor;
			}
			lv_obj_add_event_cb(anchor, titleDeletedCb, LV_EVENT_DELETE, new PageTitle(page, *button));
			return anchor;
		}

		/** The element's own object is being deleted: stop keeping the pages */
		void deletedCb(lv_event_t* e)
		{
			delete static_cast<Pages*>(lv_event_get_user_data(e));
		}

		/** Create the element: an object of no size, and the pages beside it */
		void* create(lv_xml_parser_state_t* state, const char**)
		{
			lv_obj_t* parent = WidgetSupport::parentOf(state);
			lv_obj_t* anchor = makeAnchor(parent);
			lv_obj_add_event_cb(anchor, deletedCb, LV_EVENT_DELETE, new Pages(parent));
			return anchor;
		}

		/** It has no attributes of its own, and must stay hidden and without a size */
		void apply(lv_xml_parser_state_t*, const char**) {}
	} // namespace

	void registerXml()
	{
		Widgets::add({.name = "ds_user_pages",
					  .extends = "lv_obj",
					  .description = "The user's own pages: for each layout with a `page` object (see docs/XML_UI.md, "
									 "Layout files), a view "
									 "in this element's parent, registered with navigation under the layout's slot. "
									 "Written once, beside the "
									 "pages of the home screen.",
					  .example = R"(<ds_user_pages/>)",
					  .attributes = {}},
					 create,
					 apply);
		Widgets::add({.name = "ds_page_title",
					  .extends = "lv_obj",
					  .description =
						  "Gives a button the title and icon of one of the pages a layout describes, and follows them. "
						  "Shows nothing of its own.",
					  .example = R"(<ds_page_title page="user_1" button="button"/>)",
					  .attributes = {{"page", "The page's slot"}, {"button", "The name of a <ds_button> before it"}}},
					 createTitle,
					 apply);
	}
} // namespace UI::Xml::DsUserPages
