#ifndef ORDERED_HASH_TABLE_H
#define ORDERED_HASH_TABLE_H

#include <cstdint>

class FixedLinearProbingHashTableFast {
 public:
  struct KeyValueView {
    const char* key;
    uint32_t key_length;
    int32_t value;
  };

  FixedLinearProbingHashTableFast(uint32_t bucket_capacity,
                                  uint32_t pool_capacity);
  ~FixedLinearProbingHashTableFast();

  bool insert(const char* key, uint32_t key_length, int32_t value);
  bool remove(const char* key, uint32_t key_length);
  bool get(const char* key, uint32_t key_length, int32_t& out_value) const;
  bool get_first(KeyValueView& out_view) const;
  bool get_last(KeyValueView& out_view) const;

  uint32_t size() const;
  uint32_t capacity() const;

 private:
  static constexpr uint8_t kEmpty = 0;
  static constexpr uint8_t kOccupied = 1;
  static constexpr uint8_t kDeleted = 2;

  struct Bucket {
    uint32_t hash = 0;
    uint32_t word_offset = 0;
    uint32_t word_length = 0;
    int32_t value = -1;
    int32_t prev = -1;
    int32_t next = -1;
    uint8_t state = kEmpty;
  };

  static uint32_t hash_key(const char* key, uint32_t key_length);
  uint32_t probe_index(uint32_t hash, uint32_t probe) const;
  int32_t find_index(const char* key, uint32_t key_length) const;
  void place_new_entry(uint32_t index, uint32_t hash, const char* key,
                       uint32_t key_length, int32_t value);
  uint32_t append_to_pool(const char* key, uint32_t key_length);
  void append_to_tail(int32_t index);
  void move_to_tail(int32_t index);
  void unlink(int32_t index);

  Bucket* buckets_;
  char* word_pool_;
  uint32_t bucket_capacity_;
  uint32_t bucket_mask_;
  int32_t head_;
  int32_t tail_;
  uint32_t size_;
  uint32_t pool_used_;
  uint32_t pool_capacity_;
};

#endif
