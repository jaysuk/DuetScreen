/*
 * LayoutStore.cpp
 */

#include "LayoutStore.h"
#include "Debug.h"
#include "UI/Xml/Runtime/XmlUi.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <unistd.h>

namespace UI::Xml::Layouts
{
	namespace
	{
		/** The layouts of one slot for one shape of screen */
		struct Variant
		{
			std::optional<Layout> fallback; // The default: the last bundle's layout but the user's own
			std::optional<Layout> saved;	// The user's own, or the default
			std::optional<Layout> shown;	// What is shown: the saved layout, or one being previewed
		};

		/** The layouts of one slot */
		struct SlotLayouts
		{
			std::optional<Layout> locks; // The built-in layout, giving the locked items
			Variant landscape;			 // For a landscape screen, if the slot has one
			Variant portrait;			 // For a portrait screen, if the slot has one

			/** The variant for `orientation` itself, which save() and preview() fill if the slot has none yet */
			Variant& exactly(Orientation orientation)
			{
				return orientation == Orientation::Portrait ? portrait : landscape;
			}

			/** The variant for the other shape of screen than `orientation` */
			Variant& other(Orientation orientation)
			{
				return orientation == Orientation::Portrait ? landscape : portrait;
			}

			/** The layout `which` (e.g. what is shown) for `orientation`: the other shape's if it has none */
			const std::optional<Layout>& layout(std::optional<Layout> Variant::* which, Orientation orientation)
			{
				const std::optional<Layout>& own = exactly(orientation).*which;
				return own ? own : other(orientation).*which;
			}

			/** Forget what is being previewed: show the saved layouts */
			void showSaved()
			{
				landscape.shown = landscape.saved;
				portrait.shown = portrait.saved;
			}
		};

		std::map<std::string, SlotLayouts, std::less<>> s_slots; // Every slot's layouts, by slot
		std::filesystem::path s_localDir;						 // Where save() writes
		std::vector<LayoutListener*> s_listeners;				 // Told about changes
		Orientation s_orientation = Orientation::Landscape;		 // The screen's shape: which variant is shown

		/** The layout `which` of `slot` for the screen's shape, or nullptr if the slot has none */
		const Layout* current(std::string_view slot, std::optional<Layout> Variant::* which)
		{
			const auto it = s_slots.find(slot);
			if (it == s_slots.end())
			{
				return nullptr;
			}
			const std::optional<Layout>& layout = it->second.layout(which, s_orientation);
			return layout ? &*layout : nullptr;
		}

		/** The local bundle's file for `layout`: `<slot>.json`, or `<slot>.portrait.json` for a portrait one */
		std::filesystem::path localFile(const Layout& layout)
		{
			const std::string_view suffix = layout.orientation == Orientation::Portrait ? ".portrait" : "";
			return s_localDir / "layouts" / fmt::format("{:s}{:s}.json", layout.slot, suffix);
		}

		/** Tell every listener `slot` has changed */
		void notify(std::string_view slot)
		{
			// A listener may remove itself (its widget deleted) while being told
			const std::vector<LayoutListener*> listeners = s_listeners;
			for (LayoutListener* listener : listeners)
			{
				if (std::find(s_listeners.begin(), s_listeners.end(), listener) != s_listeners.end())
				{
					listener->onLayoutChanged(slot);
				}
			}
		}

		/** Repair `layout` with `locks`, reporting each change against `file` */
		void repairInto(Layout& layout,
						const Layout* locks,
						const std::filesystem::path& file,
						std::vector<LoadIssue>& issues)
		{
			for (auto& change : repair(layout, locks))
			{
				LOG_WARN("UI layout {:s}: {:s}", file.string(), change);
				issues.push_back({file, std::move(change)});
			}
		}

		/** Write all of `text` to `path` and flush it to the card */
		bool writeAndSync(const std::filesystem::path& path, std::string_view text, std::string& error)
		{
			const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
			if (fd < 0)
			{
				error = fmt::format("can't write {:s}: {:s}", path.string(), std::strerror(errno));
				return false;
			}
			size_t written = 0;
			while (written < text.size())
			{
				const ssize_t n = ::write(fd, text.data() + written, text.size() - written);
				if (n < 0)
				{
					if (errno == EINTR)
					{
						continue;
					}
					error = fmt::format("can't write {:s}: {:s}", path.string(), std::strerror(errno));
					::close(fd);
					return false;
				}
				written += static_cast<size_t>(n);
			}
			const bool synced = ::fsync(fd) == 0;
			if (::close(fd) != 0 || !synced)
			{
				error = fmt::format("can't save {:s}: {:s}", path.string(), std::strerror(errno));
				return false;
			}
			return true;
		}

		/** Flush the directory `dir`'s entries (a rename in it) to the card */
		void syncDirectory(const std::filesystem::path& dir)
		{
			const int fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY);
			if (fd >= 0)
			{
				::fsync(fd);
				::close(fd);
			}
		}

		/**
		 * Create `dir` and any folders above it that are missing, and flush each new folder's entry to the card: a
		 * file synced into a folder whose own entry was never written is lost with the folder at a power cut
		 * @param error Set to what went wrong if false is returned
		 */
		bool makeDirectories(const std::filesystem::path& dir, std::string& error)
		{
			std::error_code ec;
			std::vector<std::filesystem::path> missing; // Deepest first
			for (std::filesystem::path p = dir; !p.empty() && !std::filesystem::exists(p, ec); p = p.parent_path())
			{
				missing.push_back(p);
				if (p == p.parent_path())
				{
					break;
				}
			}
			std::filesystem::create_directories(dir, ec);
			if (ec)
			{
				error = fmt::format("can't create {:s}: {:s}", dir.string(), ec.message());
				return false;
			}
			for (auto it = missing.rbegin(); it != missing.rend(); ++it)
			{
				syncDirectory(it->parent_path().empty() ? std::filesystem::path(".") : it->parent_path());
			}
			return true;
		}

		/** Write `text` to a temporary file beside `file`, then rename it over `file` */
		bool replace(const std::filesystem::path& file, std::string_view text, std::string& error)
		{
			std::filesystem::path temporary = file;
			temporary += ".tmp";
			if (!writeAndSync(temporary, text, error))
			{
				return false;
			}
			std::error_code ec;
			std::filesystem::rename(temporary, file, ec);
			if (ec)
			{
				error = fmt::format("can't replace {:s}: {:s}", file.string(), ec.message());
				return false;
			}
			syncDirectory(file.parent_path());
			return true;
		}

		/** The contents of `path`, or nullopt if it can't be read */
		std::optional<std::string> readFile(const std::filesystem::path& path)
		{
			std::ifstream file(path, std::ios::binary);
			if (!file)
			{
				return std::nullopt;
			}
			std::stringstream ss;
			ss << file.rdbuf();
			return ss.str();
		}

		/** Make sure the local bundle has a manifest listing its layouts */
		bool ensureLocalManifest(std::string& error)
		{
			const std::filesystem::path manifest = s_localDir / "manifest.json";
			std::error_code ec;
			const bool exists = std::filesystem::exists(manifest, ec);
			if (ec)
			{
				error = fmt::format("can't look at {:s}: {:s}", manifest.string(), ec.message());
				return false;
			}
			if (exists)
			{
				return true;
			}
			const std::string text = fmt::format(R"({{
  "id": "{:s}",
  "name": "Changes made on the screen",
  "ui_api": "{:d}.{:d}",
  "layouts": ["layouts/*.json"]
}}
)",
												 LOCAL_BUNDLE,
												 UI_API_VERSION_MAJOR,
												 UI_API_VERSION_MINOR);
			return writeSafely(manifest, text, error);
		}
	} // namespace

	void set(std::vector<LayoutFile> files, std::filesystem::path localDir, std::vector<LoadIssue>& issues)
	{
		s_slots.clear();
		s_localDir = std::move(localDir);

		// The built-in layouts (the first of each slot) give the locks; each later one replaces the one before for the
		// same shape of screen
		using Key = std::pair<std::string, Orientation>;
		std::map<Key, const LayoutFile*> defaults;
		std::map<Key, const LayoutFile*> local;
		std::set<std::string_view> brought; // Slots a bundle other than the local one has a layout for
		for (const auto& file : files)
		{
			if (!file.local)
			{
				brought.insert(file.layout.slot);
			}
		}
		for (const auto& file : files)
		{
			// The user's changes to a plugin's page wait, unread, while the plugin is off or removed
			if (file.local && file.layout.page && !file.layout.slot.starts_with(USER_PAGE_PREFIX) &&
				!brought.contains(file.layout.slot))
			{
				continue;
			}
			SlotLayouts& slot = s_slots[file.layout.slot];
			if (!slot.locks)
			{
				slot.locks = file.layout;
			}
			(file.local ? local : defaults)[{file.layout.slot, file.layout.orientation}] = &file;
		}

		for (auto& [name, slot] : s_slots)
		{
			const Layout* locks = &*slot.locks;
			for (const Orientation orientation : {Orientation::Landscape, Orientation::Portrait})
			{
				Variant& variant = slot.exactly(orientation);
				if (auto it = defaults.find({name, orientation}); it != defaults.end())
				{
					variant.fallback = it->second->layout;
					repairInto(*variant.fallback, locks, it->second->file, issues);
				}
				if (auto it = local.find({name, orientation}); it != local.end())
				{
					variant.saved = it->second->layout;
					repairInto(*variant.saved, locks, it->second->file, issues);
				}
				else
				{
					variant.saved = variant.fallback;
				}
				variant.shown = variant.saved;
			}
		}
		for (const auto& [name, slot] : s_slots)
		{
			notify(name);
		}
	}

	void clear()
	{
		s_slots.clear();
		s_localDir.clear();
	}

	void setOrientation(Orientation orientation)
	{
		if (orientation == s_orientation)
		{
			return;
		}
		s_orientation = orientation;
		for (auto& [name, slot] : s_slots)
		{
			// Nothing previewed carries over: the editor ends an edit before the screen turns
			slot.showSaved();
		}
		for (const auto& [name, slot] : s_slots)
		{
			notify(name);
		}
	}

	Orientation orientation()
	{
		return s_orientation;
	}

	const Layout* find(std::string_view slot)
	{
		return current(slot, &Variant::shown);
	}

	const Layout* defaultFor(std::string_view slot)
	{
		return current(slot, &Variant::fallback);
	}

	const Layout* locksFor(std::string_view slot)
	{
		const auto it = s_slots.find(slot);
		return it == s_slots.end() || !it->second.locks ? nullptr : &*it->second.locks;
	}

	std::vector<std::string> slots()
	{
		std::vector<std::string> names;
		for (const auto& [name, slot] : s_slots)
		{
			names.push_back(name);
		}
		return names;
	}

	void hide(std::string_view name)
	{
		if (find(name) == nullptr)
		{
			return;
		}
		SlotLayouts& slot = s_slots.find(name)->second;
		slot.landscape.shown.reset();
		slot.portrait.shown.reset();
		notify(name);
	}

	std::vector<std::string> pages()
	{
		std::vector<std::string> names;
		for (const auto& [name, slot] : s_slots)
		{
			const Layout* layout = find(name);
			if (layout != nullptr && layout->page)
			{
				names.push_back(name);
			}
		}
		return names;
	}

	bool removePage(std::string_view name, std::string& error)
	{
		error.clear();
		const auto it = s_slots.find(name);
		// Saved, not shown: an edit that deletes it shows nothing there
		const Layout* layout = saved(name);
		if (it == s_slots.end() || layout == nullptr || !layout->page)
		{
			error = fmt::format("there is no page \"{:s}\"", name);
			return false;
		}
		if (it->second.landscape.fallback || it->second.portrait.fallback)
		{
			error = fmt::format("page \"{:s}\" comes with a bundle", name);
			return false;
		}
		if (!s_localDir.empty())
		{
			for (const Orientation orientation : {Orientation::Landscape, Orientation::Portrait})
			{
				const std::filesystem::path file = localFile({.slot = it->first, .orientation = orientation});
				for (const auto& path : {file, std::filesystem::path(file) += ".bak"})
				{
					std::error_code ec;
					std::filesystem::remove(path, ec);
					if (ec)
					{
						error = fmt::format("can't delete {:s}: {:s}", path.string(), ec.message());
						return false;
					}
				}
			}
			syncDirectory(s_localDir / "layouts");
		}
		const std::string removed = it->first;
		s_slots.erase(it);
		notify(removed);
		return true;
	}

	bool save(Layout layout, std::string& error)
	{
		error.clear();
		SlotLayouts& slot = s_slots[layout.slot];
		repair(layout, slot.locks ? &*slot.locks : nullptr);
		Variant& variant = slot.exactly(layout.orientation);
		Variant& other = slot.other(layout.orientation);
		// The title and icon are the page's, whatever the shape of the screen
		const bool renamesOther = other.saved && !other.fallback && layout.page && other.saved->page != layout.page;
		if (renamesOther)
		{
			other.saved->page = layout.page;
			other.shown = other.saved;
		}
		const bool sameAsOther = !variant.fallback && other.saved && layout.sameButForShape(*other.saved);
		const bool ownFile = !sameAsOther && !(variant.fallback && layout == *variant.fallback);
		variant.saved = sameAsOther ? std::nullopt : std::optional(layout);
		variant.shown = variant.saved;
		notify(layout.slot);

		if (s_localDir.empty())
		{
			return true;
		}
		if (renamesOther && !(ensureLocalManifest(error) &&
							  writeSafely(localFile(*other.saved), other.saved->toJson().dump(2) + "\n", error)))
		{
			return false;
		}
		const std::filesystem::path file = localFile(layout);
		std::error_code ec;
		if (!ownFile)
		{
			// Back to the default, or to the other shape's layout: the user's own file would only stop later changes
			// to that showing
			std::filesystem::remove(file, ec);
			std::filesystem::remove(std::filesystem::path(file) += ".bak", ec);
			return true;
		}

		return ensureLocalManifest(error) && writeSafely(file, layout.toJson().dump(2) + "\n", error);
	}

	void preview(Layout layout)
	{
		SlotLayouts& slot = s_slots[layout.slot];
		repair(layout, slot.locks ? &*slot.locks : nullptr);
		Variant& variant = slot.exactly(layout.orientation);
		if (variant.shown && *variant.shown == layout)
		{
			return;
		}
		const std::string name = layout.slot;
		variant.shown = std::move(layout);
		notify(name);
	}

	void revert(std::string_view name)
	{
		const auto it = s_slots.find(name);
		if (it == s_slots.end())
		{
			return;
		}
		SlotLayouts& slot = it->second;
		if (slot.landscape.shown == slot.landscape.saved && slot.portrait.shown == slot.portrait.saved)
		{
			return;
		}
		slot.showSaved();
		notify(name);
	}

	const Layout* saved(std::string_view name)
	{
		return current(name, &Variant::saved);
	}

	void addListener(LayoutListener* listener)
	{
		s_listeners.push_back(listener);
	}

	void removeListener(LayoutListener* listener)
	{
		std::erase(s_listeners, listener);
	}

	bool writeSafely(const std::filesystem::path& file, std::string_view text, std::string& error)
	{
		if (!makeDirectories(file.parent_path(), error))
		{
			return false;
		}
		std::error_code ec;
		const bool exists = std::filesystem::exists(file, ec);
		if (ec)
		{
			error = fmt::format("can't look at {:s}: {:s}", file.string(), ec.message());
			return false;
		}
		if (exists)
		{
			// Keep the old contents first, the same way, so there is always a whole copy of one or the other
			auto old = readFile(file);
			std::filesystem::path backup = file;
			backup += ".bak";
			if (!old || !replace(backup, *old, error))
			{
				if (error.empty())
				{
					error = fmt::format("can't read {:s}", file.string());
				}
				return false;
			}
		}
		return replace(file, text, error);
	}

	bool removeSafely(const std::filesystem::path& dir, std::string& error)
	{
		std::error_code ec;
		const bool exists = std::filesystem::exists(dir, ec);
		if (ec)
		{
			error = fmt::format("can't look at {:s}: {:s}", dir.string(), ec.message());
			return false;
		}
		if (!exists)
		{
			return true;
		}
		std::filesystem::remove_all(dir, ec);
		if (ec)
		{
			error = fmt::format("can't delete {:s}: {:s}", dir.string(), ec.message());
			return false;
		}
		syncDirectory(dir.parent_path().empty() ? std::filesystem::path(".") : dir.parent_path());
		return true;
	}
} // namespace UI::Xml::Layouts
