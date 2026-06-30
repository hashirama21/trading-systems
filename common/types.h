#pragma once

#include <cstdint>
#include <limits>
#include <sstream>
#include <array>

#include "common/macros.h"

namespace Common {
    constexpr size_t ME_MAX_TICKERS          = 8;
    constexpr size_t ME_MAX_CLIENT_UPDATES   = 256 * 1024;
    constexpr size_t ME_MAX_MARKET_UPDATES   = 256 * 1024;
    constexpr size_t ME_MAX_NUM_CLIENTS      = 256;
    constexpr size_t ME_MAX_ORDER_IDS        = 1024 * 1024;
    constexpr size_t ME_MAX_CLIENT_ORDER_IDS = 1024 * 16;
    constexpr size_t ME_MAX_PRICE_LEVELS     = 256;

    using OrderId  = uint64_t;
    using TickerId = uint32_t;
    using ClientId = uint32_t;
    using Price    = int64_t;
    using Qty      = uint32_t;
    using Priority = uint64_t;

    constexpr auto OrderId_INVALID  = std::numeric_limits<OrderId>::max();
    constexpr auto TickerId_INVALID = std::numeric_limits<TickerId>::max();
    constexpr auto ClientId_INVALID = std::numeric_limits<ClientId>::max();
    constexpr auto Price_INVALID    = std::numeric_limits<Price>::max();
    constexpr auto Qty_INVALID      = std::numeric_limits<Qty>::max();
    constexpr auto Priority_INVALID = std::numeric_limits<Priority>::max();

    inline auto orderIdToString(OrderId id) -> std::string {
        return (id == OrderId_INVALID) ? "INVALID" : std::to_string(id);
    }
    inline auto tickerIdToString(TickerId id) -> std::string {
        return (id == TickerId_INVALID) ? "INVALID" : std::to_string(id);
    }
    inline auto clientIdToString(ClientId id) -> std::string {
        return (id == ClientId_INVALID) ? "INVALID" : std::to_string(id);
    }
    inline auto priceToString(Price p) -> std::string {
        return (p == Price_INVALID) ? "INVALID" : std::to_string(p);
    }
    inline auto qtyToString(Qty q) -> std::string {
        return (q == Qty_INVALID) ? "INVALID" : std::to_string(q);
    }
    inline auto priorityToString(Priority p) -> std::string {
        return (p == Priority_INVALID) ? "INVALID" : std::to_string(p);
    }

    enum class Side : int8_t {
        INVALID = 0,
        BUY     = 1,
        SELL    = -1,
        MAX     = 2
    };

    inline auto sideToString(Side side) -> std::string {
        switch (side) {
            case Side::BUY:  return "BUY";
            case Side::SELL: return "SELL";
            default:         return "INVALID";
        }
    }

    inline constexpr auto sideToIndex(Side side) noexcept {
        return static_cast<size_t>(side) + 1;
    }

    inline constexpr auto sideToValue(Side side) noexcept {
        return static_cast<int>(side);
    }

    enum class AlgoType : int8_t {
        INVALID = 0,
        RANDOM  = 1,
        MAKER   = 2,
        TAKER   = 3,
        MAX     = 4
    };

    inline auto algoTypeToString(AlgoType type) -> std::string {
        switch (type) {
            case AlgoType::RANDOM: return "RANDOM";
            case AlgoType::MAKER:  return "MAKER";
            case AlgoType::TAKER:  return "TAKER";
            default:               return "INVALID";
        }
    }

    inline auto stringToAlgoType(const std::string& str) -> AlgoType {
        for (auto i = static_cast<int>(AlgoType::INVALID); i <= static_cast<int>(AlgoType::MAX); ++i) {
            const auto t = static_cast<AlgoType>(i);
            if (algoTypeToString(t) == str) return t;
        }
        return AlgoType::INVALID;
    }

    struct RiskCfg {
        Qty    max_order_size_ = 0;
        Qty    max_position_   = 0;
        double max_loss_       = 0;

        auto toString() const {
            std::stringstream ss;
            ss << "RiskCfg{max-order-size:" << qtyToString(max_order_size_)
               << " max-position:" << qtyToString(max_position_)
               << " max-loss:" << max_loss_ << "}";
            return ss.str();
        }
    };

    struct TradeEngineCfg {
        Qty     clip_      = 0;
        double  threshold_ = 0;
        RiskCfg risk_cfg_;

        auto toString() const {
            std::stringstream ss;
            ss << "TradeEngineCfg{clip:" << qtyToString(clip_)
               << " thresh:" << threshold_
               << " risk:" << risk_cfg_.toString() << "}";
            return ss.str();
        }
    };

    using TradeEngineCfgHashMap = std::array<TradeEngineCfg, ME_MAX_TICKERS>;
}
