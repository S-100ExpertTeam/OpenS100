"""The grids: their values and times, and the depths of S-102 as the mariner wants them. The
grids are those of data/make_grids.py."""
import unittest

from opens100 import Constants
from support import GRIDS, ViewTest

NAN = float("nan")

DEPTHS = GRIDS / "102XX00DEPTH12.h5"
DEPTHS_OF_ANOTHER_DATUM = GRIDS / "102XX00DEPTH15.h5"
LEVELS = GRIDS / "104XX00LEVEL12.h5"


class WaterLevelsTest(ViewTest):
    all_products = True

    def test_values_and_times(self):
        view = self.view
        self.open(LEVELS)
        plain = view.picture()
        shown = view.water_levels_visible()
        view.do.set_water_levels_visible(0 if shown else 1)
        self.assertEqual(view.water_levels_visible(), 0 if shown else 1)
        self.assertNotEqual(view.picture(), plain)
        times = view.json.times()
        self.assertEqual(times, ["2024-01-02T0%d:00:00Z" % hour for hour in range(3)])
        for time, level in zip(times, ("1.5", "2.5", "3.5")):
            view.do.set_time(time)
            self.assertIn(level, str(view.json.grid_values(126.02, 36.02)[0]["values"]))
        view.do.set_time(None)
        self.assertFails(view.set_time("noon"))
        self.assertEqual(view.json.grid_values(10.0, 10.0), [])


class DepthsTest(ViewTest):
    all_products = True

    def setUp(self):
        super().setUp()
        self.open(DEPTHS)
        self.before = self.view.picture()

    def state(self):
        return self.view.json.depth_state()

    def test_enhanced_safety_contour(self):
        self.assertTrue(self.state()["enhancedSafetyContour"])
        self.view.do.set_enhanced_safety_contour(0)
        self.assertNotEqual(self.view.picture(), self.before)
        self.view.do.set_enhanced_safety_contour(1)
        self.assertEqual(self.view.picture(), self.before)

    def test_uncertainty(self):
        self.view.do.set_depth_uncertainty(1)
        self.assertTrue(self.state()["uncertainty"])
        self.assertNotEqual(self.view.picture(), self.before)
        self.view.do.set_depth_uncertainty(0)
        self.assertEqual(self.view.picture(), self.before)

    def test_sun(self):
        view = self.view
        view.do.set_display_mode(Constants.DISPLAY_STANDARD)
        standard = view.picture()
        view.do.set_sun(1, 90.0, 20.0)
        self.assertEqual(self.state()["sun"], {"on": True, "shown": False, "azimuth": 90, "elevation": 20})
        self.assertEqual(view.picture(), standard, "not in the standard display")
        view.do.set_display_mode(Constants.DISPLAY_ALL)
        east = view.picture()
        self.assertTrue(self.state()["sun"]["shown"])
        view.do.set_sun(1, 270.0, 20.0)
        west = view.picture()
        view.do.set_sun(0, 0.0, 0.0)
        self.assertEqual(len({east, west, view.picture()}), 3)
        self.assertFails(view.set_sun(1, 0.0, 2.0))

    def test_colours(self):
        view = self.view
        self.assertIsNone(self.state()["colors"])
        blue_to_red = [0x0000FFFF, 0xFF0000FF]
        view.do.set_depth_colors(blue_to_red, 2, 0, NAN, NAN)
        pictures = [self.before, view.picture()]
        self.assertEqual(self.state()["colors"], {"colors": blue_to_red, "classes": 0, "lowest": None, "highest": None})
        view.do.set_depth_colors(blue_to_red, 2, 4, 0.0, 40.0)
        pictures.append(view.picture())
        seen = {self.pixel(x, 300) for x in range(0, 800, 4)}
        self.assertLessEqual({(0, 0, 255), (85, 0, 170), (170, 0, 85), (255, 0, 0)}, seen, "the four bands")
        self.assertEqual(len(set(pictures)), 3)
        self.assertFails(view.set_depth_colors(blue_to_red, 2, 0, 40.0, 0.0))
        self.assertFails(view.set_depth_colors(None, 2, 0, NAN, NAN))
        view.do.set_depth_colors(None, 0, 0, NAN, NAN)
        self.assertEqual(view.picture(), self.before)

    def pixel(self, x, y):
        picture, width, _ = self.view.last_picture()
        blue, green, red = picture[(y * width + x) * 4:][:3]
        return red, green, blue

    def test_contours_are_those_of_s101_too(self):
        view = self.view
        view.do.set_context_parameter("S-101", "SafetyContour", "5")
        self.assertEqual(view.context_parameter("S-102", "SafetyContour"), "5")
        self.assertEqual(view.rebuild_needed(), 1)
        self.assertEqual(view.picture(), self.before)
        view.do.rebuild()
        self.assertEqual(self.state()["safetyContour"], 5)
        self.assertNotEqual(view.picture(), self.before)

    def test_every_view_has_its_own(self):
        other = self.new_view()
        other.do.set_context_parameter("S-102", "SafetyContour", "5")
        other.do.add_layer(DEPTHS)
        other.do.set_depth_uncertainty(1)
        other.do.fit()
        picture = other.picture()
        self.assertNotEqual(picture, self.before)
        self.assertEqual(self.view.picture(), self.before)
        self.assertEqual(other.picture(), picture)
        self.assertEqual(self.state()["safetyContour"], 30)

    def test_water_level_adjustment(self):
        view = self.view
        view.do.set_water_level_adjustment("2024-01-02T01:00:00Z", None)
        self.assertEqual(view.picture(), self.before)
        self.assertFalse(self.state()["waterLevel"]["applied"], "no S-104 is open")

        view.do.add_layer(LEVELS)
        pictures = [view.picture()]
        level = self.state()["waterLevel"]
        self.assertTrue(level["applied"])
        self.assertEqual(level["indication"], "WLA 01:00 02 Jan 2024")
        self.assertEqual(level["chartDatum"], level["waterLevelDatum"])
        self.assertEqual((level["firstRecord"], level["lastRecord"]), ("2024-01-02T00:00:00Z", "2024-01-02T02:00:00Z"))
        view.do.set_water_level_adjustment("2024-01-02T02:00:00Z", None)
        pictures.append(view.picture())
        view.do.set_water_level_adjustment("2024-01-02T00:00:00Z", "2024-01-02T02:00:00Z")
        pictures.append(view.picture())
        self.assertEqual(len(set(pictures)), 3)

        view.do.set_water_level_adjustment("2025-01-02T02:00:00Z", None)
        view.do.draw()
        self.assertEqual((self.state()["waterLevel"]["applied"], self.state()["waterLevel"]["issues"]), (False, ["time"]))
        self.assertFails(view.set_water_level_adjustment("noon", None))
        self.assertFails(view.set_water_level_adjustment(None, "2024-01-02T01:00:00Z"))
        view.do.set_water_level_adjustment(None, None)
        self.assertIsNone(self.state()["waterLevel"]["from"])

    def test_datums_that_differ_are_refused(self):
        self.view.do.remove_layer(0)
        self.open(DEPTHS_OF_ANOTHER_DATUM, LEVELS)
        self.view.do.set_water_level_adjustment("2024-01-02T01:00:00Z", None)
        self.view.do.draw()
        level = self.state()["waterLevel"]
        self.assertEqual((level["applied"], level["issues"], level["indication"]), (False, ["datums"], None))


if __name__ == "__main__":
    unittest.main()
