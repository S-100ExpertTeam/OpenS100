"""The C API (CApi/opens100.h) as a language other than C++ calls it: the shared library, loaded
with ctypes. The functions and their types are read from the header, so that a function the library
does not export, or one the header declares in a way nothing can call, fails here."""
import ctypes
import hashlib
import json
import os
import re
from pathlib import Path

REPOSITORY = Path(__file__).resolve().parents[2]
HEADER = REPOSITORY / "CApi" / "opens100.h"

Progress = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_size_t, ctypes.c_size_t, ctypes.c_void_p)
Log = ctypes.CFUNCTYPE(None, ctypes.c_char_p, ctypes.c_void_p)

_VALUES = {
    "void": None,
    "int": ctypes.c_int,
    "unsigned int": ctypes.c_uint,
    "long long": ctypes.c_longlong,
    "size_t": ctypes.c_size_t,
    "float": ctypes.c_float,
    "double": ctypes.c_double,
    "opens100_progress": Progress,
    "opens100_log": Log,
    "char*": ctypes.c_char_p,
    "int*": ctypes.POINTER(ctypes.c_int),
    "unsigned int*": ctypes.POINTER(ctypes.c_uint),
    "size_t*": ctypes.POINTER(ctypes.c_size_t),
    "double*": ctypes.POINTER(ctypes.c_double),
    "void*": ctypes.c_void_p,
    "uint8_t*": ctypes.c_void_p,
    "opens100_view*": ctypes.c_void_p,
}


def _type(text):
    return _VALUES[re.sub(r"\s*\*", "*", re.sub(r"\bconst\b", "", text)).strip()]


def _parameter(text):
    return _type(re.match(r"(.*?[\s*])\w+$", text.strip()).group(1))


def read_header():
    """The functions of the header: name -> (type of the result, types of the parameters)."""
    text = re.sub(r"/\*.*?\*/", "", HEADER.read_text(encoding="utf-8"), flags=re.S)
    functions = {}
    for result, name, parameters in re.findall(r"^OPENS100_C_API\s+([^;]*?)(opens100_\w+)\(([^)]*)\);", text, re.M):
        listed = [] if parameters.strip() == "void" else parameters.split(",")
        functions[name] = (_type(result), [_parameter(each) for each in listed])
    return functions


def read_constants():
    """The numbers the header defines, without their OPENS100_."""
    text = HEADER.read_text(encoding="utf-8")
    return {name: int(value) for name, value in re.findall(r"^#define OPENS100_(\w+) (\d+)\b", text, re.M)}


def _load():
    path = os.environ.get("OPENS100_LIBRARY")
    if not path:
        raise RuntimeError("OPENS100_LIBRARY names the shared library (opens100.dll, libopens100.so)")
    if os.name == "nt":
        for folder in [os.path.dirname(path), *os.environ.get("OPENS100_DLL_FOLDERS", "").split(os.pathsep)]:
            if folder:
                os.add_dll_directory(os.path.abspath(folder))
    return ctypes.CDLL(path)


FUNCTIONS = read_header()
library = _load()
for _name, (_result, _parameters) in FUNCTIONS.items():
    _function = getattr(library, _name)
    _function.restype = _result
    _function.argtypes = _parameters


class Constants:
    pass


for _name, _value in read_constants().items():
    setattr(Constants, _name, _value)


def _given(value):
    if isinstance(value, Path):
        value = str(value)
    if isinstance(value, str):
        return value.encode("utf-8")
    if isinstance(value, (list, tuple)):
        return (ctypes.c_double * len(value))(*value)
    return value


def call(name, *arguments):
    """Calls a function: texts are str, arrays of positions are lists."""
    result = getattr(library, name)(*[_given(each) for each in arguments])
    return result.decode("utf-8") if isinstance(result, bytes) else result


def call_out(name, *arguments):
    """Calls a function whose last parameters are outputs, and returns (its result, the outputs)."""
    types = FUNCTIONS[name][1][len(arguments):]
    outputs = [each._type_() for each in types]
    result = call(name, *arguments, *[ctypes.byref(each) for each in outputs])
    return result, [each.value for each in outputs]


class Failed(Exception):
    def __init__(self, function, code, message):
        super().__init__("%s: %s (%d)" % (function, message, code))
        self.code = code
        self.message = message


class _Calls:
    def __init__(self, view, finish):
        self._view = view
        self._finish = finish

    def __getattr__(self, name):
        return lambda *arguments: self._finish(self._view, name.rstrip("_"), arguments)


def _checked(view, name, arguments):
    result = call("opens100_view_" + name, view.handle, *arguments)
    if not result:
        raise Failed(name, view.last_error_code(), view.last_error())
    return result


def _out(view, name, arguments):
    result, outputs = call_out("opens100_view_" + name, view.handle, *arguments)
    if not result:
        raise Failed(name, view.last_error_code(), view.last_error())
    return outputs


class View:
    """A view. view.scale() calls opens100_view_scale and returns what it does; view.do.fit()
    raises Failed for 0 or NULL; view.json.find(...) reads the JSON too; view.out.extent()
    returns the outputs. A name Python keeps for itself ends in "_": view.import_()."""

    def __init__(self):
        self.handle = call("opens100_view_create")
        self.do = _Calls(self, _checked)
        self.json = _Calls(self, lambda *of: json.loads(_checked(*of)))
        self.out = _Calls(self, _out)

    def __getattr__(self, name):
        name = name.rstrip("_")
        if "opens100_view_" + name not in FUNCTIONS:
            raise AttributeError(name)
        return lambda *arguments: call("opens100_view_" + name, self.handle, *arguments)

    def close(self):
        if self.handle:
            call("opens100_view_destroy", self.handle)
            self.handle = None

    def last_picture(self):
        """(the bytes of the last draw, its width, its height), or None when there is none."""
        pixels, (width, height, row) = call_out("opens100_view_pixels", self.handle)
        return (ctypes.string_at(pixels, row * height), width, height) if pixels else None

    def picture(self):
        """Draws, and returns what stands for the picture: the same text for the same pixels."""
        self.do.draw()
        return hashlib.sha256(self.last_picture()[0]).hexdigest()
