#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <filesystem>
#include <fstream>
#include <list>
#include <memory>
#include <string>
#include <vector>

#include <BRepPrimAPI_MakeBox.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Shape.hxx>

#include <Utils_SALOME_Exception.hxx>
#include <SMDS_EdgePosition.hxx>
#include <SMDS_MeshNode.hxx>
#include <SMESHDS_Group.hxx>
#include <SMESHDS_GroupBase.hxx>
#include <SMESHDS_Mesh.hxx>
#include <SMESHDS_SubMesh.hxx>
#include <SMESH_ControlsDef.hxx>
#include <SMESH_Group.hxx>
#include <SMESH_MeshEditor.hxx>
#include <SMESH_subMesh.hxx>
#include <StdMeshers_Propagation.hxx>

#include "HexaBox.hxx"
#include "Mesher.hxx"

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

// The first sub-shape of a type.
TopoDS_Shape firstSubShape(const TopoDS_Shape& shape, TopAbs_ShapeEnum type) {
    return TopExp_Explorer(shape, type).Current();
}

}

// --------------------------------------------------------------------------- //
// Hypotheses and sub-meshes
// --------------------------------------------------------------------------- //

TEST_CASE("The elements are stored with the shape they are on.", "[SMESH][SubMesh]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    SMESHDS_Mesh* meshDS = hexaBox.mesh->GetMeshDS();

    // With 4 segments on each edge: a node on each vertex, 3 nodes inside
    // each edge, 3 x 3 inside each face and 3 x 3 x 3 inside the box.
    const TopTools_IndexedMapOfShape vertices = subShapes(hexaBox.box, TopAbs_VERTEX);
    REQUIRE(vertices.Extent() == 8);
    for (int i = 1; i <= vertices.Extent(); ++i) {
        REQUIRE(meshDS->MeshElements(vertices(i))->NbNodes() == 1);
        REQUIRE(meshDS->MeshElements(vertices(i))->NbElements() == 0);
    }

    const TopTools_IndexedMapOfShape edges = subShapes(hexaBox.box, TopAbs_EDGE);
    REQUIRE(edges.Extent() == 12);
    for (int i = 1; i <= edges.Extent(); ++i) {
        REQUIRE(meshDS->MeshElements(edges(i))->NbNodes() == 3);
        REQUIRE(meshDS->MeshElements(edges(i))->NbElements() == 4);
    }

    const TopTools_IndexedMapOfShape faces = subShapes(hexaBox.box, TopAbs_FACE);
    REQUIRE(faces.Extent() == 6);
    for (int i = 1; i <= faces.Extent(); ++i) {
        REQUIRE(meshDS->MeshElements(faces(i))->NbNodes() == 9);
        REQUIRE(meshDS->MeshElements(faces(i))->NbElements() == 16);
    }

    REQUIRE(meshDS->MeshElements(hexaBox.box)->NbNodes() == 27);
    REQUIRE(meshDS->MeshElements(hexaBox.box)->NbElements() == 64);

    // A node knows its shape, and its parameter on an edge.
    const TopoDS_Shape edge = edges(1);
    SMDS_NodeIteratorPtr nodes = meshDS->MeshElements(edge)->GetNodes();
    REQUIRE(nodes->more());
    const SMDS_MeshNode* node = nodes->next();
    REQUIRE(node->GetShapeID() == meshDS->ShapeToIndex(edge));
    REQUIRE(node->GetPosition()->GetTypeOfPosition() == SMDS_TOP_EDGE);
    REQUIRE(meshDS->IndexToShape(node->GetShapeID()).IsSame(edge));

    // The sub-meshes are computed.
    SMESH_subMesh* subMesh = hexaBox.mesh->GetSubMesh(hexaBox.box);
    REQUIRE(subMesh->GetComputeState() == SMESH_subMesh::COMPUTE_OK);
    REQUIRE(subMesh->IsMeshComputed() == true);
    REQUIRE(hexaBox.mesh->GetSubMesh(edge)->IsMeshComputed() == true);
}

TEST_CASE("A hypothesis on a sub-shape takes precedence.", "[SMESH][Hypothesis]") {

    TopoDS_Solid box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();
    const TopoDS_Shape edge = firstSubShape(box, TopAbs_EDGE);

    std::unique_ptr<SMESH_Gen> gen(new SMESH_Gen());
    std::unique_ptr<SMESH_Mesh> mesh(gen->CreateMesh(true));

    StdMeshers_NumberOfSegments global(gen->GetANewId(), gen.get());
    global.SetNumberOfSegments(4);
    StdMeshers_NumberOfSegments local(gen->GetANewId(), gen.get());
    local.SetNumberOfSegments(7);
    StdMeshers_Regular_1D algo(gen->GetANewId(), gen.get());

    mesh->ShapeToMesh(box);
    REQUIRE(mesh->AddHypothesis(box, algo.GetID()) == SMESH_Hypothesis::HYP_OK);
    REQUIRE(mesh->AddHypothesis(box, global.GetID()) == SMESH_Hypothesis::HYP_OK);
    REQUIRE(mesh->AddHypothesis(edge, local.GetID()) == SMESH_Hypothesis::HYP_OK);

    REQUIRE(mesh->GetHypothesisList(box).size() == 2);
    REQUIRE(mesh->GetHypothesisList(edge).size() == 1);

    REQUIRE(gen->Compute(*mesh, box) == true);

    // 7 segments on the edge and 4 on each of the other 11.
    REQUIRE(mesh->GetSubMesh(edge)->GetSubMeshDS()->NbElements() == 7);
    REQUIRE(mesh->NbEdges() == 51);
    REQUIRE(mesh->NbFaces() == 0);
}

TEST_CASE("A new hypothesis discards the elements that depend on it.", "[SMESH][Hypothesis]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    SMESH_Gen* gen = hexaBox.gen.get();
    const TopoDS_Shape edge = firstSubShape(hexaBox.box, TopAbs_EDGE);

    // 7 segments on one edge, carried over to the edges opposite to it.
    StdMeshers_NumberOfSegments local(gen->GetANewId(), gen);
    local.SetNumberOfSegments(7);
    StdMeshers_Propagation propagation(gen->GetANewId(), gen);

    REQUIRE(hexaBox.mesh->AddHypothesis(edge, local.GetID()) == SMESH_Hypothesis::HYP_OK);
    REQUIRE(hexaBox.mesh->AddHypothesis(edge, propagation.GetID()) == SMESH_Hypothesis::HYP_OK);

    // The elements on the edge and on what is built on it are gone.
    REQUIRE(hexaBox.mesh->GetSubMesh(edge)->IsMeshComputed() == false);
    REQUIRE(hexaBox.mesh->NbHexas() == 0);

    REQUIRE(gen->Compute(*hexaBox.mesh, hexaBox.box) == true);

    // 4 x 4 x 7 hexahedra: the four parallel edges have 7 segments.
    REQUIRE(hexaBox.mesh->NbHexas() == 112);
    REQUIRE(hexaBox.mesh->NbEdges() == 4 * 7 + 8 * 4);
    REQUIRE(hexaBox.mesh->NbNodes() == 5 * 5 * 8);
}

TEST_CASE("A changed hypothesis discards the elements made with it.", "[SMESH][Hypothesis]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    hexaBox.segments->SetNumberOfSegments(2);
    REQUIRE(hexaBox.mesh->NbHexas() == 0);
    REQUIRE(hexaBox.mesh->NbNodes() == 0);

    REQUIRE(hexaBox.gen->Compute(*hexaBox.mesh, hexaBox.box) == true);
    REQUIRE(hexaBox.mesh->NbHexas() == 8);
    REQUIRE(hexaBox.mesh->NbNodes() == 27);
}

TEST_CASE("A removed hypothesis discards the elements made with it.", "[SMESH][Hypothesis]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    REQUIRE(hexaBox.mesh->GetHypothesisList(hexaBox.box).size() == 4);
    REQUIRE(hexaBox.mesh->RemoveHypothesis(hexaBox.box, hexaBox.algo3d->GetID()) == SMESH_Hypothesis::HYP_OK);
    REQUIRE(hexaBox.mesh->GetHypothesisList(hexaBox.box).size() == 3);

    // The faces stay, the volumes go.
    REQUIRE(hexaBox.mesh->NbHexas() == 0);
    REQUIRE(hexaBox.mesh->NbQuadrangles() == 96);

    // Without a 3D algorithm, computing makes no volumes.
    hexaBox.gen->Compute(*hexaBox.mesh, hexaBox.box);
    REQUIRE(hexaBox.mesh->NbHexas() == 0);
}

TEST_CASE("Hypotheses are checked when they are added.", "[SMESH][Hypothesis]") {

    TopoDS_Solid box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();
    TopoDS_Solid other = BRepPrimAPI_MakeBox(1.0, 1.0, 1.0).Solid();

    std::unique_ptr<SMESH_Gen> gen(new SMESH_Gen());
    std::unique_ptr<SMESH_Mesh> mesh(gen->CreateMesh(true));
    StdMeshers_Regular_1D algo(gen->GetANewId(), gen.get());
    mesh->ShapeToMesh(box);

    // An ID that no hypothesis has.
    REQUIRE_THROWS_AS(mesh->AddHypothesis(box, 12345), SALOME_Exception);

    // A shape that is not part of the shape of the mesh.
    REQUIRE(mesh->AddHypothesis(other, algo.GetID()) == SMESH_Hypothesis::HYP_BAD_SUBSHAPE);

    // The same hypothesis twice.
    REQUIRE(mesh->AddHypothesis(box, algo.GetID()) == SMESH_Hypothesis::HYP_OK);
    REQUIRE(mesh->AddHypothesis(box, algo.GetID()) == SMESH_Hypothesis::HYP_ALREADY_EXIST);
    REQUIRE(mesh->GetHypothesisList(box).size() == 1);
}

TEST_CASE("Computing fails when an algorithm is missing.", "[SMESH][Hypothesis]") {

    TopoDS_Solid box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();

    std::unique_ptr<SMESH_Gen> gen(new SMESH_Gen());
    std::unique_ptr<SMESH_Mesh> mesh(gen->CreateMesh(true));

    // Hexahedra need the faces to be meshed, and nothing meshes them.
    StdMeshers_Hexa_3D algo(gen->GetANewId(), gen.get());
    mesh->ShapeToMesh(box);
    mesh->AddHypothesis(box, algo.GetID());

    std::list<SMESH_Gen::TAlgoStateError> errors;
    REQUIRE(gen->GetAlgoState(*mesh, box, errors) == false);
    REQUIRE(errors.empty() == false);

    REQUIRE(gen->Compute(*mesh, box) == false);
    REQUIRE(mesh->NbVolumes() == 0);
    REQUIRE(mesh->GetSubMesh(box)->IsMeshComputed() == false);
}

TEST_CASE("Predict the size of a mesh without computing it.", "[SMESH][Evaluate]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    hexaBox.mesh->Clear();
    REQUIRE(hexaBox.mesh->NbNodes() == 0);

    MapShapeNbElems prediction;
    REQUIRE(hexaBox.gen->Evaluate(*hexaBox.mesh, hexaBox.box, prediction) == true);

    // The numbers of entities on each sub-shape add up to those of the mesh.
    std::vector<smIdType> total(SMDSEntity_Last, 0);
    for (const auto& entry : prediction)
        for (size_t i = 0; i < entry.second.size() && i < total.size(); ++i)
            total[i] += entry.second[i];
    REQUIRE(total[SMDSEntity_Node] == 125);
    REQUIRE(total[SMDSEntity_Edge] == 48);
    REQUIRE(total[SMDSEntity_Quadrangle] == 96);
    REQUIRE(total[SMDSEntity_Hexa] == 64);

    // Nothing was computed.
    REQUIRE(hexaBox.mesh->NbNodes() == 0);
}

TEST_CASE("Clear a mesh and compute it again.", "[SMESH]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    hexaBox.mesh->Clear();
    REQUIRE(hexaBox.mesh->NbNodes() == 0);
    REQUIRE(hexaBox.mesh->NbHexas() == 0);
    REQUIRE(hexaBox.mesh->GetSubMesh(hexaBox.box)->IsMeshComputed() == false);

    // The hypotheses stay.
    REQUIRE(hexaBox.mesh->GetHypothesisList(hexaBox.box).size() == 4);
    REQUIRE(hexaBox.gen->Compute(*hexaBox.mesh, hexaBox.box) == true);
    REQUIRE(hexaBox.mesh->NbNodes() == 125);
    REQUIRE(hexaBox.mesh->NbHexas() == 64);
}

TEST_CASE("Compute only up to a dimension.", "[SMESH]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    hexaBox.mesh->Clear();

    // The dimension limits the computation only when the IDs of the computed
    // shapes are asked for.
    TSetOfInt computed;
    REQUIRE(hexaBox.gen->Compute(*hexaBox.mesh, hexaBox.box, SMESH_Gen::COMPACT_MESH, ::MeshDim_2D, &computed) == true);
    REQUIRE(hexaBox.mesh->NbEdges() == 48);
    REQUIRE(hexaBox.mesh->NbQuadrangles() == 96);
    REQUIRE(hexaBox.mesh->NbVolumes() == 0);

    // The 8 vertices, 12 edges and 6 faces, and not the solid.
    REQUIRE(computed.size() == 26);
    REQUIRE(computed.count(hexaBox.mesh->GetMeshDS()->ShapeToIndex(hexaBox.box)) == 0);
}

// --------------------------------------------------------------------------- //
// Groups
// --------------------------------------------------------------------------- //

TEST_CASE("Group the elements of a face.", "[SMESH][Group]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    const TopoDS_Shape face = firstSubShape(hexaBox.box, TopAbs_FACE);

    SMESH_Group* group = hexaBox.mesh->AddGroup(SMDSAbs_Face, "face", -1, face);
    REQUIRE(group != nullptr);
    REQUIRE(group->GetGroupDS()->Extent() == 16);
    REQUIRE(group->GetGroupDS()->GetType() == SMDSAbs_Face);
    REQUIRE(std::string(group->GetName()) == "face");
}

TEST_CASE("Group elements one by one.", "[SMESH][Group]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    SMESHDS_Mesh* meshDS = hexaBox.mesh->GetMeshDS();

    SMESH_Group* group = hexaBox.mesh->AddGroup(SMDSAbs_Volume, "some volumes");
    SMESHDS_Group* groupDS = dynamic_cast<SMESHDS_Group*>(group->GetGroupDS());
    REQUIRE(groupDS != nullptr);
    REQUIRE(groupDS->IsEmpty() == true);

    std::vector<const SMDS_MeshElement*> volumes;
    for (SMDS_ElemIteratorPtr it = meshDS->elementsIterator(SMDSAbs_Volume); it->more();)
        volumes.push_back(it->next());
    REQUIRE(volumes.size() == 64);

    for (int i = 0; i < 10; ++i)
        REQUIRE(groupDS->Add(volumes[i]) == true);
    REQUIRE(groupDS->Extent() == 10);
    REQUIRE(groupDS->Contains(volumes[0]) == true);
    REQUIRE(groupDS->Contains(volumes[10]) == false);

    // An element is added once, and only if it has the type of the group.
    REQUIRE(groupDS->Add(volumes[0]) == false);
    REQUIRE(groupDS->Add(meshDS->elementsIterator(SMDSAbs_Face)->next()) == false);
    REQUIRE(groupDS->Extent() == 10);

    REQUIRE(groupDS->Remove(volumes[0]->GetID()) == true);
    REQUIRE(groupDS->Extent() == 9);

    // An element that is removed from the mesh leaves its groups.
    SMESH_MeshEditor editor(hexaBox.mesh.get());
    REQUIRE(editor.Remove({volumes[1]->GetID()}, false) == 1);
    REQUIRE(groupDS->Extent() == 8);
    REQUIRE(hexaBox.mesh->NbHexas() == 63);
}

TEST_CASE("Group the elements that a filter accepts.", "[SMESH][Group]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    // The faces on the border of the box are the ones with one volume.
    SMESH::Controls::PredicatePtr freeFaces(new SMESH::Controls::FreeFaces());
    SMESH_Group* group = hexaBox.mesh->AddGroup(SMDSAbs_Face, "border", -1, TopoDS_Shape(), freeFaces);
    REQUIRE(group != nullptr);
    REQUIRE(group->GetGroupDS()->Extent() == 96);

    // The group follows the mesh.
    SMESH_MeshEditor editor(hexaBox.mesh.get());
    const smIdType face = hexaBox.mesh->GetMeshDS()->elementsIterator(SMDSAbs_Face)->next()->GetID();
    REQUIRE(editor.Remove({face}, false) == 1);
    // The group looks at the mesh again once the mesh says it has changed.
    hexaBox.mesh->GetMeshDS()->Modified();
    REQUIRE(group->GetGroupDS()->Extent() == 95);
}

TEST_CASE("List and remove the groups of a mesh.", "[SMESH][Group]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    SMESH_Group* first = hexaBox.mesh->AddGroup(SMDSAbs_Node, "first");
    SMESH_Group* second = hexaBox.mesh->AddGroup(SMDSAbs_Edge, "second");
    REQUIRE(hexaBox.mesh->NbGroup() == 2);
    REQUIRE(first->GetID() != second->GetID());
    REQUIRE(hexaBox.mesh->GetGroup(second->GetID()) == second);
    REQUIRE(hexaBox.mesh->GetGroupIds().size() == 2);
    REQUIRE(hexaBox.mesh->GetMeshDS()->GetNbGroups() == 2);

    const int id = first->GetID();
    REQUIRE(hexaBox.mesh->RemoveGroup(id) == true);
    REQUIRE(hexaBox.mesh->NbGroup() == 1);
    REQUIRE(hexaBox.mesh->GetGroup(id) == nullptr);
    REQUIRE(hexaBox.mesh->RemoveGroup(id) == false);
}

// --------------------------------------------------------------------------- //
// Files
// --------------------------------------------------------------------------- //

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

TEST_CASE("Write and read a UNV file with a group.", "[SMESH][Driver][Group]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    hexaBox.mesh->AddGroup(SMDSAbs_Face, "inlet", -1, firstSubShape(hexaBox.box, TopAbs_FACE));

    TemporaryFile file("smesh_test_group.unv");
    hexaBox.mesh->ExportUNV(file.name().c_str());

    std::unique_ptr<SMESH_Mesh> mesh(hexaBox.gen->CreateMesh(true));
    mesh->UNVToMesh(file.name().c_str());

    REQUIRE(mesh->NbGroup() == 1);
    SMESH_Group* group = mesh->GetGroup(mesh->GetGroupIds().front());
    REQUIRE(group != nullptr);
    REQUIRE(std::string(group->GetName()) == "inlet");
    REQUIRE(group->GetGroupDS()->GetType() == SMDSAbs_Face);
    REQUIRE(group->GetGroupDS()->Extent() == 16);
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

    // The file starts with the number of nodes and the number of elements:
    // 48 edges, 96 quadrangles and 64 hexahedra.
    std::ifstream stream(file.path);
    int nodes = 0;
    int elements = 0;
    stream >> nodes >> elements;
    REQUIRE(nodes == 125);
    REQUIRE(elements == 208);
}

// MED is left out of the library. With patch/SMESH/src/SMESH/SMESH_Mesh.cxx.patch
// a MED file is refused, where the call would return without doing anything.
TEST_CASE("MED files are refused.", "[SMESH][Driver][patch]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    TemporaryFile file("smesh_test.med");
    REQUIRE_THROWS_AS(hexaBox.mesh->ExportMED(file.name().c_str()), SALOME_Exception);
    REQUIRE(std::filesystem::exists(file.path) == false);

    std::unique_ptr<SMESH_Mesh> mesh(hexaBox.gen->CreateMesh(true));
    REQUIRE_THROWS_AS(mesh->MEDToMesh(file.name().c_str(), "mesh"), SALOME_Exception);
}

TEST_CASE("A file is not read into a mesh that has a shape.", "[SMESH][Driver]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    TemporaryFile file("smesh_test_part.unv");
    hexaBox.mesh->ExportUNV(file.name().c_str());
    REQUIRE_THROWS_AS(hexaBox.mesh->UNVToMesh(file.name().c_str()), SALOME_Exception);
    REQUIRE(hexaBox.mesh->NbHexas() == 64);
}

// --------------------------------------------------------------------------- //
// Meshes without geometry
// --------------------------------------------------------------------------- //

TEST_CASE("Build a mesh that has no shape.", "[SMESH]") {

    std::unique_ptr<SMESH_Gen> gen(new SMESH_Gen());
    std::unique_ptr<SMESH_Mesh> mesh(gen->CreateMesh(true));
    mesh->ShapeToMesh(TopoDS_Shape());
    REQUIRE(mesh->HasShapeToMesh() == false);

    SMESHDS_Mesh* meshDS = mesh->GetMeshDS();
    const SMDS_MeshNode* n1 = meshDS->AddNode(0.0, 0.0, 0.0);
    const SMDS_MeshNode* n2 = meshDS->AddNode(1.0, 0.0, 0.0);
    const SMDS_MeshNode* n3 = meshDS->AddNode(1.0, 1.0, 0.0);
    const SMDS_MeshNode* n4 = meshDS->AddNode(0.0, 1.0, 0.0);
    meshDS->AddFace(n1, n2, n3, n4);
    meshDS->AddFace(n1, n2, n3);

    REQUIRE(mesh->NbNodes() == 4);
    REQUIRE(mesh->NbQuadrangles() == 1);
    REQUIRE(mesh->NbTriangles() == 1);
    REQUIRE(mesh->NbFaces() == 2);
}

// --------------------------------------------------------------------------- //
// Known behaviour
//
// Upstream behaviour that looks like a defect, and that this library leaves as
// it is. The other cases work around it. If one of these fails after an
// update, upstream has changed it: adapt the case and drop the workaround.
// --------------------------------------------------------------------------- //

TEST_CASE("The dimension to compute is ignored unless the computed shapes are asked for.", "[SMESH][known]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);
    hexaBox.mesh->Clear();

    REQUIRE(hexaBox.gen->Compute(*hexaBox.mesh, hexaBox.box, SMESH_Gen::COMPACT_MESH, ::MeshDim_2D) == true);
    REQUIRE(hexaBox.mesh->NbQuadrangles() == 96);
    REQUIRE(hexaBox.mesh->NbHexas() == 64);
}

TEST_CASE("A group on a filter is out of date until the mesh is marked as modified.", "[SMESH][Group][known]") {

    HexaBox hexaBox;
    REQUIRE(hexaBox.computed);

    SMESH::Controls::PredicatePtr freeFaces(new SMESH::Controls::FreeFaces());
    SMESH_Group* group = hexaBox.mesh->AddGroup(SMDSAbs_Face, "border", -1, TopoDS_Shape(), freeFaces);
    REQUIRE(group->GetGroupDS()->Extent() == 96);

    SMESH_MeshEditor editor(hexaBox.mesh.get());
    const smIdType face = hexaBox.mesh->GetMeshDS()->elementsIterator(SMDSAbs_Face)->next()->GetID();
    REQUIRE(editor.Remove({face}, false) == 1);
    REQUIRE(hexaBox.mesh->NbFaces() == 95);

    // The editor has removed the face, and the group still counts it.
    REQUIRE(group->GetGroupDS()->Extent() == 96);
    hexaBox.mesh->GetMeshDS()->Modified();
    REQUIRE(group->GetGroupDS()->Extent() == 95);
}

TEST_CASE("Computing succeeds and makes nothing when the algorithm was refused.", "[SMESH][Hypothesis][known]") {

    std::unique_ptr<SMESH_Gen> gen(new SMESH_Gen());
    std::unique_ptr<SMESH_Mesh> mesh(gen->CreateMesh(true));
    mesh->ShapeToMesh(TopoDS_Shape());

    // This algorithm needs geometry, and the mesh has none.
    StdMeshers_Regular_1D algo(gen->GetANewId(), gen.get());
    const TopoDS_Shape shape = mesh->GetShapeToMesh();
    REQUIRE(mesh->AddHypothesis(shape, algo.GetID()) == SMESH_Hypothesis::HYP_NEED_SHAPE);
    REQUIRE(mesh->GetHypothesisList(shape).empty() == true);

    REQUIRE(gen->Compute(*mesh, shape) == true);
    REQUIRE(mesh->NbNodes() == 0);
}
