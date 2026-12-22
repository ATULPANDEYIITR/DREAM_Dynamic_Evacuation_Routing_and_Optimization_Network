#ifndef DREAM_EVACUATION_HPP
#define DREAM_EVACUATION_HPP

#include <cstdint>
#include <iosfwd>
#include <map>
#include <string>
#include <vector>

namespace dream {

enum class NodeType {
    Origin,
    Intersection,
    Shelter
};

struct Node {
    std::string id;
    std::string name;
    NodeType type{NodeType::Intersection};
    std::int64_t demand{0};
    std::int64_t shelter_capacity{0};
};

struct Road {
    std::string from;
    std::string to;
    double travel_minutes{0.0};
    std::int64_t capacity{0};
    bool open{true};
    double congestion_factor{1.0};
};

struct RouteAllocation {
    std::string origin_id;
    std::string shelter_id;
    std::vector<std::string> path;
    std::int64_t people{0};
    double travel_minutes{0.0};
};

struct EvacuationResult {
    std::vector<RouteAllocation> allocations;
    std::map<std::string, std::int64_t> unserved_demand;
    std::int64_t total_demand{0};
    std::int64_t evacuated{0};

    std::int64_t unserved() const noexcept { return total_demand - evacuated; }
};

class Network {
public:
    void addNode(const Node& node);
    void addRoad(const Road& road);
    void setRoadOpen(const std::string& from, const std::string& to, bool open);
    void setCongestion(const std::string& from, const std::string& to, double factor);

    EvacuationResult planEvacuation() const;

    const std::vector<Node>& nodes() const noexcept { return nodes_; }
    const std::vector<Road>& roads() const noexcept { return roads_; }
    const std::vector<std::size_t>& incidentRoads(std::size_t node_index) const;

private:
    std::vector<Node> nodes_;
    std::vector<Road> roads_;
    std::vector<std::vector<std::size_t>> adjacency_;
    std::map<std::string, std::size_t> node_index_;
    std::map<std::pair<std::string, std::string>, std::size_t> road_index_;

    std::size_t otherEndpoint(std::size_t road_index, std::size_t node_index) const;
    std::size_t findRoad(const std::string& from, const std::string& to) const;
};

Network loadScenario(std::istream& input, const std::string& source_name = "scenario");

}  // namespace dream

#endif  // DREAM_EVACUATION_HPP
