"""The header itself, and what needs no view."""
import re
import unittest
from pathlib import Path

from opens100 import FUNCTIONS, REPOSITORY, View, call, call_out


class HeaderTest(unittest.TestCase):
    def test_every_declaration_is_read(self):
        text = (REPOSITORY / "CApi" / "opens100.h").read_text(encoding="utf-8")
        self.assertEqual(len(FUNCTIONS), len(re.findall(r"^OPENS100_C_API\b", text, re.M)))

    def test_every_function_is_called_by_a_test(self):
        """By its name: as a method, or as a text given to a helper (which for "change" in
        test_settings.py stands for the setter too)."""
        here = Path(__file__).resolve().parent
        text = "\n".join(file.read_text(encoding="utf-8") for file in here.glob("*.py"))
        named = set(re.findall(r"\.(\w+?)_?\(", text)) | set(re.findall(r'"(\w+)"', text))
        named |= {"set_" + name for name in re.findall(r'self\.change\("(\w+)"', text)}
        self.assertEqual([name for name in FUNCTIONS
                          if name not in named and name.removeprefix("opens100_view_") not in named], [])


class WithoutViewTest(unittest.TestCase):
    def test_version(self):
        declared = re.search(r"project\(\s*opens100\s+VERSION\s+([\d.]+)",
                             (REPOSITORY / "CMakeLists.txt").read_text(encoding="utf-8"), re.I)
        self.assertEqual(call("opens100_version"), declared.group(1))

    def test_measure(self):
        result, (rhumb, course, geodesic, bearing) = call_out("opens100_measure", 129.0, 35.0, 130.0, 36.0)
        self.assertEqual(result, 1)
        self.assertAlmostEqual(rhumb, geodesic, delta=100)
        self.assertAlmostEqual(geodesic, 143200, delta=1000)
        self.assertTrue(30 < bearing < course < 45)

    def test_outputs_may_be_left_out(self):
        self.assertEqual(call("opens100_measure", 129.0, 35.0, 130.0, 36.0, None, None, None, None), 1)

    def test_no_view(self):
        call("opens100_view_destroy", None)
        self.assertEqual(call("opens100_view_draw", None), 0)

    def test_new_view(self):
        view = View()
        self.addCleanup(view.close)
        self.assertEqual((view.last_error(), view.last_error_code(), view.layer_count()), ("", 0, 0))
        self.assertIsNone(view.last_picture())


if __name__ == "__main__":
    unittest.main()
