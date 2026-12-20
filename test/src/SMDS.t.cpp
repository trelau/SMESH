#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <set>
#include <vector>

#include <vtkType.h>

#include <smIdType.hxx>
#include <SMDS_BallElement.hxx>
#include <SMDS_Mesh.hxx>
#include <SMDS_MeshElement.hxx>
#include <SMDS_MeshNode.hxx>
#include <SMDS_MeshVolume.hxx>

namespace {

// The eight corners of a unit cube: the bottom face, then the top face.
std::vector<const SMDS_MeshNode*> addCubeNodes(SMDS_Mesh& mesh) {
    std::vector<const SMDS_MeshNode*> nodes;
    nodes.push_back(mesh.AddNode(0.0, 0.0, 0.0));
    nodes.push_back(mesh.AddNode(1.0, 0.0, 0.0));
    nodes.push_back(mesh.AddNode(1.0, 1.0, 0.0));
    nodes.push_back(mesh.AddNode(0.0, 1.0, 0.0));
    nodes.push_back(mesh.AddNode(0.0, 0.0, 1.0));
    nodes.push_back(mesh.AddNode(1.0, 0.0, 1.0));
    nodes.push_back(mesh.AddNode(1.0, 1.0, 1.0));
    nodes.push_back(mesh.AddNode(0.0, 1.0, 1.0));
    return nodes;
}

// The given number of nodes, on a line. The tests that use them do not
// depend on the shape of the elements.
std::vector<const SMDS_MeshNode*> addNodes(SMDS_Mesh& mesh, int count) {
    std::vector<const SMDS_MeshNode*> nodes;
    for (int i = 0; i < count; ++i)
        nodes.push_back(mesh.AddNode(i, 0.0, 0.0));
    return nodes;
}

// The number of elements that an iterator returns.
template <class Iterator>
int count(Iterator iterator) {
    int number = 0;
    for (; iterator->more(); iterator->next())
        ++number;
    return number;
}

// What is expected of an element of each type.
void check(const SMDS_MeshElement* element, SMDSAbs_ElementType type, SMDSAbs_EntityType entity,
           SMDSAbs_GeometryType geometry, int nodes, int corners, bool quadratic) {
    REQUIRE(element != nullptr);
    CHECK(element->GetType() == type);
    CHECK(element->GetEntityType() == entity);
    CHECK(element->GetGeomType() == geometry);
    CHECK(element->NbNodes() == nodes);
    CHECK(element->NbCornerNodes() == corners);
    CHECK(element->IsQuadratic() == quadratic);
}

}

TEST_CASE("Mesh IDs have the size of VTK IDs.", "[SMDS]") {

    // The installed header must select the ID type the libraries were built
    // with, without any compile definition from the program.
    REQUIRE(sizeof(smIdType) == sizeof(vtkIdType));
}

TEST_CASE("Build a mesh by hand.", "[SMDS]") {

    SMDS_Mesh mesh;
    std::vector<const SMDS_MeshNode*> n = addCubeNodes(mesh);

    const SMDS_MeshElement* hexa = mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7]);
    const SMDS_MeshElement* quad = mesh.AddFace(n[0], n[1], n[2], n[3]);
    const SMDS_MeshElement* edge = mesh.AddEdge(n[0], n[1]);
    REQUIRE(hexa != nullptr);
    REQUIRE(quad != nullptr);
    REQUIRE(edge != nullptr);

    REQUIRE(mesh.NbNodes() == 8);
    REQUIRE(mesh.NbVolumes() == 1);
    REQUIRE(mesh.NbFaces() == 1);
    REQUIRE(mesh.NbEdges() == 1);
    REQUIRE(mesh.GetMeshInfo().NbHexas() == 1);

    REQUIRE(hexa->GetEntityType() == SMDSEntity_Hexa);
    REQUIRE(hexa->NbNodes() == 8);
    REQUIRE(hexa->NbFaces() == 6);

    const SMDS_MeshNode* node = mesh.FindNode(n[6]->GetID());
    REQUIRE(node == n[6]);
    REQUIRE(node->X() == 1.0);
    REQUIRE(node->Y() == 1.0);
    REQUIRE(node->Z() == 1.0);

    mesh.RemoveElement(quad);
    REQUIRE(mesh.NbFaces() == 0);
    REQUIRE(mesh.NbNodes() == 8);
}

TEST_CASE("Add a polyhedron.", "[SMDS]") {

    SMDS_Mesh mesh;
    std::vector<const SMDS_MeshNode*> n = addCubeNodes(mesh);

    // The nodes of each of the six faces, and the number of nodes per face.
    std::vector<const SMDS_MeshNode*> nodes = {
        n[0], n[3], n[2], n[1],
        n[4], n[5], n[6], n[7],
        n[0], n[1], n[5], n[4],
        n[1], n[2], n[6], n[5],
        n[2], n[3], n[7], n[6],
        n[3], n[0], n[4], n[7]};
    std::vector<int> quantities(6, 4);

    const SMDS_MeshElement* polyhedron = mesh.AddPolyhedralVolume(nodes, quantities);
    REQUIRE(polyhedron != nullptr);

    REQUIRE(mesh.NbVolumes() == 1);
    REQUIRE(mesh.GetMeshInfo().NbPolyhedrons() == 1);
    REQUIRE(polyhedron->GetEntityType() == SMDSEntity_Polyhedra);
    REQUIRE(polyhedron->IsPoly());
    REQUIRE(polyhedron->NbFaces() == 6);
    REQUIRE(polyhedron->NbNodes() == 24);
}

TEST_CASE("Add an element of every linear type.", "[SMDS]") {

    SMDS_Mesh mesh;
    std::vector<const SMDS_MeshNode*> n = addNodes(mesh, 12);

    check(mesh.Add0DElement(n[0]),
          SMDSAbs_0DElement, SMDSEntity_0D, SMDSGeom_POINT, 1, 1, false);
    check(mesh.AddBall(n[0], 2.5),
          SMDSAbs_Ball, SMDSEntity_Ball, SMDSGeom_BALL, 1, 1, false);
    check(mesh.AddEdge(n[0], n[1]),
          SMDSAbs_Edge, SMDSEntity_Edge, SMDSGeom_EDGE, 2, 2, false);
    check(mesh.AddFace(n[0], n[1], n[2]),
          SMDSAbs_Face, SMDSEntity_Triangle, SMDSGeom_TRIANGLE, 3, 3, false);
    check(mesh.AddFace(n[0], n[1], n[2], n[3]),
          SMDSAbs_Face, SMDSEntity_Quadrangle, SMDSGeom_QUADRANGLE, 4, 4, false);
    check(mesh.AddPolygonalFace({n[0], n[1], n[2], n[3], n[4]}),
          SMDSAbs_Face, SMDSEntity_Polygon, SMDSGeom_POLYGON, 5, 5, false);
    check(mesh.AddVolume(n[0], n[1], n[2], n[3]),
          SMDSAbs_Volume, SMDSEntity_Tetra, SMDSGeom_TETRA, 4, 4, false);
    check(mesh.AddVolume(n[0], n[1], n[2], n[3], n[4]),
          SMDSAbs_Volume, SMDSEntity_Pyramid, SMDSGeom_PYRAMID, 5, 5, false);
    check(mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5]),
          SMDSAbs_Volume, SMDSEntity_Penta, SMDSGeom_PENTA, 6, 6, false);
    check(mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7]),
          SMDSAbs_Volume, SMDSEntity_Hexa, SMDSGeom_HEXA, 8, 8, false);
    check(mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8], n[9], n[10], n[11]),
          SMDSAbs_Volume, SMDSEntity_Hexagonal_Prism, SMDSGeom_HEXAGONAL_PRISM, 12, 12, false);

    // The diameter belongs to the ball, not to its node.
    REQUIRE(mesh.FindBall(n[0])->GetDiameter() == 2.5);

    const SMDS_MeshInfo& info = mesh.GetMeshInfo();
    REQUIRE(info.Nb0DElements() == 1);
    REQUIRE(info.NbBalls() == 1);
    REQUIRE(info.NbEdges() == 1);
    REQUIRE(info.NbTriangles() == 1);
    REQUIRE(info.NbQuadrangles() == 1);
    REQUIRE(info.NbPolygons() == 1);
    REQUIRE(info.NbTetras() == 1);
    REQUIRE(info.NbPyramids() == 1);
    REQUIRE(info.NbPrisms() == 1);
    REQUIRE(info.NbHexas() == 1);
    REQUIRE(info.NbHexPrisms() == 1);
    REQUIRE(info.NbFaces() == 3);
    REQUIRE(info.NbVolumes() == 5);
    REQUIRE(info.NbElements(SMDSAbs_All) == 11);
}

TEST_CASE("Add an element of every quadratic type.", "[SMDS]") {

    SMDS_Mesh mesh;
    std::vector<const SMDS_MeshNode*> n = addNodes(mesh, 27);

    check(mesh.AddEdge(n[0], n[1], n[2]),
          SMDSAbs_Edge, SMDSEntity_Quad_Edge, SMDSGeom_EDGE, 3, 2, true);
    check(mesh.AddFace(n[0], n[1], n[2], n[3], n[4], n[5]),
          SMDSAbs_Face, SMDSEntity_Quad_Triangle, SMDSGeom_TRIANGLE, 6, 3, true);
    check(mesh.AddFace(n[0], n[1], n[2], n[3], n[4], n[5], n[6]),
          SMDSAbs_Face, SMDSEntity_BiQuad_Triangle, SMDSGeom_TRIANGLE, 7, 3, true);
    check(mesh.AddFace(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7]),
          SMDSAbs_Face, SMDSEntity_Quad_Quadrangle, SMDSGeom_QUADRANGLE, 8, 4, true);
    check(mesh.AddFace(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8]),
          SMDSAbs_Face, SMDSEntity_BiQuad_Quadrangle, SMDSGeom_QUADRANGLE, 9, 4, true);
    check(mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8], n[9]),
          SMDSAbs_Volume, SMDSEntity_Quad_Tetra, SMDSGeom_TETRA, 10, 4, true);
    check(mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8], n[9], n[10], n[11],
                         n[12]),
          SMDSAbs_Volume, SMDSEntity_Quad_Pyramid, SMDSGeom_PYRAMID, 13, 5, true);
    check(mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8], n[9], n[10], n[11],
                         n[12], n[13], n[14]),
          SMDSAbs_Volume, SMDSEntity_Quad_Penta, SMDSGeom_PENTA, 15, 6, true);
    check(mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8], n[9], n[10], n[11],
                         n[12], n[13], n[14], n[15], n[16], n[17]),
          SMDSAbs_Volume, SMDSEntity_BiQuad_Penta, SMDSGeom_PENTA, 18, 6, true);
    check(mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8], n[9], n[10], n[11],
                         n[12], n[13], n[14], n[15], n[16], n[17], n[18], n[19]),
          SMDSAbs_Volume, SMDSEntity_Quad_Hexa, SMDSGeom_HEXA, 20, 8, true);
    check(mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8], n[9], n[10], n[11],
                         n[12], n[13], n[14], n[15], n[16], n[17], n[18], n[19], n[20], n[21],
                         n[22], n[23], n[24], n[25], n[26]),
          SMDSAbs_Volume, SMDSEntity_TriQuad_Hexa, SMDSGeom_HEXA, 27, 8, true);

    const SMDS_MeshInfo& info = mesh.GetMeshInfo();
    REQUIRE(info.NbEdges(ORDER_QUADRATIC) == 1);
    REQUIRE(info.NbEdges(ORDER_LINEAR) == 0);
    REQUIRE(info.NbFaces(ORDER_QUADRATIC) == 4);
    REQUIRE(info.NbVolumes(ORDER_QUADRATIC) == 6);
    REQUIRE(info.NbBiQuadTriangles() == 1);
    REQUIRE(info.NbBiQuadQuadrangles() == 1);
    REQUIRE(info.NbTriQuadHexas() == 1);
}

TEST_CASE("Add nodes and elements with given IDs.", "[SMDS]") {

    SMDS_Mesh mesh;
    const SMDS_MeshNode* n10 = mesh.AddNodeWithID(0.0, 0.0, 0.0, 10);
    const SMDS_MeshNode* n20 = mesh.AddNodeWithID(1.0, 0.0, 0.0, 20);
    const SMDS_MeshNode* n30 = mesh.AddNodeWithID(0.0, 1.0, 0.0, 30);
    REQUIRE(n10->GetID() == 10);
    REQUIRE(mesh.MaxNodeID() == 30);
    REQUIRE(mesh.MinNodeID() == 10);

    // An ID that is taken is refused.
    REQUIRE(mesh.AddNodeWithID(5.0, 5.0, 5.0, 20) == nullptr);
    REQUIRE(mesh.NbNodes() == 3);

    const SMDS_MeshElement* face = mesh.AddFaceWithID(n10, n20, n30, 7);
    REQUIRE(face != nullptr);
    REQUIRE(face->GetID() == 7);
    REQUIRE(mesh.FindElement(7) == face);
    REQUIRE(mesh.FindElement(8) == nullptr);
    REQUIRE(mesh.FindNode(40) == nullptr);

    // A node added without an ID gets one that is free.
    const SMDS_MeshNode* node = mesh.AddNode(1.0, 1.0, 0.0);
    REQUIRE(node != nullptr);
    REQUIRE(node != n10);
    REQUIRE(node != n20);
    REQUIRE(node != n30);
    REQUIRE(mesh.FindNode(node->GetID()) == node);
    REQUIRE(mesh.NbNodes() == 4);

    const SMDS_MeshElement* edge = mesh.AddEdge(n10, n20);
    REQUIRE(edge->GetID() != 7);
    REQUIRE(mesh.FindElement(edge->GetID()) == edge);
}

TEST_CASE("Iterate over a mesh.", "[SMDS]") {

    SMDS_Mesh mesh;
    std::vector<const SMDS_MeshNode*> n = addCubeNodes(mesh);
    const SMDS_MeshElement* hexa = mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7]);
    const SMDS_MeshElement* bottom = mesh.AddFace(n[0], n[1], n[2], n[3]);
    const SMDS_MeshElement* top = mesh.AddFace(n[4], n[5], n[6], n[7]);
    mesh.AddEdge(n[0], n[1]);

    REQUIRE(count(mesh.nodesIterator()) == 8);
    REQUIRE(count(mesh.elementsIterator()) == 4);
    REQUIRE(count(mesh.elementsIterator(SMDSAbs_Face)) == 2);
    REQUIRE(count(mesh.elementsIterator(SMDSAbs_Volume)) == 1);
    REQUIRE(count(mesh.elementEntityIterator(SMDSEntity_Quadrangle)) == 2);
    REQUIRE(count(mesh.elementGeomIterator(SMDSGeom_HEXA)) == 1);

    // The nodes of an element, in its order.
    REQUIRE(count(top->nodesIterator()) == 4);
    REQUIRE(top->GetNode(0) == n[4]);
    REQUIRE(top->GetNodeIndex(n[6]) == 2);
    REQUIRE(top->GetNodeIndex(n[0]) == -1);

    // The elements around a node: n[0] is used by the volume, the bottom face
    // and the edge, n[6] by the volume and the top face.
    REQUIRE(n[0]->NbInverseElements() == 3);
    REQUIRE(n[0]->NbInverseElements(SMDSAbs_Face) == 1);
    REQUIRE(n[6]->NbInverseElements() == 2);
    std::set<const SMDS_MeshElement*> around;
    for (SMDS_ElemIteratorPtr it = n[6]->GetInverseElementIterator(); it->more();)
        around.insert(it->next());
    REQUIRE(around == std::set<const SMDS_MeshElement*>{hexa, top});

    // Find an element by its nodes.
    REQUIRE(mesh.FindFace(n[0], n[1], n[2], n[3]) == bottom);
    REQUIRE(mesh.FindFace(n[0], n[1], n[5], n[4]) == nullptr);
    REQUIRE(mesh.FindEdge(n[0], n[1]) != nullptr);
    REQUIRE(mesh.FindEdge(n[0], n[2]) == nullptr);
}

TEST_CASE("Remove a node that elements use.", "[SMDS]") {

    SMDS_Mesh mesh;
    std::vector<const SMDS_MeshNode*> n = addCubeNodes(mesh);
    mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7]);
    mesh.AddFace(n[0], n[1], n[2], n[3]);
    mesh.AddFace(n[4], n[5], n[6], n[7]);
    mesh.AddEdge(n[0], n[1]);

    // The elements of the node go with it: all but the top face.
    mesh.RemoveNode(n[0]);
    REQUIRE(mesh.NbNodes() == 7);
    REQUIRE(mesh.NbVolumes() == 0);
    REQUIRE(mesh.NbFaces() == 1);
    REQUIRE(mesh.NbEdges() == 0);

    // Removing an element with its nodes leaves the nodes that nothing uses.
    mesh.RemoveElement(mesh.FindFace(n[4], n[5], n[6], n[7]), true);
    REQUIRE(mesh.NbFaces() == 0);
    REQUIRE(mesh.NbNodes() == 3);

    mesh.Clear();
    REQUIRE(mesh.NbNodes() == 0);
    REQUIRE(mesh.GetMeshInfo().NbElements(SMDSAbs_All) == 0);
}

TEST_CASE("Remove the holes in the numbering.", "[SMDS]") {

    SMDS_Mesh mesh;
    std::vector<const SMDS_MeshNode*> n = addNodes(mesh, 6);
    const SMDS_MeshElement* first = mesh.AddEdge(n[0], n[1]);
    mesh.AddEdge(n[2], n[3]);
    mesh.AddEdge(n[4], n[5]);
    REQUIRE(mesh.HasNumerationHoles() == false);

    mesh.RemoveElement(first, true);
    REQUIRE(mesh.HasNumerationHoles() == true);
    REQUIRE(mesh.MaxNodeID() == 6);

    mesh.CompactMesh();
    REQUIRE(mesh.HasNumerationHoles() == false);
    REQUIRE(mesh.NbNodes() == 4);
    REQUIRE(mesh.MaxNodeID() == 4);
    REQUIRE(mesh.NbEdges() == 2);
    REQUIRE(mesh.MaxElementID() == 2);
}

TEST_CASE("Move a node and change the nodes of an element.", "[SMDS]") {

    SMDS_Mesh mesh;
    std::vector<const SMDS_MeshNode*> n = addNodes(mesh, 4);
    const SMDS_MeshElement* triangle = mesh.AddFace(n[0], n[1], n[2]);

    mesh.MoveNode(n[2], 0.0, 3.0, 4.0);
    REQUIRE(n[2]->X() == 0.0);
    REQUIRE(n[2]->Y() == 3.0);
    REQUIRE(n[2]->Z() == 4.0);

    // Replace the last node of the triangle. The elements around the nodes
    // follow.
    const SMDS_MeshNode* nodes[] = {n[0], n[1], n[3]};
    REQUIRE(mesh.ChangeElementNodes(triangle, nodes, 3));
    REQUIRE(triangle->GetNode(2) == n[3]);
    REQUIRE(n[3]->NbInverseElements() == 1);
    REQUIRE(n[2]->NbInverseElements() == 0);
}
