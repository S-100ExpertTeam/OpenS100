#pragma once
// ECDIS Chart 1 and the colour differentiation test diagram (S-98 18.5, 18.6). Chart 1 is an
// index of the symbols of the ECDIS, grouped as INT1 groups them; it and the colour test diagram
// are S-101 datasets of the S-164 test data ("101AA005C1AB1.000": the page of the groups A and
// B, the first of two). They are not part of this repository: they are read from a folder the
// datasets were copied to.
//
// A page is shown like any other dataset, at its optimum display scale so that it fills the
// view, and its features answer a pick as those of a chart do.
//
// The black-adjust symbol BLKADJ01 (18.6.4) is for setting the display up for the light on the
// bridge: it is drawn over the chart while the mariner asks for it.
#include "IRenderer.h"

#include <filesystem>
#include <string>
#include <vector>

class Scaler;

namespace GISLibrary
{
	struct Chart1Page
	{
		std::filesystem::path path;
		// The name of the dataset: "101AA005C1AB1".
		std::string name;
		// What the page shows: "A, B  General, Positions (1)".
		std::string title;
		bool colourTest = false;

		friend bool operator==(const Chart1Page&, const Chart1Page&) = default;
	};

	// The page code of a Chart 1 dataset, the three characters after "C1": "AB1" of
	// "101AA005C1AB1"; empty for a dataset that is not a page of Chart 1.
	[[nodiscard]] std::string Chart1PageCode(const std::string& datasetName);

	// What a page shows, from its code; the code itself where it stands for nothing known.
	[[nodiscard]] std::string Chart1TitleOf(const std::string& pageCode);

	// The pages in a folder, in the order of their codes, the colour test diagram last.
	[[nodiscard]] std::vector<Chart1Page> Chart1PagesIn(const std::filesystem::path& folder);

	// The black-adjust symbol in the middle of the view, at its true size, on the black it is
	// read against.
	void DrawBlackAdjustSymbol(s100::render::IRenderer& renderer, Scaler& scaler);
}
