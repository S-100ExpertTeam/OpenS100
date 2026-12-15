#pragma once
// What S-421 (IEC 63173-1, the route plan exchange format) says about a route beyond its
// waypoints: the route information, the schedules, the leg attributes and the manufacturer
// extensions. Kept with the S-421 names so that a route read from a file and written back loses
// nothing.
//
// Ported from opens100-web packages/core/src/route/s421-model.ts. A field a file may leave out
// is an optional; a list a file may leave out is an empty list.
#include "../LatLonUtility/Geodesy.h"

#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace s100::route
{
	using Position = s100::geodesy::Position;

	// A moment of a schedule, UTC, to the millisecond.
	using TimePoint = std::chrono::sys_time<std::chrono::milliseconds>;

	struct S421RouteExtension
	{
		std::string routeExtensionsManufacturerId;
		std::optional<std::string> routeExtensionsName;
		std::optional<std::string> routeExtensionsVersion;
		std::vector<std::string> routeExtensionsContent;

		friend bool operator==(const S421RouteExtension&, const S421RouteExtension&) = default;
	};

	struct S421ScheduleElement
	{
		std::optional<std::string> id;
		std::optional<int> routeWaypointID;
		std::optional<double> routeScheduleElementPlanSOG;   // knots
		std::optional<TimePoint> routeScheduleElementETD;
		std::optional<TimePoint> routeScheduleElementETA;
		// Minutes either side of the ETD/ETA.
		std::optional<double> routeScheduleElementETDWindowBefore;
		std::optional<double> routeScheduleElementETDWindowAfter;
		std::optional<double> routeScheduleElementETAWindowBefore;
		std::optional<double> routeScheduleElementETAWindowAfter;
		std::optional<std::string> routeScheduleElementNote;
		std::vector<S421RouteExtension> routeScheduleElementExtensions;

		friend bool operator==(const S421ScheduleElement&, const S421ScheduleElement&) = default;
	};

	struct S421WaypointLeg
	{
		std::optional<std::string> id;
		std::optional<double> routeWaypointLegAirDraftMax;
		std::optional<double> routeWaypointLegBeamMax;
		std::optional<double> routeWaypointLegDraft;
		std::optional<double> routeWaypointLegDraftAft;
		std::optional<double> routeWaypointLegDraftForward;
		std::optional<double> routeWaypointLegDraftMax;
		std::optional<double> routeWaypointLegDynamicUKC;
		std::optional<std::string> routeWaypointLegGeometryType;   // "loxodrome" or "orthodrome"
		std::optional<std::string> routeWaypointLegIssue;
		std::optional<double> routeWaypointLegLengthMax;
		std::optional<std::string> routeWaypointLegNote;
		// The cross-track distance limits and the check limits, in whole metres.
		std::optional<double> routeWaypointLegPortCL;
		std::optional<double> routeWaypointLegPortXTDL;
		std::optional<double> routeWaypointLegSafetyContour;
		std::optional<double> routeWaypointLegSafetyDepth;
		std::optional<double> routeWaypointLegSafetyMargin;
		std::optional<double> routeWaypointLegSOGMax;
		std::optional<double> routeWaypointLegSOGMin;
		std::optional<double> routeWaypointLegStarboardCL;
		std::optional<double> routeWaypointLegStarboardXTDL;
		std::optional<double> routeWaypointLegStaticUKC;
		std::optional<double> routeWaypointLegSTWMax;
		std::optional<double> routeWaypointLegSTWMin;
		std::vector<S421RouteExtension> routeWaypointLegExtensions;

		friend bool operator==(const S421WaypointLeg&, const S421WaypointLeg&) = default;
	};

	struct S421RouteInfo
	{
		std::optional<std::string> id;
		std::optional<std::string> routeInfoName;
		std::optional<std::string> routeInfoAuthor;
		std::optional<TimePoint> routeInfoEditionTime;
		std::optional<std::string> routeInfoDescription;
		std::optional<std::string> routeInfoStatus;        // a name or a code, as the file has it
		std::optional<bool> routeInfoMasterApproval;
		std::optional<TimePoint> routeInfoValidityStart;
		std::optional<TimePoint> routeInfoValidityEnd;
		std::optional<std::string> routeInfoDeparturePortID1;
		std::optional<std::string> routeInfoDeparturePortID2;
		std::optional<std::string> routeInfoDeparturePortCall;
		std::optional<std::string> routeInfoArrivalPortID1;
		std::optional<std::string> routeInfoArrivalPortID2;
		std::optional<std::string> routeInfoArrivalPortCall;
		std::optional<std::string> routeInfoReferencePrevRoute;
		std::optional<std::string> routeInfoReferenceNextRoute;
		std::optional<std::string> routeInfoVesselType;    // a name or a code, as the file has it
		std::optional<std::string> routeInfoVesselName;
		std::optional<std::string> routeInfoVesselMMSI;
		std::optional<std::string> routeInfoVesselCallsign;
		std::optional<std::string> routeInfoVesselIMO;
		std::optional<std::string> routeInfoVesselVoyage;
		std::optional<double> routeInfoVesselHeight;
		std::optional<double> routeInfoVesselLength;
		std::optional<double> routeInfoVesselBeam;
		std::optional<double> routeInfoDraftMax;
		std::optional<double> routeInfoAirDraftMax;
		std::optional<double> routeInfoBeamMax;
		std::optional<double> routeInfoLengthMax;
		std::vector<S421RouteExtension> routeInfoExtensions;

		friend bool operator==(const S421RouteInfo&, const S421RouteInfo&) = default;
	};

	struct S421RouteSchedule
	{
		std::vector<S421RouteExtension> routeSchedulesExtensions;
		std::optional<int> routeScheduleID;
		std::optional<std::string> routeScheduleName;
		std::vector<S421RouteExtension> routeScheduleExtensions;
		std::vector<S421RouteExtension> routeScheduleManualExtensions;
		std::vector<S421RouteExtension> routeScheduleCalculatedExtensions;
		std::vector<S421RouteExtension> routeScheduleRecommendedExtensions;

		friend bool operator==(const S421RouteSchedule&, const S421RouteSchedule&) = default;
	};

	// S-100 Part 10b dataset identification, as the GML dataset header carries it.
	struct S421DatasetIdentification
	{
		std::string encodingSpecification = "S-100 Part 10b";
		std::string encodingSpecificationEdition = "1.0";
		std::string productIdentifier;
		std::string productEdition;
		std::string applicationProfile;
		std::string datasetFileIdentifier;
		std::string datasetTitle;
		std::string datasetReferenceDate;          // ISO 8601 date
		std::string datasetLanguage = "eng";       // ISO 639-2
		std::optional<std::string> datasetAbstract;
		std::string datasetTopicCategory;          // MD_TopicCategoryCode
		std::string datasetPurpose = "base";       // "base" or "update"
		int updateNumber = 0;                      // 0 for a base dataset

		friend bool operator==(const S421DatasetIdentification&, const S421DatasetIdentification&) = default;
	};

	struct S421Envelope
	{
		Position lowerCorner;
		Position upperCorner;

		friend bool operator==(const S421Envelope&, const S421Envelope&) = default;
	};

	struct S421BoundingShape
	{
		std::optional<S421Envelope> envelope;
		std::optional<std::string> nilReason;

		friend bool operator==(const S421BoundingShape&, const S421BoundingShape&) = default;
	};

	struct S421RouteMetadata
	{
		std::optional<std::string> datasetId;
		std::optional<S421DatasetIdentification> dataSetIdentificationInformation;
		std::optional<S421BoundingShape> boundedBy;
		std::optional<std::string> routeFormatVersion;
		std::optional<int> routeEditionNo;
		std::vector<S421RouteExtension> routeExtensions;
		std::vector<S421RouteExtension> routeWaypointsExtensions;
		std::optional<S421RouteInfo> routeInfo;
		std::optional<S421RouteSchedule> routeSchedule;
		std::vector<S421RouteExtension> routeActionPointsExtensions;

		friend bool operator==(const S421RouteMetadata&, const S421RouteMetadata&) = default;
	};
}
