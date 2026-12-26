#pragma once
// Finding the charted dangers an area touches (MSC.530(106) A11.3 for a planned route, A11.4
// ahead of own ship: the safety contour, prohibited areas, navigational hazards).
//
// Which features are dangers is not decided here. The portrayal rules decide it, feature by
// feature and with the mariner's safety depth in hand, and say so by putting an
// `AlertReference` on the geometry they draw; the Alert Catalogue says what each alert amounts
// to. What is left is the geometry: an area - swept ahead of the ship, or the corridor of a leg
// of a route - and everything flagged that it touches.
//
// Ported from opens100-web packages/core/src/look-ahead.ts. Not ported: geometry valid only at
// other dates is not left out (the `date` of the web's options).
#include "AlertCatalogue.h"
#include "AlertGeometry.h"

#include "../LatLonUtility/Planar.h"

#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace s100::alert
{
	enum class LookAheadShape { Rectangle, Sector };

	struct LookAheadSettings
	{
		LookAheadShape shape = LookAheadShape::Rectangle;
		// How far ahead to look, as minutes of run at the present speed.
		double minutes = 6.0;
		// Nautical miles looked ahead however slow the ship: a ship stopped or just under way
		// still has something in front of her.
		double minimumLength = 0.25;
		// Rectangle: its whole width in metres, half to either side of the track.
		double width = 200.0;
		// Sector: degrees to either side of the track.
		double halfAngle = 15.0;
	};

	// Nautical miles the look-ahead reaches in front of a ship making `speedOverGround` knots.
	[[nodiscard]] double LookAheadLength(double speedOverGround, const LookAheadSettings& settings = {});

	// The look-ahead area as a closed ring. It lies along the course made good, not the heading -
	// with sternway it looks astern, where the ship is going - and starts at the ship.
	[[nodiscard]] std::vector<Position> LookAheadArea(Position position, double courseOverGround, double speedOverGround,
		const LookAheadSettings& settings = {});

	struct BoundingBox
	{
		double minLon = 0.0;
		double minLat = 0.0;
		double maxLon = 0.0;
		double maxLat = 0.0;
	};

	// One piece of flagged geometry, with the box that holds it.
	struct AlertPart
	{
		Geometry geometry;
		BoundingBox box;
	};

	// What one feature has flagged with one alert: a buoy is one hazard however many
	// instructions draw it.
	struct AlertCandidate
	{
		std::string featureId;
		std::string featureCode;
		// The alert id in the catalogue, e.g. `SafetyContour`.
		std::string reference;
		// The viewing groups the instruction names for the two modes, when it names them
		// (`AlertReference:ProhAre,53017,53017`).
		std::optional<int> plan;
		std::optional<int> monitor;
		std::vector<AlertPart> parts;
	};

	// Where a dataset has data, and how large its scale is there (a DataCoverage of S-101).
	struct AlertCoverage
	{
		// The denominator of the scale the data is compiled for: 22000 for 1:22 000.
		int scale = 0;
		Patch area;
	};

	// Where a dataset says how far out its positions may be (a QualityOfBathymetricData of S-101).
	struct UncertaintyArea
	{
		// Metres: the horizontal position uncertainty, or what the category of the zone of
		// confidence stands for (S-98 11.9.10.1).
		double metres = 0.0;
		Patch area;
	};

	// One dataset's flagged geometry, and the catalogue that says what the flags mean.
	struct AlertSource
	{
		// The host's own key for the dataset.
		std::string id;
		std::string name;
		std::vector<AlertCandidate> candidates;
		// Null when the portrayal catalogue ships none: its alerts are reported as cautions,
		// with the reference for a message. The catalogue outlives the source.
		const AlertCatalogue* catalogue = nullptr;
		// Where the dataset has data, when the host knows. Alerts are worked out from the data of
		// the largest scale (S-98 D-3.4): what a dataset flags is left out where the part of it
		// inside the area searched lies wholly within the coverage of a dataset of a larger
		// scale. A part that reaches out of that coverage is kept whole, and so is everything
		// of a dataset that gives no coverage: rather an alert twice than none.
		std::vector<AlertCoverage> coverage;
		// How far out the positions of the dataset may be, and where. An area searched is made
		// wider by it when the mariner has the Uncertainty selector on (S-98 11.9.10).
		std::vector<UncertaintyArea> uncertainty;
	};

	// Metres a check area is extended by for a category of zone of confidence, by its code in
	// S-101 (1 A1, 2 A2, 3 B, 4 C, 5 D, 6 U): S-98 11.9.10.1, table 3. Nothing for another code.
	[[nodiscard]] std::optional<double> ZoneOfConfidenceUncertainty(int category);

	// The horizontal uncertainty of the charts at a position. Where datasets overlap, the one
	// of the largest scale says (alerts are worked out from its data); where one dataset has
	// several areas over a position (one for every range of depth), the worst of them.
	class UncertaintyLookup
	{
	public:
		explicit UncertaintyLookup(std::span<const AlertSource> sources);

		// True when no dataset says anything: nothing is extended anywhere.
		[[nodiscard]] bool Empty() const { return entries.empty(); }
		// Metres; zero where no dataset says.
		[[nodiscard]] double At(Position position) const;

	private:
		struct Entry
		{
			// The denominator of the scale of the dataset; zero when it is not known.
			int scale = 0;
			double metres = 0.0;
			double minLon = 0.0, minLat = 0.0, maxLon = 0.0, maxLat = 0.0;
			std::vector<planar::Point> exterior;
			std::vector<std::vector<planar::Point>> interiors;
		};
		std::vector<Entry> entries;
	};

	// A piece of flagged geometry with its box worked out.
	[[nodiscard]] AlertPart MakeAlertPart(Geometry geometry);

	// Adds a piece of flagged geometry to a source: to the candidate of its feature and alert,
	// made when there is none, and not twice when the same geometry is given again (a symbol,
	// its label and its light sector all draw the one geometry).
	void AddAlertGeometry(AlertSource& source, const std::string& featureId, const std::string& featureCode,
		const std::string& reference, std::optional<int> plan, std::optional<int> monitor, Geometry geometry);

	struct AlertDetectionOptions
	{
		// The ship is under way unless a route is being planned.
		AlertMode mode = AlertMode::RouteMonitor;
		// The mariner's choice of priority by alert id, where the catalogue offers one. Anything
		// not on offer is ignored.
		std::map<std::string, AlertPriority> priorities;
		// Viewing groups switched off. An optional highlight in one of them is not shown; the
		// alert is still raised.
		std::set<int> hiddenViewingGroups;
		// Where range and bearing are measured from; usually the ship.
		std::optional<Position> from;
		// Alerts raised by crossing an area's boundary, not by being in it: MSC.530(106) 11.4.4
		// asks for prohibited areas and areas with special conditions to be told when own ship
		// will pass close to their *boundary* (`ProhAre` in S-101). For these a surface counts by
		// its outline, both for meeting the area and for the highlight, so a ship well inside a
		// wide caution area is not alerted all the time it is there.
		std::set<std::string> boundaryAlerts;
		// Viewing groups of the alert instructions the mariner has deselected: the categories of
		// 11.4.4 are "user-selectable", and the portrayal names each category's group in its
		// `AlertReference` (`ProhAre,53017,53017` for a caution area). An alert in one of them
		// is not raised at all.
		std::set<int> excludedAlertGroups;
	};

	struct DetectedAlert
	{
		std::string sourceId;
		std::string sourceName;
		std::string featureId;
		std::string featureCode;
		// The alert id in the catalogue, e.g. `SafetyContour`.
		std::string reference;
		AlertPriority priority = AlertPriority::Caution;
		// The catalogue's text for the mariner.
		std::string message;
		std::string highlightStyle;
		// False when the mariner has switched this highlight off.
		bool highlighted = true;
		// Message to show in place of a highlight that is switched off.
		std::optional<std::string> highlightOffMessage;
		// What met the area - for a safety contour, only the unsafe edges, not the whole depth area.
		std::vector<Geometry> geometries;
		// The parts of `geometries` that lie inside the area: what a graphical highlight marks. A
		// surface gives a surface to fill and, as a curve, the stretches of its own boundary to
		// stroke (AreaClip.h).
		std::vector<Geometry> withinArea;
		// Nautical miles and degrees true from `from` to the nearest part; nothing without `from`.
		std::optional<double> range;
		std::optional<double> bearing;
	};

	// Everything flagged with an alert that the area (a closed ring) touches, most urgent first
	// and, within a priority, nearest first. One entry per feature and alert.
	[[nodiscard]] std::vector<DetectedAlert> DetectAlerts(std::span<const Position> area, std::span<const AlertSource> sources,
		const AlertDetectionOptions& options = {});

	// The most urgent priority among `alerts`; nothing when all is clear.
	[[nodiscard]] std::optional<AlertPriority> HighestAlertPriority(std::span<const DetectedAlert> alerts);
}
