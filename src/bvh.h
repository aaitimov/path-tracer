#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>
#include "geometry.h"

/* An axis-aligned bounding box. */
struct Aabb
{
	Point3f min{std::numeric_limits<float>::infinity()};
	Point3f max{-std::numeric_limits<float>::infinity()};

	void grow(const Point3f &p)
	{
		min = glm::min(min, p);
		max = glm::max(max, p);
	}

	void grow(const Aabb &other)
	{
		min = glm::min(min, other.min);
		max = glm::max(max, other.max);
	}

	Point3f centroid() const
	{
		return (min + max) * 0.5f;
	}

	float surfaceArea() const
	{
		const Vec3f d = max - min;
		return 2.f * (d.x * d.y + d.y * d.z + d.z * d.x);
	}
};

/* (See docs/techniques.md for the BVH and the surface area heuristic, with reading.)
 *
 * A bounding volume hierarchy over a list of primitives, each given only by its bounding box.
 *
 * It is built top-down as a binary tree with the surface area heuristic (SAH): at each node the
 * primitives are split where the expected cost of tracing a ray through the two halves is lowest.
 * Then inner nodes whose box is nearly their parent's are removed, which leaves nodes with 2 to
 * about 8 children (see kCollapseRatio in bvh.cpp). A ray that misses a node's box skips
 * everything below it.
 *
 * The tree knows nothing about what the primitives are; the traversal, with the real intersection
 * tests, is in shaders/scene.slang. */
class Bvh
{
public:
	/* 32 bytes, the layout of BvhNode in shaders/scene.slang (checked in src/shaders.cpp). The
	 * nodes are in depth-first order: an inner node is followed by its first child's subtree, then
	 * the next child's, and so on, and its `offset` is the index just past its whole subtree (the
	 * traversal needs no stack; see shaders/scene.slang). A leaf has `count` > 0 primitives,
	 * starting at `offset` in order(). The scene stores its triangles in that order, so a leaf's
	 * are at `offset` in the scene's array (Scene::updateBvh). */
	struct Node
	{
		Point3f boxMin;
		std::uint32_t offset;
		Point3f boxMax;
		std::uint32_t count; // primitives in a leaf; 0 for an inner node
	};

private:
	std::vector<Node> m_nodes;
	std::vector<std::uint32_t> m_order; // primitive indices, grouped by leaf
	int m_depth = 0; // levels of nodes below the root at the deepest leaf, plus 1

	struct BuildItem;
	void build(std::vector<BuildItem> &items, std::size_t begin, std::size_t end, int depth);
	void collapse();

public:
	Bvh() = default;

	/* `bounds[i]` is the box of primitive i. The boxes must already include any tolerance the
	 * intersection test has. */
	explicit Bvh(const std::vector<Aabb> &bounds);

	/* The tree as flat arrays, which the ray queries in shaders/scene.slang walk. */
	const std::vector<Node> &nodes() const
	{
		return m_nodes;
	}

	const std::vector<std::uint32_t> &order() const
	{
		return m_order;
	}

	/* The number of nodes on the longest path from the root to a leaf (0 for an empty tree). */
	int depth() const
	{
		return m_depth;
	}

	std::size_t nodeCount() const
	{
		return m_nodes.size();
	}
};
