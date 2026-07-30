#include <curl/curl.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/core/buffers_to_string.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/beast/websocket/ssl.hpp>
#include <openssl/err.h>
#include <openssl/ssl.h>

#include "agg_trade.hpp"
#include "agg_trade_parser.hpp"
#include "agg_trade_printer.hpp"

namespace {

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace ssl = asio::ssl;
namespace websocket = beast::websocket;
using tcp = asio::ip::tcp;
using Clock = std::chrono::steady_clock;

constexpr long kRestLimit = 10;
constexpr int kRestBenchmarkRuns = 5;
constexpr long kWsTradeCount = 10;

struct RestBenchmarkResult {
  std::uint64_t total_parse_ns = 0;
  double average_ns_per_trade = 0.0;
  double median_ns_per_trade = 0.0;
  double best_ns_per_trade = 0.0;
  std::size_t parsed_trade_count = 0;
};

struct WsBenchmarkResult {
  std::uint64_t total_parse_ns = 0;
  double average_ns_per_trade = 0.0;
  std::size_t parsed_trade_count = 0;
  std::vector<std::uint64_t> per_trade_parse_ns;
};

size_t write_callback(char* ptr, size_t size, size_t nmemb, void* userdata) {
  const size_t bytes = size * nmemb;
  std::string* response = static_cast<std::string*>(userdata);
  response->append(ptr, bytes);
  return bytes;
}

std::string build_rest_url(const std::string& symbol, const long limit) {
  return "https://fapi.binance.com/fapi/v1/aggTrades?symbol=" + symbol +
         "&limit=" + std::to_string(limit);
}

std::string build_ws_base_url() {
  return "wss://fstream.binance.com/market/ws";
}

std::string build_ws_path(const std::string& symbol) {
  std::string lower_symbol = symbol;
  for (char& ch : lower_symbol) {
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    }
  }

  return "/market/ws/" + lower_symbol + "@aggTrade";
}

bool fetch_rest_payload(const std::string& symbol,
                        const long limit,
                        std::string& response) {
  CURL* curl = curl_easy_init();
  if (curl == nullptr) {
    std::cerr << "curl_easy_init failed\n";
    return false;
  }

  const std::string url = build_rest_url(symbol, limit);
  response.clear();  // Keep the same string object across runs if possible

  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl, CURLOPT_USERAGENT, "low-latency-cpp-assessment/1.0");
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);

  const CURLcode perform_code = curl_easy_perform(curl);
  if (perform_code != CURLE_OK) {
    std::cerr << "GET request failed: " << curl_easy_strerror(perform_code)
              << '\n';
    curl_easy_cleanup(curl);
    return false;
  }

  long http_status = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_status);
  curl_easy_cleanup(curl);

  if (http_status != 200) {
    std::cerr << "GET request returned HTTP " << http_status << '\n';
    return false;
  }

  return true;
}

// Benchmark REST parsing on one in-memory batch and print the trades afterward
[[maybe_unused]] bool run_rest_mode(const std::string& symbol) {
  std::string response;
  if (!fetch_rest_payload(symbol, kRestLimit, response)) {
    return false;
  }

  std::vector<AggTrade> trades;
  trades.reserve(static_cast<std::size_t>(kRestLimit));  // Avoid repeated vector growth during batch parsing

  std::vector<double> run_ns_per_trade;
  run_ns_per_trade.reserve(kRestBenchmarkRuns);

  RestBenchmarkResult result;

  for (int run = 0; run < kRestBenchmarkRuns; ++run) {
    // Only the parser is timed; network I/O is already complete here
    const auto start = Clock::now();
    if (!parse_rest_trade_batch(response.data(), response.size(), trades)) {
      std::cerr << "REST payload parse failed on run " << (run + 1) << '\n';
      return false;
    }
    const auto end = Clock::now();

    const std::uint64_t elapsed_ns =
        static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(end - start)
                .count());

    result.total_parse_ns += elapsed_ns;
    result.parsed_trade_count = trades.size();
    // Normalize the run to per-trade cost so different batch sizes stay comparable
    const double ns_per_trade =
        trades.empty()
            ? 0.0
            : static_cast<double>(elapsed_ns) /
                  static_cast<double>(trades.size());
    run_ns_per_trade.push_back(ns_per_trade);
  }

  std::sort(run_ns_per_trade.begin(), run_ns_per_trade.end());
  // Aggregate the repeated runs into the summary values reported to the user
  result.average_ns_per_trade =
      run_ns_per_trade.empty()
          ? 0.0
          : static_cast<double>(result.total_parse_ns) /
                static_cast<double>(result.parsed_trade_count *
                                    run_ns_per_trade.size());
  result.best_ns_per_trade =
      run_ns_per_trade.empty() ? 0.0 : run_ns_per_trade.front();
  result.median_ns_per_trade =
      run_ns_per_trade.empty()
          ? 0.0
          : run_ns_per_trade[run_ns_per_trade.size() / 2U];

  std::cout << "GET " << build_rest_url(symbol, kRestLimit) << '\n';
  std::cout << "REST parsed trades: " << result.parsed_trade_count << '\n';
  std::cout << "REST total parse ns across " << kRestBenchmarkRuns
            << " runs: " << result.total_parse_ns << '\n';
  std::cout << "REST average ns/trade across runs: "
            << result.average_ns_per_trade << '\n';
  std::cout << "REST median ns/trade: " << result.median_ns_per_trade << '\n';
  std::cout << "REST best ns/trade: " << result.best_ns_per_trade << "\n\n";

  print_trade_list(std::cout, trades);
  return true;
}

// Benchmark one WebSocket trade at a time and print the trades afterward
[[maybe_unused]] bool run_ws_mode(const std::string& symbol) {
  const std::string url = build_ws_base_url();
  const std::string path = build_ws_path(symbol);
  const std::string host = "fstream.binance.com";
  const std::string port = "443";
  const std::string host_header = host + ":" + port;

  std::deque<std::string> raw_payloads;
  std::vector<AggTrade> trades;
  trades.reserve(static_cast<std::size_t>(kWsTradeCount));  // Keep trade storage stable for the whole benchmark

  WsBenchmarkResult result;
  result.per_trade_parse_ns.reserve(static_cast<std::size_t>(kWsTradeCount));

  try {
    asio::io_context ioc;
    ssl::context ctx(ssl::context::tls_client);
    ctx.set_default_verify_paths();

    websocket::stream<beast::ssl_stream<beast::tcp_stream>> ws(ioc, ctx);
    ws.set_option(websocket::stream_base::decorator(
        [](websocket::request_type& req) {
          req.set(beast::http::field::user_agent, "low-latency-cpp-assessment/1.0");
        }));

    if (!SSL_set_tlsext_host_name(ws.next_layer().native_handle(),
                                  host.c_str())) {
      const auto error_code =
          beast::error_code(static_cast<int>(::ERR_get_error()),
                            asio::error::get_ssl_category());
      throw beast::system_error(error_code);
    }

    tcp::resolver resolver(ioc);
    const auto results = resolver.resolve(host, port);
    beast::get_lowest_layer(ws).connect(results);
    ws.next_layer().handshake(ssl::stream_base::client);
    ws.handshake(host_header, path);  // Open the raw aggTrade market stream directly

    std::cout << "WS " << url << '\n';
    std::cout << "STREAM " << path << "\n\n";

    while (result.parsed_trade_count < static_cast<std::size_t>(kWsTradeCount)) {
      beast::flat_buffer buffer;
      ws.read(buffer);  // Network wait happens here and is intentionally not timed
      raw_payloads.push_back(beast::buffers_to_string(buffer.data()));  // Own the frame so string_view stays valid
      const std::string_view payload = raw_payloads.back();

      AggTrade trade;
      // Time only the parse call; socket wait time is excluded
      const auto start = Clock::now();
      const bool ok = parse_ws_trade(payload, trade);
      const auto end = Clock::now();

      if (!ok) {
        raw_payloads.pop_back();  // Drop invalid payloads so they do not extend lifetimes unnecessarily
        continue;
      }

      result.total_parse_ns +=
          static_cast<std::uint64_t>(
              std::chrono::duration_cast<std::chrono::nanoseconds>(end - start)
                  .count());
      result.per_trade_parse_ns.push_back(
          static_cast<std::uint64_t>(
              std::chrono::duration_cast<std::chrono::nanoseconds>(end - start)
                  .count()));
      trades.push_back(trade);  // Keep parsed trades for printing after benchmarking
      ++result.parsed_trade_count;
    }

    // Report a simple average over all individually timed WebSocket parses
    result.average_ns_per_trade =
        result.parsed_trade_count == 0
            ? 0.0
            : static_cast<double>(result.total_parse_ns) /
                  static_cast<double>(result.parsed_trade_count);

    beast::error_code close_ec;
    ws.close(websocket::close_code::normal, close_ec);
  } catch (const std::exception& ex) {
    std::cerr << "WebSocket stream failed: " << ex.what() << '\n';
    return false;
  }

  std::cout << "WS parsed trades: " << result.parsed_trade_count << '\n';
  std::cout << "WS total parse ns: " << result.total_parse_ns << '\n';
  std::cout << "WS average ns/trade: " << result.average_ns_per_trade
            << "\n\n";

  std::cout << "WS per-trade parse ns:\n";
  for (std::size_t i = 0; i < result.per_trade_parse_ns.size(); ++i) {
    std::cout << "trade[" << i << "]: " << result.per_trade_parse_ns[i]
              << '\n';
  }
  std::cout << '\n';

  print_trade_list(std::cout, trades);
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string symbol = (argc > 1) ? argv[1] : "BTCUSDT";

  const CURLcode global_init = curl_global_init(CURL_GLOBAL_DEFAULT);
  if (global_init != CURLE_OK) {
    std::cerr << "curl_global_init failed: " << curl_easy_strerror(global_init)
              << '\n';
    return 1;
  }

  // main.cpp file can be compiled with:
  // g++ -std=c++17 -O2 -Wall -Wextra -pedantic main.cpp agg_trade_parser.cpp agg_trade_printer.cpp -lcurl -lssl -lcrypto -lpthread -o part2_runner
  // The following runs the GET request with the amount of trades set in kRestLimit variable
  std::cout << "Running with REST:" << std::endl;
  const bool ok = run_rest_mode(symbol);
  
  // The following runs the Websockets with the number set in variable kWsTradeCount
  // std::cout << "Running with Websockets:" << std::endl;
  // const bool ok = run_ws_mode(symbol);

  curl_global_cleanup();
  return ok ? 0 : 1;
}
