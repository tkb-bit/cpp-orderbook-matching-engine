#include <cassert>
#include <chrono>
#include <iostream>
#include "orderbook.hpp"

int main() {
    lob::OrderBook book;

    // Price-time priority & partial fill verification
    book.submit_order(1, lob::Side::Sell, lob::OrderType::Limit, 10050, 100);
    book.submit_order(2, lob::Side::Sell, lob::OrderType::Limit, 10040, 50);
    book.submit_order(3, lob::Side::Sell, lob::OrderType::Limit, 10040, 25);

    auto trades = book.submit_order(4, lob::Side::Buy, lob::OrderType::Limit, 10050, 120);
    assert(trades.size() == 3);
    assert(trades[0].sell_order_id == 2 && trades[0].price_cents == 10040 && trades[0].qty == 50);
    assert(trades[1].sell_order_id == 3 && trades[1].price_cents == 10040 && trades[1].qty == 25);
    assert(trades[2].sell_order_id == 1 && trades[2].price_cents == 10050 && trades[2].qty == 45);
    assert(book.best_ask() == 10050);
    assert(book.open_orders() == 1);

    // O(1) cancel verification
    assert(book.cancel_order(1) == true);
    assert(book.cancel_order(1) == false);
    assert(book.open_orders() == 0);

    // IOC order discards unfilled remainder
    book.submit_order(5, lob::Side::Sell, lob::OrderType::Limit, 10100, 10);
    auto ioc_trades = book.submit_order(6, lob::Side::Buy, lob::OrderType::IOC, 10100, 30);
    assert(ioc_trades.size() == 1 && ioc_trades[0].qty == 10);
    assert(book.open_orders() == 0);

    // Throughput benchmark: 100,000 orders
    lob::OrderBook bench;
    auto t0 = std::chrono::steady_clock::now();
    for (uint64_t i = 1; i <= 100000; ++i) {
        auto side = (i % 2 == 0) ? lob::Side::Buy : lob::Side::Sell;
        int64_t px = 10000 + static_cast<int64_t>((i % 40) - 20);
        bench.submit_order(i, side, lob::OrderType::Limit, px, 10 + (i % 5));
    }
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
    double ops = 100000.0 / (static_cast<double>(us) / 1e6);
    std::cout << "All C++20 OrderBook tests passed! Throughput: " << static_cast<uint64_t>(ops) << " orders/sec (" << us << " us for 100k orders)\n";
    return 0;
}
