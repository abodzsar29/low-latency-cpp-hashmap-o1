#include "book_loader.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

// Restrict tokenisation to plain ASCII letters so the parsing rules stay predictable
bool is_ascii_alpha(unsigned char ch) {
  return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
}

// Keep short dotted tokens such as Mr. or St. as abbreviations
bool is_abbreviation_word(const char* word, uint32_t length) {
  if (length < 2U || word[length - 1] != '.') {
    return false;
  }

  uint32_t letter_count = 0;
  for (uint32_t i = 0; i + 1U < length; ++i) {
    if (!is_ascii_alpha(static_cast<unsigned char>(word[i]))) {
      return false;
    }
    ++letter_count;
  }

  return letter_count > 0U && letter_count <= 3U;
}

// Look ahead one byte to decide whether punctuation is internal to a token
bool next_char_is_letter(const unsigned char* data, std::size_t size,
                         std::size_t index) {
  if (index + 1U >= size) {
    return false;
  }

  return is_ascii_alpha(data[index + 1U]);
}

// Finalise the current token, trim invalid edges, and optionally insert it
bool append_token_if_valid(char* current_word, uint32_t& current_length,
                           FixedLinearProbingHashTableFast* table,
                           bool write_to_table, int32_t* next_value) {
  // Trim leading punctuation that should not remain attached to the token
  while (current_length > 0U &&
         // Cast through unsigned char so character classification stays safe
         // even if plain char is signed on this platform
         !is_ascii_alpha(static_cast<unsigned char>(current_word[0]))) {
    std::memmove(current_word, current_word + 1, current_length - 1U);
    --current_length;
  }

  // Trim trailing punctuation except for abbreviation periods handled below
  while (current_length > 0U &&
         // The current token buffer is char-based, so classify through
         // unsigned char before testing whether the last byte is a letter
         !is_ascii_alpha(
             static_cast<unsigned char>(current_word[current_length - 1U])) &&
         current_word[current_length - 1U] != '.') {
    --current_length;
  }

  if (current_length == 0U) {
    return false;
  }

  if (current_word[current_length - 1U] == '.' &&
      !is_abbreviation_word(current_word, current_length)) {
    --current_length;
  }

  // Remember whether a trailing period belongs to a short abbreviation
  const bool keep_trailing_period =
      current_length > 0U && current_word[current_length - 1U] == '.' &&
      is_abbreviation_word(current_word, current_length);

  while (current_length > 0U &&
         // Re-check the last byte after abbreviation handling so trailing
         // punctuation is removed but valid letters remain untouched
         !is_ascii_alpha(
             static_cast<unsigned char>(current_word[current_length - 1U]))) {
    if (keep_trailing_period && current_word[current_length - 1U] == '.') {
      break;
    }
    --current_length;
  }

  if (current_length == 0U) {
    return false;
  }

  bool has_letter = false;
  for (uint32_t i = 0; i < current_length; ++i) {
    if (is_ascii_alpha(static_cast<unsigned char>(current_word[i]))) {
      has_letter = true;
      break;
    }
  }

  if (!has_letter) {
    current_length = 0U;
    return false;
  }

  if (write_to_table) {
    table->insert(current_word, current_length, (*next_value)++);  // Assign the next insertion index as the value
  }
  return true;
}

struct ParserState {
  static constexpr uint32_t kMaxWordLength = 128U;
  char current_word[kMaxWordLength];
  uint32_t current_length = 0U;
};

// Feed one byte range through the tokenizer and table loader
void feed_bytes(const unsigned char* data, std::size_t size,
                FixedLinearProbingHashTableFast* table, bool write_to_table,
                ParserState& state, int32_t* next_value) {
  constexpr uint32_t kMaxWordLength = ParserState::kMaxWordLength;
  uint32_t& current_length = state.current_length;
  char* current_word = state.current_word;

  for (std::size_t i = 0; i < size; ++i) {
    const unsigned char ch = data[i];

    // Plain letters extend the current token directly
    if (is_ascii_alpha(ch)) {
      if (current_length + 1U < kMaxWordLength) {
        current_word[current_length++] = static_cast<char>(ch);
      }
      continue;
    }

    if (ch == '\'') {
      // Keep apostrophes only when they join letters inside a word
      if (current_length > 0U &&
          // Only allow an apostrophe after an existing alphabetic byte
          is_ascii_alpha(
              static_cast<unsigned char>(current_word[current_length - 1U])) &&
          next_char_is_letter(data, size, i) &&
          current_length + 1U < kMaxWordLength) {
        current_word[current_length++] = '\'';
        continue;
      }
    }

    if (ch == '-') {
      // Keep hyphen runs only when they connect alphabetic parts of one token
      if (current_length > 0U &&
          // The last buffered byte must already be part of a word before
          // a hyphen run can be treated as internal punctuation
          is_ascii_alpha(
              static_cast<unsigned char>(current_word[current_length - 1U])) &&
          current_length + 1U < kMaxWordLength) {
        std::size_t run_end = i;
        while (run_end < size && data[run_end] == '-') {
          ++run_end;
        }

        // Allow internal hyphen groups such as father-in-law or Dig--dig
        if (run_end < size && is_ascii_alpha(data[run_end])) {
          while (i < run_end && current_length + 1U < kMaxWordLength) {
            current_word[current_length++] = '-';
            ++i;
          }
          --i;
          continue;
        }
      }
    }

    if (ch == '.') {
      // Periods may belong to abbreviations, but they also terminate tokens
      if (current_length > 0U &&
          // Only keep a period if it follows an alphabetic character
          is_ascii_alpha(
              static_cast<unsigned char>(current_word[current_length - 1U])) &&
          current_length + 1U < kMaxWordLength) {
        current_word[current_length++] = '.';
      }

      append_token_if_valid(current_word, current_length, table, write_to_table,
                            next_value);
      current_length = 0U;
      continue;
    }

    if (current_length > 0U) {
      // Any other separator ends the current token
      append_token_if_valid(current_word, current_length, table, write_to_table,
                            next_value);
      current_length = 0U;
    }
  }

  if (current_length > 0U) {
    append_token_if_valid(current_word, current_length, table, write_to_table,
                          next_value);
  }
}

}  // namespace

// Round capacities up so the hash table can use a power-of-two mask
uint32_t next_power_of_two(uint32_t value) {
  if (value <= 1U) {
    return 1U;
  }

  --value;
  value |= value >> 1U;
  value |= value >> 2U;
  value |= value >> 4U;
  value |= value >> 8U;
  value |= value >> 16U;
  return value + 1U;
}

// Keep the fixed table deliberately sparse so expected probe lengths stay short
uint32_t recommended_capacity(uint32_t expected_unique_keys) {
  const uint64_t scaled_threshold =
      static_cast<uint64_t>(expected_unique_keys) * 6ULL;
  return next_power_of_two(static_cast<uint32_t>(scaled_threshold));
}

// Query the file size up front so the word pool can be allocated once
uint32_t file_size_or_exit(const char* path) {
  std::FILE* file = std::fopen(path, "rb");
  if (file == nullptr) {
    std::fprintf(stderr, "failed to open %s\n", path);
    std::exit(1);
  }

  if (std::fseek(file, 0, SEEK_END) != 0) {
    std::fprintf(stderr, "failed to seek %s\n", path);
    std::fclose(file);
    std::exit(1);
  }

  const long size = std::ftell(file);
  std::fclose(file);
  if (size < 0) {
    std::fprintf(stderr, "failed to read size of %s\n", path);
    std::exit(1);
  }

  return static_cast<uint32_t>(size);
}

// Load the book in buffered chunks and tokenize directly into the table
void load_words_with_indices(const char* path,
                             FixedLinearProbingHashTableFast& table) {
  std::FILE* file = std::fopen(path, "rb");
  if (file == nullptr) {
    std::fprintf(stderr, "failed to open %s\n", path);
    std::exit(1);
  }

  constexpr uint32_t kReadBufferSize = 1U << 15U;
  unsigned char read_buffer[kReadBufferSize];
  ParserState state;
  int32_t next_value = 0;

  while (true) {
    // Read, tokenize, and continue without storing the whole file in memory
    const std::size_t bytes_read =
        std::fread(read_buffer, 1, kReadBufferSize, file);
    if (bytes_read == 0) {
      break;
    }
    feed_bytes(read_buffer, bytes_read, &table, true, state, &next_value);
  }

  if (state.current_length > 0U) {
    append_token_if_valid(state.current_word, state.current_length, &table,
                          true, &next_value);
  }

  std::fclose(file);
}

// Run the same tokenizer rules on one sample string for the demo output
bool extract_first_token(const char* sample, char* output, uint32_t& out_length) {
  const uint32_t pool_capacity = 256U;
  const uint32_t bucket_capacity = 16U;
  FixedLinearProbingHashTableFast demo_table(bucket_capacity, pool_capacity);
  ParserState state;
  int32_t next_value = 0;
  const unsigned char* bytes =
      reinterpret_cast<const unsigned char*>(sample);
  feed_bytes(bytes, std::strlen(sample), &demo_table, true, state,
             &next_value);

  if (state.current_length > 0U) {
    append_token_if_valid(state.current_word, state.current_length, &demo_table,
                          true, &next_value);
  }

  FixedLinearProbingHashTableFast::KeyValueView first;
  if (!demo_table.get_first(first)) {
    return false;
  }

  out_length = first.key_length;
  std::memcpy(output, first.key, out_length);
  output[out_length] = '\0';
  return true;
}
