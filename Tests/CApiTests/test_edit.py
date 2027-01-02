"""Editing S-101 cells and new datasets, undo, and the update files made from what was edited."""
import shutil
import unittest

from opens100 import Constants
from support import CELL, ViewTest

FEATURE, INFORMATION = Constants.RECORD_FEATURE, Constants.RECORD_INFORMATION


class EditTest(ViewTest):
    def setUp(self):
        super().setUp()
        self.cell = self.folder / "base" / CELL.name
        self.cell.parent.mkdir()
        shutil.copy(CELL, self.cell)
        self.open(self.cell)

    def saved(self, layer=0):
        """The bytes of the dataset as it is now."""
        file = self.folder / "saved.000"
        self.view.do.save_dataset(layer, file)
        return file.read_bytes()

    def obstruction(self):
        return self.view.do.create_feature(0, "Obstruction", Constants.GEOMETRY_POINT, [60.98, -32.5], None, 1)


class UndoTest(EditTest):
    """Every kind of edit, one after another; each has to be undone and done again exactly."""

    def step(self, name, *arguments):
        result = getattr(self.view.do, name)(0, *arguments)
        self.states.append((self.saved(), self.view.picture()))
        self.assertNotEqual(self.states[-1][0], self.states[-2][0], name + " changes the dataset")
        return result

    def test_all_edits(self):
        view, step = self.view, self.step
        self.states = [(self.saved(), view.picture())]
        x, y = 60.98, -32.5
        area = next(each for each in self.ids("DepthArea") if len(view.json.vertices(0, each)) > 6)
        vertex = next(each for each in view.json.vertices(0, area) if each["record"] == 120)
        place = (vertex["record"], vertex["number"], vertex["index"])
        step("move_vertex", *place, vertex["longitude"] + .001, vertex["latitude"] + .001)
        self.assertIn(area, view.json.edit_state(0)["changed"])
        step("insert_vertex", *place, vertex["longitude"], vertex["latitude"])
        step("delete_vertex", *place)
        self.assertEqual(self.states[-1], self.states[-3], "inserted and deleted: as before")

        made = step("create_feature", "Obstruction", Constants.GEOMETRY_POINT, [x, y], None, 1)
        step("set_attribute", FEATURE, made, "valueOfSounding", "3.4")
        step("set_attribute", FEATURE, made, "featureName/name", "\ud55c\uae00 \uc774\ub984")
        step("set_attribute", FEATURE, made, "featureName[2]/name", "Name")
        self.assertIn("\ud55c\uae00 \uc774\ub984", view.feature(0, None, made))
        step("set_attribute", FEATURE, made, "featureName[1]", None)
        self.assertNotIn("\ud55c\uae00 \uc774\ub984", view.feature(0, None, made))

        step("create_information", "SpatialQuality")
        note = step("create_information", "NauticalInformation")
        choice = view.json.association_choices(0, FEATURE, made, INFORMATION, note)[0]
        link = (FEATURE, made, INFORMATION, note, choice["association"], choice["role"])
        step("add_association", *link)
        step("remove_association", *link)
        step("add_association", *link)
        step("delete_information", note)
        step("copy_feature", made)
        step("delete_feature", area)
        step("create_feature", "Sounding", Constants.GEOMETRY_MULTIPOINT, [x, y, x + .001, y], [5.5, 7], 2)
        ring = [x, y, x + .01, y, x + .01, y + .01, x, y + .01]
        surface = step("create_feature", "RestrictedArea", Constants.GEOMETRY_SURFACE, ring, None, 4)
        step("add_hole", surface, [x + .002, y + .002, x + .004, y + .002, x + .004, y + .004], 3)
        self.assertEqual(len(view.json.feature_geometry(0, None, surface)["coordinates"][0]), 2)
        step("set_feature_type", surface, "AnchorageArea")
        step("set_feature_geometry", surface, Constants.GEOMETRY_SURFACE, ring[:6], None, 3)

        steps = len(self.states) - 1
        self.assertEqual(view.json.edit_state(0)["undo"], steps)
        for at in range(steps - 1, -1, -1):
            view.do.undo(0)
            self.assertTrue((self.saved(), view.picture()) == self.states[at], "undo to step %d" % at)
        self.assertFalse(view.undo(0), "no more to undo")
        for at in range(1, steps + 1):
            view.do.redo(0)
            self.assertTrue((self.saved(), view.picture()) == self.states[at], "redo to step %d" % at)
        self.assertFalse(view.redo(0), "no more to redo")


class RefusedTest(EditTest):
    def test_what_is_refused_changes_nothing(self):
        made = self.obstruction()
        before = self.saved()
        for path, value in (("valueOfSounding", "deep"), ("featureName[9]/name", "x"), ("noSuchAttribute", "x")):
            with self.subTest(path=path):
                self.assertFails(self.view.set_attribute(0, FEATURE, made, path, value))
        self.assertFails(self.view.create_feature(0, "Sounding", Constants.GEOMETRY_CURVE, [60.98, -32.5, 60.98, -32.4], None, 2))
        self.assertFails(self.view.delete_feature(0, "nothing"))
        self.assertEqual(self.saved(), before)
        self.assertEqual(self.view.json.edit_state(0)["undo"], 1)


class GroupTest(EditTest):
    def test_a_group_is_one_step(self):
        made = self.obstruction()
        before = self.saved()
        self.view.do.begin_edit(0)
        self.assertTrue(self.view.json.edit_state(0)["open"])
        self.view.do.set_attribute(0, FEATURE, made, "valueOfSounding", "9")
        self.view.do.delete_feature(0, self.ids("DepthContour")[0])
        self.view.do.end_edit(0)
        self.assertEqual(self.view.json.edit_state(0)["undo"], 2)
        self.view.do.undo(0)
        self.assertEqual(self.saved(), before)

    def test_cancel(self):
        made = self.obstruction()
        before = self.saved()
        self.view.do.begin_edit(0)
        self.view.do.delete_feature(0, made)
        self.view.do.cancel_edit(0)
        self.assertEqual(self.saved(), before)
        self.assertFalse(self.view.json.edit_state(0)["open"])


class ValidateTest(EditTest):
    def test_what_the_catalogue_finds_wrong(self):
        known = len(self.view.json.validate(0))
        made = self.view.do.create_feature(0, "DepthContour", Constants.GEOMETRY_CURVE, [60.98, -32.5, 60.99, -32.5], None, 2)
        # It is made with the attribute, of a value that is not known, which the catalogue permits.
        self.assertEqual(len(self.view.json.validate(0)), known)
        self.view.do.set_attribute(0, FEATURE, made, "valueOfDepthContour", None)
        found = [each for each in self.view.json.validate(0) if each["id"] == made]
        self.assertIn("valueOfDepthContour", [each["attribute"] for each in found])
        self.view.do.set_attribute(0, FEATURE, made, "valueOfDepthContour", "10")
        self.assertEqual(len(self.view.json.validate(0)), known)


class NewDatasetTest(ViewTest):
    def test_made_saved_and_read(self):
        view = self.view
        layer = int(view.do.add_dataset("S-101", "101XX00NEW01.000"))
        view.do.begin_edit(layer)
        area = view.do.create_feature(layer, "DepthArea", Constants.GEOMETRY_SURFACE,
                                      [126, 35, 126.2, 35, 126.2, 35.2, 126, 35.2], None, 4)
        view.do.set_attribute(layer, FEATURE, area, "depthRangeMinimumValue", "0")
        view.do.set_attribute(layer, FEATURE, area, "depthRangeMaximumValue", "10")
        contour = view.do.create_feature(layer, "DepthContour", Constants.GEOMETRY_CURVE,
                                         [126, 35.1, 126.1, 35.15, 126.2, 35.1], None, 3)
        view.do.set_attribute(layer, FEATURE, contour, "valueOfDepthContour", "10")
        view.do.end_edit(layer)
        view.do.fit()
        view.do.draw()
        x, y = view.out.position_to_pixel(126.1, 35.15)
        near = view.json.pick_vertex(layer, contour, float(x + 2), float(y), 8.0)
        self.assertAlmostEqual(near["vertex"]["longitude"], 126.1, places=6)
        self.assertIsNotNone(near["segment"])
        self.assertIsNone(view.json.pick_vertex(layer, contour, 5.0, 5.0, 3.0)["vertex"])
        for name in ("101XX00NEW01.000", "101XX00NEW01.gml"):
            with self.subTest(file=name):
                view.do.save_dataset(layer, self.folder / name)
                view.do.add_layer(self.folder / name)
                self.assertEqual(len(self.ids("DepthArea", view.layer_count() - 1)), 1)


class UpdateFilesTest(EditTest):
    def edit(self, layer, depth):
        made = self.view.do.create_feature(layer, "Obstruction", Constants.GEOMETRY_POINT, [60.98, -32.5], None, 1)
        self.view.do.set_attribute(layer, FEATURE, made, "valueOfSounding", depth)
        gone = self.ids("DepthContour", layer)[0]
        self.view.do.delete_feature(layer, gone)
        return made, gone

    def test_made_and_applied(self):
        view = self.view
        first, second = self.cell.with_suffix(".001"), self.cell.with_suffix(".002")
        self.assertFails(view.make_update(0, None, first, None))
        made, gone = self.edit(0, "3.4")
        self.assertFails(view.make_update(0, None, second, None))
        self.assertFails(view.make_update(0, None, first, "2027"))
        self.assertFalse(first.exists() or second.exists())
        update = view.json.make_update(0, None, first, "20270102")
        self.assertEqual(update["update"], 1)
        self.assertTrue(update["inserted"] >= 2 and update["deleted"] >= 1, update)
        self.assertEqual(view.json.update_files(0)["update"], "0", "the cell stays at its update")

        # Applied to the cell as it was, it gives the cell as it was edited.
        view.do.add_layer(self.cell)
        waiting = view.json.update_files(1)
        self.assertEqual((waiting["update"], len(waiting["files"])), ("0", 1))
        self.assertFails(view.apply_update(1, self.folder / "no.001"), Constants.ERROR_NOT_FOUND)
        view.do.apply_update(1, waiting["files"][0])
        self.assertEqual(view.json.update_files(1), {"update": "1", "files": []})
        self.assertFails(view.apply_update(1, first), Constants.ERROR_FORMAT)
        self.assertEqual(self.ids(None, 1), self.ids(None, 0))
        self.assertEqual(view.json.feature(1, None, made), view.json.feature(0, None, made))
        self.assertNotIn(gone, self.ids("DepthContour", 1))

        # The next one is the difference from the cell with the first.
        made, gone = self.edit(1, "5.6")
        self.assertEqual(view.json.make_update(1, None, second, None)["update"], 2)
        view.do.add_layer(self.cell)
        while view.json.update_files(2)["files"]:
            view.do.apply_update(2, view.json.update_files(2)["files"][0])
        self.assertEqual(view.json.update_files(2)["update"], "2")
        self.assertEqual(self.ids(None, 2), self.ids(None, 1))
        self.assertEqual(view.json.feature(2, None, made), view.json.feature(1, None, made))


if __name__ == "__main__":
    unittest.main()
