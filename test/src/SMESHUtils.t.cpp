#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <gp_Ax1.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_XYZ.hxx>
#include <TopAbs_State.hxx>

#include <SMDS_Mesh.hxx>
#include <SMDS_MeshElement.hxx>
#include <SMDS_MeshNode.hxx>
#include <SMESHDS_Mesh.hxx>
#include <SMESH_File.hxx>
#include <SMESH_MeshAlgos.hxx>

#include "HexaBox.hxx"

namespace {

// A grid of 3 x 3 unit squares in the plane z = 0. node(i, j) is at (i, j, 0).
struct Grid {
    SMDS_Mesh mesh;
    std::vector<const SMDS_MeshNode*> nodes;
    std::vector<const SMDS_MeshElement*> faces;

    Grid() {
        for (int j = 0; j < 4; ++j)
            for (int i = 0; i < 4; ++i)
                nodes.push_back(mesh.AddNode(i, j, 0.0));
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i)
                faces.push_back(mesh.AddFace(node(i, j), node(i + 1, j), node(i + 1, j + 1), node(i, j + 1)));
    }

    const SMDS_MeshNode* node(int i, int j) const { return nodes[4 * j + i]; }
};

}

TEST_CASE("Find the node closest to a point.", "[SMESHUtils][Search]") {

    Grid grid;
    std::unique_ptr<SMESH_NodeSearcher> searcher(SMESH_MeshAlgos::GetNodeSearcher(grid.mesh));

    REQUIRE(searcher->FindClosestTo(gp_Pnt(2.1, 0.9, 0.3)) == grid.node(2, 1));
    REQUIRE(searcher->FindClosestTo(gp_Pnt(-5.0, -5.0, 0.0)) == grid.node(0, 0));

    // The nodes within a distance of a point.
    std::vector<const SMDS_MeshNode*> found;
    REQUIRE(searcher->FindNearPoint(gp_Pnt(1.0, 1.0, 0.0), 0.5, found) == 1);
    REQUIRE(found.front() == grid.node(1, 1));
    found.clear();
    REQUIRE(searcher->FindNearPoint(gp_Pnt(1.0, 1.0, 0.0), 1.1, found) == 5);
}

TEST_CASE("Find the elements at a point.", "[SMESHUtils][Search]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    SMESHDS_Mesh* mesh = hexaBox.mesh->GetMeshDS();
    std::unique_ptr<SMESH_ElementSearcher> searcher(SMESH_MeshAlgos::GetElementSearcher(*mesh));

    // The hexahedra are 2.5 wide. A point inside one, on the face between
    // two, on the edge between four and on the node between eight.
    std::vector<const SMDS_MeshElement*> found;
    REQUIRE(searcher->FindElementsByPoint(gp_Pnt(1.0, 1.0, 1.0), SMDSAbs_Volume, found) == 1);
    REQUIRE(SMESH_MeshAlgos::IsOut(found.front(), gp_Pnt(1.0, 1.0, 1.0), 1e-6) == false);
    REQUIRE(SMESH_MeshAlgos::IsOut(found.front(), gp_Pnt(3.0, 1.0, 1.0), 1e-6) == true);
    found.clear();
    REQUIRE(searcher->FindElementsByPoint(gp_Pnt(2.5, 1.0, 1.0), SMDSAbs_Volume, found) == 2);
    found.clear();
    REQUIRE(searcher->FindElementsByPoint(gp_Pnt(2.5, 2.5, 1.0), SMDSAbs_Volume, found) == 4);
    found.clear();
    REQUIRE(searcher->FindElementsByPoint(gp_Pnt(2.5, 2.5, 2.5), SMDSAbs_Volume, found) == 8);
    found.clear();
    REQUIRE(searcher->FindElementsByPoint(gp_Pnt(20.0, 1.0, 1.0), SMDSAbs_Volume, found) == 0);

    // The faces are on the sides of the box.
    found.clear();
    REQUIRE(searcher->FindElementsByPoint(gp_Pnt(1.0, 1.0, 0.0), SMDSAbs_Face, found) == 1);
    found.clear();
    REQUIRE(searcher->FindElementsByPoint(gp_Pnt(1.0, 1.0, 1.0), SMDSAbs_Face, found) == 0);
}

TEST_CASE("Tell whether a point is inside a closed surface.", "[SMESHUtils][Search]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    SMESHDS_Mesh* mesh = hexaBox.mesh->GetMeshDS();
    std::unique_ptr<SMESH_ElementSearcher> searcher(SMESH_MeshAlgos::GetElementSearcher(*mesh));

    REQUIRE(searcher->GetPointState(gp_Pnt(5.0, 5.0, 5.0)) == TopAbs_IN);
    REQUIRE(searcher->GetPointState(gp_Pnt(1.0, 9.0, 2.0)) == TopAbs_IN);
    REQUIRE(searcher->GetPointState(gp_Pnt(15.0, 5.0, 5.0)) == TopAbs_OUT);
    REQUIRE(searcher->GetPointState(gp_Pnt(5.0, 5.0, -1.0)) == TopAbs_OUT);
}

TEST_CASE("Find the face closest to a point.", "[SMESHUtils][Search]") {

    Grid grid;
    std::unique_ptr<SMESH_ElementSearcher> searcher(SMESH_MeshAlgos::GetElementSearcher(grid.mesh));

    // Above the square in the center, and beside the grid.
    REQUIRE(searcher->FindClosestTo(gp_Pnt(1.5, 1.5, 4.0), SMDSAbs_Face) == grid.faces[4]);
    REQUIRE(searcher->FindClosestTo(gp_Pnt(-2.0, 0.5, 0.0), SMDSAbs_Face) == grid.faces[0]);

    // The point of the surface below a point, and its face.
    const SMDS_MeshElement* face = nullptr;
    const gp_XYZ projection = searcher->Project(gp_Pnt(2.5, 0.5, 3.0), SMDSAbs_Face, &face);
    REQUIRE(projection.X() == Approx(2.5));
    REQUIRE(projection.Y() == Approx(0.5));
    REQUIRE(projection.Z() == Approx(0.0).margin(1e-9));
    REQUIRE(face == grid.faces[2]);

    // A line through the grid meets the square that it crosses.
    std::vector<const SMDS_MeshElement*> found;
    searcher->GetElementsNearLine(gp_Ax1(gp_Pnt(0.5, 2.5, -1.0), gp_Dir(0.0, 0.0, 1.0)), SMDSAbs_Face, found);
    REQUIRE(found.size() == 1);
    REQUIRE(found.front() == grid.faces[6]);
}

TEST_CASE("Measure the distance from a point to an element.", "[SMESHUtils]") {

    Grid grid;
    const SMDS_MeshElement* face = grid.faces[0];

    // Above the unit square, and beside it.
    gp_XYZ closest;
    REQUIRE(SMESH_MeshAlgos::GetDistance(face, gp_Pnt(0.5, 0.5, 2.0), &closest) == Approx(2.0));
    REQUIRE(closest.X() == Approx(0.5));
    REQUIRE(closest.Z() == Approx(0.0).margin(1e-9));
    REQUIRE(SMESH_MeshAlgos::GetDistance(face, gp_Pnt(-3.0, 0.5, 0.0)) == Approx(3.0));
    REQUIRE(SMESH_MeshAlgos::GetDistance(face, gp_Pnt(0.25, 0.75, 0.0)) == Approx(0.0).margin(1e-9));

    const SMDS_MeshElement* edge = grid.mesh.AddEdge(grid.node(0, 0), grid.node(1, 0));
    REQUIRE(SMESH_MeshAlgos::GetDistance(edge, gp_Pnt(0.5, -4.0, 0.0)) == Approx(4.0));
    REQUIRE(SMESH_MeshAlgos::GetDistance(edge, gp_Pnt(4.0, 0.0, 0.0)) == Approx(3.0));
}

TEST_CASE("Look at how faces are connected.", "[SMESHUtils]") {

    Grid grid;

    gp_XYZ normal;
    REQUIRE(SMESH_MeshAlgos::FaceNormal(grid.faces[0], normal));
    REQUIRE(normal.X() == Approx(0.0).margin(1e-12));
    REQUIRE(normal.Y() == Approx(0.0).margin(1e-12));
    REQUIRE(normal.Z() == Approx(1.0));

    // Squares that share a side, a corner and nothing.
    REQUIRE(SMESH_MeshAlgos::NbCommonNodes(grid.faces[0], grid.faces[1]) == 2);
    REQUIRE(SMESH_MeshAlgos::NbCommonNodes(grid.faces[0], grid.faces[4]) == 1);
    REQUIRE(SMESH_MeshAlgos::NbCommonNodes(grid.faces[0], grid.faces[8]) == 0);
    REQUIRE(SMESH_MeshAlgos::GetCommonNodes(grid.faces[0], grid.faces[4]) ==
            std::vector<const SMDS_MeshNode*>{grid.node(1, 1)});

    // The order of two nodes in a face.
    REQUIRE(SMESH_MeshAlgos::IsRightOrder(grid.faces[0], grid.node(0, 0), grid.node(1, 0)) == true);
    REQUIRE(SMESH_MeshAlgos::IsRightOrder(grid.faces[0], grid.node(1, 0), grid.node(0, 0)) == false);
}

TEST_CASE("Find the free borders of a surface.", "[SMESHUtils][FreeBorders]") {

    // The border of the grid is one closed line through its 12 outer nodes.
    Grid grid;
    SMESH_MeshAlgos::TFreeBorderVec borders;
    bool isManifold = false;
    SMESH_MeshAlgos::FindFreeBorders(grid.mesh, borders, false, &isManifold);
    REQUIRE(borders.size() == 1);
    REQUIRE(borders.front().size() >= 12);
    REQUIRE(isManifold == true);

    // The faces around a box have none.
    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    borders.clear();
    SMESH_MeshAlgos::FindFreeBorders(*hexaBox.mesh->GetMeshDS(), borders, false);
    REQUIRE(borders.empty() == true);
}

TEST_CASE("Write, read and remove a file.", "[SMESHUtils][File][patch]") {

    const std::filesystem::path path = std::filesystem::temp_directory_path() / "smesh_test_file.txt";
    std::filesystem::remove(path);

    SMESH_File missing(path.string());
    REQUIRE(missing.exists() == false);

    {
        SMESH_File writer(path.string(), false);
        REQUIRE(writer.openForWriting() == true);
        // Upstream reports a failure on Windows for a write that worked, and
        // crashes when it reads numbers from a file that starts with a digit.
        // patch/SMESH/src/SMESHUtils/SMESH_File.cxx.patch fixes both.
        const std::string text = "12 34 56\nsecond line\n";
        REQUIRE(writer.writeRaw(text.data(), text.size()) == true);
    }

    SMESH_File file(path.string());
    REQUIRE(file.exists() == true);
    REQUIRE(file.isDirectory() == false);
    REQUIRE(file.size() == 21);

    std::vector<int> numbers(3);
    REQUIRE(file.getInts(numbers) == true);
    REQUIRE(numbers == std::vector<int>{12, 34, 56});

    file.close();
    REQUIRE(file.remove() == true);
    REQUIRE(std::filesystem::exists(path) == false);
}
