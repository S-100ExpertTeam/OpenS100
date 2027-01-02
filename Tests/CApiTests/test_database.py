"""The System Database: what is installed, drawn from it, and reported on."""
import unittest

from opens100 import Constants, Progress
from support import CELL, CELLS, EXCHANGE_SET, PROGRAM_DATA, ViewTest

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


class DatabaseTest(ViewTest):
    def setUp(self):
        super().setUp()
        self.database = self.folder / "DB"
        self.view.do.open_database(self.database)
        for path in ("FC/S-101_FC.xml", "PC/S101_Portrayal"):
            installed = self.install(PROGRAM_DATA / path)
            self.assertEqual(installed["results"][0]["outcome"], "added")

    def install(self, path):
        return self.view.json.import_(path)

    def datasets(self):
        return self.view.json.installed()["datasets"]


class InstallTest(DatabaseTest):
    def test_exchange_set_drawn_picked_and_kept(self):
        view, calls = self.view, []
        progress = Progress(lambda done, total, user: calls.append(done) or 1)
        view.do.set_progress(progress, None)
        self.install(EXCHANGE_SET)
        view.do.set_progress(Progress(0), None)
        self.assertTrue(calls)
        self.assertEqual(len(self.datasets()), 6)
        view.do.fit()
        view.do.set_scale(60000)
        view.do.draw()
        self.assertGreater(len(set(view.last_picture()[0][0::4])), 10)
        self.assertTrue(view.json.pick(400, 300, 10))

        view.do.uninstall(Constants.INSTALLED_DATASET, self.datasets()[0]["id"])
        self.assertEqual(len(self.datasets()), 5)
        view.do.close_database()
        self.assertFails(view.installed(), Constants.ERROR_NO_DATABASE)
        view.do.open_database(self.database)
        self.assertEqual(len(self.datasets()), 5)

    def test_cancelled_import(self):
        stop = Progress(lambda done, total, user: 0)
        self.view.do.set_progress(stop, None)
        for path, kept in ((EXCHANGE_SET, 0), (CELLS, 1)):
            with self.subTest(path=path):
                self.assertFails(self.view.import_(path), Constants.ERROR_CANCELLED)
                self.assertEqual(len(self.datasets()), kept, "a folder keeps the files that were finished")

    def test_catalogue_match(self):
        self.assertEqual(self.view.json.catalogue_match("S-101", "2.0.0")["feature"]["match"], "exact")
        self.assertEqual(self.view.json.catalogue_match("S-102", None)["feature"]["match"], "none")

    def test_a_key_is_in_no_text(self):
        key = "ZZ112233445566778899AABBCCDDEEFF"
        self.assertFails(self.view.import_protected(CELLS, None, key, None, None), Constants.ERROR_PROTECTED)
        self.assertNotIn(key[:6], self.view.last_error())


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


class ClosedTest(ViewTest):
    def test_no_database(self):
        self.assertFails(self.view.import_(CELL), Constants.ERROR_NO_DATABASE)
        self.assertFails(self.view.update_report(0, 0.0, None, None), Constants.ERROR_NO_DATABASE)


if __name__ == "__main__":
    unittest.main()
