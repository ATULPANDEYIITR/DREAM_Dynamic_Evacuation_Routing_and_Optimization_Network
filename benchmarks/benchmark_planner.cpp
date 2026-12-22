#include "evacuation.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

constexpr std::int64_t kDemandPerOrigin = 1000;
constexpr std::int64_t kRoadCapacity = 4000;

std::string nodeId(int row, int column) {
    return "N_" + std::to_string(row) + "_" + std::to_string(column);
}

int parseDimension(const char* value, const char* label) {
    std::size_t consumed = 0;
    int dimension = 0;
    try {
        dimension = std::stoi(value, &consumed);
    } catch (const std::exception&) {
        throw std::invalid_argument(std::string(label) + " must be an integer between 5 and 80");
    }
    if (consumed != std::string(value).size() || dimension < 5 || dimension > 80) {
        throw std::invalid_argument(std::string(label) + " must be an integer between 5 and 80");
    }
    return dimension;
}

dream::Network makeGrid(int width, int height) {
    using Coordinate = std::pair<int, int>;
    const std::map<Coordinate, dream::NodeType> special_nodes{
        {{0, 0}, dream::NodeType::Origin},
        {{0, width - 1}, dream::NodeType::Origin},
        {{height - 1, 0}, dream::NodeType::Origin},
        {{height - 1, width - 1}, dream::NodeType::Origin},
        {{0, width / 2}, dream::NodeType::Shelter},
        {{height - 1, width / 2}, dream::NodeType::Shelter},
        {{height / 2, 0}, dream::NodeType::Shelter},
        {{height / 2, width - 1}, dream::NodeType::Shelter}
    };

    dream::Network network;
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            const Coordinate coordinate{row, column};
            const auto special = special_nodes.find(coordinate);
            const dream::NodeType type = special == special_nodes.end()
                ? dream::NodeType::Intersection
                : special->second;

            dream::Node node;
            node.id = nodeId(row, column);
            node.name = "Grid cell " + std::to_string(row) + "," + std::to_string(column);
            node.type = type;
            if (type == dream::NodeType::Origin) {
                node.demand = kDemandPerOrigin;
            } else if (type == dream::NodeType::Shelter) {
                node.shelter_capacity = kDemandPerOrigin;
            }
            network.addNode(node);
        }
    }

    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            const std::string from = nodeId(row, column);
            if (column + 1 < width) {
                network.addRoad({from, nodeId(row, column + 1), 1.0, kRoadCapacity, true, 1.0});
            }
            if (row + 1 < height) {
                network.addRoad({from, nodeId(row + 1, column), 1.2, kRoadCapacity, true, 1.0});
            }
        }
    }
    return network;
}

}  // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc > 3) {
            throw std::invalid_argument("usage: dream_benchmark [width 5..80] [height 5..80]");
        }
        const int width = argc >= 2 ? parseDimension(argv[1], "width") : 20;
        const int height = argc >= 3 ? parseDimension(argv[2], "height") : 20;

        const auto build_start = std::chrono::steady_clock::now();
        dream::Network network = makeGrid(width, height);
        const auto build_end = std::chrono::steady_clock::now();

        const auto solve_start = std::chrono::steady_clock::now();
        const dream::EvacuationResult result = network.planEvacuation();
        const auto solve_end = std::chrono::steady_clock::now();

        const auto build_us = std::chrono::duration_cast<std::chrono::microseconds>(
            build_end - build_start).count();
        const auto solve_us = std::chrono::duration_cast<std::chrono::microseconds>(
            solve_end - solve_start).count();

        long double total_person_minutes = 0.0L;
        for (const auto& allocation : result.allocations) {
            total_person_minutes += static_cast<long double>(allocation.people) *
                                    static_cast<long double>(allocation.travel_minutes);
        }

        std::cout << "DREAM synthetic-grid benchmark\n"
                  << "Grid:              " << width << " x " << height << '\n'
                  << "Nodes:             " << network.nodes().size() << '\n'
                  << "Undirected roads:  " << network.roads().size() << '\n'
                  << "Origins / shelters: 4 / 4\n"
                  << "Requested people:  " << result.total_demand << '\n'
                  << "Evacuated:         " << result.evacuated << '\n'
                  << "Unserved:          " << result.unserved() << '\n'
                  << "Route allocations: " << result.allocations.size() << '\n'
                  << "Network build:     " << build_us << " us\n"
                  << "Optimization:      " << solve_us << " ms\n"
                  << "Person-minutes:    " << std::fixed << std::setprecision(2)
                  << static_cast<double>(total_person_minutes) << '\n';

        if (result.evacuated != result.total_demand || result.unserved() != 0) {
            std::cerr << "benchmark scenario did not evacuate all requested people\n";
            return 1;
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 2;
    }
}
