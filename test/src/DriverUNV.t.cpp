#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <SMDS_MeshNode.hxx>
#include <SMESHDS_Mesh.hxx>
#include <SMESH_Gen.hxx>
#include <SMESH_Group.hxx>
#include <SMESH_Mesh.hxx>

#include "TemporaryFile.hxx"

namespace {

// A UNV file of one tetrahedron in a group. It is small: how tellg() fails on
// Windows depends on the distance to the end of the file.
const std::vector<std::string> smallUNV = {
    "    -1",
    "   164",
    "         1  SI: Meter (newton)         2",
    "    1.0000000000000000E+0    1.0000000000000000E+0    1.0000000000000000E+0",
    "    2.7314999999999998E+2",
    "    -1",
    "    -1",
    "  2420",
    "         1",
    "SMESH_Mesh",
    "         1         0         0",
    "Global Cartesian Coordinate System",
    "    1.0000000000000000E+0    0.0000000000000000E+0    0.0000000000000000E+0",
    "    0.0000000000000000E+0    1.0000000000000000E+0    0.0000000000000000E+0",
    "    0.0000000000000000E+0    0.0000000000000000E+0    1.0000000000000000E+0",
    "    0.0000000000000000E+0    0.0000000000000000E+0    0.0000000000000000E+0",
    "    -1",
    "    -1",
    "  2411",
    "         1         1         1        11",
    "   0.0000000000000000E+00   0.0000000000000000E+00   0.0000000000000000E+00",
    "         2         1         1        11",
    "   1.0000000000000000E+00   0.0000000000000000E+00   0.0000000000000000E+00",
    "         3         1         1        11",
    "   0.0000000000000000E+00   1.0000000000000000E+00   0.0000000000000000E+00",
    "         4         1         1        11",
    "   0.0000000000000000E+00   0.0000000000000000E+00   1.0000000000000000E+00",
    "    -1",
    "    -1",
    "  2412",
    "         1       111         2         1         7         4",
    "         1         3         2         4",
    "    -1",
    "    -1",
    "  2467",
    "         1         0         0         0         0         0         0         1",
    "inside",
    "         8         1         0         0",
    "    -1",
};

void writeLines(const TemporaryFile& file, const std::vector<std::string>& lines,
                const std::string& newline) {
    std::ofstream out(file.path, std::ios::binary);
    for (const std::string& line : lines)
        out << line << newline;
}

}

// Needs the patch of DriverUNV_R_SMDS_Mesh.cxx on Windows, where this file with
// LF line endings gave an empty mesh, and others like it were read forever.
TEST_CASE("Read a UNV file with any line endings.", "[DriverUNV][Group][patch]") {

    const std::string newline = GENERATE("\n", "\r\n");

    TemporaryFile file("smesh_test_newline.unv");
    writeLines(file, smallUNV, newline);

    SMESH_Gen gen;
    std::unique_ptr<SMESH_Mesh> mesh(gen.CreateMesh(true));
    mesh->UNVToMesh(file.name().c_str());

    REQUIRE(mesh->NbNodes() == 4);
    REQUIRE(mesh->NbTetras() == 1);
    REQUIRE(mesh->GetMeshDS()->FindNode(4)->Z() == 1.);
    REQUIRE(mesh->NbGroup() == 1);
    REQUIRE(std::string(mesh->GetGroup(mesh->GetGroupIds().front())->GetName()) == "inside");
}

// Needs the patch of UNV2417_Structure.cxx: the name kept the "\r" of a CRLF
// file, and removing it later also removed the "_" of the suffix.
TEST_CASE("Read a UNV group of nodes and elements with any line endings.",
          "[DriverUNV][Group][patch]") {

    const std::string newline = GENERATE("\n", "\r\n");

    // Add node 1 to the group, which is then read as two groups.
    std::vector<std::string> lines = smallUNV;
    REQUIRE(lines.at(36) == "inside");
    lines.at(35).back() = '2';
    lines.at(37) = "         7         1         0         0" + lines.at(37);

    TemporaryFile file("smesh_test_mixed_group.unv");
    writeLines(file, lines, newline);

    SMESH_Gen gen;
    std::unique_ptr<SMESH_Mesh> mesh(gen.CreateMesh(true));
    mesh->UNVToMesh(file.name().c_str());

    std::set<std::string> names;
    for (int id : mesh->GetGroupIds())
        names.insert(mesh->GetGroup(id)->GetName());
    REQUIRE(names == std::set<std::string>{"inside_Nodes", "inside_Volumes"});
}

// Needs the patches of UNV_Utilities.hxx and UNV24*_Structure.cxx: a record
// that is not a number was read forever, on every platform.
TEST_CASE("Reading a damaged UNV file ends.", "[DriverUNV][patch]") {

    // A line of smallUNV that starts a record, in the datasets 2420, 2411 (its
    // first and its second record), 2412 and 2467, and what is read before
    // that dataset.
    struct Damage { std::size_t line; int nodes; int elements; };
    const Damage damage = GENERATE(Damage{10, 0, 0}, Damage{19, 0, 0}, Damage{21, 0, 0},
                                   Damage{30, 4, 0}, Damage{35, 4, 1});

    std::vector<std::string> lines = smallUNV;
    lines.at(damage.line)[9] = 'x';

    TemporaryFile file("smesh_test_damaged.unv");
    writeLines(file, lines, "\n");

    SMESH_Gen gen;
    std::unique_ptr<SMESH_Mesh> mesh(gen.CreateMesh(true));
    mesh->UNVToMesh(file.name().c_str());

    REQUIRE(mesh->NbNodes() == damage.nodes);
    REQUIRE(mesh->NbTetras() == damage.elements);
    REQUIRE(mesh->NbGroup() == 0);
}

// Needs the patch of DriverUNV_R_SMDS_Mesh.cxx, without which the nodes are
// read past the end of the list. That crashes when the list is empty.
TEST_CASE("Skip a UNV element with too few nodes.", "[DriverUNV][patch]") {

    // One type of each shape, and the number of its nodes.
    struct Type { int id; int nodes; };
    const Type type = GENERATE(Type{91, 3}, Type{92, 6}, Type{94, 4}, Type{95, 8},
                               Type{111, 4}, Type{118, 10}, Type{112, 6}, Type{113, 15},
                               Type{115, 8}, Type{116, 20}, Type{312, 5},
                               Type{114, 13});
    const int missing = GENERATE(0, 1, 100);
    const int nodes = std::max(type.nodes - missing, 0);
    CAPTURE(type.id, nodes);

    std::vector<std::string> lines = {"    -1", "  2411"};
    for (int i = 1; i <= 20; ++i) {
        lines.push_back(std::to_string(i) + " 1 1 11");
        lines.push_back(std::to_string(i) + ".0 0.0 0.0");
    }
    lines.insert(lines.end(), {"    -1", "    -1", "  2412"});
    lines.push_back("1 " + std::to_string(type.id) + " 2 1 7 " + std::to_string(nodes));
    std::string labels;
    for (int i = 1; i <= nodes; ++i)
        labels += " " + std::to_string(i);
    lines.push_back(labels);
    // The element after it is read in any case.
    lines.insert(lines.end(), {"2 111 2 1 7 4", "1 2 3 4", "    -1"});

    TemporaryFile file("smesh_test_short_element.unv");
    writeLines(file, lines, "\n");

    SMESH_Gen gen;
    std::unique_ptr<SMESH_Mesh> mesh(gen.CreateMesh(true));
    mesh->UNVToMesh(file.name().c_str());

    REQUIRE(mesh->NbNodes() == 20);
    // Count the elements: their IDs change when one is skipped.
    REQUIRE(mesh->GetMeshDS()->GetMeshInfo().NbElements() == (missing == 0 ? 2 : 1));
    REQUIRE(mesh->NbTetras(ORDER_LINEAR) == (missing == 0 && type.id == 111 ? 2 : 1));
}

TEST_CASE("Read a UNV file without the end of its last dataset.", "[DriverUNV][Group]") {

    std::vector<std::string> lines = smallUNV;
    REQUIRE(lines.back() == "    -1");
    lines.pop_back();

    TemporaryFile file("smesh_test_cut.unv");
    writeLines(file, lines, "\n");

    SMESH_Gen gen;
    std::unique_ptr<SMESH_Mesh> mesh(gen.CreateMesh(true));
    mesh->UNVToMesh(file.name().c_str());

    REQUIRE(mesh->NbNodes() == 4);
    REQUIRE(mesh->NbTetras() == 1);
    REQUIRE(mesh->NbGroup() == 1);
}
