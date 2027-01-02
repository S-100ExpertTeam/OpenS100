"""What is laid over the charts: shapes, ships, the route, manual updates."""
import ctypes
import math
import unittest

from opens100 import Constants, call_out
from support import LARGE_CELL, PROGRAM_DATA, ViewTest

NOT_KNOWN = math.nan


class OverTest(ViewTest):
    def setUp(self):
        super().setUp()
        self.open(LARGE_CELL)
        self.before = self.view.picture()
        self.west, self.south, self.east, self.north = self.view.out.extent()

    def at(self, x, y):
        """The position at a share of the width and the height of the view, from its lower left."""
        return [self.west + (self.east - self.west) * x, self.south + (self.north - self.south) * y]


class ShapesTest(OverTest):
    def test_each_kind_is_drawn(self):
        shapes = {
            "line": (Constants.SHAPE_LINE, self.at(.1, .9) + self.at(.4, .8), 2, 0x0000FFFF, 4.0, None),
            "area": (Constants.SHAPE_AREA, self.at(.1, .1) + self.at(.3, .1) + self.at(.3, .3), 3, 0xFF000040, 2.0, None),
            "symbol": (Constants.SHAPE_SYMBOL, self.at(.2, .6), 1, 0, 0.0, "ACHARE02"),
            "text": (Constants.SHAPE_TEXT, self.at(.1, .5), 1, 0x000000FF, 24.0, "12.3 NM"),
        }
        for name, shape in shapes.items():
            with self.subTest(shape=name):
                self.view.do.add_shape(*shape)
                self.assertNotEqual(self.view.picture(), self.before)
                self.view.do.clear_shapes()
                self.assertEqual(self.view.picture(), self.before)

    def test_a_line_of_one_position(self):
        self.assertFails(self.view.add_shape(Constants.SHAPE_LINE, [1, 1], 1, 0, 1.0, None))

    def test_furniture(self):
        self.view.do.set_furniture_visible(1)
        self.assertNotEqual(self.view.picture(), self.before)
        self.view.do.set_furniture_visible(0)
        self.assertEqual(self.view.picture(), self.before)

    def test_colour(self):
        day = self.view.out.color("DEPDW")[0]
        self.assertEqual(day & 0xFF, 0xFF)
        self.view.do.set_palette(Constants.PALETTE_NIGHT)
        self.assertNotEqual(self.view.out.color("DEPDW")[0], day)
        self.assertFails(call_out("opens100_view_color", self.view.handle, "NOPE")[0])

    def test_symbol(self):
        symbol = self.view.do.symbol("S-101", "ACHARE02", 64, 64)
        alpha = ctypes.string_at(symbol, 64 * 64 * 4)[3::4]
        self.assertGreater(sum(each != 0 for each in alpha), 50)
        self.assertFails(self.view.symbol("S-101", "NOPE", 64, 64))


class ShipsTest(OverTest):
    def test_own_ship(self):
        self.view.do.set_own_ship(*self.at(.5, .5), 40.0, 45.0, 12.0, 200.0, 30.0)
        self.assertNotEqual(self.view.picture(), self.before)
        self.view.do.clear_own_ship()
        self.assertEqual(self.view.picture(), self.before)

    def test_targets(self):
        self.view.do.set_target(440123456, "\ud55c\ub77c\ud638", *self.at(.6, .6), 200.0, NOT_KNOWN, 9.0, 1)
        one = self.view.picture()
        self.assertNotEqual(one, self.before)
        self.view.do.set_target(440123456, None, *self.at(.3, .3), 200.0, NOT_KNOWN, 9.0, 0)
        self.assertNotIn(self.view.picture(), (one, self.before))
        self.view.do.remove_target(0)
        self.assertEqual(self.view.picture(), self.before)

    def test_ahead(self):
        self.view.do.set_own_ship(*self.at(.5, .5), 40.0, 45.0, 12.0, 200.0, 30.0)
        found = self.view.json.check_ahead(60.0, 4000.0)
        self.assertIn("priority", found)
        self.assertTrue(found["alerts"])


class RouteTest(OverTest):
    def setUp(self):
        super().setUp()
        for index, place in enumerate(((.5, .5), (.7, .6), (.9, .3))):
            self.view.do.insert_waypoint(index, *self.at(*place))

    def waypoints(self):
        return self.view.json.route()["waypoints"]

    def test_edit(self):
        self.view.do.insert_waypoint(1, *self.at(.6, .7))
        self.assertEqual(len(self.waypoints()), 4)
        self.assertAlmostEqual(self.waypoints()[1]["longitude"], self.at(.6, .7)[0], places=6)
        self.view.do.set_waypoint(1, 1.5, .3, .4, 11.0)
        changed = self.waypoints()[1]
        self.assertEqual([round(changed[each], 6) for each in ("radius", "port", "starboard", "speed")], [1.5, .3, .4, 11])
        self.view.do.move_waypoint(3, *self.at(.95, .4))
        self.assertAlmostEqual(self.waypoints()[3]["latitude"], self.at(.95, .4)[1], places=6)
        self.view.do.remove_waypoint(1)
        self.assertEqual(len(self.waypoints()), 3)
        self.assertGreater(self.view.json.route()["distance"], 1)

    def test_drawn_and_cleared(self):
        self.assertNotEqual(self.view.picture(), self.before)
        self.view.do.clear_route()
        self.assertEqual(self.view.picture(), self.before)

    def test_sail(self):
        start, end = self.waypoints()[0], self.waypoints()[2]
        length = self.view.json.route()["distance"]
        for index in (1, 2):
            self.view.do.set_waypoint(index, 0.5, .3, .4, 0.0)
        place = self.view.json.sail_route(0.0, 0.0, 10.0)
        self.assertEqual((place["distance"], place["waypoint"], place["speed"], place["finished"]), (0, 1, 10, False))
        self.assertAlmostEqual(place["longitude"], start["longitude"], places=6)
        place = self.view.json.sail_route(1.0, 360.0, 10.0)
        self.assertAlmostEqual(place["distance"], 2.0, places=6)
        self.assertAlmostEqual(place["course"], self.waypoints()[1]["bearing"], places=3)
        self.view.do.set_waypoint(1, 0.5, .3, .4, 20.0)
        self.assertAlmostEqual(self.view.json.sail_route(1.0, 360.0, 10.0)["distance"], 3.0, places=6)
        place = self.view.json.sail_route(0.0, 1e7, 10.0)
        self.assertTrue(place["finished"])
        self.assertAlmostEqual(place["distance"], length, places=6)
        self.assertAlmostEqual(place["latitude"], end["latitude"], places=6)
        self.assertFails(self.view.sail_route(-1.0, 0.0, 10.0))
        self.view.do.clear_route()
        self.assertFails(self.view.sail_route(0.0, 0.0, 10.0))

    def test_check_marks_what_it_finds(self):
        plain = self.view.picture()
        found = self.view.json.check_route()
        self.assertIsNotNone(found["priority"])
        self.assertEqual((found["charts"], found["leftOut"]), (1, 0))
        self.assertEqual({each["dataset"] for each in found["alerts"]}, {str(LARGE_CELL)})
        self.assertLessEqual({"leg", "priority", "message", "code", "id"}, found["alerts"][0].keys())
        self.assertNotEqual(self.view.picture(), plain)

    def test_files(self):
        before = self.waypoints()
        for name in ("route.rtz", "route.gml"):
            with self.subTest(file=name):
                self.view.do.save_route(self.folder / name)
                self.view.do.clear_route()
                self.view.do.load_route(self.folder / name)
                for read, written in zip(self.waypoints(), before, strict=True):
                    self.assertAlmostEqual(read["longitude"], written["longitude"], places=5)
                    self.assertAlmostEqual(read["latitude"], written["latitude"], places=5)


class ManualUpdatesTest(OverTest):
    def test_entered_removed_and_kept(self):
        view, file = self.view, self.folder / "manual.xml"
        self.assertFails(view.manual_updates())
        view.do.open_manual_updates(PROGRAM_DATA / "ManualUpdates", file)
        listed = view.json.manual_updates()
        self.assertEqual(listed["updates"], [])
        point = next(each["feature"] for each in listed["symbols"] if each["geometry"] == 1)
        area = next(each["feature"] for each in listed["symbols"] if each["geometry"] == 3)
        first = view.do.add_manual_update(point, 1, self.at(.5, .5), 1, "\uc0c8 \ubd80\ud45c", "seen")
        second = view.do.add_manual_update(area, 3, self.at(.5, .5) + self.at(.6, .5) + self.at(.6, .6), 3, None, None)
        self.assertEqual(view.layer_count(), 2)
        entered = view.picture()
        self.assertNotEqual(entered, self.before)

        self.assertFails(view.add_manual_update("No", 1, self.at(.5, .5), 1, None, None))
        self.assertFails(view.add_manual_update(area, 3, self.at(.5, .5), 1, None, None))

        view.do.remove_manual_update(first, 0)
        self.assertNotEqual(view.picture(), entered)
        view.do.remove_manual_update(first, 1)
        self.assertEqual(view.picture(), entered)
        view.do.remove_manual_update(first, 0)
        view.do.open_manual_updates(PROGRAM_DATA / "ManualUpdates", file)
        kept = {each["id"]: each for each in view.json.manual_updates()["updates"]}
        self.assertEqual(kept[first]["name"], "\uc0c8 \ubd80\ud45c")
        self.assertIsNotNone(kept[first]["removed"])
        self.assertIsNone(kept[second]["removed"])
        view.do.start_voyage()
        self.assertEqual([each["id"] for each in view.json.manual_updates()["updates"]], [second])


if __name__ == "__main__":
    unittest.main()
