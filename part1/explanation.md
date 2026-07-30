# Part 1 Notes

## How The Program Works Step By Step

1. main() starts the program.
   It chooses the file path, computes the word-pool size from the file size, chooses the bucket capacity, constructs the hash table, loads the book, prints summary results, and runs the tokenizer demo

2. The hash table is constructed
   It allocates:
   - one fixed bucket array
   - one fixed word pool

3. The loader opens book.txt
   It reads the file in buffered chunks using fread

4. Each chunk is passed into the tokenizer
   The tokenizer scans the bytes one by one and builds a temporary token in a small local buffer

5. The tokenizer decides what belongs to a word
   It keeps:
   - letters
   - internal apostrophes
   - internal hyphens or repeated hyphens
   - short abbreviations ending with .
   It skips leading punctuation and ends the token on other separators

6. When a token ends, the tokenizer validates it
   It trims invalid edge punctuation if needed and checks that at least one letter remains

7. The loader provides the integer value for insertion.
   It owns a running counter and passes the next integer into insert(key, value)

8. insert() hashes the token
   It computes the FNV-1a hash of the key bytes

9. insert() starts linear probing
   It checks:
   - the hashed bucket
   - then the next bucket
   - then the next one after that
   until it finds either:
   - the same key
   - an empty bucket
   - or a deleted bucket that can later be reused

10. If the same key is found, the value is overwritten
    The bucket keeps the same key, but its integer value is replaced with the new one

11. If an existing key was updated, it is moved to the tail of the order list
    This makes it the most recently inserted or changed entry

12. If the key is new, the program stores the word bytes permanently
    The token’s characters are copied into the next free part of the word pool

13. The bucket stores where that key now lives
    It records:
    - word_offset
    - word_length
    - hash
    - value
    - state

14. The new bucket is appended to the tail of the order structure
    This makes the new key the most recently inserted or changed entry

15. The loader continues until the whole book has been processed
    Every valid token is inserted or updated this way

16. After loading is complete, main() prints summary information
    It prints:
    - number of unique words
    - bucket capacity
    - load factor

17. get_first() reads the oldest entry
    It uses head_ to access the least recently inserted or changed bucket directly

18. get_last() reads the newest entry
    It uses tail_ to access the most recently inserted or changed bucket directly

19. get("the") performs a normal lookup
    It hashes "the", probes linearly, finds the bucket, and returns the stored integer value

20. The tokenizer demo runs at the end
    It feeds sample strings such as don't, Mr., A--a, and word, through the same tokenizer rules and prints the resulting token

## O(1) for linear probing

After that I found a Lemma from the The Grainger College of Engineering, attached as "lemma.pdf", as it fulfills the requirement of the assignment with the expected O(1) behavior of linear probing, which can be achieved when the table is large enough compared to the number
of keys placed

## Program Construction

- ordered_hash_table.h / ordered_hash_table.cpp for the hash table itself
- book_loader.h / book_loader.cpp for tokenization, sizing helpers, and book loading
- main.cpp for the executable entry point and output/demo code

The implementation has three main pieces:

- a fixed bucket array for the hash table
- a character pool that stores the key bytes
- an order structure built from head_, tail_, prev, and next

The bucket array is where probing happens. Each bucket stores the metadata for one key-value pair:

- hash
- word_offset
- word_length
- value
- prev
- next
- state

I did not store a full std::string in each bucket because that would make each bucket heavier and would also involve more managed string state per entry. Instead, I store all key bytes in one append-only character pool and let the bucket refer to its word by offset and length

The order structure is needed for get_first() and get_last(). A plain hash table does not remember insertion or update order. To solve that, each bucket stores prev and next indices, and the table stores head_ and tail_. That makes the order structure behave like a doubly linked list, but it is index-based rather than node-pointer-based

## Why I Chose These Data Types

I used uint32_t for most counters, lengths, offsets, and hash values because this dataset is far below 4 GB, so 32-bit unsigned integers are enough. The practical benefit is that the bucket metadata stays smaller than it would with 64-bit fields, which improves cache density during probing

I used int32_t for fields such as value, prev, next, head_, and tail_ because I need a signed sentinel value of -1 to mean “no previous bucket”, “no next bucket”, or “empty endpoint”. Using a signed integer keeps that representation simple

I used char* for the word pool because I wanted one contiguous block of character storage that I control directly. The parser writes each unique word into that pool once, and buckets then point into it by offset and length. This reduces repeated allocation compared to owning a separate string object for every key

I used Bucket* for the hash table storage for the same reason: one contiguous allocation, fixed size, no resizing, and predictable access. In this design the pointer is just the base address of the array. The probing still works by index

I still use a small amount of the standard library where it is appropriate:

- std::memcmp to compare stored key bytes against the current candidate key
- std::memcpy to copy a newly inserted unique word into the pool
- std::memmove when trimming a token buffer during parsing
- std::fopen, std::fread, std::fseek, std::ftell, std::fclose for buffered file I/O
- std::cout for printing summary output and tokenizer tests

I kept these because they are low-level, direct, and already close to the C runtime operations I want. I avoided higher-level standard containers in the hot path, but I did not remove standard-library calls blindly where they were still the most practical tool

## Why I Use The Heap Where I Use It

The heap is used in exactly two places in the core data structure:

- the bucket array
- the word pool

I used the heap there because both structures are large and their size depends on the dataset. They are also allocated once at startup and then reused for the whole run. This is very different from repeated heap allocation per insertion, which is what I wanted to avoid

## Capacity Choice

The current tokenizer and case-preserving rules produce about 11636 unique words on book.txt. I then sized the table conservatively using the implementation’s 6 * n shortcut and rounded up to the next power of two

That is why the final fixed capacity is 131072

I kept the power-of-two capacity because the probing function uses: (hash + probe) & (capacity - 1) which is the fast equivalent of modulo when the capacity is a power of two

## Hash Function Choice

I used FNV-1a for hashing the key bytes. I chose it because it is simple, deterministic, cheap to compute, and easy to implement directly over a raw character buffer

## Additional Approaches I Considered

Before settling on the final structure, I considered a few other directions as well

- Using std::string, std::vector and other built-in data structures:
  It would have left heavier bucket contents and more general-purpose data handling in place than I wanted for the final version

- Using pointer-based linked-list nodes for order tracking:
  This would have worked functionally, but it would mean more allocation and pointer chasing. The index-based order list gives the same behavior while staying inside the bucket array, as well as helping with cache and contiguous memory addresses

- Storing the key inline inside each bucket as a fixed-size character array:
  This would remove the separate word pool, but it would either waste a lot of space per bucket or force an artificial maximum word length into the table layout itself. The shared pool was a better compromise

- Preserving punctuation more aggressively:
  At one point I considered a looser tokenizer that would keep more punctuation attached to tokens. I rejected that because it produced a much noisier dataset and made the key set less meaningful

## Rejected or Reduced Approaches

- std::string in each bucket and possible heap allocation:
  I first considered letting each word own its own dynamically allocated string storage. I rejected that because repeated allocation and deallocation adds overhead and hurts cache locality. I initially used std::string, however, I then moved away from it here because an append-only character pool stores the bytes more compactly and avoids one managed string object per key

- std::vector for the bucket array:
  I initially considered using std::vector, which is acceptable when it is allocated once and never resized. I still replaced it with a raw fixed array here to make the storage layout explicit and remove even that small layer of generality

- std::unordered_set preprocessing:
  I initially considered a set to count unique words before building the table, but it would have been extra computations on top of the current buckets

- std::ifstream and character-by-character formatted I/O:
  I started with standard C++ file streams because they are convenient. I replaced them with buffered fread to reduce overhead and keep parsing closer to a tight byte-processing loop

- std::optional:
  I used it initially to make missing-value handling explicit. I removed it here because boolean return values and output parameters are cheaper and simpler in the hot path

## Functionality Of Each Function

- FixedLinearProbingHashTableFast(...)
  This constructor allocates the fixed bucket array and the fixed character pool. It also checks that the capacity is a power of two, because the probing logic depends on that

- ~FixedLinearProbingHashTableFast()
  This destructor releases the bucket array and the word pool. Since both are allocated once for the lifetime of the table, cleanup is straightforward

- insert(const char* key, uint32_t key_length, int32_t value)
  This is the main insertion/update function. It hashes the key, probes linearly through the table, updates the value if the key already exists, or inserts a new key if it finds an empty or reusable slot. If a key is updated, it is also moved to the tail of the order structure

- remove(const char* key, uint32_t key_length)
  This function finds the key, unlinks it from the order structure, and marks the bucket as deleted. I use a deleted state rather than clearing the bucket completely so that probing remains correct for keys later in the same probe run

- get(const char* key, uint32_t key_length, int32_t& out_value) const
  This looks up a key and writes its value into out_value if found. I used an output parameter and boolean success return instead of std::optional to keep the lookup path simple

- get_first(KeyValueView& out_view) const
  This returns the least recently inserted or changed key-value pair by reading head_. It is worst-case O(1) because there is no traversal involved

- get_last(KeyValueView& out_view) const
  This returns the most recently inserted or changed key-value pair by reading tail_. Like get_first(), it is worst-case O(1)

- size() const
  This returns the number of currently occupied buckets, meaning the number of live key-value pairs

- capacity() const
  This returns the fixed number of buckets in the table

- hash_key(...)
  This computes the FNV-1a hash of the key bytes. The function is static because it depends only on the bytes being hashed, not on the table state

- probe_index(...)
  This implements linear probing. For probe 0 it checks the original bucket, for probe 1 the next one, and so on

- find_index(...)
  This is the shared lookup routine used by get and remove, and indirectly by insert. It runs the same linear-probing sequence and returns the bucket index if the key is found

- place_new_entry(...)
  This writes a new key into the selected bucket, stores its offset and length, appends it to the tail of the order structure, and increments the size

- append_to_pool(...)
  This copies a newly inserted unique key into the append-only character pool and returns the offset where it was stored

- append_to_tail(...)
  This appends a bucket to the end of the order list and updates tail_, and head_ as well if the list was empty

- move_to_tail(...)
  This is used when an existing key is updated. It removes the bucket from its current order position and appends it to the end

- unlink(...)
  This removes a bucket from the order structure by updating its neighbors’ prev and next indices and then clearing its own links

- next_power_of_two(...)
  This rounds an integer up to the next power of two. I use it to keep the final bucket capacity compatible with the probing mask logic

- recommended_capacity(...)
  This computes the bucket count from the expected number of unique keys. In the current implementation it uses a conservative 6 * n shortcut before rounding up to a power of two

- is_ascii_alpha(...)
  This checks whether a byte is an ASCII letter. I used a direct ASCII check instead of locale-aware classification because the input is English text and the direct check is simpler and cheaper

- is_abbreviation_word(...)
  This checks whether a token ending in . should be kept as an abbreviation rather than trimmed. It is part of the tokenizer rules, not the hash-table logic itself

- next_char_is_letter(...)
  This is a tokenizer helper for deciding whether punctuation such as an apostrophe is internal. It lets the parser look one character ahead

- append_token_if_valid(...)
  This finalizes a token after parsing. It trims disallowed punctuation at the edges, checks that the token still contains at least one letter, and inserts it into the table if the token is valid. The running integer value is now passed in from the loader rather than being pulled from the table

- feed_bytes(...)
  This is the core tokenizer. It processes a byte buffer, applies the tokenization rules, and hands completed tokens to append_token_if_valid(...). It also receives the loader-owned value counter so that token insertion does not depend on dataset-specific state inside the table

- file_size_or_exit(...)
  This reads the file size so the word pool can be allocated once with a large enough capacity

- print_key_value(...)
  This prints a key-value view using its explicit string length. It is only an output helper

- load_words_with_indices(...)
  This opens book.txt, reads it in buffered chunks with fread, owns the running integer counter for inserted values, passes the bytes through the tokenizer, and fills the hash table

- extract_first_token(...)
  This is a small helper used by the tokenizer demo in main(). It runs the same tokenizer rules on a sample string and copies the resulting token into an output buffer for printing

- run_tokenizer_demo()
  This runs a small set of hardcoded examples through the tokenizer and prints the result. I added it so I could validate edge-case tokenization directly from the executable

- main()
  This ties everything together. It sizes the table, allocates the structure, loads the words from the book, prints summary values, and then runs the tokenizer demo at the bottom

## Complexity Summary

- get_first() is worst-case O(1) because it reads head_ directly
- get_last() is worst-case O(1) because it reads tail_ directly
- The order-maintenance operations such as unlinking a known bucket or moving it to the tail are worst-case O(1) because each bucket stores its own prev and next indices
- insert, get, and remove are expected O(1) rather than worst-case O(1). Their cost depends on probe length, and the probe length stays small in expectation when the fixed table remains sparse enough
