#include "../src/geojson.hpp"

#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

const std::string kValidGeoJson = R"json(
{
  "type": "FeatureCollection",
  "features": [
    {
      "type": "Feature",
      "geometry": {"type": "Point", "coordinates": [0.0, 0.0]},
      "properties": {"kind": "node", "id": "O1", "name": "Origin", "node_type": "ORIGIN", "demand": 10, "shelter_capacity": 0}
    },
    {
      "type": "Feature",
      "geometry": {"type": "Point", "coordinates": [0.01, 0.0]},
      "properties": {"kind": "node", "id": "S1", "name": "Shelter", "node_type": "SHELTER", "demand": 0, "shelter_capacity": 10}
    },
    {
      "type": "Feature",
      "geometry": {"type": "LineString", "coordinates": [[0.01, 0.0], [0.0, 0.0]]},
      "properties": {"kind": "road", "from": "O1", "to": "S1", "capacity": 10, "speed_kph": 60.0, "open": true}
    }
  ]
}
)json";

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename Function>
void requireThrows(Function function, const std::string& message_fragment) {
    try {
        function();
    } catch (const std::exception& error) {
        if (std::string(error.what()).find(message_fragment) == std::string::npos) {
            throw std::runtime_error("unexpected error message: " + std::string(error.what()));
        }
        return;
    }
    throw std::runtime_error("expected exception containing: " + message_fragment);
}

dream::GeoNetwork parse(const std::string& source) {
    std::istringstream input(source);
    return dream::loadGeoJson(input, "unit-test.geojson");
}

void testLoadsAndOptimizesGeographicNetwork() {
    dream::GeoNetwork geographic_network = parse(kValidGeoJson);
    require(geographic_network.network.nodes().size() == 2U, "expected two geographic nodes");
    require(geographic_network.network.roads().size() == 1U, "expected one geographic road");
    require(geographic_network.node_coordinates.size() == 2U, "expected both node coordinates");
    require(geographic_network.road_geometries.size() == 1U, "expected road geometry metadata");

    const dream::Road& road = geographic_network.network.roads().front();
    require(road.travel_minutes > 1.0 && road.travel_minutes < 1.2,
            "speed-based travel time should be derived from geodesic distance");
    const dream::EvacuationResult result = geographic_network.network.planEvacuation();
    require(result.total_demand == 10 && result.evacuated == 10,
            "geospatial importer must preserve the optimizer's demand and capacity semantics");
    require(result.allocations.size() == 1U, "expected one allocation");
    require(result.allocations.front().path.front() == "O1" &&
            result.allocations.front().path.back() == "S1",
            "expected an origin-to-shelter route");
}

void testRouteGeoJsonFollowsRoadGeometryDirection() {
    const dream::GeoNetwork geographic_network = parse(kValidGeoJson);
    const dream::EvacuationResult result = geographic_network.network.planEvacuation();
    std::ostringstream output;
    dream::writeEvacuationGeoJson(output, geographic_network, result);
    const std::string serialized = output.str();
    require(serialized.find("\"kind\": \"evacuation_route\"") != std::string::npos,
            "export must include an evacuation route feature");
    require(serialized.find("\"coordinates\": [[0, 0], [0.01, 0]]") != std::string::npos,
            "route geometry must be oriented from origin toward shelter");
    require(serialized.find("\"people\": 10") != std::string::npos,
            "route properties must include allocated people");
}

void testRejectsCoordinatesOutsideWgs84Bounds() {
    std::string invalid = kValidGeoJson;
    const std::string valid_point = "\"coordinates\": [0.0, 0.0]";
    const std::size_t position = invalid.find(valid_point);
    require(position != std::string::npos, "test fixture must contain its origin coordinate");
    invalid.replace(position, valid_point.size(), "\"coordinates\": [181.0, 0.0]");
    requireThrows([&]() { (void)parse(invalid); }, "WGS84");
}

void testRejectsMissingRoadEndpoints() {
    std::string invalid = kValidGeoJson;
    const std::string endpoint = "\"to\": \"S1\"";
    const std::size_t position = invalid.find(endpoint);
    require(position != std::string::npos, "test fixture must contain its road endpoint");
    invalid.replace(position, endpoint.size(), "\"to\": \"MISSING\"");
    requireThrows([&]() { (void)parse(invalid); }, "unknown node");
}

void testRejectsMisalignedRoadGeometry() {
    std::string invalid = kValidGeoJson;
    const std::string line = "\"coordinates\": [[0.01, 0.0], [0.0, 0.0]]";
    const std::size_t position = invalid.find(line);
    require(position != std::string::npos, "test fixture must contain its road geometry");
    invalid.replace(position, line.size(), "\"coordinates\": [[50.0, 50.0], [51.0, 51.0]]");
    requireThrows([&]() { (void)parse(invalid); }, "within 500 metres");
}

void testRejectsDuplicateJsonKeys() {
    const std::string invalid = R"json({"type":"FeatureCollection","type":"FeatureCollection","features":[]})json";
    requireThrows([&]() { (void)parse(invalid); }, "duplicate object property");
}

void testRejectsConflictingTravelCostInputs() {
    std::string invalid = kValidGeoJson;
    const std::string speed = "\"speed_kph\": 60.0";
    const std::size_t position = invalid.find(speed);
    require(position != std::string::npos, "test fixture must contain speed_kph");
    invalid.replace(position, speed.size(), "\"speed_kph\": 60.0, \"travel_minutes\": 2.0");
    requireThrows([&]() { (void)parse(invalid); }, "not both");
}

void testHaversineDistanceIsFiniteAndPositive() {
    const double distance = dream::haversineDistanceMeters({0.0, 0.0}, {0.01, 0.0});
    require(std::isfinite(distance) && distance > 1000.0 && distance < 1200.0,
            "haversine distance should be a finite metre value");
}

}  // namespace

int main() {
    try {
        testLoadsAndOptimizesGeographicNetwork();
        testRouteGeoJsonFollowsRoadGeometryDirection();
        testRejectsCoordinatesOutsideWgs84Bounds();
        testRejectsMissingRoadEndpoints();
        testRejectsMisalignedRoadGeometry();
        testRejectsDuplicateJsonKeys();
        testRejectsConflictingTravelCostInputs();
        testHaversineDistanceIsFiniteAndPositive();
        std::cout << "All DREAM GeoJSON tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "GeoJSON test failure: " << error.what() << '\n';
        return 1;
    }
}
