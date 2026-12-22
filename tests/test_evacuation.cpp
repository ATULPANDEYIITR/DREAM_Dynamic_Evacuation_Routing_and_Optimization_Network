#include "evacuation.hpp"
#include "min_cost_flow.hpp"

#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void expectThrows(const std::function<void()>& action, const std::string& expected_fragment) {
    try {
        action();
    } catch (const std::exception& error) {
        check(std::string(error.what()).find(expected_fragment) != std::string::npos,
              "exception did not contain expected text: " + expected_fragment + "; got: " + error.what());
        return;
    }
    throw std::runtime_error("expected an exception containing: " + expected_fragment);
}

dream::Network simpleNetwork() {
    dream::Network network;
    network.addNode({"O", "Origin", dream::NodeType::Origin, 10, 0});
    network.addNode({"A", "Route A", dream::NodeType::Intersection, 0, 0});
    network.addNode({"B", "Route B", dream::NodeType::Intersection, 0, 0});
    network.addNode({"S", "Shelter", dream::NodeType::Shelter, 0, 10});
    network.addRoad({"O", "A", 1.0, 10, true, 1.0});
    network.addRoad({"A", "S", 1.0, 10, true, 1.0});
    network.addRoad({"O", "B", 3.0, 10, true, 1.0});
    network.addRoad({"B", "S", 3.0, 10, true, 1.0});
    return network;
}

void test_shortest_route_and_capacity() {
    const auto result = simpleNetwork().planEvacuation();
    check(result.total_demand == 10, "total demand should be 10");
    check(result.evacuated == 10, "all people should be assigned");
    check(result.allocations.size() == 1, "one allocation should be produced");
    check(result.allocations.front().path == std::vector<std::string>({"O", "A", "S"}),
          "the lower travel-time route should be selected");
    check(std::abs(result.allocations.front().travel_minutes - 2.0) < 1e-9,
          "route travel time should include the selected road costs");
}

void test_closed_road_reroutes() {
    auto network = simpleNetwork();
    network.setRoadOpen("O", "A", false);
    const auto result = network.planEvacuation();
    check(result.evacuated == 10, "open alternate route should carry all demand");
    check(result.allocations.front().path == std::vector<std::string>({"O", "B", "S"}),
          "closed road must not be used");
    expectThrows([&network]() { network.setRoadOpen("O", "missing", false); }, "unknown road");
}

void test_congestion_changes_route_choice() {
    auto network = simpleNetwork();
    network.setCongestion("O", "A", 4.0);
    network.setCongestion("A", "S", 4.0);
    const auto result = network.planEvacuation();
    check(result.allocations.front().path == std::vector<std::string>({"O", "B", "S"}),
          "congestion should make the alternate route preferable");
    check(std::abs(result.allocations.front().travel_minutes - 6.0) < 1e-9,
          "congestion multiplier should affect travel time");
    expectThrows([&network]() { network.setCongestion("O", "A", 0.5); }, "at least 1.0");
}

void test_shared_road_capacity_is_not_exceeded() {
    dream::Network network;
    network.addNode({"O1", "Origin one", dream::NodeType::Origin, 6, 0});
    network.addNode({"O2", "Origin two", dream::NodeType::Origin, 6, 0});
    network.addNode({"J", "Junction", dream::NodeType::Intersection, 0, 0});
    network.addNode({"S", "Shelter", dream::NodeType::Shelter, 0, 20});
    network.addRoad({"O1", "J", 1.0, 6, true, 1.0});
    network.addRoad({"O2", "J", 1.0, 6, true, 1.0});
    network.addRoad({"J", "S", 1.0, 10, true, 1.0});

    const auto result = network.planEvacuation();
    check(result.evacuated == 10, "shared road capacity should cap total evacuation at 10");
    check(result.unserved() == 2, "two people should remain unserved");
    check(result.allocations.size() == 2, "each origin should receive a route allocation");
    check(result.allocations[0].people + result.allocations[1].people == 10,
          "allocations must not exceed the shared edge capacity");
}

void test_shelter_capacity_is_not_exceeded() {
    dream::Network network;
    network.addNode({"O1", "Origin one", dream::NodeType::Origin, 5, 0});
    network.addNode({"O2", "Origin two", dream::NodeType::Origin, 5, 0});
    network.addNode({"S", "Shelter", dream::NodeType::Shelter, 0, 7});
    network.addRoad({"O1", "S", 1.0, 10, true, 1.0});
    network.addRoad({"O2", "S", 1.0, 10, true, 1.0});
    const auto result = network.planEvacuation();
    check(result.evacuated == 7, "shelter capacity should cap total arrivals at 7");
    check(result.unserved() == 3, "three people should remain unserved");
}

void test_unreachable_demand_is_reported() {
    dream::Network network;
    network.addNode({"O", "Origin", dream::NodeType::Origin, 9, 0});
    network.addNode({"S", "Shelter", dream::NodeType::Shelter, 0, 9});
    const auto result = network.planEvacuation();
    check(result.evacuated == 0, "disconnected origin must not be assigned");
    check(result.unserved_demand.at("O") == 9, "unreachable demand must be reported by origin");
}

void test_scenario_parser_and_dynamic_overrides() {
    std::istringstream input(
        "# sample\n"
        "NODE O \"North Ward\" ORIGIN 4 0\n"
        "NODE J \"Junction One\" INTERSECTION 0 0\n"
        "NODE S \"Civic Shelter\" SHELTER 0 4\n"
        "EDGE O J 2.5 4 OPEN 1.0\n"
        "EDGE J S 2.5 4 CLOSED 1.0\n");
    auto network = dream::loadScenario(input, "unit-test.dream");
    check(network.nodes().size() == 3, "parser should load all nodes");
    check(network.roads().size() == 2, "parser should load all roads");
    check(network.planEvacuation().evacuated == 0, "closed road should block the route");
    network.setRoadOpen("S", "J", true);
    const auto result = network.planEvacuation();
    check(result.evacuated == 4, "opening a road should make the route usable");
    check(std::abs(result.allocations.front().travel_minutes - 5.0) < 1e-9,
          "parser should preserve road travel times");
}

void test_global_flow_reroutes_to_maximize_evacuation() {
    dream::Network network;
    network.addNode({"O1", "Origin one", dream::NodeType::Origin, 1, 0});
    network.addNode({"O2", "Origin two", dream::NodeType::Origin, 1, 0});
    network.addNode({"S1", "Shelter one", dream::NodeType::Shelter, 0, 1});
    network.addNode({"S2", "Shelter two", dream::NodeType::Shelter, 0, 1});
    network.addRoad({"O1", "S1", 1.0, 1, true, 1.0});
    network.addRoad({"O1", "S2", 2.0, 1, true, 1.0});
    network.addRoad({"O2", "S1", 1.0, 1, true, 1.0});

    const auto result = network.planEvacuation();
    check(result.evacuated == 2, "global flow should reroute one origin to serve both people");
    check(result.unserved() == 0, "all demand should be served by the optimized assignment");
    check(result.allocations.size() == 2, "two origin-to-shelter allocations should be returned");

    bool origin_one_to_shelter_two = false;
    bool origin_two_to_shelter_one = false;
    for (const auto& allocation : result.allocations) {
        origin_one_to_shelter_two = origin_one_to_shelter_two ||
            (allocation.origin_id == "O1" && allocation.shelter_id == "S2");
        origin_two_to_shelter_one = origin_two_to_shelter_one ||
            (allocation.origin_id == "O2" && allocation.shelter_id == "S1");
    }
    check(origin_one_to_shelter_two && origin_two_to_shelter_one,
          "the optimizer must reassign the initially cheapest pairing to maximize throughput");
}

void test_undirected_road_capacity_is_shared_across_directions() {
    dream::detail::MinCostFlow flow(6);
    constexpr std::size_t left = 0;
    constexpr std::size_t right = 1;
    constexpr std::size_t sink_from_left = 2;
    constexpr std::size_t sink_from_right = 3;
    constexpr std::size_t road_in = 4;
    constexpr std::size_t road_out = 5;

    flow.addUndirectedCapacityEdge(left, right, road_in, road_out, 3, 0.0L);
    flow.addEdge(right, sink_from_left, 3, 0.0L);
    flow.addEdge(left, sink_from_right, 3, 0.0L);

    const std::size_t central_capacity_edge = flow.forwardEdgesFrom(road_in).front();
    const auto left_to_right = flow.sendMaximumFlow(left, sink_from_left, 3);
    check(left_to_right.amount == 3, "the first direction should use the available road capacity");
    check(flow.flowOn(road_in, central_capacity_edge) == 3,
          "the first direction must consume the single shared central capacity arc");

    const auto right_to_left = flow.sendMaximumFlow(right, sink_from_right, 3);
    check(right_to_left.amount == 3, "the residual solver should be able to reroute flow in the opposite direction");
    check(flow.flowOn(road_in, central_capacity_edge) == 3,
          "reversing flow must reuse the same capacity arc, never add a second directional capacity");
}
void test_optimizer_minimizes_total_travel_cost_after_maximizing_flow() {
    dream::Network network;
    network.addNode({"O1", "Origin one", dream::NodeType::Origin, 2, 0});
    network.addNode({"O2", "Origin two", dream::NodeType::Origin, 2, 0});
    network.addNode({"S1", "Shelter one", dream::NodeType::Shelter, 0, 2});
    network.addNode({"S2", "Shelter two", dream::NodeType::Shelter, 0, 2});
    network.addRoad({"O1", "S1", 1.0, 2, true, 1.0});
    network.addRoad({"O1", "S2", 4.0, 2, true, 1.0});
    network.addRoad({"O2", "S1", 2.0, 2, true, 1.0});
    network.addRoad({"O2", "S2", 10.0, 2, true, 1.0});

    const auto result = network.planEvacuation();
    check(result.evacuated == 4, "the optimizer should maximize served demand first");
    long double total_person_minutes = 0.0L;
    for (const auto& allocation : result.allocations) {
        total_person_minutes += static_cast<long double>(allocation.people) *
                                static_cast<long double>(allocation.travel_minutes);
    }
    check(std::abs(static_cast<double>(total_person_minutes - 12.0L)) < 1e-9,
          "the optimizer should choose the minimum-cost full-flow assignment");
}

void test_numeric_overflow_is_rejected() {
    dream::Network network;
    network.addNode({"O", "Origin", dream::NodeType::Origin, 1, 0});
    network.addNode({"S", "Shelter", dream::NodeType::Shelter, 0, 1});
    expectThrows([&network]() {
        network.addRoad({"O", "S", std::numeric_limits<double>::max(), 1, true, 2.0});
    }, "overflows");

    network.addRoad({"O", "S", 2.0, 1, true, 1.0});
    expectThrows([&network]() {
        network.setCongestion("O", "S", std::numeric_limits<double>::max());
    }, "overflows");
}

void test_unquoted_node_names_are_rejected() {
    expectThrows([]() {
        std::istringstream input(
            "NODE O NorthWard ORIGIN 1 0\n"
            "NODE S \"Shelter\" SHELTER 0 1\n");
        (void)dream::loadScenario(input, "unquoted-name.dream");
    }, "must be enclosed in double quotes");
}

void test_invalid_scenarios_are_rejected() {
    expectThrows([]() {
        std::istringstream input("NODE O \"Origin\" ORIGIN 0 0\nNODE S \"Shelter\" SHELTER 0 1\n");
        (void)dream::loadScenario(input, "invalid.dream");
    }, "positive demand");

    expectThrows([]() {
        std::istringstream input("NODE O \"Origin\" ORIGIN 1 0\nNODE O \"Duplicate\" INTERSECTION 0 0\nNODE S \"Shelter\" SHELTER 0 1\n");
        (void)dream::loadScenario(input, "invalid.dream");
    }, "duplicate node ID");

    expectThrows([]() {
        std::istringstream input("NODE O \"Origin\" ORIGIN 1 0\nNODE S \"Shelter\" SHELTER 0 1\nEDGE O S -1 1 OPEN 1.0\n");
        (void)dream::loadScenario(input, "invalid.dream");
    }, "travel time");

    expectThrows([]() {
        std::istringstream input("NODE O \"Origin\" ORIGIN 1 0\nNODE S \"Shelter\" SHELTER 0 1\nEDGE O S 1 1 OPEN 1.0\nEDGE S O 1 1 OPEN 1.0\n");
        (void)dream::loadScenario(input, "invalid.dream");
    }, "duplicate road");

    expectThrows([]() {
        std::istringstream input("NODE O \"Origin\" ORIGIN 1 0\nNODE S \"Shelter\" SHELTER 0 1\nEDGE O X 1 1 OPEN 1.0\n");
        (void)dream::loadScenario(input, "invalid.dream");
    }, "unknown node");

    expectThrows([]() {
        std::istringstream input("NODE O \"Origin\" ORIGIN 1 0\n");
        (void)dream::loadScenario(input, "invalid.dream");
    }, "at least one SHELTER");
}

void run(const std::string& name, const std::function<void()>& test) {
    try {
        test();
        std::cout << "[PASS] " << name << '\n';
    } catch (const std::exception& error) {
        ++failures;
        std::cerr << "[FAIL] " << name << ": " << error.what() << '\n';
    }
}

}  // namespace

int main() {
    run("shortest route and capacity", test_shortest_route_and_capacity);
    run("closed road rerouting", test_closed_road_reroutes);
    run("congestion route choice", test_congestion_changes_route_choice);
    run("shared road capacity", test_shared_road_capacity_is_not_exceeded);
    run("shelter capacity", test_shelter_capacity_is_not_exceeded);
    run("unreachable demand", test_unreachable_demand_is_reported);
    run("scenario parser and overrides", test_scenario_parser_and_dynamic_overrides);
    run("global throughput optimization", test_global_flow_reroutes_to_maximize_evacuation);
    run("shared undirected road capacity in both directions", test_undirected_road_capacity_is_shared_across_directions);
    run("minimum total travel cost", test_optimizer_minimizes_total_travel_cost_after_maximizing_flow);
    run("numeric overflow rejection", test_numeric_overflow_is_rejected);
    run("quoted node-name validation", test_unquoted_node_names_are_rejected);
    run("invalid scenario rejection", test_invalid_scenarios_are_rejected);

    if (failures != 0) {
        std::cerr << failures << " test group(s) failed\n";
        return 1;
    }
    std::cout << "All test groups passed\n";
    return 0;
}
