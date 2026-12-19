#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <vector>

#include <vtkType.h>

#include <smIdType.hxx>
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
