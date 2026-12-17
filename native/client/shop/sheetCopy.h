// Generic labels, player-facing families (matching docs/rules/buyable.md), one-sentence descriptions,
// and counterplay lines derived directly from @cyberlane/sim BLOCKS and DEFAULT_CATALOGUE.
#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/editorPrimitives.h"
#include "sim/programs/registry.h"
#include "sim/programs/types.h"

namespace cl::client {

CL_ENUM(ShopFamily, damage, control, protection, mobility, vision, summons, signature, conditions, other);

struct FamilyMeta {
  ShopFamily id;
  std::string label;
  std::string shortLabel;
};
CL_FIELDS(FamilyMeta, id, label, shortLabel);

base::Array<base::Ref<FamilyMeta>> FAMILY_ORDER();

struct CopyInfo {
  std::string summary;
  std::string counterplay;
};
CL_FIELDS(CopyInfo, summary, counterplay);

/** Picks the defining mechanic block of a compiled Program (signature > action > non-generic effect > distinctive delivery > damage). */
base::Null<std::string> primaryProgramBlock(base::Null<base::Ref<sim::CompiledProgram>> compiled);

base::Ref<FamilyMeta> familyMeta(ShopFamily id);

base::Ref<CopyInfo> describeBlock(std::string block, Blocks blocks = sim::BLOCKS());

struct AdditionInfoStep {
  std::string id;
  std::string block;
};
CL_FIELDS(AdditionInfoStep, id, block);

struct AdditionInfoResult {
  ShopFamily family;
  base::Ref<CopyInfo> copy;
};
CL_FIELDS(AdditionInfoResult, family, copy);

base::Ref<AdditionInfoResult> additionInfo(base::Ref<AdditionInfoStep> step);

struct DescribeStepStep {
  std::string block;
  std::string field;
};
CL_FIELDS(DescribeStepStep, block, field);

base::Ref<CopyInfo> describeStep(base::Ref<DescribeStepStep> step);

}  // namespace cl::client
