"""Layers, where the view looks, and its pictures."""
import ctypes
import struct
import threading
import unittest

from opens100 import Constants, call
from support import CELL, CELLS, EXCHANGE_SET, LARGE_CELL, PROGRAM_DATA, ViewTest


class LayersTest(ViewTest):
    def test_order_visibility_and_removal(self):
        other = CELLS / "10100AA_X01SE.000"
        self.open(CELL, other)
        view = self.view
        self.assertEqual(view.layer_count(), 2)
        both = view.picture()
        view.do.move_layer(0, 1)
        self.assertEqual([view.layer_path(0), view.layer_path(1)], [str(other), str(CELL)])
        view.do.move_layer(1, 0)
        self.assertEqual(view.layer_path(0), str(CELL))
        view.do.set_layer_visible(0, 0)
        self.assertEqual((view.layer_visible(0), view.layer_visible(1)), (0, 1))
        self.assertNotEqual(view.picture(), both)
        view.do.set_layer_visible(0, 1)
        self.assertEqual(view.picture(), both)
        view.do.remove_layer(0)
        self.assertEqual((view.layer_count(), view.layer_path(0)), (1, str(other)))
        self.assertIsNone(view.layer_path(1))
        self.assertFails(view.remove_layer(7))

    def test_layer_info(self):
        self.open(CELL)
        info = self.view.json.layer_info(0)
        self.assertEqual((info["path"], info["product"], info["shown"]), (str(CELL), "S-101", True))
        self.assertEqual(len(info["datasets"]), 1)
        self.assertEqual(info["datasets"][0]["features"], 270)
        for value, name in zip(self.view.out.layer_extent(0), ("west", "south", "east", "north")):
            self.assertAlmostEqual(value, info[name], places=6)

    def test_exchange_set_is_one_layer(self):
        self.open(EXCHANGE_SET)
        self.assertEqual(self.view.layer_count(), 1)
        # A draw opens the cells of the set that suit the scale.
        self.view.do.set_center(60.98, -32.5)
        self.view.do.set_scale(20000)
        self.view.do.draw()
        self.assertTrue(self.view.json.layer_info(0)["datasets"])
        self.assertTrue(self.view.json.pick(400, 300, 20))

    def test_from_memory(self):
        data = CELL.read_bytes()
        self.view.do.add_layer_from_memory(CELL.name, data, len(data))
        self.view.do.fit()
        picture = self.view.picture()
        self.view.do.remove_layer(0)
        self.open(CELL)
        self.assertEqual(self.view.picture(), picture)

    def test_background(self):
        self.open(CELL)
        self.view.do.set_scale(5000000)
        before = self.view.picture()
        self.view.do.add_background(PROGRAM_DATA / "World" / "World.shp")
        self.assertEqual(self.view.layer_count(), 1)
        self.view.do.set_center(127.5, 36.0)
        self.assertNotEqual(self.view.picture(), before)

    def test_failures_have_a_kind(self):
        self.assertFails(self.view.add_layer(self.folder / "101XX0000000.000"), Constants.ERROR_NOT_FOUND)
        wrong = self.folder / "101XX0000000.000"
        wrong.write_bytes(b"no dataset")
        self.assertFails(self.view.add_layer(wrong), Constants.ERROR_FORMAT)
        self.assertEqual(self.view.layer_count(), 0)


class CataloguesTest(ViewTest):
    all_products = True

    def test_folder_of_catalogues(self):
        listed = self.view.json.catalogues()
        self.assertLessEqual({"S-101", "S-102", "S-104", "S-111", "S-124"}, {each["product"] for each in listed})
        self.assertEqual({each["kind"] for each in listed}, {"feature", "portrayal"})


class WhereTest(ViewTest):
    def setUp(self):
        super().setUp()
        self.open(CELL)

    def test_positions_and_pixels(self):
        view = self.view
        view.do.set_center(60.98, -32.5)
        x, y = view.out.position_to_pixel(60.98, -32.5)
        self.assertTrue(abs(x - 400) <= 1 and abs(y - 300) <= 1, (x, y))
        longitude, latitude = view.out.pixel_to_position(400, 300)
        self.assertAlmostEqual(longitude, 60.98, places=3)
        self.assertAlmostEqual(latitude, -32.5, places=3)
        west, south, east, north = view.out.extent()
        self.assertTrue(west < 60.98 < east and south < -32.5 < north)

    def test_scale_pan_zoom(self):
        view = self.view
        view.do.set_scale(50000)
        self.assertAlmostEqual(view.scale(), 50000, delta=500)
        longitude, latitude = view.out.pixel_to_position(100, 200)
        view.do.pan(30, -20)
        moved = view.out.pixel_to_position(130, 180)
        self.assertAlmostEqual(moved[0], longitude, places=6)
        self.assertAlmostEqual(moved[1], latitude, places=6)
        view.do.zoom(2.0, 130, 180)
        self.assertAlmostEqual(view.scale(), 25000, delta=500)
        kept = view.out.pixel_to_position(130, 180)
        self.assertAlmostEqual(kept[0], longitude, places=4)
        self.assertAlmostEqual(kept[1], latitude, places=4)

    def test_fit(self):
        view = self.view
        view.do.fit_extent(60.97, -32.51, 60.98, -32.50)
        west, south, east, north = view.out.extent()
        self.assertTrue(west <= 60.9701 and south <= -32.5099 and east >= 60.9799 and north >= -32.5001)
        self.assertLess(east - west, 0.05)
        view.do.fit_layer(0)
        shown, layer = view.out.extent(), view.out.layer_extent(0)
        self.assertTrue(shown[0] <= layer[0] + 1e-4 and shown[2] >= layer[2] - 1e-4)

    def test_rotation(self):
        before = self.view.picture()
        self.view.do.set_rotation(90)
        self.assertEqual(self.view.rotation(), 90)
        self.assertNotEqual(self.view.picture(), before)
        self.view.do.set_rotation(0)
        self.assertEqual(self.view.picture(), before)

    def test_a_resize_keeps_the_scale(self):
        before = self.view.scale()
        self.view.do.set_size(500, 900)
        self.assertAlmostEqual(self.view.scale(), before, delta=2)
        self.view.do.draw()
        self.assertEqual(self.view.last_picture()[1:], (500, 900))

    def test_projections(self):
        pictures = set()
        for projection in (Constants.PROJECTION_POLAR_SOUTH, Constants.PROJECTION_EQUIRECTANGULAR,
                           Constants.PROJECTION_TRANSVERSE_MERCATOR, Constants.PROJECTION_MERCATOR):
            self.view.do.set_projection(projection)
            self.assertEqual(self.view.projection(), projection)
            self.view.do.fit()
            pictures.add(self.view.picture())
        self.assertEqual(len(pictures), 4)


class PicturesTest(ViewTest):
    def setUp(self):
        super().setUp()
        self.open(CELL)
        self.view.do.draw()
        self.picture = self.view.last_picture()[0]
        self.drawn = self.view.picture()

    def test_size(self):
        self.assertEqual(self.view.last_picture()[1:], self.size)
        self.assertEqual(len(self.picture), 800 * 600 * 4)
        self.assertGreater(len(set(self.picture[0::4])), 10)

    def test_margin(self):
        self.view.do.draw_with_margin(100)
        wide, width, height = self.view.last_picture()
        self.assertEqual((width, height), (1000, 800))

        def pixel(picture, row, x, y):
            at = (y * row + x) * 4
            return picture[at:at + 4]

        def same(offset):
            return sum(pixel(wide, 1000, x + offset, y + offset) == pixel(self.picture, 800, x, y)
                       for y in range(0, 600, 5) for x in range(0, 800, 5))

        # Not all of it is the same: the symbols of an area are centred in what shows of it, and
        # its pattern begins at the corner of the picture.
        self.assertGreater(same(100), 120 * 160 * 0.85)
        self.assertEqual(max(range(97, 104), key=same), 100)
        self.assertEqual(self.view.picture(), self.drawn)

    def test_copies(self):
        copied = ctypes.create_string_buffer(len(self.picture))
        self.view.do.copy_pixels(copied, 800, 600, 3200)
        self.assertTrue(copied.raw == self.picture)
        self.assertFails(self.view.copy_pixels(copied, 799, 600, 3200))

    def test_draw_into_the_pixels_of_the_caller(self):
        for row in (3200, 3264):
            with self.subTest(row=row):
                pixels = ctypes.create_string_buffer(b"\x55" * (row * 600), row * 600)
                self.view.do.draw_into(pixels, 800, 600, row)
                raw = pixels.raw
                self.assertTrue(b"".join(raw[y * row:y * row + 3200] for y in range(600)) == self.picture)
                self.assertTrue(all(set(raw[y * row + 3200:(y + 1) * row]) <= {0x55} for y in range(600)))
        self.assertFails(self.view.draw_into(pixels, 799, 600, 3200))
        self.assertEqual(self.view.picture(), self.drawn)

    def test_files(self):
        drawn, printed = self.folder / "view.png", self.folder / "print.png"
        self.view.do.write_png(drawn)
        self.view.do.export_png(printed, 1500, 1100, 118.11)
        for file, size in ((drawn, (800, 600)), (printed, (1500, 1100))):
            head = file.read_bytes()[:24]
            self.assertEqual(head[:8], b"\x89PNG\r\n\x1a\n")
            self.assertEqual(struct.unpack(">II", head[16:24]), size)
        self.assertEqual(self.view.picture(), self.drawn)

    def test_font(self):
        self.view.do.add_font(PROGRAM_DATA / "PC" / "S124_Portrayal" / "Fonts" / "OpenSans-Bold.ttf")
        self.view.do.draw()
        self.assertFalse(self.view.add_font(self.folder / "none.ttf"))

    def test_cancel(self):
        view = self.view
        view.do.remove_layer(0)
        self.open(LARGE_CELL)
        whole = view.picture()
        cut = False
        for _ in range(20):
            results = []
            drawing = threading.Thread(target=lambda: results.append(view.draw()))
            drawing.start()
            while drawing.is_alive():
                view.cancel_draw()
            drawing.join()
            if not results[0]:
                self.assertEqual(view.last_error_code(), Constants.ERROR_CANCELLED)
                self.assertIsNone(view.last_picture())
                cut = True
                break
        self.assertTrue(cut, "no draw of 20 was cut short")
        view.cancel_draw()
        self.assertEqual(view.picture(), whole, "a cancel with no draw in hand does nothing")


class DiagnosticsTest(ViewTest):
    def test_log(self):
        from opens100 import Log
        heard = []
        callback = Log(lambda text, user: heard.append(text.decode("utf-8")))
        call("opens100_set_log", callback, None)
        try:
            self.open(CELL)
            self.view.do.draw()
        finally:
            call("opens100_set_log", Log(0), None)
        count = len(heard)
        self.view.do.rebuild()
        self.assertEqual(len(heard), count, "nothing is heard after it ended")


if __name__ == "__main__":
    unittest.main()
