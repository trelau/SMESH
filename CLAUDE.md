# SMESH

SMESH is the mesh framework of the SALOME Platform, packaged as one shared library. The repository has almost no C++ of its own: `prepare.py` downloads pinned SALOME and Netgen sources and patches them, and the root `CMakeLists.txt` builds them.

- The version is the SALOME version plus one number (`9.16.0.1`), set in `project()` in `CMakeLists.txt`.
- All SALOME sources in `sources.json` move to the same release tag together.
- Netgen stays at 6.2.2101
- The build needs OCCT 7.8 or later and VTK 9.4 or later. The tested environments are `environment.yml` (OCCT 7.9) and `environment-occt8.yml` (OCCT 8).

## Commands

Prepare the sources, required before any build:

```
python prepare.py
```

Build and install:

```
cmake -G Ninja -S . -B build/release -D CMAKE_BUILD_TYPE=Release -D CMAKE_INSTALL_PREFIX=<install prefix> -D CMAKE_PREFIX_PATH="<dependencies prefix>"
cmake --build build/release --target install
```

Build and run the tests against the install:

```
cmake -G Ninja -S test -B build/test -D CMAKE_BUILD_TYPE=Release -D CMAKE_PREFIX_PATH="<install prefix>;<dependencies prefix>"
cmake --build build/test
ctest --test-dir build/test --output-on-failure
```

Run one test case, by name or by tag:

```
build/test/test_NETGENPlugin "Mesh a box with tetrahedral elements."
build/test/test_NETGENPlugin "[NETGENPlugin]"
```

Regenerate the patches after editing files under `src/`:

```
python make_patch.py
```

- `<dependencies prefix>` is where OCCT, VTK and the other dependencies are installed. For a conda environment it is `%CONDA_PREFIX%/Library` on Windows and `$CONDA_PREFIX` on Linux and macOS.
- CI runs these commands on Windows, Linux and macOS, each with both environments, for every pull request. The Linux jobs build from the source archive (the tracked files plus `src/`), not from the checkout.
- A tag `v<version>` that matches `project()` makes a draft release with that archive, after CI passes.

## Sources and patches

- `external/` and `src/` are generated and ignored by git. `external/<source>/` is the unpatched upstream tree; `src/<Component>/` is the patched tree that is built.
- To change an upstream file, edit it under `src/`, then run `make_patch.py`. Do not write patch files by hand.
- `prepare.py` deletes and recreates `src/`. Run `make_patch.py` first, or edits under `src/` are lost.
- Patches must match upstream byte for byte, line endings included (some Netgen files are CRLF). Keep `*.patch` marked as binary in `.gitattributes`.
- A file that upstream does not have goes into `extra/` and into the component's `overlay` in `prepare.py`.
- A new upstream directory goes into `COMPONENTS` in `prepare.py` and gets a `smesh_add_directory` line in `CMakeLists.txt`.
- To move to a new upstream version, change `sources.json`, run `prepare.py`, and repair the patches that no longer apply.
- After a change to a patch, `prepare.py` or `sources.json`, run `prepare.py` again, then build and test.
- `prepare.py` and `make_patch.py` use only Python's standard library and git. Keep it that way.
- Netgen first gets `netgen62ForSalome.patch` from the NETGENPlugin tarball, then this repository's patches.
- Upstream handles OCCT version differences with `OCC_VERSION_LARGE` guards.
- One source tree builds on OCCT 7 and OCCT 8. A change for one must still compile on the other: use a spelling both accept, or a guard.
- `extra/occt8/` has headers with the names of the ones OCCT 8 removed, each including what replaced it. It is on the include path only for OCCT 8 or later. For another removed header, add one there, not a patch.
- OCCT 8 made some virtual functions non-virtual (`Adaptor3d_Curve::Value` now calls `EvalD0`). An upstream subclass then compiles but is never called, so only the tests show it. Run them on both OCCT versions.

## Build rules

- Keep the two dependency lists in step: `find_package` in `CMakeLists.txt` and `find_dependency` in `cmake/SMESHConfig.cmake.in`. TBB is linked privately and is not in the config file.
- Sources are globbed. Leave out files that need CORBA, MED or other SALOME modules by name with `EXCLUDE`, which also keeps their headers out of the install.
- All SALOME headers are installed into one directory, `include/smesh`, so file names must be unique across the library.
- Install destinations come from `GNUInstallDirs`. Use `INSTALL_INCLUDEDIR`, `INSTALL_CMAKEDIR` and `CMAKE_INSTALL_LIBDIR`, not literal paths.
- On Windows a class is exported only when its upstream export macro is defined. A new upstream directory needs its macro (`SMDS_EXPORTS`, for example) added to the `SMESH` target.
- Visual C++ has no pthread. `extra/pthread` provides the part that SALOME KERNEL uses.
- Programs must not define `SALOME_USE_64BIT_IDS`: the installed `smIdType.hxx` carries the choice.

## Tests

- `test/` is a separate CMake project that finds only the installed SMESH. Each `test/src/<Name>.t.cpp` becomes the executable `test_<Name>`.
- Use the Catch2 v2 API (`<catch2/catch.hpp>`).
- Take hypothesis and algorithm IDs from `SMESH_Gen::GetANewId()`. Hard-coded IDs collide with the helper algorithms that some algorithms create.
- Do not assert the node and element counts that Netgen produces. Assert counts fixed by the hypotheses, element types, and total area and volume.
- Test what a program that uses the library would call, not internal helpers.
- Tag a case `[known]` when it pins upstream behaviour that looks like a defect and is left unpatched. When one fails after an update, upstream changed the behaviour: adapt the case on purpose, do not just make it pass.
- Tag a case `[patch]` when it passes only with one of this repository's patches, and name the patch in a comment.
- Mesh shapes with `Mesher` from `test/src/Mesher.hxx`. It throws when the mesh refuses a hypothesis, which would otherwise go unnoticed.
