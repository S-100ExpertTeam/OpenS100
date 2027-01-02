"""What is in the datasets: features, types, the legend, the files that go with them."""
import ctypes
import shutil
import unittest

from opens100 import Constants, call_out
from support import CELL, CELLS, EXCHANGE_SET, ViewTest


class FeaturesTest(ViewTest):
    def setUp(self):
        super().setUp()
        self.open(CELL)

    def test_find_show_and_pick(self):
        view = self.view
        lights = view.json.find(0, "LightAllAround", None, 50)
        self.assertEqual(len(lights), 3)
        self.assertEqual(len(view.json.find(0, None, None, 5)), 5)
        light = lights[0]
        view.do.set_scale(20000)
        view.do.show_feature(0, None, light["id"])
        x, y = view.out.position_to_pixel(light["longitude"], light["latitude"])
        self.assertTrue(abs(x - 400) < 3 and abs(y - 300) < 3, (x, y))
        self.assertIn(light["id"], [each["id"] for each in view.json.pick(x, y, 12)])
        view.do.set_layer_visible(0, 0)
        self.assertEqual(view.json.pick(x, y, 12), [])

    def test_highlight(self):
        light = self.view.json.find(0, "LightAllAround", None, 1)[0]
        plain = self.view.picture()
        self.view.do.set_highlight(0, light["dataset"], light["id"])
        self.assertNotEqual(self.view.picture(), plain)
        self.view.do.set_highlight(0, None, None)
        self.assertEqual(self.view.picture(), plain)

    def test_feature(self):
        light = self.view.json.find(0, "LightAllAround", None, 1)[0]
        feature = self.view.json.feature(0, None, light["id"])
        self.assertEqual((feature["code"], feature["geometry"]), ("LightAllAround", "Point"))
        self.assertTrue(any("attributes" in each for each in feature["attributes"]), "a complex attribute")
        self.assertTrue(any("label" in each for each in feature["attributes"]), "an enumerated one")
        self.assertFails(self.view.feature(0, None, "nothing"))

    def test_text_is_found_within_attributes(self):
        named = self.view.json.find(0, "SeaAreaNamedWaterArea", None, 1)[0]
        name = next(part["value"] for each in self.view.json.feature(0, None, named["id"])["attributes"]
                    if each["code"] == "featureName" for part in each["attributes"] if part["code"] == "name")
        self.assertIn(named["id"], [each["id"] for each in self.view.json.find(0, None, name, 50)])

    def test_find_by_value(self):
        def found(*arguments):
            return {each["id"] for each in self.view.json.find_by_value(0, *arguments, 5000)}

        areas = set(self.ids("DepthArea"))
        deep = found("DepthArea", "depthRangeMinimumValue", ">=", "10")
        shallow = found("DepthArea", "depthRangeMinimumValue", "<", "10")
        self.assertTrue(deep and shallow)
        self.assertEqual((deep | shallow, deep & shallow), (areas, set()))
        self.assertLess(found("DepthArea", "depthRangeMinimumValue", "=", "10.0"), deep)
        # Within a complex attribute, of any type, and text whatever its case.
        name = next(part["value"] for each in self.view.json.feature(0, None, self.ids("SeaAreaNamedWaterArea")[0])["attributes"]
                    if each["code"] == "featureName" for part in each["attributes"] if part["code"] == "name")
        self.assertIn(self.ids("SeaAreaNamedWaterArea")[0], found(None, "name", "=", name.upper()))
        self.assertEqual(len(self.view.json.find_by_value(0, "DepthArea", "depthRangeMinimumValue", "<", "10", 2)), 2)
        self.assertFails(self.view.find_by_value(0, None, "name", "like", "x", 5))
        self.assertFails(self.view.find_by_value(0, None, None, "=", "x", 5))

    def test_information(self):
        for found in self.view.json.find(0, None, None, 300):
            linked = self.view.json.feature(0, None, found["id"])["informations"] if found["associations"] else []
            if linked:
                information = self.view.json.information(0, None, linked[0]["id"])
                self.assertEqual(information["code"], linked[0]["code"])
                return
        self.fail("no feature with an information type")

    def test_geometry(self):
        for code, expected in (("LightAllAround", "Point"), ("Sounding", "MultiPoint"),
                               ("DepthContour", "MultiLineString"), ("DepthArea", "MultiPolygon")):
            with self.subTest(code=code):
                geometry = self.view.json.feature_geometry(0, None, self.ids(code, limit=1)[0])
                self.assertEqual(geometry["type"], expected)
                self.assertTrue(geometry["coordinates"])

    def test_summary(self):
        summary = self.view.json.dataset_summary(0)[0]
        self.assertEqual(summary["features"], sum(each["count"] for each in summary["featureTypes"]))
        self.assertEqual(summary["features"], sum(summary[each] for each in ("points", "curves", "surfaces", "noGeometry")))

    def test_legend(self):
        legend = self.view.json.legend(60.98, -32.5)
        self.assertGreater(len(legend), 5)
        self.assertTrue(all({"name", "value"} <= each.keys() for each in legend))

    def test_scale_state(self):
        self.assertTrue(self.view.json.scale_state())
        self.view.do.set_scale(1000)
        self.assertGreater(self.view.json.scale_state()[0]["overscale"], 1)

    def test_no_warnings(self):
        self.assertEqual(self.view.json.warnings(), [])


class TypesTest(ViewTest):
    def test_types(self):
        self.assertGreater(len(self.view.json.type_info("S-101", None)), 100)
        light = self.view.json.type_info("S-101", "LightAllAround")
        self.assertEqual((light["kind"], light["geometries"]), ("feature", ["point"]))
        self.assertTrue(any(each.get("values") for each in light["attributes"]))
        self.assertTrue(any(each.get("attributes") for each in light["attributes"]))
        self.assertFails(self.view.type_info("S-101", "NoSuchType"))


class FilesTest(ViewTest):
    def test_support_file(self):
        self.open(EXCHANGE_SET)
        self.view.do.set_center(60.98, -32.5)
        self.view.do.set_scale(20000)
        self.view.do.draw()
        dataset = next(each["file"] for each in self.view.json.layer_info(0)["datasets"])
        self.support(0, dataset)

    def test_support_file_of_a_cell_opened_by_itself(self):
        self.open(CELL)
        self.support(0, None)

    def support(self, layer, dataset):
        name = "10100AACHAINS.TXT"
        data, (size,) = call_out("opens100_view_support_file", self.view.handle, layer, dataset, name)
        self.assertTrue(data, self.view.last_error())
        self.assertEqual(ctypes.string_at(data, size), (CELLS.parent / "SUPPORT_FILES" / name).read_bytes())
        self.assertFails(self.view.support_file(layer, dataset, "NONE.TXT", None), Constants.ERROR_NOT_FOUND)

    def test_support_file_cannot_leave_its_folders(self):
        cells = self.folder / "S-101" / "DATASET_FILES"
        cells.mkdir(parents=True)
        shutil.copy(CELL, cells)
        (self.folder / "secret.txt").write_text("x")
        self.open(cells / CELL.name)
        for name in ("../../secret.txt", str(self.folder / "secret.txt")):
            self.assertFalse(self.view.support_file(0, None, name, None), name)

    def test_xyz(self):
        file = self.folder / "a.xyz"
        file.write_text("lon lat depth\n126.5 35.1 3.2\n126.6,35.2,4\n")
        self.assertEqual(self.view.json.read_xyz(file, 0), {"points": [[126.5, 35.1, 3.2], [126.6, 35.2, 4]], "skipped": 1})
        file.write_text("35.1 126.5 3.2\n")
        self.assertEqual(self.view.json.read_xyz(file, 1)["points"], [[126.5, 35.1, 3.2]])

    def test_s128(self):
        file = self.folder / "a.gml"
        file.write_text("no catalogue")
        self.assertFails(self.view.read_s128(file), Constants.ERROR_FORMAT)
        self.assertFails(self.view.read_s128(None), Constants.ERROR_NO_DATABASE)

    def test_chart1(self):
        # The pages are not in the repository: what is no folder of them has none.
        self.assertFalse(self.view.chart1_pages(self.folder) not in (None, "[]"))


if __name__ == "__main__":
    unittest.main()
