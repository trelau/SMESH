#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Builder.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Wire.hxx>
#include <gp.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <SMESHDS_GroupBase.hxx>
#include <SMESH_Group.hxx>
#include <StdMeshers_Adaptive1D.hxx>
#include <StdMeshers_Arithmetic1D.hxx>
#include <StdMeshers_AutomaticLength.hxx>
#include <StdMeshers_CartesianParameters3D.hxx>
#include <StdMeshers_Cartesian_3D.hxx>
#include <StdMeshers_CompositeHexa_3D.hxx>
#include <StdMeshers_CompositeSegment_1D.hxx>
#include <StdMeshers_Deflection1D.hxx>
#include <StdMeshers_FixedPoints1D.hxx>
#include <StdMeshers_Geometric1D.hxx>
#include <StdMeshers_Hexa_3D.hxx>
#include <StdMeshers_ImportSource.hxx>
#include <StdMeshers_Import_1D2D.hxx>
#include <StdMeshers_LocalLength.hxx>
#include <StdMeshers_MaxLength.hxx>
#include <StdMeshers_NumberOfLayers.hxx>
#include <StdMeshers_NumberOfLayers2D.hxx>
#include <StdMeshers_NumberOfSegments.hxx>
#include <StdMeshers_PolygonPerFace_2D.hxx>
#include <StdMeshers_PolyhedronPerSolid_3D.hxx>
#include <StdMeshers_Prism_3D.hxx>
#include <StdMeshers_ProjectionSource2D.hxx>
#include <StdMeshers_Projection_1D2D.hxx>
#include <StdMeshers_Propagation.hxx>
#include <StdMeshers_QuadFromMedialAxis_1D2D.hxx>
#include <StdMeshers_QuadrangleParams.hxx>
#include <StdMeshers_Quadrangle_2D.hxx>
#include <StdMeshers_QuadraticMesh.hxx>
#include <StdMeshers_RadialPrism_3D.hxx>
#include <StdMeshers_RadialQuadrangle_1D2D.hxx>
#include <StdMeshers_Regular_1D.hxx>
#include <StdMeshers_StartEndLength.hxx>
#include <StdMeshers_ViscousLayers.hxx>
#include <StdMeshers_ViscousLayers2D.hxx>

#include "HexaBox.hxx"
#include "Mesher.hxx"

namespace {

const double pi = 3.14159265358979323846;

// An edge of length 10 along the X axis.
TopoDS_Edge straightEdge() {
    return BRepBuilderAPI_MakeEdge(gp_Pnt(0.0, 0.0, 0.0), gp_Pnt(10.0, 0.0, 0.0)).Edge();
}

// A circle in the plane z = 0 around the origin.
TopoDS_Edge circle(double radius) {
    return BRepBuilderAPI_MakeEdge(gp_Circ(gp::XOY(), radius)).Edge();
}

// A rectangle in the plane z = 0 with a corner at the origin.
TopoDS_Face rectangle(double dx, double dy, double z = 0.0) {
    return BRepBuilderAPI_MakeFace(gp_Pln(gp_Pnt(0.0, 0.0, z), gp::DZ()), 0.0, dx, 0.0, dy).Face();
}

// A disk in the plane z = 0 around the origin.
TopoDS_Face disk(double radius) {
    return BRepBuilderAPI_MakeFace(gp_Pln(), BRepBuilderAPI_MakeWire(circle(radius)).Wire()).Face();
}

// The area of a regular polygon with its corners on a circle.
double polygonArea(int corners, double radius) {
    return 0.5 * corners * radius * radius * std::sin(2.0 * pi / corners);
}

bool isPlane(const TopoDS_Shape& face) {
    return BRepAdaptor_Surface(TopoDS::Face(face)).GetType() == GeomAbs_Plane;
}

// How far the middle of a chord of a circle is from the circle.
double sagitta(double radius, double chord) {
    return radius - std::sqrt(radius * radius - 0.25 * chord * chord);
}

// The lengths of all segments, in no order.
std::vector<double> lengths(SMESH_Mesh& mesh) {
    SMESH::Controls::Length measure;
    measure.SetMesh(mesh.GetMeshDS());
    SMESH::Controls::NumericalFunctor& length = measure;
    std::vector<double> result;
    for (SMDS_ElemIteratorPtr it = mesh.GetMeshDS()->elementsIterator(SMDSAbs_Edge); it->more();)
        result.push_back(length.GetValue(it->next()->GetID()));
    return result;
}

}

// --------------------------------------------------------------------------- //
// 1D: the ways to divide an edge
// --------------------------------------------------------------------------- //

TEST_CASE("Divide an edge into a number of segments.", "[StdMeshers][1D]") {

    Mesher mesher(straightEdge());
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(5);
    REQUIRE(mesher.compute() == true);

    REQUIRE(mesher.mesh->NbNodes() == 6);
    const std::vector<double> segments = segmentLengths(*mesher.mesh);
    REQUIRE(segments.size() == 5);
    for (double segment : segments)
        REQUIRE(segment == Approx(2.0));
}

TEST_CASE("Divide an edge into segments that grow by a scale factor.", "[StdMeshers][1D]") {

    Mesher mesher(straightEdge());
    mesher.add<StdMeshers_Regular_1D>();
    StdMeshers_NumberOfSegments* hypothesis = mesher.add<StdMeshers_NumberOfSegments>();
    hypothesis->SetNumberOfSegments(5);
    hypothesis->SetDistrType(StdMeshers_NumberOfSegments::DT_Scale);
    hypothesis->SetScaleFactor(4.0);
    REQUIRE(mesher.compute() == true);

    // The last segment is 4 times as long as the first.
    const std::vector<double> segments = segmentLengths(*mesher.mesh);
    REQUIRE(segments.size() == 5);
    REQUIRE(segments.back() / segments.front() == Approx(4.0));
    for (size_t i = 1; i < segments.size(); ++i)
        REQUIRE(segments[i] / segments[i - 1] == Approx(segments[1] / segments[0]));
    REQUIRE(totalLength(*mesher.mesh) == Approx(10.0));
}

TEST_CASE("Divide an edge into segments of a length.", "[StdMeshers][1D]") {

    Mesher mesher(straightEdge());
    mesher.add<StdMeshers_Regular_1D>();
    StdMeshers_LocalLength* hypothesis = mesher.add<StdMeshers_LocalLength>();

    SECTION("The length fits") {
        hypothesis->SetLength(2.5);
        REQUIRE(mesher.compute() == true);
        const std::vector<double> segments = segmentLengths(*mesher.mesh);
        REQUIRE(segments.size() == 4);
        for (double segment : segments)
            REQUIRE(segment == Approx(2.5));
    }

    SECTION("The number of segments is rounded up") {
        hypothesis->SetLength(3.0);
        REQUIRE(mesher.compute() == true);
        const std::vector<double> segments = segmentLengths(*mesher.mesh);
        REQUIRE(segments.size() == 4);
        for (double segment : segments)
            REQUIRE(segment == Approx(2.5));
    }

    SECTION("The precision moves the point from which it is rounded up") {
        hypothesis->SetLength(3.0);
        hypothesis->SetPrecision(0.5);
        REQUIRE(mesher.compute() == true);
        const std::vector<double> segments = segmentLengths(*mesher.mesh);
        REQUIRE(segments.size() == 3);
        for (double segment : segments)
            REQUIRE(segment == Approx(10.0 / 3.0));
    }
}

TEST_CASE("Divide an edge into segments up to a length.", "[StdMeshers][1D]") {

    Mesher mesher(straightEdge());
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_MaxLength>()->SetLength(3.0);
    REQUIRE(mesher.compute() == true);

    const std::vector<double> segments = segmentLengths(*mesher.mesh);
    REQUIRE(segments.size() == 4);
    for (double segment : segments)
        REQUIRE(segment == Approx(2.5));
}

TEST_CASE("Divide an edge into segments that grow by a difference.", "[StdMeshers][1D]") {

    Mesher mesher(straightEdge());
    mesher.add<StdMeshers_Regular_1D>();
    StdMeshers_Arithmetic1D* hypothesis = mesher.add<StdMeshers_Arithmetic1D>();
    hypothesis->SetLength(1.0, true);
    hypothesis->SetLength(3.0, false);
    REQUIRE(mesher.compute() == true);

    // 1 + 1.5 + 2 + 2.5 + 3 = 10
    const std::vector<double> segments = segmentLengths(*mesher.mesh);
    REQUIRE(segments.size() == 5);
    for (size_t i = 0; i < segments.size(); ++i)
        REQUIRE(segments[i] == Approx(1.0 + 0.5 * i));
}

TEST_CASE("Divide an edge into segments from a start to an end length.", "[StdMeshers][1D]") {

    Mesher mesher(straightEdge());
    mesher.add<StdMeshers_Regular_1D>();
    StdMeshers_StartEndLength* hypothesis = mesher.add<StdMeshers_StartEndLength>();
    hypothesis->SetLength(1.0, true);
    hypothesis->SetLength(4.0, false);
    REQUIRE(mesher.compute() == true);

    // The segments grow from the start to the end of the edge.
    const std::vector<double> segments = segmentLengths(*mesher.mesh);
    REQUIRE(segments.size() >= 3);
    REQUIRE(segments.front() == Approx(1.0).epsilon(0.25));
    REQUIRE(segments.back() == Approx(4.0).epsilon(0.25));
    for (size_t i = 1; i < segments.size(); ++i)
        REQUIRE(segments[i] > segments[i - 1]);
    REQUIRE(totalLength(*mesher.mesh) == Approx(10.0));
}

TEST_CASE("Divide an edge into segments that grow by a ratio.", "[StdMeshers][1D]") {

    Mesher mesher(straightEdge());
    mesher.add<StdMeshers_Regular_1D>();
    StdMeshers_Geometric1D* hypothesis = mesher.add<StdMeshers_Geometric1D>();
    hypothesis->SetStartLength(1.0);
    hypothesis->SetCommonRatio(2.0);
    REQUIRE(mesher.compute() == true);

    // 1 + 2 + 4 = 7, and the rest of the edge is the last segment.
    const std::vector<double> segments = segmentLengths(*mesher.mesh);
    REQUIRE(segments.size() == 4);
    REQUIRE(segments[0] == Approx(1.0));
    REQUIRE(segments[1] == Approx(2.0));
    REQUIRE(segments[2] == Approx(4.0));
    REQUIRE(segments[3] == Approx(3.0));
}

TEST_CASE("Divide an edge at given points.", "[StdMeshers][1D]") {

    Mesher mesher(straightEdge());
    mesher.add<StdMeshers_Regular_1D>();
    StdMeshers_FixedPoints1D* hypothesis = mesher.add<StdMeshers_FixedPoints1D>();
    hypothesis->SetPoints({0.3});
    hypothesis->SetNbSegments({3, 2});
    REQUIRE(mesher.compute() == true);

    // A node at 0.3 of the length, 3 segments before it and 2 after it.
    const std::vector<double> segments = segmentLengths(*mesher.mesh);
    REQUIRE(segments.size() == 5);
    REQUIRE(segments[0] == Approx(1.0));
    REQUIRE(segments[1] == Approx(1.0));
    REQUIRE(segments[2] == Approx(1.0));
    REQUIRE(segments[3] == Approx(3.5));
    REQUIRE(segments[4] == Approx(3.5));
}

TEST_CASE("Divide a curve so that the segments stay close to it.", "[StdMeshers][1D]") {

    const double radius = 10.0;
    const double deflection = 0.1;

    Mesher mesher(circle(radius));
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_Deflection1D>()->SetDeflection(deflection);
    REQUIRE(mesher.compute() == true);

    // No segment is farther from the circle than the deflection, and there
    // are not many more segments than that needs: at least 23.
    const std::vector<double> segments = lengths(*mesher.mesh);
    REQUIRE(segments.size() >= 23);
    REQUIRE(segments.size() <= 46);
    for (double segment : segments)
        REQUIRE(sagitta(radius, segment) <= deflection * 1.01);
}

TEST_CASE("Divide an edge with an automatic length.", "[StdMeshers][1D]") {

    // The finer, the more segments. They are all equal.
    size_t previous = 0;
    for (double fineness : {0.0, 0.5, 1.0}) {
        Mesher mesher(straightEdge());
        mesher.add<StdMeshers_Regular_1D>();
        mesher.add<StdMeshers_AutomaticLength>()->SetFineness(fineness);
        REQUIRE(mesher.compute() == true);

        const std::vector<double> segments = segmentLengths(*mesher.mesh);
        REQUIRE(segments.size() > previous);
        for (double segment : segments)
            REQUIRE(segment == Approx(10.0 / segments.size()));
        previous = segments.size();
    }
}

TEST_CASE("Divide a curve between a smallest and a largest length.", "[StdMeshers][1D]") {

    const double radius = 10.0;

    Mesher mesher(circle(radius));
    mesher.add<StdMeshers_Regular_1D>();
    StdMeshers_Adaptive1D* hypothesis = mesher.add<StdMeshers_Adaptive1D>();
    hypothesis->SetMinSize(0.5);
    hypothesis->SetMaxSize(4.0);
    hypothesis->SetDeflection(0.1);
    REQUIRE(mesher.compute() == true);

    const std::vector<double> segments = lengths(*mesher.mesh);
    REQUIRE(segments.empty() == false);
    for (double segment : segments) {
        REQUIRE(segment <= 4.0 * 1.01);
        REQUIRE(sagitta(radius, segment) <= 0.1 * 1.01);
    }
}

TEST_CASE("Make quadratic segments.", "[StdMeshers][1D]") {

    Mesher mesher(straightEdge());
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(5);
    mesher.add<StdMeshers_QuadraticMesh>();
    REQUIRE(mesher.compute() == true);

    // A node in the middle of each segment.
    REQUIRE(mesher.mesh->NbEdges(ORDER_QUADRATIC) == 5);
    REQUIRE(mesher.mesh->NbEdges(ORDER_LINEAR) == 0);
    REQUIRE(mesher.mesh->NbNodes() == 11);
}

// With upstream's code, destroying a mesh that used the composite algorithm
// reads a listener that was already deleted, and crashes.
// patch/SMESH/src/SMESH/SMESH_subMesh.cxx.patch fixes it.
TEST_CASE("Divide edges that continue each other as one.", "[StdMeshers][1D][patch]") {

    // A rectangle whose lower side is made of two edges, of length 4 and 6.
    BRepBuilderAPI_MakePolygon polygon;
    for (const gp_Pnt& point : {gp_Pnt(0.0, 0.0, 0.0), gp_Pnt(4.0, 0.0, 0.0), gp_Pnt(10.0, 0.0, 0.0),
                                gp_Pnt(10.0, 4.0, 0.0), gp_Pnt(0.0, 4.0, 0.0)})
        polygon.Add(point);
    polygon.Close();
    Mesher mesher(BRepBuilderAPI_MakeFace(polygon.Wire()).Face());
    REQUIRE(subShapes(mesher.shape, TopAbs_EDGE).Extent() == 5);
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(5);

    SECTION("Each edge on its own") {
        mesher.add<StdMeshers_Regular_1D>();
        REQUIRE(mesher.compute() == true);
        REQUIRE(mesher.mesh->NbEdges() == 25);
    }

    SECTION("The two edges of the lower side as one") {
        mesher.add<StdMeshers_CompositeSegment_1D>();
        REQUIRE(mesher.compute() == true);
        REQUIRE(mesher.mesh->NbEdges() == 20);
        REQUIRE(totalLength(*mesher.mesh) == Approx(28.0));

        // The segments of the lower side are equal, so there is no node
        // where its two edges meet.
        for (SMDS_NodeIteratorPtr it = mesher.meshDS()->nodesIterator(); it->more();) {
            const SMDS_MeshNode* node = it->next();
            if (node->Y() < 1e-9)
                REQUIRE(std::fmod(node->X() + 1e-9, 2.0) < 1e-6);
        }
    }
}

TEST_CASE("Mesh an edge of a box.", "[StdMeshers][1D]") {

    TopoDS_Solid box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();
    const TopoDS_Shape edge = TopExp_Explorer(box, TopAbs_EDGE).Current();

    Mesher mesher(box);
    mesher.add<StdMeshers_Regular_1D>(edge);
    mesher.add<StdMeshers_LocalLength>(edge)->SetLength(0.1);
    REQUIRE(mesher.compute() == true);

    // 100 segments on the edge, and a node on each of the 6 other vertices.
    REQUIRE(mesher.mesh->NbEdges() == 100);
    REQUIRE(mesher.mesh->NbNodes() == 107);
}

// --------------------------------------------------------------------------- //
// 2D
// --------------------------------------------------------------------------- //

TEST_CASE("Mesh a rectangle with quadrangles.", "[StdMeshers][2D]") {

    Mesher mesher(rectangle(10.0, 4.0));
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
    mesher.add<StdMeshers_Quadrangle_2D>();

    SECTION("The same number of segments on all sides") {
        REQUIRE(mesher.compute() == true);
        REQUIRE(mesher.mesh->NbQuadrangles() == 16);
        REQUIRE(mesher.mesh->NbFaces() == 16);
        REQUIRE(mesher.mesh->NbNodes() == 25);
        REQUIRE(totalArea(*mesher.mesh) == Approx(40.0));
    }

    SECTION("Another number of segments on two opposite sides") {
        const TopoDS_Shape edge = subShapes(mesher.shape, TopAbs_EDGE)(1);
        mesher.add<StdMeshers_NumberOfSegments>(edge)->SetNumberOfSegments(6);
        mesher.add<StdMeshers_Propagation>(edge);
        REQUIRE(mesher.compute() == true);
        REQUIRE(mesher.mesh->NbQuadrangles() == 24);
        REQUIRE(mesher.mesh->NbFaces() == 24);
        REQUIRE(mesher.mesh->NbNodes() == 35);
        REQUIRE(totalArea(*mesher.mesh) == Approx(40.0));
    }
}

TEST_CASE("Mesh a rectangle whose opposite sides differ.", "[StdMeshers][2D]") {

    // 6 segments on one side and 4 on the three others.
    Mesher mesher(rectangle(10.0, 4.0));
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
    mesher.add<StdMeshers_Quadrangle_2D>();
    const TopoDS_Shape edge = subShapes(mesher.shape, TopAbs_EDGE)(1);
    mesher.add<StdMeshers_NumberOfSegments>(edge)->SetNumberOfSegments(6);

    SECTION("Triangles make up the difference") {
        REQUIRE(mesher.compute() == true);
        REQUIRE(mesher.mesh->NbTriangles() > 0);
        REQUIRE(mesher.mesh->NbQuadrangles() > 0);
        REQUIRE(totalArea(*mesher.mesh) == Approx(40.0));
    }

    SECTION("Only quadrangles") {
        const StdMeshers_QuadType type = GENERATE(QUAD_QUADRANGLE_PREF, QUAD_REDUCED);
        mesher.add<StdMeshers_QuadrangleParams>()->SetQuadType(type);
        REQUIRE(mesher.compute() == true);
        REQUIRE(mesher.mesh->NbTriangles() == 0);
        REQUIRE(mesher.mesh->NbQuadrangles() > 0);
        REQUIRE(totalArea(*mesher.mesh) == Approx(40.0));
    }

    // The sides keep their segments.
    REQUIRE(mesher.on(edge)->NbElements() == 6);
    REQUIRE(mesher.mesh->NbEdges() == 18);
}

TEST_CASE("Mesh a triangle with quadrangles.", "[StdMeshers][2D]") {

    const TopoDS_Wire wire = BRepBuilderAPI_MakePolygon(
        gp_Pnt(0.0, 0.0, 0.0), gp_Pnt(10.0, 0.0, 0.0), gp_Pnt(0.0, 10.0, 0.0), true).Wire();
    Mesher mesher(BRepBuilderAPI_MakeFace(wire).Face());
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
    mesher.add<StdMeshers_Quadrangle_2D>();

    // The vertex where the triangles are.
    const TopoDS_Shape vertex = subShapes(mesher.shape, TopAbs_VERTEX)(1);
    mesher.add<StdMeshers_QuadrangleParams>()->SetTriaVertex(mesher.meshDS()->ShapeToIndex(vertex));
    REQUIRE(mesher.compute() == true);

    // 4 triangles at the vertex and 3 rows of 4 quadrangles.
    REQUIRE(mesher.mesh->NbTriangles() == 4);
    REQUIRE(mesher.mesh->NbQuadrangles() == 12);
    REQUIRE(totalArea(*mesher.mesh) == Approx(50.0));
}

TEST_CASE("Mesh a disk with quadrangles around its center.", "[StdMeshers][2D]") {

    Mesher mesher(disk(5.0));
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(8);
    mesher.add<StdMeshers_RadialQuadrangle_1D2D>();
    mesher.add<StdMeshers_NumberOfLayers2D>()->SetNumberOfLayers(3);
    REQUIRE(mesher.compute() == true);

    // 8 triangles at the center and 2 rings of 8 quadrangles.
    REQUIRE(mesher.mesh->NbEdges() == 8);
    REQUIRE(mesher.mesh->NbTriangles() == 8);
    REQUIRE(mesher.mesh->NbQuadrangles() == 16);
    REQUIRE(mesher.mesh->NbNodes() == 25);
    REQUIRE(totalArea(*mesher.mesh) == Approx(polygonArea(8, 5.0)));
}

TEST_CASE("Mesh a ring with quadrangles.", "[StdMeshers][2D]") {

    BRepBuilderAPI_MakeFace face(gp_Pln(), BRepBuilderAPI_MakeWire(circle(10.0)).Wire());
    face.Add(TopoDS::Wire(BRepBuilderAPI_MakeWire(circle(5.0)).Wire().Reversed()));

    Mesher mesher(face.Face());
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(16);
    mesher.add<StdMeshers_QuadFromMedialAxis_1D2D>();
    mesher.add<StdMeshers_NumberOfLayers2D>()->SetNumberOfLayers(4);
    REQUIRE(mesher.compute() == true);

    // 4 rings of 16 quadrangles between the circles.
    REQUIRE(mesher.mesh->NbQuadrangles() == 64);
    REQUIRE(mesher.mesh->NbTriangles() == 0);
    REQUIRE(mesher.mesh->NbNodes() == 80);
    REQUIRE(totalArea(*mesher.mesh) == Approx(polygonArea(16, 10.0) - polygonArea(16, 5.0)).epsilon(1e-3));
}

// Shows what an algorithm for quadrangles holds of the last mesh it computed.
template <class Algorithm>
struct Kept : Algorithm {
    using Algorithm::Algorithm;
    bool anything() const { return !this->myQuadList.empty() || this->myProxyMesh.get() != nullptr; }
};

// Upstream's algorithms keep the quadrangles of the last face, which point
// into the mesh, so destroying the mesh before the algorithm writes to freed
// memory. The patches of StdMeshers_Quadrangle_2D.cxx,
// StdMeshers_RadialQuadrangle_1D2D.cxx and StdMeshers_QuadFromMedialAxis_1D2D.cxx
// release them when the computation ends.
TEST_CASE("An algorithm for quadrangles keeps nothing of the mesh it computed.", "[StdMeshers][2D][patch]") {

    SECTION("Quadrangles") {
        Mesher mesher(rectangle(10.0, 4.0));
        mesher.add<StdMeshers_Regular_1D>();
        mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
        auto* algo = mesher.add<Kept<StdMeshers_Quadrangle_2D>>();
        REQUIRE(mesher.compute() == true);
        REQUIRE(mesher.mesh->NbQuadrangles() == 16);
        REQUIRE(algo->anything() == false);
    }

    SECTION("Quadrangles around a center") {
        Mesher mesher(disk(5.0));
        mesher.add<StdMeshers_Regular_1D>();
        mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(8);
        auto* algo = mesher.add<Kept<StdMeshers_RadialQuadrangle_1D2D>>();
        mesher.add<StdMeshers_NumberOfLayers2D>()->SetNumberOfLayers(3);
        REQUIRE(mesher.compute() == true);
        REQUIRE(mesher.mesh->NbQuadrangles() == 16);
        REQUIRE(algo->anything() == false);
    }

    SECTION("Quadrangles along a medial axis") {
        BRepBuilderAPI_MakeFace face(gp_Pln(), BRepBuilderAPI_MakeWire(circle(10.0)).Wire());
        face.Add(TopoDS::Wire(BRepBuilderAPI_MakeWire(circle(5.0)).Wire().Reversed()));
        Mesher mesher(face.Face());
        mesher.add<StdMeshers_Regular_1D>();
        mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(16);
        auto* algo = mesher.add<Kept<StdMeshers_QuadFromMedialAxis_1D2D>>();
        mesher.add<StdMeshers_NumberOfLayers2D>()->SetNumberOfLayers(4);
        REQUIRE(mesher.compute() == true);
        REQUIRE(mesher.mesh->NbQuadrangles() == 64);
        REQUIRE(algo->anything() == false);
    }
}

TEST_CASE("Mesh a face with one polygon.", "[StdMeshers][2D]") {

    Mesher mesher(rectangle(10.0, 4.0));
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
    mesher.add<StdMeshers_PolygonPerFace_2D>();
    REQUIRE(mesher.compute() == true);

    REQUIRE(mesher.mesh->NbPolygons() == 1);
    REQUIRE(mesher.mesh->NbFaces() == 1);
    REQUIRE(mesher.mesh->NbNodes() == 16);
    REQUIRE(mesher.meshDS()->elementsIterator(SMDSAbs_Face)->next()->NbNodes() == 16);
    REQUIRE(totalArea(*mesher.mesh) == Approx(40.0));
}

TEST_CASE("Copy the mesh of a face to another face.", "[StdMeshers][2D][Projection]") {

    // Two equal rectangles, one above the other.
    const TopoDS_Face source = rectangle(10.0, 4.0);
    const TopoDS_Face target = rectangle(10.0, 4.0, 5.0);
    TopoDS_Compound both;
    BRep_Builder builder;
    builder.MakeCompound(both);
    builder.Add(both, source);
    builder.Add(both, target);

    // Only the source has hypotheses of its own.
    Mesher mesher(both);
    mesher.add<StdMeshers_Regular_1D>(source);
    mesher.add<StdMeshers_NumberOfSegments>(source)->SetNumberOfSegments(3);
    mesher.add<StdMeshers_Quadrangle_2D>(source);
    mesher.add<StdMeshers_Projection_1D2D>(target);
    mesher.add<StdMeshers_ProjectionSource2D>(target)->SetSourceFace(source);
    REQUIRE(mesher.compute() == true);

    REQUIRE(mesher.on(source)->NbElements() == 9);
    REQUIRE(mesher.on(target)->NbElements() == 9);
    REQUIRE(mesher.mesh->NbQuadrangles() == 18);
    REQUIRE(mesher.mesh->NbEdges() == 24);
    REQUIRE(mesher.mesh->NbNodes() == 32);
    REQUIRE(totalArea(*mesher.mesh) == Approx(80.0));
}

TEST_CASE("Take the mesh of a face from another mesh.", "[StdMeshers][2D][Import]") {

    Mesher source(rectangle(10.0, 4.0));
    source.add<StdMeshers_Regular_1D>();
    source.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
    source.add<StdMeshers_Quadrangle_2D>();
    REQUIRE(source.compute() == true);
    SMESH_Group* group = source.mesh->AddGroup(SMDSAbs_Face, "faces", -1, source.shape);
    REQUIRE(group->GetGroupDS()->Extent() == 16);

    // A mesh on an equal rectangle, in the same generator.
    const TopoDS_Face face = rectangle(10.0, 4.0);
    std::unique_ptr<SMESH_Mesh> target(source.gen->CreateMesh(true));
    target->ShapeToMesh(face);
    target->AddHypothesis(face, source.create<StdMeshers_Import_1D2D>()->GetID());
    StdMeshers_ImportSource2D* hypothesis = source.create<StdMeshers_ImportSource2D>();
    hypothesis->SetGroups({group});
    target->AddHypothesis(face, hypothesis->GetID());
    REQUIRE(source.gen->Compute(*target, face) == true);

    REQUIRE(target->NbQuadrangles() == 16);
    REQUIRE(target->NbNodes() == 25);
    REQUIRE(target->NbEdges() == 16);
    REQUIRE(totalArea(*target) == Approx(40.0));
}

TEST_CASE("Mesh a face with layers of quadrangles along its border.", "[StdMeshers][2D][ViscousLayers]") {

    Mesher mesher(rectangle(10.0, 10.0));
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(10);
    mesher.add<StdMeshers_Quadrangle_2D>();
    StdMeshers_ViscousLayers2D* layers = mesher.add<StdMeshers_ViscousLayers2D>();
    layers->SetTotalThickness(1.0);
    layers->SetNumberLayers(2);
    layers->SetStretchFactor(1.0);
    layers->SetBndShapes({}, true);
    REQUIRE(mesher.compute() == true);

    // The 10 x 10 quadrangles, and 2 layers of 10 along each side.
    REQUIRE(mesher.mesh->NbTriangles() == 0);
    REQUIRE(mesher.mesh->NbQuadrangles() == 180);
    REQUIRE(totalArea(*mesher.mesh) == Approx(100.0));
}

// --------------------------------------------------------------------------- //
// 3D
// --------------------------------------------------------------------------- //

TEST_CASE("Mesh a box with hexahedra.", "[StdMeshers][3D]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    // 4 segments on each edge of the box.
    REQUIRE(hexaBox.mesh->NbNodes() == 125);
    REQUIRE(hexaBox.mesh->NbEdges() == 48);
    REQUIRE(hexaBox.mesh->NbQuadrangles() == 96);
    REQUIRE(hexaBox.mesh->NbTriangles() == 0);
    REQUIRE(hexaBox.mesh->NbHexas() == 64);
    REQUIRE(hexaBox.mesh->NbVolumes() == 64);
    REQUIRE(totalVolume(*hexaBox.mesh) == Approx(1000.0));
    REQUIRE(totalArea(*hexaBox.mesh) == Approx(600.0));
    REQUIRE(totalLength(*hexaBox.mesh) == Approx(120.0));
}

TEST_CASE("Hexahedra need a solid with six sides.", "[StdMeshers][3D]") {

    Mesher mesher(BRepPrimAPI_MakeCylinder(5.0, 10.0).Solid());
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(8);
    mesher.add<StdMeshers_Quadrangle_2D>();
    mesher.add<StdMeshers_Hexa_3D>();

    REQUIRE(mesher.compute() == false);
    REQUIRE(mesher.mesh->NbVolumes() == 0);

    // The sub-meshes that failed say so: the two ends are not quadrangles.
    int failed = 0;
    const TopTools_IndexedMapOfShape faces = subShapes(mesher.shape, TopAbs_FACE);
    for (int i = 1; i <= faces.Extent(); ++i) {
        SMESH_ComputeErrorPtr error = mesher.mesh->GetSubMesh(faces(i))->GetComputeError();
        if (error && !error->IsOK()) {
            REQUIRE(isPlane(faces(i)));
            REQUIRE(mesher.mesh->GetSubMesh(faces(i))->GetComputeState() == SMESH_subMesh::FAILED_TO_COMPUTE);
            ++failed;
        }
    }
    REQUIRE(failed == 2);
    REQUIRE(mesher.mesh->GetSubMesh(mesher.shape)->IsMeshComputed() == false);
}

TEST_CASE("Mesh a box with layers of hexahedra along its faces.", "[StdMeshers][3D][ViscousLayers]") {

    Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
    mesher.add<StdMeshers_Quadrangle_2D>();
    mesher.add<StdMeshers_Hexa_3D>();
    StdMeshers_ViscousLayers* layers = mesher.add<StdMeshers_ViscousLayers>();
    layers->SetTotalThickness(1.0);
    layers->SetNumberLayers(2);
    layers->SetStretchFactor(1.0);
    layers->SetBndShapes({}, true);
    REQUIRE(mesher.compute() == true);

    // 2 layers over each of the 96 quadrangles, around 4 x 4 x 4 hexahedra.
    REQUIRE(mesher.mesh->NbHexas() == 256);
    REQUIRE(mesher.mesh->NbVolumes() == 256);
    REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0));
}

// OCCT 8 evaluates an adaptor through EvalD0(), which upstream's adaptors of
// the prism algorithm do not have, so the algorithm fails on OCCT 8.
// patch/SMESH/src/StdMeshers/StdMeshers_Prism_3D.hxx.patch adds it. This case
// and the next one pass on OCCT 7 without the patch.
TEST_CASE("Mesh a box with prisms.", "[StdMeshers][3D][Prism][patch]") {

    Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
    mesher.add<StdMeshers_Quadrangle_2D>();
    mesher.add<StdMeshers_Prism_3D>();
    REQUIRE(mesher.compute() == true);

    // The prisms over quadrangles are hexahedra.
    REQUIRE(mesher.mesh->NbHexas() == 64);
    REQUIRE(mesher.mesh->NbVolumes() == 64);
    REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0));
}

TEST_CASE("Mesh a cylinder with prisms.", "[StdMeshers][3D][Prism][patch]") {

    Mesher mesher(BRepPrimAPI_MakeCylinder(5.0, 10.0).Solid());
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(8);
    mesher.add<StdMeshers_Prism_3D>();

    // Quadrangles around the center on the two ends, and a grid on the side.
    const TopTools_IndexedMapOfShape faces = subShapes(mesher.shape, TopAbs_FACE);
    REQUIRE(faces.Extent() == 3);
    for (int i = 1; i <= faces.Extent(); ++i) {
        if (isPlane(faces(i))) {
            mesher.add<StdMeshers_RadialQuadrangle_1D2D>(faces(i));
            mesher.add<StdMeshers_NumberOfLayers2D>(faces(i))->SetNumberOfLayers(2);
        } else {
            mesher.add<StdMeshers_Quadrangle_2D>(faces(i));
        }
    }
    REQUIRE(mesher.compute() == true);

    // Each end has 8 triangles and 8 quadrangles, and there are 8 layers.
    REQUIRE(mesher.mesh->NbPrisms() == 64);
    REQUIRE(mesher.mesh->NbHexas() == 64);
    REQUIRE(mesher.mesh->NbVolumes() == 128);
    REQUIRE(totalVolume(*mesher.mesh) == Approx(10.0 * polygonArea(8, 5.0)));
}

TEST_CASE("Mesh a block whose sides are made of several faces.", "[StdMeshers][3D]") {

    // Two boxes side by side as one solid. Its long sides have two faces.
    const TopoDS_Solid left = BRepPrimAPI_MakeBox(gp_Pnt(0.0, 0.0, 0.0), gp_Pnt(10.0, 10.0, 10.0)).Solid();
    const TopoDS_Solid right = BRepPrimAPI_MakeBox(gp_Pnt(10.0, 0.0, 0.0), gp_Pnt(20.0, 10.0, 10.0)).Solid();
    const TopoDS_Shape block = BRepAlgoAPI_Fuse(left, right).Shape();
    REQUIRE(subShapes(block, TopAbs_SOLID).Extent() == 1);
    REQUIRE(subShapes(block, TopAbs_FACE).Extent() == 10);

    Mesher mesher(block);
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
    mesher.add<StdMeshers_Quadrangle_2D>();

    // The algorithm for hexahedra passes such a block on to the algorithm
    // for composite sides.
    SECTION("The algorithm for hexahedra") {
        mesher.add<StdMeshers_Hexa_3D>();
    }
    SECTION("The algorithm for composite sides") {
        mesher.add<StdMeshers_CompositeHexa_3D>();
    }
    REQUIRE(mesher.compute() == true);

    REQUIRE(mesher.mesh->NbHexas() == 128);
    REQUIRE(mesher.mesh->NbVolumes() == 128);
    REQUIRE(totalVolume(*mesher.mesh) == Approx(2000.0));
}

TEST_CASE("Fill a skin of quadrangles with hexahedra.", "[StdMeshers][3D]") {

    // The quadrangles around a box, 4 x 4 on each side, without geometry.
    Mesher mesher;
    SMESHDS_Mesh* meshDS = mesher.meshDS();
    std::map<std::array<int, 3>, const SMDS_MeshNode*> nodes;
    auto node = [&](int i, int j, int k) {
        const SMDS_MeshNode*& found = nodes[{i, j, k}];
        if (!found)
            found = meshDS->AddNode(2.5 * i, 2.5 * j, 2.5 * k);
        return found;
    };
    for (int side : {0, 4})
        for (int a = 0; a < 4; ++a)
            for (int b = 0; b < 4; ++b) {
                meshDS->AddFace(node(a, b, side), node(a + 1, b, side), node(a + 1, b + 1, side), node(a, b + 1, side));
                meshDS->AddFace(node(a, side, b), node(a + 1, side, b), node(a + 1, side, b + 1), node(a, side, b + 1));
                meshDS->AddFace(node(side, a, b), node(side, a + 1, b), node(side, a + 1, b + 1), node(side, a, b + 1));
            }
    REQUIRE(mesher.mesh->NbQuadrangles() == 96);
    REQUIRE(mesher.mesh->NbNodes() == 98);

    // Without geometry, the algorithm for hexahedra works from the skin.
    mesher.add<StdMeshers_Hexa_3D>();
    REQUIRE(mesher.compute() == true);

    REQUIRE(mesher.mesh->NbHexas() == 64);
    REQUIRE(mesher.mesh->NbNodes() == 125);
    REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0));
}

TEST_CASE("Mesh a solid with one polyhedron.", "[StdMeshers][3D]") {

    Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(2);
    mesher.add<StdMeshers_PolygonPerFace_2D>();
    mesher.add<StdMeshers_PolyhedronPerSolid_3D>();
    REQUIRE(mesher.compute() == true);

    REQUIRE(mesher.mesh->NbPolygons() == 6);
    REQUIRE(mesher.mesh->NbPolyhedrons() == 1);
    REQUIRE(mesher.mesh->NbVolumes() == 1);
    REQUIRE(mesher.mesh->NbNodes() == 20);
    REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0));
}

TEST_CASE("Mesh between an inner and an outer shell.", "[StdMeshers][3D][Prism]") {

    // A box with a box-shaped hollow.
    const TopoDS_Solid outer = BRepPrimAPI_MakeBox(gp_Pnt(0.0, 0.0, 0.0), gp_Pnt(10.0, 10.0, 10.0)).Solid();
    const TopoDS_Solid inner = BRepPrimAPI_MakeBox(gp_Pnt(3.0, 3.0, 3.0), gp_Pnt(7.0, 7.0, 7.0)).Solid();
    const TopoDS_Shape hollow = BRepAlgoAPI_Cut(outer, inner).Shape();
    REQUIRE(subShapes(hollow, TopAbs_SHELL).Extent() == 2);

    Mesher mesher(hollow);
    mesher.add<StdMeshers_Regular_1D>();
    mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
    mesher.add<StdMeshers_Quadrangle_2D>();
    mesher.add<StdMeshers_RadialPrism_3D>();
    mesher.add<StdMeshers_NumberOfLayers>()->SetNumberOfLayers(3);
    REQUIRE(mesher.compute() == true);

    // 3 layers over the 96 quadrangles of a shell.
    REQUIRE(mesher.mesh->NbHexas() == 288);
    REQUIRE(mesher.mesh->NbVolumes() == 288);
    REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0 - 64.0));
}

TEST_CASE("Mesh a box with the body-fitting algorithm.", "[StdMeshers][3D][Cartesian_3D]") {

    Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());

    // A grid with cells of 2.5 along each axis.
    StdMeshers_CartesianParameters3D* hypothesis = mesher.add<StdMeshers_CartesianParameters3D>();
    std::vector<std::string> spacing = {"2.5"};
    std::vector<double> points = {0.0, 1.0};
    for (int axis = 0; axis < 3; ++axis)
        hypothesis->SetGridSpacing(spacing, points, axis);
    hypothesis->SetSizeThreshold(4.0);
    mesher.add<StdMeshers_Cartesian_3D>();
    REQUIRE(mesher.compute() == true);

    // The box is filled by the cells of the grid.
    REQUIRE(mesher.mesh->NbHexas() == 64);
    REQUIRE(mesher.mesh->NbVolumes() == 64);
    REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0));
}

TEST_CASE("Mesh a cylinder with the body-fitting algorithm.", "[StdMeshers][3D][Cartesian_3D]") {

    Mesher mesher(BRepPrimAPI_MakeCylinder(5.0, 10.0).Solid());

    StdMeshers_CartesianParameters3D* hypothesis = mesher.add<StdMeshers_CartesianParameters3D>();
    std::vector<std::string> spacing = {"1"};
    std::vector<double> points = {0.0, 1.0};
    for (int axis = 0; axis < 3; ++axis)
        hypothesis->SetGridSpacing(spacing, points, axis);
    hypothesis->SetSizeThreshold(4.0);
    mesher.add<StdMeshers_Cartesian_3D>();
    REQUIRE(mesher.compute() == true);

    // The cells that the cylinder cuts are polyhedra. Together with the
    // hexahedra inside they fill the cylinder.
    REQUIRE(mesher.mesh->NbHexas() > 0);
    REQUIRE(mesher.mesh->NbVolumes() > mesher.mesh->NbHexas());
    REQUIRE(totalVolume(*mesher.mesh) == Approx(pi * 25.0 * 10.0).epsilon(0.02));
}
