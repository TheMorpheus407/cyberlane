#include "server/basis.h"

namespace cl::server {

base::Ref<MatchBasis> createMatchBasis(base::Ref<league::MatchContent> content) {
  const auto ctx = sim::createContext(content->map, content->balance, content->mode, content->pricing);
  const auto balance = base::deepClone(ctx->balance);
  const auto pricing = base::deepClone(content->pricing);
  return base::make<MatchBasis>({
      .content = content,
      .ctx = ctx,
      .map = base::deepClone(ctx->map),
      .balance = balance,
      .mode = base::deepClone(ctx->mode),
      .pricing = pricing,
      .preview = sim::createSharedPreview(balance, pricing, ctx->windowTicks, ctx->teamSize),
  });
}

}  // namespace cl::server
