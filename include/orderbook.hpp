#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace lob {

enum class Side { Buy, Sell };
enum class OrderType { Limit, Market, IOC };

struct Order {
    uint64_t id;
    Side side;
    OrderType type;
    int64_t price_cents; // e.g., 10050 = $100.50
    uint64_t qty;
    uint64_t remaining;
};

struct Trade {
    uint64_t buy_order_id;
    uint64_t sell_order_id;
    int64_t price_cents;
    uint64_t qty;
};

struct LevelSummary {
    int64_t price_cents;
    uint64_t total_qty;
    size_t order_count;
};

class OrderBook {
public:
    std::vector<Trade> submit_order(uint64_t id, Side side, OrderType type, int64_t price_cents, uint64_t qty) {
        std::vector<Trade> trades;
        if (qty == 0 || index_.count(id) > 0) return trades;

        Order incoming{id, side, type, price_cents, qty, qty};

        if (side == Side::Buy) {
            while (incoming.remaining > 0 && !asks_.empty()) {
                auto best_it = asks_.begin();
                if (type != OrderType::Market && best_it->first > incoming.price_cents) break;

                auto& queue = best_it->second;
                while (incoming.remaining > 0 && !queue.empty()) {
                    Order& maker = queue.front();
                    uint64_t fill = std::min(incoming.remaining, maker.remaining);
                    incoming.remaining -= fill;
                    maker.remaining -= fill;
                    trades.push_back(Trade{incoming.id, maker.id, best_it->first, fill});
                    recent_trades_.push_back(trades.back());
                    if (recent_trades_.size() > 30) recent_trades_.erase(recent_trades_.begin());
                    total_trades_++;
                    total_volume_ += fill;
                    if (maker.remaining == 0) {
                        index_.erase(maker.id);
                        queue.pop_front();
                    }
                }
                if (queue.empty()) asks_.erase(best_it);
            }
            if (incoming.remaining > 0 && type == OrderType::Limit) {
                auto& q = bids_[incoming.price_cents];
                q.push_back(incoming);
                auto it = std::prev(q.end());
                index_[incoming.id] = Locator{Side::Buy, incoming.price_cents, it};
            }
        } else {
            while (incoming.remaining > 0 && !bids_.empty()) {
                auto best_it = bids_.begin();
                if (type != OrderType::Market && best_it->first < incoming.price_cents) break;

                auto& queue = best_it->second;
                while (incoming.remaining > 0 && !queue.empty()) {
                    Order& maker = queue.front();
                    uint64_t fill = std::min(incoming.remaining, maker.remaining);
                    incoming.remaining -= fill;
                    maker.remaining -= fill;
                    trades.push_back(Trade{maker.id, incoming.id, best_it->first, fill});
                    recent_trades_.push_back(trades.back());
                    if (recent_trades_.size() > 30) recent_trades_.erase(recent_trades_.begin());
                    total_trades_++;
                    total_volume_ += fill;
                    if (maker.remaining == 0) {
                        index_.erase(maker.id);
                        queue.pop_front();
                    }
                }
                if (queue.empty()) bids_.erase(best_it);
            }
            if (incoming.remaining > 0 && type == OrderType::Limit) {
                auto& q = asks_[incoming.price_cents];
                q.push_back(incoming);
                auto it = std::prev(q.end());
                index_[incoming.id] = Locator{Side::Sell, incoming.price_cents, it};
            }
        }
        total_orders_++;
        return trades;
    }

    bool cancel_order(uint64_t id) {
        auto it = index_.find(id);
        if (it == index_.end()) return false;
        const Locator loc = it->second;
        if (loc.side == Side::Buy) {
            auto lvl = bids_.find(loc.price_cents);
            if (lvl != bids_.end()) {
                lvl->second.erase(loc.pos);
                if (lvl->second.empty()) bids_.erase(lvl);
            }
        } else {
            auto lvl = asks_.find(loc.price_cents);
            if (lvl != asks_.end()) {
                lvl->second.erase(loc.pos);
                if (lvl->second.empty()) asks_.erase(lvl);
            }
        }
        index_.erase(it);
        return true;
    }

    std::vector<LevelSummary> top_bids(size_t n = 8) const {
        std::vector<LevelSummary> out;
        for (auto it = bids_.begin(); it != bids_.end() && out.size() < n; ++it) {
            uint64_t sum = 0;
            for (const auto& o : it->second) sum += o.remaining;
            out.push_back({it->first, sum, it->second.size()});
        }
        return out;
    }

    std::vector<LevelSummary> top_asks(size_t n = 8) const {
        std::vector<LevelSummary> out;
        for (auto it = asks_.begin(); it != asks_.end() && out.size() < n; ++it) {
            uint64_t sum = 0;
            for (const auto& o : it->second) sum += o.remaining;
            out.push_back({it->first, sum, it->second.size()});
        }
        return out;
    }

    int64_t best_bid() const { return bids_.empty() ? 0 : bids_.begin()->first; }
    int64_t best_ask() const { return asks_.empty() ? 0 : asks_.begin()->first; }
    uint64_t total_orders() const { return total_orders_; }
    uint64_t total_trades() const { return total_trades_; }
    uint64_t total_volume() const { return total_volume_; }
    size_t open_orders() const { return index_.size(); }
    const std::vector<Trade>& recent_trades() const { return recent_trades_; }

    std::string to_json(double orders_per_sec = 0.0) const {
        std::ostringstream os;
        os << "{\"best_bid\":" << best_bid()
           << ",\"best_ask\":" << best_ask()
           << ",\"spread_cents\":" << ((best_bid() > 0 && best_ask() > 0) ? (best_ask() - best_bid()) : 0)
           << ",\"total_orders\":" << total_orders_
           << ",\"open_orders\":" << index_.size()
           << ",\"total_trades\":" << total_trades_
           << ",\"total_volume\":" << total_volume_
           << ",\"bench_ops_per_sec\":" << static_cast<uint64_t>(orders_per_sec)
           << ",\"bids\":[";
        auto b = top_bids(8);
        for (size_t i = 0; i < b.size(); ++i) {
            if (i) os << ",";
            os << "{\"price_cents\":" << b[i].price_cents << ",\"qty\":" << b[i].total_qty << ",\"orders\":" << b[i].order_count << "}";
        }
        os << "],\"asks\":[";
        auto a = top_asks(8);
        for (size_t i = 0; i < a.size(); ++i) {
            if (i) os << ",";
            os << "{\"price_cents\":" << a[i].price_cents << ",\"qty\":" << a[i].total_qty << ",\"orders\":" << a[i].order_count << "}";
        }
        os << "],\"trades\":[";
        for (size_t i = 0; i < recent_trades_.size(); ++i) {
            const auto& t = recent_trades_[recent_trades_.size() - 1 - i];
            if (i) os << ",";
            os << "{\"buy\":" << t.buy_order_id << ",\"sell\":" << t.sell_order_id << ",\"price_cents\":" << t.price_cents << ",\"qty\":" << t.qty << "}";
        }
        os << "]}";
        return os.str();
    }

private:
    struct Locator {
        Side side;
        int64_t price_cents;
        std::list<Order>::iterator pos;
    };

    std::map<int64_t, std::list<Order>, std::greater<int64_t>> bids_;
    std::map<int64_t, std::list<Order>, std::less<int64_t>> asks_;
    std::unordered_map<uint64_t, Locator> index_;
    std::vector<Trade> recent_trades_;
    uint64_t total_orders_ = 0;
    uint64_t total_trades_ = 0;
    uint64_t total_volume_ = 0;
};

} // namespace lob
