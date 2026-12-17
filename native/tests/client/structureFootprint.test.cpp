#include <tuple>

#include "base/host.h"
#include "base/inexact.h"
#include "base/test.h"
#include "client/world/structureFootprint.h"

namespace cl::client {

static double outerRadius(std::string name);

static base::Json balance() {
  static thread_local const auto value = base::readJsonFile(base::contentPath("balance.json"));
  return value;
}

static base::Json rigs() {
  static thread_local const auto value = base::readJsonFile(base::repoPath("art/models/structures_table.json"));
  return value;
}

static base::Json units() {
  static thread_local const auto value = base::readJsonFile(base::repoPath("art/models/units_table.json"));
  return value;
}

namespace {

struct GeometryFileMeshesPrimitivesAttributes {
  double POSITION;
};
CL_FIELDS(GeometryFileMeshesPrimitivesAttributes, POSITION);

struct GeometryFileMeshesPrimitives {
  base::Ref<GeometryFileMeshesPrimitivesAttributes> attributes;
};
CL_FIELDS(GeometryFileMeshesPrimitives, attributes);

struct GeometryFileMeshes {
  base::Array<base::Ref<GeometryFileMeshesPrimitives>> primitives;
};
CL_FIELDS(GeometryFileMeshes, primitives);

struct GeometryFileAccessors {
  double bufferView;
  double componentType;
  std::string type;
  double count;
  base::Opt<double> byteOffset = base::none;
};
CL_FIELDS(GeometryFileAccessors, bufferView, componentType, type, count, byteOffset);

struct GeometryFileBufferViews {
  base::Opt<double> byteOffset = base::none;
  base::Opt<double> byteStride = base::none;
};
CL_FIELDS(GeometryFileBufferViews, byteOffset, byteStride);

struct GeometryFile {
  base::Array<base::Ref<GeometryFileMeshes>> meshes;
  base::Array<base::Ref<GeometryFileAccessors>> accessors;
  base::Array<base::Ref<GeometryFileBufferViews>> bufferViews;
};
CL_FIELDS(GeometryFile, meshes, accessors, bufferViews);

}  // namespace

static double outerRadius(std::string name) {
  const std::string rel = name == "relay" ? base::cat("art/models/field/units/", name, ".glb") : base::cat("art/world/gen/holdfast/", name, ".glb");
  const std::string buf = base::readTextFile(base::repoPath(rel));
  const auto readUInt32LE = [&](double offset) {
    const auto start = static_cast<std::string::size_type>(offset);
    return base::bitAnd(buf.at(start), 255) + 256 * base::bitAnd(buf.at(start + 1), 255) + 65536 * base::bitAnd(buf.at(start + 2), 255) +
           16777216 * base::bitAnd(buf.at(start + 3), 255);
  };
  const auto readFloatLE = [&](double offset) {
    const double bits = readUInt32LE(offset);
    const double sign = bits >= 0x80000000 ? -1 : 1;
    const double exponent = base::bitAnd(base::ushr(bits, 23), 255);
    const double fraction = base::bitAnd(bits, 0x7fffff);
    if (exponent == 255) return fraction == 0 ? sign * base::Infinity : base::NaN;
    if (exponent == 0) return sign * fraction * base::inexact::pow(2, -149);
    return sign * (1 + fraction / 8388608) * base::inexact::pow(2, exponent - 127);
  };
  const double jsonEnd = 20 + readUInt32LE(12);
  const auto gltf = base::castJson<base::Ref<GeometryFile>>(base::Json::parse(buf.substr(20, static_cast<std::string::size_type>(jsonEnd - 20))));
  double radius = 0;
  for (const auto& mesh : gltf->meshes) {
    for (const auto& primitive : mesh->primitives) {
      const auto a = gltf->accessors[primitive->attributes->POSITION];
      test::equal(a->componentType, 5126);
      test::equal(a->type, "VEC3");
      const auto view = gltf->bufferViews[a->bufferView];
      const double start = jsonEnd + 8 + view->byteOffset.orElse(0) + a->byteOffset.orElse(0);
      for (double i = 0; i < a->count; i++) {
        const double offset = start + i * view->byteStride.orElse(12);
        const double x = readFloatLE(offset);
        const double z = readFloatLE(offset + 8);
        radius = base::max(radius, base::inexact::hypot(x, z));
      }
    }
  }
  test::ok(radius > 0);
  return radius;
}

CL_TEST("all irregular structure hulls fit the live collision radius at every heading") {
  const auto structures = balance()["structures"];
  for (const auto& [name, authored, collision] : base::Array<std::tuple<std::string, double, double>>{
           {"node", rigs()["node"]["radius"].asNumber(), structures["outer"]["radius"].asNumber()},
           {"node", rigs()["node"]["radius"].asNumber(), structures["middle"]["radius"].asNumber()},
           {"gate", rigs()["gate"]["radius"].asNumber(), structures["gate"]["radius"].asNumber()},
           {"core", rigs()["core"]["radius"].asNumber(), structures["core"]["radius"].asNumber()},
           {"relay", units()["relay"]["radius"].asNumber(), balance()["objectives"]["relay"]["radius"].asNumber()},
       }) {
    const double actual = outerRadius(name);
    const double fitted = actual * fitStructureFootprint(authored, collision);
    test::ok(fitted <= collision, base::cat(name, " reaches ", fitted, " m outside its ", collision, " m footprint"));
    if (actual < collision) test::equal(fitted, actual);
  }
}

}  // namespace cl::client
