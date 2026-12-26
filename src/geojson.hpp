#ifndef DREAM_GEOJSON_HPP
#define DREAM_GEOJSON_HPP

#include "evacuation.hpp"

#include <iosfwd>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dream {

struct GeoCoordinate {
    double longitude{0.0};
    double latitude{0.0};
};

struct GeoNetwork {
    Network network;
    std::map<std::string, GeoCoordinate> node_coordinates;
    std::map<std::pair<std::string, std::string>, std::vector<GeoCoordinate>> road_geometries;
};

double haversineDistanceMeters(const GeoCoordinate& first, const GeoCoordinate& second);

GeoNetwork loadGeoJson(std::istream& input, const std::string& source_name = "GeoJSON");

void writeEvacuationGeoJson(std::ostream& output,
                            const GeoNetwork& geographic_network,
                            const EvacuationResult& result);

}  // namespace dream

#endif  // DREAM_GEOJSON_HPP
