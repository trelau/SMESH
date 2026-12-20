#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <cmath>

#include <MeshVS_EntityType.hxx>
#include <MeshVS_HArray1OfSequenceOfInteger.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColStd_MapIteratorOfPackedMapOfInteger.hxx>

#include <SMDS_MeshElement.hxx>
#include <SMDS_MeshNode.hxx>
#include <SMESHDS_Mesh.hxx>

#include <SMESH_MeshVSLink.hxx>

#include "HexaBox.hxx"

TEST_CASE("Use a mesh as an OpenCASCADE MeshVS data source.", "[MeshVSLink]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    Handle(SMESH_MeshVSLink) link = new SMESH_MeshVSLink(hexaBox.mesh.get());

    REQUIRE(link->GetAllNodes().Extent() == 125);

    // 48 edges, 96 quadrangles and 64 hexahedra.
    REQUIRE(link->GetAllElements().Extent() == 208);

    const int node = link->GetAllNodes().GetMinimalMapped();
    MeshVS_EntityType type = MeshVS_ET_NONE;
    REQUIRE(link->GetGeomType(node, Standard_False, type));
    REQUIRE(type == MeshVS_ET_Node);
}

TEST_CASE("Read the elements of a mesh through the MeshVS data source.", "[MeshVSLink]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    SMESHDS_Mesh* meshDS = hexaBox.mesh->GetMeshDS();

    Handle(SMESH_MeshVSLink) link = new SMESH_MeshVSLink(hexaBox.mesh.get());

    // Each element has the type, the nodes and the coordinates of the mesh.
    int links = 0;
    int faces = 0;
    int volumes = 0;
    for (TColStd_MapIteratorOfPackedMapOfInteger it(link->GetAllElements()); it.More(); it.Next()) {
        const int id = it.Key();
        const SMDS_MeshElement* element = meshDS->FindElement(id);
        REQUIRE(element != nullptr);

        TColStd_Array1OfReal coordinates(1, 3 * 8);
        int numberOfNodes = 0;
        MeshVS_EntityType type = MeshVS_ET_NONE;
        REQUIRE(link->GetGeom(id, Standard_True, coordinates, numberOfNodes, type));
        REQUIRE(numberOfNodes == element->NbNodes());
        REQUIRE(coordinates(1) == element->GetNode(0)->X());
        REQUIRE(coordinates(2) == element->GetNode(0)->Y());
        REQUIRE(coordinates(3) == element->GetNode(0)->Z());

        TColStd_Array1OfInteger nodes(1, 8);
        REQUIRE(link->GetNodesByElement(id, nodes, numberOfNodes));
        REQUIRE(numberOfNodes == element->NbNodes());
        REQUIRE(nodes(1) == element->GetNode(0)->GetID());

        links += (type == MeshVS_ET_Link);
        faces += (type == MeshVS_ET_Face);
        volumes += (type == MeshVS_ET_Volume);

        if (type == MeshVS_ET_Volume) {
            // A hexahedron has 6 faces of 4 nodes.
            Handle(MeshVS_HArray1OfSequenceOfInteger) data;
            REQUIRE(link->Get3DGeom(id, numberOfNodes, data));
            REQUIRE(numberOfNodes == 8);
            REQUIRE(data->Length() == 6);
            REQUIRE(data->Value(data->Lower()).Length() == 4);
        }

        if (type == MeshVS_ET_Face) {
            // The faces are on the sides of the box, so a normal is along an axis.
            double nx = 0.0, ny = 0.0, nz = 0.0;
            REQUIRE(link->GetNormal(id, 8, nx, ny, nz));
            REQUIRE(std::abs(nx) + std::abs(ny) + std::abs(nz) == Approx(1.0));
        }
    }
    REQUIRE(links == 48);
    REQUIRE(faces == 96);
    REQUIRE(volumes == 64);

    // A node gives its coordinates.
    const SMDS_MeshNode* node = meshDS->nodesIterator()->next();
    TColStd_Array1OfReal coordinates(1, 3);
    int numberOfNodes = 0;
    MeshVS_EntityType type = MeshVS_ET_NONE;
    REQUIRE(link->GetGeom(node->GetID(), Standard_False, coordinates, numberOfNodes, type));
    REQUIRE(type == MeshVS_ET_Node);
    REQUIRE(numberOfNodes == 1);
    REQUIRE(coordinates(1) == node->X());
    REQUIRE(coordinates(2) == node->Y());
    REQUIRE(coordinates(3) == node->Z());

    // An ID that the mesh does not have.
    REQUIRE_FALSE(link->GetGeom(100000, Standard_True, coordinates, numberOfNodes, type));
    REQUIRE_FALSE(link->GetGeom(100000, Standard_False, coordinates, numberOfNodes, type));
}
