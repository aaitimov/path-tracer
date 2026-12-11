#include <doctest/doctest.h>
#include <array>
#include <sstream>
#include <stdexcept>
#include <string>
#include "obj.h"

namespace
{
ObjData parse(const std::string &text)
{
	std::istringstream in(text);
	return parseObj(in, "test.obj");
}

std::string errorOf(const std::string &text)
{
	try
	{
		parse(text);
	}
	catch (const std::runtime_error &e)
	{
		return e.what();
	}
	return "";
}
} // namespace

TEST_CASE("obj: a triangle")
{
	const ObjData d = parse("# comment\nv 0 0 0\nv 1 0 0\nv 0 1.5 -2\nf 1 2 3\n");
	REQUIRE(d.positions.size() == 3);
	CHECK(d.positions[2] == Vec3f(0.f, 1.5f, -2.f));
	REQUIRE(d.triangles.size() == 1);
	CHECK(d.triangles[0] == std::array<unsigned, 3>{0, 1, 2});
}

TEST_CASE("obj: corner formats v, v/vt, v//vn and v/vt/vn")
{
	const ObjData d = parse(
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvn 0 0 1\nf 1 2 3\nf 1/1 2/1 3/1\nf 1//1 2//1 3//1\nf 1/1/1 2/1/1 3/1/1\n");
	REQUIRE(d.triangles.size() == 4);
	for (const auto &t : d.triangles)
	{
		CHECK(t == std::array<unsigned, 3>{0, 1, 2});
	}
}

TEST_CASE("obj: a quad is fan-triangulated")
{
	const ObjData d = parse("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n");
	REQUIRE(d.triangles.size() == 2);
	CHECK(d.triangles[0] == std::array<unsigned, 3>{0, 1, 2});
	CHECK(d.triangles[1] == std::array<unsigned, 3>{0, 2, 3});
}

TEST_CASE("obj: negative indices count back from the latest vertex")
{
	const ObjData d = parse("v 0 0 0\nv 1 0 0\nv 0 1 0\nf -3 -2 -1\n");
	REQUIRE(d.triangles.size() == 1);
	CHECK(d.triangles[0] == std::array<unsigned, 3>{0, 1, 2});
}

TEST_CASE("obj: other statements, blank lines, CRLF and trailing comments are ignored")
{
	const ObjData d = parse(
		"mtllib a.mtl\r\no thing\r\ng group\r\ns off\r\n\r\nv 0 0 0 # origin\r\nv 1 0 0\r\nv 0 1 0\r\nusemtl red\r\nf 1 2 3\r\n");
	CHECK(d.positions.size() == 3);
	CHECK(d.triangles.size() == 1);
}

TEST_CASE("obj: the optional w coordinate of a vertex is accepted")
{
	const ObjData d = parse("v 1 2 3 1.0\n");
	REQUIRE(d.positions.size() == 1);
	CHECK(d.positions[0] == Vec3f(1.f, 2.f, 3.f));
}

TEST_CASE("obj: errors name the source and the line")
{
	const std::string e = errorOf("v 0 0 0\nv 1 0\n");
	CHECK(e.find("test.obj") != std::string::npos);
	CHECK(e.find("line 2") != std::string::npos);
}

TEST_CASE("obj: malformed input is rejected")
{
	CHECK_FALSE(errorOf("v 0 0 x\n").empty());			 // not a number
	CHECK_FALSE(errorOf("v 0 0 nan\n").empty());		 // not finite
	CHECK_FALSE(errorOf("v 0 0 0 1 2\n").empty());		 // too many numbers
	CHECK_FALSE(errorOf("v 0 0 0\nf 1 1\n").empty());	 // fewer than 3 corners
	CHECK_FALSE(errorOf("v 0 0 0\nf 1 1 2\n").empty());	 // index past the last vertex
	CHECK_FALSE(errorOf("v 0 0 0\nf 0 1 1\n").empty());	 // OBJ indices start at 1
	CHECK_FALSE(errorOf("v 0 0 0\nf -2 1 1\n").empty()); // negative index before the first vertex
	CHECK_FALSE(errorOf("v 0 0 0\nf 1 a 1\n").empty());	 // not an index
	CHECK_FALSE(errorOf("v 0 0 0\nf /1 1 1\n").empty()); // empty position index
	CHECK_FALSE(errorOf("v 0 0 0\nf 1 1 1x\n").empty()); // trailing characters
}

TEST_CASE("obj: an index too large for an integer is reported as out of range")
{
	CHECK(errorOf("v 0 0 0\nf 99999999999999999999 1 1\n").find("out of range") !=
		  std::string::npos);
}

TEST_CASE("obj: a face may only use vertices defined before it")
{
	CHECK_FALSE(errorOf("f 1 2 3\nv 0 0 0\nv 1 0 0\nv 0 1 0\n").empty());
}

TEST_CASE("obj: a missing file is an error that names the path")
{
	try
	{
		loadObjFile("/nonexistent/dir/model.obj");
		FAIL("expected an exception");
	}
	catch (const std::runtime_error &e)
	{
		CHECK(std::string(e.what()).find("/nonexistent/dir/model.obj") != std::string::npos);
	}
}

TEST_CASE("obj: usemtl names the material of the faces that follow")
{
	const ObjData d = parse("v 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\n"
							"f 1 2 3\n"
							"usemtl red\nf 1 2 3\nf 2 4 3\n"
							"usemtl blue\nf 1 2 3\n"
							"usemtl red\nf 1 2 4\n");
	REQUIRE(d.materialNames.size() == 2);
	CHECK(d.materialNames[0] == "red"); // in order of first use
	CHECK(d.materialNames[1] == "blue");
	REQUIRE(d.triangleMaterials.size() == d.triangles.size());
	const std::vector<int> expected = {ObjData::kNoMaterial, 0, 0, 1, 0};
	CHECK(d.triangleMaterials == expected);
}

TEST_CASE("obj: every triangle of a polygon gets the material of its face")
{
	const ObjData d = parse("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nusemtl wall\nf 1 2 3 4\n");
	REQUIRE(d.triangles.size() == 2);
	CHECK(d.triangleMaterials == std::vector<int>{0, 0});
}

TEST_CASE("obj: a material name may contain spaces, and usemtl needs a name")
{
	const ObjData d = parse("v 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl dark red\nf 1 2 3\n");
	REQUIRE(d.materialNames.size() == 1);
	CHECK(d.materialNames[0] == "dark red");
	CHECK(errorOf("usemtl\n").find("line 1") != std::string::npos);
}

TEST_CASE("obj: without usemtl no triangle has a material")
{
	const ObjData d = parse("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
	CHECK(d.materialNames.empty());
	CHECK(d.triangleMaterials == std::vector<int>{ObjData::kNoMaterial});
}

TEST_CASE("obj: a usemtl no face follows is not a material of the mesh")
{
	const ObjData d = parse(
		"v 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl unused\nusemtl used\nf 1 2 3\nusemtl at_the_end\n");
	REQUIRE(d.materialNames.size() == 1);
	CHECK(d.materialNames[0] == "used");
	CHECK(d.triangleMaterials == std::vector<int>{0});
}

TEST_CASE("obj: normals and texture coordinates, per corner")
{
	const ObjData d = parse("v 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\n"
							"vt 0.25 0.5\nvt 1\nvn 0 0 2\nvn 0 3 4\n"
							"f 1/1/2 2//1 3/2\nf 2 4 3\n");
	REQUIRE(d.normals.size() == 2);
	CHECK(d.normals[0] == Vec3f(0.f, 0.f, 1.f)); // made unit length
	CHECK(d.normals[1].y == doctest::Approx(0.6f));
	REQUIRE(d.texCoords.size() == 2);
	CHECK(d.texCoords[0] == TexCoord(0.25f, 0.5f));
	CHECK(d.texCoords[1] == TexCoord(1.f, 0.f)); // v defaults to 0
	REQUIRE(d.triangles.size() == 2);
	CHECK(d.triangleNormals[0] == std::array<int, 3>{1, 0, ObjData::kNone});
	CHECK(d.triangleTexCoords[0] == std::array<int, 3>{0, ObjData::kNone, 1});
	CHECK(d.triangleNormals[1] ==
		  std::array<int, 3>{ObjData::kNone, ObjData::kNone, ObjData::kNone});
}

TEST_CASE("obj: a polygon's triangles keep each corner's normal and texture coordinates")
{
	const ObjData d = parse("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvn 0 0 1\nvn 0 1 1\nvn 1 0 1\n"
							"vn 1 1 1\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
							"f 1/1/1 2/2/2 3/3/3 4/4/4\n");
	REQUIRE(d.triangles.size() == 2);
	CHECK(d.triangleNormals[1] == std::array<int, 3>{0, 2, 3});
	CHECK(d.triangleTexCoords[1] == std::array<int, 3>{0, 2, 3});
}

TEST_CASE("obj: bad normals, texture coordinates and their indices are rejected")
{
	const std::string tri = "v 0 0 0\nv 1 0 0\nv 0 1 0\n";
	CHECK(errorOf(tri + "vn 0 1\n").find("a normal needs 3 coordinates") != std::string::npos);
	CHECK(errorOf(tri + "vt\n").find("texture coordinates need") != std::string::npos);
	CHECK(errorOf(tri + "vt nan 0\n").find("not a finite number") != std::string::npos);
	CHECK(errorOf(tri + "vn 0 0 1\nf 1//2 2//1 3//1\n").find("normal index 2 is out of range") !=
		  std::string::npos);
	CHECK(errorOf(tri + "f 1/1 2/1 3/1\n").find("texture coordinate index 1 is out of range") !=
		  std::string::npos);
	CHECK(errorOf(tri + "f 1/ 2 3\n").find("has an empty texture coordinate index") !=
		  std::string::npos);
	CHECK(errorOf(tri + "vn 0 0 1\nf 1//x 2 3\n").find("is not a normal index") !=
		  std::string::npos);
	// Negative indices count back from the latest normal.
	const ObjData d = parse(tri + "vn 0 0 1\nvn 1 0 0\nf 1//-1 2//-2 3//-1\n");
	CHECK(d.triangleNormals[0] == std::array<int, 3>{1, 0, 1});
}

TEST_CASE("obj: a zero normal, as exporters write for degenerate faces, counts as none")
{
	const ObjData d = parse("v 0 0 0\nv 1 0 0\nv 0 1 0\nvn 0 0 0\nvn 0 0 1\nf 1//1 2//2 3//2\n");
	REQUIRE(d.triangles.size() == 1);
	CHECK(d.triangleNormals[0] == std::array<int, 3>{ObjData::kNone, 1, 1});
}
