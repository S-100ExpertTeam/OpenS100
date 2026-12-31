# The port for a vcpkg registry

`registry/ports/opens100` is the `opens100` port in the form a registry takes it: the curated
registry of microsoft/vcpkg, or a Git registry of our own. It is not used by this repository.
`ports/opens100` stays the overlay port for development, which builds the checkout it sits in.

What differs from the overlay port:

- The sources are a release tag of this repository, with the SHA512 of its archive.
- No default features. In the curated registry a feature that adds an API is off by default,
  so the base package is the geodesy module (`opens100::latlon`) alone.
- `port-version` starts at 0.
- The usage text does not name the `skia` overlay port. With the `skia` port of vcpkg, Skia is
  built by MSVC on Windows and draws on the CPU several times slower (`ports/skia/README.md`).

## For a new release

1. Tag the release. The `VERSION` of `project()` in `CMakeLists.txt` is the version of the tag:
   `find_package(opens100 <version>)` compares with it.
2. Set `"version"` in `vcpkg.json` to the tag.
3. Put `SHA512 0` in `portfile.cmake`, install the port once and copy the hash vcpkg prints.
4. Bring the features in line with `ports/opens100/vcpkg.json` if they changed.

## Trying it

From the vcpkg directory (classic mode), with roots of its own so nothing installed is touched:

```
vcpkg install "opens100[core,dataset,portrayal,view]" --overlay-ports=<repo>/registry/ports
    --x-install-root=<scratch>/i --x-buildtrees-root=<scratch>/b --x-packages-root=<scratch>/p
```

## Sending it to microsoft/vcpkg

In a fork of microsoft/vcpkg: copy `ports/opens100` to `ports/opens100`, run
`vcpkg format-manifest ports/opens100/vcpkg.json`, commit, run `vcpkg x-add-version opens100`,
commit the files under `versions/`, and open the pull request as a draft until its checks pass.
The rules are in the maintainer guide:
https://learn.microsoft.com/vcpkg/contributing/maintainer-guide
