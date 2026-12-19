#pragma once

#include <cstddef>
#include <filesystem>
#include <iosfwd>
#include <vector>

// Soundings as text: a position and a depth on every line ("XYZ").
//
// The three values of a line are parted by blanks, tabs, commas or semicolons. A coordinate is
// in degrees ("129.5", "-34.25") or in degrees, minutes and seconds parted by hyphens, with or
// without the letter of its hemisphere ("34-30-15.2N", "129-05E"). With the letters a line says
// itself which value is the latitude; without them the order asked for holds. The depth is in
// metres, positive down. Empty lines and lines beginning with '#' or "//" are comments.
namespace GISLibrary
{
	struct XyzPoint
	{
		double lon = 0;
		double lat = 0;
		double depth = 0;
	};

	enum class XyzOrder
	{
		LonLatDepth,
		LatLonDepth,
	};

	struct XyzResult
	{
		std::vector<XyzPoint> points;
		// The lines that were neither a sounding nor a comment (a heading, a position off the
		// earth, a value missing).
		std::size_t skipped = 0;
	};

	XyzResult ReadXyz(std::istream& text, XyzOrder order = XyzOrder::LonLatDepth);
	// Empty when the file cannot be read.
	XyzResult ReadXyzFile(const std::filesystem::path& path, XyzOrder order = XyzOrder::LonLatDepth);
}
