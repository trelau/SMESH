#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Solid.hxx>
#include <TopExp_Explorer.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <TopTools_ListOfShape.hxx>

#include <SMESH_Gen.hxx>
#include <SMESH_Mesh.hxx>
#include <SMESH_Hypothesis.hxx>
#include <SMESH_subMesh.hxx>
#include <SMESHDS_SubMesh.hxx>
#include <NETGENPlugin_SimpleHypothesis_2D.hxx>
#include <NETGENPlugin_SimpleHypothesis_3D.hxx>
#include <NETGENPlugin_NETGEN_2D.hxx>
#include <NETGENPlugin_NETGEN_2D3D.hxx>
#include <NETGENPlugin_Hypothesis_2D.hxx>
#include <NETGENPlugin_NETGEN_2D_ONLY.hxx>
#include <NETGENPlugin_NETGEN_3D.hxx>
#include <NETGENPlugin_Remesher_2D.hxx>
#include <SMESHDS_Mesh.hxx>
#include <SMESH_ControlsDef.hxx>
#include <StdMeshers_LocalLength.hxx>
#include <StdMeshers_Regular_1D.hxx>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>

#include "HexaBox.hxx"

namespace {

// The sum of a measure, such as the area or volume, over all elements of a type.
double total(SMESH::Controls::NumericalFunctor& measure, SMESH_Mesh& mesh, SMDSAbs_ElementType type) {
	measure.SetMesh(mesh.GetMeshDS());
	double sum = 0.0;
	SMDS_ElemIteratorPtr elements = mesh.GetMeshDS()->elementsIterator(type);
	while (elements->more())
		sum += std::abs(measure.GetValue(elements->next()->GetID()));
	return sum;
}

// A box of 10 x 10 x 10 with a face of 5 x 5 inside it, in the plane x = 5.
// The face touches two sides of the box, so it splits those sides.
TopoDS_Shape splitBox() {
	TopoDS_Solid box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();
	gp_Pln plane(gp_Pnt(5.0, 0.0, 0.0), gp_Dir(1.0, 0.0, 0.0));
	TopoDS_Face face = BRepBuilderAPI_MakeFace(plane, -5.0, 5.0, -5.0, 5.0).Face();

	TopTools_ListOfShape arguments;
	arguments.Append(box);
	TopTools_ListOfShape tools;
	tools.Append(face);

	BRepAlgoAPI_Splitter splitter;
	splitter.SetArguments(arguments);
	splitter.SetTools(tools);
	splitter.Build();
	REQUIRE(splitter.IsDone() == true);
	return splitter.Shape();
}

// Set an environment variable, or remove it if the value is empty.
void setEnvironment(const char* name, const std::string& value) {
#ifdef _WIN32
	_putenv_s(name, value.c_str());
#else
	if (value.empty())
		unsetenv(name);
	else
		setenv(name, value.c_str(), 1);
#endif
}

}

TEST_CASE("Mesh a box with tetrahedral elements.", "[NETGENPlugin]") {

	TopoDS_Solid box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();

	SMESH_Gen* gen = new SMESH_Gen();
	SMESH_Mesh* mesh = gen->CreateMesh(true);

	NETGENPlugin_SimpleHypothesis_3D* hyp = new NETGENPlugin_SimpleHypothesis_3D(gen->GetANewId(), gen);
	hyp->SetLocalLength(1.0);
	NETGENPlugin_NETGEN_2D3D* algo = new NETGENPlugin_NETGEN_2D3D(gen->GetANewId(), gen);

	mesh->ShapeToMesh(box);
	mesh->AddHypothesis(box, hyp->GetID());
	mesh->AddHypothesis(box, algo->GetID());

	bool success = gen->Compute(*mesh, box);
	REQUIRE(success == true);

	REQUIRE(mesh->NbTriangles() > 0);
	REQUIRE(mesh->NbQuadrangles() == 0);
	REQUIRE(mesh->NbTetras() > 0);
	REQUIRE(mesh->NbVolumes() == mesh->NbTetras());

	// The elements fill the box exactly.
	SMESH::Controls::Area area;
	REQUIRE(total(area, *mesh, SMDSAbs_Face) == Approx(600.0));
	SMESH::Controls::Volume volume;
	REQUIRE(total(volume, *mesh, SMDSAbs_Volume) == Approx(1000.0));

	delete hyp;
	delete algo;
	delete mesh;
	delete gen;
}

TEST_CASE("Mesh a box with tetrahedral elements and a local edge length.", "[NETGENPlugin]") {

	TopoDS_Solid box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();

	TopExp_Explorer exp = TopExp_Explorer(box, TopAbs_EDGE);
	const TopoDS_Shape& edge = exp.Current();

	SMESH_Gen* gen = new SMESH_Gen();
	SMESH_Mesh* mesh = gen->CreateMesh(true);

	NETGENPlugin_SimpleHypothesis_3D* hyp3d = new NETGENPlugin_SimpleHypothesis_3D(gen->GetANewId(), gen);
	hyp3d->SetLocalLength(1.0);
	NETGENPlugin_NETGEN_2D3D* algo3d = new NETGENPlugin_NETGEN_2D3D(gen->GetANewId(), gen);

	StdMeshers_LocalLength* hyp1d = new StdMeshers_LocalLength(gen->GetANewId(), gen);
	hyp1d->SetLength(0.1);
	StdMeshers_Regular_1D* algo1d = new StdMeshers_Regular_1D(gen->GetANewId(), gen);

	mesh->ShapeToMesh(box);
	mesh->AddHypothesis(box, hyp3d->GetID());
	mesh->AddHypothesis(box, algo3d->GetID());
	mesh->AddHypothesis(edge, hyp1d->GetID());
	mesh->AddHypothesis(edge, algo1d->GetID());

	bool success = gen->Compute(*mesh, box);
	REQUIRE(success == true);

	// The edge of length 10 has segments of length 0.1.
	REQUIRE(mesh->GetSubMesh(edge)->GetSubMeshDS()->NbElements() == 100);

	REQUIRE(mesh->NbTetras() > 0);
	REQUIRE(mesh->NbVolumes() == mesh->NbTetras());

	SMESH::Controls::Area area;
	REQUIRE(total(area, *mesh, SMDSAbs_Face) == Approx(600.0));
	SMESH::Controls::Volume volume;
	REQUIRE(total(volume, *mesh, SMDSAbs_Volume) == Approx(1000.0));

	delete hyp3d;
	delete algo3d;
	delete hyp1d;
	delete algo1d;
	delete mesh;
	delete gen;
}

TEST_CASE("Mesh a box with tetrahedral elements and split faces.", "[NETGENPlugin]") {

	TopoDS_Shape split_box = splitBox();

	SMESH_Gen* gen = new SMESH_Gen();
	SMESH_Mesh* mesh = gen->CreateMesh(true);

	NETGENPlugin_SimpleHypothesis_3D* hyp = new NETGENPlugin_SimpleHypothesis_3D(gen->GetANewId(), gen);
	hyp->SetLocalLength(1.0);
	NETGENPlugin_NETGEN_2D3D* algo = new NETGENPlugin_NETGEN_2D3D(gen->GetANewId(), gen);

	mesh->ShapeToMesh(split_box);
	mesh->AddHypothesis(split_box, hyp->GetID());
	mesh->AddHypothesis(split_box, algo->GetID());

	bool success = gen->Compute(*mesh, split_box);
	REQUIRE(success == true);

	REQUIRE(mesh->NbTetras() > 0);
	REQUIRE(mesh->NbVolumes() == mesh->NbTetras());

	// The faces of the box and the face inside it.
	SMESH::Controls::Area area;
	REQUIRE(total(area, *mesh, SMDSAbs_Face) == Approx(625.0));
	SMESH::Controls::Volume volume;
	REQUIRE(total(volume, *mesh, SMDSAbs_Volume) == Approx(1000.0));

	delete hyp;
	delete algo;
	delete mesh;
	delete gen;
}

TEST_CASE("Mesh a box with quadrilateral elements and split faces.", "[NETGENPlugin]") {

	TopoDS_Shape split_box = splitBox();

	SMESH_Gen* gen = new SMESH_Gen();
	SMESH_Mesh* mesh = gen->CreateMesh(true);

	NETGENPlugin_SimpleHypothesis_2D* hyp = new NETGENPlugin_SimpleHypothesis_2D(gen->GetANewId(), gen);
	hyp->SetLocalLength(1.0);
	hyp->SetAllowQuadrangles(true);
	NETGENPlugin_NETGEN_2D* algo = new NETGENPlugin_NETGEN_2D(gen->GetANewId(), gen);

	mesh->ShapeToMesh(split_box);
	mesh->AddHypothesis(split_box, hyp->GetID());
	mesh->AddHypothesis(split_box, algo->GetID());

	bool success = gen->Compute(*mesh, split_box);
	REQUIRE(success == true);

	// Only the faces are meshed, mostly with quadrangles.
	REQUIRE(mesh->NbVolumes() == 0);
	REQUIRE(mesh->NbQuadrangles() > mesh->NbTriangles());
	REQUIRE(mesh->NbFaces() == mesh->NbQuadrangles() + mesh->NbTriangles());

	// The faces of the box and the face inside it.
	SMESH::Controls::Area area;
	REQUIRE(total(area, *mesh, SMDSAbs_Face) == Approx(625.0));

	delete hyp;
	delete algo;
	delete mesh;
	delete gen;
}

TEST_CASE("Mesh a box with separate 1D, 2D and 3D algorithms.", "[NETGENPlugin]") {

	TopoDS_Solid box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();

	SMESH_Gen* gen = new SMESH_Gen();
	SMESH_Mesh* mesh = gen->CreateMesh(true);

	StdMeshers_LocalLength* hyp1d = new StdMeshers_LocalLength(gen->GetANewId(), gen);
	hyp1d->SetLength(1.0);
	StdMeshers_Regular_1D* algo1d = new StdMeshers_Regular_1D(gen->GetANewId(), gen);
	NETGENPlugin_NETGEN_2D_ONLY* algo2d = new NETGENPlugin_NETGEN_2D_ONLY(gen->GetANewId(), gen);
	NETGENPlugin_NETGEN_3D* algo3d = new NETGENPlugin_NETGEN_3D(gen->GetANewId(), gen);

	mesh->ShapeToMesh(box);
	mesh->AddHypothesis(box, hyp1d->GetID());
	mesh->AddHypothesis(box, algo1d->GetID());
	mesh->AddHypothesis(box, algo2d->GetID());
	mesh->AddHypothesis(box, algo3d->GetID());

	bool success = gen->Compute(*mesh, box);
	REQUIRE(success == true);

	// 10 segments on each of the 12 edges.
	REQUIRE(mesh->NbEdges() == 120);
	REQUIRE(mesh->NbTriangles() > 0);
	REQUIRE(mesh->NbQuadrangles() == 0);
	REQUIRE(mesh->NbTetras() > 0);
	REQUIRE(mesh->NbVolumes() == mesh->NbTetras());

	// The elements fill the box exactly.
	SMESH::Controls::Area area;
	REQUIRE(total(area, *mesh, SMDSAbs_Face) == Approx(600.0));
	SMESH::Controls::Volume volume;
	REQUIRE(total(volume, *mesh, SMDSAbs_Volume) == Approx(1000.0));

	delete hyp1d;
	delete algo1d;
	delete algo2d;
	delete algo3d;
	delete mesh;
	delete gen;
}

TEST_CASE("Remesh a surface mesh that has no geometry.", "[NETGENPlugin][Remesher_2D]") {

	// The boundary of a box mesh, written to an STL file as 192 triangles.
	HexaBox hexaBox;
	REQUIRE(hexaBox.computed);

	const std::filesystem::path path = std::filesystem::temp_directory_path() / "smesh_test_remesher.stl";
	hexaBox.mesh->ExportSTL(path.string().c_str(), false);

	SMESH_Gen* gen = hexaBox.gen.get();
	std::unique_ptr<SMESH_Mesh> mesh(gen->CreateMesh(true));
	mesh->ShapeToMesh(TopoDS_Shape());
	mesh->STLToMesh(path.string().c_str());
	std::filesystem::remove(path);
	REQUIRE(mesh->NbTriangles() == 192);

	NETGENPlugin_RemesherHypothesis_2D hyp(gen->GetANewId(), gen);
	hyp.SetMaxSize(1.0);
	NETGENPlugin_Remesher_2D algo(gen->GetANewId(), gen);

	mesh->AddHypothesis(mesh->GetShapeToMesh(), hyp.GetID());
	mesh->AddHypothesis(mesh->GetShapeToMesh(), algo.GetID());

	bool success = gen->Compute(*mesh, mesh->GetShapeToMesh());
	REQUIRE(success == true);

	// The new triangles are smaller and cover the same surface.
	REQUIRE(mesh->NbTriangles() > 192);
	REQUIRE(mesh->NbQuadrangles() == 0);
	SMESH::Controls::Area area;
	REQUIRE(total(area, *mesh, SMDSAbs_Face) == Approx(600.0));
}

TEST_CASE("Netgen leaves nothing behind in the temporary directory.", "[NETGENPlugin]") {

	// NETGENPlugin makes its working directories in SALOME_TMP_DIR.
	const std::filesystem::path directory = std::filesystem::temp_directory_path() / "smesh_test_netgen_tmp";
	std::filesystem::remove_all(directory);
	std::filesystem::create_directory(directory);
	setEnvironment("SALOME_TMP_DIR", directory.string());

	bool success = false;
	{
		TopoDS_Solid box = BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid();

		std::unique_ptr<SMESH_Gen> gen(new SMESH_Gen());
		std::unique_ptr<SMESH_Mesh> mesh(gen->CreateMesh(true));

		NETGENPlugin_SimpleHypothesis_3D hyp(gen->GetANewId(), gen.get());
		hyp.SetLocalLength(2.0);
		NETGENPlugin_NETGEN_2D3D algo(gen->GetANewId(), gen.get());

		mesh->ShapeToMesh(box);
		mesh->AddHypothesis(box, hyp.GetID());
		mesh->AddHypothesis(box, algo.GetID());

		success = gen->Compute(*mesh, box);
	}

	setEnvironment("SALOME_TMP_DIR", "");
	const bool empty = std::filesystem::is_empty(directory);
	std::filesystem::remove_all(directory);

	REQUIRE(success == true);
	REQUIRE(empty == true);
}
