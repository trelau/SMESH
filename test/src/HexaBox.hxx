// A 10 x 10 x 10 box meshed with 4 x 4 x 4 hexahedra by the StdMeshers
// algorithms, shared by several tests.
//
// The mesh has 125 nodes, 48 edges, 96 quadrangles and 64 hexahedra.

#ifndef HEXABOX_HXX
#define HEXABOX_HXX

#include <memory>

#include <BRepPrimAPI_MakeBox.hxx>
#include <TopoDS_Solid.hxx>

#include <SMESH_Gen.hxx>
#include <SMESH_Mesh.hxx>
#include <StdMeshers_Hexa_3D.hxx>
#include <StdMeshers_NumberOfSegments.hxx>
#include <StdMeshers_Quadrangle_2D.hxx>
#include <StdMeshers_Regular_1D.hxx>

struct HexaBox {

    TopoDS_Solid box;
    bool computed = false;

    // Destroyed in reverse order: the mesh first and the generator last.
    std::unique_ptr<SMESH_Gen> gen;
    std::unique_ptr<StdMeshers_NumberOfSegments> segments;
    std::unique_ptr<StdMeshers_Regular_1D> algo1d;
    std::unique_ptr<StdMeshers_Quadrangle_2D> algo2d;
    std::unique_ptr<StdMeshers_Hexa_3D> algo3d;
    std::unique_ptr<SMESH_Mesh> mesh;

    HexaBox() {
        box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();

        // The IDs must come from the generator, because some algorithms
        // create helper algorithms that take IDs from it too.
        gen.reset(new SMESH_Gen());
        segments.reset(new StdMeshers_NumberOfSegments(gen->GetANewId(), gen.get()));
        segments->SetNumberOfSegments(4);
        algo1d.reset(new StdMeshers_Regular_1D(gen->GetANewId(), gen.get()));
        algo2d.reset(new StdMeshers_Quadrangle_2D(gen->GetANewId(), gen.get()));
        algo3d.reset(new StdMeshers_Hexa_3D(gen->GetANewId(), gen.get()));

        mesh.reset(gen->CreateMesh(true));
        mesh->ShapeToMesh(box);
        mesh->AddHypothesis(box, segments->GetID());
        mesh->AddHypothesis(box, algo1d->GetID());
        mesh->AddHypothesis(box, algo2d->GetID());
        mesh->AddHypothesis(box, algo3d->GetID());

        computed = gen->Compute(*mesh, box);
    }
};

#endif
