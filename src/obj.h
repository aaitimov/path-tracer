#pragma once
#include <array>
#include <iosfwd>
#include <string>
#include <vector>
#include "geometry.h"

/* The geometry of a Wavefront OBJ file: shared vertex positions and triangles indexing into them.
 */
struct ObjData
{
	std::vector<Point3f> positions;
	std::vector<std::array<unsigned, 3>> triangles;

	/* The `usemtl` names that at least one face uses, in order of first use. */
	std::vector<std::string> materialNames;
	/* For each triangle, an index into materialNames, or kNoMaterial if no `usemtl` came before its
	 * face. */
	std::vector<int> triangleMaterials;
	static constexpr int kNoMaterial = -1;
};

/*
 * Parses OBJ text. Supported: `v x y z` and `f` with v, v/vt, v//vn or v/vt/vn corners (1-based, or
 * negative to count back from the latest vertex). Polygons with more than 3 corners are
 * fan-triangulated. `usemtl NAME` sets the material name of the faces that follow it (see
 * ObjData::triangleMaterials). Every other statement (vt, vn, o, g, s, mtllib, ...) and `#`
 * comments are ignored; the .mtl file itself is never read. Throws std::runtime_error, naming
 * `source` and the line, on malformed input.
 */
ObjData parseObj(std::istream &in, const std::string &source = "OBJ");

/* Reads and parses the file at `path`. Throws std::runtime_error if it cannot be opened or is
 * malformed. */
ObjData loadObjFile(const std::string &path);
