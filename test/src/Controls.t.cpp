#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <cmath>
#include <vector>

#include <BRepPrimAPI_MakeBox.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Shape.hxx>

#include <SMDS_Mesh.hxx>
#include <SMDS_MeshElement.hxx>
#include <SMDS_MeshNode.hxx>
#include <SMESHDS_Mesh.hxx>
#include <SMESH_ControlsDef.hxx>

#include "HexaBox.hxx"

using namespace SMESH::Controls;

namespace {

// The value of a measure for an element. The call goes through the base class
// because the measures hide its GetValue for an element ID.
double value(NumericalFunctor& measure, const SMDS_MeshElement* element) {
    return measure.GetValue(element->GetID());
}

// The value of a measure for an element of a mesh.
template <class Measure>
double measure(SMDS_Mesh& mesh, const SMDS_MeshElement* element) {
    Measure functor;
    functor.SetMesh(&mesh);
    return value(functor, element);
}

// The number of elements of a mesh that a predicate accepts.
size_t count(const SMDS_Mesh& mesh, const PredicatePtr& predicate) {
    Filter::TIdSequence ids;
    Filter::GetElementsId(&mesh, predicate, ids);
    return ids.size();
}

// A grid of 3 x 3 unit squares in the plane z = 0. The nodes are in rows:
// node(i, j) is at (i, j, 0). The center square is faces[4].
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

TEST_CASE("Measure the elements of a unit cube.", "[Controls]") {

    SMDS_Mesh mesh;
    const SMDS_MeshNode* n1 = mesh.AddNode(0.0, 0.0, 0.0);
    const SMDS_MeshNode* n2 = mesh.AddNode(1.0, 0.0, 0.0);
    const SMDS_MeshNode* n3 = mesh.AddNode(1.0, 1.0, 0.0);
    const SMDS_MeshNode* n4 = mesh.AddNode(0.0, 1.0, 0.0);
    const SMDS_MeshNode* n5 = mesh.AddNode(0.0, 0.0, 1.0);
    const SMDS_MeshNode* n6 = mesh.AddNode(1.0, 0.0, 1.0);
    const SMDS_MeshNode* n7 = mesh.AddNode(1.0, 1.0, 1.0);
    const SMDS_MeshNode* n8 = mesh.AddNode(0.0, 1.0, 1.0);

    const SMDS_MeshElement* hexa = mesh.AddVolume(n1, n2, n3, n4, n5, n6, n7, n8);
    const SMDS_MeshElement* quad = mesh.AddFace(n1, n2, n3, n4);
    const SMDS_MeshElement* edge = mesh.AddEdge(n1, n2);

    // The sign of the volume depends on the orientation of the element.
    REQUIRE(std::abs(measure<Volume>(mesh, hexa)) == Approx(1.0));
    REQUIRE(measure<MaxElementLength3D>(mesh, hexa) == Approx(std::sqrt(3.0)));
    REQUIRE(measure<AspectRatio3D>(mesh, hexa) == Approx(1.0));

    REQUIRE(measure<Area>(mesh, quad) == Approx(1.0));
    REQUIRE(measure<AspectRatio>(mesh, quad) == Approx(1.0));
    REQUIRE(measure<MaxElementLength2D>(mesh, quad) == Approx(std::sqrt(2.0)));
    REQUIRE(measure<MinimumAngle>(mesh, quad) == Approx(90.0));
    REQUIRE(measure<Skew>(mesh, quad) == Approx(0.0).margin(1e-9));
    REQUIRE(measure<Taper>(mesh, quad) == Approx(0.0).margin(1e-9));
    REQUIRE(measure<Warping>(mesh, quad) == Approx(0.0).margin(1e-9));

    REQUIRE(measure<Length>(mesh, edge) == Approx(1.0));
}

TEST_CASE("Measure triangles.", "[Controls]") {

    SMDS_Mesh mesh;
    const SMDS_MeshNode* n1 = mesh.AddNode(0.0, 0.0, 0.0);
    const SMDS_MeshNode* n2 = mesh.AddNode(1.0, 0.0, 0.0);
    const SMDS_MeshNode* n3 = mesh.AddNode(0.0, 1.0, 0.0);
    const SMDS_MeshNode* n4 = mesh.AddNode(0.5, std::sqrt(3.0) / 2.0, 0.0);

    // Half of the unit square.
    const SMDS_MeshElement* right = mesh.AddFace(n1, n2, n3);
    REQUIRE(measure<Area>(mesh, right) == Approx(0.5));
    REQUIRE(measure<MinimumAngle>(mesh, right) == Approx(45.0));
    REQUIRE(measure<MaxElementLength2D>(mesh, right) == Approx(std::sqrt(2.0)));
    REQUIRE(measure<AspectRatio>(mesh, right) > 1.0);

    // With sides of 1.
    const SMDS_MeshElement* equilateral = mesh.AddFace(n1, n2, n4);
    REQUIRE(measure<Area>(mesh, equilateral) == Approx(std::sqrt(3.0) / 4.0));
    REQUIRE(measure<MinimumAngle>(mesh, equilateral) == Approx(60.0));
    REQUIRE(measure<AspectRatio>(mesh, equilateral) == Approx(1.0));
}

TEST_CASE("Measure distorted quadrangles.", "[Controls]") {

    SMDS_Mesh mesh;

    // A square pushed sideways by its own height: the lines between the
    // middles of opposite sides meet at 45 degrees.
    const SMDS_MeshElement* parallelogram = mesh.AddFace(
        mesh.AddNode(0.0, 0.0, 0.0), mesh.AddNode(1.0, 0.0, 0.0),
        mesh.AddNode(2.0, 1.0, 0.0), mesh.AddNode(1.0, 1.0, 0.0));
    REQUIRE(measure<Skew>(mesh, parallelogram) == Approx(45.0));
    REQUIRE(measure<Area>(mesh, parallelogram) == Approx(1.0));
    REQUIRE(measure<MinimumAngle>(mesh, parallelogram) == Approx(45.0));

    const SMDS_MeshElement* rectangle = mesh.AddFace(
        mesh.AddNode(0.0, 0.0, 0.0), mesh.AddNode(2.0, 0.0, 0.0),
        mesh.AddNode(2.0, 1.0, 0.0), mesh.AddNode(0.0, 1.0, 0.0));
    REQUIRE(measure<AspectRatio>(mesh, rectangle) > 1.0);
    REQUIRE(measure<MaxElementLength2D>(mesh, rectangle) == Approx(std::sqrt(5.0)));
    REQUIRE(measure<Skew>(mesh, rectangle) == Approx(0.0).margin(1e-9));
    REQUIRE(measure<Taper>(mesh, rectangle) == Approx(0.0).margin(1e-9));

    // The top side is shorter than the bottom side.
    const SMDS_MeshElement* trapezoid = mesh.AddFace(
        mesh.AddNode(0.0, 0.0, 0.0), mesh.AddNode(3.0, 0.0, 0.0),
        mesh.AddNode(2.0, 1.0, 0.0), mesh.AddNode(1.0, 1.0, 0.0));
    REQUIRE(measure<Taper>(mesh, trapezoid) > 0.0);
    REQUIRE(measure<Warping>(mesh, trapezoid) == Approx(0.0).margin(1e-9));

    // One corner is lifted out of the plane of the others.
    const SMDS_MeshElement* warped = mesh.AddFace(
        mesh.AddNode(0.0, 0.0, 0.0), mesh.AddNode(1.0, 0.0, 0.0),
        mesh.AddNode(1.0, 1.0, 0.5), mesh.AddNode(0.0, 1.0, 0.0));
    REQUIRE(measure<Warping>(mesh, warped) > 0.0);
}

TEST_CASE("Measure tetrahedra.", "[Controls]") {

    SMDS_Mesh mesh;

    // The corner of the unit cube.
    const SMDS_MeshElement* corner = mesh.AddVolume(
        mesh.AddNode(0.0, 0.0, 0.0), mesh.AddNode(1.0, 0.0, 0.0),
        mesh.AddNode(0.0, 1.0, 0.0), mesh.AddNode(0.0, 0.0, 1.0));
    REQUIRE(std::abs(measure<Volume>(mesh, corner)) == Approx(1.0 / 6.0));
    REQUIRE(measure<MaxElementLength3D>(mesh, corner) == Approx(std::sqrt(2.0)));
    REQUIRE(measure<AspectRatio3D>(mesh, corner) > 1.0);

    // With edges of 2 * sqrt(2).
    const SMDS_MeshElement* regular = mesh.AddVolume(
        mesh.AddNode(1.0, 1.0, 1.0), mesh.AddNode(1.0, -1.0, -1.0),
        mesh.AddNode(-1.0, 1.0, -1.0), mesh.AddNode(-1.0, -1.0, 1.0));
    REQUIRE(std::abs(measure<Volume>(mesh, regular)) == Approx(8.0 / 3.0));
    REQUIRE(measure<AspectRatio3D>(mesh, regular) == Approx(1.0));
}

TEST_CASE("Measure how elements are connected.", "[Controls]") {

    Grid grid;
    SMDS_Mesh& mesh = grid.mesh;

    // The four squares around an inner node, two around a node of the border
    // and one at a corner.
    NodeConnectivityNumber connectivity;
    connectivity.SetMesh(&mesh);
    REQUIRE(connectivity.GetValue(grid.node(1, 1)->GetID()) == 4);
    REQUIRE(connectivity.GetValue(grid.node(1, 0)->GetID()) == 2);
    REQUIRE(connectivity.GetValue(grid.node(0, 0)->GetID()) == 1);

    // The number of faces at an edge.
    const SMDS_MeshElement* inner = mesh.AddEdge(grid.node(1, 1), grid.node(2, 1));
    const SMDS_MeshElement* border = mesh.AddEdge(grid.node(0, 0), grid.node(1, 0));
    REQUIRE(measure<MultiConnection>(mesh, inner) == 2);
    REQUIRE(measure<MultiConnection>(mesh, border) == 1);

    const SMDS_MeshElement* ball = mesh.AddBall(grid.node(0, 0), 2.5);
    REQUIRE(measure<BallDiameter>(mesh, ball) == 2.5);
}

TEST_CASE("Find the free borders of a mesh.", "[Controls][Predicate]") {

    Grid grid;
    SMDS_Mesh& mesh = grid.mesh;

    // Every square but the one in the center has a side that no other face
    // shares.
    FreeEdges freeEdges;
    freeEdges.SetMesh(&mesh);
    for (size_t i = 0; i < grid.faces.size(); ++i)
        REQUIRE(freeEdges.IsSatisfy(grid.faces[i]->GetID()) == (i != 4));

    // An edge is a free border if it has one face.
    const SMDS_MeshElement* inner = mesh.AddEdge(grid.node(1, 1), grid.node(2, 1));
    const SMDS_MeshElement* border = mesh.AddEdge(grid.node(0, 0), grid.node(1, 0));
    FreeBorders freeBorders;
    freeBorders.SetMesh(&mesh);
    REQUIRE(freeBorders.IsSatisfy(border->GetID()) == true);
    REQUIRE(freeBorders.IsSatisfy(inner->GetID()) == false);

    // A node is free if no element uses it.
    const SMDS_MeshNode* alone = mesh.AddNode(10.0, 10.0, 10.0);
    FreeNodes freeNodes;
    freeNodes.SetMesh(&mesh);
    REQUIRE(freeNodes.IsSatisfy(alone->GetID()) == true);
    REQUIRE(freeNodes.IsSatisfy(grid.node(0, 0)->GetID()) == false);
}

TEST_CASE("Find the faces that are not between two volumes.", "[Controls][Predicate]") {

    // Two unit cubes side by side, and faces on three of their sides.
    SMDS_Mesh mesh;
    std::vector<const SMDS_MeshNode*> n;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 3; ++i)
                n.push_back(mesh.AddNode(i, j, k));
    auto node = [&](int i, int j, int k) { return n[6 * k + 3 * j + i]; };
    for (int i = 0; i < 2; ++i)
        mesh.AddVolume(node(i, 0, 0), node(i + 1, 0, 0), node(i + 1, 1, 0), node(i, 1, 0),
                       node(i, 0, 1), node(i + 1, 0, 1), node(i + 1, 1, 1), node(i, 1, 1));
    const SMDS_MeshElement* between = mesh.AddFace(node(1, 0, 0), node(1, 1, 0), node(1, 1, 1), node(1, 0, 1));
    const SMDS_MeshElement* left = mesh.AddFace(node(0, 0, 0), node(0, 1, 0), node(0, 1, 1), node(0, 0, 1));
    const SMDS_MeshElement* right = mesh.AddFace(node(2, 0, 0), node(2, 1, 0), node(2, 1, 1), node(2, 0, 1));

    FreeFaces freeFaces;
    freeFaces.SetMesh(&mesh);
    REQUIRE(freeFaces.IsSatisfy(between->GetID()) == false);
    REQUIRE(freeFaces.IsSatisfy(left->GetID()) == true);
    REQUIRE(freeFaces.IsSatisfy(right->GetID()) == true);
}

TEST_CASE("Select elements by type and ID.", "[Controls][Predicate]") {

    Grid grid;
    SMDS_Mesh& mesh = grid.mesh;
    mesh.AddFace(grid.node(0, 3), grid.node(1, 3), mesh.AddNode(0.5, 4.0, 0.0));
    mesh.AddFace(grid.node(1, 3), grid.node(2, 3), mesh.AddNode(1.5, 4.0, 0.0), mesh.AddNode(2.5, 5.0, 0.0),
                 mesh.AddNode(1.5, 3.0, 0.0), mesh.AddNode(2.0, 3.5, 0.0));

    ElemGeomTypePtr geometry(new ElemGeomType());
    geometry->SetType(SMDSAbs_Face);
    geometry->SetGeomType(SMDSGeom_QUADRANGLE);
    REQUIRE(count(mesh, geometry) == 9);
    geometry->SetGeomType(SMDSGeom_TRIANGLE);
    REQUIRE(count(mesh, geometry) == 2);

    ElemEntityTypePtr entity(new ElemEntityType());
    entity->SetType(SMDSAbs_Face);
    entity->SetElemEntityType(SMDSEntity_Quad_Triangle);
    REQUIRE(count(mesh, entity) == 1);

    LinearOrQuadraticPtr linear(new LinearOrQuadratic());
    linear->SetType(SMDSAbs_Face);
    REQUIRE(count(mesh, linear) == 10);

    // The faces have the IDs 1 to 11.
    RangeOfIdsPtr range(new RangeOfIds());
    range->SetType(SMDSAbs_Face);
    range->SetRangeStr("1-3,7");
    range->AddToRange(9);
    REQUIRE(count(mesh, range) == 5);
    REQUIRE(range->IsSatisfy(2) == true);
    REQUIRE(range->IsSatisfy(4) == false);
}

// Upstream behaviour that looks like a defect, and that this library leaves as
// it is. If this fails after an update, upstream has changed it.
TEST_CASE("Setting a range of IDs from text reports a failure.", "[Controls][known]") {

    // The faces have the IDs 1 to 9.
    Grid grid;
    RangeOfIdsPtr range(new RangeOfIds());
    range->SetType(SMDSAbs_Face);

    // The range is set all the same.
    REQUIRE(range->SetRangeStr("1-3,7") == false);
    REQUIRE(count(grid.mesh, range) == 4);
}

TEST_CASE("Select elements by a measure.", "[Controls][Predicate]") {

    Grid grid;
    SMDS_Mesh& mesh = grid.mesh;
    // A triangle of area 0.5 and a quadrangle of area 2.
    mesh.AddFace(grid.node(0, 3), grid.node(1, 3), mesh.AddNode(0.0, 4.0, 0.0));
    mesh.AddFace(grid.node(3, 0), mesh.AddNode(5.0, 0.0, 0.0), mesh.AddNode(5.0, 1.0, 0.0), grid.node(3, 1));

    NumericalFunctorPtr area(new Area());

    ComparatorPtr small(new LessThan());
    small->SetNumFunctor(area);
    small->SetMargin(0.75);
    REQUIRE(count(mesh, small) == 1);

    ComparatorPtr large(new MoreThan());
    large->SetNumFunctor(area);
    large->SetMargin(1.5);
    REQUIRE(count(mesh, large) == 1);

    EqualToPtr unit(new EqualTo());
    unit->SetNumFunctor(area);
    unit->SetMargin(1.0);
    unit->SetTolerance(1e-6);
    REQUIRE(count(mesh, unit) == 9);

    LogicalBinaryPtr either(new LogicalOR());
    either->SetPredicate1(small);
    either->SetPredicate2(large);
    REQUIRE(count(mesh, either) == 2);

    LogicalBinaryPtr both(new LogicalAND());
    both->SetPredicate1(small);
    both->SetPredicate2(large);
    REQUIRE(count(mesh, both) == 0);

    LogicalNOTPtr neither(new LogicalNOT());
    neither->SetPredicate(either);
    REQUIRE(count(mesh, neither) == 9);

    // A filter object gives the same elements.
    Filter filter;
    filter.SetPredicate(neither);
    Filter::TIdSequence ids;
    filter.GetElementsId(&mesh, ids);
    REQUIRE(ids.size() == 9);
}

TEST_CASE("Select faces by how they are connected.", "[Controls][Predicate]") {

    Grid grid;
    SMDS_Mesh& mesh = grid.mesh;

    // A wall standing on one side of the grid, and a square that touches
    // nothing.
    const SMDS_MeshElement* wall = mesh.AddFace(
        grid.node(0, 0), grid.node(1, 0), mesh.AddNode(1.0, 0.0, 1.0), mesh.AddNode(0.0, 0.0, 1.0));
    const SMDS_MeshElement* island = mesh.AddFace(
        mesh.AddNode(10.0, 0.0, 0.0), mesh.AddNode(11.0, 0.0, 0.0),
        mesh.AddNode(11.0, 1.0, 0.0), mesh.AddNode(10.0, 1.0, 0.0));

    // These predicates keep their result until the mesh says it has changed.
    mesh.Modified();

    // The faces in the plane of the center square, reached through its
    // neighbours.
    CoplanarFacesPtr coplanar(new CoplanarFaces());
    coplanar->SetFace(grid.faces[4]->GetID());
    coplanar->SetTolerance(1.0);
    REQUIRE(count(mesh, coplanar) == 9);
    REQUIRE(coplanar->IsSatisfy(wall->GetID()) == false);
    REQUIRE(coplanar->IsSatisfy(island->GetID()) == false);

    // The faces connected to a node, through any number of faces.
    ConnectedElementsPtr connected(new ConnectedElements());
    connected->SetType(SMDSAbs_Face);
    connected->SetNode(grid.node(3, 3)->GetID());
    REQUIRE(count(mesh, connected) == 10);
    REQUIRE(connected->IsSatisfy(wall->GetID()) == true);
    REQUIRE(connected->IsSatisfy(island->GetID()) == false);
}

TEST_CASE("Find nodes at the same place.", "[Controls][Predicate]") {

    Grid grid;
    SMDS_Mesh& mesh = grid.mesh;
    const SMDS_MeshNode* twin = mesh.AddNode(1.0, 1.0, 0.0);

    // The predicate keeps its result until the mesh says it has changed.
    mesh.Modified();

    CoincidentNodes coincident;
    coincident.SetTolerance(1e-7);
    coincident.SetMesh(&mesh);
    REQUIRE(coincident.IsSatisfy(twin->GetID()) == true);
    REQUIRE(coincident.IsSatisfy(grid.node(1, 1)->GetID()) == true);
    REQUIRE(coincident.IsSatisfy(grid.node(2, 2)->GetID()) == false);
}

TEST_CASE("Find volumes that are inside out.", "[Controls][Predicate]") {

    SMDS_Mesh mesh;
    std::vector<const SMDS_MeshNode*> n;
    for (int k = 0; k < 2; ++k) {
        n.push_back(mesh.AddNode(0.0, 0.0, k));
        n.push_back(mesh.AddNode(1.0, 0.0, k));
        n.push_back(mesh.AddNode(1.0, 1.0, k));
        n.push_back(mesh.AddNode(0.0, 1.0, k));
    }
    const SMDS_MeshElement* first = mesh.AddVolume(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7]);
    // The same cube with its bottom and top exchanged.
    const SMDS_MeshElement* second = mesh.AddVolume(n[4], n[5], n[6], n[7], n[0], n[1], n[2], n[3]);

    BadOrientedVolume inverted;
    inverted.SetMesh(&mesh);
    REQUIRE(inverted.IsSatisfy(first->GetID()) != inverted.IsSatisfy(second->GetID()));

    // The two orientations have volumes of opposite sign.
    REQUIRE(measure<Volume>(mesh, first) == Approx(-measure<Volume>(mesh, second)));
}

TEST_CASE("Select the elements on a part of the geometry.", "[Controls][Predicate]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    const SMESHDS_Mesh* mesh = hexaBox.mesh->GetMeshDS();

    const TopoDS_Shape face = TopExp_Explorer(hexaBox.box, TopAbs_FACE).Current();
    const TopoDS_Shape edge = TopExp_Explorer(hexaBox.box, TopAbs_EDGE).Current();

    // The elements that the mesher made on the shape.
    BelongToGeomPtr belong(new BelongToGeom());
    belong->SetMesh(mesh);
    belong->SetGeom(face);
    belong->SetType(SMDSAbs_Face);
    REQUIRE(count(*mesh, belong) == 16);

    belong->SetGeom(edge);
    belong->SetType(SMDSAbs_Edge);
    REQUIRE(count(*mesh, belong) == 4);

    // The elements with a node on the shape: the layer of hexahedra at the
    // face, and the four at the edge.
    LyingOnGeomPtr lying(new LyingOnGeom());
    lying->SetMesh(mesh);
    lying->SetGeom(face);
    lying->SetType(SMDSAbs_Volume);
    REQUIRE(count(*mesh, lying) == 16);

    lying->SetGeom(edge);
    REQUIRE(count(*mesh, lying) == 4);
}

TEST_CASE("Select the elements inside a shape.", "[Controls][Predicate]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    const SMESHDS_Mesh* mesh = hexaBox.mesh->GetMeshDS();

    // Half of the box. The hexahedra are 2.5 wide, so two of the four layers
    // are inside it.
    const TopoDS_Shape half = BRepPrimAPI_MakeBox(5.0, 10.0, 10.0).Shape();

    ElementsOnShapePtr inside(new ElementsOnShape());
    inside->SetTolerance(1e-6);
    inside->SetAllNodes(true);
    inside->SetShape(half, SMDSAbs_Volume);
    inside->SetMesh(mesh);
    REQUIRE(count(*mesh, inside) == 32);

    // 3 x 5 x 5 nodes.
    inside->SetShape(half, SMDSAbs_Node);
    inside->SetMesh(mesh);
    REQUIRE(count(*mesh, inside) == 75);
}
