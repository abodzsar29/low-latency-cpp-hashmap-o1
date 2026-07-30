#ifndef PART2_AGG_TRADE_PARSER_HPP
#define PART2_AGG_TRADE_PARSER_HPP

#include <cstddef>
#include <string_view>
#include <vector>

#include "agg_trade.hpp"

bool parse_trade_object(const char* data, std::size_t length, AggTrade& trade);
bool parse_rest_trade_batch(const char* data,
                            std::size_t length,
                            std::vector<AggTrade>& trades);
bool parse_ws_trade(std::string_view payload, AggTrade& trade);

#endif
