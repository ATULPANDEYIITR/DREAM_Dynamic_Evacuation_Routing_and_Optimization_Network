#include "src/evacuation.hpp"
#include "src/geojson.hpp"

#include <cmath>
#include <fstream>
#include <filesystem>
#include <cstdint>
#include <system_error>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <locale>
#include <stdexcept>
#include <string>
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
    std::string geojson_path;
    std::string geojson_output_path;
    bool scenario_explicit{false};
    std::vector<RoadUpdate> road_updates;
    bool help{false};
    bool version{false};
    bool json_output{false};
    bool validate_only{false};
    std::string output_path;
};

void printUsage(std::ostream& output) {
    output << "DREAM - Dynamic Evacuation Routing and Optimization Network\n\n"
           << "Usage: dream [options]\n\n"
           << "Options:\n"
           << "  -s, --scenario FILE       Read a network scenario (default: examples/demo.dream)\n"
           << "      --geojson FILE        Read a geographic GeoJSON FeatureCollection\n"
           << "      --export-geojson FILE Export input network and optimized routes as GeoJSON\n"
           << "      --close-edge A B      Close an undirected road before planning (repeatable)\n"
           << "      --open-edge A B       Open an undirected road before planning (repeatable)\n"
           << "      --congestion A B N    Set a road travel-time multiplier (N >= 1; repeatable)\n"
           << "      --json                Write the plan as machine-readable JSON\n"
           << "      --output FILE         Save JSON output to a file (requires --json)\n"
           << "      --validate            Validate the scenario and updates without planning\n"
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
        } else if (argument == "--json") {
            options.json_output = true;
        } else if (argument == "--validate") {
            options.validate_only = true;
        } else if (argument == "--output") {
            if (index + 1 >= argc || std::string(argv[index + 1]).empty()) {
                throw std::invalid_argument("--output requires a non-empty file path");
            }
            options.output_path = argv[++index];
        } else if (argument == "--geojson") {
            if (index + 1 >= argc || std::string(argv[index + 1]).empty()) {
                throw std::invalid_argument("--geojson requires a non-empty file path");
            }
            options.geojson_path = argv[++index];
        } else if (argument == "--export-geojson") {
            if (index + 1 >= argc || std::string(argv[index + 1]).empty()) {
                throw std::invalid_argument("--export-geojson requires a non-empty file path");
            }
            options.geojson_output_path = argv[++index];
        } else if (argument == "-s" || argument == "--scenario") {
            if (index + 1 >= argc || std::string(argv[index + 1]).empty()) {
                throw std::invalid_argument(argument + " requires a non-empty file path");
            }
            options.scenario_path = argv[++index];
            options.scenario_explicit = true;
        } else if (argument == "--close-edge" || argument == "--open-edge") {
            if (index + 2 >= argc) {
                throw std::invalid_argument(argument + " requires two node IDs");
            }
            const std::string from = argv[++index];
            const std::string to = argv[++index];
            const auto type = argument == "--close-edge" ? RoadUpdate::Type::Close : RoadUpdate::Type::Open;
            options.road_updates.push_back({type, from, to, 1.0});
        } else if (argument == "--congestion") {
            if (index + 3 >= argc) {
                throw std::invalid_argument("--congestion requires two node IDs and a multiplier");
            }
            const std::string from = argv[++index];
            const std::string to = argv[++index];
            options.road_updates.push_back({RoadUpdate::Type::Congestion, from, to, parseFactor(argv[++index])});
        } else {
            throw std::invalid_argument("unknown option: " + argument);
        }
    }
    if (!options.geojson_path.empty() && options.scenario_explicit) {
        throw std::invalid_argument("--geojson cannot be combined with --scenario");
    }
    if (!options.geojson_output_path.empty() && options.geojson_path.empty()) {
        throw std::invalid_argument("--export-geojson requires --geojson input");
    }
    if (options.validate_only && !options.geojson_output_path.empty()) {
        throw std::invalid_argument("--export-geojson cannot be combined with --validate");
    }
    if (options.validate_only && options.json_output) {
        throw std::invalid_argument("--validate cannot be combined with --json");
    }
    if (options.validate_only && !options.output_path.empty()) {
        throw std::invalid_argument("--output cannot be combined with --validate");
    }
    if (!options.output_path.empty() && !options.json_output) {
        throw std::invalid_argument("--output requires --json");
    }
    return options;
}

void writeJsonString(std::ostream& output, const std::string& value) {
    static constexpr char hex_digits[] = "0123456789abcdef";
    output.put('"');
    for (const char raw_character : value) {
        const auto character = static_cast<unsigned char>(raw_character);
        switch (character) {
            case '"': output << "\\\""; break;
            case '\\': output << "\\\\"; break;
            case '\b': output << "\\b"; break;
            case '\f': output << "\\f"; break;
            case '\n': output << "\\n"; break;
            case '\r': output << "\\r"; break;
            case '\t': output << "\\t"; break;
            default:
                if (character < 0x20U) {
                    output << "\\u00" << hex_digits[(character >> 4U) & 0x0fU]
                           << hex_digits[character & 0x0fU];
                } else {
                    output.put(static_cast<char>(character));
                }
                break;
        }
    }
    output.put('"');
}

void writeJsonReport(std::ostream& output,
                     const std::string& scenario_path,
                     const dream::EvacuationResult& result) {
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<double>::max_digits10)
           << "{\n"
           << "  \"schema_version\": \"1.0\",\n"
           << "  \"application\": \"DREAM\",\n"
           << "  \"version\": ";
    writeJsonString(output, DREAM_VERSION);
    output << ",\n  \"scenario\": ";
    writeJsonString(output, scenario_path);
    output << ",\n"
           << "  \"model\": {\n"
           << "    \"objective\": \"maximize_evacuated_people_then_minimize_total_person_minutes\",\n"
           << "    \"road_topology\": \"undirected_with_shared_bidirectional_capacity\",\n"
           << "    \"capacity_unit\": \"people_per_planning_run\"\n"
           << "  },\n"
           << "  \"summary\": {\n"
           << "    \"requested_people\": " << result.total_demand << ",\n"
           << "    \"evacuated_people\": " << result.evacuated << ",\n"
           << "    \"unserved_people\": " << result.unserved() << "\n"
           << "  },\n"
           << "  \"allocations\": [";
    for (std::size_t index = 0; index < result.allocations.size(); ++index) {
        const auto& allocation = result.allocations[index];
        output << (index == 0U ? "\n" : ",\n") << "    {\n" << "      \"origin_id\": ";
        writeJsonString(output, allocation.origin_id);
        output << ",\n      \"shelter_id\": ";
        writeJsonString(output, allocation.shelter_id);
        output << ",\n      \"people\": " << allocation.people
               << ",\n      \"travel_minutes\": " << allocation.travel_minutes
               << ",\n      \"path\": [";
        for (std::size_t path_index = 0; path_index < allocation.path.size(); ++path_index) {
            if (path_index > 0U) output << ", ";
            writeJsonString(output, allocation.path[path_index]);
        }
        output << "]\n    }";
    }
    if (!result.allocations.empty()) output << '\n';
    output << "  ],\n  \"unserved_demand\": {";
    std::size_t unserved_index = 0U;
    for (const auto& item : result.unserved_demand) {
        output << (unserved_index == 0U ? "\n" : ",\n") << "    ";
        writeJsonString(output, item.first);
        output << ": " << item.second;
        ++unserved_index;
    }
    if (unserved_index > 0U) output << '\n';
    output << "  },\n"
           << "  \"safety_notice\": "
           << "\"Planning and demonstration tool only. Do not use this output as the sole basis for a real evacuation, dispatch, road closure, or life-safety decision.\"\n"
           << "}\n";
}

void printValidationReport(const dream::Network& network, const std::string& scenario_path) {
    std::size_t origin_count = 0U;
    std::size_t shelter_count = 0U;
    std::int64_t total_demand = 0;
    for (const auto& node : network.nodes()) {
        if (node.type == dream::NodeType::Origin) {
            ++origin_count;
            if (total_demand > std::numeric_limits<std::int64_t>::max() - node.demand) {
                throw std::overflow_error("total evacuation demand exceeds the supported range");
            }
            total_demand += node.demand;
        } else if (node.type == dream::NodeType::Shelter) {
            ++shelter_count;
        }
    }
    std::cout << "Scenario validation passed\n"
              << "Scenario: " << scenario_path << '\n'
              << "Nodes: " << network.nodes().size() << '\n'
              << "Roads: " << network.roads().size() << '\n'
              << "Origins: " << origin_count << '\n'
              << "Shelters: " << shelter_count << '\n'
              << "Requested people: " << total_demand << '\n';
}

void writeJsonFile(const std::string& output_path,
                   const std::string& scenario_path,
                   const dream::EvacuationResult& result) {
    std::error_code error;
    const std::filesystem::path scenario_file =
        std::filesystem::weakly_canonical(std::filesystem::path(scenario_path), error);
    if (error) throw std::runtime_error("cannot safely resolve scenario path: " + error.message());
    const std::filesystem::path report_file =
        std::filesystem::weakly_canonical(std::filesystem::path(output_path), error);
    if (error) throw std::runtime_error("cannot safely resolve output path: " + error.message());
    if (scenario_file == report_file) {
        throw std::invalid_argument("output path must not overwrite the scenario file");
    }
    std::ofstream output(output_path, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("cannot open JSON output file: " + output_path);
    writeJsonReport(output, scenario_path, result);
    output.flush();
    if (!output) throw std::runtime_error("failed while writing JSON output file: " + output_path);
}

void writeGeoJsonFile(const std::string& output_path,
                       const std::string& input_path,
                       const dream::GeoNetwork& geographic_network,
                       const dream::EvacuationResult& result) {
    std::error_code error;
    const std::filesystem::path input_file =
        std::filesystem::weakly_canonical(std::filesystem::path(input_path), error);
    if (error) throw std::runtime_error("cannot safely resolve input path: " + error.message());
    const std::filesystem::path output_file =
        std::filesystem::weakly_canonical(std::filesystem::path(output_path), error);
    if (error) throw std::runtime_error("cannot safely resolve GeoJSON output path: " + error.message());
    if (input_file == output_file) {
        throw std::invalid_argument("GeoJSON output path must not overwrite the input network");
    }
    std::ofstream output(output_path, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("cannot open GeoJSON output file: " + output_path);
    dream::writeEvacuationGeoJson(output, geographic_network, result);
    output.flush();
    if (!output) throw std::runtime_error("failed while writing GeoJSON output file: " + output_path);
}

void printHumanReport(const std::string& scenario_path, const dream::EvacuationResult& result) {
    std::cout << "DREAM - Dynamic Evacuation Routing and Optimization Network\n"
              << "Scenario: " << scenario_path << "\n\n";
    if (result.allocations.empty()) {
        std::cout << "No feasible evacuation route was found.\n";
    } else {
        std::cout << "Planned allocations\n-------------------\n";
        for (const auto& allocation : result.allocations) {
            std::cout << allocation.origin_id << " -> " << allocation.shelter_id
                      << " | people: " << allocation.people
                      << " | travel: " << std::fixed << std::setprecision(2)
                      << allocation.travel_minutes << " min\n  Path: ";
            for (std::size_t index = 0; index < allocation.path.size(); ++index) {
                if (index > 0) std::cout << " -> ";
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

        const bool use_geojson = !options.geojson_path.empty();
        const std::string input_path = use_geojson ? options.geojson_path : options.scenario_path;
        std::ifstream scenario_file(input_path, std::ios::binary);
        if (!scenario_file) {
            throw std::runtime_error("cannot open network input file: " + input_path);
        }

        dream::Network scenario_network;
        std::unique_ptr<dream::GeoNetwork> geographic_network;
        dream::Network* network = nullptr;
        if (use_geojson) {
            geographic_network = std::make_unique<dream::GeoNetwork>(
                dream::loadGeoJson(scenario_file, input_path));
            network = &geographic_network->network;
        } else {
            scenario_network = dream::loadScenario(scenario_file, input_path);
            network = &scenario_network;
        }

        for (const auto& update : options.road_updates) {
            if (update.type == RoadUpdate::Type::Close) {
                network->setRoadOpen(update.from, update.to, false);
            } else if (update.type == RoadUpdate::Type::Open) {
                network->setRoadOpen(update.from, update.to, true);
            } else {
                network->setCongestion(update.from, update.to, update.factor);
            }
        }

        if (options.validate_only) {
            printValidationReport(*network, input_path);
            return 0;
        }

        const dream::EvacuationResult result = network->planEvacuation();

        if (!options.geojson_output_path.empty()) {
            if (!options.output_path.empty()) {
                std::error_code error;
                const std::filesystem::path json_path =
                    std::filesystem::weakly_canonical(std::filesystem::path(options.output_path), error);
                if (error) throw std::runtime_error("cannot safely resolve JSON output path: " + error.message());
                const std::filesystem::path geojson_path =
                    std::filesystem::weakly_canonical(std::filesystem::path(options.geojson_output_path), error);
                if (error) throw std::runtime_error("cannot safely resolve GeoJSON output path: " + error.message());
                if (json_path == geojson_path) {
                    throw std::invalid_argument("JSON and GeoJSON output paths must be different");
                }
            }
            if (!geographic_network) {
                throw std::logic_error("GeoJSON output requested without a geographic input network");
            }
            writeGeoJsonFile(options.geojson_output_path, input_path, *geographic_network, result);
            std::cerr << "GeoJSON plan written to " << options.geojson_output_path << '\n';
        }

        if (options.json_output) {
            if (options.output_path.empty()) {
                writeJsonReport(std::cout, input_path, result);
            } else {
                writeJsonFile(options.output_path, input_path, result);
                std::cerr << "JSON report written to " << options.output_path << '\n';
            }
        } else {
            printHumanReport(input_path, result);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << "\n\n";
        printUsage(std::cerr);
        return 2;
    }
}
