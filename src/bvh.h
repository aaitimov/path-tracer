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
 * It is a binary tree built top-down with the surface area heuristic (SAH): at each node the
 * primitives are split where the expected cost of tracing a ray through the two halves is lowest.
 * A ray that misses a node's box skips everything below it.
 *
 * The tree knows nothing about what the primitives are. Traversal hands the index of each
 * candidate primitive (one whose leaf box the ray enters) to a callback, which does the real
 * intersection test. */
class Bvh
{
private:
	// 32 bytes. An inner node has its left child right after it (index + 1) and `offset` is the
	// index of the right child. A leaf has `count` > 0 primitives, starting at `offset` in
	// m_order.
	struct Node
	{
		Aabb box;
		std::uint32_t offset;
		std::uint16_t count;
		std::uint16_t axis; // the axis an inner node was split on
	};

	std::vector<Node> m_nodes;
	std::vector<std::uint32_t> m_order; // primitive indices, grouped by leaf

	struct BuildItem;
	void build(std::vector<BuildItem> &items, std::size_t begin, std::size_t end);

public:
	Bvh() = default;

	/* `bounds[i]` is the box of primitive i. The boxes must already include any tolerance the
	 * intersection test has. */
	explicit Bvh(const std::vector<Aabb> &bounds);

	// TRIAL: the tree as flat arrays, for upload to a GPU.
	const std::vector<Node> &nodes() const
	{
		return m_nodes;
	}
	const std::vector<std::uint32_t> &order() const
	{
		return m_order;
	}

	std::size_t nodeCount() const
	{
		return m_nodes.size();
	}

	/* Visits the primitives whose leaf box the ray enters at a distance in [0, tMax], nearest
	 * boxes first. `visit(primitive, tMax)` returns true to stop the traversal (for shadow rays)
	 * and may lower `tMax` to the distance of the hit it found, which prunes everything farther
	 * away. Primitives are not visited in index order; a caller that needs the lowest index among
	 * equally distant hits has to compare indices itself. */
	template <class Visit> void traverse(const Ray &ray, float tMax, Visit &&visit) const
	{
		if (m_nodes.empty())
		{
			return;
		}
		const Vec3f invDirection = 1.f / ray.direction;
		const bool negative[3] = {invDirection.x < 0.f, invDirection.y < 0.f, invDirection.z < 0.f};

		std::uint32_t stack[64];
		int top = 0;
		std::uint32_t current = 0;
		while (true)
		{
			const Node &node = m_nodes[current];
			if (enters(node.box, ray, invDirection, tMax))
			{
				if (node.count > 0)
				{
					for (std::uint32_t i = 0; i < node.count; ++i)
					{
						if (visit(m_order[node.offset + i], tMax))
						{
							return;
						}
					}
				}
				else
				{
					// Look at the child on the ray's side of the split first: a hit there lowers
					// tMax and often lets the far child be skipped.
					if (negative[node.axis])
					{
						stack[top++] = current + 1;
						current = node.offset;
					}
					else
					{
						stack[top++] = node.offset;
						++current;
					}
					continue;
				}
			}
			if (top == 0)
			{
				return;
			}
			current = stack[--top];
		}
	}

private:
	/* The slab test. A NaN only arises as 0 * infinity, for a ray that is parallel to a slab and
	 * starts exactly on one of its faces. std::min and std::max then drop that slab's bound.
	 * Such rays are a measure-zero case, and the boxes are padded anyway. */
	static bool enters(const Aabb &box, const Ray &ray, const Vec3f &invDirection, float tMax)
	{
		float tNear = 0.f;
		float tFar = tMax;
		for (int axis = 0; axis < 3; ++axis)
		{
			const float t1 = (box.min[axis] - ray.origin[axis]) * invDirection[axis];
			const float t2 = (box.max[axis] - ray.origin[axis]) * invDirection[axis];
			tNear = std::max(tNear, std::min(t1, t2));
			tFar = std::min(tFar, std::max(t1, t2));
		}
		return tNear <= tFar;
	}
};
