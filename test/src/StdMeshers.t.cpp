#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <BRepPrimAPI_MakeBox.hxx>
#include <TopoDS_Solid.hxx>
#include <TopExp_Explorer.hxx>
#include <TopAbs_ShapeEnum.hxx>

#include <SMESH_Gen.hxx>
#include <SMESH_Mesh.hxx>
#include <SMESH_Hypothesis.hxx>
#include <SMESHDS_Mesh.hxx>
#include <SMESH_ControlsDef.hxx>
#include <StdMeshers_CartesianParameters3D.hxx>
#include <StdMeshers_Cartesian_3D.hxx>
#include <StdMeshers_LocalLength.hxx>
#include <StdMeshers_Regular_1D.hxx>

#include <cmath>
#include <string>
#include <vector>

#include "HexaBox.hxx"

TEST_CASE("Mesh an edge of a box.", "[StdMeshers][LocalLength]") {

	TopoDS_Solid box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();

	TopExp_Explorer exp = TopExp_Explorer(box, TopAbs_EDGE);
	const TopoDS_Shape& edge = exp.Current();

	SMESH_Gen* gen = new SMESH_Gen();
	SMESH_Mesh* mesh = gen->CreateMesh(true);

	StdMeshers_LocalLength* hyp1d = new StdMeshers_LocalLength(gen->GetANewId(), gen);
	hyp1d->SetLength(0.1);
	StdMeshers_Regular_1D* algo1d = new StdMeshers_Regular_1D(gen->GetANewId(), gen);

	mesh->ShapeToMesh(box);
	mesh->AddHypothesis(edge, hyp1d->GetID());
	mesh->AddHypothesis(edge, algo1d->GetID());

	bool success = gen->Compute(*mesh, box);
	REQUIRE(success == true);

	REQUIRE(mesh->NbNodes() == 107);

	delete hyp1d;
	delete algo1d;
	delete mesh;
	delete gen;
}

TEST_CASE("Mesh a box with hexahedra.", "[StdMeshers][Hexa_3D]") {

	HexaBox hexaBox;
	REQUIRE(hexaBox.computed);

	// 4 segments on each edge of the box.
	REQUIRE(hexaBox.mesh->NbNodes() == 125);
	REQUIRE(hexaBox.mesh->NbEdges() == 48);
	REQUIRE(hexaBox.mesh->NbQuadrangles() == 96);
	REQUIRE(hexaBox.mesh->NbTriangles() == 0);
	REQUIRE(hexaBox.mesh->NbHexas() == 64);
	REQUIRE(hexaBox.mesh->NbVolumes() == 64);
}

TEST_CASE("Mesh a box with the body-fitting algorithm.", "[StdMeshers][Cartesian_3D]") {

	TopoDS_Solid box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();

	SMESH_Gen* gen = new SMESH_Gen();
	SMESH_Mesh* mesh = gen->CreateMesh(true);

	// A grid with cells of 2.5 along each axis.
	StdMeshers_CartesianParameters3D* hyp = new StdMeshers_CartesianParameters3D(gen->GetANewId(), gen);
	std::vector<std::string> spacing = { "2.5" };
	std::vector<double> points = { 0.0, 1.0 };
	for (int axis = 0; axis < 3; ++axis)
		hyp->SetGridSpacing(spacing, points, axis);
	hyp->SetSizeThreshold(4.0);
	StdMeshers_Cartesian_3D* algo = new StdMeshers_Cartesian_3D(gen->GetANewId(), gen);

	mesh->ShapeToMesh(box);
	mesh->AddHypothesis(box, hyp->GetID());
	mesh->AddHypothesis(box, algo->GetID());

	bool success = gen->Compute(*mesh, box);
	REQUIRE(success == true);

	// The box is filled by the cells of the grid.
	REQUIRE(mesh->NbHexas() == 64);
	REQUIRE(mesh->NbVolumes() == 64);

	SMESH::Controls::Volume volume;
	volume.SetMesh(mesh->GetMeshDS());
	SMESH::Controls::NumericalFunctor& measure = volume;
	double sum = 0.0;
	SMDS_ElemIteratorPtr elements = mesh->GetMeshDS()->elementsIterator(SMDSAbs_Volume);
	while (elements->more())
		sum += std::abs(measure.GetValue(elements->next()->GetID()));
	REQUIRE(sum == Approx(1000.0));

	delete hyp;
	delete algo;
	delete mesh;
	delete gen;
}
