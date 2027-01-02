"""The ECDIS Update Status Report, and the S-128 catalogue it is made from."""
import unittest

from opens100 import Constants
from support import CELL, CELLS, DatabaseTest

S128 = """<?xml version="1.0" encoding="UTF-8"?>
<S128:Dataset xmlns:S128="http://www.iho.int/S128/2.0" xmlns:S100="http://www.iho.int/s100gml/5.0"
	xmlns:gml="http://www.opengis.net/gml/3.2" gml:id="XX128">
	<S100:DatasetIdentificationInformation>
		<S100:productIdentifier>S-128</S100:productIdentifier>
		<S100:datasetReferenceDate>2026-12-20</S100:datasetReferenceDate>
	</S100:DatasetIdentificationInformation>
	<S128:members>
		<S128:ElectronicProduct gml:id="p1">
			<S128:editionNumber>99</S128:editionNumber>
			<S128:updateNumber>0</S128:updateNumber>
			<S128:distributionStatus>Production</S128:distributionStatus>
			<S128:datasetName>%s</S128:datasetName>
			<S128:productSpecification>
				<S128:name>S-101</S128:name>
				<S128:version>2.0.0</S128:version>
			</S128:productSpecification>
		</S128:ElectronicProduct>
	</S128:members>
</S128:Dataset>
"""


class ReportTest(DatabaseTest):
    def setUp(self):
        super().setUp()
        self.install(CELL)
        self.install(CELLS / "10100AA_X01SE.000")

    def report(self, kind=Constants.REPORT_CHARTS, corridor=0.0, vessel=None, identifier=None):
        return self.view.json.update_report(kind, corridor, vessel, identifier)

    def test_without_s128_nothing_is_known(self):
        report = self.report(vessel="\uc0c8 \ubc30", identifier="IMO 1")
        self.assertEqual([each["status"] for each in report["rows"]], ["Unknown"] * 2)
        self.assertIsNone(report["referenceDate"])
        self.assertIn("\uc0c8 \ubc30", report["text"])
        self.assertIn("IMO 1", report["text"])

    def test_with_s128(self):
        file = self.folder / "128XX00CAT1.gml"
        file.write_text(S128 % CELL.name, encoding="utf-8")
        listed = self.view.json.read_s128(file)
        self.assertEqual((listed["date"], listed["datasets"][0]["edition"]), ("2026-12-20", 99))
        self.install(file)
        self.assertEqual(self.view.json.read_s128(None)["datasets"], listed["datasets"])
        report = self.report()
        self.assertEqual(report["referenceDate"], "2026-12-20")
        status = {each["name"]: each["status"] for each in report["rows"]}
        self.assertEqual(status[CELL.stem], "Not up to date")
        self.assertEqual(self.report(Constants.REPORT_PUBLICATIONS)["rows"], [])

    def test_along_the_route(self):
        self.assertFails(self.view.update_report(Constants.REPORT_CHARTS, 2.0, None, None))
        self.view.do.insert_waypoint(0, 60.98, -32.47)
        self.view.do.insert_waypoint(1, 60.99, -32.47)
        self.assertEqual([each["name"] for each in self.report(corridor=0.5)["rows"]], [CELL.stem])

    def test_no_such_kind(self):
        self.assertFails(self.view.update_report(5, 0.0, None, None))


if __name__ == "__main__":
    unittest.main()
