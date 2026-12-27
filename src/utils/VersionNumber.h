/*
 * VersionNumber.h
 *
 * Version numbers such as "3.6.1" or "v1.2.0-rc1", read and compared.
 */

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace Version
{
	/** What follows the numbers, in the order they rank */
	enum class VersionSuffixKind : uint8_t
	{
		Alpha = 0,
		Beta,
		Rc,
		Other,
		Release,
		Numeric,
	};

	/** A version as its parts */
	struct ParsedVersion
	{
		std::vector<int> core;
		VersionSuffixKind suffixKind = VersionSuffixKind::Release;
		int suffixNumber = 0;
	};

	/** The parts of `version`, or nullopt if it doesn't start with a number (after any "v") */
	std::optional<ParsedVersion> parse(std::string_view version);

	/** -1, 0 or 1 as `lhs` is older than, the same as or newer than `rhs` */
	int compare(const ParsedVersion& lhs, const ParsedVersion& rhs);
} // namespace Version
