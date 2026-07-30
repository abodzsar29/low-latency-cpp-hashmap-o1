# Andrew Bodzsar: Swiss cryptocurrency market maker - Low Latency C++ Developer Assessment
Andrew Bodzsar: Tech Assessment C / C++

The 2 parts of the assessments can be found in the folders of part1 and part2.

Supplementary material used during the solution, lemma.pdf is attached in the root directory.

The executables found in each folder should already produce the desired outcomes for their respective parts. These are named "part1_runner" and "part2_runner". If either fails for some reason, they can be compiled with the command found in the compile.txt files. The executables are required to be executed from inside their respective folders.

Development, as well as running steps are described in the markdown files found in their folders.

Thank you for the opportunity.

--------------------------------------------

## Requirements to run the executables

### part1/part1_runner

- Linux x86_64 environment
- Standard runtime libraries available:
  - glibc
  - libstdc++
  - libgcc_s
  - libm
- The input file book.txt must be present in the same directory as the executable
- The program should be run from inside part1/, since it opens book.txt via a relative path

### part2/part2_runner

- Linux x86_64 environment
- Standard runtime libraries available:
  - glibc
  - libstdc++
  - libgcc_s
  - libm
- Additional runtime libraries required:
  - libcurl
  - OpenSSL runtime libraries: libssl, libcrypto
- Internet access is required
- Outbound HTTPS/TLS access to Binance endpoints is required
- By default, the executable runs in REST mode and queries:
  - https://fapi.binance.com/fapi/v1/aggTrades
- An optional symbol argument may be passed; otherwise it uses BTCUSDT

--------------------------------------------

# Tech Assessment 

> The solutions must be provided in **C / C++**. Please mention all your steps and explain what led you to choose your solution. You can briefly comment on other solutions and ideas which you had while solving this task.

---

## Part 1: Data Structures and Algorithms

Create a data-set of words from the book https://www.gutenberg.org/files/98/98-0.txt . Implement a fixed sized hash table by using linear probing to resolve collisions. Assume that the keys are the words from the given data-set and the hash table's values are integers. You need to implement the following functions with **O(1)-complexity**:

- `insert(key, value)`: inserts a new key-value pair or replaces a key's existing value,
- `remove(key)`: removes the corresponding key-value pair,
- `get(key)`: returns the value of the corresponding key,
- `get_last()`: returns the most recently inserted or changed key-value pair,
- `get_first()`: returns the least recently inserted or changed key-value pair.

---

## Part 2: Trading Specific Algorithms

Review the API of Binance USD(S)-M Futures that can be found at https://binance-docs.github.io/apidocs/futures/en/#change-log . 

Then:

- implement connectivity to the end-point `GET /fapi/v1/aggTrades`,
- receive a stream of trades. Write a parsing algorithm to parse the incoming stream of trades and print each trade in the form:
```json
[
  {
    "a": 26129,         // Aggregate tradeId
    "p": "0.01633102",  // Price
    "q": "4.70443515",  // Quantity
    "f": 27781,         // First tradeId
    "l": 27781,         // Last tradeId
    "T": 1498793709153, // Timestamp
    "m": true           // Was the buyer the maker?
  }
]
```

- measure the speed at which singular trades are parsed and comment on the algorithmic complexity of your parsing algorithm.
