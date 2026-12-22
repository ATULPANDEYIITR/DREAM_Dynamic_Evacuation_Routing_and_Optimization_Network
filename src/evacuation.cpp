#include "evacuation.hpp"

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

struct Path {
    double minutes{std::numeric_limits<double>::infinity()};
    std::vector<std::size_t> nodes;
    std::vector<std::size_t> roads;
};

Path shortestPath(const Network& network,
                  std::size_t start,
                  std::size_t target,
                  const std::vector<std::int64_t>& remaining_capacity,
                  const std::map<std::string, std::size_t>& node_indices) {
    const auto& nodes = network.nodes();
    const auto& roads = network.roads();
    const double infinity = std::numeric_limits<double>::infinity();
    std::vector<double> distance(nodes.size(), infinity);
    std::vector<std::size_t> previous_node(nodes.size(), nodes.size());
    std::vector<std::size_t> previous_road(nodes.size(), roads.size());
    using QueueEntry = std::pair<double, std::size_t>;
    std::priority_queue<QueueEntry, std::vector<QueueEntry>, std::greater<QueueEntry>> queue;

    distance[start] = 0.0;
    queue.push({0.0, start});

    while (!queue.empty()) {
        const auto [current_distance, current] = queue.top();
        queue.pop();
        if (current_distance > distance[current] + kEpsilon) {
            continue;
        }
        if (current == target) {
            break;
        }

        for (const std::size_t road_index : network.incidentRoads(current)) {
            if (remaining_capacity[road_index] <= 0) {
                continue;
            }
            const Road& road = roads[road_index];
            const auto from_it = node_indices.find(road.from);
            const auto to_it = node_indices.find(road.to);
            if (from_it == node_indices.end() || to_it == node_indices.end()) {
                continue;
            }
            std::size_t next = nodes.size();
            if (from_it->second == current) {
                next = to_it->second;
            } else if (to_it->second == current) {
                next = from_it->second;
            } else {
                continue;
            }

            const double edge_cost = road.travel_minutes * road.congestion_factor;
            const double candidate = current_distance + edge_cost;
            if (candidate + kEpsilon < distance[next]) {
                distance[next] = candidate;
                previous_node[next] = current;
                previous_road[next] = road_index;
                queue.push({candidate, next});
            }
        }
    }

    if (!std::isfinite(distance[target])) {
        return {};
    }

    Path result;
    result.minutes = distance[target];
    std::size_t current = target;
    result.nodes.push_back(current);
    while (current != start) {
        if (previous_node[current] == nodes.size() || previous_road[current] == roads.size()) {
            return {};
        }
        result.roads.push_back(previous_road[current]);
        current = previous_node[current];
        result.nodes.push_back(current);
    }
    std::reverse(result.nodes.begin(), result.nodes.end());
    std::reverse(result.roads.begin(), result.roads.end());
    return result;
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
    std::vector<std::size_t> origins;
    std::vector<std::size_t> shelters;
    std::vector<std::int64_t> origin_remaining(nodes_.size(), 0);
    std::vector<std::int64_t> shelter_remaining(nodes_.size(), 0);
    std::vector<std::int64_t> road_remaining(roads_.size(), 0);

    for (std::size_t index = 0; index < nodes_.size(); ++index) {
        const Node& node = nodes_[index];
        if (node.type == NodeType::Origin) {
            origins.push_back(index);
            origin_remaining[index] = node.demand;
            if (result.total_demand > std::numeric_limits<std::int64_t>::max() - node.demand) {
                throw std::overflow_error("total evacuation demand exceeds the supported range");
            }
            result.total_demand += node.demand;
        } else if (node.type == NodeType::Shelter) {
            shelters.push_back(index);
            shelter_remaining[index] = node.shelter_capacity;
        }
    }

    std::sort(origins.begin(), origins.end(), [this](std::size_t left, std::size_t right) {
        return nodes_[left].id < nodes_[right].id;
    });
    std::sort(shelters.begin(), shelters.end(), [this](std::size_t left, std::size_t right) {
        return nodes_[left].id < nodes_[right].id;
    });
    for (std::size_t index = 0; index < roads_.size(); ++index) {
        road_remaining[index] = roads_[index].open ? roads_[index].capacity : 0;
    }

    while (true) {
        bool found_candidate = false;
        std::size_t best_origin = nodes_.size();
        std::size_t best_shelter = nodes_.size();
        Path best_path;

        for (const std::size_t origin_index : origins) {
            if (origin_remaining[origin_index] <= 0) {
                continue;
            }
            for (const std::size_t shelter_index : shelters) {
                if (shelter_remaining[shelter_index] <= 0) {
                    continue;
                }
                Path candidate = shortestPath(*this, origin_index, shelter_index,
                                              road_remaining, node_index_);
                if (!std::isfinite(candidate.minutes)) {
                    continue;
                }
                const bool lower_cost = !found_candidate || candidate.minutes + kEpsilon < best_path.minutes;
                const bool equal_cost_better_id = found_candidate &&
                    std::abs(candidate.minutes - best_path.minutes) <= kEpsilon &&
                    std::tie(nodes_[origin_index].id, nodes_[shelter_index].id) <
                    std::tie(nodes_[best_origin].id, nodes_[best_shelter].id);
                if (lower_cost || equal_cost_better_id) {
                    found_candidate = true;
                    best_origin = origin_index;
                    best_shelter = shelter_index;
                    best_path = std::move(candidate);
                }
            }
        }

        if (!found_candidate || best_path.roads.empty()) {
            break;
        }

        std::int64_t assignable = std::min(origin_remaining[best_origin], shelter_remaining[best_shelter]);
        for (const std::size_t road_index : best_path.roads) {
            assignable = std::min(assignable, road_remaining[road_index]);
        }
        if (assignable <= 0) {
            break;
        }

        RouteAllocation allocation;
        allocation.origin_id = nodes_[best_origin].id;
        allocation.shelter_id = nodes_[best_shelter].id;
        allocation.people = assignable;
        allocation.travel_minutes = best_path.minutes;
        for (const std::size_t node_index : best_path.nodes) {
            allocation.path.push_back(nodes_[node_index].id);
        }
        result.allocations.push_back(std::move(allocation));

        origin_remaining[best_origin] -= assignable;
        shelter_remaining[best_shelter] -= assignable;
        for (const std::size_t road_index : best_path.roads) {
            road_remaining[road_index] -= assignable;
        }
        result.evacuated += assignable;
    }

    for (const std::size_t origin_index : origins) {
        if (origin_remaining[origin_index] > 0) {
            result.unserved_demand.emplace(nodes_[origin_index].id, origin_remaining[origin_index]);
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
