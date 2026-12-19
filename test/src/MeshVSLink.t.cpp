#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <MeshVS_EntityType.hxx>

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
