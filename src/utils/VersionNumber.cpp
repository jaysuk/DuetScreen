/*
 * VersionNumber.cpp
 */

#include "VersionNumber.h"
#include <algorithm>
#include <cctype>
#include <string>

namespace Version
{
	std::optional<ParsedVersion> parse(std::string_view version)
	{
		if (!version.empty() && (version.front() == 'v' || version.front() == 'V'))
		{
			version.remove_prefix(1);
		}

		ParsedVersion parsed;
		parsed.core.reserve(4);

		int value = 0;
		bool hasDigit = false;
		size_t suffixStart = version.size();
		for (size_t i = 0; i < version.size(); ++i)
		{
			const char c = version[i];
			if (std::isdigit(static_cast<unsigned char>(c)) != 0)
			{
				hasDigit = true;
				value = value * 10 + (c - '0');
				continue;
			}

			if (c == '.')
			{
				if (!hasDigit)
				{
					return std::nullopt;
				}
				parsed.core.push_back(value);
				value = 0;
				hasDigit = false;
				continue;
			}

			if (c == '-')
			{
				suffixStart = i + 1;
				break;
			}

			break;
		}

		if (hasDigit)
		{
			parsed.core.push_back(value);
		}

		if (parsed.core.empty())
		{
			return std::nullopt;
		}

		if (suffixStart < version.size())
		{
			const size_t suffixEnd = version.find('-', suffixStart);
			std::string_view suffixToken = version.substr(
				suffixStart,
				suffixEnd == std::string_view::npos ? std::string_view::npos : suffixEnd - suffixStart);

			if (!suffixToken.empty())
			{
				auto parseTrailingNumber = [](std::string_view token, int defaultValue) -> int
				{
					size_t digitStart = token.size();
					while (digitStart > 0 && std::isdigit(static_cast<unsigned char>(token[digitStart - 1])) != 0)
					{
						--digitStart;
					}

					if (digitStart == token.size())
					{
						return defaultValue;
					}

					int parsedValue = 0;
					for (size_t i = digitStart; i < token.size(); ++i)
					{
						parsedValue = parsedValue * 10 + (token[i] - '0');
					}
					return parsedValue;
				};

				const bool tokenNumericOnly =
					std::all_of(suffixToken.begin(),
								suffixToken.end(),
								[](const char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });

				if (tokenNumericOnly)
				{
					parsed.suffixKind = VersionSuffixKind::Numeric;
					parsed.suffixNumber = parseTrailingNumber(suffixToken, 0);
				}
				else if (suffixToken.rfind("alpha", 0) == 0)
				{
					parsed.suffixKind = VersionSuffixKind::Alpha;
					parsed.suffixNumber = parseTrailingNumber(suffixToken, 0);
				}
				else if (suffixToken.rfind("beta", 0) == 0)
				{
					parsed.suffixKind = VersionSuffixKind::Beta;
					parsed.suffixNumber = parseTrailingNumber(suffixToken, 0);
				}
				else if (suffixToken.rfind("rc", 0) == 0)
				{
					parsed.suffixKind = VersionSuffixKind::Rc;
					parsed.suffixNumber = parseTrailingNumber(suffixToken, 0);
				}
				else
				{
					parsed.suffixKind = VersionSuffixKind::Other;
					parsed.suffixNumber = parseTrailingNumber(suffixToken, 0);
				}
			}
		}

		return parsed;
	}

	int compare(const ParsedVersion& lhs, const ParsedVersion& rhs)
	{
		const size_t maxSize = std::max(lhs.core.size(), rhs.core.size());
		for (size_t i = 0; i < maxSize; ++i)
		{
			const int left = i < lhs.core.size() ? lhs.core[i] : 0;
			const int right = i < rhs.core.size() ? rhs.core[i] : 0;
			if (left < right)
			{
				return -1;
			}
			if (left > right)
			{
				return 1;
			}
		}

		if (lhs.suffixKind != rhs.suffixKind)
		{
			return lhs.suffixKind < rhs.suffixKind ? -1 : 1;
		}

		if (lhs.suffixNumber != rhs.suffixNumber)
		{
			return lhs.suffixNumber < rhs.suffixNumber ? -1 : 1;
		}

		return 0;
	}
} // namespace Version
