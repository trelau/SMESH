#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <TopoDS.hxx>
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
#include <NETGENPlugin_Hypothesis.hxx>
#include <NETGENPlugin_Hypothesis_2D.hxx>
#include <NETGENPlugin_NETGEN_2D_ONLY.hxx>
#include <NETGENPlugin_NETGEN_3D.hxx>
#include <NETGENPlugin_Remesher_2D.hxx>
#include <SMESHDS_Mesh.hxx>
#include <SMESH_ControlsDef.hxx>
#include <StdMeshers_LocalLength.hxx>
#include <StdMeshers_MaxElementArea.hxx>
#include <StdMeshers_MaxElementVolume.hxx>
#include <StdMeshers_NumberOfSegments.hxx>
#include <StdMeshers_Quadrangle_2D.hxx>
#include <StdMeshers_QuadranglePreference.hxx>
#include <StdMeshers_ViscousLayers.hxx>
#include <StdMeshers_Regular_1D.hxx>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>

#include "HexaBox.hxx"
#include "Mesher.hxx"

namespace {

const double pi = 3.14159265358979323846;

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

TEST_CASE("Mesh a box with a number of segments on each edge.", "[NETGENPlugin]") {

	const int segments = GENERATE(5, 10);

	Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());
	mesher.add<NETGENPlugin_NETGEN_2D3D>();
	mesher.add<NETGENPlugin_SimpleHypothesis_3D>()->SetNumberOfSegments(segments);
	REQUIRE(mesher.compute() == true);

	// Each edge gets the number of segments or one less: see the next case.
	const TopTools_IndexedMapOfShape edges = subShapes(mesher.shape, TopAbs_EDGE);
	REQUIRE(edges.Extent() == 12);
	for (int i = 1; i <= edges.Extent(); ++i) {
		REQUIRE(mesher.on(edges(i))->NbElements() >= segments - 1);
		REQUIRE(mesher.on(edges(i))->NbElements() <= segments);
	}

	REQUIRE(mesher.mesh->NbTetras() > 0);
	REQUIRE(totalLength(*mesher.mesh) == Approx(120.0));
	REQUIRE(totalArea(*mesher.mesh) == Approx(600.0));
	REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0));
}

// Upstream behaviour that looks like a defect, and that this library leaves as
// it is. If this fails after an update, upstream has changed it.
TEST_CASE("A number of segments gives one segment less on some edges.", "[NETGENPlugin][known]") {

	Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());
	mesher.add<NETGENPlugin_NETGEN_2D3D>();
	mesher.add<NETGENPlugin_SimpleHypothesis_3D>()->SetNumberOfSegments(5);
	REQUIRE(mesher.compute() == true);

	// The number is given to Netgen as a size, a little under a fifth of the
	// edge, so the 12 edges do not get 5 segments each.
	REQUIRE(mesher.mesh->NbEdges() < 12 * 5);
	REQUIRE(mesher.mesh->NbEdges() >= 12 * 4);
}

TEST_CASE("Mesh a box with quadratic tetrahedra.", "[NETGENPlugin]") {

	Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());
	mesher.add<NETGENPlugin_NETGEN_2D3D>();
	NETGENPlugin_Hypothesis* hypothesis = mesher.add<NETGENPlugin_Hypothesis>();
	hypothesis->SetMaxSize(5.0);
	hypothesis->SetSecondOrder(true);
	REQUIRE(mesher.compute() == true);

	// All elements are quadratic.
	REQUIRE(mesher.mesh->NbTetras(ORDER_QUADRATIC) > 0);
	REQUIRE(mesher.mesh->NbTetras(ORDER_LINEAR) == 0);
	REQUIRE(mesher.mesh->NbTriangles(ORDER_QUADRATIC) > 0);
	REQUIRE(mesher.mesh->NbTriangles(ORDER_LINEAR) == 0);
	REQUIRE(mesher.mesh->NbEdges(ORDER_QUADRATIC) > 0);
	REQUIRE(mesher.mesh->NbEdges(ORDER_LINEAR) == 0);
	REQUIRE(mesher.mesh->NbVolumes() == mesher.mesh->NbTetras());

	REQUIRE(totalArea(*mesher.mesh) == Approx(600.0));
	REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0));
}

TEST_CASE("A smaller maximum size gives more elements.", "[NETGENPlugin]") {

	smIdType previous = 0;
	for (double size : {5.0, 2.5}) {
		Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());
		mesher.add<NETGENPlugin_NETGEN_2D3D>();
		mesher.add<NETGENPlugin_Hypothesis>()->SetMaxSize(size);
		REQUIRE(mesher.compute() == true);

		REQUIRE(mesher.mesh->NbTetras() > previous);
		previous = mesher.mesh->NbTetras();
		REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0));
	}
}

TEST_CASE("Mesh a sphere with tetrahedra.", "[NETGENPlugin]") {

	const double radius = 5.0;
	const double exact = 4.0 / 3.0 * pi * radius * radius * radius;

	// The finer mesh has more elements and is closer to the sphere.
	smIdType previousCount = 0;
	double previousVolume = 0.0;
	for (NETGENPlugin_Hypothesis::Fineness fineness : {NETGENPlugin_Hypothesis::Coarse, NETGENPlugin_Hypothesis::Fine}) {
		Mesher mesher(BRepPrimAPI_MakeSphere(radius).Solid());
		mesher.add<NETGENPlugin_NETGEN_2D3D>();
		mesher.add<NETGENPlugin_Hypothesis>()->SetFineness(fineness);
		REQUIRE(mesher.compute() == true);

		// The nodes of the faces are on the sphere.
		REQUIRE(mesher.mesh->NbTriangles() > 0);
		for (SMDS_ElemIteratorPtr faces = mesher.meshDS()->elementsIterator(SMDSAbs_Face); faces->more();) {
			const SMDS_MeshElement* face = faces->next();
			for (int i = 0; i < face->NbNodes(); ++i) {
				const SMDS_MeshNode* node = face->GetNode(i);
				const double distance = std::sqrt(node->X() * node->X() + node->Y() * node->Y() + node->Z() * node->Z());
				REQUIRE(distance == Approx(radius).epsilon(1e-6));
			}
		}

		// The flat triangles are inside the sphere.
		const double volume = totalVolume(*mesher.mesh);
		REQUIRE(volume < exact);
		REQUIRE(volume > previousVolume);
		REQUIRE(mesher.mesh->NbTetras() > previousCount);
		previousVolume = volume;
		previousCount = mesher.mesh->NbTetras();
	}
	REQUIRE(previousVolume == Approx(exact).epsilon(0.05));
}

TEST_CASE("Mesh the faces of a cylinder with triangles.", "[NETGENPlugin]") {

	const double radius = 5.0;
	const double height = 10.0;

	Mesher mesher(BRepPrimAPI_MakeCylinder(radius, height).Solid());
	mesher.add<NETGENPlugin_NETGEN_2D>();
	mesher.add<NETGENPlugin_Hypothesis_2D>()->SetFineness(NETGENPlugin_Hypothesis::Fine);
	REQUIRE(mesher.compute() == true);

	REQUIRE(mesher.mesh->NbVolumes() == 0);
	REQUIRE(mesher.mesh->NbTriangles() > 0);
	REQUIRE(mesher.mesh->NbQuadrangles() == 0);

	// Every face has elements, and the nodes of the side are on the cylinder.
	const TopTools_IndexedMapOfShape faces = subShapes(mesher.shape, TopAbs_FACE);
	REQUIRE(faces.Extent() == 3);
	for (int i = 1; i <= faces.Extent(); ++i) {
		REQUIRE(mesher.on(faces(i))->NbElements() > 0);
		if (BRepAdaptor_Surface(TopoDS::Face(faces(i))).GetType() != GeomAbs_Cylinder)
			continue;
		for (SMDS_ElemIteratorPtr elements = mesher.on(faces(i))->GetElements(); elements->more();) {
			const SMDS_MeshElement* element = elements->next();
			for (int n = 0; n < element->NbNodes(); ++n) {
				const SMDS_MeshNode* node = element->GetNode(n);
				REQUIRE(std::sqrt(node->X() * node->X() + node->Y() * node->Y()) == Approx(radius).epsilon(1e-6));
			}
		}
	}

	const double exact = 2.0 * pi * radius * height + 2.0 * pi * radius * radius;
	REQUIRE(totalArea(*mesher.mesh) < exact);
	REQUIRE(totalArea(*mesher.mesh) == Approx(exact).epsilon(0.02));
}

TEST_CASE("Mesh a face with triangles from its meshed edges.", "[NETGENPlugin][NETGEN_2D_ONLY]") {

	Mesher mesher(BRepBuilderAPI_MakeFace(gp_Pln(), 0.0, 10.0, 0.0, 4.0).Face());
	mesher.add<StdMeshers_Regular_1D>();
	mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
	mesher.add<NETGENPlugin_NETGEN_2D_ONLY>();

	SECTION("Triangles") {
		REQUIRE(mesher.compute() == true);
		REQUIRE(mesher.mesh->NbTriangles() > 0);
		REQUIRE(mesher.mesh->NbQuadrangles() == 0);
	}

	SECTION("Quadrangles where they fit") {
		mesher.add<StdMeshers_QuadranglePreference>();
		REQUIRE(mesher.compute() == true);
		REQUIRE(mesher.mesh->NbQuadrangles() > 0);
	}

	SECTION("A smaller maximum area gives more triangles") {
		StdMeshers_MaxElementArea* hypothesis = mesher.add<StdMeshers_MaxElementArea>();
		hypothesis->SetMaxArea(4.0);
		REQUIRE(mesher.compute() == true);
		const smIdType coarse = mesher.mesh->NbTriangles();
		REQUIRE(coarse > 0);

		// Changing the hypothesis discards the triangles.
		hypothesis->SetMaxArea(0.5);
		REQUIRE(mesher.mesh->NbTriangles() == 0);
		REQUIRE(mesher.compute() == true);
		REQUIRE(mesher.mesh->NbTriangles() > coarse);
	}

	// The edges keep their segments.
	REQUIRE(mesher.mesh->NbEdges() == 16);
	REQUIRE(totalArea(*mesher.mesh) == Approx(40.0));
}

TEST_CASE("Tetrahedra need the faces to be meshed.", "[NETGENPlugin][NETGEN_3D]") {

	Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());
	mesher.add<StdMeshers_Regular_1D>();
	mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
	mesher.add<NETGENPlugin_NETGEN_3D>();

	// There is no algorithm for the faces.
	REQUIRE(mesher.compute() == false);
	REQUIRE(mesher.mesh->NbEdges() == 48);
	REQUIRE(mesher.mesh->NbFaces() == 0);
	REQUIRE(mesher.mesh->NbVolumes() == 0);
}

TEST_CASE("Fill a box that has quadrangles on its faces.", "[NETGENPlugin][NETGEN_3D]") {

	Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());
	mesher.add<StdMeshers_Regular_1D>();
	mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
	mesher.add<StdMeshers_Quadrangle_2D>();
	mesher.add<NETGENPlugin_NETGEN_3D>();
	REQUIRE(mesher.compute() == true);

	// A pyramid on each of the 96 quadrangles joins it to the tetrahedra.
	REQUIRE(mesher.mesh->NbQuadrangles() == 96);
	REQUIRE(mesher.mesh->NbPyramids() == 96);
	REQUIRE(mesher.mesh->NbTetras() > 0);
	REQUIRE(mesher.mesh->NbVolumes() == mesher.mesh->NbPyramids() + mesher.mesh->NbTetras());
	REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0));
}

TEST_CASE("A smaller maximum volume gives more tetrahedra.", "[NETGENPlugin][NETGEN_3D]") {

	Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());
	mesher.add<StdMeshers_Regular_1D>();
	mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
	mesher.add<NETGENPlugin_NETGEN_2D_ONLY>();
	mesher.add<NETGENPlugin_NETGEN_3D>();
	StdMeshers_MaxElementVolume* hypothesis = mesher.add<StdMeshers_MaxElementVolume>();

	hypothesis->SetMaxVolume(20.0);
	REQUIRE(mesher.compute() == true);
	const smIdType coarse = mesher.mesh->NbTetras();
	const smIdType triangles = mesher.mesh->NbTriangles();
	REQUIRE(coarse > 0);

	// Changing the hypothesis discards the tetrahedra and keeps the faces.
	hypothesis->SetMaxVolume(1.0);
	REQUIRE(mesher.mesh->NbTetras() == 0);
	REQUIRE(mesher.mesh->NbTriangles() == triangles);
	REQUIRE(mesher.compute() == true);
	REQUIRE(mesher.mesh->NbTetras() > coarse);

	REQUIRE(mesher.mesh->NbEdges() == 48);
	REQUIRE(mesher.mesh->NbTriangles() == triangles);
	REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0));
}

TEST_CASE("Mesh a box with layers of prisms along its faces.", "[NETGENPlugin][ViscousLayers]") {

	Mesher mesher(BRepPrimAPI_MakeBox(10.0, 10.0, 10.0).Solid());
	mesher.add<StdMeshers_Regular_1D>();
	mesher.add<StdMeshers_NumberOfSegments>()->SetNumberOfSegments(4);
	mesher.add<NETGENPlugin_NETGEN_2D_ONLY>();
	mesher.add<NETGENPlugin_NETGEN_3D>();
	StdMeshers_ViscousLayers* layers = mesher.add<StdMeshers_ViscousLayers>();
	layers->SetTotalThickness(1.0);
	layers->SetNumberLayers(2);
	layers->SetStretchFactor(1.0);
	layers->SetBndShapes({}, true);
	REQUIRE(mesher.compute() == true);

	// 2 prisms over each triangle of the faces, and tetrahedra inside.
	REQUIRE(mesher.mesh->NbTriangles() > 0);
	REQUIRE(mesher.mesh->NbPrisms() == 2 * mesher.mesh->NbTriangles());
	REQUIRE(mesher.mesh->NbTetras() > 0);
	REQUIRE(totalArea(*mesher.mesh) == Approx(600.0));

	// The sides of the prisms near the edges of the box are not flat, so the
	// volumes of the elements do not add up to exactly that of the box.
	REQUIRE(totalVolume(*mesher.mesh) == Approx(1000.0).epsilon(0.005));
}
