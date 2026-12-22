#include "evacuation.hpp"
#include "min_cost_flow.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iomanip>
#include <limits>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace dream {
namespace {

constexpr double kEpsilon = 1e-9;

std::pair<std::string, std::string> canonicalRoadKey(const std::string& first,
                                                      const std::string& second) {
    return first < second ? std::make_pair(first, second) : std::make_pair(second, first);
}

NodeType parseNodeType(const std::string& value) {
    if (value == "ORIGIN") {
        return NodeType::Origin;
    }
    if (value == "INTERSECTION") {
        return NodeType::Intersection;
    }
    if (value == "SHELTER") {
        return NodeType::Shelter;
    }
    throw std::invalid_argument("node type must be ORIGIN, INTERSECTION, or SHELTER");
}


}  // namespace

void Network::addNode(const Node& node) {
    if (node.id.empty()) {
        throw std::invalid_argument("node ID cannot be empty");
    }
    if (node.name.empty()) {
        throw std::invalid_argument("node name cannot be empty");
    }
    if (node_index_.count(node.id) != 0U) {
        throw std::invalid_argument("duplicate node ID: " + node.id);
    }

    switch (node.type) {
        case NodeType::Origin:
            if (node.demand <= 0 || node.shelter_capacity != 0) {
                throw std::invalid_argument("an ORIGIN requires positive demand and zero shelter capacity: " + node.id);
            }
            break;
        case NodeType::Intersection:
            if (node.demand != 0 || node.shelter_capacity != 0) {
                throw std::invalid_argument("an INTERSECTION must have zero demand and zero shelter capacity: " + node.id);
            }
            break;
        case NodeType::Shelter:
            if (node.demand != 0 || node.shelter_capacity <= 0) {
                throw std::invalid_argument("a SHELTER requires positive capacity and zero demand: " + node.id);
            }
            break;
    }

    const std::size_t index = nodes_.size();
    node_index_.emplace(node.id, index);
    nodes_.push_back(node);
    adjacency_.emplace_back();
}

void Network::addRoad(const Road& road) {
    const auto from_it = node_index_.find(road.from);
    const auto to_it = node_index_.find(road.to);
    if (from_it == node_index_.end() || to_it == node_index_.end()) {
        throw std::invalid_argument("road references an unknown node: " + road.from + " -> " + road.to);
    }
    if (road.from == road.to) {
        throw std::invalid_argument("road endpoints must be different: " + road.from);
    }
    if (!std::isfinite(road.travel_minutes) || road.travel_minutes <= 0.0) {
        throw std::invalid_argument("road travel time must be finite and greater than zero");
    }
    if (road.capacity <= 0) {
        throw std::invalid_argument("road capacity must be greater than zero");
    }
    if (!std::isfinite(road.congestion_factor) || road.congestion_factor < 1.0) {
        throw std::invalid_argument("congestion factor must be finite and at least 1.0");
    }
    if (road.travel_minutes > std::numeric_limits<double>::max() / road.congestion_factor) {
        throw std::invalid_argument("effective road travel time overflows the supported numeric range");
    }

    const auto key = canonicalRoadKey(road.from, road.to);
    if (road_index_.count(key) != 0U) {
        throw std::invalid_argument("duplicate road between " + road.from + " and " + road.to);
    }

    const std::size_t index = roads_.size();
    road_index_.emplace(key, index);
    roads_.push_back(road);
    adjacency_[from_it->second].push_back(index);
    adjacency_[to_it->second].push_back(index);

    const auto sort_adjacency = [this](std::size_t node_index) {
        auto& entries = adjacency_[node_index];
        std::sort(entries.begin(), entries.end(), [this, node_index](std::size_t left, std::size_t right) {
            const std::size_t left_other = otherEndpoint(left, node_index);
            const std::size_t right_other = otherEndpoint(right, node_index);
            return nodes_[left_other].id < nodes_[right_other].id;
        });
    };
    sort_adjacency(from_it->second);
    sort_adjacency(to_it->second);
}

const std::vector<std::size_t>& Network::incidentRoads(std::size_t node_index) const {
    return adjacency_.at(node_index);
}

std::size_t Network::otherEndpoint(std::size_t road_index, std::size_t node_index) const {
    const Road& road = roads_.at(road_index);
    const auto from_it = node_index_.find(road.from);
    const auto to_it = node_index_.find(road.to);
    if (from_it == node_index_.end() || to_it == node_index_.end()) {
        throw std::logic_error("network contains a road with a missing endpoint");
    }
    if (from_it->second == node_index) {
        return to_it->second;
    }
    if (to_it->second == node_index) {
        return from_it->second;
    }
    throw std::logic_error("road is not connected to the requested node");
}

std::size_t Network::findRoad(const std::string& from, const std::string& to) const {
    const auto found = road_index_.find(canonicalRoadKey(from, to));
    if (found == road_index_.end()) {
        throw std::invalid_argument("unknown road: " + from + " <-> " + to);
    }
    return found->second;
}

void Network::setRoadOpen(const std::string& from, const std::string& to, bool open) {
    roads_.at(findRoad(from, to)).open = open;
}

void Network::setCongestion(const std::string& from, const std::string& to, double factor) {
    if (!std::isfinite(factor) || factor < 1.0) {
        throw std::invalid_argument("congestion factor must be finite and at least 1.0");
    }
    Road& road = roads_.at(findRoad(from, to));
    if (road.travel_minutes > std::numeric_limits<double>::max() / factor) {
        throw std::invalid_argument("effective road travel time overflows the supported numeric range");
    }
    road.congestion_factor = factor;
}

EvacuationResult Network::planEvacuation() const {
    EvacuationResult result;
    const std::size_t physical_node_count = nodes_.size();
    std::vector<std::size_t> origins;
    std::vector<std::size_t> shelters;

    for (std::size_t index = 0; index < physical_node_count; ++index) {
        const Node& node = nodes_[index];
        if (node.type == NodeType::Origin) {
            origins.push_back(index);
            if (result.total_demand > std::numeric_limits<std::int64_t>::max() - node.demand) {
                throw std::overflow_error("total evacuation demand exceeds the supported range");
            }
            result.total_demand += node.demand;
        } else if (node.type == NodeType::Shelter) {
            shelters.push_back(index);
        }
    }

    std::sort(origins.begin(), origins.end(), [this](std::size_t left, std::size_t right) {
        return nodes_[left].id < nodes_[right].id;
    });
    std::sort(shelters.begin(), shelters.end(), [this](std::size_t left, std::size_t right) {
        return nodes_[left].id < nodes_[right].id;
    });

    const std::size_t source = physical_node_count + roads_.size() * 2U;
    const std::size_t sink = source + 1U;
    detail::MinCostFlow flow(sink + 1U);
    std::vector<std::size_t> road_for_out_node(sink + 1U, roads_.size());

    for (std::size_t road_index = 0; road_index < roads_.size(); ++road_index) {
        const Road& road = roads_[road_index];
        if (!road.open) {
            continue;
        }

        const std::size_t from_index = node_index_.at(road.from);
        const std::size_t to_index = node_index_.at(road.to);
        const std::size_t gadget_in = physical_node_count + road_index * 2U;
        const std::size_t gadget_out = gadget_in + 1U;
        const long double travel_cost =
            static_cast<long double>(road.travel_minutes) * static_cast<long double>(road.congestion_factor);
        const long double half_cost = travel_cost / 2.0L;

        road_for_out_node[gadget_out] = road_index;

        // One central arc enforces the same capacity in both directions.
        flow.addEdge(from_index, gadget_in, road.capacity, half_cost);
        flow.addEdge(to_index, gadget_in, road.capacity, half_cost);
        flow.addEdge(gadget_in, gadget_out, road.capacity, 0.0L);
        flow.addEdge(gadget_out, from_index, road.capacity, half_cost);
        flow.addEdge(gadget_out, to_index, road.capacity, half_cost);
    }

    std::map<std::string, std::int64_t> served_by_origin;
    for (const std::size_t origin_index : origins) {
        const Node& origin = nodes_[origin_index];
        flow.addEdge(source, origin_index, origin.demand, 0.0L);
        served_by_origin.emplace(origin.id, 0);
    }
    for (const std::size_t shelter_index : shelters) {
        flow.addEdge(shelter_index, sink, nodes_[shelter_index].shelter_capacity, 0.0L);
    }

    const detail::MinCostFlow::FlowSummary summary =
        flow.sendMaximumFlow(source, sink, result.total_demand);
    result.evacuated = summary.amount;

    // Decompose the final integral flow only after all augmentations have settled.
    // This preserves assignments that require rerouting an earlier augmentation.
    while (true) {
        const std::size_t graph_node_count = sink + 1U;
        std::vector<std::size_t> parent_node(graph_node_count, graph_node_count);
        std::vector<std::size_t> parent_edge(graph_node_count, 0U);
        std::queue<std::size_t> pending;
        parent_node[source] = source;
        pending.push(source);

        while (!pending.empty() && parent_node[sink] == graph_node_count) {
            const std::size_t current = pending.front();
            pending.pop();
            for (const std::size_t edge_index : flow.forwardEdgesFrom(current)) {
                if (flow.flowOn(current, edge_index) <= 0) {
                    continue;
                }
                const std::size_t next = flow.edgeAt(current, edge_index).to;
                if (parent_node[next] != graph_node_count) {
                    continue;
                }
                parent_node[next] = current;
                parent_edge[next] = edge_index;
                pending.push(next);
            }
        }

        if (parent_node[sink] == graph_node_count) {
            break;
        }

        std::vector<std::pair<std::size_t, std::size_t>> path_edges;
        std::int64_t assignable = std::numeric_limits<std::int64_t>::max();
        for (std::size_t current = sink; current != source; current = parent_node[current]) {
            const std::size_t previous = parent_node[current];
            const std::size_t edge_index = parent_edge[current];
            assignable = std::min(assignable, flow.flowOn(previous, edge_index));
            path_edges.push_back({previous, edge_index});
        }
        std::reverse(path_edges.begin(), path_edges.end());
        if (assignable <= 0 || path_edges.empty()) {
            throw std::logic_error("could not decompose the optimized evacuation flow");
        }

        RouteAllocation allocation;
        long double travel_minutes = 0.0L;
        for (const auto& step : path_edges) {
            const std::size_t from = step.first;
            const std::size_t to = flow.edgeAt(from, step.second).to;
            if (to < physical_node_count) {
                allocation.path.push_back(nodes_[to].id);
            }
            if (from >= physical_node_count && from < source &&
                ((from - physical_node_count) % 2U) == 1U) {
                const std::size_t road_index = road_for_out_node[from];
                if (road_index >= roads_.size()) {
                    throw std::logic_error("optimized route references an unknown road");
                }
                const Road& road = roads_[road_index];
                travel_minutes += static_cast<long double>(road.travel_minutes) *
                                  static_cast<long double>(road.congestion_factor);
            }
        }

        if (allocation.path.size() < 2U) {
            throw std::logic_error("optimized flow did not produce an origin-to-shelter route");
        }
        allocation.origin_id = allocation.path.front();
        allocation.shelter_id = allocation.path.back();
        allocation.people = assignable;
        if (!std::isfinite(travel_minutes) ||
            travel_minutes > static_cast<long double>(std::numeric_limits<double>::max())) {
            throw std::overflow_error("optimized route travel time exceeds the supported range");
        }
        allocation.travel_minutes = static_cast<double>(travel_minutes);

        const auto served = served_by_origin.find(allocation.origin_id);
        if (served == served_by_origin.end() ||
            served->second > std::numeric_limits<std::int64_t>::max() - assignable) {
            throw std::logic_error("optimized route does not begin at a valid origin");
        }
        served->second += assignable;
        result.allocations.push_back(std::move(allocation));

        for (const auto& step : path_edges) {
            flow.consumeFlow(step.first, step.second, assignable);
        }
    }

    std::int64_t decomposed_total = 0;
    for (const auto& allocation : result.allocations) {
        if (decomposed_total > std::numeric_limits<std::int64_t>::max() - allocation.people) {
            throw std::overflow_error("decomposed evacuation flow exceeds the supported range");
        }
        decomposed_total += allocation.people;
    }
    if (decomposed_total != result.evacuated) {
        throw std::logic_error("optimized evacuation flow could not be fully decomposed");
    }

    for (const std::size_t origin_index : origins) {
        const Node& origin = nodes_[origin_index];
        const std::int64_t served = served_by_origin.at(origin.id);
        if (served > origin.demand) {
            throw std::logic_error("optimized evacuation flow exceeded an origin's demand");
        }
        if (served < origin.demand) {
            result.unserved_demand.emplace(origin.id, origin.demand - served);
        }
    }

    return result;
}
Network loadScenario(std::istream& input, const std::string& source_name) {
    Network network;
    std::string line;
    std::size_t line_number = 0;
    bool has_origin = false;
    bool has_shelter = false;

    while (std::getline(input, line)) {
        ++line_number;
        std::istringstream parser(line);
        std::string record_type;
        if (!(parser >> record_type) || record_type.front() == '#') {
            continue;
        }

        try {
            if (record_type == "NODE") {
                Node node;
                std::string type;
                if (!(parser >> node.id)) {
                    throw std::invalid_argument("expected: NODE id \"name\" TYPE demand shelter_capacity");
                }
                parser >> std::ws;
                if (parser.peek() != '"') {
                    throw std::invalid_argument("node display name must be enclosed in double quotes");
                }
                if (!(parser >> std::quoted(node.name) >> type >> node.demand >> node.shelter_capacity)) {
                    throw std::invalid_argument("expected: NODE id \"name\" TYPE demand shelter_capacity");
                }
                std::string extra;
                if (parser >> extra) {
                    throw std::invalid_argument("unexpected data after NODE record");
                }
                node.type = parseNodeType(type);
                network.addNode(node);
                has_origin = has_origin || node.type == NodeType::Origin;
                has_shelter = has_shelter || node.type == NodeType::Shelter;
            } else if (record_type == "EDGE") {
                Road road;
                std::string status;
                if (!(parser >> road.from >> road.to >> road.travel_minutes >> road.capacity >> status >> road.congestion_factor)) {
                    throw std::invalid_argument("expected: EDGE from to minutes capacity OPEN|CLOSED congestion_factor");
                }
                std::string extra;
                if (parser >> extra) {
                    throw std::invalid_argument("unexpected data after EDGE record");
                }
                if (status != "OPEN" && status != "CLOSED") {
                    throw std::invalid_argument("edge status must be OPEN or CLOSED");
                }
                road.open = status == "OPEN";
                network.addRoad(road);
            } else {
                throw std::invalid_argument("unknown record type: " + record_type);
            }
        } catch (const std::exception& error) {
            std::ostringstream message;
            message << source_name << ':' << line_number << ": " << error.what();
            throw std::invalid_argument(message.str());
        }
    }

    if (input.bad()) {
        throw std::runtime_error("failed while reading scenario: " + source_name);
    }
    if (network.nodes().empty()) {
        throw std::invalid_argument(source_name + ": scenario contains no nodes");
    }
    if (!has_origin) {
        throw std::invalid_argument(source_name + ": scenario must contain at least one ORIGIN");
    }
    if (!has_shelter) {
        throw std::invalid_argument(source_name + ": scenario must contain at least one SHELTER");
    }
    return network;
}

}  // namespace dream
