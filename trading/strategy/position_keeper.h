#pragma once

#include <sstream>

#include "common/macros.h"
#include "common/types.h"
#include "common/logger.h"

#include "exchange/order_server/client_response.h"
#include "market_order_book.h"

namespace Trading {
    struct PositionInfo {
        int32_t position_ = 0;
        double  real_pnl_ = 0, unreal_pnl_ = 0, total_pnl_ = 0;
        std::array<double, Common::sideToIndex(Common::Side::MAX) + 1> open_vwap_{};
        Common::Qty volume_ = 0;
        const BBO *bbo_ = nullptr;

        auto toString() const {
            std::stringstream ss;
            ss << "Position{"
               << "pos:"   << position_
               << " u-pnl:"<< unreal_pnl_
               << " r-pnl:"<< real_pnl_
               << " t-pnl:"<< total_pnl_
               << " vol:"  << Common::qtyToString(volume_)
               << " vwaps:["
               << (position_ ? open_vwap_.at(Common::sideToIndex(Common::Side::BUY)) / std::abs(position_) : 0)
               << "X"
               << (position_ ? open_vwap_.at(Common::sideToIndex(Common::Side::SELL)) / std::abs(position_) : 0)
               << "] "
               << (bbo_ ? bbo_->toString() : "")
               << "}";
            return ss.str();
        }

        auto addFill(const Exchange::MEClientResponse *cr, quill::Logger *logger) noexcept {
            const auto old_position  = position_;
            const auto side_index    = Common::sideToIndex(cr->side_);
            const auto opp_index     = Common::sideToIndex(cr->side_ == Common::Side::BUY ? Common::Side::SELL : Common::Side::BUY);
            const auto side_value    = Common::sideToValue(cr->side_);

            position_ += cr->exec_qty_ * side_value;
            volume_   += cr->exec_qty_;

            if (old_position * side_value >= 0) {
                open_vwap_[side_index] += cr->price_ * cr->exec_qty_;
            } else {
                const auto opp_vwap = open_vwap_[opp_index] / std::abs(old_position);
                open_vwap_[opp_index] = opp_vwap * std::abs(position_);
                real_pnl_ += std::min(static_cast<int32_t>(cr->exec_qty_), std::abs(old_position)) *
                             (opp_vwap - cr->price_) * side_value;
                if (position_ * old_position < 0) {
                    open_vwap_[side_index] = cr->price_ * std::abs(position_);
                    open_vwap_[opp_index]  = 0;
                }
            }

            if (!position_) {
                open_vwap_[Common::sideToIndex(Common::Side::BUY)]  = 0;
                open_vwap_[Common::sideToIndex(Common::Side::SELL)] = 0;
                unreal_pnl_ = 0;
            } else {
                if (position_ > 0)
                    unreal_pnl_ = (cr->price_ - open_vwap_[Common::sideToIndex(Common::Side::BUY)] / std::abs(position_)) * std::abs(position_);
                else
                    unreal_pnl_ = (open_vwap_[Common::sideToIndex(Common::Side::SELL)] / std::abs(position_) - cr->price_) * std::abs(position_);
            }
            total_pnl_ = unreal_pnl_ + real_pnl_;

            LOG_DEBUG(logger, "{} {}", toString(), cr->toString());
        }

        auto updateBBO(const BBO *bbo, quill::Logger *logger) noexcept {
            bbo_ = bbo;
            if (position_ && bbo->bid_price_ != Common::Price_INVALID && bbo->ask_price_ != Common::Price_INVALID) {
                const auto mid = (bbo->bid_price_ + bbo->ask_price_) * 0.5;
                if (position_ > 0)
                    unreal_pnl_ = (mid - open_vwap_[Common::sideToIndex(Common::Side::BUY)] / std::abs(position_)) * std::abs(position_);
                else
                    unreal_pnl_ = (open_vwap_[Common::sideToIndex(Common::Side::SELL)] / std::abs(position_) - mid) * std::abs(position_);

                const auto old_total = total_pnl_;
                total_pnl_ = unreal_pnl_ + real_pnl_;
                if (total_pnl_ != old_total)
                    LOG_DEBUG(logger, "{} {}", toString(), bbo_->toString());
            }
        }
    };

    class PositionKeeper {
    public:
        explicit PositionKeeper(quill::Logger *logger) : logger_(logger) {}

        auto addFill(const Exchange::MEClientResponse *cr) noexcept {
            ticker_position_.at(cr->ticker_id_).addFill(cr, logger_);
        }

        auto updateBBO(Common::TickerId ticker_id, const BBO *bbo) noexcept {
            ticker_position_.at(ticker_id).updateBBO(bbo, logger_);
        }

        auto getPositionInfo(Common::TickerId ticker_id) const noexcept {
            return &ticker_position_.at(ticker_id);
        }

        auto toString() const {
            double total_pnl = 0;
            Common::Qty total_vol = 0;
            std::stringstream ss;
            for (Common::TickerId i = 0; i < ticker_position_.size(); ++i) {
                ss << "TickerId:" << Common::tickerIdToString(i) << " " << ticker_position_.at(i).toString() << "\n";
                total_pnl += ticker_position_.at(i).total_pnl_;
                total_vol += ticker_position_.at(i).volume_;
            }
            ss << "Total PnL:" << total_pnl << " Vol:" << total_vol << "\n";
            return ss.str();
        }

        PositionKeeper()                                       = delete;
        PositionKeeper(const PositionKeeper&)                  = delete;
        PositionKeeper(PositionKeeper&&)                       = delete;
        PositionKeeper& operator=(const PositionKeeper&)       = delete;
        PositionKeeper& operator=(PositionKeeper&&)            = delete;

    private:
        quill::Logger *logger_ = nullptr;
        std::array<PositionInfo, Common::ME_MAX_TICKERS> ticker_position_;
    };
}
