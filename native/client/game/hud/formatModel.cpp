#include "client/game/hud/formatModel.h"

namespace cl::client {

std::string formatClock(double seconds) {
  const double time = base::max(0, base::floor(seconds));
  return base::cat(base::floor(time / 60), ":", base::padStart(base::str(base::mod(time, 60)), 2, "0"));
}

double fraction(double value, double maximum) {
  return maximum > 0 ? base::max(0, base::min(1, value / maximum)) : 0;
}

std::string playerName(base::Array<base::Ref<PlayerNameRoster>> roster, double seat) {
  const auto player = roster.find([&](base::Ref<PlayerNameRoster> player) { return player->seat == seat; });
  return player ? (*player)->name : base::cat("Seat ", seat + 1);
}

base::Ref<NumberFormat> numberFormat() {
  static thread_local const base::Record<base::Ref<NumberFormat>> formats = {
      {"en-US", base::make<NumberFormat>({.format = [](double number) -> std::string {
         if (base::isNaN(number)) return "NaN";
         const std::string sign = number < 0 || (number == 0 && 1.0 / number < 0) ? "-" : "";
         if (!base::isFinite(number)) return sign + "∞";

         const std::string decimal = base::str(base::abs(number));
         const double exponentAt = base::indexOf(decimal, "e");
         const std::string mantissa = exponentAt < 0 ? decimal : base::slice(decimal, 0, exponentAt);
         const double exponent = exponentAt < 0 ? 0 : base::toNumber(base::slice(decimal, exponentAt + 1));
         const double point = base::indexOf(mantissa, ".");
         const double wholeLength = (point < 0 ? base::length(mantissa) : point) + exponent;
         std::string digits = base::replace(mantissa, ".", "");
         if (wholeLength < 0) digits = base::repeat("0", -wholeLength) + digits;
         const double split = base::max(0, wholeLength);
         digits = base::padEnd(digits, split, "0");
         std::string whole = split == 0 ? "0" : base::slice(digits, 0, split);
         std::string decimals = base::slice(digits, split, split + 3);
         if (base::charCodeAt(digits, split + 3) >= 53) {
           std::string rounded = whole + decimals;
           double i = base::length(rounded);
           while (i > 0 && base::charAt(rounded, i - 1) == "9") i--;
           rounded = (i == 0 ? "1" : base::slice(rounded, 0, i - 1) + base::fromCharCode(base::charCodeAt(rounded, i - 1) + 1)) +
                     base::repeat("0", base::length(rounded) - i);
           whole = base::slice(rounded, 0, -3);
           decimals = base::slice(rounded, -3);
         }
         while (base::endsWith(decimals, "0")) decimals = base::slice(decimals, 0, -1);
         for (double i = base::length(whole) - 3; i > 0; i -= 3) {
           whole = base::slice(whole, 0, i) + "," + base::slice(whole, i);
         }
         return sign + whole + (decimals.empty() ? "" : "." + decimals);
       }})}};
  return formats["en-US"];
}

}  // namespace cl::client
