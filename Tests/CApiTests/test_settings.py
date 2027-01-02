"""The display settings: each has its effect, and every view has its own."""
import unittest

from opens100 import Constants, Progress
from support import CELL, LARGE_CELL, PROGRAM_DATA, ViewTest


class SettingsTest(ViewTest):
    def setUp(self):
        super().setUp()
        self.open(CELL)
        self.view.do.set_scale(20000)
        self.before = self.view.picture()

    def change(self, name, value, *of):
        """Sets what the view reads back, sees that it shows, and puts it back."""
        getter, setter = getattr(self.view, name), getattr(self.view.do, "set_" + name)
        old = getter(*of)
        setter(*of, value)
        self.assertEqual(getter(*of), value)
        self.assertNotEqual(self.view.picture(), self.before, name)
        setter(*of, old)
        self.assertEqual(self.view.picture(), self.before, name + " put back")

    def test_palette(self):
        self.change("palette", Constants.PALETTE_NIGHT)

    def test_display_mode(self):
        self.change("display_mode", Constants.DISPLAY_BASE)

    def test_text(self):
        self.change("text_visible", 0)

    def test_symbol_scale(self):
        self.change("symbol_scale", 2.0)

    def test_feature_type(self):
        self.change("feature_type_visible", 0, "DepthArea")

    def test_scale_minimum(self):
        old = self.view.scale_minimum_applied()
        self.view.do.set_scale_minimum_applied(0 if old else 1)
        self.assertEqual(self.view.scale_minimum_applied(), 0 if old else 1)
        self.view.do.draw()

    def test_pixels_per_cm(self):
        # It is set before the view has its size and its layers.
        self.view = self.new_view()
        self.view.do.set_pixels_per_cm(80.0)
        self.view.do.set_size(*self.size)
        self.open(CELL)
        self.view.do.set_scale(20000)
        self.assertEqual(self.view.pixels_per_cm(), 80.0)
        self.assertNotEqual(self.view.picture(), self.before)

    def test_viewing_groups(self):
        groups = [each["id"] for each in self.view.json.viewing_groups()]
        self.assertGreater(len(groups), 20)
        for group in groups:
            self.view.do.set_viewing_group_visible(group, 0)
        self.assertNotEqual(self.view.picture(), self.before)
        self.assertFalse(any(each["visible"] for each in self.view.json.viewing_groups()))
        for group in groups:
            self.view.do.set_viewing_group_visible(group, 1)
        self.assertEqual(self.view.picture(), self.before)

    def test_viewing_dates(self):
        self.assertFails(self.view.set_viewing_dates("soon", None))
        self.view.do.set_viewing_dates("2030-01-01", "2030-02-01")
        self.view.do.draw()
        self.view.do.set_viewing_dates(None, None)
        self.assertEqual(self.view.picture(), self.before)

    def test_interoperability(self):
        self.view.do.set_interoperability(None, 0)
        self.assertFails(self.view.set_interoperability(self.folder / "none.xml", 1), self.view.last_error_code() or 1)


class ContextParametersTest(ViewTest):
    def setUp(self):
        super().setUp()
        self.open(CELL)
        self.before = self.view.picture()

    def test_list(self):
        count = self.view.context_parameter_count("S-101")
        names = [self.view.context_parameter_name("S-101", each) for each in range(count)]
        self.assertLessEqual({"SafetyContour", "SafetyDepth", "ShallowContour", "DeepContour"}, set(names))
        self.assertIsNone(self.view.context_parameter_name("S-101", count))
        self.assertIsNone(self.view.context_parameter("S-101", "NoSuchParameter"))
        self.assertEqual(self.view.context_parameter_count("S-999"), 0)

    def test_rebuild(self):
        view = self.view
        value = view.context_parameter("S-101", "SafetyContour")
        view.do.set_context_parameter("S-101", "SafetyContour", value)
        self.assertEqual(view.rebuild_needed(), 0, "the same value")
        view.do.set_context_parameter("S-101", "SafetyContour", "5")
        self.assertEqual(view.rebuild_needed(), 1)
        self.assertEqual(view.picture(), self.before)
        view.do.rebuild()
        self.assertEqual(view.rebuild_needed(), 0)
        self.assertNotEqual(view.picture(), self.before)
        view.do.set_context_parameter("S-101", "SafetyContour", value)
        view.do.rebuild()
        self.assertEqual(view.picture(), self.before)


class ProgressTest(ViewTest):
    def setUp(self):
        super().setUp()
        self.open(CELL)
        self.before = self.view.picture()
        self.seen = []
        self.stop_after = None
        self.callback = Progress(self.progress)
        self.view.do.set_progress(self.callback, None)

    def progress(self, done, total, user):
        self.seen.append((done, total))
        return 0 if self.stop_after is not None and len(self.seen) >= self.stop_after else 1

    def test_of_a_layer(self):
        self.view.do.add_layer(LARGE_CELL)
        self.assertGreater(len(self.seen), 100)
        self.assertEqual([each[0] for each in self.seen], sorted(each[0] for each in self.seen))
        self.assertTrue(all(done <= total for done, total in self.seen))

    def test_cancelled_layer(self):
        self.stop_after = 50
        self.assertFails(self.view.add_layer(LARGE_CELL), Constants.ERROR_CANCELLED)
        self.assertEqual((len(self.seen), self.view.layer_count()), (50, 1))
        self.assertEqual(self.view.picture(), self.before)

    def test_cancelled_rebuild(self):
        self.view.do.set_context_parameter("S-101", "SafetyContour", "5")
        self.stop_after = 50
        self.assertFails(self.view.rebuild(), Constants.ERROR_CANCELLED)
        self.assertEqual(self.view.rebuild_needed(), 1)
        self.assertEqual(self.view.picture(), self.before)
        self.stop_after = None
        self.view.do.rebuild()
        self.assertNotEqual(self.view.picture(), self.before)

    def test_ends(self):
        self.view.do.set_progress(Progress(0), None)
        self.view.do.rebuild()
        self.assertEqual(self.seen, [])


class SeveralViewsTest(ViewTest):
    def settings(self, view, which):
        if which == 1:
            view.do.set_palette(Constants.PALETTE_NIGHT)
            view.do.set_text_visible(0)
            view.do.set_symbol_scale(2.0)
        elif which == 2:
            view.do.set_projection(Constants.PROJECTION_EQUIRECTANGULAR)
            view.do.set_display_mode(Constants.DISPLAY_BASE)
        elif which == 3:
            view.do.set_pixels_per_cm(80.0)
            view.do.set_projection(Constants.PROJECTION_TRANSVERSE_MERCATOR)
        view.do.fit()

    def test_each_has_its_own(self):
        alone = []
        for which in range(4):
            view = self.new_view()
            view.do.add_layer(CELL)
            self.settings(view, which)
            alone.append(view.picture())
            view.close()
        self.assertEqual(len(set(alone)), 4)
        views = [self.new_view() for _ in range(4)]
        for view in views:
            view.do.add_layer(CELL)
        for which, view in enumerate(views):
            self.settings(view, which)
        for turn in range(2):
            for which in (2, 0, 3, 1):
                self.assertEqual(views[which].picture(), alone[which], "view %d, turn %d" % (which, turn))
        self.assertEqual([view.palette() for view in views], [0, Constants.PALETTE_NIGHT, 0, 0])
        views[1].close()
        self.assertEqual(views[0].picture(), alone[0], "one is destroyed: the others stay")


if __name__ == "__main__":
    unittest.main()
