"""Writes the grids the tests read, over 126.00-126.05 E, 36.00-36.05 N. Not run by the tests:
it needs h5py and numpy, and its files are in the repository.

102XX00DEPTH12.h5  S-102, 2 to 44 m from west to east, vertical datum 12 (mean lower low water)
102XX00DEPTH15.h5  the same with vertical datum 15
104XX00LEVEL12.h5  S-104, 1.5, 2.5 and 3.5 m at three hours, vertical datum 12
"""
from pathlib import Path

import h5py
import numpy as np

HERE = Path(__file__).resolve().parent
WEST, SOUTH, SIDE = 126.0, 36.0, 0.05


def start(name, specification, datum, vertical):
    file = h5py.File(HERE / name, "w", track_order=False)
    file.attrs.update({
        "productSpecification": np.bytes_(specification), "issueDate": np.bytes_("20240101"),
        "horizontalCRS": np.int32(4326), "verticalCS": np.int32(vertical), "verticalCoordinateBase": np.int32(2),
        "verticalDatumReference": np.int32(1), "verticalDatum": np.int32(datum),
        "westBoundLongitude": np.float32(WEST), "eastBoundLongitude": np.float32(WEST + SIDE),
        "southBoundLatitude": np.float32(SOUTH), "northBoundLatitude": np.float32(SOUTH + SIDE)})
    return file


def describe(file, feature, members):
    text = h5py.string_dtype()
    names = ("code", "name", "uom.name", "fillValue", "datatype", "lower", "upper", "closure")
    rows = np.array([tuple(each) for each in members], dtype=[(name, text) for name in names])
    group = file.create_group("Group_F")
    group.create_dataset("featureCode", data=np.array([feature.encode()], dtype="S20"))
    group.create_dataset(feature, data=rows)


def grid(file, feature, points, records, **more):
    spacing = SIDE / (points - 1)
    container = file.create_group(feature)
    container.attrs.update({"dataCodingFormat": np.uint8(2), "numInstances": np.uint32(1)})
    instance = container.create_group(feature + ".01")
    instance.attrs.update({
        "gridOriginLongitude": WEST, "gridOriginLatitude": SOUTH,
        "gridSpacingLongitudinal": spacing, "gridSpacingLatitudinal": spacing,
        "numPointsLongitudinal": np.uint32(points), "numPointsLatitudinal": np.uint32(points),
        "numGRP": np.uint32(records), "startSequence": np.bytes_("0,0"), **more})
    return instance


def depths(name, datum):
    points = 51
    with start(name, "INT.IHO.S-102.3.0.0", datum, 6498) as file:
        describe(file, "BathymetryCoverage", [
            ("depth", "depth", "metres", "1000000", "H5T_FLOAT", "-14", "11050", "closedInterval"),
            ("uncertainty", "uncertainty", "metres", "1000000", "H5T_FLOAT", "0", "", "geSemiInterval")])
        y, x = np.mgrid[0:points, 0:points]
        values = np.zeros((points, points), dtype=[("depth", "<f4"), ("uncertainty", "<f4")])
        values["depth"] = 4 + x * 0.8 + 2 * np.sin(y / 5.0)
        values["uncertainty"] = 0.8
        values[:5, :5] = (1e6, 1e6)
        grid(file, "BathymetryCoverage", points, 1).create_group("Group_001").create_dataset("values", data=values)


def levels(name, datum):
    points, times = 6, ["20240102T0%d0000Z" % hour for hour in range(3)]
    with start(name, "INT.IHO.S-104.2.0", datum, 6499) as file:
        file.attrs["waterLevelTrendThreshold"] = np.float32(0.2)
        describe(file, "WaterLevel", [
            ("waterLevelHeight", "Water Level Height", "metre", "-9999.00", "H5T_FLOAT", "-99.99", "99.99", "closedInterval"),
            ("waterLevelTrend", "Water Level Trend", "", "0", "H5T_ENUM", "", "", "")])
        instance = grid(file, "WaterLevel", points, len(times),
                        dateTimeOfFirstRecord=np.bytes_(times[0]), dateTimeOfLastRecord=np.bytes_(times[-1]),
                        numberOfTimes=np.uint32(len(times)), timeRecordInterval=np.uint16(3600))
        for index, time in enumerate(times):
            group = instance.create_group("Group_%03d" % (index + 1))
            group.attrs["timePoint"] = np.bytes_(time)
            values = np.zeros((points, points), dtype=[("waterLevelHeight", "<f4"), ("waterLevelTrend", "u1")])
            values["waterLevelHeight"] = 1.5 + index
            values["waterLevelTrend"] = 2
            group.create_dataset("values", data=values)


depths("102XX00DEPTH12.h5", 12)
depths("102XX00DEPTH15.h5", 15)
levels("104XX00LEVEL12.h5", 12)
