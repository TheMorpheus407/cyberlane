#pragma once

#include <string>

#include "base/base.h"
#include "client/world/buildings/catalog.h"

namespace cl::client {

base::Record<base::Array<double>> envelopes();

CL_ENUM_NAMED(BuildingKind, (credence, "credence"), (bao, "bao"), (kestrel, "kestrel"), (longwave, "longwave"), (spotless, "spotless"),
              (overvolt, "overvolt"), (holdfast, "holdfast"), (charge, "charge"), (tenement, "tenement"), (courtyard, "courtyard"),
              (corner_house, "corner-house"), (substation, "substation"), (kiosk, "kiosk"), (vehicle, "vehicle"), (planter, "planter"),
              (bench, "bench"), (market_hauler, "market-hauler"), (transit_booth, "transit-booth"), (planter_hazel, "planter-hazel"),
              (planter_rain, "planter-rain"), (bao_arcade, "bao-arcade"), (longwave_arcade, "longwave-arcade"),
              (credence_gallery, "credence-gallery"), (service_row, "service-row"), (market_hall, "market-hall"),
              (credence_bourse, "credence-bourse"), (rail_terrace, "rail-terrace"), (kestrel_garage, "kestrel-garage"), (bao_corner, "bao-corner"),
              (wash_terrace, "wash-terrace"), (courtyard_west, "courtyard-west"), (trades_house, "trades-house"), (laundry_roof, "laundry-roof"),
              (brass_walkup, "brass-walkup"), (parcel_window, "parcel-window"), (canteen_window, "canteen-window"), (meter_room, "meter-room"),
              (cooler_booth, "cooler-booth"), (parts_locker, "parts-locker"), (stair_hall, "stair-hall"), (wash_line, "wash-line"),
              (salvage_winch, "salvage-winch"), (vendor_bank, "vendor-bank"), (charging_rack, "charging-rack"), (demolition_jib, "demolition-jib"),
              (relay_array, "relay-array"));

CL_ENUM_NAMED(PocketKind, (parcel_window, "parcel-window"), (canteen_window, "canteen-window"), (meter_room, "meter-room"),
              (cooler_booth, "cooler-booth"), (parts_locker, "parts-locker"), (stair_hall, "stair-hall"));

bool isPocketKind(std::string name);

}  // namespace cl::client
