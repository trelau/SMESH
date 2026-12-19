#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <cmath>

#include <SMDS_Mesh.hxx>
#include <SMDS_MeshElement.hxx>
#include <SMDS_MeshNode.hxx>
#include <SMESH_ControlsDef.hxx>

namespace {

// The value of a measure for an element. The call goes through the base class
// because the measures hide its GetValue for an element ID.
double value(SMESH::Controls::NumericalFunctor& measure, const SMDS_MeshElement* element) {
    return measure.GetValue(element->GetID());
}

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

    SECTION("Volume") {
        SMESH::Controls::Volume volume;
        volume.SetMesh(&mesh);
        // The sign depends on the orientation of the element.
        REQUIRE(std::abs(value(volume, hexa)) == Approx(1.0));
    }

    SECTION("Area") {
        SMESH::Controls::Area area;
        area.SetMesh(&mesh);
        REQUIRE(value(area, quad) == Approx(1.0));
    }

    SECTION("Length") {
        SMESH::Controls::Length length;
        length.SetMesh(&mesh);
        REQUIRE(value(length, edge) == Approx(1.0));
    }

    SECTION("Aspect ratio") {
        SMESH::Controls::AspectRatio aspectRatio;
        aspectRatio.SetMesh(&mesh);
        REQUIRE(value(aspectRatio, quad) == Approx(1.0));
    }
}
