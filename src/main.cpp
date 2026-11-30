#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include "orderbook.hpp"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using sock_t = SOCKET;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using sock_t = int;
#define INVALID_SOCKET -1
#define closesocket close
#endif

static std::string read_file(const std::string& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs) return "<h1>Missing web/index.html</h1>";
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return ss.str();
}

static double run_throughput_benchmark() {
    lob::OrderBook b;
    auto t0 = std::chrono::steady_clock::now();
    for (uint64_t i = 1; i <= 50000; ++i) {
        auto side = (i % 2 == 0) ? lob::Side::Buy : lob::Side::Sell;
        b.submit_order(i, side, lob::OrderType::Limit, 10000 + static_cast<int64_t>((i % 30) - 15), 10);
    }
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
    return us > 0 ? (50000.0 / (static_cast<double>(us) / 1e6)) : 0.0;
}

static uint64_t parse_u64(const std::string& body, const std::string& key, uint64_t def) {
    auto pos = body.find("\"" + key + "\"");
    if (pos == std::string::npos) return def;
    pos = body.find(':', pos);
    if (pos == std::string::npos) return def;
    try { return std::stoull(body.substr(pos + 1)); } catch (...) { return def; }
}

int main() {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif

    lob::OrderBook book;
    uint64_t next_id = 1000;
    const double bench_ops = run_throughput_benchmark();

    // Seed realistic resting depth
    for (int i = 0; i < 6; ++i) {
        book.submit_order(next_id++, lob::Side::Buy, lob::OrderType::Limit, 10000 - i * 5, 40 + i * 15);
        book.submit_order(next_id++, lob::Side::Sell, lob::OrderType::Limit, 10010 + i * 5, 35 + i * 15);
    }
    book.submit_order(next_id++, lob::Side::Buy, lob::OrderType::Market, 0, 20);

    const std::string html = read_file("web/index.html");

    sock_t srv = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    addr.sin_port = htons(8014);

    if (bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(srv, 16) != 0) {
        std::cerr << "Failed to bind 127.0.0.1:8014\n";
        return 1;
    }
    std::cout << "C++20 OrderBook Engine listening on http://127.0.0.1:8014 (bench=" << static_cast<uint64_t>(bench_ops) << " ops/s)\n";

    while (true) {
        sock_t cli = accept(srv, nullptr, nullptr);
        if (cli == INVALID_SOCKET) continue;
        char buf[4096];
        int n = recv(cli, buf, sizeof(buf) - 1, 0);
        if (n <= 0) { closesocket(cli); continue; }
        buf[n] = '\0';
        std::string req(buf);
        std::string line = req.substr(0, req.find("\r\n"));
        std::string body_part;
        auto sep = req.find("\r\n\r\n");
        if (sep != std::string::npos) body_part = req.substr(sep + 4);

        std::string ctype = "application/json";
        std::string payload;

        if (line.rfind("GET /api/book", 0) == 0) {
            payload = book.to_json(bench_ops);
        } else if (line.rfind("GET /api/health", 0) == 0) {
            payload = "{\"status\":\"ok\"}";
        } else if (line.rfind("POST /api/order", 0) == 0) {
            bool is_buy = body_part.find("\"sell\"") == std::string::npos && body_part.find("\"Sell\"") == std::string::npos;
            lob::OrderType otype = body_part.find("\"market\"") != std::string::npos ? lob::OrderType::Market : lob::OrderType::Limit;
            int64_t px = static_cast<int64_t>(parse_u64(body_part, "price_cents", 10005));
            uint64_t qty = parse_u64(body_part, "qty", 25);
            book.submit_order(next_id++, is_buy ? lob::Side::Buy : lob::Side::Sell, otype, px, qty);
            payload = book.to_json(bench_ops);
        } else {
            ctype = "text/html; charset=utf-8";
            payload = html;
        }

        std::ostringstream resp;
        resp << "HTTP/1.1 200 OK\r\nContent-Type: " << ctype << "\r\nContent-Length: " << payload.size()
             << "\r\nConnection: close\r\n\r\n" << payload;
        std::string out = resp.str();
        send(cli, out.c_str(), static_cast<int>(out.size()), 0);
        closesocket(cli);
    }
    return 0;
}
