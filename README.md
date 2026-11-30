# TickCore — C++20 Price-Time Priority Limit Order Book & Matching Engine

A zero-dependency **C++20** financial matching engine implementing **Limit**, **Market**, and **Immediate-or-Cancel (IOC)** order matching with **Price-Time (FIFO) Priority**, **`O(1)` order cancellation**, and a built-in HTTP Market Depth & Order Entry Console.

![TickCore Dark Mode](assets/dashboard_dark.png)

## Features

- **Price-Time Priority Matching**: Red-black tree price levels (`std::map`) with intrusive FIFO order queues (`std::list`) for deterministic bid/ask matching.
- **`O(1)` Order Cancellation**: Hash-indexed order locators (`std::unordered_map`) remove resting orders in constant time without scanning price levels.
- **Measured High Throughput**: Benchmarked at **865,066 orders/sec** (`115.6 ms` for 100,000 crossing/resting orders) on Windows x64 (`g++ -O3 -std=c++20`).
- **Embedded HTTP Depth Viewer**: Real-time bid/ask book levels, spread, execution tape, and interactive order entry via `WinSock2`/POSIX sockets.

## How to Build, Test & Run

```bash
git clone https://github.com/tkb-bit/cpp-orderbook-matching-engine.git
cd cpp-orderbook-matching-engine
g++ -std=c++20 -O3 -Wall -Wextra -Iinclude tests/orderbook_test.cpp -o build/orderbook_tests.exe
.\build\orderbook_tests.exe
g++ -std=c++20 -O3 -Wall -Wextra -Iinclude src/main.cpp -o build/orderbook_server.exe -lws2_32
.\build\orderbook_server.exe
```

Open `http://127.0.0.1:8014` in your browser.

## License

MIT License — see [LICENSE](LICENSE).
