#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

base::Record<base::Array<double>> pocketDimensions();

bool openBay(std::string kind);

/** Reserve the roof, sign and steps before any level of detail arrives. */
base::Record<base::Array<double>> arcadeEnvelopes();

CL_ENUM_DECLARED(BuildingName);

/** Native UV architecture faces local +Z with its footprint centred at ground level. */
base::Array<BuildingName> buildingNames();

CL_ENUM_NAMED(BuildingName, (credence, "credence"), (bao, "bao"), (kestrel, "kestrel"), (longwave, "longwave"), (overvolt, "overvolt"),
              (spotless, "spotless"), (holdfast, "holdfast"), (charge, "charge"), (tenement, "tenement"), (courtyard, "courtyard"),
              (corner_house, "corner-house"), (substation, "substation"), (kiosk, "kiosk"), (transit_booth, "transit-booth"),
              (parcel_window, "parcel-window"), (canteen_window, "canteen-window"), (meter_room, "meter-room"), (cooler_booth, "cooler-booth"),
              (parts_locker, "parts-locker"), (stair_hall, "stair-hall"), (bao_arcade, "bao-arcade"), (longwave_arcade, "longwave-arcade"),
              (credence_gallery, "credence-gallery"), (service_row, "service-row"), (market_hall, "market-hall"),
              (credence_bourse, "credence-bourse"), (rail_terrace, "rail-terrace"), (kestrel_garage, "kestrel-garage"), (bao_corner, "bao-corner"),
              (wash_terrace, "wash-terrace"), (courtyard_west, "courtyard-west"), (trades_house, "trades-house"), (laundry_roof, "laundry-roof"),
              (brass_walkup, "brass-walkup"), (wash_line, "wash-line"), (salvage_winch, "salvage-winch"), (vendor_bank, "vendor-bank"),
              (charging_rack, "charging-rack"), (demolition_jib, "demolition-jib"), (relay_array, "relay-array"));

struct LodFiles {
  std::string high;
  std::string medium;
  std::string low;
};
CL_FIELDS(LodFiles, high, medium, low);

base::Record<base::Ref<LodFiles>> buildingAssets();

}  // namespace cl::client
