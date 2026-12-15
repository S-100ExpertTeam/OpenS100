#pragma once
// Route plans to and from files: which exchange format a file is in, reading whichever it is into
// a RoutePlan, and writing a RoutePlan out as one. S-421 (IEC 63173-1) editions 1.0 and 2.0 and
// RTZ (IEC 61174) 1.0 and 1.2 are read; the format is told from the root element of the XML, not
// from the file name, which is only a hint when the content does not say.
//
// Nothing here throws for a file that cannot be read: a reader gives back either a plan or an
// error message, with warnings for what it read around.
//
// Ported from web-ecdis frontend/src/domain/route/RouteExchangeUtils.ts and RouteImport.ts.
#include "Route.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace s100::route
{
	enum class RouteFileFormat { S421, Rtz };

	// A format and its edition: "1" or "2" for S-421, "1.0" or "1.2" for RTZ.
	struct RouteExchangeFormat
	{
		RouteFileFormat format = RouteFileFormat::S421;
		std::string version;

		friend bool operator==(const RouteExchangeFormat&, const RouteExchangeFormat&) = default;
	};

	// What DetectRouteExchangeFormat found: the format, or why there is none.
	struct RouteFormatResult
	{
		std::optional<RouteExchangeFormat> format;
		std::string error;

		[[nodiscard]] explicit operator bool() const { return format.has_value(); }
	};

	// What a reader gives back: the plan, or the reason there is none. Warnings are what the
	// reader noticed and read around; a plan can come with warnings.
	struct RouteReadResult
	{
		std::optional<RoutePlan> plan;
		std::string error;
		std::vector<std::string> warnings;

		[[nodiscard]] explicit operator bool() const { return plan.has_value(); }
	};

	// The XML from its root element on: without a byte order mark, the XML declaration, and the
	// comments, processing instructions and document type that come before the root.
	[[nodiscard]] std::string_view StripXmlPrelude(std::string_view xml);

	// The format of a route exchange file, from its root element: <Dataset> is S-421 (edition 1
	// when it is in the IHO namespace or carries the S421: prefix without the IEC namespace,
	// edition 2 otherwise), <route version="1.0|1.2"> is RTZ.
	[[nodiscard]] RouteFormatResult DetectRouteExchangeFormat(std::string_view xml);

	// The format a file name stands for: .rtz is RTZ, .gml and .s421 are S-421. Nothing for any other.
	[[nodiscard]] std::optional<RouteFileFormat> RouteFileFormatFromExtension(const std::filesystem::path& path);

	// The format of the content; when the content does not say, the format `hint` (a file name) stands for.
	[[nodiscard]] std::optional<RouteFileFormat> DetectRouteFileFormat(std::string_view xml, const std::filesystem::path& hint = {});

	// A route exchange file, whichever format it is in, as a route plan.
	[[nodiscard]] RouteReadResult ReadRoutePlan(std::string_view xml);
	// The same, from a file. The content decides the format; the extension is used when it does not.
	[[nodiscard]] RouteReadResult ReadRoutePlanFile(const std::filesystem::path& path);

	// The plan as a file of `format`, in the newest edition of it: S-421 2.0 or RTZ 1.2.
	// S421Writer.h and RtzWriter.h write the older editions.
	[[nodiscard]] std::string WriteRoutePlan(const RoutePlan& plan, RouteFileFormat format);
	// The same, to a file; without a format, the one the extension stands for. Gives back what went
	// wrong, or nothing when the file was written.
	[[nodiscard]] std::string WriteRoutePlanFile(const RoutePlan& plan, const std::filesystem::path& path, std::optional<RouteFileFormat> format = std::nullopt);

	// What the readers and the writers share.
	namespace exchange
	{
		// Without the white space at either end.
		[[nodiscard]] std::string_view Trim(std::string_view text);
		// An XML name without its namespace prefix: "gml:pos" is "pos".
		[[nodiscard]] std::string_view LocalName(std::string_view name);
		// Whether `text` has `part` in it, whatever the case of either (ASCII).
		[[nodiscard]] bool ContainsIgnoreCase(std::string_view text, std::string_view part);
		// In lower case (ASCII).
		[[nodiscard]] std::string ToLower(std::string_view text);

		// A number written as text, all of it: nothing for an empty text, a text that is not a
		// number, or one that is not finite.
		[[nodiscard]] std::optional<double> AsNumericValue(std::string_view text);
		// The number a text starts with, as far as it reads as one ("12.5 kn" is 12.5); nothing
		// when it does not start with a number.
		[[nodiscard]] std::optional<double> AsLeadingNumber(std::string_view text);

		// An ISO 8601 date or date and time: 2026-06-17, 2026-06-17T15:00:00Z, 2026-06-17T15:00:00.250+09:00.
		// A time without a zone is taken as UTC. Nothing for a text that is not one, or that names
		// a day or an hour there is not.
		[[nodiscard]] std::optional<TimePoint> AsDateValue(std::string_view text);

		// A number as text that reads back as the same number, in as few digits as that takes,
		// whatever the locale: 20, 0.5, 125.84141790780102.
		[[nodiscard]] std::string FormatNumber(double value);
		// 2026-06-17T15:00:00Z, or 2026-06-17T15:00:00.000Z with the milliseconds.
		[[nodiscard]] std::string FormatDateTime(TimePoint time, bool milliseconds = false);
		// 2026-06-17.
		[[nodiscard]] std::string FormatDate(TimePoint time);
		// The time now, to the millisecond.
		[[nodiscard]] TimePoint Now();

		[[nodiscard]] double MetersToNm(double meters);
		[[nodiscard]] double NmToMeters(double nauticalMiles);

		// The bytes of a file; nothing, and why in `error`, when it cannot be read.
		[[nodiscard]] std::optional<std::string> ReadTextFile(const std::filesystem::path& path, std::string& error);
		// Writes the bytes to a file. Gives back what went wrong, or nothing.
		[[nodiscard]] std::string WriteTextFile(const std::filesystem::path& path, std::string_view text);
	}
}
