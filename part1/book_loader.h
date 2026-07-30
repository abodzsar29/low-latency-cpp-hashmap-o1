#ifndef BOOK_LOADER_H
#define BOOK_LOADER_H

#include <cstdint>

#include "ordered_hash_table.h"

uint32_t next_power_of_two(uint32_t value);
uint32_t recommended_capacity(uint32_t expected_unique_keys);
uint32_t file_size_or_exit(const char* path);
void load_words_with_indices(const char* path,
                             FixedLinearProbingHashTableFast& table);
bool extract_first_token(const char* sample, char* output, uint32_t& out_length);

#endif
