#!/bin/sh
# Makes the Windows package of the viewer from the Release build of this checkout:
#
#   sh tools/package-windows.sh <version> <output folder>
#
# Build OpenS100.sln (Release, x64) first. The package is the folder
# OpenS100-<version>-win-x64 and a .zip of it: bin (the program, its libraries and the
# Visual C++ and MFC runtime), ProgramData as it is committed (catalogues, sample charts),
# TEMP, and the licences of the libraries.
#
# VCREDIST names the x64 folder of the Visual C++ redistributables when it is not found
# (...\VC\Redist\MSVC\<version>\x64).
set -e

VER="$1"
OUT="$2"
if [ -z "$VER" ] || [ -z "$OUT" ]; then
  echo "usage: sh tools/package-windows.sh <version> <output folder>" >&2
  exit 2
fi

REPO=$(cd "$(dirname "$0")/.." && pwd)
NAME="OpenS100-$VER-win-x64"
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
PKG="$OUT/$NAME"

# The redistributables of the highest version that have the MFC library.
if [ -z "$VCREDIST" ]; then
  best=""
  for d in "/c/Program Files/Microsoft Visual Studio"/*/*/VC/Redist/MSVC/[0-9]*/x64; do
    if ls "$d"/Microsoft.VC*.MFC/mfc140u.dll >/dev/null 2>&1; then
      version=$(basename "$(dirname "$d")")
      if [ "$(printf '%s\n%s\n' "$best" "$version" | sort -V | tail -1)" = "$version" ]; then
        best="$version"
        VCREDIST="$d"
      fi
    fi
  done
fi
if [ -z "$VCREDIST" ]; then
  echo "The Visual C++ redistributables were not found: set VCREDIST." >&2
  exit 1
fi

cd "$REPO"
if [ ! -f Release_x64/OpenS100.exe ]; then
  echo "Release_x64/OpenS100.exe is missing: build the Release configuration first." >&2
  exit 1
fi

rm -rf "$PKG" "$OUT/$NAME.zip"
mkdir -p "$PKG/bin" "$PKG/TEMP" "$PKG/licenses"

cp Release_x64/OpenS100.exe "$PKG/bin/"
for f in Release_x64/*.dll; do
  case "$(basename "$f")" in
    gtest*.dll) ;;                      # of the unit tests
    *) cp "$f" "$PKG/bin/" ;;
  esac
done
cp "$VCREDIST"/Microsoft.VC*.CRT/*.dll "$PKG/bin/"
cp "$VCREDIST"/Microsoft.VC*.MFC/mfc140u.dll "$PKG/bin/"

# The committed files of ProgramData only: no settings of this machine.
git archive HEAD ProgramData | tar -x -C "$PKG"
mkdir -p "$PKG/ProgramData/data" "$PKG/ProgramData/LuaLog"

cp LICENSE.txt "$PKG/"
for d in vcpkg_installed/x64-windows/x64-windows/share/*/; do
  if [ -f "$d/copyright" ]; then
    cp "$d/copyright" "$PKG/licenses/$(basename "$d").txt"
  fi
done

cat > "$PKG/README.txt" <<EOF
OpenS100 $VER for Windows (x64)

Start bin\\OpenS100.exe. Keep the folders as they are: the program reads
..\\ProgramData and writes to ..\\TEMP, so unpack it where you may write.

The first start installs the feature and portrayal catalogues of
ProgramData into the System Database (%LOCALAPPDATA%\\OpenS100\\SDB).
It also installs the sample charts of ProgramData\\SampleCharts: the
"PowerUp" exchange set of the IHO S-164 test data (release v2.0.0-r2 of
https://github.com/iho-ohi/S-164-Sub-Group), unchanged. They show a
place that does not exist and are for testing only: NOT FOR NAVIGATION.
Add your own datasets or exchange sets in the program.

Source: https://github.com/S-100ExpertTeam/OpenS100
Licence: LICENSE.txt; the licences of the libraries are in licenses\\.
EOF

cd "$OUT"
powershell.exe -NoProfile -Command "Compress-Archive -Path '$NAME' -DestinationPath '$NAME.zip' -CompressionLevel Optimal"
echo "$OUT/$NAME.zip"
