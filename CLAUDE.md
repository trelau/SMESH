# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this repository is

A standalone packaging of the SALOME Platform meshing framework (SMESH) as one shared library. The repository contains almost no first-party C++: it downloads pinned upstream sources, patches them, and supplies its own CMake build in place of SALOME's.

The version is the SALOME version plus a tweak number (`9.16.0.0`). It is set once, in `project(... VERSION ...)` in the root `CMakeLists.txt`.

The default branch is `master` and the remote is named `github`.

## Source preparation (required before any build)

```
python prepare.py
```

Needs only Python's standard library and git. `prepare.py`:

1. Downloads the tarballs listed in `sources.json` (version, URL, SHA-256) into `external/` and verifies them. Cached tarballs are reused.
2. Unpacks the directories it needs into `external/<source>/`. This is the pristine upstream tree.
3. Rebuilds each directory under `src/` (`Netgen`, `Kernel`, `Geom`, `SMESH`, `NETGENPlugin`) from scratch: copies upstream directories, applies every patch under `patch/<Component>/`, then copies this repository's own files from `extra/` on top.

`external/` and `src/` are generated and ignored by git. `prepare.py` deletes and recreates `src/*` on every run, which also forces a full rebuild.

The `COMPONENTS` table at the top of `prepare.py` says what each generated directory is made of. Only the upstream directories that are built are copied; of SALOME SMESH those are the ones in `SMESH_DIRECTORIES`.

### Where to make a change

| To change | Do this |
| --- | --- |
| Build rules, link libraries, which sources are compiled | Edit the root `CMakeLists.txt` |
| An upstream source file | Edit it under `src/`, then run `python make_patch.py` |
| Add a file upstream does not have | Put it in `extra/` and add it to the component's `overlay` in `prepare.py` |
| Build another upstream directory | Add it to `COMPONENTS` in `prepare.py` and add a `smesh_add_directory` line in `CMakeLists.txt` |
| A test | Add `test/src/<Name>.t.cpp`; the test CMake file picks it up |
| Upstream version | Change the entry in `sources.json`, run `prepare.py`, repair the patches that no longer apply |

### Patches

- There is one patch per patched upstream file, at `patch/<Component>/<path of the file>.patch`. `prepare.py` applies all of them; there is no list to maintain.
- `make_patch.py [Component ...]` regenerates them by comparing `src/` with the unpatched tree, and deletes patches of files that no longer differ. Do not write patch files by hand.
- Patches must match upstream byte for byte, including line endings (some Netgen files are CRLF). `.gitattributes` marks `*.patch` as binary so git never converts them; keep that. Edit files under `src/` in a way that keeps their line endings.
- Netgen also gets `netgen62ForSalome.patch`, which ships inside the NETGENPlugin tarball and is applied before this repository's patches.
- Most patches remove SALOME dependencies this build does not provide: CORBA, MED/MEDCoupling, Qt, GEOMAlgo, and the SALOME study. Upstream handles OCCT version differences itself with `OCC_VERSION_LARGE` guards.
- The others export symbols that SALOME only uses inside one library but programs need here: the Netgen STL functions used by `NETGENPlugin_Remesher_2D`, and the class `NETGENPlugin_NETGEN_2D_ONLY`.
- One is for macOS, which SALOME does not support: `NETGENPlugin_Mesher.hxx` gets `getcwd` in place of the glibc-only `get_current_dir_name`.

## Upstream sources

| Source in `sources.json` | Repository | Used for |
| --- | --- | --- |
| `smesh` | SalomePlatform/smesh | `src/SMESH` |
| `netgenplugin` | SalomePlatform/netgenplugin | `src/NETGENPlugin`, and the Netgen patch |
| `salome_bootstrap` | SalomePlatform/salome_bootstrap | `Basics`, `SALOMELocalTrace`, `Exception` in `src/Kernel` |
| `kernel` | SalomePlatform/kernel | `Utils` in `src/Kernel` (only `Utils_ExceptHandlers` is compiled) |
| `geom` | SalomePlatform/geom | `GEOMUtils` in `src/Geom` (only `GEOMUtils.cxx` is compiled) |
| `netgen` | NGSolve/netgen | `src/Netgen` |

Netgen stays at 6.2.2101: it is the only Netgen 6 version SALOME's NETGENPlugin supports (SALOME's own default is Netgen 5.3.1). All SALOME sources move together to the same release tag.

## Build

This build needs VTK 9.4 or later (SALOME 9.16 uses its polyhedron API) and OCCT 7.8 or later (the CMake file links the toolkit names introduced in 7.8, such as `TKDESTL`). Upstream builds SALOME 9.16 with OCCT 7.9.0 and VTK 9.5. The tested environment is the one in `environment.yml` (conda-forge, `occt=7.9.2`, `vtk-base=9.5.2`). It has no compiler: Windows uses Visual Studio 2022, and Linux and macOS add the conda-forge packages `c-compiler` and `cxx-compiler`. Local development is on Windows; Linux and macOS are built only by CI.

On Windows, from a shell with the MSVC toolchain and the environment active:

```
cmake -G Ninja -S . -B build/release -D CMAKE_BUILD_TYPE=Release ^
    -D CMAKE_INSTALL_PREFIX=<install prefix> ^
    -D CMAKE_PREFIX_PATH="%CONDA_PREFIX%/Library"
cmake --build build/release --target install
```

- `CMAKE_INSTALL_PREFIX` defaults to `<repo>/install`.
- There are no build options. Netgen, NETGENPlugin and the TBB multithreading are always built.
- There is no conda recipe at present.

## CI

`.github/workflows/ci.yml` runs on pull requests, on pushes to `master`, and on request. One job per platform (Windows, Linux, macOS) creates the environment from `environment.yml` with micromamba, runs `prepare.py`, builds and installs with Ninja, then builds and runs the tests against the install. The steps are the commands of the Build and Tests sections, in bash on every platform.

- The tarballs in `external/` are cached by the checksum of `sources.json`.
- The builds use `-k 0`, so one run reports every compile error.
- A change to the dependencies goes into `environment.yml`, which CI and local setups share.

## Tests

`test/` is a separate CMake project that does `find_package(SMESH)` and nothing else to find its dependencies, so it also checks that the installed package is usable on its own. Add the install prefix to `CMAKE_PREFIX_PATH`:

```
cmake -G Ninja -S test -B build/test -D CMAKE_BUILD_TYPE=Release ^
    -D CMAKE_PREFIX_PATH="<install prefix>;%CONDA_PREFIX%/Library"
cmake --build build/test
ctest --test-dir build/test --output-on-failure
```

There is one Catch2 executable per file in `test/src/`, named `test_<Name>`, and one CTest test per executable. On Windows CTest adds the SMESH DLLs to `PATH`; the OCCT, VTK, Boost and TBB DLLs must already be on it.

Run a single test case with Catch2's filters:

```
build\test\test_NETGENPlugin "Mesh a box with tetrahedral elements."    # by name
build\test\test_NETGENPlugin "[NETGENPlugin]"                           # by tag
```

- The tests use the Catch2 v2 API (`<catch2/catch.hpp>`), so Catch2 must be below 3.0.
- `test/src/HexaBox.hxx` builds a 4 x 4 x 4 hexahedral mesh of a box that several tests share.
- Give hypotheses and algorithms IDs from `SMESH_Gen::GetANewId()`. Some algorithms (`StdMeshers_Hexa_3D`, for one) create helper algorithms with IDs from the generator, which collide with hard-coded IDs and make `AddHypothesis` fail.
- Do not assert the node and element counts that Netgen produces: they change with the Netgen and OCCT versions. Assert what must hold for any valid mesh: counts fixed by the hypotheses, element types, and total area and volume.

## Architecture

The root `CMakeLists.txt` is the whole build. It defines two targets:

| Target | Made of |
| --- | --- |
| `nglib4smesh` | Netgen: all sources of `libsrc` but the Python bindings, the Tcl packages and the visualization |
| `SMESH` | Everything taken from SALOME, added one upstream directory at a time with `smesh_add_directory` |

`smesh_add_directory(<directory of src> [EXCLUDE <regex>] [ONLY <regex>])` adds the sources of the directory to the `SMESH` library and installs its headers. All headers go into one directory, `include/smesh`; the Netgen headers go into `include/smesh/netgen` with their directory structure.

The installed package exports `SMESH::SMESH` and `SMESH::nglib4smesh`. Programs link `SMESH::SMESH` only.

Layers inside the `SMESH` library, lowest first: KERNEL pieces (`Basics`, `SALOMELocalTrace`, `Exception`, `Utils_ExceptHandlers`) → `SMDS` (mesh data structure on VTK) → `SMESHUtils` → `SMESHDS` → `Driver*` (file formats) and `Controls` → `SMESH` (`SMESH_Gen`, `SMESH_Mesh`, hypothesis and algorithm framework) → `StdMeshers` → `NETGENPlugin`. `GEOMUtils` and `MeshVSLink` sit beside them.

Points that are easy to get wrong:

- There are no global include or link directories. The OCCT, VTK and Boost headers come from the targets that `SMESH` and `nglib4smesh` link.
- The dependency list appears twice and must stay in step: `find_package` in the root `CMakeLists.txt` and `find_dependency` in `cmake/SMESHConfig.cmake.in`. TBB is the exception: it is linked privately, so the config file does not look for it.
- Sources are globbed, so files that cannot be built here are left out by name with `EXCLUDE`, which also keeps their headers out of the install: CORBA servants (`*_i`), code that needs MED (`MG_ADAPT`, `SMESH_DriverMesh`), and NETGENPlugin's separate-process and remote meshing (`*_SA`, `*_Remote`, `Runner_main`, `DriverParam`). New upstream files with such dependencies need the same treatment. The same holds for Netgen, where the exclusions are name patterns.
- File names must be unique across all directories of the `SMESH` library, because the headers are installed into one directory.
- On Windows a class or function is exported only when its upstream export macro is active. The `SMESH` target defines the macro of every SALOME library it is made of (`SMDS_EXPORTS`, `STDMESHERS_EXPORTS` and so on); a new upstream directory needs its macro added there. Upstream classes without an export macro cannot be used by programs on Windows.
- Visual C++ has no pthread, which SALOME KERNEL's trace collector uses. `extra/pthread` holds `pthread.h` and `semaphore.h` written with the C++ standard library; they implement only what KERNEL calls and are installed to `include/smesh/pthread`, because installed headers include them.
- `WITH_TBB` is defined privately. It only adds code inside the library, in the body-fitting mesher (`StdMeshers_Cartesian_3D`) and `SMESHDS_GroupOnFilter`.
- `extra/NETGENPlugin/SALOMEDS_Tool.hxx` is a small stand-in for a SALOME KERNEL class that depends on CORBA. NETGENPlugin includes it under the upstream name.
- `extra/MeshVSLink` is this repository's own code, not part of SALOME.
- MEFISTO2 was removed upstream and is not part of this build.

### 64-bit mesh IDs

`smIdType` (KERNEL `smIdType.hxx`) is `int64_t` when `SALOME_USE_64BIT_IDS` is defined and `int32_t` otherwise. The root `CMakeLists.txt` sets the CMake variable `SALOME_USE_64BIT_IDS` on 64-bit platforms and generates `smIdType.hxx` from `smIdType.hxx.in` into the build directory with the matching `#define`. The installed header therefore carries the choice, and programs must not define `SALOME_USE_64BIT_IDS` themselves. The test "Mesh IDs have the size of VTK IDs." checks it.
