# SMESH

[![CI](https://github.com/trelau/SMESH/actions/workflows/ci.yml/badge.svg)](https://github.com/trelau/SMESH/actions/workflows/ci.yml)

A standalone build of the mesh framework from the [SALOME Platform](https://www.salome-platform.org).

It includes the mesh data structure, the UNV, STL, DAT and GMF file formats, the standard SALOME
meshers and the Netgen plugin. It is built and tested on Windows, Linux and macOS.

This repository contains almost no source code of its own. It downloads pinned releases of the
SALOME and Netgen sources, removes the parts that depend on the rest of SALOME (CORBA, MED, Qt and
the study) with a small set of patches, and builds what remains with its own CMake file.

## Versions

The version of this project is the SALOME version plus one number of its own, for example
`9.16.0.1`.

| Source | Version |
| --- | --- |
| SALOME (SMESH, KERNEL, GEOM, NETGENPlugin) | 9.16.0 |
| Netgen | 6.2.2101 |

## Requirements

- A C++17 compiler, CMake 3.18 or later, Python 3 and git
- [OpenCASCADE](https://dev.opencascade.org) 7.8 or later
- [VTK](https://vtk.org) 9.4 or later
- [Boost](https://www.boost.org) (filesystem, thread, serialization, regex)
- [oneTBB](https://github.com/uxlfoundation/oneTBB), to build the library only
- zlib
- [Catch2](https://github.com/catchorg/Catch2) version 2 and CMake 3.22 or later, for the tests only

`environment.yml` lists the conda-forge packages that the build is developed and tested with:

    conda env create -f environment.yml
    conda activate smesh

`environment-occt8.yml` is the same with OpenCASCADE 8. The build is tested with both.

## Build

Prepare the sources. This downloads the upstream releases listed in `sources.json` into
`external/`, checks them, and writes the patched source tree to `src/`:

    python prepare.py

Then configure, build and install with CMake:

    cmake -G Ninja -S . -B build/release -D CMAKE_BUILD_TYPE=Release -D CMAKE_PREFIX_PATH="<dependencies prefix>" -D CMAKE_INSTALL_PREFIX=<install prefix>
    cmake --build build/release --target install

`<dependencies prefix>` is where OpenCASCADE, VTK and the other requirements are installed. For a
conda environment it is `%CONDA_PREFIX%/Library` on Windows and `$CONDA_PREFIX` on Linux and macOS.

`CMAKE_INSTALL_PREFIX` defaults to `install` in this repository. Under it the files go to the
standard directories: `bin`, `include/smesh`, and `lib` or `lib64`, which `CMAKE_INSTALL_LIBDIR`
changes. The CMake package is in `cmake/SMESH` under the library directory.

The source archive attached to a release, `smesh-<version>.tar.gz`, already contains `src/`. It
builds with the two CMake commands above, without `prepare.py` and without downloads.

## Use

    find_package(SMESH REQUIRED)
    target_link_libraries(my_program PRIVATE SMESH::SMESH)

Add the install prefix to `CMAKE_PREFIX_PATH` so that CMake finds the package.
`find_package(SMESH)` also finds OpenCASCADE, VTK and Boost. `SMESH::SMESH` is the only library to
link, and it adds the include directory of the headers, `include/smesh`. Netgen itself is a second
library, `nglib4smesh`, which `SMESH::SMESH` links.

The package sets `SMESH_USE_64BIT_IDS` to `ON` when the IDs of nodes and elements (`smIdType`) are
64-bit. The installed headers already select the type, so a program must not define
`SALOME_USE_64BIT_IDS` itself.

The tests in `test/src` are short examples of meshing with the library.

## Test

The tests build against an installed SMESH:

    cmake -G Ninja -S test -B build/test -D CMAKE_BUILD_TYPE=Release -D CMAKE_PREFIX_PATH="<install prefix>;<dependencies prefix>"
    cmake --build build/test
    ctest --test-dir build/test --output-on-failure

The workflow in `.github/workflows/ci.yml` runs these steps on Windows, Linux and macOS for every
pull request.

## What is not included

- The SALOME GUI, the CORBA and Python interfaces, and the MED, CGNS and MG-Adapt support.
  Reading or writing a MED file throws an exception.
- Meshing in separate processes or on remote machines
- MEFISTO2, which SALOME has removed

## Changing the sources

| To change | Do this |
| --- | --- |
| How the libraries are built | Edit `CMakeLists.txt` |
| Which upstream directories are used | Edit the `COMPONENTS` table in `prepare.py` and run it |
| An upstream source file | Edit it under `src/`, then run `python make_patch.py` to update `patch/` |
| The upstream version | Edit `sources.json`, run `prepare.py`, and repair the patches that no longer apply |

## License

LGPL 2.1, as SALOME. See `LICENSE.txt`.
