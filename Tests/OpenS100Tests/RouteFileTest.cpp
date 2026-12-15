// Route plans to and from files: S-421 2.0 and 1.0 (S421Reader, S421Writer), RTZ 1.0 and 1.2
// (RtzReader, RtzWriter) and the detection and dispatch over them (RouteFile).
//
// The cases are those of web-ecdis frontend/src/domain/route/{S421Converter,S421V1Parser,
// S421V1Writer,RtzConverter,RouteImport}.test.ts, with read -> write -> read round trips for each
// format. The cases named *Inline* run on fixtures in this file. The others read the sample files
// those tests read, docs/standards of the web-ecdis checkout: taken from OPENS100_ROUTE_SAMPLES,
// default ../bluemap-github/web-ecdis/docs/standards beside this checkout, and skipped when the
// file is not there.
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "Route/RouteFile.h"
#include "Route/RtzReader.h"
#include "Route/RtzWriter.h"
#include "Route/S421Reader.h"
#include "Route/S421Writer.h"
#include "TestPaths.h"

using namespace s100::route;

namespace
{
	constexpr const char* kRtzSample = "rtz/RTZ1.2AllOptionalElementsAndAttributes.rtz";
	constexpr const char* kS421Full = "S421/2026-06-24/RTE-TEST-GFULL_20260624.gml";
	constexpr const char* kS421Basic = "S421/2026-06-24/RTE-TEST-GBASIC_20260624.gml";
	constexpr const char* kS421V1Full = "S421/RTE-TEST-GFULL.s421.gml";
	constexpr const char* kS421V1Secom = "S421/ms1-2_senario_s421-file.gml";

	// An RTZ 1.0 route that leans on its default waypoint.
	constexpr std::string_view kRtzV1_0Inline = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<route xmlns="http://www.cirm.org/RTZ/1/0" version="1.0">
  <routeInfo routeName="Legacy RTZ Route" routeAuthor="Bridge Team" />
  <waypoints>
    <defaultWaypoint radius="0.4">
      <leg starboardXTD="0.3" portsideXTD="0.2" speedMax="13.5" geometryType="Loxodrome" />
    </defaultWaypoint>
    <waypoint id="wp-1" name="Start">
      <position lat="35.1" lon="129.1" />
    </waypoint>
    <waypoint id="wp-2" name="Finish">
      <position lat="35.6" lon="129.8" />
      <leg speedMax="14.2" starboardXTD="0.6" portsideXTD="0.5" />
    </waypoint>
  </waypoints>
</route>)xml";

	// An RTZ 1.2 route with something of everything the reader keeps: attributes the route model
	// has no field for, a default waypoint, two schedules and extensions at every level.
	constexpr std::string_view kRtzV1_2Inline = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<!-- A route of four waypoints. -->
<route xmlns="http://www.cirm.org/RTZ/1/2" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" version="1.2">
  <routeInfo routeName="Inline RTZ route" routeAuthor="Test Author" validityPeriodStart="2026-03-01T03:15:00Z"
    validityPeriodStop="2026-03-04T10:15:00+09:00" vesselName="MV Test &amp; Co">
    <extensions>
      <extension name="routeInfoEx" manufacturer="ACME" version="1.0.0">
        <routeChanges>
          <historyItem author="AB" reason="creation" />
        </routeChanges>
      </extension>
    </extensions>
  </routeInfo>
  <waypoints>
    <defaultWaypoint radius="0.6">
      <leg starboardXTD="0.2" portsideXTD="0.1" geometryType="Orthodrome" speedMax="18" safetyContour="30" legInfo="Default leg info">
        <extensions>
          <extension name="legExtension" manufacturer="ACME" version="1.2.3">
            <proprietary att="abc" />
          </extension>
        </extensions>
      </leg>
    </defaultWaypoint>
    <waypoint id="11" revision="0" name="Terminal">
      <position lat="36.4846" lon="140.6296666667" />
      <extensions>
        <extension name="WPExt" manufacturer="ACME" version="1.0.0" value="ForThisWP" />
      </extensions>
    </waypoint>
    <waypoint id="2" name="Pilots" revision="3" radius="0.3">
      <position lat="36.4667" lon="140.6500833333" />
      <leg geometryType="Loxodrome" />
    </waypoint>
    <waypoint id="43" revision="0" name="WP 3">
      <position lat="40.6783333333" lon="-137.585" />
      <leg starboardXTD="1" portsideXTD="1.1" speedMax="16" legInfo="Long ocean leg" draughtForward="6.3" />
    </waypoint>
    <waypoint id="5" revision="0" name="Arrival pilots">
      <position lat="33.6900166667" lon="-118.1806" />
    </waypoint>
    <extensions>
      <extension name="WPCollectionExt" manufacturer="ACME" version="1.0.0" value="Collection" />
    </extensions>
  </waypoints>
  <schedules>
    <schedule id="42" name="Manual plan">
      <manual>
        <scheduleElement waypointId="11" etd="2026-03-01T00:00:00Z" />
        <scheduleElement waypointId="2" speed="20.0" />
        <scheduleElement waypointId="43" speed="14.5" windSpeed="27.5" etaWindowBefore="PT1M30S" />
        <scheduleElement waypointId="5" eta="2026-03-09T21:38:42Z" stay="PT2H" etd="2026-03-09T23:38:42Z" Note="Wait two hours" />
      </manual>
      <calculated>
        <scheduleElement waypointId="2" eta="2026-03-01T00:04:22Z" />
      </calculated>
      <extensions>
        <extension name="ScheduleExtension" manufacturer="ACME" version="6.6.6" waypointId="-1" />
      </extensions>
    </schedule>
    <schedule id="996" name="Optimised">
      <calculated>
        <scheduleElement waypointId="2" eta="2026-03-01T00:04:22Z" etdWindowBefore="PT9H30M11S" fuel="2567" />
      </calculated>
    </schedule>
  </schedules>
  <extensions>
    <extension name="ActivePath" manufacturer="ACME" version="1.0.0">
      <path xmlns="">
        <wp_ids>
          <wp_id value="1" />
          <wp_id value="2" />
        </wp_ids>
      </path>
    </extension>
  </extensions>
</route>)xml";

	// An S-421 2.0 dataset: three waypoints, two legs, a manual schedule, an action point and
	// extensions on the route and on a waypoint.
	constexpr std::string_view kS421V2Inline = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<Dataset xmlns:gml="http://www.opengis.net/gml/3.2" xmlns:xlink="http://www.w3.org/1999/xlink"
    xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" gml:id="S421.TST.INLIN.00001"
    xmlns:S100="http://www.iho.int/s100gml/5.0" xmlns:S421="http://www.iec.ch/S421/2.0"
    xsi:schemaLocation="http://www.iec.ch/S421/2.0 ./S-421_schema_2.0.0-20260624.xsd"
    xmlns="http://www.iec.ch/S421/2.0">
    <gml:boundedBy>
        <gml:Envelope srsName="http://www.opengis.net/def/crs/EPSG/0/4326">
            <gml:lowerCorner>34.5 128.5</gml:lowerCorner>
            <gml:upperCorner>35.5 129.9</gml:upperCorner>
        </gml:Envelope>
    </gml:boundedBy>
    <S100:DatasetIdentificationInformation>
        <S100:encodingSpecification>S-100 Part 10b</S100:encodingSpecification>
        <S100:encodingSpecificationEdition>1.0</S100:encodingSpecificationEdition>
        <S100:productIdentifier>S-421</S100:productIdentifier>
        <S100:productEdition>2.0.0</S100:productEdition>
        <S100:applicationProfile>test</S100:applicationProfile>
        <S100:datasetFileIdentifier>S421.TST.INLIN.00001</S100:datasetFileIdentifier>
        <S100:datasetTitle>Inline test route</S100:datasetTitle>
        <S100:datasetReferenceDate>2026-06-17</S100:datasetReferenceDate>
        <S100:datasetLanguage>eng</S100:datasetLanguage>
        <S100:datasetTopicCategory>transportation</S100:datasetTopicCategory>
        <S100:datasetPurpose>base</S100:datasetPurpose>
        <S100:updateNumber>0</S100:updateNumber>
    </S100:DatasetIdentificationInformation>
    <members>
        <!-- The route and what hangs from it. -->
        <Route gml:id="RTE">
            <routeFormatVersion>2.0</routeFormatVersion>
            <routeID>0b6f2f3e-6f0a-4f43-9d55-0c1d5a3f7b21</routeID>
            <routeEditionNo>3</routeEditionNo>
            <routeExtensions>
                <routeExtensionsManufacturerId>acme</routeExtensionsManufacturerId>
                <routeExtensionsName>Route note</routeExtensionsName>
                <routeExtensionsVersion>1.0</routeExtensionsVersion>
                <routeExtensionsContent>First line</routeExtensionsContent>
                <routeExtensionsContent>Second line</routeExtensionsContent>
            </routeExtensions>
            <routeInfo xlink:href="#RTE.INFO" xlink:title="routeInfoComposition" />
            <routeSchedules xlink:href="#RTE.SCHEDS" xlink:title="routeSchedulesComposition" />
            <routeWaypoints xlink:href="#RTE.WPTS" xlink:title="routeWaypointsComposition" />
            <routeActionPoints xlink:href="#RTE.APTS" xlink:title="routeActionPointsComposition" />
        </Route>
        <RouteInfo gml:id="RTE.INFO">
            <routeInfoName>Busan approach</routeInfoName>
            <routeInfoAuthor>Test Author</routeInfoAuthor>
            <routeInfoEditionTime>2026-05-24T01:02:03Z</routeInfoEditionTime>
            <routeInfoDescription>Fairway &amp; berth</routeInfoDescription>
            <routeInfoStatus code="2">Planned</routeInfoStatus>
            <routeInfoMasterApproval>true</routeInfoMasterApproval>
            <routeInfoDeparturePortID1>KRPUS</routeInfoDeparturePortID1>
            <routeInfoVesselType code="76">Cargo ship,
                container ship</routeInfoVesselType>
            <routeInfoVesselName>MV Test</routeInfoVesselName>
            <routeInfoVesselMMSI>440123456</routeInfoVesselMMSI>
            <routeInfoDraftMax>7.5</routeInfoDraftMax>
            <routeInfoCollection xlink:href="#RTE" xlink:title="routeInfoComposition" />
        </RouteInfo>
        <RouteSchedules gml:id="RTE.SCHEDS">
            <routeSchedule xlink:title="routeScheduleComposition" xlink:href="#RTE.SCHED.1" />
            <routeSchedulesCollection xlink:title="routeSchedulesComposition" xlink:href="#RTE" />
        </RouteSchedules>
        <RouteSchedule gml:id="RTE.SCHED.1">
            <routeScheduleID>1</routeScheduleID>
            <routeScheduleName>Plan A </routeScheduleName>
            <routeScheduleCollection xlink:href="#RTE.SCHEDS" xlink:title="routeScheduleComposition" />
            <routeScheduleManual xlink:title="routeScheduleManualComposition" xlink:href="#RTE.SCHED.1.MAN" />
        </RouteSchedule>
        <RouteScheduleManual gml:id="RTE.SCHED.1.MAN">
            <routeScheduleManualCollection xlink:href="#RTE.SCHED.1" xlink:title="routeScheduleManualComposition" />
            <routeScheduleElementManual xlink:title="routeScheduleElementManualComposition" xlink:href="#RTE.SCHED.1.MAN.ELEMENT.1" />
            <routeScheduleElementManual xlink:title="routeScheduleElementManualComposition" xlink:href="#RTE.SCHED.1.MAN.ELEMENT.2" />
            <routeScheduleElementManual xlink:title="routeScheduleElementManualComposition" xlink:href="#RTE.SCHED.1.MAN.ELEMENT.3" />
        </RouteScheduleManual>
        <RouteScheduleElement gml:id="RTE.SCHED.1.MAN.ELEMENT.1">
            <routeWaypointID>1</routeWaypointID>
            <routeScheduleElementETD>2026-06-17T15:00:00Z</routeScheduleElementETD>
            <routeScheduleElementETDWindowBefore>60</routeScheduleElementETDWindowBefore>
            <routeScheduleElementETDWindowAfter>30</routeScheduleElementETDWindowAfter>
            <routeScheduleElementManualCollection xlink:href="#RTE.SCHED.1.MAN" xlink:title="routeScheduleElementManualComposition" />
            <targetWaypoint xlink:href="#RTE.WPT.1" xlink:title="routeWaypointSchedule" />
        </RouteScheduleElement>
        <RouteScheduleElement gml:id="RTE.SCHED.1.MAN.ELEMENT.2">
            <routeWaypointID>2</routeWaypointID>
            <routeScheduleElementPlanSOG>12.5</routeScheduleElementPlanSOG>
            <routeScheduleElementETD>2026-06-17T18:00:00Z</routeScheduleElementETD>
            <routeScheduleElementETA>2026-06-17T18:00:00Z</routeScheduleElementETA>
            <routeScheduleElementManualCollection xlink:href="#RTE.SCHED.1.MAN" xlink:title="routeScheduleElementManualComposition" />
            <targetWaypoint xlink:href="#RTE.WPT.2" xlink:title="routeWaypointSchedule" />
        </RouteScheduleElement>
        <RouteScheduleElement gml:id="RTE.SCHED.1.MAN.ELEMENT.3">
            <routeWaypointID>3</routeWaypointID>
            <routeScheduleElementPlanSOG>10</routeScheduleElementPlanSOG>
            <routeScheduleElementETA>2026-06-18T06:30:00+09:00</routeScheduleElementETA>
            <routeScheduleElementNote>Arrive at slack water</routeScheduleElementNote>
            <routeScheduleElementManualCollection xlink:href="#RTE.SCHED.1.MAN" xlink:title="routeScheduleElementManualComposition" />
            <targetWaypoint xlink:href="#RTE.WPT.3" xlink:title="routeWaypointSchedule" />
        </RouteScheduleElement>
        <RouteWaypoints gml:id="RTE.WPTS">
            <routeWaypointsCollection xlink:href="#RTE" xlink:title="routeWaypointsComposition" />
            <routeWaypoint xlink:href="#RTE.WPT.1" xlink:title="routeWaypointComposition" />
            <routeWaypoint xlink:href="#RTE.WPT.2" xlink:title="routeWaypointComposition" />
            <routeWaypoint xlink:href="#RTE.WPT.3" xlink:title="routeWaypointComposition" />
        </RouteWaypoints>
        <RouteWaypoint gml:id="RTE.WPT.1">
            <routeWaypointID>1</routeWaypointID>
            <routeWaypointName>Pilot station</routeWaypointName>
            <routeWaypointFixed>true</routeWaypointFixed>
            <routeWaypointExtensions>
                <routeExtensionsManufacturerId>acme</routeExtensionsManufacturerId>
                <routeExtensionsName>wp1</routeExtensionsName>
                <routeExtensionsVersion>1.0</routeExtensionsVersion>
                <routeExtensionsContent>First waypoint</routeExtensionsContent>
            </routeWaypointExtensions>
            <scheduleOf xlink:href="#RTE.SCHED.1.MAN.ELEMENT.1" xlink:title="routeWaypointSchedule" />
            <routeWaypointCollection xlink:href="#RTE.WPTS" xlink:title="routeWaypointComposition" />
            <geometry>
                <S100:pointProperty>
                    <S100:Point gml:id="RTE.WPT.1.PT">
                        <gml:pos srsName="http://www.opengis.net/def/crs/EPSG/0/4326">35.0 129.0</gml:pos>
                    </S100:Point>
                </S100:pointProperty>
            </geometry>
        </RouteWaypoint>
        <RouteWaypoint gml:id="RTE.WPT.2">
            <routeWaypointID>2</routeWaypointID>
            <routeWaypointName>Turn</routeWaypointName>
            <routeWaypointExternalReferenceID>urn:test:wp2</routeWaypointExternalReferenceID>
            <routeWaypointTurnRadius>0.8</routeWaypointTurnRadius>
            <scheduleOf xlink:href="#RTE.SCHED.1.MAN.ELEMENT.2" xlink:title="routeWaypointSchedule" />
            <routeWaypointCollection xlink:href="#RTE.WPTS" xlink:title="routeWaypointComposition" />
            <routeWaypointLeg xlink:title="routeWaypointLegComposition" xlink:href="#RTE.WPT.LEG.1" />
            <geometry>
                <S100:pointProperty>
                    <S100:Point gml:id="RTE.WPT.2.PT">
                        <gml:pos srsName="http://www.opengis.net/def/crs/EPSG/0/4326">35.2512345 129.4</gml:pos>
                    </S100:Point>
                </S100:pointProperty>
            </geometry>
        </RouteWaypoint>
        <RouteWaypoint gml:id="RTE.WPT.3">
            <routeWaypointID>3</routeWaypointID>
            <routeWaypointName>Berth</routeWaypointName>
            <scheduleOf xlink:href="#RTE.SCHED.1.MAN.ELEMENT.3" xlink:title="routeWaypointSchedule" />
            <routeWaypointCollection xlink:href="#RTE.WPTS" xlink:title="routeWaypointComposition" />
            <routeWaypointLeg xlink:title="routeWaypointLegComposition" xlink:href="#RTE.WPT.LEG.2" />
            <geometry>
                <S100:pointProperty>
                    <S100:Point gml:id="RTE.WPT.3.PT">
                        <gml:pos srsName="http://www.opengis.net/def/crs/EPSG/0/4326">35.5 129.9</gml:pos>
                    </S100:Point>
                </S100:pointProperty>
            </geometry>
        </RouteWaypoint>
        <RouteWaypointLeg gml:id="RTE.WPT.LEG.1">
            <routeWaypointLegStarboardXTDL>926</routeWaypointLegStarboardXTDL>
            <routeWaypointLegPortXTDL>463</routeWaypointLegPortXTDL>
            <routeWaypointLegGeometryType>loxodrome</routeWaypointLegGeometryType>
            <routeWaypointLegSOGMin>5</routeWaypointLegSOGMin>
            <routeWaypointLegSOGMax>12.5</routeWaypointLegSOGMax>
            <routeWaypointLegDraft>7.2</routeWaypointLegDraft>
            <routeWaypointLegNote>Mind the ferry</routeWaypointLegNote>
            <routeWaypointLegCollection xlink:href="#RTE.WPT.2" xlink:title="routeWaypointLegComposition" />
        </RouteWaypointLeg>
        <RouteWaypointLeg gml:id="RTE.WPT.LEG.2">
            <routeWaypointLegStarboardXTDL>185</routeWaypointLegStarboardXTDL>
            <routeWaypointLegPortXTDL>185</routeWaypointLegPortXTDL>
            <routeWaypointLegGeometryType>orthodrome</routeWaypointLegGeometryType>
            <routeWaypointLegSOGMax>10</routeWaypointLegSOGMax>
            <routeWaypointLegCollection xlink:href="#RTE.WPT.3" xlink:title="routeWaypointLegComposition" />
        </RouteWaypointLeg>
        <RouteActionPoints gml:id="RTE.APTS">
            <routeActionPointsCollection xlink:title="routeActionPointsComposition" xlink:href="#RTE" />
            <routeActionPoint xlink:title="routeActionPointComposition" xlink:href="#RTE.APT.1" />
        </RouteActionPoints>
        <RouteActionPoint gml:id="RTE.APT.1">
            <routeActionPointID>1</routeActionPointID>
            <routeActionPointName>VTS report</routeActionPointName>
            <routeActionPointDistance>2.5</routeActionPointDistance>
            <routeActionPointRequiredAction code="2">Report</routeActionPointRequiredAction>
            <routeActionPointRequiredActionDescription>Call Busan VTS</routeActionPointRequiredActionDescription>
            <routeActionPointCollection xlink:href="#RTE.APTS" xlink:title="routeActionPointComposition" />
            <geometry>
                <S100:pointProperty>
                    <S100:Point gml:id="RTE.APT.1.PT">
                        <gml:pos>35.2 129.3</gml:pos>
                    </S100:Point>
                </S100:pointProperty>
            </geometry>
        </RouteActionPoint>
    </members>
</Dataset>)xml";

	// An S-421 1.0 dataset the way its producers write it: features wrapped one by one and out
	// of order, positions as longitude latitude, enumerations as codes, schedule elements that
	// refer back to their schedule and nothing forward, no reference from a waypoint to its leg.
	constexpr std::string_view kS421V1Inline = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<S421:Dataset schemaLocation="http://www.iho.int/S421/gml/cs0/1.0 ../schemas/S421/FMT/1.0.0/20210319/S421.xsd" xmlns:S421="http://www.iho.int/S421/gml/cs0/1.0" xmlns:xlink="http://www.w3.org/1999/xlink" xmlns:S100="http://www.iho.int/s100gml/1.0" xmlns:gml="http://www.opengis.net/gml/3.2" gml:id="uuid-1">
  <gml:boundedBy>
    <gml:Envelope>
      <gml:lowerCorner>126.9 34.3</gml:lowerCorner>
      <gml:upperCorner>127.2 34.6</gml:upperCorner>
    </gml:Envelope>
  </gml:boundedBy>
  <member>
    <S421:Route gml:id="RTE">
      <routeFormatVersion>1.0</routeFormatVersion>
      <routeID>TST.001</routeID>
      <routeEditionNo>2</routeEditionNo>
      <routeInfo xlink:href="#RTE.INFO" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeInfo" />
      <routeWaypoints xlink:href="#RTE.WPTS" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeWaypoints" />
      <routeSchedules xlink:href="#RTE.SCHEDS" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeSchedules" />
      <routeExtensions gml:id="RTE.EXT.1" routeExtensionsManufacturerId="ACME" routeExtensionsName="objects" routeExtensionsVersion="1">
        <routeExtensionsNote>object id="17"</routeExtensionsNote>
        <routeExtensionsNote>object id="5"</routeExtensionsNote>
      </routeExtensions>
    </S421:Route>
  </member>
  <imember>
    <S421:RouteInfo gml:id="RTE.INFO">
      <routeInfoName>LEGACY_ROUTE</routeInfoName>
      <routeInfoAuthor>abc</routeInfoAuthor>
      <routeInfoEditionTime>2026-08-13T07:06:21</routeInfoEditionTime>
      <routeInfoStatus>2</routeInfoStatus>
      <routeInfoDeparturePortcall>ABCD</routeInfoDeparturePortcall>
      <routeInfoVesselType>1</routeInfoVesselType>
      <routeInfoVesselMMSI>440123456</routeInfoVesselMMSI>
    </S421:RouteInfo>
  </imember>
  <member>
    <S421:RouteWaypoints gml:id="RTE.WPTS">
      <routeWaypointsCollection xlink:href="RTE" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeWaypointsCollection" />
      <routeWaypoint xlink:href="RTE.WPT.1" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeWaypoint" />
      <routeWaypoint xlink:href="RTE.WPT.2" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeWaypoint" />
      <routeWaypoint xlink:href="RTE.WPT.3" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeWaypoint" />
    </S421:RouteWaypoints>
  </member>
  <member>
    <S421:RouteWaypoint gml:id="RTE.WPT.3">
      <geometry>
        <S100:pointProperty>
          <S100:Point gml:id="RTE.WPT.3.PT">
            <gml:pos>127.17 34.3</gml:pos>
          </S100:Point>
        </S100:pointProperty>
      </geometry>
      <routeWaypointID>3</routeWaypointID>
      <routeWaypointName>WP3</routeWaypointName>
      <routeWaypointCollection xlink:href="#RTE.WPTS" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeWaypointCollection" />
    </S421:RouteWaypoint>
  </member>
  <member>
    <S421:RouteWaypoint gml:id="RTE.WPT.1">
      <geometry>
        <S100:pointProperty>
          <S100:Point gml:id="RTE.WPT.1.PT">
            <gml:pos>126.98 34.55</gml:pos>
          </S100:Point>
        </S100:pointProperty>
      </geometry>
      <routeWaypointID>1</routeWaypointID>
      <routeWaypointName>WP1</routeWaypointName>
      <routeWaypointFixed>1</routeWaypointFixed>
      <routeWaypointCollection xlink:href="#RTE.WPTS" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeWaypointCollection" />
    </S421:RouteWaypoint>
  </member>
  <member>
    <S421:RouteWaypoint gml:id="RTE.WPT.2">
      <geometry>
        <S100:pointProperty>
          <S100:Point gml:id="RTE.WPT.2.PT">
            <gml:pos>126.92 34.48</gml:pos>
          </S100:Point>
        </S100:pointProperty>
      </geometry>
      <routeWaypointID>2</routeWaypointID>
      <routeWaypointName>WP2</routeWaypointName>
      <routeWaypointTurnRadius>0.5</routeWaypointTurnRadius>
      <routeWaypointCollection xlink:href="#RTE.WPTS" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeWaypointCollection" />
    </S421:RouteWaypoint>
  </member>
  <member>
    <S421:RouteWaypointLeg gml:id="RTE.WPT.LEG.2">
      <geometry>
        <S100:curveProperty>
          <S100:Curve gml:id="RTE.WPT.LEG.2.CV">
            <gml:segments>
              <gml:LineStringSegment>
                <gml:pos>126.92 34.48</gml:pos>
                <gml:pos>127.17 34.3</gml:pos>
              </gml:LineStringSegment>
            </gml:segments>
          </S100:Curve>
        </S100:curveProperty>
      </geometry>
      <routeWaypointLegSOGMax>15</routeWaypointLegSOGMax>
      <routeWaypointLegGeometryType>2</routeWaypointLegGeometryType>
      <routeWaypointLegCollection xlink:href="#RTE.WPT.2" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeWaypointLegCollection" />
    </S421:RouteWaypointLeg>
  </member>
  <member>
    <S421:RouteWaypointLeg gml:id="RTE.WPT.LEG.1">
      <routeWaypointLegStarboardXTDL>250</routeWaypointLegStarboardXTDL>
      <routeWaypointLegPortXTDL>500</routeWaypointLegPortXTDL>
      <routeWaypointLegSOGMax>20</routeWaypointLegSOGMax>
      <routeWaypointLegGeometryType>1</routeWaypointLegGeometryType>
      <routeWaypointLegNote>Narrow</routeWaypointLegNote>
      <routeWaypointLegCollection xlink:href="#RTE.WPT.1" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeWaypointLegCollection" />
    </S421:RouteWaypointLeg>
  </member>
  <member>
    <S421:RouteActionPoint gml:id="RTE.APT.2">
      <geometry>
        <S100:curveProperty>
          <S100:Curve gml:id="RTE.APT.2.CV">
            <gml:segments>
              <gml:LineStringSegment>
                <gml:pos>127.01 34.41</gml:pos>
                <gml:pos>127.05 34.39</gml:pos>
              </gml:LineStringSegment>
            </gml:segments>
          </S100:Curve>
        </S100:curveProperty>
      </geometry>
      <routeActionPointID>2</routeActionPointID>
      <routeActionPointName>VTS</routeActionPointName>
      <routeActionPointRequiredAction>2</routeActionPointRequiredAction>
      <routeActionPointRequiredActionDescription>Report to VTS</routeActionPointRequiredActionDescription>
    </S421:RouteActionPoint>
  </member>
  <member>
    <S421:RouteActionPoint gml:id="RTE.APT.1">
      <geometry>
        <S100:pointProperty>
          <S100:Point gml:id="RTE.APT.1.PT">
            <gml:pos>126.95 34.5</gml:pos>
          </S100:Point>
        </S100:pointProperty>
      </geometry>
      <routeActionPointID>1</routeActionPointID>
      <routeActionPointName>Radio</routeActionPointName>
      <routeActionPointRadius>1.5</routeActionPointRadius>
      <routeActionPointTimeToAct>8</routeActionPointTimeToAct>
      <routeActionPointRequiredAction>1</routeActionPointRequiredAction>
      <routeActionPointRequiredActionDescription>Change radio channel</routeActionPointRequiredActionDescription>
      <routeActionPointExtensions gml:id="RTE.APT.1.EXT.1" routeExtensionsManufacturerId="AAA" routeExtensionsName="Test" routeExtensionsVersion="1">
        <routeExtensionsNote>check actionpoint</routeExtensionsNote>
      </routeActionPointExtensions>
    </S421:RouteActionPoint>
  </member>
  <imember>
    <S421:RouteSchedules gml:id="RTE.SCHEDS">
      <routeSchedule xlink:href="#RTE.SCHED.1" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeSchedule" />
    </S421:RouteSchedules>
  </imember>
  <imember>
    <S421:RouteSchedule gml:id="RTE.SCHED.1">
      <routeScheduleID>1</routeScheduleID>
      <routeScheduleManual xlink:href="#RTE.SCHED.1.MAN" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeScheduleManual" />
    </S421:RouteSchedule>
  </imember>
  <imember>
    <S421:RouteScheduleManual gml:id="RTE.SCHED.1.MAN">
      <routeScheduleCollection xlink:href="#RTE.SCHED.1" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeScheduleCollection" />
    </S421:RouteScheduleManual>
  </imember>
  <imember>
    <S421:RouteScheduleElement gml:id="RTE.SCHED.1.MAN.ELEMENT.1">
      <routeWaypointId>1</routeWaypointId>
      <routeScheduleElementETD>2026-08-16T10:00:00Z</routeScheduleElementETD>
      <routeScheduleElementManualCollection xlink:href="#RTE.SCHED.1.MAN" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeScheduleElementManualCollection" />
    </S421:RouteScheduleElement>
  </imember>
  <imember>
    <S421:RouteScheduleElement gml:id="RTE.SCHED.1.MAN.ELEMENT.2">
      <routeWaypointId>3</routeWaypointId>
      <routeScheduleElementPlanSOG>15</routeScheduleElementPlanSOG>
      <routeScheduleElementETA>2026-08-16T16:00:03Z</routeScheduleElementETA>
      <routeScheduleElementManualCollection xlink:href="#RTE.SCHED.1.MAN" xlink:arcrole="http://www.iho.int/S-421/gml/1.0/roles/routeScheduleElementManualCollection" />
    </S421:RouteScheduleElement>
  </imember>
</S421:Dataset>)xml";

	std::filesystem::path samplesRoot()
	{
#ifdef _MSC_VER
		char* value = nullptr;
		size_t length = 0;
		if (_dupenv_s(&value, &length, "OPENS100_ROUTE_SAMPLES") == 0 && value != nullptr)
		{
			std::filesystem::path root(value);
			free(value);
			return root;
		}
#else
		if (const char* value = std::getenv("OPENS100_ROUTE_SAMPLES"))
		{
			return std::filesystem::path(value);
		}
#endif
		return testpaths::repoRoot().parent_path() / "bluemap-github" / "web-ecdis" / "docs" / "standards";
	}

	std::optional<std::string> readSample(const char* relativePath)
	{
		std::string error;
		return exchange::ReadTextFile(samplesRoot() / relativePath, error);
	}

// The text of a sample file as `name`; the test is skipped when the file is not there.
#define LOAD_SAMPLE_OR_SKIP(name, relativePath) \
	const std::optional<std::string> name##Text = readSample(relativePath); \
	if (!name##Text) \
	{ \
		GTEST_SKIP() << "Route sample not found: " << (samplesRoot() / relativePath).string(); \
	} \
	const std::string& name = *name##Text

	// The plan of a read that has to have worked; an empty plan, and a failure, when it has not.
	RoutePlan planOf(const RouteReadResult& result)
	{
		EXPECT_TRUE(result.plan.has_value()) << result.error;
		return result.plan.value_or(RoutePlan{});
	}

	TimePoint utc(int y, unsigned m, unsigned d, int hour = 0, int minute = 0, int second = 0)
	{
		using namespace std::chrono;
		return TimePoint{ sys_days{ year{ y } / month{ m } / day{ d } } } + hours{ hour } + minutes{ minute } + seconds{ second };
	}

	std::size_t countOf(std::string_view text, std::string_view part)
	{
		std::size_t count = 0;
		for (std::size_t at = text.find(part); at != std::string_view::npos; at = text.find(part, at + part.size()))
		{
			count++;
		}
		return count;
	}

	bool contains(std::string_view text, std::string_view part)
	{
		return text.find(part) != std::string_view::npos;
	}

	std::string replacedOnce(std::string text, std::string_view from, std::string_view to)
	{
		const std::size_t at = text.find(from);
		if (at != std::string::npos)
		{
			text.replace(at, from.size(), to);
		}
		return text;
	}

	std::vector<std::string> gmlIdsOf(std::string_view gml)
	{
		static constexpr std::string_view kOpen = "gml:id=\"";
		std::vector<std::string> ids;
		for (std::size_t at = gml.find(kOpen); at != std::string_view::npos; at = gml.find(kOpen, at + 1))
		{
			const std::size_t start = at + kOpen.size();
			ids.emplace_back(gml.substr(start, gml.find('"', start) - start));
		}
		return ids;
	}

	std::vector<std::optional<std::string>> namesOf(const Route& route)
	{
		std::vector<std::optional<std::string>> names;
		for (const Waypoint& waypoint : route)
		{
			names.push_back(waypoint.name);
		}
		return names;
	}

	// A leg's cross-track limits and SOGMax are filled in from the waypoint when it is written, so
	// they are left out of a comparison across a write.
	Route withoutSynthesizedLegFields(Route route)
	{
		for (Waypoint& waypoint : route)
		{
			if (waypoint.leg)
			{
				waypoint.leg->routeWaypointLegSOGMax.reset();
				waypoint.leg->routeWaypointLegPortXTDL.reset();
				waypoint.leg->routeWaypointLegStarboardXTDL.reset();
			}
		}
		return route;
	}

	// An action point's gml:id is written in the Annex D shape, whatever it was.
	std::vector<ActionPoint> withoutActionPointIds(std::vector<ActionPoint> actionPoints)
	{
		for (ActionPoint& actionPoint : actionPoints)
		{
			actionPoint.id.reset();
		}
		return actionPoints;
	}

	std::optional<std::string> attributeOf(const RtzAttributeMap& attributes, std::string_view name)
	{
		for (const auto& [key, value] : attributes)
		{
			if (key == name)
			{
				return value;
			}
		}
		return std::nullopt;
	}

	const double kMetresPerMile = 1852.0;
}

// ---------------------------------------------------------------------------------------------
// RouteFile: detection, dispatch and the shared helpers
// ---------------------------------------------------------------------------------------------

TEST(RouteFile, DetectsRtzAndS421RootElementsByContent)
{
	EXPECT_EQ(DetectRouteExchangeFormat(kRtzV1_2Inline).format, (RouteExchangeFormat{ RouteFileFormat::Rtz, "1.2" }));
	EXPECT_EQ(DetectRouteExchangeFormat(kRtzV1_0Inline).format, (RouteExchangeFormat{ RouteFileFormat::Rtz, "1.0" }));
	EXPECT_EQ(DetectRouteExchangeFormat(R"(<?xml version="1.0"?><Dataset xmlns="http://www.iec.ch/S421/2.0"/>)").format,
		(RouteExchangeFormat{ RouteFileFormat::S421, "2" }));
	EXPECT_EQ(DetectRouteExchangeFormat(R"(<?xml version="1.0"?><S421:Dataset xmlns:S421="http://www.iho.int/S421/gml/cs0/1.0"/>)").format,
		(RouteExchangeFormat{ RouteFileFormat::S421, "1" }));
	EXPECT_EQ(DetectRouteExchangeFormat(kS421V2Inline).format, (RouteExchangeFormat{ RouteFileFormat::S421, "2" }));
	EXPECT_EQ(DetectRouteExchangeFormat(kS421V1Inline).format, (RouteExchangeFormat{ RouteFileFormat::S421, "1" }));
	// The S421: prefix alone is edition 1, unless the namespace it stands for is the IEC one.
	EXPECT_EQ(DetectRouteExchangeFormat(R"(<S421:Dataset xmlns:S421="urn:x">)").format->version, "1");
	EXPECT_EQ(DetectRouteExchangeFormat(R"(<S421:Dataset xmlns:S421="http://www.iec.ch/S421/2.0">)").format->version, "2");
}

TEST(RouteFile, DetectionLooksPastThePrelude)
{
	const std::string xml = "\xEF\xBB\xBF  <?xml version=\"1.0\"?>\r\n<!-- a <route version=\"9\"> in a comment -->\n<!DOCTYPE route>\n<route version='1.0'>";
	const auto detected = DetectRouteExchangeFormat(xml);
	ASSERT_TRUE(detected) << detected.error;
	EXPECT_EQ(*detected.format, (RouteExchangeFormat{ RouteFileFormat::Rtz, "1.0" }));
	EXPECT_EQ(StripXmlPrelude(xml), "<route version='1.0'>");
}

TEST(RouteFile, DetectionSaysWhatIsWrong)
{
	EXPECT_EQ(DetectRouteExchangeFormat("<?xml version=\"1.0\"?><nonsense/>").error, "Unsupported route exchange root element: nonsense.");
	EXPECT_EQ(DetectRouteExchangeFormat("<route version=\"2.0\">").error, "Unsupported RTZ version. Expected route@version to be 1.0 or 1.2.");
	EXPECT_EQ(DetectRouteExchangeFormat("<route>").error, "Unsupported RTZ version. Expected route@version to be 1.0 or 1.2.");
	EXPECT_EQ(DetectRouteExchangeFormat("not xml at all").error, "Unsupported route exchange file: XML root element not found.");
	EXPECT_EQ(DetectRouteExchangeFormat("").error, "Unsupported route exchange file: XML root element not found.");
	EXPECT_FALSE(DetectRouteExchangeFormat("<!-- never closed <route version=\"1.2\">"));
}

TEST(RouteFile, FormatFromExtensionIsAHint)
{
	EXPECT_EQ(RouteFileFormatFromExtension("plan.rtz"), RouteFileFormat::Rtz);
	EXPECT_EQ(RouteFileFormatFromExtension("PLAN.RTZ"), RouteFileFormat::Rtz);
	EXPECT_EQ(RouteFileFormatFromExtension("dir/plan.gml"), RouteFileFormat::S421);
	EXPECT_EQ(RouteFileFormatFromExtension("plan.s421"), RouteFileFormat::S421);
	EXPECT_EQ(RouteFileFormatFromExtension("plan.xml"), std::nullopt);
	EXPECT_EQ(RouteFileFormatFromExtension("plan"), std::nullopt);

	// The content decides; the name only when the content does not.
	EXPECT_EQ(DetectRouteFileFormat(kRtzV1_2Inline, "plan.gml"), RouteFileFormat::Rtz);
	EXPECT_EQ(DetectRouteFileFormat("", "plan.gml"), RouteFileFormat::S421);
	EXPECT_EQ(DetectRouteFileFormat("", "plan.txt"), std::nullopt);
}

TEST(RouteFile, ReadRoutePlanDispatchesOnTheContent)
{
	const RoutePlan rtz = planOf(ReadRoutePlan(kRtzV1_2Inline));
	ASSERT_TRUE(rtz.rtz.has_value());
	EXPECT_EQ(rtz.rtz->version, "1.2");
	EXPECT_FALSE(rtz.s421.has_value());
	EXPECT_EQ(rtz.route.size(), 4u);

	const RoutePlan legacyRtz = planOf(ReadRoutePlan(kRtzV1_0Inline));
	ASSERT_TRUE(legacyRtz.rtz.has_value());
	EXPECT_EQ(legacyRtz.rtz->version, "1.0");

	const RoutePlan s421 = planOf(ReadRoutePlan(kS421V2Inline));
	EXPECT_TRUE(s421.s421.has_value());
	EXPECT_FALSE(s421.rtz.has_value());
	EXPECT_EQ(s421.name, "Busan approach");

	const RoutePlan legacyS421 = planOf(ReadRoutePlan(kS421V1Inline));
	EXPECT_EQ(legacyS421.name, "LEGACY_ROUTE");
	EXPECT_EQ(legacyS421.route.size(), 3u);
}

TEST(RouteFile, ReadRoutePlanRejectsAnUnsupportedRootElement)
{
	const auto result = ReadRoutePlan("<?xml version=\"1.0\"?><nonsense/>");
	EXPECT_FALSE(result);
	EXPECT_FALSE(result.plan.has_value());
	EXPECT_EQ(result.error, "Unsupported route exchange root element: nonsense.");

	// A reader asked for the wrong format says so and reads nothing.
	EXPECT_EQ(ReadRtz(kS421V2Inline).error, "Expected RTZ route file.");
	EXPECT_EQ(ReadS421(kRtzV1_2Inline).error, "Expected S-421 route file.");
	EXPECT_EQ(ReadRtzV1_0(kRtzV1_2Inline).error, "Expected RTZ 1.0 route file.");
	EXPECT_EQ(ReadRtzV1_2(kRtzV1_0Inline).error, "Expected RTZ 1.2 route file.");
}

TEST(RouteFile, WritesAndReadsFiles)
{
	const RoutePlan plan = planOf(ReadRoutePlan(kS421V2Inline));
	const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("opens100-route-" + NewRouteId());
	std::filesystem::create_directories(folder);

	// The format comes from the extension when none is given.
	EXPECT_EQ(WriteRoutePlanFile(plan, folder / "plan.gml"), "");
	EXPECT_EQ(WriteRoutePlanFile(plan, folder / "plan.rtz"), "");
	EXPECT_EQ(WriteRoutePlanFile(plan, folder / "plan.txt", RouteFileFormat::Rtz), "");
	EXPECT_NE(WriteRoutePlanFile(plan, folder / "plan.dat"), "");
	EXPECT_FALSE(std::filesystem::exists(folder / "plan.dat"));
	EXPECT_NE(WriteRoutePlanFile(plan, folder / "no-such-folder" / "plan.gml"), "");

	const RoutePlan fromGml = planOf(ReadRoutePlanFile(folder / "plan.gml"));
	EXPECT_TRUE(fromGml.s421.has_value());
	EXPECT_EQ(fromGml.route.size(), plan.route.size());
	EXPECT_EQ(planOf(ReadS421File(folder / "plan.gml")).id, plan.id);

	const RoutePlan fromRtz = planOf(ReadRoutePlanFile(folder / "plan.rtz"));
	EXPECT_TRUE(fromRtz.rtz.has_value());
	EXPECT_EQ(namesOf(fromRtz.route), namesOf(plan.route));
	EXPECT_EQ(planOf(ReadRtzFile(folder / "plan.rtz")).name, plan.name);

	// The content decides, whatever the file is called.
	EXPECT_TRUE(planOf(ReadRoutePlanFile(folder / "plan.txt")).rtz.has_value());

	const auto missing = ReadRoutePlanFile(folder / "missing.rtz");
	EXPECT_FALSE(missing);
	EXPECT_NE(missing.error, "");
	EXPECT_FALSE(ReadS421File(folder / "missing.gml"));
	EXPECT_FALSE(ReadRtzFile(folder / "missing.rtz"));

	std::error_code ignored;
	std::filesystem::remove_all(folder, ignored);
}

TEST(RouteFile, WriteRoutePlanWritesTheNewestEdition)
{
	const RoutePlan plan = planOf(ReadRoutePlan(kRtzV1_0Inline));
	EXPECT_EQ(DetectRouteExchangeFormat(WriteRoutePlan(plan, RouteFileFormat::Rtz)).format, (RouteExchangeFormat{ RouteFileFormat::Rtz, "1.2" }));
	EXPECT_EQ(DetectRouteExchangeFormat(WriteRoutePlan(plan, RouteFileFormat::S421)).format, (RouteExchangeFormat{ RouteFileFormat::S421, "2" }));
	EXPECT_EQ(DetectRouteExchangeFormat(WriteRtz(plan, RtzVersion::V1_0)).format, (RouteExchangeFormat{ RouteFileFormat::Rtz, "1.0" }));
	EXPECT_EQ(DetectRouteExchangeFormat(WriteS421(plan, S421Version::V1)).format, (RouteExchangeFormat{ RouteFileFormat::S421, "1" }));
}

TEST(RouteFile, ParsesAndFormatsTimes)
{
	using namespace std::chrono;
	EXPECT_EQ(exchange::AsDateValue("2026-06-17T15:00:00Z"), utc(2026, 6, 17, 15));
	EXPECT_EQ(exchange::AsDateValue("2026-06-17T15:00:00"), utc(2026, 6, 17, 15));
	EXPECT_EQ(exchange::AsDateValue("2026-06-17"), utc(2026, 6, 17));
	EXPECT_EQ(exchange::AsDateValue("2026-06-18T00:30:00+09:00"), utc(2026, 6, 17, 15, 30));
	EXPECT_EQ(exchange::AsDateValue("2026-06-17T10:00:00-0530"), utc(2026, 6, 17, 15, 30));
	EXPECT_EQ(exchange::AsDateValue(" 2026-06-17T15:00:00.250Z "), utc(2026, 6, 17, 15) + milliseconds{ 250 });
	EXPECT_EQ(exchange::AsDateValue("2026-06-17T15:00:00.123456Z"), utc(2026, 6, 17, 15) + milliseconds{ 123 });
	EXPECT_EQ(exchange::AsDateValue("2026-06-17T15:00Z"), utc(2026, 6, 17, 15));
	EXPECT_EQ(exchange::AsDateValue("2024-02-29T00:00:00Z"), utc(2024, 2, 29));
	EXPECT_EQ(exchange::AsDateValue("2026-06-17T24:00:00Z"), utc(2026, 6, 18));

	EXPECT_EQ(exchange::AsDateValue("2026-06-17T25:00:00Z"), std::nullopt);
	EXPECT_EQ(exchange::AsDateValue("2026-02-30T00:00:00Z"), std::nullopt);
	EXPECT_EQ(exchange::AsDateValue("2026-13-01"), std::nullopt);
	EXPECT_EQ(exchange::AsDateValue("2026-06-17T15:00:00X"), std::nullopt);
	EXPECT_EQ(exchange::AsDateValue("17 June 2026"), std::nullopt);
	EXPECT_EQ(exchange::AsDateValue(""), std::nullopt);

	const TimePoint time = utc(2026, 6, 7, 5, 4, 3) + milliseconds{ 21 };
	EXPECT_EQ(exchange::FormatDateTime(time), "2026-06-07T05:04:03Z");
	EXPECT_EQ(exchange::FormatDateTime(time, true), "2026-06-07T05:04:03.021Z");
	EXPECT_EQ(exchange::FormatDate(time), "2026-06-07");
	EXPECT_EQ(exchange::AsDateValue(exchange::FormatDateTime(time, true)), time);
}

TEST(RouteFile, ParsesAndFormatsNumbers)
{
	EXPECT_EQ(exchange::FormatNumber(20.0), "20");
	EXPECT_EQ(exchange::FormatNumber(0.5), "0.5");
	EXPECT_EQ(exchange::FormatNumber(-137.585), "-137.585");
	EXPECT_EQ(exchange::FormatNumber(125.84141790780102), "125.84141790780102");
	EXPECT_EQ(exchange::FormatNumber(100000.0), "100000");
	EXPECT_EQ(exchange::FormatNumber(0.0001), "0.0001");
	EXPECT_EQ(exchange::FormatNumber(0.0), "0");
	EXPECT_EQ(exchange::FormatNumber(-0.0), "0");

	// Whatever is written reads back as the same number.
	for (const double value : { 37.00666666666667, 0.09989200863930886, 1.0 / 3.0, 1e-9, 6.02214076e23, -179.99999999999997 })
	{
		EXPECT_EQ(exchange::AsNumericValue(exchange::FormatNumber(value)), value) << exchange::FormatNumber(value);
	}

	EXPECT_EQ(exchange::AsNumericValue(" 12.5 "), 12.5);
	EXPECT_EQ(exchange::AsNumericValue("+3"), 3.0);
	EXPECT_EQ(exchange::AsNumericValue("-0.25"), -0.25);
	EXPECT_EQ(exchange::AsNumericValue("1e3"), 1000.0);
	EXPECT_EQ(exchange::AsNumericValue(""), std::nullopt);
	EXPECT_EQ(exchange::AsNumericValue("   "), std::nullopt);
	EXPECT_EQ(exchange::AsNumericValue("12 kn"), std::nullopt);
	EXPECT_EQ(exchange::AsNumericValue("abc"), std::nullopt);
	EXPECT_EQ(exchange::AsNumericValue("inf"), std::nullopt);
	EXPECT_EQ(exchange::AsLeadingNumber("12 kn"), 12.0);
	EXPECT_EQ(exchange::AsLeadingNumber("kn"), std::nullopt);
}

TEST(RouteFile, ImportsAnRtz12File)
{
	const std::filesystem::path path = samplesRoot() / kRtzSample;
	if (!std::filesystem::exists(path))
	{
		GTEST_SKIP() << "Route sample not found: " << path.string();
	}
	const RoutePlan routePlan = planOf(ReadRoutePlanFile(path));
	ASSERT_TRUE(routePlan.rtz.has_value());
	EXPECT_EQ(routePlan.rtz->version, "1.2");
	EXPECT_GE(routePlan.route.size(), 2u);
}

TEST(RouteFile, ImportsAnS421File)
{
	const std::filesystem::path path = samplesRoot() / kS421Basic;
	if (!std::filesystem::exists(path))
	{
		GTEST_SKIP() << "Route sample not found: " << path.string();
	}
	const RoutePlan routePlan = planOf(ReadRoutePlanFile(path));
	EXPECT_GE(routePlan.route.size(), 2u);
}

TEST(RouteFile, ImportsALegacyS421V1File)
{
	const std::filesystem::path path = samplesRoot() / kS421V1Secom;
	if (!std::filesystem::exists(path))
	{
		GTEST_SKIP() << "Route sample not found: " << path.string();
	}
	const RoutePlan routePlan = planOf(ReadRoutePlanFile(path));
	EXPECT_EQ(routePlan.route.size(), 5u);
	EXPECT_EQ(routePlan.name, "ROUTE_TEST");
}

// ---------------------------------------------------------------------------------------------
// RTZ
// ---------------------------------------------------------------------------------------------

TEST(RtzFile, ImportsRtz10AndExportsRtz12)
{
	const RoutePlan routePlan = planOf(ReadRtzV1_0(kRtzV1_0Inline));
	const std::string exportedRtz = WriteRtzV1_2(routePlan);

	ASSERT_TRUE(routePlan.rtz.has_value());
	EXPECT_EQ(routePlan.rtz->version, "1.0");
	EXPECT_EQ(routePlan.name, "Legacy RTZ Route");
	EXPECT_TRUE(exportedRtz.starts_with("<?xml version=\"1.0\" encoding=\"UTF-8\"?>"));
	EXPECT_TRUE(contains(exportedRtz, "version=\"1.2\""));
	EXPECT_TRUE(contains(exportedRtz, "xmlns=\"http://www.cirm.org/RTZ/1/2\""));
	EXPECT_TRUE(contains(exportedRtz, "routeName=\"Legacy RTZ Route\""));
	EXPECT_TRUE(contains(exportedRtz, "starboardXTD=\"0.6\""));
	EXPECT_TRUE(contains(exportedRtz, "portsideXTD=\"0.5\""));

	ASSERT_EQ(routePlan.route.size(), 2u);
	const Waypoint& start = routePlan.route[0];
	const Waypoint& end = routePlan.route[1];
	EXPECT_EQ(start.type, WaypointType::Start);
	EXPECT_EQ(start.id, "wp-1");
	EXPECT_EQ(start.position.lat, 35.1);
	EXPECT_EQ(start.position.lon, 129.1);
	EXPECT_FALSE(start.leg.has_value());
	EXPECT_EQ(end.type, WaypointType::End);
	EXPECT_EQ(end.id, "wp-2");
	EXPECT_EQ(end.name, "Finish");
	// The waypoint's own leg over the default leg.
	EXPECT_EQ(end.speed, 14.2);
	EXPECT_EQ(end.xtlStarboard, 0.6);
	EXPECT_EQ(end.xtlPort, 0.5);
	EXPECT_EQ(end.routeWaypointTurnRadius, 0.4);
	ASSERT_TRUE(end.leg.has_value());
	EXPECT_EQ(end.leg->routeWaypointLegGeometryType, "Loxodrome");
	EXPECT_TRUE(ValidateRoute(routePlan.route).empty()) << RouteIssueText(ValidateRoute(routePlan.route));
}

TEST(RtzFile, ImportsTheInlineRtz12RouteIntoTheRouteModel)
{
	const RoutePlan routePlan = planOf(ReadRtz(kRtzV1_2Inline));
	ASSERT_EQ(routePlan.route.size(), 4u);
	ASSERT_TRUE(routePlan.rtz.has_value());
	const RtzRouteMetadata& rtz = *routePlan.rtz;

	EXPECT_EQ(routePlan.name, "Inline RTZ route");
	EXPECT_EQ(routePlan.id.size(), 36u);
	EXPECT_EQ(routePlan.createdAt, utc(2026, 3, 1, 3, 15));
	EXPECT_EQ(routePlan.updatedAt, utc(2026, 3, 4, 1, 15));
	EXPECT_TRUE(routePlan.actionPoints.empty());
	EXPECT_TRUE(ValidateRoute(routePlan.route).empty()) << RouteIssueText(ValidateRoute(routePlan.route));

	const Waypoint& terminal = routePlan.route[0];
	EXPECT_EQ(terminal.type, WaypointType::Start);
	EXPECT_EQ(terminal.id, "11");
	EXPECT_EQ(terminal.name, "Terminal");
	EXPECT_EQ(terminal.routeWaypointID, 1);
	EXPECT_EQ(terminal.position.lat, 36.4846);
	EXPECT_EQ(terminal.position.lon, 140.6296666667);
	EXPECT_FALSE(terminal.leg.has_value());
	EXPECT_FALSE(terminal.remark.has_value());
	ASSERT_TRUE(terminal.manualSchedule.has_value());
	EXPECT_EQ(terminal.manualSchedule->routeScheduleElementETD, utc(2026, 3, 1));
	EXPECT_EQ(terminal.manualSchedule->routeWaypointID, 1);
	EXPECT_FALSE(terminal.calculatedSchedule.has_value());

	// Speed from the manual schedule, the rest of the leg from the default waypoint.
	const Waypoint& pilots = routePlan.route[1];
	EXPECT_EQ(pilots.type, WaypointType::Intermediate);
	EXPECT_EQ(pilots.id, "2");
	EXPECT_EQ(pilots.speed, 20.0);
	EXPECT_EQ(pilots.xtlStarboard, 0.2);
	EXPECT_EQ(pilots.xtlPort, 0.1);
	EXPECT_EQ(pilots.radius, 0.3);
	EXPECT_EQ(pilots.remark, "Default leg info");
	ASSERT_TRUE(pilots.leg.has_value());
	EXPECT_EQ(pilots.leg->routeWaypointLegGeometryType, "Loxodrome");
	EXPECT_EQ(pilots.leg->routeWaypointLegSafetyContour, 30.0);
	EXPECT_EQ(pilots.leg->routeWaypointLegNote, "Default leg info");
	EXPECT_FALSE(pilots.leg->routeWaypointLegPortXTDL.has_value());
	ASSERT_TRUE(pilots.calculatedSchedule.has_value());
	EXPECT_EQ(pilots.calculatedSchedule->routeScheduleElementETA, utc(2026, 3, 1, 0, 4, 22));

	const Waypoint& ocean = routePlan.route[2];
	EXPECT_EQ(ocean.type, WaypointType::Intermediate);
	EXPECT_EQ(ocean.speed, 14.5);
	EXPECT_EQ(ocean.xtlStarboard, 1.0);
	EXPECT_EQ(ocean.xtlPort, 1.1);
	EXPECT_EQ(ocean.radius, 0.6);
	EXPECT_EQ(ocean.routeWaypointTurnRadius, 0.6);
	EXPECT_EQ(ocean.remark, "Long ocean leg");
	EXPECT_EQ(ocean.position.lon, -137.585);
	ASSERT_TRUE(ocean.leg.has_value());
	EXPECT_EQ(ocean.leg->routeWaypointLegGeometryType, "Orthodrome");
	EXPECT_EQ(ocean.leg->routeWaypointLegDraftForward, 6.3);

	// No speed in the schedule: the default leg's speedMax.
	const Waypoint& arrival = routePlan.route[3];
	EXPECT_EQ(arrival.type, WaypointType::End);
	EXPECT_EQ(arrival.speed, 18.0);
	EXPECT_EQ(arrival.radius, 0.0);
	ASSERT_TRUE(arrival.manualSchedule.has_value());
	EXPECT_EQ(arrival.manualSchedule->routeScheduleElementETA, utc(2026, 3, 9, 21, 38, 42));
	EXPECT_EQ(arrival.manualSchedule->routeScheduleElementETD, utc(2026, 3, 9, 23, 38, 42));
	EXPECT_EQ(arrival.manualSchedule->routeScheduleElementNote, "Wait two hours");
	EXPECT_FALSE(arrival.manualSchedule->routeScheduleElementPlanSOG.has_value());

	// What the route model has no field for.
	EXPECT_EQ(rtz.version, "1.2");
	ASSERT_TRUE(rtz.routeInfo.has_value());
	EXPECT_EQ(attributeOf(rtz.routeInfo->attributes, "routeAuthor"), "Test Author");
	EXPECT_EQ(attributeOf(rtz.routeInfo->attributes, "vesselName"), "MV Test & Co");
	EXPECT_EQ(rtz.routeInfo->attributes.front().first, "routeName");
	ASSERT_EQ(rtz.routeInfo->extensions.size(), 1u);
	EXPECT_EQ(attributeOf(rtz.routeInfo->extensions[0].attributes, "manufacturer"), "ACME");
	EXPECT_EQ(rtz.routeInfo->extensions[0].content, "<routeChanges><historyItem author=\"AB\" reason=\"creation\"/></routeChanges>");

	ASSERT_TRUE(rtz.defaultWaypoint.has_value());
	EXPECT_EQ(rtz.defaultWaypoint->radius, 0.6);
	ASSERT_TRUE(rtz.defaultWaypoint->leg.has_value());
	EXPECT_EQ(attributeOf(rtz.defaultWaypoint->leg->attributes, "speedMax"), "18");
	ASSERT_EQ(rtz.defaultWaypoint->leg->extensions.size(), 1u);
	EXPECT_EQ(rtz.defaultWaypoint->leg->extensions[0].content, "<proprietary att=\"abc\"/>");

	ASSERT_EQ(rtz.waypointMetadata.size(), 4u);
	EXPECT_EQ(rtz.waypointMetadata[0].waypointId, "11");
	ASSERT_EQ(rtz.waypointMetadata[0].extensions.size(), 1u);
	EXPECT_EQ(attributeOf(rtz.waypointMetadata[0].extensions[0].attributes, "value"), "ForThisWP");
	EXPECT_EQ(rtz.waypointMetadata[0].extensions[0].content, "");
	EXPECT_EQ(rtz.waypointMetadata[1].revision, "3");
	EXPECT_EQ(rtz.waypointMetadata[1].radius, 0.3);
	EXPECT_FALSE(rtz.waypointMetadata[2].radius.has_value());
	ASSERT_TRUE(rtz.waypointMetadata[2].leg.has_value());
	EXPECT_EQ(attributeOf(rtz.waypointMetadata[2].leg->attributes, "speedMax"), "16");
	EXPECT_FALSE(rtz.waypointMetadata[3].leg.has_value());
	ASSERT_EQ(rtz.waypointCollectionExtensions.size(), 1u);
	EXPECT_EQ(attributeOf(rtz.waypointCollectionExtensions[0].attributes, "name"), "WPCollectionExt");

	ASSERT_EQ(rtz.schedules.size(), 2u);
	EXPECT_EQ(rtz.schedules[0].id, "42");
	EXPECT_EQ(rtz.schedules[0].name, "Manual plan");
	ASSERT_EQ(rtz.schedules[0].manual.size(), 4u);
	EXPECT_EQ(rtz.schedules[0].manual[1].waypointId, "2");
	EXPECT_EQ(attributeOf(rtz.schedules[0].manual[1].attributes, "speed"), "20.0");
	EXPECT_EQ(attributeOf(rtz.schedules[0].manual[2].attributes, "windSpeed"), "27.5");
	EXPECT_EQ(rtz.schedules[0].calculated.size(), 1u);
	ASSERT_EQ(rtz.schedules[0].extensions.size(), 1u);
	EXPECT_EQ(attributeOf(rtz.schedules[0].extensions[0].attributes, "waypointId"), "-1");
	EXPECT_EQ(rtz.schedules[1].id, "996");
	EXPECT_TRUE(rtz.schedules[1].manual.empty());
	ASSERT_EQ(rtz.schedules[1].calculated.size(), 1u);
	EXPECT_EQ(attributeOf(rtz.schedules[1].calculated[0].attributes, "fuel"), "2567");

	ASSERT_EQ(rtz.extensions.size(), 1u);
	EXPECT_EQ(rtz.extensions[0].content, "<path xmlns=\"\"><wp_ids><wp_id value=\"1\"/><wp_id value=\"2\"/></wp_ids></path>");
}

TEST(RtzFile, RoundTripsTheInlineRtz12Route)
{
	const RoutePlan imported = planOf(ReadRtz(kRtzV1_2Inline));
	const std::string exportedRtz = WriteRtz(imported);
	const RoutePlan reImported = planOf(ReadRtz(exportedRtz));
	ASSERT_EQ(reImported.route.size(), imported.route.size());
	ASSERT_TRUE(reImported.rtz.has_value());

	EXPECT_EQ(reImported.name, imported.name);
	EXPECT_EQ(reImported.createdAt, imported.createdAt);
	EXPECT_EQ(reImported.updatedAt, imported.updatedAt);
	// The route comes back as it was, but for the speed a schedule element without one is
	// written with: that of the waypoint.
	Route expectedRoute = imported.route;
	expectedRoute[1].calculatedSchedule->routeScheduleElementPlanSOG = 20.0;
	expectedRoute[3].manualSchedule->routeScheduleElementPlanSOG = 18.0;
	EXPECT_EQ(reImported.route, expectedRoute);

	// What was kept is put back: the same after the second read. The legs of the waypoints are
	// not compared, each being written with the default leg in it.
	EXPECT_EQ(reImported.rtz->version, "1.2");
	EXPECT_EQ(reImported.rtz->routeInfo, imported.rtz->routeInfo);
	EXPECT_EQ(reImported.rtz->defaultWaypoint, imported.rtz->defaultWaypoint);
	EXPECT_EQ(reImported.rtz->waypointCollectionExtensions, imported.rtz->waypointCollectionExtensions);
	EXPECT_EQ(reImported.rtz->extensions, imported.rtz->extensions);
	ASSERT_EQ(reImported.rtz->schedules.size(), 2u);
	EXPECT_EQ(reImported.rtz->schedules[1], imported.rtz->schedules[1]);
	EXPECT_EQ(reImported.rtz->schedules[0].extensions, imported.rtz->schedules[0].extensions);
	EXPECT_EQ(attributeOf(reImported.rtz->schedules[0].manual[2].attributes, "windSpeed"), "27.5");
	EXPECT_EQ(attributeOf(reImported.rtz->schedules[0].manual[3].attributes, "stay"), "PT2H");
	for (std::size_t i = 0; i < imported.rtz->waypointMetadata.size(); i++)
	{
		EXPECT_EQ(reImported.rtz->waypointMetadata[i].waypointId, imported.rtz->waypointMetadata[i].waypointId);
		EXPECT_EQ(reImported.rtz->waypointMetadata[i].revision, imported.rtz->waypointMetadata[i].revision);
		EXPECT_EQ(reImported.rtz->waypointMetadata[i].extensions, imported.rtz->waypointMetadata[i].extensions);
	}

	// A second write is the first again: nothing drifts.
	EXPECT_EQ(WriteRtz(reImported), exportedRtz);

	EXPECT_TRUE(contains(exportedRtz, "vesselName=\"MV Test &amp; Co\""));
	EXPECT_TRUE(contains(exportedRtz, "<waypoint id=\"2\" revision=\"3\" name=\"Pilots\" radius=\"0.3\">"));
	EXPECT_TRUE(contains(exportedRtz, "<position lat=\"36.4846\" lon=\"140.6296666667\" />"));
	EXPECT_TRUE(contains(exportedRtz, "etd=\"2026-03-01T00:00:00.000Z\""));
	EXPECT_TRUE(contains(exportedRtz, "<path xmlns=\"\">"));
}

TEST(RtzFile, PreservesAStartWaypointRemarkViaWaypointExtensionsInline)
{
	const RoutePlan imported = planOf(ReadRtz(kRtzV1_2Inline));
	RoutePlan edited = imported;
	edited.route[0].remark = "Pilot boarding at <departure> fairway & beyond";

	const std::string exportedRtz = WriteRtzV1_2(edited);
	const RoutePlan reImported = planOf(ReadRtz(exportedRtz));
	ASSERT_EQ(reImported.route.size(), 4u);

	EXPECT_TRUE(contains(exportedRtz, "<extension provider=\"bluemap\" name=\"startWaypointRemark\" version=\"1.0\">"));
	EXPECT_TRUE(contains(exportedRtz, "<startWaypointRemark>Pilot boarding at &lt;departure&gt; fairway &amp; beyond</startWaypointRemark>"));
	EXPECT_EQ(reImported.route[0].remark, "Pilot boarding at <departure> fairway & beyond");
	// The extension is the remark's vehicle, not one of the waypoint's own.
	EXPECT_EQ(reImported.rtz->waypointMetadata[0].extensions, imported.rtz->waypointMetadata[0].extensions);
	// Written again, it is there once.
	EXPECT_EQ(countOf(WriteRtzV1_2(reImported), "name=\"startWaypointRemark\""), 1u);
}

TEST(RtzFile, WritesRtz10WithTimesOfDayForDurations)
{
	const RoutePlan imported = planOf(ReadRtz(kRtzV1_2Inline));
	const std::string legacyRtz = WriteRtz(imported, RtzVersion::V1_0);

	EXPECT_TRUE(contains(legacyRtz, "<route xmlns=\"http://www.cirm.org/RTZ/1/0\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\" version=\"1.0\">"));
	EXPECT_TRUE(contains(legacyRtz, "stay=\"02:00:00\""));
	EXPECT_TRUE(contains(legacyRtz, "etaWindowBefore=\"00:01:30\""));
	EXPECT_TRUE(contains(legacyRtz, "etdWindowBefore=\"09:30:11\""));
	EXPECT_EQ(WriteRtzV1_0(imported), legacyRtz);

	const RoutePlan legacy = planOf(ReadRtz(legacyRtz));
	ASSERT_TRUE(legacy.rtz.has_value());
	EXPECT_EQ(legacy.rtz->version, "1.0");
	EXPECT_EQ(legacy.route.size(), 4u);
	EXPECT_EQ(namesOf(legacy.route), namesOf(imported.route));

	// And back to 1.2: the times of day are durations again.
	const std::string modernRtz = WriteRtz(legacy, RtzVersion::V1_2);
	EXPECT_TRUE(contains(modernRtz, "stay=\"PT2H\""));
	EXPECT_TRUE(contains(modernRtz, "etaWindowBefore=\"PT1M30S\""));
	EXPECT_TRUE(contains(modernRtz, "etdWindowBefore=\"PT9H30M11S\""));
}

TEST(RtzFile, WritesARouteThatNeverWasAnRtzFile)
{
	const auto appended = AppendWaypoint(*AppendWaypoint(*AppendWaypoint({}, { 35.0, 129.0 }), { 35.2, 129.3 }), { 35.5, 129.9 });
	ASSERT_TRUE(appended.has_value());
	RoutePlan plan = NewRoutePlan("Fresh route", *appended, utc(2026, 1, 2, 3, 4, 5));
	plan.route[1].name = "Turn \"A\"";
	plan.route[2].remark = "Slow down";
	plan.route[2].manualSchedule = S421ScheduleElement{};
	plan.route[2].manualSchedule->routeScheduleElementETA = utc(2026, 1, 3, 12);

	const std::string rtzText = WriteRtz(plan);
	const RoutePlan read = planOf(ReadRtz(rtzText));
	ASSERT_EQ(read.route.size(), 3u);
	EXPECT_EQ(read.name, "Fresh route");
	for (std::size_t i = 0; i < 3; i++)
	{
		EXPECT_EQ(read.route[i].id, plan.route[i].id);
		EXPECT_EQ(read.route[i].type, plan.route[i].type);
		EXPECT_EQ(read.route[i].position, plan.route[i].position);
		EXPECT_EQ(read.route[i].name, plan.route[i].name);
	}
	EXPECT_EQ(read.route[1].speed, plan.route[1].speed);
	EXPECT_EQ(read.route[1].xtlPort, plan.route[1].xtlPort);
	EXPECT_EQ(read.route[1].xtlStarboard, plan.route[1].xtlStarboard);
	EXPECT_EQ(read.route[1].radius, plan.route[1].radius);
	EXPECT_EQ(read.route[2].remark, "Slow down");
	ASSERT_TRUE(read.route[2].manualSchedule.has_value());
	EXPECT_EQ(read.route[2].manualSchedule->routeScheduleElementETA, utc(2026, 1, 3, 12));
	EXPECT_EQ(read.route[2].manualSchedule->routeScheduleElementPlanSOG, plan.route[2].speed);
	EXPECT_TRUE(ValidateRoute(read.route).empty()) << RouteIssueText(ValidateRoute(read.route));
}

TEST(RtzFile, RejectsWhatIsNotARoute)
{
	EXPECT_EQ(ReadRtz(R"(<route version="1.2"><waypoints><waypoint id="1"><position lat="1" lon="2"/></waypoint></waypoints></route>)").error,
		"Invalid RTZ file: at least two waypoints are required.");
	EXPECT_EQ(ReadRtz(R"(<route version="1.2"><waypoints><waypoint id="1"><position lat="1" lon="2"/></waypoint><waypoint id="b"><position lat="x" lon="2"/></waypoint></waypoints></route>)").error,
		"Invalid RTZ waypoint b: position lat/lon is required.");
	EXPECT_TRUE(ReadRtz(R"(<route version="1.2"><waypoints><waypoint id="1"><position lat="1" lon="2"/></waypoint><waypoint id="b"><position lat="95" lon="2"/></waypoint></waypoints></route>)").error.starts_with("Invalid RTZ waypoint b: "));
	EXPECT_TRUE(ReadRtz(R"(<route version="1.2"><waypoints><waypoint id="1"></route>)").error.starts_with("Invalid RTZ file: "));
	EXPECT_FALSE(ReadRtz(R"(<route version="1.2"><waypoints><waypoint id="1"></route>)").plan.has_value());
}

TEST(RtzFile, ImportsTheBundledRtz12SampleIntoTheRouteModel)
{
	LOAD_SAMPLE_OR_SKIP(sampleRtz, kRtzSample);
	EXPECT_EQ(DetectRouteExchangeFormat(sampleRtz).format, (RouteExchangeFormat{ RouteFileFormat::Rtz, "1.2" }));

	const RoutePlan routePlan = planOf(ReadRtz(sampleRtz));
	ASSERT_EQ(routePlan.route.size(), 6u);
	ASSERT_TRUE(routePlan.rtz.has_value());

	EXPECT_EQ(routePlan.name, "RTZ1.2AllOptionalElementsAndAttributes");
	EXPECT_EQ(routePlan.rtz->version, "1.2");
	EXPECT_EQ(routePlan.route.front().type, WaypointType::Start);
	EXPECT_EQ(routePlan.route.back().type, WaypointType::End);
	EXPECT_EQ(routePlan.route[1].name, "Pilots");
	EXPECT_EQ(routePlan.route[1].type, WaypointType::Intermediate);
	EXPECT_EQ(routePlan.route[1].speed, 20.0);
	ASSERT_FALSE(routePlan.rtz->schedules.empty());
	ASSERT_GE(routePlan.rtz->schedules[0].manual.size(), 2u);
	EXPECT_EQ(attributeOf(routePlan.rtz->schedules[0].manual[1].attributes, "speed"), "20.0");
}

TEST(RtzFile, RoundTripsRtz12WithoutDroppingPreservedMetadata)
{
	LOAD_SAMPLE_OR_SKIP(sampleRtz, kRtzSample);
	const RoutePlan importedRoutePlan = planOf(ReadRtz(sampleRtz));
	const std::string exportedRtz = WriteRtzV1_2(importedRoutePlan);
	const RoutePlan reImportedRoutePlan = planOf(ReadRtz(exportedRtz));
	ASSERT_TRUE(reImportedRoutePlan.rtz.has_value());
	ASSERT_TRUE(reImportedRoutePlan.rtz->routeInfo.has_value());

	EXPECT_EQ(reImportedRoutePlan.name, importedRoutePlan.name);
	EXPECT_EQ(namesOf(reImportedRoutePlan.route), namesOf(importedRoutePlan.route));
	EXPECT_EQ(attributeOf(reImportedRoutePlan.rtz->routeInfo->attributes, "routeAuthor"), "Andy Nibbs");
	EXPECT_GT(reImportedRoutePlan.rtz->waypointCollectionExtensions.size(), 0u);
	EXPECT_EQ(reImportedRoutePlan.rtz->routeInfo, importedRoutePlan.rtz->routeInfo);
	EXPECT_EQ(reImportedRoutePlan.rtz->extensions, importedRoutePlan.rtz->extensions);
	EXPECT_EQ(WriteRtzV1_2(reImportedRoutePlan), exportedRtz);
}

TEST(RtzFile, PreservesAStartWaypointRemarkViaWaypointExtensions)
{
	LOAD_SAMPLE_OR_SKIP(sampleRtz, kRtzSample);
	const RoutePlan importedRoutePlan = planOf(ReadRtz(sampleRtz));
	ASSERT_FALSE(importedRoutePlan.route.empty());
	RoutePlan editedRoutePlan = importedRoutePlan;
	editedRoutePlan.route[0].remark = "Pilot boarding at departure fairway";

	const std::string exportedRtz = WriteRtzV1_2(editedRoutePlan);
	const RoutePlan reImportedRoutePlan = planOf(ReadRtz(exportedRtz));
	ASSERT_FALSE(reImportedRoutePlan.route.empty());

	EXPECT_TRUE(contains(exportedRtz, "<extension provider=\"bluemap\" name=\"startWaypointRemark\" version=\"1.0\">"));
	EXPECT_TRUE(contains(exportedRtz, "<startWaypointRemark>Pilot boarding at departure fairway</startWaypointRemark>"));
	EXPECT_EQ(reImportedRoutePlan.route[0].remark, "Pilot boarding at departure fairway");
	EXPECT_EQ(reImportedRoutePlan.rtz->waypointMetadata[0].extensions, importedRoutePlan.rtz->waypointMetadata[0].extensions);
}

TEST(RtzFile, ReadsEverySampleRtzFile)
{
	const std::filesystem::path folder = samplesRoot() / "rtz";
	if (!std::filesystem::is_directory(folder))
	{
		GTEST_SKIP() << "Route samples not found: " << folder.string();
	}
	std::size_t read = 0;
	for (const auto& entry : std::filesystem::directory_iterator(folder))
	{
		if (entry.path().extension() != ".rtz")
		{
			continue;
		}
		SCOPED_TRACE(entry.path().filename().string());
		const auto result = ReadRtzFile(entry.path());
		ASSERT_TRUE(result) << result.error;
		const RoutePlan& plan = *result.plan;
		read++;

		ASSERT_GE(plan.route.size(), 2u);
		EXPECT_EQ(plan.route.front().type, WaypointType::Start);
		EXPECT_EQ(plan.route.back().type, WaypointType::End);
		EXPECT_FALSE(plan.name.empty());
		for (const Waypoint& waypoint : plan.route)
		{
			EXPECT_TRUE(ValidateWaypoint(waypoint).empty()) << waypoint.id;
		}

		// Written and read again, the route is where it was.
		const RoutePlan again = planOf(ReadRoutePlan(WriteRoutePlan(plan, RouteFileFormat::Rtz)));
		ASSERT_EQ(again.route.size(), plan.route.size());
		for (std::size_t i = 0; i < plan.route.size(); i++)
		{
			EXPECT_EQ(again.route[i].id, plan.route[i].id);
			EXPECT_EQ(again.route[i].position, plan.route[i].position);
			EXPECT_EQ(again.route[i].name, plan.route[i].name);
			EXPECT_EQ(again.route[i].speed, plan.route[i].speed);
			EXPECT_EQ(again.route[i].xtlPort, plan.route[i].xtlPort);
			EXPECT_EQ(again.route[i].xtlStarboard, plan.route[i].xtlStarboard);
			EXPECT_EQ(again.route[i].radius, plan.route[i].radius);
			EXPECT_EQ(again.route[i].remark, plan.route[i].remark);
		}
	}
	EXPECT_GE(read, 1u);
}

TEST(RtzFile, ReadsTheKrptkSample)
{
	LOAD_SAMPLE_OR_SKIP(krptk, "rtz/KRPTK.rtz");
	const RoutePlan plan = planOf(ReadRtz(krptk));
	ASSERT_EQ(plan.route.size(), 7u);
	EXPECT_EQ(plan.name, "KRPTK");
	EXPECT_EQ(plan.route[0].id, "RTE.WPT.1");
	EXPECT_EQ(plan.route[0].name, "P/S");
	EXPECT_EQ(plan.route[0].position.lat, 37.00666666666667);
	EXPECT_EQ(plan.route[0].position.lon, 125.579);
	EXPECT_EQ(plan.route[1].remark, "My Awesome Waypoint");
	EXPECT_EQ(plan.route[1].radius, 2.0);
	EXPECT_EQ(plan.route[2].xtlPort, 1.0);
	EXPECT_EQ(plan.route[6].speed, 20.0);
	EXPECT_EQ(plan.route[6].position.lon, 125.89157616564856);
	EXPECT_TRUE(ValidateRoute(plan.route).empty()) << RouteIssueText(ValidateRoute(plan.route));
	// Nothing but a route name and waypoints in, nothing but those out.
	EXPECT_FALSE(contains(WriteRtz(plan), "<schedules"));
	EXPECT_FALSE(contains(WriteRtz(plan), "<extensions"));
	EXPECT_FALSE(contains(WriteRtz(plan), "<defaultWaypoint"));
}

// ---------------------------------------------------------------------------------------------
// S-421 2.0
// ---------------------------------------------------------------------------------------------

TEST(S421File, ImportsTheInlineDatasetIntoTheRouteModel)
{
	const auto result = ReadS421(kS421V2Inline);
	const RoutePlan routePlan = planOf(result);
	EXPECT_TRUE(result.warnings.empty());
	ASSERT_EQ(routePlan.route.size(), 3u);
	ASSERT_TRUE(routePlan.s421.has_value());
	const S421RouteMetadata& s421 = *routePlan.s421;

	EXPECT_EQ(routePlan.id, "0b6f2f3e-6f0a-4f43-9d55-0c1d5a3f7b21");
	EXPECT_EQ(routePlan.name, "Busan approach");
	EXPECT_EQ(routePlan.createdAt, utc(2026, 5, 24, 1, 2, 3));
	EXPECT_EQ(routePlan.updatedAt, routePlan.createdAt);
	EXPECT_TRUE(ValidateRoute(routePlan.route).empty()) << RouteIssueText(ValidateRoute(routePlan.route));

	const Waypoint& start = routePlan.route[0];
	EXPECT_EQ(start.type, WaypointType::Start);
	EXPECT_EQ(start.id, "RTE.WPT.1");
	EXPECT_EQ(start.routeWaypointID, 1);
	EXPECT_EQ(start.name, "Pilot station");
	EXPECT_EQ(start.routeWaypointFixed, true);
	EXPECT_EQ(start.position.lat, 35.0);
	EXPECT_EQ(start.position.lon, 129.0);
	EXPECT_FALSE(start.leg.has_value());
	ASSERT_EQ(start.routeWaypointExtensions.size(), 1u);
	EXPECT_EQ(start.routeWaypointExtensions[0].routeExtensionsName, "wp1");
	ASSERT_TRUE(start.manualSchedule.has_value());
	EXPECT_EQ(start.manualSchedule->id, "RTE.SCHED.1.MAN.ELEMENT.1");
	EXPECT_EQ(start.manualSchedule->routeScheduleElementETD, utc(2026, 6, 17, 15));
	EXPECT_EQ(start.manualSchedule->routeScheduleElementETDWindowBefore, 60.0);
	EXPECT_EQ(start.manualSchedule->routeScheduleElementETDWindowAfter, 30.0);
	EXPECT_FALSE(start.manualSchedule->routeScheduleElementETA.has_value());

	// The leg that reaches a waypoint gives it its speed and, from metres, its cross-track limits.
	const Waypoint& turn = routePlan.route[1];
	EXPECT_EQ(turn.type, WaypointType::Intermediate);
	EXPECT_EQ(turn.position.lat, 35.2512345);
	EXPECT_EQ(turn.position.lon, 129.4);
	EXPECT_EQ(turn.routeWaypointExternalReferenceID, "urn:test:wp2");
	EXPECT_EQ(turn.radius, 0.8);
	EXPECT_EQ(turn.routeWaypointTurnRadius, 0.8);
	EXPECT_EQ(turn.speed, 12.5);
	EXPECT_DOUBLE_EQ(turn.xtlStarboard, 0.5);
	EXPECT_DOUBLE_EQ(turn.xtlPort, 0.25);
	EXPECT_EQ(turn.remark, "Mind the ferry");
	ASSERT_TRUE(turn.leg.has_value());
	EXPECT_EQ(turn.leg->id, "RTE.WPT.LEG.1");
	EXPECT_EQ(turn.leg->routeWaypointLegStarboardXTDL, 926.0);
	EXPECT_EQ(turn.leg->routeWaypointLegPortXTDL, 463.0);
	EXPECT_EQ(turn.leg->routeWaypointLegGeometryType, "loxodrome");
	EXPECT_EQ(turn.leg->routeWaypointLegSOGMin, 5.0);
	EXPECT_EQ(turn.leg->routeWaypointLegDraft, 7.2);
	EXPECT_FALSE(turn.leg->routeWaypointLegDraftAft.has_value());
	ASSERT_TRUE(turn.manualSchedule.has_value());
	EXPECT_EQ(turn.manualSchedule->routeScheduleElementPlanSOG, 12.5);

	const Waypoint& berth = routePlan.route[2];
	EXPECT_EQ(berth.type, WaypointType::End);
	EXPECT_EQ(berth.speed, 10.0);
	EXPECT_DOUBLE_EQ(berth.xtlPort, 185.0 / kMetresPerMile);
	EXPECT_EQ(berth.leg->routeWaypointLegGeometryType, "orthodrome");
	EXPECT_FALSE(berth.remark.has_value());
	ASSERT_TRUE(berth.manualSchedule.has_value());
	EXPECT_EQ(berth.manualSchedule->routeScheduleElementETA, utc(2026, 6, 17, 21, 30));
	EXPECT_EQ(berth.manualSchedule->routeScheduleElementNote, "Arrive at slack water");
	EXPECT_FALSE(berth.calculatedSchedule.has_value());

	ASSERT_EQ(routePlan.actionPoints.size(), 1u);
	const ActionPoint& actionPoint = routePlan.actionPoints[0];
	EXPECT_EQ(actionPoint.id, "RTE.APT.1");
	EXPECT_EQ(actionPoint.actionPointID, "1");
	EXPECT_EQ(actionPoint.name, "VTS report");
	EXPECT_EQ(actionPoint.radius, 2.5);
	EXPECT_FALSE(actionPoint.timeToAct.has_value());
	EXPECT_EQ(actionPoint.requiredAction, "Report");
	EXPECT_EQ(actionPoint.requiredActionDescription, "Call Busan VTS");
	EXPECT_EQ(actionPoint.position.lat, 35.2);
	EXPECT_EQ(actionPoint.position.lon, 129.3);

	EXPECT_EQ(s421.datasetId, "S421.TST.INLIN.00001");
	ASSERT_TRUE(s421.dataSetIdentificationInformation.has_value());
	EXPECT_EQ(s421.dataSetIdentificationInformation->datasetTitle, "Inline test route");
	EXPECT_EQ(s421.dataSetIdentificationInformation->applicationProfile, "test");
	EXPECT_EQ(s421.dataSetIdentificationInformation->updateNumber, 0);
	EXPECT_FALSE(s421.dataSetIdentificationInformation->datasetAbstract.has_value());
	ASSERT_TRUE(s421.boundedBy.has_value());
	ASSERT_TRUE(s421.boundedBy->envelope.has_value());
	EXPECT_EQ(s421.boundedBy->envelope->lowerCorner.lat, 34.5);
	EXPECT_EQ(s421.boundedBy->envelope->lowerCorner.lon, 128.5);
	EXPECT_EQ(s421.boundedBy->envelope->upperCorner.lon, 129.9);
	EXPECT_EQ(s421.routeFormatVersion, "2.0");
	EXPECT_EQ(s421.routeEditionNo, 3);
	ASSERT_EQ(s421.routeExtensions.size(), 1u);
	EXPECT_EQ(s421.routeExtensions[0], (S421RouteExtension{ "acme", "Route note", "1.0", { "First line", "Second line" } }));

	ASSERT_TRUE(s421.routeInfo.has_value());
	const S421RouteInfo& info = *s421.routeInfo;
	EXPECT_EQ(info.id, "RTE.INFO");
	EXPECT_EQ(info.routeInfoName, "Busan approach");
	EXPECT_EQ(info.routeInfoAuthor, "Test Author");
	EXPECT_EQ(info.routeInfoDescription, "Fairway & berth");
	EXPECT_EQ(info.routeInfoStatus, "Planned");
	EXPECT_EQ(info.routeInfoMasterApproval, true);
	EXPECT_EQ(info.routeInfoDeparturePortID1, "KRPUS");
	// White space inside the name of an enumeration value is one space.
	EXPECT_EQ(info.routeInfoVesselType, "Cargo ship, container ship");
	EXPECT_EQ(info.routeInfoVesselMMSI, "440123456");
	EXPECT_EQ(info.routeInfoDraftMax, 7.5);
	EXPECT_FALSE(info.routeInfoArrivalPortID1.has_value());

	ASSERT_TRUE(s421.routeSchedule.has_value());
	EXPECT_EQ(s421.routeSchedule->routeScheduleID, 1);
	EXPECT_EQ(s421.routeSchedule->routeScheduleName, "Plan A");
}

TEST(S421File, RoundTripsTheInlineDataset)
{
	const RoutePlan imported = planOf(ReadS421(kS421V2Inline));
	const std::string exportedGml = WriteS421(imported);
	const auto reRead = ReadS421(exportedGml);
	const RoutePlan reImported = planOf(reRead);
	EXPECT_TRUE(reRead.warnings.empty());

	EXPECT_EQ(reImported.id, imported.id);
	EXPECT_EQ(reImported.name, imported.name);
	EXPECT_EQ(reImported.createdAt, imported.createdAt);
	EXPECT_EQ(reImported.updatedAt, imported.updatedAt);
	// Nothing was missing from the legs, so nothing was filled in: the route is the same throughout.
	EXPECT_EQ(reImported.route, imported.route);
	EXPECT_EQ(reImported.actionPoints, imported.actionPoints);
	EXPECT_EQ(reImported.s421, imported.s421);
	EXPECT_EQ(WriteS421(reImported), exportedGml);

	EXPECT_TRUE(contains(exportedGml, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"));
	EXPECT_TRUE(contains(exportedGml, "<Dataset gml:id=\"S421.TST.INLIN.00001\" xmlns=\"http://www.iec.ch/S421/2.0\""));
	EXPECT_TRUE(contains(exportedGml, "<routeInfoDescription>Fairway &amp; berth</routeInfoDescription>"));
	EXPECT_TRUE(contains(exportedGml, "<gml:pos srsName=\"http://www.opengis.net/def/crs/EPSG/0/4326\">35.2512345 129.4</gml:pos>"));
	EXPECT_TRUE(contains(exportedGml, "<routeScheduleElementETA>2026-06-17T21:30:00Z</routeScheduleElementETA>"));
	// The envelope the dataset came with still holds the route, so it is kept.
	EXPECT_TRUE(contains(exportedGml, "<gml:lowerCorner>34.5 128.5</gml:lowerCorner>"));
}

TEST(S421File, FillsInALegFromItsWaypointInline)
{
	RoutePlan plan = planOf(ReadS421(kS421V2Inline));
	ASSERT_EQ(plan.route.size(), 3u);
	plan.route[1].leg.reset();
	plan.route[1].xtlPort = 0.3;
	plan.route[1].xtlStarboard = 0.31;
	plan.route[1].speed = 11.0;
	plan.route[1].remark = "No leg of its own";
	plan.s421->boundedBy.reset();
	plan.route[2].position.lat = 36.25;

	const std::string exportedGml = WriteS421V2(plan);
	const RoutePlan read = planOf(ReadS421V2(exportedGml));
	ASSERT_EQ(read.route.size(), 3u);

	// Cross-track limits are whole metres in the file.
	ASSERT_TRUE(read.route[1].leg.has_value());
	EXPECT_EQ(read.route[1].leg->routeWaypointLegPortXTDL, 556.0);
	EXPECT_EQ(read.route[1].leg->routeWaypointLegStarboardXTDL, 574.0);
	EXPECT_EQ(read.route[1].leg->routeWaypointLegSOGMax, 11.0);
	EXPECT_EQ(read.route[1].leg->routeWaypointLegGeometryType, "loxodrome");
	EXPECT_EQ(read.route[1].leg->routeWaypointLegNote, "No leg of its own");
	EXPECT_EQ(read.route[1].speed, 11.0);
	EXPECT_NEAR(read.route[1].xtlPort, 0.3, 0.5 / kMetresPerMile);
	EXPECT_NEAR(read.route[1].xtlStarboard, 0.31, 0.5 / kMetresPerMile);
	EXPECT_EQ(read.route[1].remark, "No leg of its own");

	// No envelope to keep: that of the waypoints and the action points.
	EXPECT_TRUE(contains(exportedGml, "<gml:lowerCorner>35 129</gml:lowerCorner>"));
	EXPECT_TRUE(contains(exportedGml, "<gml:upperCorner>36.25 129.9</gml:upperCorner>"));
	EXPECT_FALSE(contains(exportedGml, "srsDimension"));
}

TEST(S421File, RejectsWhatIsNotAValidDatasetInline)
{
	const std::string dataset(kS421V2Inline);

	// Not well-formed.
	const auto malformed = ReadS421(replacedOnce(dataset, "</RouteInfo>", ""));
	EXPECT_FALSE(malformed);
	EXPECT_TRUE(malformed.error.starts_with("Invalid GML dataset XML at ")) << malformed.error;

	// The first waypoint is departed from: no leg reaches it.
	const auto firstLeg = ReadS421(replacedOnce(dataset,
		"<routeWaypointCollection xlink:href=\"#RTE.WPTS\" xlink:title=\"routeWaypointComposition\" />",
		"<routeWaypointCollection xlink:href=\"#RTE.WPTS\" xlink:title=\"routeWaypointComposition\" /><routeWaypointLeg xlink:href=\"#RTE.WPT.LEG.1\" />"));
	EXPECT_EQ(firstLeg.error, "Invalid S-421 route: first RouteWaypoint RTE.WPT.1 must not reference RouteWaypointLeg RTE.WPT.LEG.1.");

	const auto noRoute = ReadS421(replacedOnce(replacedOnce(dataset, "<Route gml:id", "<Voyage gml:id"), "</Route>", "</Voyage>"));
	EXPECT_EQ(noRoute.error, "Missing Route node in S-421 dataset.");

	const auto noGeometry = ReadS421(replacedOnce(dataset, "<gml:pos srsName=\"http://www.opengis.net/def/crs/EPSG/0/4326\">35.0 129.0</gml:pos>", ""));
	EXPECT_EQ(noGeometry.error, "Waypoint RTE.WPT.1 does not have valid point geometry.");

	// Longitude first is not what EPSG:4326 says.
	const auto swapped = ReadS421(replacedOnce(dataset, ">35.0 129.0<", ">129.0 35.0<"));
	EXPECT_EQ(swapped.error, "Waypoint RTE.WPT.1 does not contain valid latitude/longitude coordinates.");

	const auto badNumber = ReadS421(replacedOnce(dataset, "<routeWaypointTurnRadius>0.8<", "<routeWaypointTurnRadius>wide<"));
	EXPECT_TRUE(badNumber.error.starts_with("Invalid S-421 GML file: Invalid Real value for attribute routeWaypointTurnRadius: wide")) << badNumber.error;

	const auto badBoolean = ReadS421(replacedOnce(dataset, "<routeWaypointFixed>true<", "<routeWaypointFixed>yes<"));
	EXPECT_TRUE(badBoolean.error.starts_with("Invalid S-421 GML file: Invalid Boolean value for attribute routeWaypointFixed: yes")) << badBoolean.error;

	const auto radiusTooLarge = ReadS421(replacedOnce(dataset, "<routeWaypointTurnRadius>0.8<", "<routeWaypointTurnRadius>8<"));
	EXPECT_TRUE(radiusTooLarge.error.starts_with("Invalid S-421 route: route.1.radius")) << radiusTooLarge.error;

	const auto duplicateId = ReadS421(replacedOnce(dataset, "<RouteWaypoint gml:id=\"RTE.WPT.3\">", "<RouteWaypoint gml:id=\"RTE.WPT.2\">"));
	EXPECT_EQ(duplicateId.error, "Invalid S-421 GML file: Duplicate node ID: RTE.WPT.2");

	const std::size_t headerStart = dataset.find("<S100:DatasetIdentificationInformation>");
	const std::size_t headerEnd = dataset.find("</S100:DatasetIdentificationInformation>") + std::string_view("</S100:DatasetIdentificationInformation>").size();
	std::string withoutHeader = dataset;
	withoutHeader.erase(headerStart, headerEnd - headerStart);
	EXPECT_EQ(ReadS421(withoutHeader).error, "Invalid S-421 GML file: Missing DatasetIdentificationInformation element");

	const auto noTitle = ReadS421(replacedOnce(dataset, "<S100:datasetTitle>Inline test route</S100:datasetTitle>", ""));
	EXPECT_EQ(noTitle.error, "Invalid S-421 GML file: Invalid DatasetIdentificationInformation value: datasetTitle is required");
}

TEST(S421File, ReadsAroundWhatIsOnlyOddInline)
{
	const std::string dataset(kS421V2Inline);

	// A topic category outside the code list is a warning, not a refusal.
	const auto oddCategory = ReadS421(replacedOnce(dataset, ">transportation<", ">shipping<"));
	ASSERT_TRUE(oddCategory) << oddCategory.error;
	ASSERT_EQ(oddCategory.warnings.size(), 1u);
	EXPECT_TRUE(contains(oddCategory.warnings[0], "datasetTopicCategory"));
	EXPECT_EQ(oddCategory.plan->s421->dataSetIdentificationInformation->datasetTopicCategory, "shipping");

	// An envelope that is not latitude longitude is left out, and worked out again when written.
	const auto oddEnvelope = ReadS421(replacedOnce(dataset, "<gml:lowerCorner>34.5 128.5<", "<gml:lowerCorner>128.5 34.5<"));
	ASSERT_TRUE(oddEnvelope) << oddEnvelope.error;
	EXPECT_EQ(oddEnvelope.warnings.size(), 1u);
	ASSERT_TRUE(oddEnvelope.plan->s421->boundedBy.has_value());
	EXPECT_FALSE(oddEnvelope.plan->s421->boundedBy->envelope.has_value());
	EXPECT_TRUE(contains(WriteS421(*oddEnvelope.plan), "<gml:lowerCorner>35 129</gml:lowerCorner>"));

	// An empty element is an attribute without a value.
	const auto emptyRadius = ReadS421(replacedOnce(dataset, "<routeWaypointTurnRadius>0.8</routeWaypointTurnRadius>", "<routeWaypointTurnRadius/>"));
	ASSERT_TRUE(emptyRadius) << emptyRadius.error;
	EXPECT_FALSE(emptyRadius.plan->route[1].routeWaypointTurnRadius.has_value());
	EXPECT_EQ(emptyRadius.plan->route[1].radius, 0.0);
}

TEST(S421File, WritesARouteThatNeverWasAnS421File)
{
	const auto appended = AppendWaypoint(*AppendWaypoint(*AppendWaypoint({}, { 35.0, 129.0 }), { 35.2, 129.3 }), { 35.5, 129.9 });
	ASSERT_TRUE(appended.has_value());
	RoutePlan plan = NewRoutePlan("Fresh <route> & more", *appended, utc(2026, 1, 2, 3, 4, 5));
	plan.route[0].remark = "Cast off";
	ActionPoint actionPoint;
	actionPoint.position = { 35.1, 129.1 };
	actionPoint.name = "Call";
	actionPoint.requiredAction = "Report";
	actionPoint.timeToAct = -15.0;
	plan.actionPoints.push_back(actionPoint);

	const std::string gml = WriteS421(plan);
	const auto result = ReadS421(gml);
	const RoutePlan read = planOf(result);
	EXPECT_TRUE(result.warnings.empty());
	ASSERT_EQ(read.route.size(), 3u);

	EXPECT_EQ(read.id, plan.id);
	EXPECT_EQ(read.name, "Fresh <route> & more");
	EXPECT_EQ(read.createdAt, plan.updatedAt);
	for (std::size_t i = 0; i < 3; i++)
	{
		EXPECT_EQ(read.route[i].id, "RTE.WPT." + std::to_string(i + 1));
		EXPECT_EQ(read.route[i].type, plan.route[i].type);
		EXPECT_EQ(read.route[i].position, plan.route[i].position);
		EXPECT_EQ(read.route[i].routeWaypointID, static_cast<int>(i) + 1);
	}
	// The defaults: 5 knots, half a mile either side (926 m), a mile of turn radius.
	EXPECT_EQ(read.route[1].speed, 5.0);
	EXPECT_DOUBLE_EQ(read.route[1].xtlPort, 0.5);
	EXPECT_DOUBLE_EQ(read.route[1].xtlStarboard, 0.5);
	EXPECT_EQ(read.route[1].radius, 1.0);
	EXPECT_EQ(read.route[0].remark, "Cast off");
	EXPECT_TRUE(read.route[0].routeWaypointExtensions.empty());
	EXPECT_TRUE(ValidateRoute(read.route).empty()) << RouteIssueText(ValidateRoute(read.route));

	ASSERT_EQ(read.actionPoints.size(), 1u);
	EXPECT_EQ(read.actionPoints[0].id, "RTE.APT.1");
	EXPECT_EQ(read.actionPoints[0].name, "Call");
	EXPECT_EQ(read.actionPoints[0].timeToAct, -15.0);
	EXPECT_EQ(read.actionPoints[0].requiredActionDescription, "");
	EXPECT_EQ(read.actionPoints[0].position, actionPoint.position);

	// What the schema requires is there though the plan had none of it.
	ASSERT_TRUE(read.s421.has_value());
	EXPECT_EQ(read.s421->routeFormatVersion, "2.0");
	EXPECT_EQ(read.s421->routeEditionNo, 1);
	EXPECT_EQ(read.s421->routeInfo->routeInfoStatus, "Initial");
	EXPECT_EQ(read.s421->routeInfo->routeInfoAuthor, "");
	EXPECT_EQ(read.s421->dataSetIdentificationInformation->datasetReferenceDate, "2026-01-02");
	EXPECT_EQ(read.s421->dataSetIdentificationInformation->datasetTitle, "Fresh <route> & more");
	EXPECT_FALSE(read.s421->routeSchedule.has_value());
	EXPECT_FALSE(contains(gml, "<RouteSchedule"));
	EXPECT_TRUE(std::regex_search(gml, std::regex(R"(<Dataset gml:id="S421\.GEN\.[A-Z0-9]{5}\.\d{5}")")));
}

TEST(S421File, AnRtzRouteGoesThroughS421AndBack)
{
	const RoutePlan fromRtz = planOf(ReadRtz(kRtzV1_2Inline));
	const std::string gml = WriteS421(fromRtz);
	const RoutePlan fromS421 = planOf(ReadS421(gml));
	ASSERT_EQ(fromS421.route.size(), fromRtz.route.size());

	// RTZ spells the geometry types with a capital; S-421 does not.
	EXPECT_TRUE(contains(gml, "<routeWaypointLegGeometryType>orthodrome</routeWaypointLegGeometryType>"));
	EXPECT_FALSE(contains(gml, "Orthodrome"));
	for (std::size_t i = 0; i < fromRtz.route.size(); i++)
	{
		EXPECT_EQ(fromS421.route[i].type, fromRtz.route[i].type);
		EXPECT_EQ(fromS421.route[i].position, fromRtz.route[i].position);
		EXPECT_EQ(fromS421.route[i].name, fromRtz.route[i].name);
		EXPECT_EQ(fromS421.route[i].remark, fromRtz.route[i].remark);
		if (i > 0)
		{
			EXPECT_EQ(fromS421.route[i].speed, fromRtz.route[i].speed);
			// To the metre.
			EXPECT_NEAR(fromS421.route[i].xtlPort, fromRtz.route[i].xtlPort, 0.5 / kMetresPerMile);
			EXPECT_NEAR(fromS421.route[i].xtlStarboard, fromRtz.route[i].xtlStarboard, 0.5 / kMetresPerMile);
		}
	}
	EXPECT_EQ(fromS421.route[1].radius, 0.3);
	EXPECT_EQ(fromS421.route[0].manualSchedule->routeScheduleElementETD, fromRtz.route[0].manualSchedule->routeScheduleElementETD);
	EXPECT_EQ(fromS421.route[3].manualSchedule->routeScheduleElementNote, "Wait two hours");
	EXPECT_EQ(fromS421.route[1].calculatedSchedule->routeScheduleElementETA, fromRtz.route[1].calculatedSchedule->routeScheduleElementETA);

	const RoutePlan backToRtz = planOf(ReadRtz(WriteRtz(fromS421)));
	ASSERT_EQ(backToRtz.route.size(), fromRtz.route.size());
	EXPECT_EQ(namesOf(backToRtz.route), namesOf(fromRtz.route));
	EXPECT_EQ(backToRtz.route[2].speed, fromRtz.route[2].speed);
}

TEST(S421File, ImportsTheFullGenericTestDatasetIntoTheRouteModel)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const RoutePlan routePlan = planOf(ReadS421(fullRouteGml));
	ASSERT_EQ(routePlan.route.size(), 10u);
	ASSERT_TRUE(routePlan.s421.has_value());
	ASSERT_TRUE(routePlan.s421->routeInfo.has_value());

	EXPECT_EQ(routePlan.id, "9ce44ee8-5345-479c-b53d-43e34b97eba6");
	EXPECT_EQ(routePlan.route.front().type, WaypointType::Start);
	EXPECT_EQ(routePlan.route.back().type, WaypointType::End);
	EXPECT_FALSE(routePlan.route[0].leg.has_value());
	EXPECT_EQ(routePlan.route[0].position.lat, 22.0758351);
	EXPECT_EQ(routePlan.route[0].position.lon, 118.594834);
	EXPECT_EQ(routePlan.s421->routeInfo->routeInfoName, routePlan.name);
	EXPECT_EQ(routePlan.s421->routeInfo->routeInfoVesselType, "Cargo ship, container ship");
	EXPECT_EQ(routePlan.s421->routeInfo->routeInfoAuthor, "Andy Nibbs");
	EXPECT_TRUE(std::all_of(routePlan.route.begin() + 1, routePlan.route.end(), [](const Waypoint& waypoint) { return waypoint.leg.has_value(); }));
	EXPECT_TRUE(std::all_of(routePlan.route.begin(), routePlan.route.end(), [](const Waypoint& waypoint) { return waypoint.manualSchedule.has_value(); }));
	EXPECT_EQ(routePlan.route[1].leg->routeWaypointLegGeometryType, "loxodrome");
	ASSERT_EQ(routePlan.actionPoints.size(), 1u);
	EXPECT_EQ(routePlan.actionPoints[0].timeToAct, 10.0);
}

TEST(S421File, ImportsFlatRouteExtensionsBlocksIntoTheExtensionModel)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const RoutePlan routePlan = planOf(ReadS421(fullRouteGml));
	ASSERT_FALSE(routePlan.route.empty());

	EXPECT_EQ(routePlan.s421->routeExtensions, (std::vector<S421RouteExtension>{
		{ "11a", "Test route extension", "1.0", { "Additional information of route" } } }));
	EXPECT_EQ(routePlan.route[0].routeWaypointExtensions, (std::vector<S421RouteExtension>{
		{ "11a", "Test route waypoint-1", "1.0", { "Additional information of route waypoint-1" } } }));
}

TEST(S421File, AcceptsBoundedBySrsDimensionAsAnXmlAttribute)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const std::string gmlWithSrsDimension = replacedOnce(fullRouteGml,
		"<gml:Envelope srsName=\"http://www.opengis.net/def/crs/EPSG/0/4326\">",
		"<gml:Envelope srsName=\"http://www.opengis.net/def/crs/EPSG/0/4326\" srsDimension=\"2\">");
	ASSERT_NE(gmlWithSrsDimension, fullRouteGml);

	const RoutePlan routePlan = planOf(ReadS421(gmlWithSrsDimension));
	ASSERT_TRUE(routePlan.s421.has_value());
	ASSERT_TRUE(routePlan.s421->boundedBy.has_value());
	ASSERT_TRUE(routePlan.s421->boundedBy->envelope.has_value());
	EXPECT_EQ(routePlan.s421->boundedBy->envelope->lowerCorner.lat, 5.9225659);
	EXPECT_EQ(routePlan.s421->boundedBy->envelope->upperCorner.lon, 118.594834);
}

TEST(S421File, RejectsMalformedXmlBeforeResolvingDatasetNodes)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	// The first leg loses its end tag.
	std::string malformedGml = fullRouteGml;
	const std::size_t secondLeg = malformedGml.find("<RouteWaypointLeg gml:id=\"RTE.WPT.LEG.2\">");
	ASSERT_NE(secondLeg, std::string::npos);
	const std::size_t endTag = malformedGml.rfind("</RouteWaypointLeg>", secondLeg);
	ASSERT_NE(endTag, std::string::npos);
	malformedGml.erase(endTag, std::string_view("</RouteWaypointLeg>").size());

	const auto result = ReadS421(malformedGml);
	EXPECT_FALSE(result);
	EXPECT_TRUE(result.error.starts_with("Invalid GML dataset XML at ")) << result.error;
}

TEST(S421File, RejectsARouteWhoseFirstWaypointReferencesALeg)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	std::string invalidFirstWaypointLegGml = fullRouteGml;
	const std::size_t waypoint = invalidFirstWaypointLegGml.find("<RouteWaypoint gml:id=\"RTE.WPT.1\">");
	ASSERT_NE(waypoint, std::string::npos);
	const std::size_t collection = invalidFirstWaypointLegGml.find("<routeWaypointCollection", waypoint);
	ASSERT_NE(collection, std::string::npos);
	const std::size_t collectionEnd = invalidFirstWaypointLegGml.find("/>", collection) + 2;
	invalidFirstWaypointLegGml.insert(collectionEnd, "\n<routeWaypointLeg xlink:href=\"#RTE.WPT.LEG.1\" xlink:title=\"routeWaypointLegComposition\" />");

	const auto result = ReadS421(invalidFirstWaypointLegGml);
	EXPECT_FALSE(result);
	EXPECT_TRUE(std::regex_search(result.error, std::regex("first RouteWaypoint .* must not reference RouteWaypointLeg"))) << result.error;
}

TEST(S421File, RoundTripsTheFullDatasetWithoutDroppingRouteOrS421Metadata)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const RoutePlan importedRoutePlan = planOf(ReadS421(fullRouteGml));
	ASSERT_TRUE(importedRoutePlan.s421.has_value());

	const std::string exportedGml = WriteS421(importedRoutePlan);
	const RoutePlan reImportedRoutePlan = planOf(ReadS421(exportedGml));

	EXPECT_EQ(reImportedRoutePlan.id, importedRoutePlan.id);
	EXPECT_EQ(reImportedRoutePlan.name, importedRoutePlan.name);
	EXPECT_EQ(reImportedRoutePlan.createdAt, importedRoutePlan.createdAt);
	EXPECT_EQ(reImportedRoutePlan.updatedAt, importedRoutePlan.updatedAt);
	EXPECT_EQ(withoutSynthesizedLegFields(reImportedRoutePlan.route), withoutSynthesizedLegFields(importedRoutePlan.route));
	EXPECT_EQ(withoutActionPointIds(reImportedRoutePlan.actionPoints), withoutActionPointIds(importedRoutePlan.actionPoints));

	// The envelope of the file does not hold every waypoint, so it is worked out again.
	S421RouteMetadata expected = *importedRoutePlan.s421;
	S421Envelope envelope;
	envelope.lowerCorner.lat = 4.4938137;
	envelope.lowerCorner.lon = 105.8900548;
	envelope.upperCorner.lat = 22.0758351;
	envelope.upperCorner.lon = 118.594834;
	expected.boundedBy = S421BoundingShape{ envelope, std::nullopt };
	EXPECT_EQ(reImportedRoutePlan.s421, expected);
}

TEST(S421File, RoundTripsTheBasicDataset)
{
	LOAD_SAMPLE_OR_SKIP(basicRouteGml, kS421Basic);
	const RoutePlan importedRoutePlan = planOf(ReadS421(basicRouteGml));
	const RoutePlan reImportedRoutePlan = planOf(ReadS421(WriteS421(importedRoutePlan)));
	ASSERT_TRUE(importedRoutePlan.s421.has_value());
	ASSERT_TRUE(importedRoutePlan.s421->routeInfo.has_value());

	EXPECT_EQ(importedRoutePlan.s421->routeInfo->routeInfoAuthor, "Korea VTS");
	EXPECT_EQ(withoutSynthesizedLegFields(reImportedRoutePlan.route), withoutSynthesizedLegFields(importedRoutePlan.route));
	EXPECT_EQ(withoutActionPointIds(reImportedRoutePlan.actionPoints), withoutActionPointIds(importedRoutePlan.actionPoints));
}

TEST(S421File, ExportsAssociationCodesViaXlinkTitleInsteadOfXlinkArcrole)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const std::string exportedGml = WriteS421(planOf(ReadS421(fullRouteGml)));

	EXPECT_FALSE(contains(exportedGml, "xlink:arcrole"));
	EXPECT_TRUE(contains(exportedGml, "<routeInfo xlink:href=\"#RTE.INFO\" xlink:title=\"routeInfoComposition\" />"));
	EXPECT_TRUE(contains(exportedGml, "<routeInfoCollection xlink:href=\"#RTE\" xlink:title=\"routeInfoComposition\" />"));
	EXPECT_TRUE(contains(exportedGml, "<routeSchedulesCollection xlink:href=\"#RTE\" xlink:title=\"routeSchedulesComposition\" />"));
	EXPECT_TRUE(contains(exportedGml, "<routeScheduleManualCollection xlink:href=\"#RTE.SCHED.1\" xlink:title=\"routeScheduleManualComposition\" />"));
	EXPECT_TRUE(contains(exportedGml, "<routeScheduleElementManual xlink:href=\"#RTE.SCHED.1.MAN.ELEMENT.1\" xlink:title=\"routeScheduleElementManualComposition\" />"));
	EXPECT_TRUE(contains(exportedGml, "<scheduleOf xlink:href=\"#RTE.SCHED.1.MAN.ELEMENT.1\" xlink:title=\"routeWaypointSchedule\" />"));
	EXPECT_TRUE(contains(exportedGml, "<targetWaypoint xlink:href=\"#RTE.WPT.1\" xlink:title=\"routeWaypointSchedule\" />"));
}

TEST(S421File, ExportsRouteWaypointLegWithoutGeometryAndWithARequiredGeometryType)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const std::string exportedGml = WriteS421(planOf(ReadS421(fullRouteGml)));

	EXPECT_FALSE(contains(exportedGml, "<gml:posList"));
	EXPECT_EQ(countOf(exportedGml, "<routeWaypointLegGeometryType>loxodrome</routeWaypointLegGeometryType>"), 9u);
}

TEST(S421File, ExportsThe20260624DatasetEnvelope)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const std::string exportedGml = WriteS421(planOf(ReadS421(fullRouteGml)));

	EXPECT_TRUE(contains(exportedGml, "xsi:schemaLocation=\"http://www.iec.ch/S421/2.0 ./S-421_schema_2.0.0-20260624.xsd\""));
	EXPECT_TRUE(contains(exportedGml, "xmlns:S421=\"http://www.iec.ch/S421/2.0\""));
	EXPECT_TRUE(contains(exportedGml, "<S100:productEdition>2.0.0</S100:productEdition>"));
	EXPECT_TRUE(contains(exportedGml, "<routeFormatVersion>2.0</routeFormatVersion>"));
}

TEST(S421File, PreservesAStartWaypointRemarkViaWaypointExtensions)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const RoutePlan importedRoutePlan = planOf(ReadS421(fullRouteGml));
	ASSERT_FALSE(importedRoutePlan.route.empty());
	RoutePlan editedRoutePlan = importedRoutePlan;
	editedRoutePlan.route[0].remark = "Pilot boarding at departure fairway";

	const std::string exportedGml = WriteS421(editedRoutePlan);
	const RoutePlan reImportedRoutePlan = planOf(ReadS421(exportedGml));
	ASSERT_FALSE(reImportedRoutePlan.route.empty());

	EXPECT_TRUE(std::regex_search(exportedGml, std::regex(
		R"(<routeWaypointExtensions>\s*<routeExtensionsManufacturerId>bluemap</routeExtensionsManufacturerId>\s*<routeExtensionsName>startWaypointRemark</routeExtensionsName>)")));
	EXPECT_TRUE(contains(exportedGml, "<routeExtensionsContent>Pilot boarding at departure fairway</routeExtensionsContent>"));
	EXPECT_EQ(reImportedRoutePlan.route[0].remark, "Pilot boarding at departure fairway");
	EXPECT_EQ(reImportedRoutePlan.route[0].routeWaypointExtensions, importedRoutePlan.route[0].routeWaypointExtensions);
}

TEST(S421File, PreservesImportedDatasetMetadataAndScheduleInstantsWhenExporting)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const std::string exportedGml = WriteS421(planOf(ReadS421(fullRouteGml)));

	EXPECT_TRUE(contains(exportedGml, "<S100:datasetTitle>S-421.Full.Test.Data</S100:datasetTitle>"));
	EXPECT_TRUE(contains(exportedGml, "<routeInfoAuthor>Andy Nibbs</routeInfoAuthor>"));
	EXPECT_TRUE(contains(exportedGml, "<routeInfoVesselType>Cargo ship, container ship</routeInfoVesselType>"));
	EXPECT_TRUE(contains(exportedGml, "<RouteActionPoints"));
	EXPECT_TRUE(contains(exportedGml, "<routeActionPointName>VTS Report</routeActionPointName>"));
	EXPECT_TRUE(contains(exportedGml, "<routeScheduleElementETD>2026-06-17T15:00:00Z</routeScheduleElementETD>"));
	EXPECT_TRUE(contains(exportedGml, "<gml:lowerCorner>4.4938137 105.8900548</gml:lowerCorner>"));
	EXPECT_TRUE(contains(exportedGml, "<gml:upperCorner>22.0758351 118.594834</gml:upperCorner>"));
}

TEST(S421File, ExportsUniqueGmlIdsAfterInsertingAWaypointIntoAnImportedRoute)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const RoutePlan importedRoutePlan = planOf(ReadS421(fullRouteGml));
	Position inserted;
	inserted.lat = 21.5;
	inserted.lon = 118.4;
	const auto route = InsertWaypoint(importedRoutePlan.route, 1, inserted);
	ASSERT_TRUE(route.has_value());
	RoutePlan editedRoutePlan = importedRoutePlan;
	editedRoutePlan.route = *route;

	const std::string exportedGml = WriteS421(editedRoutePlan);
	const std::vector<std::string> gmlIds = gmlIdsOf(exportedGml);

	EXPECT_EQ(std::set<std::string>(gmlIds.begin(), gmlIds.end()).size(), gmlIds.size());
	EXPECT_TRUE(contains(exportedGml, "<gml:pos srsName=\"http://www.opengis.net/def/crs/EPSG/0/4326\">21.5 118.4</gml:pos>"));
	EXPECT_EQ(planOf(ReadS421(exportedGml)).route.size(), importedRoutePlan.route.size() + 1);
}

TEST(S421File, ExportsAnnexDStyleGmlIdsInsteadOfTransientObjectIds)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const RoutePlan importedRoutePlan = planOf(ReadS421(fullRouteGml));
	ASSERT_GE(importedRoutePlan.route.size(), 2u);
	ASSERT_FALSE(importedRoutePlan.actionPoints.empty());
	ASSERT_NE(importedRoutePlan.route[1].type, WaypointType::Start);

	RoutePlan editedRoutePlan = importedRoutePlan;
	for (std::size_t index = 0; index < editedRoutePlan.route.size(); index++)
	{
		Waypoint& waypoint = editedRoutePlan.route[index];
		if (index == 1)
		{
			waypoint.id = "TRANSIENT.WPT.999";
			if (!waypoint.leg)
			{
				waypoint.leg = S421WaypointLeg{};
			}
			waypoint.leg->id = "TRANSIENT.LEG.999";
			if (!waypoint.manualSchedule)
			{
				waypoint.manualSchedule = S421ScheduleElement{};
				waypoint.manualSchedule->routeWaypointID = waypoint.routeWaypointID;
				waypoint.manualSchedule->routeScheduleElementPlanSOG = waypoint.speed;
			}
			waypoint.manualSchedule->id = "TRANSIENT.SCHEDULE.999";
		}
		else
		{
			waypoint.id = "TRANSIENT.WPT." + std::to_string(index + 1);
		}
	}
	editedRoutePlan.actionPoints[0].id = "TRANSIENT.APT.999";
	editedRoutePlan.actionPoints[0].actionPointID = "42";
	if (!editedRoutePlan.s421->routeSchedule)
	{
		editedRoutePlan.s421->routeSchedule = S421RouteSchedule{};
	}
	editedRoutePlan.s421->routeSchedule->routeScheduleID = 7;

	const std::string exportedGml = WriteS421(editedRoutePlan);

	EXPECT_TRUE(contains(exportedGml, "<Route gml:id=\"RTE\">"));
	EXPECT_TRUE(contains(exportedGml, "<RouteWaypoints gml:id=\"RTE.WPTS\">"));
	EXPECT_TRUE(contains(exportedGml, "<RouteWaypoint gml:id=\"RTE.WPT.2\">"));
	EXPECT_TRUE(contains(exportedGml, "<RouteWaypointLeg gml:id=\"RTE.WPT.LEG.1\">"));
	EXPECT_TRUE(contains(exportedGml, "<RouteSchedule gml:id=\"RTE.SCHED.7\">"));
	EXPECT_TRUE(contains(exportedGml, "<RouteActionPoint gml:id=\"RTE.APT.42\">"));
	EXPECT_FALSE(contains(exportedGml, "TRANSIENT.WPT."));
	EXPECT_FALSE(contains(exportedGml, "TRANSIENT.APT."));
	EXPECT_FALSE(contains(exportedGml, "TRANSIENT.LEG."));
	EXPECT_FALSE(contains(exportedGml, "TRANSIENT.SCHEDULE."));
}

TEST(S421File, UsesAnAnnexDShapedDatasetIdentifierWhenSourceMetadataIsAbsent)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	RoutePlan routePlan = planOf(ReadS421(fullRouteGml));
	ASSERT_TRUE(routePlan.s421.has_value());
	routePlan.s421->datasetId.reset();
	routePlan.s421->dataSetIdentificationInformation.reset();
	const std::string exportedGml = WriteS421(routePlan);

	EXPECT_TRUE(std::regex_search(exportedGml, std::regex(R"(<Dataset gml:id="S421\.GEN\.[A-Z0-9]{5}\.\d{5}")")));
	EXPECT_TRUE(std::regex_search(exportedGml, std::regex(R"(<S100:datasetFileIdentifier>S421\.GEN\.[A-Z0-9]{5}\.\d{5}</S100:datasetFileIdentifier>)")));
}

TEST(S421File, SynthesizesRouteWaypointLegsFromWaypointFieldsWhenLegMetadataIsAbsent)
{
	LOAD_SAMPLE_OR_SKIP(fullRouteGml, kS421Full);
	const RoutePlan importedRoutePlan = planOf(ReadS421(fullRouteGml));
	ASSERT_GE(importedRoutePlan.route.size(), 2u);
	RoutePlan withoutLegs = importedRoutePlan;
	for (Waypoint& waypoint : withoutLegs.route)
	{
		waypoint.leg.reset();
	}

	const std::string exportedGml = WriteS421(withoutLegs);
	const RoutePlan reImportedRoutePlan = planOf(ReadS421(exportedGml));
	ASSERT_EQ(reImportedRoutePlan.route.size(), importedRoutePlan.route.size());

	EXPECT_EQ(countOf(exportedGml, "<RouteWaypointLeg "), importedRoutePlan.route.size() - 1);
	EXPECT_TRUE(contains(exportedGml, "<routeWaypointLegSOGMax>"));
	EXPECT_TRUE(std::all_of(reImportedRoutePlan.route.begin() + 1, reImportedRoutePlan.route.end(), [](const Waypoint& waypoint) { return waypoint.leg.has_value(); }));
	EXPECT_EQ(reImportedRoutePlan.route[1].leg->routeWaypointLegSOGMax, withoutLegs.route[1].speed);
}

TEST(S421File, ReadsEverySampleOfThe20260624Edition)
{
	const std::filesystem::path folder = samplesRoot() / "S421" / "2026-06-24";
	if (!std::filesystem::is_directory(folder))
	{
		GTEST_SKIP() << "Route samples not found: " << folder.string();
	}
	std::size_t read = 0;
	for (const auto& entry : std::filesystem::directory_iterator(folder))
	{
		// The -ERROR sample is one that has to be refused.
		const std::string name = entry.path().filename().string();
		if (entry.path().extension() != ".gml" || contains(name, "ERROR"))
		{
			continue;
		}
		SCOPED_TRACE(name);
		const auto result = ReadS421File(entry.path());
		ASSERT_TRUE(result) << result.error;
		read++;
		const RoutePlan again = planOf(ReadS421(WriteS421(*result.plan)));
		EXPECT_EQ(again.id, result.plan->id);
		EXPECT_EQ(withoutSynthesizedLegFields(again.route), withoutSynthesizedLegFields(result.plan->route));
	}
	EXPECT_GE(read, 1u);
}

// ---------------------------------------------------------------------------------------------
// S-421 1.0
// ---------------------------------------------------------------------------------------------

TEST(S421V1File, ImportsTheInlineV1DatasetIntoTheRouteModel)
{
	const RoutePlan routePlan = planOf(ReadS421(kS421V1Inline));
	ASSERT_EQ(routePlan.route.size(), 3u);
	ASSERT_TRUE(routePlan.s421.has_value());
	const S421RouteMetadata& s421 = *routePlan.s421;

	EXPECT_EQ(routePlan.id, "TST.001");
	EXPECT_EQ(routePlan.name, "LEGACY_ROUTE");
	// A time without a zone is UTC.
	EXPECT_EQ(routePlan.createdAt, utc(2026, 8, 13, 7, 6, 21));
	EXPECT_TRUE(ValidateRoute(routePlan.route).empty()) << RouteIssueText(ValidateRoute(routePlan.route));

	// In the order of routeWaypointID, not of the file; longitude latitude turned round.
	EXPECT_EQ(namesOf(routePlan.route), (std::vector<std::optional<std::string>>{ "WP1", "WP2", "WP3" }));
	EXPECT_EQ(routePlan.route[0].type, WaypointType::Start);
	EXPECT_EQ(routePlan.route[0].position.lat, 34.55);
	EXPECT_EQ(routePlan.route[0].position.lon, 126.98);
	EXPECT_EQ(routePlan.route[0].routeWaypointFixed, true);
	EXPECT_FALSE(routePlan.route[0].leg.has_value());
	ASSERT_TRUE(routePlan.route[0].manualSchedule.has_value());
	EXPECT_EQ(routePlan.route[0].manualSchedule->routeScheduleElementETD, utc(2026, 8, 16, 10));

	// The legs go to the waypoints by the number their ids end in: leg 1 reaches waypoint 2.
	const Waypoint& second = routePlan.route[1];
	EXPECT_EQ(second.type, WaypointType::Intermediate);
	EXPECT_EQ(second.speed, 20.0);
	EXPECT_EQ(second.radius, 0.5);
	EXPECT_DOUBLE_EQ(second.xtlPort, 500.0 / kMetresPerMile);
	EXPECT_DOUBLE_EQ(second.xtlStarboard, 250.0 / kMetresPerMile);
	EXPECT_EQ(second.remark, "Narrow");
	ASSERT_TRUE(second.leg.has_value());
	EXPECT_EQ(second.leg->id, "RTE.WPT.LEG.1");
	EXPECT_EQ(second.leg->routeWaypointLegGeometryType, "loxodrome");
	EXPECT_FALSE(second.manualSchedule.has_value());

	const Waypoint& third = routePlan.route[2];
	EXPECT_EQ(third.type, WaypointType::End);
	EXPECT_EQ(third.speed, 15.0);
	EXPECT_EQ(third.xtlPort, 0.0);
	EXPECT_EQ(third.leg->routeWaypointLegGeometryType, "orthodrome");
	// A schedule element that only refers back to its schedule still finds its waypoint.
	ASSERT_TRUE(third.manualSchedule.has_value());
	EXPECT_EQ(third.manualSchedule->routeScheduleElementPlanSOG, 15.0);
	EXPECT_EQ(third.manualSchedule->routeScheduleElementETA, utc(2026, 8, 16, 16, 0, 3));

	ASSERT_EQ(routePlan.actionPoints.size(), 2u);
	const ActionPoint& radio = routePlan.actionPoints[0];
	EXPECT_EQ(radio.id, "RTE.APT.1");
	EXPECT_EQ(radio.actionPointID, "1");
	EXPECT_EQ(radio.name, "Radio");
	EXPECT_EQ(radio.radius, 1.5);
	EXPECT_EQ(radio.timeToAct, 8.0);
	EXPECT_EQ(radio.requiredAction, "1");
	EXPECT_EQ(radio.position.lat, 34.5);
	EXPECT_EQ(radio.position.lon, 126.95);
	EXPECT_EQ(radio.extensions, (std::vector<S421RouteExtension>{ { "AAA", "Test", "1", { "check actionpoint" } } }));
	// Of a curve, the first position.
	EXPECT_EQ(routePlan.actionPoints[1].position.lat, 34.41);
	EXPECT_EQ(routePlan.actionPoints[1].position.lon, 127.01);

	// The 1.0 format version does not stay with the plan.
	EXPECT_FALSE(s421.routeFormatVersion.has_value());
	EXPECT_FALSE(s421.dataSetIdentificationInformation.has_value());
	EXPECT_FALSE(s421.boundedBy.has_value());
	EXPECT_EQ(s421.routeEditionNo, 2);
	EXPECT_EQ(s421.routeExtensions, (std::vector<S421RouteExtension>{ { "ACME", "objects", "1", { "object id=\"17\"", "object id=\"5\"" } } }));
	ASSERT_TRUE(s421.routeInfo.has_value());
	EXPECT_EQ(s421.routeInfo->routeInfoStatus, "2");
	EXPECT_EQ(s421.routeInfo->routeInfoVesselType, "1");
	EXPECT_EQ(s421.routeInfo->routeInfoDeparturePortCall, "ABCD");
	EXPECT_EQ(s421.routeInfo->routeInfoVesselMMSI, "440123456");
	ASSERT_TRUE(s421.routeSchedule.has_value());
	EXPECT_EQ(s421.routeSchedule->routeScheduleID, 1);
}

TEST(S421V1File, RoundTripsTheInlineRouteThroughV1WriteAndV1Parse)
{
	const RoutePlan original = planOf(ReadS421V1(kS421V1Inline));
	const std::string v1Gml = WriteS421(original, S421Version::V1);

	EXPECT_TRUE(contains(v1Gml, "xmlns:S421=\"http://www.iho.int/S421/gml/cs0/1.0\""));
	EXPECT_TRUE(contains(v1Gml, "<routeFormatVersion>1.0</routeFormatVersion>"));
	EXPECT_TRUE(contains(v1Gml, "<S421:RouteActionPoint "));
	EXPECT_TRUE(contains(v1Gml, "<routeWaypointLegGeometryType>2</routeWaypointLegGeometryType>"));
	// Longitude latitude, as the files of this edition have it.
	EXPECT_TRUE(contains(v1Gml, "<gml:pos>126.98 34.55</gml:pos>"));
	EXPECT_TRUE(contains(v1Gml, "<routeActionPointRadius>1.5</routeActionPointRadius>"));
	EXPECT_TRUE(contains(v1Gml, "<routeInfoDeparturePortcall>ABCD</routeInfoDeparturePortcall>"));
	EXPECT_EQ(WriteS421V1(original).size(), v1Gml.size());

	const RoutePlan reparsed = planOf(ReadS421(v1Gml));
	ASSERT_EQ(reparsed.route.size(), original.route.size());
	EXPECT_EQ(reparsed.id, original.id);
	EXPECT_EQ(reparsed.name, original.name);
	EXPECT_EQ(reparsed.createdAt, original.createdAt);
	for (std::size_t i = 0; i < original.route.size(); i++)
	{
		EXPECT_EQ(reparsed.route[i].type, original.route[i].type);
		EXPECT_EQ(reparsed.route[i].position, original.route[i].position);
		EXPECT_EQ(reparsed.route[i].name, original.route[i].name);
		EXPECT_EQ(reparsed.route[i].speed, original.route[i].speed);
		EXPECT_EQ(reparsed.route[i].xtlPort, original.route[i].xtlPort);
		EXPECT_EQ(reparsed.route[i].xtlStarboard, original.route[i].xtlStarboard);
		EXPECT_EQ(reparsed.route[i].radius, original.route[i].radius);
		EXPECT_EQ(reparsed.route[i].remark, original.route[i].remark);
		EXPECT_EQ(reparsed.route[i].routeWaypointFixed, original.route[i].routeWaypointFixed);
	}
	EXPECT_EQ(reparsed.route[2].leg->routeWaypointLegGeometryType, "orthodrome");
	EXPECT_EQ(reparsed.route[0].manualSchedule->routeScheduleElementETD, original.route[0].manualSchedule->routeScheduleElementETD);
	EXPECT_EQ(reparsed.route[2].manualSchedule->routeScheduleElementETA, original.route[2].manualSchedule->routeScheduleElementETA);
	EXPECT_EQ(reparsed.route[2].manualSchedule->routeScheduleElementPlanSOG, 15.0);
	ASSERT_EQ(reparsed.actionPoints.size(), 2u);
	EXPECT_EQ(reparsed.actionPoints[0].position, original.actionPoints[0].position);
	EXPECT_EQ(reparsed.actionPoints[0].radius, 1.5);
	EXPECT_EQ(reparsed.actionPoints[0].timeToAct, 8.0);
	EXPECT_EQ(reparsed.actionPoints[1].requiredActionDescription, "Report to VTS");
	EXPECT_EQ(reparsed.s421->routeInfo->routeInfoDeparturePortCall, "ABCD");
	EXPECT_EQ(reparsed.s421->routeInfo->routeInfoStatus, "2");
	EXPECT_EQ(reparsed.s421->routeEditionNo, 2);
}

TEST(S421V1File, ReExportsTheInlineV1RouteAsV2Gml)
{
	const RoutePlan routePlan = planOf(ReadS421(kS421V1Inline));
	const std::string v2Gml = WriteS421(routePlan);
	EXPECT_TRUE(contains(v2Gml, "xmlns=\"http://www.iec.ch/S421/2.0\""));
	EXPECT_TRUE(contains(v2Gml, "<routeFormatVersion>2.0</routeFormatVersion>"));
	// Latitude longitude, as edition 2.0 has it.
	EXPECT_TRUE(contains(v2Gml, ">34.55 126.98</gml:pos>"));

	const RoutePlan reimported = planOf(ReadS421(v2Gml));
	ASSERT_EQ(reimported.route.size(), routePlan.route.size());
	// A schedule element is written with the Annex D id of its waypoint: the element of the third
	// waypoint, the second of the 1.0 file, is ELEMENT.3 in the 2.0 file.
	EXPECT_EQ(reimported.route[2].manualSchedule->id, "RTE.SCHED.1.MAN.ELEMENT.3");
	Route expectedRoute = withoutSynthesizedLegFields(routePlan.route);
	expectedRoute[2].manualSchedule->id = "RTE.SCHED.1.MAN.ELEMENT.3";
	EXPECT_EQ(withoutSynthesizedLegFields(reimported.route), expectedRoute);
	EXPECT_EQ(withoutActionPointIds(reimported.actionPoints), withoutActionPointIds(routePlan.actionPoints));
	EXPECT_EQ(reimported.s421->routeExtensions, routePlan.s421->routeExtensions);
}

TEST(S421V1File, ImportsTheGfullV1GenericTestDatasetIntoTheRouteModel)
{
	LOAD_SAMPLE_OR_SKIP(gml, kS421V1Full);
	const RoutePlan routePlan = planOf(ReadS421(gml));
	ASSERT_EQ(routePlan.route.size(), 10u);

	EXPECT_EQ(routePlan.actionPoints.size(), 3u);
	EXPECT_EQ(routePlan.route[0].type, WaypointType::Start);
	EXPECT_EQ(routePlan.route[9].type, WaypointType::End);
	// WPT.1 is "59.892863 25.822235": latitude longitude.
	EXPECT_NEAR(routePlan.route[0].position.lat, 59.892863, 1e-5);
	EXPECT_NEAR(routePlan.route[0].position.lon, 25.822235, 1e-5);
	// The leg's SOGMax of 30 is the speed of the waypoint it reaches.
	EXPECT_EQ(routePlan.route[1].speed, 30.0);
}

TEST(S421V1File, ImportsTheSecomScenarioV1FileWithFlippedCoordinates)
{
	LOAD_SAMPLE_OR_SKIP(gml, kS421V1Secom);
	const RoutePlan routePlan = planOf(ReadS421(gml));
	ASSERT_EQ(routePlan.route.size(), 5u);

	// "126.98190307600001 34.552825928000004" is longitude latitude, so it comes in turned round.
	EXPECT_NEAR(routePlan.route[0].position.lat, 34.552826, 1e-4);
	EXPECT_NEAR(routePlan.route[0].position.lon, 126.981903, 1e-4);
	EXPECT_EQ(routePlan.name, "ROUTE_TEST");
}

TEST(S421V1File, ReExportsAnImportedV1RouteAsValidV2Gml)
{
	LOAD_SAMPLE_OR_SKIP(gml, kS421V1Full);
	const RoutePlan routePlan = planOf(ReadS421(gml));

	const std::string v2Gml = WriteS421(routePlan);
	EXPECT_TRUE(contains(v2Gml, "xmlns=\"http://www.iec.ch/S421/2.0\""));

	const RoutePlan reimported = planOf(ReadS421(v2Gml));
	EXPECT_EQ(reimported.route.size(), routePlan.route.size());
}

TEST(S421V1File, RoundTripsTheSecomScenarioRouteThroughV1WriteAndV1Parse)
{
	LOAD_SAMPLE_OR_SKIP(gml, kS421V1Secom);
	const RoutePlan original = planOf(ReadS421(gml));

	const std::string v1Gml = WriteS421V1(original);
	EXPECT_TRUE(contains(v1Gml, "xmlns:S421=\"http://www.iho.int/S421/gml/cs0/1.0\""));
	EXPECT_TRUE(contains(v1Gml, "<routeFormatVersion>1.0</routeFormatVersion>"));

	const RoutePlan reparsed = planOf(ReadS421(v1Gml));
	ASSERT_EQ(reparsed.route.size(), original.route.size());
	ASSERT_GE(reparsed.route.size(), 2u);
	EXPECT_EQ(reparsed.route.front().type, WaypointType::Start);
	EXPECT_EQ(reparsed.route.back().type, WaypointType::End);
	for (std::size_t index = 0; index < original.route.size(); index++)
	{
		EXPECT_NEAR(reparsed.route[index].position.lat, original.route[index].position.lat, 1e-4);
		EXPECT_NEAR(reparsed.route[index].position.lon, original.route[index].position.lon, 1e-4);
		EXPECT_EQ(reparsed.route[index].name, original.route[index].name);
	}
	// The leg's SOGMax is the speed of the waypoint it reaches.
	EXPECT_EQ(reparsed.route[1].speed, original.route[1].speed);
	EXPECT_EQ(reparsed.name, original.name);
}

TEST(S421V1File, RoundTripsTheGfullGenericDatasetStructure)
{
	// Latitude and longitude are both within 90 degrees here, so the order cannot be told from
	// the values: only the structure is compared. The coordinates go round in the SECOM case.
	LOAD_SAMPLE_OR_SKIP(gml, kS421V1Full);
	const RoutePlan original = planOf(ReadS421(gml));

	const std::string v1Gml = WriteS421V1(original);
	EXPECT_TRUE(contains(v1Gml, "<S421:RouteActionPoint "));

	const RoutePlan reparsed = planOf(ReadS421(v1Gml));
	EXPECT_EQ(reparsed.route.size(), original.route.size());
	EXPECT_EQ(reparsed.actionPoints.size(), original.actionPoints.size());
	EXPECT_EQ(namesOf(reparsed.route), namesOf(original.route));
}

TEST(S421V1File, ReExportsAV1WrittenRouteAsV2GmlToo)
{
	LOAD_SAMPLE_OR_SKIP(gml, kS421V1Secom);
	const RoutePlan original = planOf(ReadS421(gml));
	const RoutePlan reparsed = planOf(ReadS421(WriteS421V1(original)));
	EXPECT_EQ(namesOf(reparsed.route), namesOf(original.route));

	const RoutePlan throughV2 = planOf(ReadS421(WriteS421V2(reparsed)));
	EXPECT_EQ(namesOf(throughV2.route), namesOf(original.route));
}
