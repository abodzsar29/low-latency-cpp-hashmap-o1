# Part 2 Notes

The program in main.cpp can run either the REST path or the WebSocket path depending on which function call is commented out in main()

- run_rest_mode(symbol) runs GET /fapi/v1/aggTrades with the set limit in kRestLimit
- run_ws_mode(symbol) connects to the Binance USDⓈ-M Futures aggTrade market stream and processes the number of trades in kWsTradeCount
- use the following to compile:
g++ -std=c++17 -O2 -Wall -Wextra -pedantic main.cpp agg_trade_parser.cpp agg_trade_printer.cpp -lcurl -lssl -lcrypto -lpthread -o part2_runner

I kept both paths in the same entry file because the task says "streaming", hence it could imply a constant stream of trades, as well as
sourcing them through GET requests

## Step By Step: How The Parser Works

1. The parser receives raw bytes already sitting in memory
For REST this is the response body returned by GET /fapi/v1/aggTrades. For WebSocket this is one incoming text frame from the aggTrade stream

2. The wrapper decides whether the input is a batch or a single object
The REST wrapper expects a top-level array and loops over its objects. The WebSocket wrapper expects exactly one top-level object and parses it once

3. The object parser skips whitespace and expects {
From there it repeatedly reads one JSON key at a time

4. After reading a key, the parser checks whether it is relevant
If the key is one of a, p, q, f, l, T, or m, it parses the value into the AggTrade struct. If it is something else such as nq, e, E, or s, it skips the value and continues

5. Integer fields are parsed manually
For a, f, l, and T, the parser reads digits directly from the input buffer and accumulates them into uint64_t values. That keeps the implementation small and avoids any general-purpose conversion layer

6. Boolean parsing is also direct
For m, the parser checks for true or false and stores the result as a bool

7. String fields are stored as views, not copied strings
For p and q, the parser finds the quoted value and stores a std::string_view pointing into the original message buffer. This avoids allocation and copying on the hot path

8. The parser continues until the closing } is reached
At the end, it checks that all required fields were found before reporting success

9. The measured region ends immediately after parsing
The caller then records the timing result, and printing happens only after the benchmarked parse work is complete

## Parser Construction

I chose a custom fixed-schema single-pass parser instead of a general JSON library. The main reason is that the payload shape is small, repetitive, and known in advance. 

The parser scans the input once, extracts only those fields, and skips everything else such as:

- nq in the REST payload
- e, E, and s in the WebSocket payload

This keeps the parser narrow and avoids building any generic JSON object structure

## Why I Chose This Design

1. I first looked at the real payload shapes from both interfaces instead of assuming that the data would look exactly like the task snippet
The REST endpoint returns an array of trade objects, while the WebSocket stream sends one trade object per message. The core trade fields overlap, so it made sense to share one object parser and put only a thin wrapper around the two input formats

2. I used a single-pass, key-driven parser
The parser does not depend on the fields arriving in a fixed order. It scans one object from left to right, reads each key, and decides whether that key is one of the fields I care about. If it is not, it skips the value and keeps going. This makes the parser a bit more robust if Binance changes field order later

3. I used std::string_view for p and q instead of std::string
These two values arrive as quoted decimal strings. If I used std::string, I would be copying the bytes into owned string objects and possibly paying for heap allocation. By using std::string_view, I only store a pointer and a length into the already received buffer. That is cheaper and better suited to a low-latency path

4. I kept the parser separated from printing
The assignment asks to measure parsing speed, not terminal output. Printing to the console is much slower and would distort the benchmark badly if it were included in the timed section. For that reason, the parser runs first, the timings are collected, and only then are the trades printed

5. I kept the data in memory long enough for the std::string_view fields to remain valid
On the REST side, the whole response buffer is kept alive until after printing. On the WebSocket side, each raw trade message is stored in a std::deque<std::string> so that the referenced bytes remain valid until the benchmark finishes and the trades are printed

6. I did not build a dynamic container of generic JSON values
That would be unnecessary work here. The parser writes directly into my own AggTrade struct, which is the only representation I need for this task

## Why I Chose The If-Else Statements

I also considered whether I should formalise the parser more aggressively as a finite state machine. I decided not to do that here, because the payload schema is very small and the set of fields I care about is tiny. In this situation, an if-else chain over a handful of known keys is a direct and reasonable way to dispatch parsing work

The parser still behaves like a simple state machine in practice. It expects an object, reads one key, moves to the value, either parses that value or skips it, and then continues until the object ends. The difference is that I expressed those steps procedurally rather than introducing explicit parser-state enums and transition tables

It also keeps the hot path shorter and easier to follow for this fixed-schema case. The branches are also working over a very repetitive input format, so this is not the kind of large unpredictable branch tree that would automatically make the parser unsuitable for a low-latency setting

If the format were much larger, more irregular, or expected to evolve significantly, I would be more inclined to switch to a more explicit finite state machine. For this task, I thought the direct key-driven if-else dispatch was the more pragmatic choice

## Benchmarking

### REST

For REST, I fetch a single batch of 1000 aggregate trades and keep that raw response in memory. Then I run the batch parser several times over the same buffer. For each run:

- the timer starts immediately before the batch parser is called
- the timer ends immediately after the last trade has been parsed

From that I calculate:

- total parse time across runs
- average nanoseconds per trade across runs
- median nanoseconds per trade
- best nanoseconds per trade

I chose this setup because it isolates parsing from network I/O and gives a more stable benchmark than timing the HTTP request itself

### WebSocket

For WebSocket, the stream is allowed to deliver live aggTrade messages one by one. For each message:

- the frame is read first
- the timer starts immediately before parse_ws_trade(...)
- the timer ends immediately after parse_ws_trade(...) returns
- the duration is added into a running total

After the set amount of successfully parsed trades, I calculate the average parse time per trade and then print all collected trades

This means the WebSocket benchmark excludes:

- waiting on the socket
- network jitter
- console output
- file I/O

and measures only the parsing step itself

## Functionality Of Each Function

- write_callback(...)
  This is the libcurl write callback used by the REST path. It appends incoming response bytes into one std::string so the full REST payload can be parsed later from memory

- build_rest_url(...)
  This builds the Binance REST URL for GET /fapi/v1/aggTrades using the selected symbol and limit

- build_ws_base_url()
  This returns the base WebSocket URL used for the Binance USDⓈ-M Futures market stream connection

- build_ws_path(...)
  This builds the WebSocket stream path for the selected symbol. It also converts the symbol to lowercase because Binance stream names use lowercase symbols

- fetch_rest_payload(...)
  This performs the REST request, checks that the HTTP status is successful, and stores the raw response body into memory for parsing and benchmarking

- run_rest_mode(...)
  This runs the REST side of Part 2. It fetches one batch of trades, benchmarks the parsing over repeated in-memory runs, reports the parsing metrics, and then prints the parsed trades

- run_ws_mode(...)
  This runs the WebSocket side of Part 2. It opens the live aggTrade stream, receives trades one by one, times each individual parse, accumulates the measurements, reports the final benchmark, and then prints the collected trades

- print_trade_list(...)
  This prints the parsed trades in the output shape requested by the task. I kept this separate from parsing so that terminal output does not distort the benchmark

- skip_whitespace(...)
  This advances the parsing cursor past insignificant JSON whitespace so the rest of the parser can stay focused on structure and values

- consume_char(...)
  This checks whether the next significant character matches the expected JSON structural character such as {, }, [, ], :, or ,

- parse_json_string_view(...)
  This parses a quoted JSON string and returns it as a std::string_view into the original input buffer. This is how p and q are extracted without copying

- parse_uint64(...)
  This parses one unsigned integer directly from the input bytes into a uint64_t

- parse_bool(...)
  This parses the JSON literals true and false for the m field

- skip_compound(...)
  This skips over nested JSON objects or arrays for fields that are not needed by the task

- skip_number(...)
  This skips numeric values when the parser encounters a field that is not required and does not need to store it

- skip_literal(...)
  This skips fixed JSON literals such as true, false, or null when they appear in values the parser is ignoring

- skip_value(...)
  This is the generic skipping helper for unknown or irrelevant keys. It allows the parser to stay order-independent and ignore fields such as nq, e, E, and s

- parse_trade_object_cursor(...)
  This is the core parsing routine for one trade object. It scans the object once, extracts the required fields, skips everything else, and checks that all required fields were present before reporting success

- parse_trade_object(...)
  This is the direct public wrapper for parsing one aggregate-trade object from a raw buffer

- parse_rest_trade_batch(...)
  This parses the REST payload, which arrives as one top-level JSON array of trade objects. It repeatedly calls the trade-object parser for each array element

- parse_ws_trade(...)
  This parses one WebSocket aggTrade payload, which arrives as a single JSON object per message

- main(...)
  This is the entry point. Depending on which line is commented out, it runs either the REST benchmark path or the WebSocket benchmark path

## Complexity Comment

The parser runs in O(L) time per trade, where L is the length of the JSON message being parsed. The reason is that the algorithm scans the input buffer once and performs constant work for each visited byte or recognized field

The parser uses O(1) auxiliary space per trade, because it writes into a fixed-size AggTrade struct and does not build any dynamic JSON tree. The only variable-sized data kept for the parsed trade is represented through std::string_view, which points into already existing message memory rather than allocating new storage

In practice, the Binance aggregate trade payload is small and bounded, so the observed parse cost behaves close to constant time per message, even though the formal complexity is linear in message length
