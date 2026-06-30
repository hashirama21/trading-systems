#include "market_order_book.h"
#include "trade_engine.h"

using namespace Common;

namespace Trading {
    MarketOrderBook::MarketOrderBook(TickerId ticker_id, quill::Logger *logger)
        : ticker_id_(ticker_id),
          orders_at_price_pool_(ME_MAX_PRICE_LEVELS),
          order_pool_(ME_MAX_ORDER_IDS),
          logger_(logger) {
        price_orders_at_price_.reserve(ME_MAX_PRICE_LEVELS * 2);
    }

    MarketOrderBook::~MarketOrderBook() {
        LOG_DEBUG(logger_, "OrderBook\n{}", toString(false, true));
        trade_engine_   = nullptr;
        bids_by_price_  = asks_by_price_ = nullptr;
        oid_to_order_.clear();
    }

    auto MarketOrderBook::onMarketUpdate(const Exchange::MEMarketUpdate *mu) noexcept -> void {
        const auto bid_updated = (bids_by_price_ && mu->side_ == Side::BUY  && mu->price_ >= bids_by_price_->price_);
        const auto ask_updated = (asks_by_price_ && mu->side_ == Side::SELL && mu->price_ <= asks_by_price_->price_);

        switch (mu->type_) {
            case Exchange::MarketUpdateType::ADD: {
                auto order = order_pool_.allocate(mu->order_id_, mu->side_, mu->price_, mu->qty_, mu->priority_, nullptr, nullptr);
                START_MEASURE(Trading_MarketOrderBook_addOrder);
                addOrder(order);
                END_MEASURE(Trading_MarketOrderBook_addOrder, logger_);
                break;
            }
            case Exchange::MarketUpdateType::MODIFY: {
                auto it = oid_to_order_.find(mu->order_id_);
                if (it != oid_to_order_.end()) it->second->qty_ = mu->qty_;
                break;
            }
            case Exchange::MarketUpdateType::CANCEL: {
                auto it = oid_to_order_.find(mu->order_id_);
                if (it != oid_to_order_.end()) {
                    START_MEASURE(Trading_MarketOrderBook_removeOrder);
                    removeOrder(it->second);
                    END_MEASURE(Trading_MarketOrderBook_removeOrder, logger_);
                }
                break;
            }
            case Exchange::MarketUpdateType::TRADE: {
                trade_engine_->onTradeUpdate(mu, this);
                return;
            }
            case Exchange::MarketUpdateType::CLEAR: {
                for (auto &[oid, order] : oid_to_order_)
                    if (order) order_pool_.deallocate(order);
                oid_to_order_.clear();

                if (bids_by_price_) {
                    for (auto b = bids_by_price_->next_entry_; b != bids_by_price_; b = b->next_entry_)
                        orders_at_price_pool_.deallocate(b);
                    orders_at_price_pool_.deallocate(bids_by_price_);
                }
                if (asks_by_price_) {
                    for (auto a = asks_by_price_->next_entry_; a != asks_by_price_; a = a->next_entry_)
                        orders_at_price_pool_.deallocate(a);
                    orders_at_price_pool_.deallocate(asks_by_price_);
                }
                bids_by_price_ = asks_by_price_ = nullptr;
                price_orders_at_price_.clear();
                break;
            }
            default:
                break;
        }

        START_MEASURE(Trading_MarketOrderBook_updateBBO);
        updateBBO(bid_updated, ask_updated);
        END_MEASURE(Trading_MarketOrderBook_updateBBO, logger_);

        LOG_DEBUG(logger_, "{} {}", mu->toString(), bbo_.toString());
        trade_engine_->onOrderBookUpdate(mu->ticker_id_, mu->price_, mu->side_, this);
    }

    auto MarketOrderBook::toString(bool detailed, bool validity_check) const -> std::string {
        std::stringstream ss;

        auto printer = [&](std::stringstream &ss, MarketOrdersAtPrice *itr, Side side,
                           Price &last_price, bool sanity_check) {
            char   buf[4096];
            Qty    qty = 0;
            size_t num_orders = 0;
            for (auto o = itr->first_mkt_order_; ; o = o->next_order_) {
                qty += o->qty_;
                ++num_orders;
                if (o->next_order_ == itr->first_mkt_order_) break;
            }
            sprintf(buf, " <px:%3s p:%3s n:%3s> %-3s @ %-5s(%-4s)",
                    priceToString(itr->price_).c_str(),
                    priceToString(itr->prev_entry_->price_).c_str(),
                    priceToString(itr->next_entry_->price_).c_str(),
                    priceToString(itr->price_).c_str(),
                    qtyToString(qty).c_str(), std::to_string(num_orders).c_str());
            ss << buf;
            if (detailed) {
                for (auto o = itr->first_mkt_order_; ; o = o->next_order_) {
                    sprintf(buf, "[oid:%s q:%s p:%s n:%s] ",
                            orderIdToString(o->order_id_).c_str(), qtyToString(o->qty_).c_str(),
                            orderIdToString(o->prev_order_ ? o->prev_order_->order_id_ : OrderId_INVALID).c_str(),
                            orderIdToString(o->next_order_ ? o->next_order_->order_id_ : OrderId_INVALID).c_str());
                    ss << buf;
                    if (o->next_order_ == itr->first_mkt_order_) break;
                }
            }
            ss << std::endl;
            if (sanity_check) {
                if ((side == Side::SELL && last_price >= itr->price_) ||
                    (side == Side::BUY  && last_price <= itr->price_))
                    FATAL("Bids/Asks not sorted: last:" + priceToString(last_price) + " itr:" + itr->toString());
                last_price = itr->price_;
            }
        };

        ss << "Ticker:" << tickerIdToString(ticker_id_) << std::endl;
        {
            auto ask_itr = asks_by_price_;
            auto last = std::numeric_limits<Price>::min();
            for (size_t count = 0; ask_itr; ++count) {
                ss << "ASKS L:" << count << " => ";
                auto next = (ask_itr->next_entry_ == asks_by_price_ ? nullptr : ask_itr->next_entry_);
                printer(ss, ask_itr, Side::SELL, last, validity_check);
                ask_itr = next;
            }
        }
        ss << std::endl << "                          X" << std::endl << std::endl;
        {
            auto bid_itr = bids_by_price_;
            auto last = std::numeric_limits<Price>::max();
            for (size_t count = 0; bid_itr; ++count) {
                ss << "BIDS L:" << count << " => ";
                auto next = (bid_itr->next_entry_ == bids_by_price_ ? nullptr : bid_itr->next_entry_);
                printer(ss, bid_itr, Side::BUY, last, validity_check);
                bid_itr = next;
            }
        }
        return ss.str();
    }
}
