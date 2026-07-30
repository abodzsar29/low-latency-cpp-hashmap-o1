#include "ordered_hash_table.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

// Construct one fixed-size table and one append-only word pool
FixedLinearProbingHashTableFast::FixedLinearProbingHashTableFast(
    uint32_t bucket_capacity, uint32_t pool_capacity)
    : buckets_(nullptr),
      word_pool_(nullptr),
      bucket_capacity_(bucket_capacity),
      bucket_mask_(bucket_capacity - 1U),
      head_(-1),
      tail_(-1),
      size_(0),
      pool_used_(0),
      pool_capacity_(pool_capacity) {
  if (bucket_capacity_ == 0 || (bucket_capacity_ & bucket_mask_) != 0) {
    std::fprintf(stderr, "bucket capacity must be a power of two\n");
    std::exit(1);
  }

  buckets_ = new Bucket[bucket_capacity_]();
  word_pool_ = new char[pool_capacity_];

  /*
  Alternative, more general version:

  char* word_pool_;
  size_t pool_used_;
  size_t pool_capacity_;

  This version is useful if the input may exceed 4 GB. For this dataset it is
  unnecessary, so this implementation uses uint32_t counters and offsets to
  keep the metadata smaller
  */
}

FixedLinearProbingHashTableFast::~FixedLinearProbingHashTableFast() {
  delete[] buckets_;
  delete[] word_pool_;
}

// Insert or update one key while preserving recency order
bool FixedLinearProbingHashTableFast::insert(const char* key,
                                             uint32_t key_length,
                                             int32_t value) {
  const uint32_t hash = hash_key(key, key_length);
  int32_t first_deleted = -1;

  // Probe until we find an existing key, an empty bucket, or a reusable tombstone
  for (uint32_t probe = 0; probe < bucket_capacity_; ++probe) {
    const uint32_t index = probe_index(hash, probe);
    Bucket& bucket = buckets_[index];

    if (bucket.state == kOccupied) {
      if (bucket.hash == hash && bucket.word_length == key_length &&
          std::memcmp(word_pool_ + bucket.word_offset, key, key_length) == 0) {
        bucket.value = value;
        move_to_tail(static_cast<int32_t>(index));  // Updates count as the most recent touch
        return false;
      }
      continue;
    }

    if (bucket.state == kDeleted && first_deleted == -1) {
      first_deleted = static_cast<int32_t>(index);
      continue;
    }

    if (bucket.state == kEmpty) {
      const uint32_t target =
          (first_deleted != -1) ? static_cast<uint32_t>(first_deleted) : index;
      place_new_entry(target, hash, key, key_length, value);
      return true;
    }
  }

  if (first_deleted != -1) {
    // Reuse the earliest tombstone only if no true empty bucket was found
    place_new_entry(static_cast<uint32_t>(first_deleted), hash, key, key_length,
                    value);
    return true;
  }

  std::fprintf(stderr, "fixed hash table is full\n");
  std::exit(1);
}

// Remove one key while preserving probe chains through a deleted marker
bool FixedLinearProbingHashTableFast::remove(const char* key,
                                             uint32_t key_length) {
  const int32_t index = find_index(key, key_length);
  if (index < 0) {
    return false;
  }

  Bucket& bucket = buckets_[index];
  unlink(index);  // Remove the bucket from the order list before tombstoning it
  bucket.hash = 0;
  bucket.word_offset = 0;
  bucket.word_length = 0;
  bucket.value = -1;
  bucket.prev = -1;
  bucket.next = -1;
  bucket.state = kDeleted;
  --size_;
  return true;
}

bool FixedLinearProbingHashTableFast::get(const char* key, uint32_t key_length,
                                          int32_t& out_value) const {
  const int32_t index = find_index(key, key_length);
  if (index < 0) {
    return false;
  }

  out_value = buckets_[index].value;
  return true;
}

// Return the least recently inserted or updated entry
bool FixedLinearProbingHashTableFast::get_first(KeyValueView& out_view) const {
  if (head_ < 0) {
    return false;
  }

  const Bucket& bucket = buckets_[head_];
  out_view.key = word_pool_ + bucket.word_offset;
  out_view.key_length = bucket.word_length;
  out_view.value = bucket.value;
  return true;
}

// Return the most recently inserted or updated entry
bool FixedLinearProbingHashTableFast::get_last(KeyValueView& out_view) const {
  if (tail_ < 0) {
    return false;
  }

  const Bucket& bucket = buckets_[tail_];
  out_view.key = word_pool_ + bucket.word_offset;
  out_view.key_length = bucket.word_length;
  out_view.value = bucket.value;
  return true;
}

uint32_t FixedLinearProbingHashTableFast::size() const { return size_; }

uint32_t FixedLinearProbingHashTableFast::capacity() const {
  return bucket_capacity_;
}

// Hash the key bytes with FNV-1a and fold to 32 bits for the table
uint32_t FixedLinearProbingHashTableFast::hash_key(const char* key,
                                                   uint32_t key_length) {
  uint64_t hash = 1469598103934665603ULL;
  for (uint32_t i = 0; i < key_length; ++i) {
    hash ^= static_cast<unsigned char>(key[i]);
    hash *= 1099511628211ULL;
  }

  return static_cast<uint32_t>(hash ^ (hash >> 32));
}

uint32_t FixedLinearProbingHashTableFast::probe_index(uint32_t hash,
                                                      uint32_t probe) const {
  return (hash + probe) & bucket_mask_;
}

// Shared lookup routine used by get, remove, and the insert update path
int32_t FixedLinearProbingHashTableFast::find_index(const char* key,
                                                    uint32_t key_length) const {
  const uint32_t hash = hash_key(key, key_length);

  for (uint32_t probe = 0; probe < bucket_capacity_; ++probe) {
    const uint32_t index = probe_index(hash, probe);
    const Bucket& bucket = buckets_[index];

    if (bucket.state == kEmpty) {
      // A true empty bucket ends the probe chain for this key
      return -1;
    }

    if (bucket.state == kOccupied && bucket.hash == hash &&
        bucket.word_length == key_length &&
        std::memcmp(word_pool_ + bucket.word_offset, key, key_length) == 0) {
      return static_cast<int32_t>(index);
    }
  }

  return -1;
}

// Write one brand-new occupied bucket and append it to the recency order
void FixedLinearProbingHashTableFast::place_new_entry(uint32_t index,
                                                      uint32_t hash,
                                                      const char* key,
                                                      uint32_t key_length,
                                                      int32_t value) {
  if (size_ >= bucket_capacity_) {
    std::fprintf(stderr, "fixed hash table has no free buckets\n");
    std::exit(1);
  }

  const uint32_t offset = append_to_pool(key, key_length);  // Store key bytes once in the shared pool
  Bucket& bucket = buckets_[index];
  bucket.hash = hash;
  bucket.word_offset = offset;
  bucket.word_length = key_length;
  bucket.value = value;
  bucket.prev = -1;
  bucket.next = -1;
  bucket.state = kOccupied;
  append_to_tail(static_cast<int32_t>(index));
  ++size_;
}

// Copy one key into the append-only character pool
uint32_t FixedLinearProbingHashTableFast::append_to_pool(const char* key,
                                                         uint32_t key_length) {
  const uint32_t required = key_length + 1U;
  if (pool_used_ > pool_capacity_ || required > pool_capacity_ - pool_used_) {
    std::fprintf(stderr, "word pool is full\n");
    std::exit(1);
  }

  const uint32_t offset = pool_used_;
  std::memcpy(word_pool_ + pool_used_, key, key_length);
  pool_used_ += key_length;
  word_pool_[pool_used_] = '\0';  // Keep keys null-terminated for safe debug and printing use
  ++pool_used_;
  return offset;
}

// Append one bucket index to the tail of the order list
void FixedLinearProbingHashTableFast::append_to_tail(int32_t index) {
  Bucket& bucket = buckets_[index];

  if (tail_ < 0) {
    head_ = index;
    tail_ = index;
    bucket.prev = -1;
    bucket.next = -1;
    return;
  }

  buckets_[tail_].next = index;
  bucket.prev = tail_;
  bucket.next = -1;
  tail_ = index;
}

// Move an existing bucket to the most-recently-used position
void FixedLinearProbingHashTableFast::move_to_tail(int32_t index) {
  if (tail_ == index) {
    return;
  }

  unlink(index);
  append_to_tail(index);
}

// Unlink one bucket from the doubly linked order list
void FixedLinearProbingHashTableFast::unlink(int32_t index) {
  Bucket& bucket = buckets_[index];

  if (bucket.prev >= 0) {
    buckets_[bucket.prev].next = bucket.next;
  } else {
    head_ = bucket.next;
  }

  if (bucket.next >= 0) {
    buckets_[bucket.next].prev = bucket.prev;
  } else {
    tail_ = bucket.prev;
  }

  bucket.prev = -1;
  bucket.next = -1;
}
