#include "geojson.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iterator>
#include <limits>
#include <locale>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace dream {
namespace {

constexpr double kEarthRadiusMeters = 6371008.8;
constexpr double kPi = 3.14159265358979323846;
constexpr double kEndpointToleranceMeters = 500.0;
constexpr std::size_t kMaximumInputBytes = 64U * 1024U * 1024U;
constexpr std::size_t kMaximumJsonDepth = 128U;

struct JsonValue {
    enum class Kind { Null, Boolean, Number, String, Array, Object };

    Kind kind{Kind::Null};
    bool boolean{false};
    std::string scalar;
    std::vector<JsonValue> array;
    std::map<std::string, JsonValue> object;

    const JsonValue& require(const std::string& key, const std::string& context) const {
        if (kind != Kind::Object) {
            throw std::invalid_argument(context + " must be a JSON object");
        }
        const auto found = object.find(key);
        if (found == object.end()) {
            throw std::invalid_argument(context + " is missing required property '" + key + "'");
        }
        return found->second;
    }

    const JsonValue* find(const std::string& key) const {
        if (kind != Kind::Object) {
            return nullptr;
        }
        const auto found = object.find(key);
        return found == object.end() ? nullptr : &found->second;
    }

    const std::vector<JsonValue>& asArray(const std::string& context) const {
        if (kind != Kind::Array) {
            throw std::invalid_argument(context + " must be an array");
        }
        return array;
    }

    std::string asString(const std::string& context) const {
        if (kind != Kind::String) {
            throw std::invalid_argument(context + " must be a string");
        }
        return scalar;
    }

    double asDouble(const std::string& context) const {
        if (kind != Kind::Number) {
            throw std::invalid_argument(context + " must be a JSON number");
        }
        std::size_t consumed = 0U;
        double value = 0.0;
        try {
            value = std::stod(scalar, &consumed);
        } catch (const std::exception&) {
            throw std::invalid_argument(context + " is not a representable number");
        }
        if (consumed != scalar.size() || !std::isfinite(value)) {
            throw std::invalid_argument(context + " must be finite");
        }
        return value;
    }

    std::int64_t asInteger(const std::string& context) const {
        if (kind != Kind::Number) {
            throw std::invalid_argument(context + " must be a JSON integer");
        }
        std::int64_t value = 0;
        const char* begin = scalar.data();
        const char* end = begin + scalar.size();
        const auto parsed = std::from_chars(begin, end, value);
        if (parsed.ec != std::errc{} || parsed.ptr != end) {
            throw std::invalid_argument(context + " must be a representable JSON integer");
        }
        return value;
    }

    bool asBoolean(const std::string& context) const {
        if (kind != Kind::Boolean) {
            throw std::invalid_argument(context + " must be a boolean");
        }
        return boolean;
    }
};

class JsonParser {
public:
    JsonParser(const std::string& input, const std::string& source_name)
        : input_(input), source_name_(source_name) {}

    JsonValue parse() {
        skipWhitespace();
        JsonValue value = parseValue(0U);
        skipWhitespace();
        if (position_ != input_.size()) {
            fail("unexpected trailing content");
        }
        return value;
    }

private:
    const std::string& input_;
    const std::string& source_name_;
    std::size_t position_{0U};

    [[noreturn]] void fail(const std::string& message) const {
        throw std::invalid_argument(source_name_ + ": invalid JSON at byte " +
                                    std::to_string(position_) + ": " + message);
    }

    void skipWhitespace() {
        while (position_ < input_.size()) {
            const char character = input_[position_];
            if (character == ' ' || character == '\t' || character == '\n' || character == '\r') {
                ++position_;
            } else {
                break;
            }
        }
    }

    bool consume(char expected) {
        if (position_ < input_.size() && input_[position_] == expected) {
            ++position_;
            return true;
        }
        return false;
    }

    void expect(char expected) {
        if (!consume(expected)) {
            fail(std::string("expected '") + expected + "'");
        }
    }

    static void appendUtf8(std::string& output, std::uint32_t codepoint) {
        if (codepoint <= 0x7fU) {
            output.push_back(static_cast<char>(codepoint));
        } else if (codepoint <= 0x7ffU) {
            output.push_back(static_cast<char>(0xc0U | (codepoint >> 6U)));
            output.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
        } else if (codepoint <= 0xffffU) {
            output.push_back(static_cast<char>(0xe0U | (codepoint >> 12U)));
            output.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3fU)));
            output.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
        } else {
            output.push_back(static_cast<char>(0xf0U | (codepoint >> 18U)));
            output.push_back(static_cast<char>(0x80U | ((codepoint >> 12U) & 0x3fU)));
            output.push_back(static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3fU)));
            output.push_back(static_cast<char>(0x80U | (codepoint & 0x3fU)));
        }
    }

    std::uint32_t readHexQuad() {
        if (input_.size() - position_ < 4U) {
            fail("incomplete Unicode escape");
        }
        std::uint32_t value = 0U;
        for (std::size_t index = 0U; index < 4U; ++index) {
            const char digit = input_[position_++];
            value *= 16U;
            if (digit >= '0' && digit <= '9') {
                value += static_cast<std::uint32_t>(digit - '0');
            } else if (digit >= 'a' && digit <= 'f') {
                value += static_cast<std::uint32_t>(digit - 'a' + 10);
            } else if (digit >= 'A' && digit <= 'F') {
                value += static_cast<std::uint32_t>(digit - 'A' + 10);
            } else {
                fail("invalid hexadecimal digit in Unicode escape");
            }
        }
        return value;
    }

    std::string parseString() {
        expect('"');
        std::string value;
        while (position_ < input_.size()) {
            const unsigned char character = static_cast<unsigned char>(input_[position_++]);
            if (character == static_cast<unsigned char>('"')) {
                return value;
            }
            if (character < 0x20U) {
                fail("unescaped control character in string");
            }
            if (character != static_cast<unsigned char>('\\')) {
                value.push_back(static_cast<char>(character));
                continue;
            }
            if (position_ >= input_.size()) {
                fail("incomplete string escape");
            }
            const char escape = input_[position_++];
            switch (escape) {
                case '"': value.push_back('"'); break;
                case '\\': value.push_back('\\'); break;
                case '/': value.push_back('/'); break;
                case 'b': value.push_back('\b'); break;
                case 'f': value.push_back('\f'); break;
                case 'n': value.push_back('\n'); break;
                case 'r': value.push_back('\r'); break;
                case 't': value.push_back('\t'); break;
                case 'u': {
                    std::uint32_t codepoint = readHexQuad();
                    if (codepoint >= 0xd800U && codepoint <= 0xdbffU) {
                        if (input_.size() - position_ < 6U ||
                            input_[position_] != '\\' || input_[position_ + 1U] != 'u') {
                            fail("high surrogate must be followed by a low surrogate");
                        }
                        position_ += 2U;
                        const std::uint32_t low = readHexQuad();
                        if (low < 0xdc00U || low > 0xdfffU) {
                            fail("invalid low surrogate in Unicode escape");
                        }
                        codepoint = 0x10000U + ((codepoint - 0xd800U) << 10U) + (low - 0xdc00U);
                    } else if (codepoint >= 0xdc00U && codepoint <= 0xdfffU) {
                        fail("unexpected low surrogate in Unicode escape");
                    }
                    appendUtf8(value, codepoint);
                    break;
                }
                default: fail("unsupported string escape");
            }
        }
        fail("unterminated string");
    }

    JsonValue parseNumber() {
        const std::size_t start = position_;
        consume('-');
        if (consume('0')) {
            if (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
                fail("leading zero in JSON number");
            }
        } else {
            if (position_ >= input_.size() || input_[position_] < '1' || input_[position_] > '9') {
                fail("invalid JSON number");
            }
            while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
                ++position_;
            }
        }
        if (consume('.')) {
            const std::size_t fraction_start = position_;
            while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
                ++position_;
            }
            if (fraction_start == position_) {
                fail("fraction must contain at least one digit");
            }
        }
        if (consume('e') || consume('E')) {
            if (!consume('+')) {
                consume('-');
            }
            const std::size_t exponent_start = position_;
            while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
                ++position_;
            }
            if (exponent_start == position_) {
                fail("exponent must contain at least one digit");
            }
        }
        JsonValue value;
        value.kind = JsonValue::Kind::Number;
        value.scalar = input_.substr(start, position_ - start);
        std::size_t consumed = 0U;
        try {
            const double parsed = std::stod(value.scalar, &consumed);
            if (consumed != value.scalar.size() || !std::isfinite(parsed)) {
                fail("number is outside the finite numeric range");
            }
        } catch (const std::exception&) {
            fail("number is outside the finite numeric range");
        }
        return value;
    }

    JsonValue parseValue(std::size_t depth) {
        if (depth > kMaximumJsonDepth) {
            fail("maximum JSON nesting depth exceeded");
        }
        skipWhitespace();
        if (position_ >= input_.size()) {
            fail("unexpected end of input");
        }
        const char character = input_[position_];
        if (character == '{') {
            ++position_;
            JsonValue value;
            value.kind = JsonValue::Kind::Object;
            skipWhitespace();
            if (consume('}')) {
                return value;
            }
            while (true) {
                skipWhitespace();
                if (position_ >= input_.size() || input_[position_] != '"') {
                    fail("object property name must be a string");
                }
                const std::string key = parseString();
                skipWhitespace();
                expect(':');
                JsonValue member = parseValue(depth + 1U);
                if (!value.object.emplace(key, std::move(member)).second) {
                    fail("duplicate object property '" + key + "'");
                }
                skipWhitespace();
                if (consume('}')) {
                    break;
                }
                expect(',');
            }
            return value;
        }
        if (character == '[') {
            ++position_;
            JsonValue value;
            value.kind = JsonValue::Kind::Array;
            skipWhitespace();
            if (consume(']')) {
                return value;
            }
            while (true) {
                value.array.push_back(parseValue(depth + 1U));
                skipWhitespace();
                if (consume(']')) {
                    break;
                }
                expect(',');
            }
            return value;
        }
        if (character == '"') {
            JsonValue value;
            value.kind = JsonValue::Kind::String;
            value.scalar = parseString();
            return value;
        }
        if (character == '-' || (character >= '0' && character <= '9')) {
            return parseNumber();
        }
        const auto parseLiteral = [this](const std::string& literal, JsonValue::Kind kind, bool boolean) {
            if (input_.compare(position_, literal.size(), literal) != 0) {
                fail("unexpected token");
            }
            position_ += literal.size();
            JsonValue value;
            value.kind = kind;
            value.boolean = boolean;
            return value;
        };
        if (character == 't') return parseLiteral("true", JsonValue::Kind::Boolean, true);
        if (character == 'f') return parseLiteral("false", JsonValue::Kind::Boolean, false);
        if (character == 'n') return parseLiteral("null", JsonValue::Kind::Null, false);
        fail("unexpected token");
    }
};

std::pair<std::string, std::string> canonicalRoadKey(const std::string& first,
                                                      const std::string& second) {
    return first < second ? std::make_pair(first, second) : std::make_pair(second, first);
}

std::string nodeTypeName(NodeType type) {
    switch (type) {
        case NodeType::Origin: return "ORIGIN";
        case NodeType::Intersection: return "INTERSECTION";
        case NodeType::Shelter: return "SHELTER";
    }
    throw std::logic_error("unknown node type");
}

const JsonValue& requiredProperties(const JsonValue& feature, const std::string& context) {
    const JsonValue& properties = feature.require("properties", context);
    if (properties.kind != JsonValue::Kind::Object) {
        throw std::invalid_argument(context + ".properties must be a JSON object");
    }
    return properties;
}

GeoCoordinate parseCoordinate(const JsonValue& value, const std::string& context) {
    const auto& coordinates = value.asArray(context);
    if (coordinates.size() < 2U || coordinates.size() > 3U) {
        throw std::invalid_argument(context + " must contain longitude, latitude, and optional altitude");
    }
    GeoCoordinate coordinate;
    coordinate.longitude = coordinates[0].asDouble(context + "[0]");
    coordinate.latitude = coordinates[1].asDouble(context + "[1]");
    if (coordinate.longitude < -180.0 || coordinate.longitude > 180.0 ||
        coordinate.latitude < -90.0 || coordinate.latitude > 90.0) {
        throw std::invalid_argument(context + " is outside WGS84 longitude/latitude bounds");
    }
    if (coordinates.size() == 3U) {
        (void)coordinates[2].asDouble(context + "[2]");
    }
    return coordinate;
}

std::vector<GeoCoordinate> parseLineString(const JsonValue& value, const std::string& context) {
    const auto& entries = value.asArray(context);
    if (entries.size() < 2U) {
        throw std::invalid_argument(context + " must contain at least two positions");
    }
    std::vector<GeoCoordinate> coordinates;
    coordinates.reserve(entries.size());
    for (std::size_t index = 0U; index < entries.size(); ++index) {
        coordinates.push_back(parseCoordinate(entries[index], context + "[" + std::to_string(index) + "]"));
    }
    return coordinates;
}

double lineLengthMeters(const std::vector<GeoCoordinate>& coordinates) {
    double length = 0.0;
    for (std::size_t index = 1U; index < coordinates.size(); ++index) {
        length += haversineDistanceMeters(coordinates[index - 1U], coordinates[index]);
        if (!std::isfinite(length)) {
            throw std::invalid_argument("road geometry length is outside the supported numeric range");
        }
    }
    if (length <= 0.0) {
        throw std::invalid_argument("road geometry must have a positive length");
    }
    return length;
}

double optionalNumber(const JsonValue& properties,
                      const std::string& key,
                      double default_value,
                      const std::string& context) {
    const JsonValue* value = properties.find(key);
    return value == nullptr ? default_value : value->asDouble(context + "." + key);
}

bool optionalBoolean(const JsonValue& properties,
                     const std::string& key,
                     bool default_value,
                     const std::string& context) {
    const JsonValue* value = properties.find(key);
    return value == nullptr ? default_value : value->asBoolean(context + "." + key);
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

void writeCoordinate(std::ostream& output, const GeoCoordinate& coordinate) {
    output << '[' << coordinate.longitude << ", " << coordinate.latitude << ']';
}

void writeLineCoordinates(std::ostream& output, const std::vector<GeoCoordinate>& coordinates) {
    output << '[';
    for (std::size_t index = 0U; index < coordinates.size(); ++index) {
        if (index > 0U) output << ", ";
        writeCoordinate(output, coordinates[index]);
    }
    output << ']';
}

std::vector<GeoCoordinate> buildRouteGeometry(const GeoNetwork& geographic_network,
                                               const RouteAllocation& allocation) {
    std::vector<GeoCoordinate> route;
    if (allocation.path.size() < 2U) {
        throw std::logic_error("cannot export a route with fewer than two nodes");
    }
    for (std::size_t index = 1U; index < allocation.path.size(); ++index) {
        const std::string& from = allocation.path[index - 1U];
        const std::string& to = allocation.path[index];
        const auto key = canonicalRoadKey(from, to);
        const auto found = geographic_network.road_geometries.find(key);
        if (found == geographic_network.road_geometries.end()) {
            throw std::logic_error("route references a road without geographic geometry: " + from + " -> " + to);
        }
        std::vector<GeoCoordinate> segment = found->second;
        const GeoCoordinate& from_coordinate = geographic_network.node_coordinates.at(from);
        const double forward_distance = haversineDistanceMeters(segment.front(), from_coordinate);
        const double reverse_distance = haversineDistanceMeters(segment.back(), from_coordinate);
        if (reverse_distance < forward_distance) {
            std::reverse(segment.begin(), segment.end());
        }
        if (route.empty()) {
            route.insert(route.end(), segment.begin(), segment.end());
        } else {
            const double join_distance = haversineDistanceMeters(route.back(), segment.front());
            if (join_distance > 1.0) {
                route.push_back(segment.front());
            }
            route.insert(route.end(), segment.begin() + 1, segment.end());
        }
    }
    if (route.size() < 2U) {
        throw std::logic_error("exported route geometry must contain at least two positions");
    }
    return route;
}

}  // namespace

double haversineDistanceMeters(const GeoCoordinate& first, const GeoCoordinate& second) {
    const double latitude1 = first.latitude * kPi / 180.0;
    const double latitude2 = second.latitude * kPi / 180.0;
    const double latitude_delta = (second.latitude - first.latitude) * kPi / 180.0;
    const double longitude_delta = (second.longitude - first.longitude) * kPi / 180.0;
    const double sin_latitude = std::sin(latitude_delta / 2.0);
    const double sin_longitude = std::sin(longitude_delta / 2.0);
    const double raw_a = sin_latitude * sin_latitude +
                         std::cos(latitude1) * std::cos(latitude2) *
                         sin_longitude * sin_longitude;
    const double a = std::max(0.0, std::min(1.0, raw_a));
    return 2.0 * kEarthRadiusMeters * std::asin(std::sqrt(a));
}

GeoNetwork loadGeoJson(std::istream& input, const std::string& source_name) {
    std::string text;
    char buffer[8192];
    while (input) {
        input.read(buffer, static_cast<std::streamsize>(sizeof(buffer)));
        const std::streamsize count = input.gcount();
        if (count > 0) {
            const std::size_t chunk_size = static_cast<std::size_t>(count);
            if (chunk_size > kMaximumInputBytes - text.size()) {
                throw std::invalid_argument(source_name + ": GeoJSON input exceeds the 64 MiB safety limit");
            }
            text.append(buffer, chunk_size);
        }
    }
    if (input.bad()) {
        throw std::runtime_error(source_name + ": I/O failure while reading GeoJSON input");
    }
    if (text.empty()) {
        throw std::invalid_argument(source_name + ": GeoJSON input is empty");
    }
    if (text.size() > kMaximumInputBytes) {
        throw std::invalid_argument(source_name + ": GeoJSON input exceeds the 64 MiB safety limit");
    }

    const JsonValue root = JsonParser(text, source_name).parse();
    if (root.require("type", source_name).asString(source_name + ".type") != "FeatureCollection") {
        throw std::invalid_argument(source_name + ": top-level GeoJSON type must be FeatureCollection");
    }
    const auto& features = root.require("features", source_name).asArray(source_name + ".features");
    if (features.empty()) {
        throw std::invalid_argument(source_name + ": FeatureCollection must contain at least one feature");
    }

    GeoNetwork geographic_network;
    std::size_t origin_count = 0U;
    std::size_t shelter_count = 0U;

    for (std::size_t index = 0U; index < features.size(); ++index) {
        const JsonValue& feature = features[index];
        const std::string context = source_name + ".features[" + std::to_string(index) + "]";
        if (feature.require("type", context).asString(context + ".type") != "Feature") {
            throw std::invalid_argument(context + ".type must be Feature");
        }
        const JsonValue& properties = requiredProperties(feature, context);
        const std::string kind = properties.require("kind", context + ".properties")
                                     .asString(context + ".properties.kind");
        const JsonValue& geometry = feature.require("geometry", context);
        if (geometry.kind != JsonValue::Kind::Object) {
            throw std::invalid_argument(context + ".geometry must be an object");
        }
        if (kind != "node" && kind != "road") {
            throw std::invalid_argument(context + ".properties.kind must be 'node' or 'road'");
        }
        if (kind != "node") {
            continue;
        }
        if (geometry.require("type", context + ".geometry").asString(context + ".geometry.type") != "Point") {
            throw std::invalid_argument(context + ": node geometry must be Point");
        }

        Node node;
        node.id = properties.require("id", context + ".properties").asString(context + ".properties.id");
        node.name = properties.require("name", context + ".properties").asString(context + ".properties.name");
        const std::string type = properties.require("node_type", context + ".properties")
                                     .asString(context + ".properties.node_type");
        if (type == "ORIGIN") {
            node.type = NodeType::Origin;
        } else if (type == "INTERSECTION") {
            node.type = NodeType::Intersection;
        } else if (type == "SHELTER") {
            node.type = NodeType::Shelter;
        } else {
            throw std::invalid_argument(context + ".properties.node_type must be ORIGIN, INTERSECTION, or SHELTER");
        }
        node.demand = properties.require("demand", context + ".properties")
                          .asInteger(context + ".properties.demand");
        node.shelter_capacity = properties.require("shelter_capacity", context + ".properties")
                                    .asInteger(context + ".properties.shelter_capacity");
        const GeoCoordinate coordinate =
            parseCoordinate(geometry.require("coordinates", context + ".geometry"), context + ".geometry.coordinates");
        geographic_network.network.addNode(node);
        geographic_network.node_coordinates.emplace(node.id, coordinate);
        if (node.type == NodeType::Origin) {
            ++origin_count;
        } else if (node.type == NodeType::Shelter) {
            ++shelter_count;
        }
    }

    if (origin_count == 0U || shelter_count == 0U) {
        throw std::invalid_argument(source_name + ": GeoJSON network requires at least one ORIGIN and one SHELTER node");
    }

    for (std::size_t index = 0U; index < features.size(); ++index) {
        const JsonValue& feature = features[index];
        const std::string context = source_name + ".features[" + std::to_string(index) + "]";
        const JsonValue& properties = requiredProperties(feature, context);
        const std::string kind = properties.require("kind", context + ".properties")
                                     .asString(context + ".properties.kind");
        if (kind != "road") {
            continue;
        }
        const JsonValue& geometry = feature.require("geometry", context);
        if (geometry.require("type", context + ".geometry").asString(context + ".geometry.type") != "LineString") {
            throw std::invalid_argument(context + ": road geometry must be LineString");
        }
        const std::string from = properties.require("from", context + ".properties")
                                     .asString(context + ".properties.from");
        const std::string to = properties.require("to", context + ".properties")
                                   .asString(context + ".properties.to");
        const auto from_it = geographic_network.node_coordinates.find(from);
        const auto to_it = geographic_network.node_coordinates.find(to);
        if (from_it == geographic_network.node_coordinates.end() ||
            to_it == geographic_network.node_coordinates.end()) {
            throw std::invalid_argument(context + ": road references an unknown node: " + from + " -> " + to);
        }
        std::vector<GeoCoordinate> coordinates =
            parseLineString(geometry.require("coordinates", context + ".geometry"),
                            context + ".geometry.coordinates");
        const double length_meters = lineLengthMeters(coordinates);
        const GeoCoordinate& from_coordinate = from_it->second;
        const GeoCoordinate& to_coordinate = to_it->second;
        const double direct_from_error = haversineDistanceMeters(coordinates.front(), from_coordinate);
        const double direct_to_error = haversineDistanceMeters(coordinates.back(), to_coordinate);
        const double reverse_from_error = haversineDistanceMeters(coordinates.back(), from_coordinate);
        const double reverse_to_error = haversineDistanceMeters(coordinates.front(), to_coordinate);
        const bool direct_aligned = direct_from_error <= kEndpointToleranceMeters &&
                                    direct_to_error <= kEndpointToleranceMeters;
        const bool reverse_aligned = reverse_from_error <= kEndpointToleranceMeters &&
                                     reverse_to_error <= kEndpointToleranceMeters;
        if (!direct_aligned && !reverse_aligned) {
            throw std::invalid_argument(context + ": road geometry endpoints must be within 500 metres of its declared nodes");
        }

        Road road;
        road.from = from;
        road.to = to;
        road.capacity = properties.require("capacity", context + ".properties")
                            .asInteger(context + ".properties.capacity");
        const JsonValue* travel_minutes = properties.find("travel_minutes");
        const JsonValue* speed_kph = properties.find("speed_kph");
        if (travel_minutes != nullptr && speed_kph != nullptr) {
            throw std::invalid_argument(context + ": provide travel_minutes or speed_kph, not both");
        }
        if (travel_minutes != nullptr) {
            road.travel_minutes = travel_minutes->asDouble(context + ".properties.travel_minutes");
        } else if (speed_kph != nullptr) {
            const double speed = speed_kph->asDouble(context + ".properties.speed_kph");
            if (speed <= 0.0) {
                throw std::invalid_argument(context + ".properties.speed_kph must be greater than zero");
            }
            const double meters_per_minute = speed * 1000.0 / 60.0;
            road.travel_minutes = length_meters / meters_per_minute;
        } else {
            throw std::invalid_argument(context + ": road requires travel_minutes or speed_kph");
        }
        road.open = optionalBoolean(properties, "open", true, context + ".properties");
        road.congestion_factor = optionalNumber(properties, "congestion_factor", 1.0, context + ".properties");

        geographic_network.network.addRoad(road);
        const auto key = canonicalRoadKey(from, to);
        if (!geographic_network.road_geometries.emplace(key, std::move(coordinates)).second) {
            throw std::invalid_argument(context + ": duplicate road geometry");
        }
    }

    if (geographic_network.network.roads().empty()) {
        throw std::invalid_argument(source_name + ": GeoJSON network requires at least one road");
    }
    return geographic_network;
}

void writeEvacuationGeoJson(std::ostream& output,
                            const GeoNetwork& geographic_network,
                            const EvacuationResult& result) {
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<double>::max_digits10);
    output << "{\n  \"type\": \"FeatureCollection\",\n  \"features\": [";
    bool first_feature = true;
    const auto beginFeature = [&output, &first_feature]() {
        output << (first_feature ? "\n" : ",\n");
        first_feature = false;
    };

    for (const Node& node : geographic_network.network.nodes()) {
        beginFeature();
        output << "    {\"type\": \"Feature\", \"geometry\": {\"type\": \"Point\", \"coordinates\": ";
        writeCoordinate(output, geographic_network.node_coordinates.at(node.id));
        output << "}, \"properties\": {\"kind\": \"node\", \"id\": ";
        writeJsonString(output, node.id);
        output << ", \"name\": ";
        writeJsonString(output, node.name);
        output << ", \"node_type\": ";
        writeJsonString(output, nodeTypeName(node.type));
        output << ", \"demand\": " << node.demand
               << ", \"shelter_capacity\": " << node.shelter_capacity << "}}";
    }

    for (const Road& road : geographic_network.network.roads()) {
        beginFeature();
        const auto geometry = geographic_network.road_geometries.find(canonicalRoadKey(road.from, road.to));
        if (geometry == geographic_network.road_geometries.end()) {
            throw std::logic_error("network road is missing its geographic geometry");
        }
        output << "    {\"type\": \"Feature\", \"geometry\": {\"type\": \"LineString\", \"coordinates\": ";
        writeLineCoordinates(output, geometry->second);
        output << "}, \"properties\": {\"kind\": \"road\", \"from\": ";
        writeJsonString(output, road.from);
        output << ", \"to\": ";
        writeJsonString(output, road.to);
        output << ", \"capacity\": " << road.capacity
               << ", \"travel_minutes\": " << road.travel_minutes
               << ", \"open\": " << (road.open ? "true" : "false")
               << ", \"congestion_factor\": " << road.congestion_factor << "}}";
    }

    for (std::size_t index = 0U; index < result.allocations.size(); ++index) {
        const RouteAllocation& allocation = result.allocations[index];
        const std::vector<GeoCoordinate> route = buildRouteGeometry(geographic_network, allocation);
        beginFeature();
        output << "    {\"type\": \"Feature\", \"geometry\": {\"type\": \"LineString\", \"coordinates\": ";
        writeLineCoordinates(output, route);
        output << "}, \"properties\": {\"kind\": \"evacuation_route\", \"route_id\": ";
        writeJsonString(output, "route-" + std::to_string(index + 1U));
        output << ", \"origin_id\": ";
        writeJsonString(output, allocation.origin_id);
        output << ", \"shelter_id\": ";
        writeJsonString(output, allocation.shelter_id);
        output << ", \"people\": " << allocation.people
               << ", \"travel_minutes\": " << allocation.travel_minutes
               << ", \"path\": [";
        for (std::size_t path_index = 0U; path_index < allocation.path.size(); ++path_index) {
            if (path_index > 0U) output << ", ";
            writeJsonString(output, allocation.path[path_index]);
        }
        output << "]}}";
    }

    if (!first_feature) output << '\n';
    output << "  ]\n}\n";
}

}  // namespace dream
