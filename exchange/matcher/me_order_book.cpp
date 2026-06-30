#include "me_order_book.h"
#include "matcher/matching_engine.h"

using namespace Common;

namespace Exchange {
    MEOrderBook::MEOrderBook(TickerId ticker_id, quill::Logger* logger, MatchingEngine *matching_engine)
        : ticker_id_(ticker_id), matching_engine_(matching_engine),
          orders_at_price_pool_(ME_MAX_PRICE_LEVELS), order_pool_(ME_MAX_ORDER_IDS),
          logger_(logger) {
        price_orders_at_price_.reserve(ME_MAX_PRICE_LEVELS * 2);
    }

    MEOrderBook::~MEOrderBook() {
        LOG_DEBUG(logger_, "OrderBook\n{}", toString(false, true));
        matching_engine_ = nullptr;
        bids_by_price_ = asks_by_price_ = nullptr;
        cid_oid_to_order_.clear();
    }

    auto MEOrderBook::match(TickerId ticker_id, ClientId client_id, Side side,
                            OrderId client_order_id, OrderId new_market_order_id,
                            MEOrder *itr, Qty *leaves_qty) noexcept {
        const auto order    = itr;
        const auto order_qty= order->qty_;
        const auto fill_qty = std::min(*leaves_qty, order_qty);

        *leaves_qty  -= fill_qty;
        order->qty_  -= fill_qty;

        client_response_ = {ClientResponseType::FILLED, client_id, ticker_id, client_order_id,
                            new_market_order_id, side, itr->price_, fill_qty, *leaves_qty};
        matching_engine_->sendClientResponse(&client_response_);

        client_response_ = {ClientResponseType::FILLED, order->client_id_, ticker_id, order->client_order_id_,
                            order->market_order_id_, order->side_, itr->price_, fill_qty, order->qty_};
        matching_engine_->sendClientResponse(&client_response_);

        market_update_ = {MarketUpdateType::TRADE, OrderId_INVALID, ticker_id, side, itr->price_, fill_qty, Priority_INVALID};
        matching_engine_->sendMarketUpdate(&market_update_);

        if (!order->qty_) {
            market_update_ = {MarketUpdateType::CANCEL, order->market_order_id_, ticker_id,
                              order->side_, order->price_, order_qty, Priority_INVALID};
            matching_engine_->sendMarketUpdate(&market_update_);

            START_MEASURE(Exchange_MEOrderBook_removeOrder);
            removeOrder(order);
            END_MEASURE(Exchange_MEOrderBook_removeOrder, logger_);
        } else {
            market_update_ = {MarketUpdateType::MODIFY, order->market_order_id_, ticker_id,
                              order->side_, order->price_, order->qty_, order->priority_};
            matching_engine_->sendMarketUpdate(&market_update_);
        }
    }

    auto MEOrderBook::checkForMatch(ClientId client_id, OrderId client_order_id, TickerId ticker_id,
                                    Side side, Price price, Qty qty, Qty new_market_order_id) noexcept {
        auto leaves_qty = qty;

        if (side == Side::BUY) {
            while (leaves_qty && asks_by_price_) {
                const auto ask_itr = asks_by_price_->first_me_order_;
                if (LIKELY(price < ask_itr->price_)) break;
                START_MEASURE(Exchange_MEOrderBook_match);
                match(ticker_id, client_id, side, client_order_id, new_market_order_id, ask_itr, &leaves_qty);
                END_MEASURE(Exchange_MEOrderBook_match, logger_);
            }
        }
        if (side == Side::SELL) {
            while (leaves_qty && bids_by_price_) {
                const auto bid_itr = bids_by_price_->first_me_order_;
                if (LIKELY(price > bid_itr->price_)) break;
                START_MEASURE(Exchange_MEOrderBook_match);
                match(ticker_id, client_id, side, client_order_id, new_market_order_id, bid_itr, &leaves_qty);
                END_MEASURE(Exchange_MEOrderBook_match, logger_);
            }
        }
        return leaves_qty;
    }

    auto MEOrderBook::add(ClientId client_id, OrderId client_order_id, TickerId ticker_id,
                          Side side, Price price, Qty qty) noexcept -> void {
        const auto new_market_order_id = generateNewMarketOrderId();
        client_response_ = {ClientResponseType::ACCEPTED, client_id, ticker_id, client_order_id,
                            new_market_order_id, side, price, 0, qty};
        matching_engine_->sendClientResponse(&client_response_);

        START_MEASURE(Exchange_MEOrderBook_checkForMatch);
        const auto leaves_qty = checkForMatch(client_id, client_order_id, ticker_id, side, price, qty, new_market_order_id);
        END_MEASURE(Exchange_MEOrderBook_checkForMatch, logger_);

        if (LIKELY(leaves_qty)) {
            const auto priority = getNextPriority(price);
            auto order = order_pool_.allocate(ticker_id, client_id, client_order_id, new_market_order_id,
                                              side, price, leaves_qty, priority, nullptr, nullptr);
            START_MEASURE(Exchange_MEOrderBook_addOrder);
            addOrder(order);
            END_MEASURE(Exchange_MEOrderBook_addOrder, logger_);

            market_update_ = {MarketUpdateType::ADD, new_market_order_id, ticker_id, side, price, leaves_qty, priority};
            matching_engine_->sendMarketUpdate(&market_update_);
        }
    }

    auto MEOrderBook::cancel(ClientId client_id, OrderId order_id, TickerId ticker_id) noexcept -> void {
        MEOrder *exchange_order = nullptr;
        auto cid_it = cid_oid_to_order_.find(client_id);
        if (LIKELY(cid_it != cid_oid_to_order_.end())) {
            auto oid_it = cid_it->second.find(order_id);
            if (oid_it != cid_it->second.end())
                exchange_order = oid_it->second;
        }

        if (UNLIKELY(!exchange_order)) {
            client_response_ = {ClientResponseType::CANCEL_REJECTED, client_id, ticker_id, order_id,
                                OrderId_INVALID, Side::INVALID, Price_INVALID, Qty_INVALID, Qty_INVALID};
        } else {
            client_response_ = {ClientResponseType::CANCELED, client_id, ticker_id, order_id,
                                exchange_order->market_order_id_, exchange_order->side_,
                                exchange_order->price_, Qty_INVALID, exchange_order->qty_};
            market_update_ = {MarketUpdateType::CANCEL, exchange_order->market_order_id_, ticker_id,
                              exchange_order->side_, exchange_order->price_, 0, exchange_order->priority_};

            START_MEASURE(Exchange_MEOrderBook_removeOrder);
            removeOrder(exchange_order);
            END_MEASURE(Exchange_MEOrderBook_removeOrder, logger_);

            matching_engine_->sendMarketUpdate(&market_update_);
        }
        matching_engine_->sendClientResponse(&client_response_);
    }

    auto MEOrderBook::toString(bool detailed, bool validity_check) const -> std::string {
        std::stringstream ss;

        auto printer = [&](std::stringstream &ss, MEOrdersAtPrice *itr, Side side,
                           Price &last_price, bool sanity_check) {
            char buf[4096];
            Qty    qty = 0;
            size_t num_orders = 0;
            for (auto o = itr->first_me_order_; ; o = o->next_order_) {
                qty += o->qty_;
                ++num_orders;
                if (o->next_order_ == itr->first_me_order_) break;
            }
            sprintf(buf, " <px:%3s p:%3s n:%3s> %-3s @ %-5s(%-4s)",
                    priceToString(itr->price_).c_str(),
                    priceToString(itr->prev_entry_->price_).c_str(),
                    priceToString(itr->next_entry_->price_).c_str(),
                    priceToString(itr->price_).c_str(),
                    qtyToString(qty).c_str(), std::to_string(num_orders).c_str());
            ss << buf;
            if (detailed) {
                for (auto o = itr->first_me_order_; ; o = o->next_order_) {
                    sprintf(buf, "[oid:%s q:%s p:%s n:%s] ",
                            orderIdToString(o->market_order_id_).c_str(), qtyToString(o->qty_).c_str(),
                            orderIdToString(o->prev_order_ ? o->prev_order_->market_order_id_ : OrderId_INVALID).c_str(),
                            orderIdToString(o->next_order_ ? o->next_order_->market_order_id_ : OrderId_INVALID).c_str());
                    ss << buf;
                    if (o->next_order_ == itr->first_me_order_) break;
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
