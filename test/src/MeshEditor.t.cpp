#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <cmath>
#include <list>
#include <memory>
#include <set>
#include <vector>

#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>
#include <gp_XYZ.hxx>
#include <TopoDS_Shape.hxx>

#include <SMDS_MeshElement.hxx>
#include <SMDS_MeshNode.hxx>
#include <SMESHDS_Mesh.hxx>
#include <SMESH_ControlsDef.hxx>
#include <SMESH_Gen.hxx>
#include <SMESH_Mesh.hxx>
#include <SMESH_MeshAlgos.hxx>
#include <SMESH_MeshEditor.hxx>
#include <SMESH_TypeDefs.hxx>

#include "HexaBox.hxx"
#include "Mesher.hxx"

namespace {

// A mesh without geometry: a grid of 3 x 3 unit squares in the plane z = 0.
// node(i, j) is at (i, j, 0).
struct Grid {
    std::unique_ptr<SMESH_Gen> gen;
    std::unique_ptr<SMESH_Mesh> mesh;
    SMESHDS_Mesh* meshDS;
    std::vector<const SMDS_MeshNode*> nodes;
    TIDSortedElemSet faces;

    Grid() {
        gen.reset(new SMESH_Gen());
        mesh.reset(gen->CreateMesh(true));
        mesh->ShapeToMesh(TopoDS_Shape());
        meshDS = mesh->GetMeshDS();
        for (int j = 0; j < 4; ++j)
            for (int i = 0; i < 4; ++i)
                nodes.push_back(meshDS->AddNode(i, j, 0.0));
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i)
                faces.insert(meshDS->AddFace(node(i, j), node(i + 1, j), node(i + 1, j + 1), node(i, j + 1)));
    }

    const SMDS_MeshNode* node(int i, int j) const { return nodes[4 * j + i]; }
};

}

TEST_CASE("Move a mesh.", "[MeshEditor][Transform]") {

    Grid grid;
    SMESH_MeshEditor editor(grid.mesh.get());

    gp_Trsf translation;
    translation.SetTranslation(gp_Vec(1.0, 2.0, 3.0));
    TIDSortedElemSet all;
    editor.Transform(all, translation, false, false);

    REQUIRE(grid.mesh->NbNodes() == 16);
    REQUIRE(grid.mesh->NbQuadrangles() == 9);
    REQUIRE(grid.node(0, 0)->X() == Approx(1.0));
    REQUIRE(grid.node(0, 0)->Y() == Approx(2.0));
    REQUIRE(grid.node(0, 0)->Z() == Approx(3.0));
    REQUIRE(grid.node(3, 3)->X() == Approx(4.0));
    REQUIRE(totalArea(*grid.mesh) == Approx(9.0));
}

TEST_CASE("Copy a mesh and merge the copy with it.", "[MeshEditor][Transform]") {

    Grid grid;
    SMESH_MeshEditor editor(grid.mesh.get());

    // A copy to the right of the grid. Its left side is on the right side of
    // the grid.
    gp_Trsf translation;
    translation.SetTranslation(gp_Vec(3.0, 0.0, 0.0));
    TIDSortedElemSet all;
    editor.Transform(all, translation, true, false);
    REQUIRE(grid.mesh->NbNodes() == 32);
    REQUIRE(grid.mesh->NbQuadrangles() == 18);

    // The four nodes of the common side are there twice.
    TIDSortedNodeSet everywhere;
    SMESH_MeshEditor::TListOfListOfNodes coincident;
    editor.FindCoincidentNodes(everywhere, 1e-6, coincident, false);
    REQUIRE(coincident.size() == 4);
    for (const std::list<const SMDS_MeshNode*>& nodes : coincident)
        REQUIRE(nodes.size() == 2);

    editor.MergeNodes(coincident);
    REQUIRE(grid.mesh->NbNodes() == 28);
    REQUIRE(grid.mesh->NbQuadrangles() == 18);
    REQUIRE(totalArea(*grid.mesh) == Approx(18.0));

    // The two halves are now one piece: no free border goes through it.
    SMESH_MeshAlgos::TFreeBorderVec borders;
    SMESH_MeshAlgos::FindFreeBorders(*grid.meshDS, borders, false);
    REQUIRE(borders.size() == 1);
}

TEST_CASE("Remove elements that are there twice.", "[MeshEditor]") {

    Grid grid;
    SMESH_MeshEditor editor(grid.mesh.get());

    // A copy on top of the grid.
    TIDSortedElemSet all;
    editor.Transform(all, gp_Trsf(), true, false);
    REQUIRE(grid.mesh->NbNodes() == 32);
    REQUIRE(grid.mesh->NbQuadrangles() == 18);

    TIDSortedNodeSet everywhere;
    SMESH_MeshEditor::TListOfListOfNodes coincident;
    editor.FindCoincidentNodes(everywhere, 1e-6, coincident, false);
    REQUIRE(coincident.size() == 16);
    editor.MergeNodes(coincident);
    REQUIRE(grid.mesh->NbNodes() == 16);

    // Merging the nodes leaves two faces on each square.
    REQUIRE(grid.mesh->NbQuadrangles() == 18);
    editor.MergeEqualElements();
    REQUIRE(grid.mesh->NbQuadrangles() == 9);
    REQUIRE(totalArea(*grid.mesh) == Approx(9.0));
}

TEST_CASE("Split quadrangles into triangles and unite them again.", "[MeshEditor]") {

    Grid grid;
    SMESH_MeshEditor editor(grid.mesh.get());

    REQUIRE(editor.QuadToTri(grid.faces, true) == true);
    REQUIRE(grid.mesh->NbQuadrangles() == 0);
    REQUIRE(grid.mesh->NbTriangles() == 18);
    REQUIRE(grid.mesh->NbNodes() == 16);
    REQUIRE(totalArea(*grid.mesh) == Approx(9.0));

    TIDSortedElemSet triangles;
    for (SMDS_ElemIteratorPtr it = grid.meshDS->elementsIterator(SMDSAbs_Face); it->more();)
        triangles.insert(it->next());
    SMESH::Controls::NumericalFunctorPtr criterion(new SMESH::Controls::AspectRatio());
    REQUIRE(editor.TriToQuad(triangles, criterion, 30.0) == true);

    // Every quadrangle takes the place of two triangles.
    REQUIRE(grid.mesh->NbQuadrangles() > 0);
    REQUIRE(grid.mesh->NbTriangles() + 2 * grid.mesh->NbQuadrangles() == 18);
    REQUIRE(totalArea(*grid.mesh) == Approx(9.0));
}

TEST_CASE("Split quadrangles into four triangles.", "[MeshEditor]") {

    Grid grid;
    SMESH_MeshEditor editor(grid.mesh.get());

    editor.QuadTo4Tri(grid.faces);

    // A node is added in the middle of each square.
    REQUIRE(grid.mesh->NbQuadrangles() == 0);
    REQUIRE(grid.mesh->NbTriangles() == 36);
    REQUIRE(grid.mesh->NbNodes() == 25);
    REQUIRE(totalArea(*grid.mesh) == Approx(9.0));
}

TEST_CASE("Extrude faces into volumes.", "[MeshEditor][Extrusion]") {

    Grid grid;
    SMESH_MeshEditor editor(grid.mesh.get());

    // Two steps of 0.5 upwards.
    TIDSortedElemSet elements[2];
    elements[0] = grid.faces;
    SMESH_MeshEditor::TTElemOfElemListMap newElements;
    editor.ExtrusionSweep(elements, gp_Vec(0.0, 0.0, 0.5), 2, newElements, 0);

    REQUIRE(grid.mesh->NbHexas() == 18);
    REQUIRE(grid.mesh->NbVolumes() == 18);
    REQUIRE(grid.mesh->NbNodes() == 48);
    REQUIRE(totalVolume(*grid.mesh) == Approx(9.0));

    // Each face gave two volumes.
    for (const SMDS_MeshElement* face : grid.faces)
        REQUIRE(newElements[face].size() == 2);
}

TEST_CASE("Convert a mesh to quadratic elements and back.", "[MeshEditor]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    SMESH_MeshEditor editor(hexaBox.mesh.get());
    editor.ConvertToQuadratic(false, false);

    // One node is added in the middle of each of the 300 edges of the grid.
    REQUIRE(hexaBox.mesh->NbNodes() == 425);
    REQUIRE(hexaBox.mesh->NbHexas(ORDER_QUADRATIC) == 64);
    REQUIRE(hexaBox.mesh->NbQuadrangles(ORDER_QUADRATIC) == 96);
    REQUIRE(hexaBox.mesh->NbEdges(ORDER_QUADRATIC) == 48);
    REQUIRE(hexaBox.mesh->NbHexas(ORDER_LINEAR) == 0);
    REQUIRE(totalVolume(*hexaBox.mesh) == Approx(1000.0));

    REQUIRE(editor.ConvertFromQuadratic() == true);
    REQUIRE(hexaBox.mesh->NbNodes() == 125);
    REQUIRE(hexaBox.mesh->NbHexas(ORDER_LINEAR) == 64);
    REQUIRE(hexaBox.mesh->NbQuadrangles(ORDER_LINEAR) == 96);
    REQUIRE(hexaBox.mesh->NbEdges(ORDER_LINEAR) == 48);
}

TEST_CASE("Convert a mesh to bi-quadratic elements.", "[MeshEditor]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    SMESH_MeshEditor editor(hexaBox.mesh.get());
    editor.ConvertToQuadratic(false, true);

    // A node on each of the 300 edges, in each of the 240 squares and in
    // each of the 64 cubes of the grid.
    REQUIRE(hexaBox.mesh->NbTriQuadraticHexas() == 64);
    REQUIRE(hexaBox.mesh->NbBiQuadQuadrangles() == 96);
    REQUIRE(hexaBox.mesh->NbNodes() == 125 + 300 + 240 + 64);
}

TEST_CASE("Reverse a face.", "[MeshEditor]") {

    Grid grid;
    SMESH_MeshEditor editor(grid.mesh.get());
    const SMDS_MeshElement* face = *grid.faces.begin();

    gp_XYZ before;
    REQUIRE(SMESH_MeshAlgos::FaceNormal(face, before));
    REQUIRE(before.Z() == Approx(1.0));

    REQUIRE(editor.Reorient(face) == true);

    gp_XYZ after;
    REQUIRE(SMESH_MeshAlgos::FaceNormal(face, after));
    REQUIRE(after.Z() == Approx(-1.0));
}

TEST_CASE("Remove elements and nodes.", "[MeshEditor]") {

    Grid grid;
    SMESH_MeshEditor editor(grid.mesh.get());

    // The square in a corner. Its nodes stay.
    const SMDS_MeshElement* corner = grid.meshDS->FindFace(
        grid.node(0, 0), grid.node(1, 0), grid.node(1, 1), grid.node(0, 1));
    REQUIRE(corner != nullptr);
    REQUIRE(editor.Remove({corner->GetID()}, false) == 1);
    REQUIRE(grid.mesh->NbQuadrangles() == 8);
    REQUIRE(grid.mesh->NbNodes() == 16);

    // The node that the removed square alone used.
    REQUIRE(editor.Remove({grid.node(0, 0)->GetID()}, true) == 1);
    REQUIRE(grid.mesh->NbNodes() == 15);

    // A node takes its elements with it: the four squares around it.
    REQUIRE(editor.Remove({grid.node(2, 2)->GetID()}, true) == 1);
    REQUIRE(grid.mesh->NbNodes() == 14);
    REQUIRE(grid.mesh->NbQuadrangles() == 4);
}

TEST_CASE("Make the faces on the border of volumes.", "[MeshEditor][Boundary]") {

    // The hexahedra of the box, without its faces and edges.
    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    SMESH_MeshEditor editor(hexaBox.mesh.get());
    std::list<smIdType> ids;
    for (SMDS_ElemIteratorPtr it = hexaBox.mesh->GetMeshDS()->elementsIterator(SMDSAbs_Face); it->more();)
        ids.push_back(it->next()->GetID());
    for (SMDS_ElemIteratorPtr it = hexaBox.mesh->GetMeshDS()->elementsIterator(SMDSAbs_Edge); it->more();)
        ids.push_back(it->next()->GetID());
    REQUIRE(editor.Remove(ids, false) == 144);
    REQUIRE(hexaBox.mesh->NbFaces() == 0);
    REQUIRE(hexaBox.mesh->NbHexas() == 64);

    // 16 faces on each side of the box.
    TIDSortedElemSet all;
    REQUIRE(editor.MakeBoundaryMesh(all, SMESH_MeshEditor::BND_2DFROM3D) == 96);
    REQUIRE(hexaBox.mesh->NbQuadrangles() == 96);
    REQUIRE(totalArea(*hexaBox.mesh) == Approx(600.0));
}

TEST_CASE("Make the edges on the border of faces.", "[MeshEditor][Boundary]") {

    Grid grid;
    SMESH_MeshEditor editor(grid.mesh.get());

    // 3 edges on each side of the grid.
    TIDSortedElemSet all;
    REQUIRE(editor.MakeBoundaryMesh(all, SMESH_MeshEditor::BND_1DFROM2D) == 12);
    REQUIRE(grid.mesh->NbEdges() == 12);

    REQUIRE(totalLength(*grid.mesh) == Approx(12.0));
}

TEST_CASE("Smooth a mesh.", "[MeshEditor][Smooth]") {

    Grid grid;
    SMESH_MeshEditor editor(grid.mesh.get());

    // Push a node of the inside away from its place.
    grid.meshDS->MoveNode(grid.node(1, 1), 1.4, 1.3, 0.0);

    // The nodes of the border stay. The others go to the middle of their
    // neighbours, which for this grid is where they were.
    std::set<const SMDS_MeshNode*> fixed;
    editor.Smooth(grid.faces, fixed, SMESH_MeshEditor::LAPLACIAN, 50);

    REQUIRE(grid.node(1, 1)->X() == Approx(1.0).margin(1e-3));
    REQUIRE(grid.node(1, 1)->Y() == Approx(1.0).margin(1e-3));
    REQUIRE(grid.node(0, 0)->X() == Approx(0.0).margin(1e-12));
    REQUIRE(grid.node(3, 0)->X() == Approx(3.0));
    REQUIRE(totalArea(*grid.mesh) == Approx(9.0));
}
