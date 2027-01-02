# Tests of an installed SMESH. Add its install prefix to CMAKE_PREFIX_PATH.
cmake_minimum_required(VERSION 3.22)
project(test_SMESH CXX)

# No C++ standard is set here: the SMESH target must bring C++17 with it.
set(CMAKE_CXX_EXTENSIONS OFF)

# Ref https://conda-forge.org/docs/maintainer/knowledge_base.html#newer-c-features-with-old-sdk
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_definitions(_LIBCPP_DISABLE_AVAILABILITY)
endif()

find_package(SMESH REQUIRED)

# The tests use the Catch2 v2 API.
find_package(Catch2 2 REQUIRED)

enable_testing()

# One test program, test_<Name>, per file src/<Name>.t.cpp.
file(GLOB sources src/*.t.cpp)
foreach(source ${sources})
    get_filename_component(name ${source} NAME)
    string(REPLACE ".t.cpp" "" name ${name})

    add_executable(test_${name} ${source})
    target_link_libraries(test_${name} PRIVATE Catch2::Catch2 SMESH::SMESH)
    # What the package says about the width of the IDs, for test_Kernel.
    target_compile_definitions(test_${name} PRIVATE EXPECT_64BIT_IDS=$<BOOL:${SMESH_USE_64BIT_IDS}>)
    add_test(NAME ${name} COMMAND test_${name})
    set_tests_properties(${name} PROPERTIES TIMEOUT 300)
    if(WIN32)
        # Let the test find the SMESH DLLs. The DLLs of the dependencies of
        # SMESH must be on PATH.
        set_tests_properties(${name} PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:SMESH::SMESH>")
    endif()
endforeach()

# Without the patches of SMESH/src/DriverUNV these tests take memory until
# they are stopped.
set_tests_properties(DriverUNV PROPERTIES TIMEOUT 20)
