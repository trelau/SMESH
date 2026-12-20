// What the tests of the meshing algorithms share: a mesh on a shape with its
// hypotheses, and measures of the result.

#ifndef MESHER_HXX
#define MESHER_HXX

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Shape.hxx>

#include <SMDS_MeshElement.hxx>
#include <SMDS_MeshNode.hxx>
#include <SMESHDS_Mesh.hxx>
#include <SMESHDS_SubMesh.hxx>
#include <SMESH_ControlsDef.hxx>
#include <SMESH_Gen.hxx>
#include <SMESH_Hypothesis.hxx>
#include <SMESH_Mesh.hxx>
#include <SMESH_subMesh.hxx>

// A mesh on a shape. The hypotheses and algorithms are created with add() and
// live as long as the mesher.
struct Mesher {

    TopoDS_Shape shape;

    std::unique_ptr<SMESH_Gen> gen;
    std::vector<std::unique_ptr<SMESH_Hypothesis>> hypotheses;
    std::unique_ptr<SMESH_Mesh> mesh;

    // What add() assigned, to take it off the mesh again.
    std::vector<std::pair<TopoDS_Shape, int>> assigned;

    // A null shape gives a mesh without geometry.
    explicit Mesher(const TopoDS_Shape& theShape = TopoDS_Shape()) : gen(new SMESH_Gen()) {
        mesh.reset(gen->CreateMesh(true));
        mesh->ShapeToMesh(theShape);
        shape = mesh->GetShapeToMesh();
    }

    // A mesh points to its hypotheses, so they are taken off the mesh before
    // they are destroyed, and the mesh is destroyed after them.
    ~Mesher() {
        for (auto it = assigned.rbegin(); it != assigned.rend(); ++it) {
            try {
                mesh->RemoveHypothesis(it->first, it->second);
            } catch (...) {
            }
        }
        hypotheses.clear();
        mesh.reset();
        gen.reset();
    }

    Mesher(const Mesher&) = delete;
    Mesher& operator=(const Mesher&) = delete;

    // Create a hypothesis or an algorithm, without assigning it.
    template <class Hypothesis>
    Hypothesis* create() {
        // The IDs must come from the generator, because some algorithms
        // create helper algorithms that take IDs from it too.
        Hypothesis* hypothesis = new Hypothesis(gen->GetANewId(), gen.get());
        hypotheses.emplace_back(hypothesis);
        return hypothesis;
    }

    // Create a hypothesis or an algorithm and assign it to the whole shape.
    template <class Hypothesis>
    Hypothesis* add() {
        return add<Hypothesis>(shape);
    }

    // Create a hypothesis or an algorithm and assign it to a sub-shape.
    template <class Hypothesis>
    Hypothesis* add(const TopoDS_Shape& subShape) {
        Hypothesis* hypothesis = create<Hypothesis>();
        // A hypothesis that the mesh refuses would otherwise go unnoticed:
        // computing a mesh that has no algorithm succeeds and makes nothing.
        std::string why;
        const SMESH_Hypothesis::Hypothesis_Status status = mesh->AddHypothesis(subShape, hypothesis->GetID(), &why);
        if (SMESH_Hypothesis::IsStatusFatal(status))
            throw std::runtime_error(std::string(hypothesis->GetName()) + " was refused with status " +
                                     std::to_string(status) + ". " + why);
        assigned.emplace_back(subShape, hypothesis->GetID());
        return hypothesis;
    }

    bool compute() { return gen->Compute(*mesh, shape); }

    SMESHDS_Mesh* meshDS() { return mesh->GetMeshDS(); }

    // The elements that were made on a sub-shape.
    SMESHDS_SubMesh* on(const TopoDS_Shape& subShape) { return mesh->GetSubMesh(subShape)->GetSubMeshDS(); }
};

// The sub-shapes of a type, each one once, numbered from 1.
inline TopTools_IndexedMapOfShape subShapes(const TopoDS_Shape& shape, TopAbs_ShapeEnum type) {
    TopTools_IndexedMapOfShape shapes;
    TopExp::MapShapes(shape, type, shapes);
    return shapes;
}

// The sum of a measure, such as the area or volume, over all elements of a type.
inline double total(SMESH::Controls::NumericalFunctor& measure, SMESH_Mesh& mesh, SMDSAbs_ElementType type) {
    measure.SetMesh(mesh.GetMeshDS());
    double sum = 0.0;
    SMDS_ElemIteratorPtr elements = mesh.GetMeshDS()->elementsIterator(type);
    while (elements->more())
        sum += std::abs(measure.GetValue(elements->next()->GetID()));
    return sum;
}

inline double totalLength(SMESH_Mesh& mesh) {
    SMESH::Controls::Length measure;
    return total(measure, mesh, SMDSAbs_Edge);
}

inline double totalArea(SMESH_Mesh& mesh) {
    SMESH::Controls::Area measure;
    return total(measure, mesh, SMDSAbs_Face);
}

inline double totalVolume(SMESH_Mesh& mesh) {
    SMESH::Controls::Volume measure;
    return total(measure, mesh, SMDSAbs_Volume);
}

// The lengths of the segments of a mesh, in the order of the X coordinate of
// where they start. For a mesh of an edge along the X axis.
inline std::vector<double> segmentLengths(SMESH_Mesh& mesh) {
    std::vector<std::pair<double, double>> segments;
    SMDS_ElemIteratorPtr elements = mesh.GetMeshDS()->elementsIterator(SMDSAbs_Edge);
    while (elements->more()) {
        const SMDS_MeshElement* segment = elements->next();
        const double x1 = segment->GetNode(0)->X();
        const double x2 = segment->GetNode(1)->X();
        segments.emplace_back(std::min(x1, x2), std::abs(x2 - x1));
    }
    std::sort(segments.begin(), segments.end());
    std::vector<double> lengths;
    for (const std::pair<double, double>& segment : segments)
        lengths.push_back(segment.second);
    return lengths;
}

#endif
