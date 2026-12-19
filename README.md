# SMESH

[![CI](https://github.com/trelau/SMESH/actions/workflows/ci.yml/badge.svg)](https://github.com/trelau/SMESH/actions/workflows/ci.yml)

A standalone build of the mesh framework from the [SALOME Platform](https://www.salome-platform.org),
as one shared library that other programs can link to.

This repository contains almost no source code of its own. It downloads pinned releases of the
SALOME and Netgen sources, removes the parts that depend on the rest of SALOME (CORBA, MED, Qt and
the study) with a small set of patches, and builds what remains with its own CMake file.

If you want to use this from Python, see [pySMESH](https://github.com/trelau/pySMESH).

## Versions

The version of this project is the SALOME version plus one number of its own, for example
`9.16.0.0`.

| Source | Version |
| --- | --- |
| SALOME (SMESH, KERNEL, GEOM, NETGENPlugin) | 9.16.0 |
| Netgen | 6.2.2101, the Netgen 6 version that SALOME supports |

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

The environment has no compiler. Use Visual Studio 2022 on Windows. On Linux and macOS, add the
conda-forge compilers, which match the libraries:

    conda install -c conda-forge c-compiler cxx-compiler

## Build

Prepare the sources. This downloads the upstream releases listed in `sources.json` into
`external/`, checks them, and writes the patched source tree to `src/`:

    python prepare.py

Then configure, build and install with CMake. With the conda environment active, on Windows from a
Visual Studio command prompt:

    cmake -G Ninja -S . -B build/release -D CMAKE_BUILD_TYPE=Release -D CMAKE_PREFIX_PATH="%CONDA_PREFIX%/Library" -D CMAKE_INSTALL_PREFIX=<install prefix>
    cmake --build build/release --target install

On Linux and macOS, use `-D CMAKE_PREFIX_PATH="$CONDA_PREFIX"`.

`CMAKE_INSTALL_PREFIX` defaults to `install` in this repository.

## Use

    find_package(SMESH REQUIRED)
    target_link_libraries(my_program PRIVATE SMESH::SMESH)

`find_package(SMESH)` also finds OpenCASCADE, VTK and Boost. `SMESH::SMESH` is the only library to
link. It holds the mesh data structure, the file formats, the mesh framework, the standard meshers
and the Netgen plugin, and it adds the include directory of the headers, `include/smesh`. Netgen
itself is a second library, `nglib4smesh`, which `SMESH::SMESH` links.

## Test

The tests build against an installed SMESH:

    cmake -G Ninja -S test -B build/test -D CMAKE_BUILD_TYPE=Release -D CMAKE_PREFIX_PATH="<install prefix>;%CONDA_PREFIX%/Library"
    cmake --build build/test
    ctest --test-dir build/test --output-on-failure

The workflow in `.github/workflows/ci.yml` runs these steps on Windows, Linux and macOS for every
pull request.

## What is not included

- The SALOME GUI, the CORBA and Python interfaces, and the MED, CGNS and MG-Adapt support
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
