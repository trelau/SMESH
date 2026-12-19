#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <filesystem>
#include <memory>
#include <string>

#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>

#include <SMESHDS_GroupBase.hxx>
#include <SMESH_Group.hxx>
#include <SMESH_MeshEditor.hxx>

#include "HexaBox.hxx"

namespace {

// A file in the temporary directory that is deleted at the end of the test.
struct TemporaryFile {
    std::filesystem::path path;

    explicit TemporaryFile(const std::string& name)
        : path(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove(path);
    }

    ~TemporaryFile() {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }

    std::string name() const { return path.string(); }
};

}

TEST_CASE("Write and read a UNV file.", "[SMESH][Driver]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    TemporaryFile file("smesh_test.unv");
    hexaBox.mesh->ExportUNV(file.name().c_str());
    REQUIRE(std::filesystem::file_size(file.path) > 0);

    std::unique_ptr<SMESH_Mesh> mesh(hexaBox.gen->CreateMesh(true));
    mesh->UNVToMesh(file.name().c_str());

    REQUIRE(mesh->NbNodes() == 125);
    REQUIRE(mesh->NbEdges() == 48);
    REQUIRE(mesh->NbQuadrangles() == 96);
    REQUIRE(mesh->NbHexas() == 64);
}

TEST_CASE("Write and read a GMF file.", "[SMESH][Driver]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    TemporaryFile file("smesh_test.mesh");
    hexaBox.mesh->ExportGMF(file.name().c_str(), hexaBox.mesh->GetMeshDS());
    REQUIRE(std::filesystem::file_size(file.path) > 0);

    std::unique_ptr<SMESH_Mesh> mesh(hexaBox.gen->CreateMesh(true));
    SMESH_ComputeErrorPtr error = mesh->GMFToMesh(file.name().c_str());
    REQUIRE((!error || error->IsOK()));

    REQUIRE(mesh->NbNodes() == 125);
    REQUIRE(mesh->NbEdges() == 48);
    REQUIRE(mesh->NbQuadrangles() == 96);
    REQUIRE(mesh->NbHexas() == 64);
}

TEST_CASE("Write and read an STL file.", "[SMESH][Driver]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    const bool isAscii = GENERATE(true, false);

    TemporaryFile file("smesh_test.stl");
    hexaBox.mesh->ExportSTL(file.name().c_str(), isAscii);
    REQUIRE(std::filesystem::file_size(file.path) > 0);

    std::unique_ptr<SMESH_Mesh> mesh(hexaBox.gen->CreateMesh(true));
    mesh->STLToMesh(file.name().c_str());

    // STL holds the boundary only, with each quadrangle cut into two triangles.
    REQUIRE(mesh->NbTriangles() == 192);
    REQUIRE(mesh->NbNodes() == 98);
    REQUIRE(mesh->NbVolumes() == 0);
}

TEST_CASE("Write a DAT file.", "[SMESH][Driver]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    TemporaryFile file("smesh_test.dat");
    hexaBox.mesh->ExportDAT(file.name().c_str());
    REQUIRE(std::filesystem::file_size(file.path) > 0);
}

TEST_CASE("Group the elements of a face.", "[SMESH][Group]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    TopExp_Explorer explorer(hexaBox.box, TopAbs_FACE);
    const TopoDS_Shape& face = explorer.Current();

    SMESH_Group* group = hexaBox.mesh->AddGroup(SMDSAbs_Face, "face", -1, face);
    REQUIRE(group != nullptr);
    REQUIRE(group->GetGroupDS()->Extent() == 16);
}

TEST_CASE("Convert a mesh to quadratic elements.", "[SMESH][MeshEditor]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    SMESH_MeshEditor editor(hexaBox.mesh.get());
    editor.ConvertToQuadratic(false, false);

    // One node is added in the middle of each of the 300 edges of the grid.
    REQUIRE(hexaBox.mesh->NbNodes() == 425);
    REQUIRE(hexaBox.mesh->NbHexas(ORDER_QUADRATIC) == 64);
    REQUIRE(hexaBox.mesh->NbQuadrangles(ORDER_QUADRATIC) == 96);
    REQUIRE(hexaBox.mesh->NbEdges(ORDER_QUADRATIC) == 48);
}
