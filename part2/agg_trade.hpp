#ifndef PART2_AGG_TRADE_HPP
#define PART2_AGG_TRADE_HPP

#include <cstdint>
#include <string_view>

struct AggTrade {
  std::uint64_t a = 0;
  std::uint64_t f = 0;
  std::uint64_t l = 0;
  std::uint64_t T = 0;
  bool m = false;
  std::string_view p;
  std::string_view q;
};

#endif
