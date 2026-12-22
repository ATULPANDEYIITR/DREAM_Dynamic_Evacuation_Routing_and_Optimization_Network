#ifndef DREAM_MIN_COST_FLOW_HPP
#define DREAM_MIN_COST_FLOW_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <stdexcept>
#include <utility>
#include <vector>

namespace dream {
namespace detail {

// Successive shortest augmenting paths with Johnson potentials.
// Original edge costs must be non-negative; capacities and returned flows are integral.
class MinCostFlow {
public:
    struct Edge {
        std::size_t to;
        std::size_t reverse_index;
        std::int64_t residual_capacity;
        long double cost;
    };

    struct FlowSummary {
        std::int64_t amount{0};
    };

    explicit MinCostFlow(std::size_t node_count)
        : adjacency_(node_count), forward_edges_(node_count) {}

    void addEdge(std::size_t from, std::size_t to, std::int64_t capacity, long double cost) {
        if (from >= adjacency_.size() || to >= adjacency_.size() || from == to) {
            throw std::invalid_argument("invalid min-cost flow edge endpoints");
        }
        if (capacity <= 0 || !std::isfinite(cost) || cost < 0.0L) {
            throw std::invalid_argument("invalid min-cost flow edge capacity or cost");
        }

        const std::size_t forward_index = adjacency_[from].size();
        const std::size_t reverse_index = adjacency_[to].size();
        adjacency_[from].push_back({to, reverse_index, capacity, cost});
        adjacency_[to].push_back({from, forward_index, 0, -cost});
        forward_edges_[from].push_back(forward_index);
    }

    // Add one undirected road using a single shared-capacity central arc.
    // gadget_in and gadget_out must be distinct, preallocated graph nodes.
    void addUndirectedCapacityEdge(std::size_t from, std::size_t to,
                                   std::size_t gadget_in, std::size_t gadget_out,
                                   std::int64_t capacity, long double cost) {
        addEdge(from, gadget_in, capacity, 0.0L);
        addEdge(to, gadget_in, capacity, 0.0L);
        addEdge(gadget_in, gadget_out, capacity, cost);
        addEdge(gadget_out, from, capacity, 0.0L);
        addEdge(gadget_out, to, capacity, 0.0L);
    }

    FlowSummary sendMaximumFlow(std::size_t source, std::size_t sink, std::int64_t flow_limit) {
        if (source >= adjacency_.size() || sink >= adjacency_.size() ||
            source == sink || flow_limit < 0) {
            throw std::invalid_argument("invalid min-cost flow terminals or flow limit");
        }

        const std::size_t node_count = adjacency_.size();
        const long double infinity = std::numeric_limits<long double>::infinity();
        constexpr long double epsilon = 1e-12L;
        std::vector<long double> potential(node_count, 0.0L);
        FlowSummary summary;

        while (summary.amount < flow_limit) {
            std::vector<long double> distance(node_count, infinity);
            std::vector<std::size_t> previous_node(node_count, node_count);
            std::vector<std::size_t> previous_edge(node_count, 0U);
            using QueueEntry = std::pair<long double, std::size_t>;
            std::priority_queue<QueueEntry, std::vector<QueueEntry>, std::greater<QueueEntry>> queue;

            distance[source] = 0.0L;
            queue.push({0.0L, source});

            while (!queue.empty()) {
                const auto [current_distance, current] = queue.top();
                queue.pop();
                if (current_distance > distance[current] + epsilon) {
                    continue;
                }

                for (std::size_t edge_index = 0; edge_index < adjacency_[current].size(); ++edge_index) {
                    const Edge& edge = adjacency_[current][edge_index];
                    if (edge.residual_capacity <= 0) {
                        continue;
                    }

                    long double reduced_cost = edge.cost + potential[current] - potential[edge.to];
                    if (reduced_cost < 0.0L && reduced_cost >= -epsilon) {
                        reduced_cost = 0.0L;
                    }
                    if (reduced_cost < 0.0L) {
                        throw std::logic_error("min-cost flow produced a negative reduced edge cost");
                    }

                    const long double candidate = current_distance + reduced_cost;
                    if (std::isfinite(candidate) && candidate + epsilon < distance[edge.to]) {
                        distance[edge.to] = candidate;
                        previous_node[edge.to] = current;
                        previous_edge[edge.to] = edge_index;
                        queue.push({candidate, edge.to});
                    }
                }
            }

            if (!std::isfinite(distance[sink])) {
                break;
            }

            for (std::size_t index = 0; index < node_count; ++index) {
                if (std::isfinite(distance[index])) {
                    potential[index] += distance[index];
                }
            }

            std::int64_t augment = flow_limit - summary.amount;
            for (std::size_t current = sink; current != source; current = previous_node[current]) {
                if (previous_node[current] == node_count) {
                    throw std::logic_error("min-cost flow path reconstruction failed");
                }
                const Edge& edge = adjacency_[previous_node[current]][previous_edge[current]];
                augment = std::min(augment, edge.residual_capacity);
            }
            if (augment <= 0) {
                throw std::logic_error("min-cost flow found a zero-capacity augmenting path");
            }

            for (std::size_t current = sink; current != source; current = previous_node[current]) {
                const std::size_t from = previous_node[current];
                const std::size_t edge_index = previous_edge[current];
                const std::size_t to = adjacency_[from][edge_index].to;
                const std::size_t reverse_index = adjacency_[from][edge_index].reverse_index;
                adjacency_[from][edge_index].residual_capacity -= augment;
                adjacency_[to][reverse_index].residual_capacity += augment;
            }
            summary.amount += augment;
        }

        return summary;
    }

    const std::vector<std::size_t>& forwardEdgesFrom(std::size_t node) const {
        return forward_edges_.at(node);
    }

    const Edge& edgeAt(std::size_t from, std::size_t edge_index) const {
        return adjacency_.at(from).at(edge_index);
    }

    std::int64_t flowOn(std::size_t from, std::size_t edge_index) const {
        const Edge& edge = edgeAt(from, edge_index);
        return adjacency_.at(edge.to).at(edge.reverse_index).residual_capacity;
    }

    void consumeFlow(std::size_t from, std::size_t edge_index, std::int64_t amount) {
        Edge& edge = adjacency_.at(from).at(edge_index);
        const std::size_t to = edge.to;
        const std::size_t reverse_index = edge.reverse_index;
        if (amount <= 0 || adjacency_.at(to).at(reverse_index).residual_capacity < amount) {
            throw std::logic_error("cannot consume more flow than an edge carries");
        }
        edge.residual_capacity += amount;
        adjacency_[to][reverse_index].residual_capacity -= amount;
    }

private:
    std::vector<std::vector<Edge>> adjacency_;
    std::vector<std::vector<std::size_t>> forward_edges_;
};

}  // namespace detail
}  // namespace dream

#endif  // DREAM_MIN_COST_FLOW_HPP
