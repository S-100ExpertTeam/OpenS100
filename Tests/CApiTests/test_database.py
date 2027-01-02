"""The System Database: what is installed, and drawn and checked from it."""
import json
import unittest

from opens100 import Constants, Progress
from support import CELL, CELLS, EXCHANGE_SET, DatabaseTest, ViewTest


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

    def test_a_route_is_checked_where_the_view_does_not_look(self):
        view = self.view
        self.install(EXCHANGE_SET)
        view.do.fit()
        view.do.insert_waypoint(0, 60.90, -32.53)
        view.do.insert_waypoint(1, 60.99, -32.50)
        view.do.draw()
        whole = view.json.check_route()
        self.assertTrue(whole["alerts"])
        view.do.set_center(10.0, 50.0)
        view.do.set_scale(20000)
        view.do.draw()
        elsewhere = view.json.check_route()
        self.assertEqual(elsewhere["charts"], whole["charts"])
        # Alerts of one priority come in the order the charts were opened in.
        self.assertEqual(*[sorted(json.dumps(each) for each in of["alerts"]) for of in (elsewhere, whole)])
        view.do.set_own_ship(60.90, -32.53, 70.0, 70.0, 12.0, 200.0, 30.0)
        self.assertGreater(view.json.check_ahead(30.0, 1000.0)["charts"], 0)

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


class ClosedTest(ViewTest):
    def test_no_database(self):
        self.assertFails(self.view.import_(CELL), Constants.ERROR_NO_DATABASE)
        self.assertFails(self.view.update_report(0, 0.0, None, None), Constants.ERROR_NO_DATABASE)


if __name__ == "__main__":
    unittest.main()
