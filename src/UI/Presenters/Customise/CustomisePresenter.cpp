/*
 * CustomisePresenter.cpp
 */

#include "CustomisePresenter.h"
#include "Comm/Responses.h"
#include "Debug.h"
#include "Hardware/Usb.h"
#include "ObjectModel/Tree/Tree.h"
#include "UI/Core/Model.h"
#include "UI/Core/Navigation.h"
#include "UI/Xml/Dialogs/Prompts.h"
#include "UI/Xml/Layout/LayoutLibrary.h"
#include "UI/Xml/Layout/LayoutStore.h"
#include "UI/Xml/Layout/PageButtons.h"
#include "UI/Xml/Layout/WidgetCatalogue.h"
#include "UI/Xml/View/XmlView.h"
#include "i18n/i18n.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace UI
{
	namespace
	{
		/** A rule not yet made */
		Xml::WidgetRule newRule()
		{
			return {.value = "", .test = "eq", .to = "", .then = "hide"};
		}

		/** The editor */
		Xml::LayoutEditor& editor()
		{
			return Xml::LayoutEditor::get();
		}

		/** `tag` translated, or `fallback` if there is no tag */
		std::string shown(const std::string& tag, const std::string& fallback)
		{
			return tag.empty() ? fallback : std::string(_(tag.c_str()));
		}

		/** The selected widget's definition, or nullptr */
		const Xml::WidgetDef* selectedWidget()
		{
			const Xml::LayoutItem* item = editor().selectedItem();
			return item ? Xml::WidgetCatalogue::find(item->widget) : nullptr;
		}

		/** The current value of `setting` of the selected item: its own, else the default */
		nlohmann::json currentValue(const Xml::SettingDef& setting)
		{
			const Xml::LayoutItem* item = editor().selectedItem();
			if (item != nullptr && item->settings.contains(setting.name))
			{
				if (auto value = setting.accept(item->settings[setting.name]))
				{
					return *value;
				}
			}
			return setting.fallback;
		}

		/** `value` of `setting` as the user sees it, e.g. "60 s", "Fan 1" */
		std::string shownValue(const Xml::SettingDef& setting, const nlohmann::json& value)
		{
			const std::string text = Xml::SettingDef::toProp(value);
			switch (setting.kind)
			{
			case Xml::SettingKind::Int:
				return setting.unit.empty() ? text : text + " " + setting.unit;
			case Xml::SettingKind::Choice:
			case Xml::SettingKind::Row:
			case Xml::SettingKind::Action:
				for (const auto& option : setting.choices())
				{
					if (option.value == text)
					{
						return shown(option.titleTag, option.title);
					}
				}
				return text;
			default:
				return text;
			}
		}
	} // namespace

	namespace
	{
		constexpr std::string_view RULE_PREFIX = "rule."; // Starts the name of each row of the rule dialog
		constexpr const char* STATUS_PATH = "state.status";

		/** The values a rule can be made of, as the printer reports them now */
		std::vector<Xml::Prompts::Choice> ruleValues()
		{
			std::vector<Xml::Prompts::Choice> values{{.value = STATUS_PATH, .title = _("customise.value_status")}};
			MODEL_LOCK();
			const OM::Node& root = OM::Tree::get().root();
			const auto each = [&values](const OM::Node& list, const auto& add)
			{
				for (size_t i = 0; i < list.size(); i++)
				{
					if (list[i].exists())
					{
						add(static_cast<int>(i), list[i]);
					}
				}
			};
			each(root["heat"]["heaters"],
				 [&values](int i, const OM::Node&)
				 {
					 values.push_back({.value = fmt::format("heat.heaters[{:d}].current", i),
									   .title = _("customise.value_heater", i)});
				 });
			each(root["fans"],
				 [&values](int i, const OM::Node&)
				 {
					 values.push_back(
						 {.value = fmt::format("fans[{:d}].actualValue", i), .title = _("customise.value_fan", i)});
				 });
			each(root["sensors"]["analog"],
				 [&values](int i, const OM::Node&)
				 {
					 values.push_back({.value = fmt::format("sensors.analog[{:d}].lastReading", i),
									   .title = _("customise.value_sensor", i)});
				 });
			each(root["state"]["gpOut"],
				 [&values](int i, const OM::Node&)
				 {
					 values.push_back(
						 {.value = fmt::format("state.gpOut[{:d}].pwm", i), .title = _("customise.value_output", i)});
				 });
			each(root["move"]["axes"],
				 [&values](int i, const OM::Node& axis)
				 {
					 values.push_back({.value = fmt::format("move.axes[{:d}].homed", i),
									   .title = _("customise.value_homed", std::string(axis["letter"].text()))});
				 });
			return values;
		}

		/** What `path` can be compared with, if only some values make sense; empty if it is typed */
		std::vector<Xml::Prompts::Choice> ruleComparisons(std::string_view path)
		{
			std::vector<Xml::Prompts::Choice> choices;
			if (path == STATUS_PATH)
			{
				for (const char* status : {"off",
										   "idle",
										   "busy",
										   "processing",
										   "pausing",
										   "paused",
										   "resuming",
										   "cancelling",
										   "simulating",
										   "halted",
										   "changingTool",
										   "updating",
										   "starting"})
				{
					choices.push_back({.value = status, .title = status});
				}
			}
			else if (path.ends_with(".homed"))
			{
				choices = {{.value = "true", .title = _("customise.yes")},
						   {.value = "false", .title = _("customise.no")}};
			}
			return choices;
		}

		/** The tests of a rule, as the user reads them */
		std::vector<Xml::Prompts::Choice> ruleTests()
		{
			return {{.value = "eq", .title = _("customise.test_eq")},
					{.value = "ne", .title = _("customise.test_ne")},
					{.value = "gt", .title = _("customise.test_gt")},
					{.value = "lt", .title = _("customise.test_lt")}};
		}

		/** The effects of a rule, as the user reads them */
		std::vector<Xml::Prompts::Choice> ruleEffects()
		{
			return {{.value = "hide", .title = _("customise.then_hide")},
					{.value = "warning", .title = _("customise.then_warning")},
					{.value = "error", .title = _("customise.then_error")}};
		}

		/** The title of the choice of `value`, or `value` itself */
		std::string titleOf(const std::vector<Xml::Prompts::Choice>& choices, const std::string& value)
		{
			for (const auto& choice : choices)
			{
				if (choice.value == value)
				{
					return choice.title;
				}
			}
			return value;
		}
	} // namespace

	CustomisePresenter* CustomisePresenter::shared()
	{
		auto* view = findView<Xml::XmlView>("customise");
		auto* presenter = view != nullptr ? dynamic_cast<CustomisePresenter*>(view->getPresenter()) : nullptr;
		if (presenter == nullptr)
		{
			LOG_WARN("There is no customise toolbar (a view called 'customise' showing customise.xml)");
		}
		return presenter;
	}

	void CatalogueRow::fields(Xml::FieldVisitor& f)
	{
		f.field("id", id, "The widget's id");
		f.field("title", title, "Its name, translated");
		f.field("description", description, "What it shows, translated");
		f.field("icon", icon, "Its icon, e.g. \"fan.png\"; empty for none");
		f.field("chosen", chosen, "1 if it is the one previewed, else 0");
	}

	void PageChoiceRow::fields(Xml::FieldVisitor& f)
	{
		f.field("slot", slot, "The page's slot; \"dashboard\" for the home screen");
		f.field("title", title, "Its name");
		f.field("shown", shown, "1 if it is the one on screen, else 0");
	}

	void SavedRow::fields(Xml::FieldVisitor& f)
	{
		f.field("name", name, "The saved layout's name");
	}

	void CategoryRow::fields(Xml::FieldVisitor& f)
	{
		f.field("title", title, "The category's name, translated");
		f.list("widgets", widgets, "Its widgets that fit where one is being added, by name");
	}

	void SettingRow::fields(Xml::FieldVisitor& f)
	{
		f.field("name", name, "The setting's name");
		f.field("title", title, "Its name as shown, translated");
		f.field("kind", kind, "How it is chosen: int, bool, text, choice or row");
		f.field("control",
				control,
				"What changes it: `button` (showing the value; it opens the number pad or the values), `switch` or "
				"`text` (typed in place)");
		f.field("value", value, "Its value as shown, e.g. \"Fan 1\"");
		f.field("on", on, "For a bool, 1 when on, else 0");
	}

	CustomisePresenter::CustomisePresenter()
		: XmlPresenter("customise")
	{
		editor().addListener(this);

		action("customise.pick",
			   "Preview the widget of the widget pool's row",
			   [this](const Xml::ActionArgs& args)
			   {
				   if (const auto* row = args.row<CatalogueRow>())
				   {
					   pick(std::string(row->id.get()));
				   }
			   });
		action("customise.add",
			   "Add the widget previewed where it was asked for, and close the pool",
			   [this](const Xml::ActionArgs&)
			   {
				   const std::string id(m_picked.get());
				   m_catalogueOpen.set(0);
				   m_picked.set(""); // So that the preview doesn't outlast the pool
				   if (!id.empty())
				   {
					   editor().add(id);
				   }
			   });
		action("customise.configure",
			   "Show the selected widget's settings",
			   [this](const Xml::ActionArgs&)
			   {
				   showSettings();
				   m_openedFor = editor().selection();
				   m_settingsOpen.set(editor().canConfigure() ? 1 : 0);
			   });
		action("customise.rule",
			   "Show the selected widget's rule, in place of its settings",
			   [this](const Xml::ActionArgs&) { openRule(); });
		action("customise.remove_rule",
			   "Take away the rule shown, and close the dialog if it was the last",
			   [this](const Xml::ActionArgs&)
			   {
				   editor().setRule(std::nullopt, m_ruleIndex);
				   const Xml::LayoutItem* item = editor().selectedItem();
				   if (item == nullptr || item->rules.empty())
				   {
					   closeRule();
					   return;
				   }
				   // The others stay, to be seen
				   showRuleAt(std::min(m_ruleIndex, item->rules.size() - 1));
			   });
		action("customise.add_rule",
			   "Start another rule for the selected widget",
			   [this](const Xml::ActionArgs&)
			   {
				   if (const Xml::LayoutItem* item = editor().selectedItem())
				   {
					   showRuleAt(item->rules.size());
				   }
			   });
		action("customise.edit_setting",
			   "Change the setting of the row: on a number pad or a choice of its values, the settings' next step",
			   [this](const Xml::ActionArgs& args)
			   {
				   if (const auto* row = args.row<SettingRow>())
				   {
					   const std::string name(row->name.get());
					   name.starts_with(RULE_PREFIX) ? chooseRulePart(name, args.target)
													 : editSetting(*row, args.target);
				   }
			   });
		action("customise.toggle_setting",
			   "Turn the on or off setting of the row the other way",
			   [this](const Xml::ActionArgs& args)
			   {
				   if (const auto* row = args.row<SettingRow>())
				   {
					   setSetting(std::string(row->name.get()), row->on.get() == 0);
				   }
			   });
		action("customise.set_text",
			   "Set the text setting of the row to the text typed (the text area's), e.g. when the keyboard's OK is "
			   "pressed",
			   [this](const Xml::ActionArgs& args)
			   {
				   if (const auto* row = args.row<SettingRow>())
				   {
					   setSetting(std::string(row->name.get()), args.text());
				   }
			   });
		action("customise.save",
			   "Ask for a name, to save every slot's layout as it is now under it",
			   [this](const Xml::ActionArgs&) { askSaveName(); });
		action("customise.save_name",
			   "The name being typed changed (the text area's text)",
			   [this](const Xml::ActionArgs& args)
			   {
				   m_saveName.set(args.text());
				   m_saveProblem.set("");
			   });
		action("customise.save_ok", "Save under the name typed", [this](const Xml::ActionArgs&) { saveAs(); });
		action("customise.load",
			   "List the saved layouts, to load one",
			   [this](const Xml::ActionArgs&)
			   {
				   showSaved();
				   m_loadOpen.set(1);
			   });
		action("customise.load_saved",
			   "Show the saved layout of the row, as one change, and close the list",
			   [this](const Xml::ActionArgs& args)
			   {
				   if (const auto* row = args.row<SavedRow>())
				   {
					   loadSaved(std::string(row->name.get()));
				   }
			   });
		action("customise.export_saved",
			   "Copy the saved layout of the row to the USB drive",
			   [this](const Xml::ActionArgs& args)
			   {
				   if (const auto* row = args.row<SavedRow>())
				   {
					   exportSaved(std::string(row->name.get()));
				   }
			   });
		action("customise.import",
			   "Add the layout file of the row, from a USB drive, to the saved layouts",
			   [this](const Xml::ActionArgs& args)
			   {
				   if (const auto* row = args.row<SavedRow>())
				   {
					   importFile(std::string(row->name.get()));
				   }
			   });
		action("customise.ask_delete",
			   "Ask whether to delete the saved layout of the row",
			   [this](const Xml::ActionArgs& args)
			   {
				   if (const auto* row = args.row<SavedRow>())
				   {
					   const std::string name(row->name.get());
					   // The question goes with the list's row, and so with this
					   Xml::Prompts::askQuestion({.title = _("customise.delete_title"),
												  .text = _("customise.delete_text", name),
												  .onYes =
													  [this, name]
												  {
													  Xml::LayoutLibrary::remove(name);
													  showSaved();
												  },
												  .asker = args.target});
				   }
			   });
		action("customise.pages",
			   "List the pages, to go to one, or to add, rename or delete one",
			   [this](const Xml::ActionArgs&) { showPages(); });
		action("customise.go_page",
			   "Go to the page of the row, to customise it",
			   [this](const Xml::ActionArgs& args)
			   {
				   if (const auto* row = args.row<PageChoiceRow>())
				   {
					   goToPage(std::string(row->slot.get()));
				   }
			   });
		action("customise.new_page",
			   "Ask for a new page's name and icon",
			   [this](const Xml::ActionArgs&) { editPage({}); });
		action("customise.rename_page",
			   "Ask for the new name and icon of the page on screen",
			   [this](const Xml::ActionArgs&) { editPage(editor().targetSlot()); });
		action("customise.delete_page",
			   "Ask whether to delete the page on screen",
			   [this](const Xml::ActionArgs& args) { askDeletePage(editor().targetSlot(), args.target); });
		action("customise.page_name",
			   "The page's name being typed changed (the text area's text)",
			   [this](const Xml::ActionArgs& args)
			   {
				   m_pageName.set(args.text());
				   m_pageProblem.set("");
			   });
		action("customise.page_icon",
			   "Choose the page's icon: the image file in `arg`",
			   [this](const Xml::ActionArgs& args) { m_pageIcon.set(args.arg); });
		action("customise.page_ok",
			   "Add the page, or rename it, with the name and icon chosen",
			   [this](const Xml::ActionArgs&) { finishPage(); });
		action("customise.remove",
			   "Remove the selected widget",
			   [](const Xml::ActionArgs&) { editor().removeSelected(); });
		action("customise.undo", "Undo the last change", [](const Xml::ActionArgs&) { editor().undo(); });
		action("customise.reset",
			   "Put the selected widget's slot (else the dashboard) back as it was before any customising",
			   [](const Xml::ActionArgs&) { editor().reset(editor().targetSlot()); });
		action("customise.snap",
			   "Turn snapping of dragged widgets on or off, in the selected widget's slot (else the dashboard)",
			   [](const Xml::ActionArgs&)
			   {
				   const std::string slot = editor().targetSlot();
				   if (const Xml::Layout* layout = editor().draft(slot))
				   {
					   editor().setSnap(slot, !layout->snap);
				   }
			   });
		action("customise.cancel",
			   "Stop customising and throw the changes away",
			   [](const Xml::ActionArgs&) { editor().cancel(); });
		action("customise.done", "Stop customising and keep the changes", [this](const Xml::ActionArgs&) { finish(); });
	}

	CustomisePresenter::~CustomisePresenter()
	{
		editor().removeListener(this);
	}

	void CustomisePresenter::fields(Xml::FieldVisitor& f)
	{
		f.list("catalogue", m_catalogue, "The widgets that can be added where the user chose, by category");
		f.field("catalogue_open", m_catalogueOpen, "1 while the widget pool is open");
		f.field("picked", m_picked, "The id of the widget previewed in the pool; empty for none");
		f.field("picked_title", m_pickedTitle, "Its name, translated");
		f.field("picked_description", m_pickedDescription, "What it shows, translated");
		f.list("settings", m_settings, "The selected widget's settings");
		f.field("settings_open", m_settingsOpen, "1 while the selected widget's settings are open");
		f.list("rule", m_ruleRows, "The parts of the selected widget's rule, as rows of settings");
		f.field("rule_open", m_ruleOpen, "1 while the selected widget's rule is open");
		f.field("has_rule", m_hasRule, "1 if the rule shown is one the widget has, else 0");
		f.field("can_add_rule", m_canAddRule, "1 if the widget can have another rule, else 0");
		f.field("rule_problem", m_ruleProblem, "Why the rule can't be used yet, translated; empty if it can");
		f.field("can_save", m_canSave, "1 if layouts can be saved (not in safe mode), else 0");
		f.field("save_open", m_saveOpen, "1 while asking for a name to save the layouts as");
		f.field("save_name", m_saveName, "The name typed so far");
		f.field("save_problem", m_saveProblem, "Why the name typed can't be used, translated; empty if it can");
		f.field("load_open", m_loadOpen, "1 while the saved layouts are listed");
		f.list("saved", m_saved, "The saved layouts, by name");
		f.field("has_saved", m_hasSaved, "1 if there are any saved layouts, else 0");
		f.list("usb_layouts", m_usbLayouts, "The layout files on USB drives, which customise.import adds");
		f.field("has_usb_layouts", m_hasUsbLayouts, "1 if there are any");
		f.field("has_drive", m_hasDrive, "1 while a USB drive is in");
		f.list("pages", m_pages, "The pages, the dashboard first");
		f.field("pages_open", m_pagesOpen, "1 while the pages are listed");
		f.field("on_own_page", m_onOwnPage, "1 if a page of the user's own is on screen, else 0");
		f.field("can_add_page", m_canAddPage, "1 if there is room for another page, else 0");
		f.field("page_edit_open", m_pageEditOpen, "1 while asking for a page's name and icon");
		f.field("page_edit_title", m_pageEditTitle, "The title of that dialog, translated");
		f.field("page_name", m_pageName, "The page's name typed so far");
		f.field("page_icon", m_pageIcon, "The image file chosen for the page");
		f.field("page_problem", m_pageProblem, "Why the page can't be made, translated; empty if it can");
	}

	void CustomisePresenter::onEditorChanged()
	{
		if (!editor().isEditing())
		{
			closeDialogs();
		}
		// The pool and the settings are for what was selected: selecting something else (a widget tapped beside the
		// dialog, in the sidebar or status bar) closes them, as tapping outside a dialog does
		else if ((m_settingsOpen.get() != 0 || m_catalogueOpen.get() != 0 || m_ruleOpen.get() != 0) &&
				 editor().selection() != m_openedFor)
		{
			closeRule();
			m_settingsOpen.set(0);
			m_catalogueOpen.set(0);
		}
		m_canSave.set(Xml::LayoutLibrary::canSave() ? 1 : 0);
	}

	void CustomisePresenter::openCatalogue()
	{
		if (!editor().isEditing())
		{
			return;
		}
		// The widgets that fit, by category, each in name order
		const Xml::Layout* target = editor().draft(editor().targetSlot());
		std::map<std::string, std::vector<const Xml::WidgetDef*>> byCategory;
		for (const auto& [id, widget] : Xml::WidgetCatalogue::all())
		{
			if (target != nullptr && widget.fits(*target) &&
				(id != Xml::PageButtons::WIDGET || editor().canAddPageButton()))
			{
				byCategory[shown(widget.categoryTag, widget.category.empty() ? "?" : widget.category)].push_back(
					&widget);
			}
		}
		std::vector<std::pair<std::string, std::vector<const Xml::WidgetDef*>>> categories(byCategory.begin(),
																						   byCategory.end());
		m_catalogue.sync(categories.size(),
						 [&categories](CategoryRow& row, size_t index)
						 {
							 auto& [title, widgets] = categories[index];
							 std::sort(widgets.begin(),
									   widgets.end(),
									   [](const Xml::WidgetDef* a, const Xml::WidgetDef* b)
									   { return shown(a->titleTag, a->title) < shown(b->titleTag, b->title); });
							 row.title.set(title);
							 row.widgets.sync(widgets.size(),
											  [&widgets](CatalogueRow& item, size_t i)
											  {
												  const Xml::WidgetDef& widget = *widgets[i];
												  item.id.set(widget.id);
												  item.title.set(shown(widget.titleTag, widget.title));
												  item.description.set(
													  shown(widget.descriptionTag, widget.description));
												  item.icon.set(widget.icon);
											  });
						 });
		m_openedFor = editor().selection();
		m_catalogueOpen.set(1);
		pick(categories.empty() ? std::string() : categories.front().second.front()->id);
	}

	void CustomisePresenter::pick(const std::string& id)
	{
		const Xml::WidgetDef* widget = Xml::WidgetCatalogue::find(id);
		m_pickedTitle.set(widget != nullptr ? shown(widget->titleTag, widget->title) : std::string());
		m_pickedDescription.set(widget != nullptr ? shown(widget->descriptionTag, widget->description) : std::string());
		m_picked.set(widget != nullptr ? id : std::string());
		for (size_t i = 0; i < m_catalogue.size(); i++)
		{
			auto& widgets = m_catalogue[i].widgets;
			for (size_t j = 0; j < widgets.size(); j++)
			{
				widgets[j].chosen.set(widgets[j].id.get() == id ? 1 : 0);
			}
		}
	}

	void CustomisePresenter::showSettings()
	{
		const Xml::WidgetDef* widget = selectedWidget();
		const size_t count = widget ? widget->settings.size() : 0;
		m_settings.sync(count,
						[widget](SettingRow& row, size_t index)
						{
							const Xml::SettingDef& setting = widget->settings[index];
							const nlohmann::json value = currentValue(setting);
							row.name.set(setting.name);
							row.title.set(shown(setting.titleTag, setting.title));
							row.kind.set(Xml::WidgetCatalogue::kindName(setting.kind));
							row.control.set(setting.kind == Xml::SettingKind::Bool	 ? "switch"
											: setting.kind == Xml::SettingKind::Text ? "text"
																					 : "button");
							row.value.set(shownValue(setting, value));
							row.on.set(value.is_boolean() && value.get<bool>() ? 1 : 0);
						});
	}

	void CustomisePresenter::editSetting(const SettingRow& row, lv_obj_t* asker)
	{
		const Xml::WidgetDef* widget = selectedWidget();
		const Xml::SettingDef* setting = widget ? widget->setting(row.name.get()) : nullptr;
		if (setting == nullptr)
		{
			return;
		}
		const std::string name = setting->name;
		const std::string title = shown(setting->titleTag, setting->title);
		const nlohmann::json value = currentValue(*setting);
		switch (setting->kind)
		{
		case Xml::SettingKind::Int:
			// The prompts go with the setting's row, and so with this
			Xml::Prompts::askNumber(
				{.header = title,
				 .min = static_cast<float>(setting->min),
				 .max = static_cast<float>(setting->max),
				 .value = static_cast<float>(value.get<int32_t>()),
				 .onConfirm = [this, name](float typed) { setSetting(name, static_cast<int32_t>(std::lround(typed))); },
				 .asker = asker});
			break;
		case Xml::SettingKind::Bool:
			setSetting(setting->name, !(value.is_boolean() && value.get<bool>()));
			break;
		case Xml::SettingKind::Text:
			break; // Typed in its row
		case Xml::SettingKind::Choice:
		case Xml::SettingKind::Row:
		case Xml::SettingKind::Action:
		{
			std::vector<Xml::Prompts::Choice> choices;
			for (const auto& option : setting->choices())
			{
				choices.push_back({.value = option.value, .title = shown(option.titleTag, option.title)});
			}
			Xml::Prompts::askChoice({.title = title,
									 .choices = std::move(choices),
									 .chosen = Xml::SettingDef::toProp(value),
									 .onChoose = [this, name](const std::string& chosen) { setSetting(name, chosen); },
									 .asker = asker});
			break;
		}
		}
	}

	void CustomisePresenter::openRule()
	{
		const Xml::LayoutItem* item = editor().selectedItem();
		if (item == nullptr || !editor().canRule())
		{
			return;
		}
		m_ruleIndex = 0;
		m_rule = item->rules.empty() ? newRule() : item->rules.front();
		// What the values are listed from: the screen may not be showing all of it
		if (!m_ruleWant)
		{
			m_ruleWant = OM::Tree::get().want({"state", "heat", "fans", "sensors", "move"});
		}
		m_settingsOpen.set(0);
		showRule();
		m_openedFor = editor().selection();
		m_ruleOpen.set(1);
	}

	void CustomisePresenter::showRule()
	{
		const Xml::LayoutItem* item = editor().selectedItem();
		const size_t made = item != nullptr ? item->rules.size() : 0;
		m_hasRule.set(m_ruleIndex < made ? 1 : 0);
		// Another only once this one is made
		m_canAddRule.set(m_ruleIndex < made && made < Xml::LayoutEditor::MAX_RULES ? 1 : 0);
		// Which of them is shown, once there is more than one, counting one being made
		const size_t listed = std::max(made, m_ruleIndex + 1);

		struct Part
		{
			const char* name;
			std::string title;
			const char* control;
			std::string value;
		};
		const auto comparisons = ruleComparisons(m_rule.value);
		const std::string choose = _("customise.rule_choose");
		std::vector<Part> parts{
			{"rule.value",
			 _("customise.rule_value"),
			 "button",
			 m_rule.value.empty() ? choose : titleOf(ruleValues(), m_rule.value)},
			{"rule.path", _("customise.rule_path"), "text", m_rule.value},
			{"rule.test", _("customise.rule_test"), "button", titleOf(ruleTests(), m_rule.test)},
			{"rule.to",
			 _("customise.rule_to"),
			 comparisons.empty() ? "text" : "button",
			 m_rule.to.empty() && !comparisons.empty() ? choose : titleOf(comparisons, m_rule.to)},
			{"rule.then", _("customise.rule_then"), "button", titleOf(ruleEffects(), m_rule.then)},
		};
		if (listed > 1)
		{
			parts.insert(parts.begin(),
						 {"rule.which",
						  _("customise.rule"),
						  "button",
						  std::string(_("customise.rule_number", m_ruleIndex + 1))});
		}
		m_ruleRows.sync(parts.size(),
						[&parts](SettingRow& row, size_t index)
						{
							const Part& part = parts[index];
							row.name.set(part.name);
							row.title.set(part.title);
							row.kind.set("text");
							row.control.set(part.control);
							row.value.set(part.value);
							row.on.set(0);
						});
	}

	void CustomisePresenter::setRulePart(const std::string& name, const std::string& value)
	{
		if (m_ruleOpen.get() == 0)
		{
			return;
		}
		if (name == "rule.which")
		{
			showRuleAt(static_cast<size_t>(std::atoi(value.c_str())));
			return;
		}
		if (name == "rule.value" || name == "rule.path")
		{
			if (value != m_rule.value)
			{
				m_rule.value = value;
				m_rule.to.clear(); // What it was compared with belongs to the value before
			}
		}
		else if (name == "rule.test")
		{
			m_rule.test = value;
		}
		else if (name == "rule.to")
		{
			m_rule.to = value;
		}
		else
		{
			m_rule.then = value;
		}
		// Given to the widget once it says everything: until then the widget keeps what it had
		const bool complete = !m_rule.value.empty() && !m_rule.to.empty();
		m_ruleProblem.set(complete && !editor().setRule(m_rule, m_ruleIndex) ? _("customise.rule_problem") : "");
		showRule();
	}

	void CustomisePresenter::chooseRulePart(const std::string& name, lv_obj_t* asker)
	{
		if (name == "rule.which")
		{
			const Xml::LayoutItem* item = editor().selectedItem();
			const size_t listed = std::max(item != nullptr ? item->rules.size() : 0, m_ruleIndex + 1);
			std::vector<Xml::Prompts::Choice> rules;
			for (size_t i = 0; i < listed; i++)
			{
				rules.push_back({.value = std::to_string(i), .title = std::string(_("customise.rule_number", i + 1))});
			}
			Xml::Prompts::askChoice({.title = _("customise.rule"),
									 .choices = std::move(rules),
									 .chosen = std::to_string(m_ruleIndex),
									 .onChoose = [this, name](const std::string& chosen) { setRulePart(name, chosen); },
									 .asker = asker});
			return;
		}
		std::vector<Xml::Prompts::Choice> choices = name == "rule.value"  ? ruleValues()
													: name == "rule.test" ? ruleTests()
													: name == "rule.to"	  ? ruleComparisons(m_rule.value)
																		  : ruleEffects();
		const std::string current = name == "rule.value"  ? m_rule.value
									: name == "rule.test" ? m_rule.test
									: name == "rule.to"	  ? m_rule.to
														  : m_rule.then;
		const std::string title = name == "rule.value"	? _("customise.rule_value")
								  : name == "rule.test" ? _("customise.rule_test")
								  : name == "rule.to"	? _("customise.rule_to")
														: _("customise.rule_then");
		Xml::Prompts::askChoice({.title = title,
								 .choices = std::move(choices),
								 .chosen = current,
								 .onChoose = [this, name](const std::string& chosen) { setRulePart(name, chosen); },
								 .asker = asker});
	}

	void CustomisePresenter::showRuleAt(size_t index)
	{
		const Xml::LayoutItem* item = editor().selectedItem();
		if (item == nullptr)
		{
			return;
		}
		m_ruleIndex = std::min(index, item->rules.size());
		m_rule = m_ruleIndex < item->rules.size() ? item->rules[m_ruleIndex] : newRule();
		m_ruleProblem.set("");
		showRule();
	}

	void CustomisePresenter::closeRule()
	{
		m_ruleOpen.set(0);
		m_ruleProblem.set("");
		if (m_ruleWant)
		{
			OM::Tree::get().unwant(*m_ruleWant);
			m_ruleWant.reset();
		}
	}

	void CustomisePresenter::setSetting(const std::string& name, const nlohmann::json& value)
	{
		if (name.starts_with(RULE_PREFIX))
		{
			setRulePart(name, value.is_string() ? value.get<std::string>() : value.dump());
			return;
		}
		editor().setSetting(name, value);
		showSettings();
	}

	void CustomisePresenter::closeDialogs()
	{
		m_saveOpen.set(0);
		m_loadOpen.set(0);
		m_pagesOpen.set(0);
		m_pageEditOpen.set(0);
		m_catalogueOpen.set(0);
		m_settingsOpen.set(0);
		closeRule();
	}

	void CustomisePresenter::showPages()
	{
		editor().clearSelection(); // The list is about the page on screen, not a selected sidebar button
		std::vector<std::string> slots{"dashboard"};
		const std::vector<std::string> pages = editor().pages();
		slots.insert(slots.end(), pages.begin(), pages.end());
		const std::string current = editor().targetSlot();
		m_pages.sync(slots.size(),
					 [this, &slots, &current](PageChoiceRow& row, size_t index)
					 {
						 const Xml::Layout* layout = editor().draft(slots[index]);
						 row.slot.set(slots[index]);
						 row.title.set(layout && layout->page ? layout->page->title : std::string(_("side_bar.home")));
						 row.shown.set(slots[index] == current ? 1 : 0);
					 });
		m_onOwnPage.set(editor().isUserPage(current) ? 1 : 0);
		m_canAddPage.set(editor().canAddPage() ? 1 : 0);
		m_pagesOpen.set(1);
	}

	void CustomisePresenter::goToPage(const std::string& slot)
	{
		m_pagesOpen.set(0);
		editor().clearSelection();
		if (slot == "dashboard")
		{
			home();
		}
		else
		{
			openScreen(slot);
		}
	}

	void CustomisePresenter::editPage(const std::string& slot)
	{
		const Xml::Layout* layout = slot.empty() ? nullptr : editor().draft(slot);
		m_editedPage = slot;
		m_pageName.set(layout && layout->page ? layout->page->title : std::string());
		m_pageIcon.set(layout && layout->page ? layout->page->icon : std::string("files.png"));
		m_pageProblem.set("");
		m_pageEditTitle.set(std::string(slot.empty() ? _("customise.page_new") : _("customise.page_rename")));
		m_pagesOpen.set(0);
		m_pageEditOpen.set(1);
	}

	void CustomisePresenter::finishPage()
	{
		const std::string name(m_pageName.get());
		if (name.find_first_not_of(' ') == std::string::npos)
		{
			m_pageProblem.set(std::string(_("customise.page_no_name")));
			return;
		}
		const std::string icon(m_pageIcon.get());
		m_pageEditOpen.set(0);
		if (!m_editedPage.empty())
		{
			editor().renamePage(m_editedPage, name, icon);
		}
		else if (const auto slot = editor().addPage(name, icon))
		{
			goToPage(*slot);
		}
	}

	void CustomisePresenter::askDeletePage(const std::string& slot, lv_obj_t* asker)
	{
		const Xml::Layout* layout = editor().draft(slot);
		if (layout == nullptr || !layout->page)
		{
			return;
		}
		Xml::Prompts::askQuestion({.title = _("customise.page_delete_title"),
								   .text = _("customise.page_delete_text", layout->page->title),
								   .onYes =
									   [this, slot]
								   {
									   m_pagesOpen.set(0);
									   editor().removePage(slot);
								   },
								   .asker = asker});
	}

	void CustomisePresenter::askSaveName()
	{
		m_saveName.set("");
		m_saveProblem.set("");
		m_saveOpen.set(1);
	}

	void CustomisePresenter::saveAs()
	{
		const std::string name(m_saveName.get());
		if (!Xml::LayoutLibrary::isValidName(name))
		{
			m_saveProblem.set(_("customise.bad_name", Xml::LayoutLibrary::MAX_NAME));
			return;
		}
		std::string error;
		if (!Xml::LayoutLibrary::save(name, editor().drafts(), error))
		{
			warn(fmt::format("{:s}: {:s}", _("customise.not_saved"), error));
		}
		m_saveOpen.set(0);
	}

	void CustomisePresenter::showSaved()
	{
		const std::vector<std::string> names = Xml::LayoutLibrary::names();
		m_saved.sync(names.size(), [&names](SavedRow& row, size_t index) { row.name.set(names[index]); });
		m_hasSaved.set(names.empty() ? 0 : 1);

		const std::vector<std::string> drives = USB::UsbMonitor::getInstance().getMountedDrives();
		std::vector<std::string> files;
		for (const std::string& drive : drives)
		{
			for (const auto& file : Xml::LayoutLibrary::exportsIn(drive))
			{
				files.push_back(file.stem().string());
			}
		}
		m_usbLayouts.sync(files.size(), [&files](SavedRow& row, size_t index) { row.name.set(files[index]); });
		m_hasDrive.set(drives.empty() ? 0 : 1);
		m_hasUsbLayouts.set(files.empty() ? 0 : 1);
		m_canSave.set(Xml::LayoutLibrary::canSave() ? 1 : 0);
	}

	void CustomisePresenter::exportSaved(const std::string& name)
	{
		const std::vector<std::string> drives = USB::UsbMonitor::getInstance().getMountedDrives();
		if (drives.empty())
		{
			return;
		}
		std::string error;
		if (!Xml::LayoutLibrary::exportTo(name, drives.front(), error))
		{
			warn(fmt::format("{:s}: {:s}", _("customise.not_exported"), error));
			return;
		}
		Model::get().post<EventType::Response>(ResponseType::SUCCESS, _("customise.exported", name));
		showSaved();
	}

	void CustomisePresenter::importFile(const std::string& fileName)
	{
		std::string error = _("customise.not_loaded");
		for (const std::string& drive : USB::UsbMonitor::getInstance().getMountedDrives())
		{
			for (const auto& file : Xml::LayoutLibrary::exportsIn(drive))
			{
				if (file.stem() != fileName)
				{
					continue;
				}
				if (const auto name = Xml::LayoutLibrary::importFrom(file, error))
				{
					Model::get().post<EventType::Response>(ResponseType::SUCCESS, _("customise.imported", *name));
					showSaved();
					return;
				}
			}
		}
		warn(fmt::format("{:s}: {:s}", _("customise.not_loaded"), error));
	}

	void CustomisePresenter::loadSaved(const std::string& name)
	{
		m_loadOpen.set(0);
		std::string error;
		if (auto layouts = Xml::LayoutLibrary::load(name, error))
		{
			editor().apply(*layouts);
		}
		else
		{
			warn(fmt::format("{:s}: {:s}", _("customise.not_loaded"), error));
		}
	}

	void CustomisePresenter::warn(const std::string& message)
	{
		Model::get().post<EventType::Response>(ResponseType::WARNING, message);
	}

	void CustomisePresenter::finish()
	{
		std::string error;
		if (!editor().done(error))
		{
			warn(fmt::format("{:s}: {:s}", _("customise.not_saved"), error));
		}
	}
} // namespace UI
