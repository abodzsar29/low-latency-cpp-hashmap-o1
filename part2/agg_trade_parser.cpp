#include "agg_trade_parser.hpp"

#include <cctype>
#include <cstdint>
#include <string_view>

namespace {

using Cursor = const char*;

// Skip insignificant JSON whitespace so the parser can stay byte-oriented
void skip_whitespace(Cursor& cursor, const Cursor end) {
  while (cursor < end &&
         std::isspace(static_cast<unsigned char>(*cursor)) != 0) {
    ++cursor;
  }
}

bool consume_char(Cursor& cursor, const Cursor end, const char expected) {
  skip_whitespace(cursor, end);
  if (cursor == end || *cursor != expected) {
    return false;
  }

  ++cursor;  // Consume the expected structural character
  return true;
}

// Parse a quoted JSON string as a view into the original message buffer.
// This keeps p and q zero-copy on the hot path.
bool parse_json_string_view(Cursor& cursor,
                            const Cursor end,
                            std::string_view& out) {
  skip_whitespace(cursor, end);
  if (cursor == end || *cursor != '"') {
    return false;
  }

  ++cursor;
  const Cursor start = cursor;
  while (cursor < end) {
    if (*cursor == '\\') {
      cursor += 2;  // Skip escaped character pairs
      continue;
    }

    if (*cursor == '"') {
      out = std::string_view(start, static_cast<std::size_t>(cursor - start));
      ++cursor;
      return true;
    }

    ++cursor;
  }

  return false;
}

bool parse_uint64(Cursor& cursor, const Cursor end, std::uint64_t& out) {
  skip_whitespace(cursor, end);
  if (cursor == end || *cursor < '0' || *cursor > '9') {
    return false;
  }

  std::uint64_t value = 0;
  while (cursor < end && *cursor >= '0' && *cursor <= '9') {
    value = value * 10U + static_cast<std::uint64_t>(*cursor - '0');  // Manual integer parsing
    ++cursor;
  }

  out = value;
  return true;
}

bool parse_bool(Cursor& cursor, const Cursor end, bool& out) {
  skip_whitespace(cursor, end);
  const std::ptrdiff_t remaining = end - cursor;
  if (remaining >= 4 && cursor[0] == 't' && cursor[1] == 'r' &&
      cursor[2] == 'u' && cursor[3] == 'e') {
    out = true;
    cursor += 4;
    return true;
  }

  if (remaining >= 5 && cursor[0] == 'f' && cursor[1] == 'a' &&
      cursor[2] == 'l' && cursor[3] == 's' && cursor[4] == 'e') {
    out = false;
    cursor += 5;
    return true;
  }

  return false;
}

// Skip nested objects or arrays for fields the parser does not care about.
bool skip_compound(Cursor& cursor,
                   const Cursor end,
                   const char open_char,
                   const char close_char) {
  if (cursor == end || *cursor != open_char) {
    return false;
  }

  int depth = 0;
  while (cursor < end) {
    if (*cursor == '"') {
      std::string_view ignored;
      if (!parse_json_string_view(cursor, end, ignored)) {
        return false;
      }
      continue;
    }

    if (*cursor == open_char) {
      ++depth;  // Enter a deeper nested level
    } else if (*cursor == close_char) {
      --depth;  // Leave one nested level
      ++cursor;
      if (depth == 0) {
        return true;
      }
      continue;
    }

    ++cursor;
  }

  return false;
}

bool skip_number(Cursor& cursor, const Cursor end) {
  skip_whitespace(cursor, end);
  if (cursor == end) {
    return false;
  }

  if (*cursor == '-') {
    ++cursor;  // Accept negative numeric literals when skipping unknown values
  }

  bool consumed = false;
  while (cursor < end && *cursor >= '0' && *cursor <= '9') {
    consumed = true;
    ++cursor;
  }

  if (cursor < end && *cursor == '.') {
    ++cursor;  // Skip decimal point for floating-point shaped values
    while (cursor < end && *cursor >= '0' && *cursor <= '9') {
      consumed = true;
      ++cursor;
    }
  }

  return consumed;
}

bool skip_literal(Cursor& cursor, const Cursor end, const char* literal) {
  const Cursor start = cursor;
  while (*literal != '\0') {
    if (cursor == end || *cursor != *literal) {
      cursor = start;
      return false;
    }
    ++cursor;
    ++literal;
  }
  return true;
}

// Skip values for unknown keys so the parser stays order-independent
bool skip_value(Cursor& cursor, const Cursor end) {
  skip_whitespace(cursor, end);
  if (cursor == end) {
    return false;
  }

  if (*cursor == '"') {
    std::string_view ignored;
    return parse_json_string_view(cursor, end, ignored);
  }

  if (*cursor == '{') {
    return skip_compound(cursor, end, '{', '}');
  }

  if (*cursor == '[') {
    return skip_compound(cursor, end, '[', ']');
  }

  if ((*cursor >= '0' && *cursor <= '9') || *cursor == '-') {
    return skip_number(cursor, end);
  }

  return skip_literal(cursor, end, "true") ||
         skip_literal(cursor, end, "false") ||
         skip_literal(cursor, end, "null");
}

// Scan one trade object once and extract only the required fields
bool parse_trade_object_cursor(Cursor& cursor, const Cursor end, AggTrade& trade) {
  if (!consume_char(cursor, end, '{')) {
    return false;
  }

  // Track whether all required fields were present before accepting the trade
  bool found_a = false;
  bool found_p = false;
  bool found_q = false;
  bool found_f = false;
  bool found_l = false;
  bool found_T = false;
  bool found_m = false;

  // Main key loop: parse required fields and skip everything else
  while (true) {
    skip_whitespace(cursor, end);
    if (cursor == end) {
      return false;
    }

    if (*cursor == '}') {
      ++cursor;
      return found_a && found_p && found_q && found_f && found_l && found_T &&
             found_m;
    }

    std::string_view key;
    if (!parse_json_string_view(cursor, end, key)) {
      return false;
    }

    // Every JSON key in the object must be followed by a colon
    if (!consume_char(cursor, end, ':')) {
      return false;
    }

    // Dispatch directly on the keys the task actually requires
    if (key == "a") {
      if (!parse_uint64(cursor, end, trade.a)) {
        return false;
      }
      found_a = true;
    } else if (key == "p") {
      if (!parse_json_string_view(cursor, end, trade.p)) {
        return false;
      }
      found_p = true;
    } else if (key == "q") {
      if (!parse_json_string_view(cursor, end, trade.q)) {
        return false;
      }
      found_q = true;
    } else if (key == "f") {
      if (!parse_uint64(cursor, end, trade.f)) {
        return false;
      }
      found_f = true;
    } else if (key == "l") {
      if (!parse_uint64(cursor, end, trade.l)) {
        return false;
      }
      found_l = true;
    } else if (key == "T") {
      if (!parse_uint64(cursor, end, trade.T)) {
        return false;
      }
      found_T = true;
    } else if (key == "m") {
      if (!parse_bool(cursor, end, trade.m)) {
        return false;
      }
      found_m = true;
    } else {
      // Ignore wrapper and extra fields such as e, E, s, and nq
      if (!skip_value(cursor, end)) {
        return false;
      }
    }

    skip_whitespace(cursor, end);
    if (cursor == end) {
      return false;
    }

    if (*cursor == ',') {
      ++cursor;  // Move on to the next key-value pair
      continue;
    }

    if (*cursor == '}') {
      ++cursor;
      return found_a && found_p && found_q && found_f && found_l && found_T &&
             found_m;
    }

    return false;
  }
}

}  // namespace

// Parse one aggregate-trade object from a raw JSON buffer
bool parse_trade_object(const char* data, std::size_t length, AggTrade& trade) {
  const Cursor end = data + length;
  Cursor cursor = data;
  return parse_trade_object_cursor(cursor, end, trade);
}

// REST returns one top-level array, so this wrapper iterates over objects
bool parse_rest_trade_batch(const char* data,
                            const std::size_t length,
                            std::vector<AggTrade>& trades) {
  const Cursor end = data + length;
  Cursor cursor = data;

  trades.clear();  // Reuse caller-owned storage across benchmark runs
  if (!consume_char(cursor, end, '[')) {
    return false;
  }

  skip_whitespace(cursor, end);
  if (cursor < end && *cursor == ']') {
    ++cursor;
    return true;
  }

  while (cursor < end) {
    AggTrade trade;
    if (!parse_trade_object_cursor(cursor, end, trade)) {
      return false;
    }
    trades.push_back(trade);  // Copy the parsed views and scalar fields into the result list

    skip_whitespace(cursor, end);
    if (cursor == end) {
      return false;
    }

    if (*cursor == ',') {
      ++cursor;
      continue;
    }

    if (*cursor == ']') {
      ++cursor;
      return true;
    }

    return false;
  }

  return false;
}

// WebSocket frames contain one trade object per message
bool parse_ws_trade(const std::string_view payload, AggTrade& trade) {
  return parse_trade_object(payload.data(), payload.size(), trade);
}
