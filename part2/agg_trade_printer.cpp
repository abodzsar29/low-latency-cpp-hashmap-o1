#include "agg_trade_printer.hpp"

#include <ostream>

void print_trade_list(std::ostream& out, const std::vector<AggTrade>& trades) {
  out << "[\n";
  for (std::size_t i = 0; i < trades.size(); ++i) {
    const AggTrade& trade = trades[i];
    out << "  {\n";
    out << "    \"a\": " << trade.a << ",\n";
    out << "    \"p\": \"" << trade.p << "\",\n";
    out << "    \"q\": \"" << trade.q << "\",\n";
    out << "    \"f\": " << trade.f << ",\n";
    out << "    \"l\": " << trade.l << ",\n";
    out << "    \"T\": " << trade.T << ",\n";
    out << "    \"m\": " << (trade.m ? "true" : "false") << '\n';
    out << "  }";
    if (i + 1U != trades.size()) {
      out << ',';
    }
    out << '\n';
  }
  out << "]\n";
}
