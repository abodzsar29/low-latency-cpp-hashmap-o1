#include <cstdint>
#include <cstring>
#include <iostream>

#include "book_loader.h"
#include "ordered_hash_table.h"

static void print_key_value(
    const char* label, const FixedLinearProbingHashTableFast::KeyValueView& view) {
  std::cout << label;
  std::cout.write(view.key, view.key_length);
  std::cout << " -> " << view.value << '\n';
}

static void run_tokenizer_demo() {
  const char* samples[] = {
      "don't",       "'hello",      "hello'",      "father-in-law",
      "good-humoured", "Dig--dig--dig--until", "--hello", "Mr.",
      "Mrs.",        "St.",         "Co.",         "book.",
      "word,",       "But--really", "A--a",
  };

  std::cout << "\nTokenizer demo:\n";
  for (const char* sample : samples) {
    char token[128];
    uint32_t token_length = 0;
    std::cout << sample << " => ";
    if (extract_first_token(sample, token, token_length)) {
      std::cout.write(token, token_length);
    } else {
      std::cout << "<no token>";
    }
    std::cout << '\n';
  }
}

int main() {
  const char* path = "book.txt";
  const uint32_t pool_capacity = file_size_or_exit(path) + 1U;
  const uint32_t expected_unique_words = 11636U;
  const uint32_t bucket_capacity =
      recommended_capacity(expected_unique_words);

  FixedLinearProbingHashTableFast table(bucket_capacity, pool_capacity);
  load_words_with_indices(path, table);

  std::cout << "unique_words=" << table.size() << '\n';
  std::cout << "capacity=" << table.capacity() << '\n';
  std::cout << "load_factor="
            << static_cast<double>(table.size()) /
                   static_cast<double>(table.capacity())
            << '\n';

  FixedLinearProbingHashTableFast::KeyValueView first;
  if (table.get_first(first)) {
    print_key_value("get_first(): ", first);
  }

  FixedLinearProbingHashTableFast::KeyValueView last;
  if (table.get_last(last)) {
    print_key_value("get_last(): ", last);
  }

  int32_t the_value = -1;
  if (table.get("the", 3U, the_value)) {
    std::cout << "get(\"the\"): " << the_value << '\n';
  }

  run_tokenizer_demo();

  return 0;
}
