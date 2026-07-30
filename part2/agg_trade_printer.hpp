#ifndef PART2_AGG_TRADE_PRINTER_HPP
#define PART2_AGG_TRADE_PRINTER_HPP

#include <iosfwd>
#include <vector>

#include "agg_trade.hpp"

void print_trade_list(std::ostream& out, const std::vector<AggTrade>& trades);

#endif
