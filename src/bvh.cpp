#include "bvh.h"
#include <array>

namespace
{
constexpr std::size_t kMaxLeafSize = 4;
// Below this depth the tree is not split by cost any more: a node becomes a leaf, or, if it holds
// more primitives than a leaf can (65535), is halved, which takes at most 16 more levels for any
// 32-bit count. The traversal in shaders/scene.slang keeps at most 64 nodes to visit, one per
// level. No real scene comes close (the most skewed one tried was 37 deep).
constexpr int kMaxSplitDepth = 48;
constexpr int kBinCount = 16;
// What visiting an inner node costs relative to a ray-primitive test, for the SAH. Only the ratio
// matters. Measured with one tree over the whole scene: at 0.5 the tree split too eagerly and some
// scenes rendered 7 to 12% slower than at 1.
constexpr float kTraversalCost = 1.f;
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
	m_order.reserve(items.size());
	for (const BuildItem &item : items)
	{
		m_order.push_back(item.index);
	}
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

	// Callers only make a leaf of at most 0xFFFF primitives (the width of Node::count); larger
	// groups are split first.
	auto makeLeaf = [&]() {
		Node &node = m_nodes[nodeIndex];
		node.boxMin = box.min;
		node.boxMax = box.max;
		node.offset = static_cast<std::uint32_t>(begin);
		node.countAndAxis = static_cast<std::uint32_t>(count);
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
		// A leaf holds at most 65535 primitives; identical-centroid piles are split in halves.
		if (count > 0xFFFF)
		{
			const std::size_t middle = begin + count / 2;
			Node &node = m_nodes[nodeIndex];
			node.boxMin = box.min;
			node.boxMax = box.max;
			node.countAndAxis = 0;
			build(items, begin, middle, depth + 1);
			m_nodes[nodeIndex].offset = static_cast<std::uint32_t>(m_nodes.size());
			build(items, middle, end, depth + 1);
			return;
		}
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
		if (count <= 0xFFFF)
		{
			makeLeaf();
			return;
		}
		// Too many for a leaf but no useful split: fall through to a median split.
		bestSplit = -1;
	}

	std::size_t middle;
	if (bestSplit >= 0)
	{
		const auto split =
			std::partition(items.begin() + begin, items.begin() + end,
						   [&](const BuildItem &item) { return binOf(item) <= bestSplit; });
		middle = static_cast<std::size_t>(split - items.begin());
	}
	else
	{
		middle = begin + count / 2;
		std::nth_element(items.begin() + begin, items.begin() + middle, items.begin() + end,
						 [&](const BuildItem &a, const BuildItem &b) {
							 return a.centroid[axis] < b.centroid[axis];
						 });
	}

	Node &node = m_nodes[nodeIndex];
	node.boxMin = box.min;
	node.boxMax = box.max;
	node.countAndAxis = static_cast<std::uint32_t>(axis) << 16;
	build(items, begin, middle, depth + 1);
	m_nodes[nodeIndex].offset = static_cast<std::uint32_t>(m_nodes.size());
	build(items, middle, end, depth + 1);
}
