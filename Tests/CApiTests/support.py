"""What the tests of the C API share. They use only data the repository has: the S-101 cells of
ProgramData/SampleCharts, the small grids of data/, and what they make through the API itself."""
import shutil
import tempfile
import unittest
from pathlib import Path

from opens100 import REPOSITORY, Constants, Failed, View

PROGRAM_DATA = REPOSITORY / "ProgramData"
EXCHANGE_SET = PROGRAM_DATA / "SampleCharts" / "PowerUp" / "S100_ROOT" / "CATALOG.XML"
CELLS = EXCHANGE_SET.parent / "S-101" / "DATASET_FILES"
# 270 features of most kinds, and 1932 for what needs a longer run.
CELL = CELLS / "10100AA_X01NE.000"
LARGE_CELL = CELLS / "10100AA_X0000.000"
GRIDS = Path(__file__).resolve().parent / "data"


class ViewTest(unittest.TestCase):
    """A test with a view that has the S-101 catalogues, and a folder of its own."""

    size = (800, 600)
    all_products = False

    def setUp(self):
        # A name that is not ASCII, as the folders of many users are.
        self.folder = Path(tempfile.mkdtemp(prefix="opens100-\ud55c\uae00-"))
        self.addCleanup(shutil.rmtree, self.folder, ignore_errors=True)
        self.view = self.new_view()

    def new_view(self):
        view = View()
        self.addCleanup(view.close)
        if self.all_products:
            view.do.add_catalogue_folder(PROGRAM_DATA)
        else:
            view.do.add_catalogues(PROGRAM_DATA / "FC" / "S-101_FC.xml",
                                   PROGRAM_DATA / "PC" / "S101_Portrayal" / "portrayal_catalogue.xml")
        view.do.set_size(*self.size)
        return view

    def open(self, *files):
        for file in files:
            self.view.do.add_layer(file)
        self.view.do.fit()

    def assertFails(self, result, code=Constants.ERROR_FAILED):
        """The call returned 0 or NULL, for this kind of reason, and says why."""
        self.assertFalse(result)
        self.assertEqual(self.view.last_error_code(), code, self.view.last_error())
        self.assertTrue(self.view.last_error())

    def ids(self, code, layer=0, limit=5000):
        return [each["id"] for each in self.view.json.find(layer, code, None, limit)]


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
