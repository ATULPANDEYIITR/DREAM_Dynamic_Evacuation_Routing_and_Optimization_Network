#include "src/evacuation.hpp"

#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

#ifndef DREAM_VERSION
#define DREAM_VERSION "dev"
#endif

namespace {

struct RoadUpdate {
    enum class Type { Close, Open, Congestion };
    Type type;
    std::string from;
    std::string to;
    double factor{1.0};
};

struct Options {
    std::string scenario_path{"examples/demo.dream"};
    std::vector<RoadUpdate> road_updates;
    bool help{false};
    bool version{false};
};

void printUsage(std::ostream& output) {
    output << "DREAM - Dynamic Evacuation Routing and Optimization Network\n\n"
           << "Usage: dream [options]\n\n"
           << "Options:\n"
           << "  -s, --scenario FILE       Read a network scenario (default: examples/demo.dream)\n"
           << "      --close-edge A B      Close an undirected road before planning (repeatable)\n"
           << "      --open-edge A B       Open an undirected road before planning (repeatable)\n"
           << "      --congestion A B N    Set a road travel-time multiplier (N >= 1; repeatable)\n"
           << "  -h, --help                Show this help message\n"
           << "      --version             Show the program version\n\n"
           << "Road capacities and shelter capacities are measured in people per planning run.\n";
}

double parseFactor(const std::string& value) {
    std::size_t consumed = 0;
    double factor = 0.0;
    try {
        factor = std::stod(value, &consumed);
    } catch (const std::exception&) {
        throw std::invalid_argument("invalid congestion factor: " + value);
    }
    if (consumed != value.size() || !std::isfinite(factor) || factor < 1.0) {
        throw std::invalid_argument("congestion factor must be a finite number >= 1.0: " + value);
    }
    return factor;
}

Options parseArguments(int argc, char* argv[]) {
    Options options;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "-h" || argument == "--help") {
            options.help = true;
        } else if (argument == "--version") {
            options.version = true;
        } else if (argument == "-s" || argument == "--scenario") {
            if (index + 1 >= argc) {
                throw std::invalid_argument(argument + " requires a file path");
            }
            options.scenario_path = argv[++index];
        } else if (argument == "--close-edge" || argument == "--open-edge") {
            if (index + 2 >= argc) {
                throw std::invalid_argument(argument + " requires two node IDs");
            }
            const std::pair<std::string, std::string> road{argv[++index], argv[++index]};
            const auto type = argument == "--close-edge" ? RoadUpdate::Type::Close : RoadUpdate::Type::Open;
            options.road_updates.push_back({type, road.first, road.second, 1.0});
        } else if (argument == "--congestion") {
            if (index + 3 >= argc) {
                throw std::invalid_argument("--congestion requires two node IDs and a multiplier");
            }
            const std::string from = argv[++index];
            const std::string to = argv[++index];
            const double factor = parseFactor(argv[++index]);
            options.road_updates.push_back({RoadUpdate::Type::Congestion, from, to, factor});
        } else {
            throw std::invalid_argument("unknown option: " + argument);
        }
    }
    return options;
}

}  // namespace

int main(int argc, char* argv[]) {
    try {
        const Options options = parseArguments(argc, argv);
        if (options.help) {
            printUsage(std::cout);
            return 0;
        }
        if (options.version) {
            std::cout << "DREAM " << DREAM_VERSION << '\n';
            return 0;
        }

        std::ifstream scenario_file(options.scenario_path);
        if (!scenario_file) {
            throw std::runtime_error("cannot open scenario file: " + options.scenario_path);
        }
        dream::Network network = dream::loadScenario(scenario_file, options.scenario_path);
        for (const auto& update : options.road_updates) {
            if (update.type == RoadUpdate::Type::Close) {
                network.setRoadOpen(update.from, update.to, false);
            } else if (update.type == RoadUpdate::Type::Open) {
                network.setRoadOpen(update.from, update.to, true);
            } else {
                network.setCongestion(update.from, update.to, update.factor);
            }
        }

        const dream::EvacuationResult result = network.planEvacuation();
        std::cout << "DREAM - Dynamic Evacuation Routing and Optimization Network\n"
                  << "Scenario: " << options.scenario_path << "\n\n";

        if (result.allocations.empty()) {
            std::cout << "No feasible evacuation route was found.\n";
        } else {
            std::cout << "Planned allocations\n"
                      << "-------------------\n";
            for (const auto& allocation : result.allocations) {
                std::cout << allocation.origin_id << " -> " << allocation.shelter_id
                          << " | people: " << allocation.people
                          << " | travel: " << std::fixed << std::setprecision(2)
                          << allocation.travel_minutes << " min\n"
                          << "  Path: ";
                for (std::size_t index = 0; index < allocation.path.size(); ++index) {
                    if (index > 0) {
                        std::cout << " -> ";
                    }
                    std::cout << allocation.path[index];
                }
                std::cout << '\n';
            }
        }

        std::cout << "\nSummary\n-------\n"
                  << "Requested people: " << result.total_demand << '\n'
                  << "Evacuated:        " << result.evacuated << '\n'
                  << "Unserved:         " << result.unserved() << '\n';
        if (!result.unserved_demand.empty()) {
            std::cout << "Unserved demand by origin:\n";
            for (const auto& item : result.unserved_demand) {
                std::cout << "  " << item.first << ": " << item.second << '\n';
            }
        }
        std::cout << "\nPlanning note: the solver maximizes evacuated demand first, then minimizes\n"
                  << "total person-minutes within the static network model. It is decision support,\n"
                  << "not a certified emergency-response instruction.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << "\n\n";
        printUsage(std::cerr);
        return 2;
    }
}
