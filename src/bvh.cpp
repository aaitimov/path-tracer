#include "bvh.h"
#include <algorithm>
#include <array>

namespace
{
// A leaf holds at most this many primitives (the SAH may stop earlier). Measured on an M1 against
// 4: the sunlit room renders 13% faster on the GPU, other scenes about the same; 1 and 8 were no
// better.
constexpr std::size_t kMaxLeafSize = 2;
// Below this depth the tree is not split any more: a node becomes a leaf. It keeps the recursion of
// the build shallow, whatever the input (boxes spaced exponentially along a line would otherwise
// make the tree as deep as there are boxes). No real scene comes close (the most skewed one tried
// was 37 deep).
constexpr int kMaxSplitDepth = 48;
constexpr int kBinCount = 16;
// What visiting an inner node costs relative to a ray-primitive test, for the SAH. Only the ratio
// matters. Measured with one tree over the whole scene: at 0.5 the tree split too eagerly and some
// scenes rendered 7 to 12% slower than at 1.
constexpr float kTraversalCost = 1.f;
// After the build, an inner node whose box has more than this share of its parent's surface area is
// removed, and its children become its parent's: a ray that enters the parent nearly always enters
// it too, so testing its box is mostly wasted. That leaves a tree of mixed width (2 to about 8
// children). Measured on an M1 (GPU): 0.2 to 0.6 all help, 0.5 most, by 10 to 18% (Cornell, the
// teapot, the sunlit room, Sponza); the CPU gains 3 to 11%. The traversal is unchanged: it never
// relied on a node having two children.
constexpr float kCollapseRatio = 0.5f;
} // namespace

struct Bvh::BuildItem
{
	Aabb box;
	Point3f centroid;
	std::uint32_t index;
};

Bvh::Bvh(const std::vector<Aabb> &bounds)
{
	if (bounds.empty())
	{
		return;
	}
	std::vector<BuildItem> items;
	items.reserve(bounds.size());
	for (std::size_t i = 0; i < bounds.size(); ++i)
	{
		items.push_back({bounds[i], bounds[i].centroid(), static_cast<std::uint32_t>(i)});
	}
	m_nodes.reserve(2 * bounds.size());
	build(items, 0, items.size(), 1);
	collapse();
	m_order.reserve(items.size());
	for (const BuildItem &item : items)
	{
		m_order.push_back(item.index);
	}
}

// Removes inner nodes that hardly cull (kCollapseRatio). The nodes stay in depth-first order, so a
// removed node's children simply follow its parent's earlier children; the subtree ends (`offset`)
// are remapped to the new indices.
void Bvh::collapse()
{
	const std::size_t n = m_nodes.size();
	const auto area = [&](std::size_t i) {
		Aabb box;
		box.grow(m_nodes[i].boxMin);
		box.grow(m_nodes[i].boxMax);
		return box.surfaceArea();
	};
	// The end of node i's subtree: a leaf is its own.
	const auto end = [&](std::size_t i) {
		return m_nodes[i].count > 0 ? i + 1 : static_cast<std::size_t>(m_nodes[i].offset);
	};
	std::vector<char> keep(n, 1);
	// The nearest kept ancestor of each node on the path from the root to the current one.
	std::vector<std::size_t> ancestors;
	for (std::size_t i = 0; i < n; ++i)
	{
		while (!ancestors.empty() && i >= end(ancestors.back()))
		{
			ancestors.pop_back();
		}
		if (!ancestors.empty() && m_nodes[i].count == 0 &&
			area(i) > kCollapseRatio * area(ancestors.back()))
		{
			keep[i] = 0;
			continue;
		}
		ancestors.push_back(i);
	}
	// newIndex[i]: the new index of the first kept node at or after i.
	std::vector<std::uint32_t> newIndex(n + 1);
	std::uint32_t kept = 0;
	for (std::size_t i = 0; i < n; ++i)
	{
		newIndex[i] = kept;
		kept += keep[i];
	}
	newIndex[n] = kept;
	std::vector<Node> nodes;
	nodes.reserve(kept);
	for (std::size_t i = 0; i < n; ++i)
	{
		if (keep[i])
		{
			Node node = m_nodes[i];
			if (node.count == 0)
			{
				node.offset = newIndex[node.offset];
			}
			nodes.push_back(node);
		}
	}
	m_nodes = std::move(nodes);
}

// Builds the subtree for items[begin, end) and appends its nodes to m_nodes (the node for this
// range first, then its left subtree, then its right subtree). Reorders the range so that each leaf
// covers a contiguous run of it.
void Bvh::build(std::vector<BuildItem> &items, std::size_t begin, std::size_t end, int depth)
{
	m_depth = std::max(m_depth, depth);
	const std::size_t nodeIndex = m_nodes.size();
	m_nodes.emplace_back();

	Aabb box;
	Aabb centroidBox;
	for (std::size_t i = begin; i < end; ++i)
	{
		box.grow(items[i].box);
		centroidBox.grow(items[i].centroid);
	}
	const std::size_t count = end - begin;

	auto makeLeaf = [&]() {
		Node &node = m_nodes[nodeIndex];
		node.boxMin = box.min;
		node.boxMax = box.max;
		node.offset = static_cast<std::uint32_t>(begin);
		node.count = static_cast<std::uint32_t>(count);
	};

	// The split axis is the one the centroids spread over most.
	const Vec3f extent = centroidBox.max - centroidBox.min;
	int axis = 0;
	if (extent.y > extent[axis])
	{
		axis = 1;
	}
	if (extent.z > extent[axis])
	{
		axis = 2;
	}

	// All centroids in one place: no split can separate them. Or the tree is deep enough.
	if (count == 1 || !(extent[axis] > 0.f) || depth >= kMaxSplitDepth)
	{
		makeLeaf();
		return;
	}

	// Binned SAH: sort the primitives into kBinCount bins along the axis by centroid, then price
	// every boundary between bins as (area of left box * left count + area of right box * right
	// count).
	struct Bin
	{
		Aabb box;
		std::size_t count = 0;
	};
	std::array<Bin, kBinCount> bins;
	const float scale = kBinCount / extent[axis];
	auto binOf = [&](const BuildItem &item) {
		const int bin = static_cast<int>((item.centroid[axis] - centroidBox.min[axis]) * scale);
		return std::min(bin, kBinCount - 1);
	};
	for (std::size_t i = begin; i < end; ++i)
	{
		Bin &bin = bins[binOf(items[i])];
		bin.box.grow(items[i].box);
		++bin.count;
	}

	std::array<float, kBinCount - 1> leftArea;
	std::array<std::size_t, kBinCount - 1> leftCount;
	Aabb running;
	std::size_t runningCount = 0;
	for (int i = 0; i < kBinCount - 1; ++i)
	{
		running.grow(bins[i].box);
		runningCount += bins[i].count;
		leftArea[i] = runningCount > 0 ? running.surfaceArea() : 0.f;
		leftCount[i] = runningCount;
	}
	float bestCost = std::numeric_limits<float>::infinity();
	int bestSplit = -1;
	running = Aabb();
	runningCount = 0;
	for (int i = kBinCount - 1; i > 0; --i)
	{
		running.grow(bins[i].box);
		runningCount += bins[i].count;
		const std::size_t left = leftCount[i - 1];
		if (left == 0 || runningCount == 0)
		{
			continue;
		}
		const float cost = leftArea[i - 1] * static_cast<float>(left) +
						   running.surfaceArea() * static_cast<float>(runningCount);
		if (cost < bestCost)
		{
			bestCost = cost;
			bestSplit = i - 1;
		}
	}

	// Splitting must beat keeping the primitives together (then each is tested for every ray that
	// enters the box).
	const float leafCost = static_cast<float>(count);
	const float splitCost = kTraversalCost + bestCost / box.surfaceArea();
	if (bestSplit < 0 || (count <= kMaxLeafSize && splitCost >= leafCost))
	{
		makeLeaf();
		return;
	}

	const auto split =
		std::partition(items.begin() + begin, items.begin() + end,
					   [&](const BuildItem &item) { return binOf(item) <= bestSplit; });
	const auto middle = static_cast<std::size_t>(split - items.begin());

	Node &node = m_nodes[nodeIndex];
	node.boxMin = box.min;
	node.boxMax = box.max;
	node.count = 0;
	build(items, begin, middle, depth + 1);
	build(items, middle, end, depth + 1);
	// Just past the right child's subtree, which is where a ray that misses this node goes on.
	m_nodes[nodeIndex].offset = static_cast<std::uint32_t>(m_nodes.size());
}
