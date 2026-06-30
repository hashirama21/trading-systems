# Low-Latency Trading System

A complete electronic trading system written in C++20, designed around aggressive latency reduction: no dynamic allocation on the hot path, lock-free inter-thread communication, async I/O, and CPU-cycle-level instrumentation.

The project simulates a full trading ecosystem — exchange side (matching engine, order gateway, market data) and client side (trading strategies, risk management, order management) — communicating over TCP and UDP multicast.

---

## Architecture

```
┌─────────────────────────────────────────────────┐   ┌─────────────────────────────────────────────────┐
│                  EXCHANGE                        │   │               TRADING CLIENT                     │
│                                                  │   │                                                  │
│  ┌──────────────┐   LFQueue   ┌───────────────┐  │   │  ┌──────────────┐   LFQueue   ┌───────────────┐ │
│  │  OrderServer │ ──────────▶ │MatchingEngine │  │   │  │ OrderGateway │ ──────────▶ │  TradeEngine  │ │
│  │  (TCP:12345) │ ◀────────── │  (per-ticker  │  │   │  │  (TCP client)│ ◀────────── │               │ │
│  └──────────────┘             │  order books) │  │   │  └──────────────┘             │  FeatureEngine│ │
│                               └───────┬───────┘  │   │                               │  PositionKpr  │ │
│                                       │ LFQueue   │   │  ┌──────────────┐             │  RiskManager  │ │
│                               ┌───────▼───────┐  │   │  │   MktData    │   LFQueue   │  OrderManager │ │
│                               │  MarketData   │  │   │  │  Consumer    │ ──────────▶ │               │ │
│                               │  Publisher    │  │   │  │  (UDP mcast) │             │  MarketMaker  │ │
│                               │               │  │   │  └──────────────┘             │    or         │ │
│                               │  Incremental  │─UDP──▶                               │  LiquidityTkr │ │
│                               │  Snapshot     │─UDP──▶                               └───────────────┘ │
│                               └───────────────┘  │   │                                                  │
└──────────────────────────────────────────────────┘   └──────────────────────────────────────────────────┘
```

---

## Project Structure

```
trading-systems/
├── common/                       # Shared infrastructure
│   ├── types.h                   # Domain types: OrderId, TickerId, Price, Qty, Side, AlgoType, RiskCfg
│   ├── lf_queue.h                # SPSC lock-free ring buffer
│   ├── mem_pool.h                # Fixed-size memory pool (placement new, zero malloc on hot path)
│   ├── logger.h                  # Quill logger helpers (createLogger, startLoggingBackend)
│   ├── perf_utils.h              # rdtsc() + START_MEASURE/END_MEASURE/TTT_MEASURE macros
│   ├── time_utils.h              # Nanosecond timestamps via std::chrono
│   ├── thread_utils.h            # createAndStartThread with CPU affinity, semaphore-based ready signal
│   ├── socket_utils.h            # TCP/UDP socket creation, non-blocking, Nagle disable, SO_TIMESTAMP
│   ├── tcp_socket.h/cpp          # Non-blocking TCP socket with epoll
│   ├── tcp_server.h/cpp          # TCP server accepting multiple client connections
│   ├── mcast_socket.h/cpp        # UDP multicast send/receive
│   └── macros.h                  # LIKELY/UNLIKELY, ASSERT, FATAL
│
├── exchange/                     # Exchange simulation
│   ├── exchange_main.cpp         # Entry point: wires all components, starts threads
│   ├── matcher/
│   │   ├── me_order.h            # MEOrder, MEOrdersAtPrice node types + hash map typedefs
│   │   ├── me_order_book.h/cpp   # Per-ticker limit order book (price-time priority matching)
│   │   └── matching_engine.h/cpp # Dispatches client requests to order books, publishes responses
│   ├── order_server/
│   │   ├── client_request.h      # MEClientRequest, OMClientRequest wire format
│   │   ├── client_response.h     # MEClientResponse, OMClientResponse wire format
│   │   ├── fifo_sequencer.h      # Sorts multi-client requests by receive timestamp before forwarding
│   │   └── order_server.h/cpp    # TCP server: receives orders, sends responses
│   └── market_data/
│       ├── market_update.h       # MEMarketUpdate, MDPMarketUpdate wire format
│       ├── market_data_publisher.h/cpp  # Publishes incremental updates via UDP multicast
│       └── snapshot_synthesizer.h/cpp   # Reconstructs full book snapshot, publishes periodically
│
├── trading/                      # Trading client
│   ├── trading_main.cpp          # Entry point: parses args, wires components, runs algo
│   ├── strategy/
│   │   ├── market_order.h        # MarketOrder, MarketOrdersAtPrice, BBO types
│   │   ├── market_order_book.h/cpp  # Client-side limit order book (mirrors exchange state)
│   │   ├── feature_engine.h      # Computes fair price and aggressive trade qty ratio
│   │   ├── market_maker.h/cpp    # Passive market-making algorithm
│   │   ├── liquidity_taker.h/cpp # Aggressive momentum algorithm
│   │   ├── om_order.h            # OMOrder state machine (PENDING_NEW → LIVE → DEAD)
│   │   ├── order_manager.h/cpp   # Manages order lifecycle, routes requests through risk
│   │   ├── position_keeper.h     # Tracks position, realized/unrealized PnL, VWAP per ticker
│   │   ├── risk_manager.h/cpp    # Pre-trade checks: order size, position, loss limits
│   │   └── trade_engine.h/cpp    # Main loop: dispatches market data and responses to strategies
│   ├── market_data/
│   │   └── market_data_consumer.h/cpp  # Subscribes to multicast, handles snapshot recovery
│   └── order_gw/
│       └── order_gateway.h/cpp   # TCP client to exchange order server, sequence tracking
│
├── benchmarks/
│   └── CMakeLists.txt
├── scripts/
│   ├── build.sh
│   ├── run_exchange_and_clients.sh
│   └── run_benchmarks.sh
└── CMakeLists.txt
```

---

## Key Design Decisions

### Zero-allocation Hot Path
All order and price-level objects are allocated from `MemPool<T>` at startup using placement new. No `malloc`/`new` is called once the system is running. Deallocation simply marks the block as free — no destructor, no OS call.

### Lock-Free Inter-Thread Communication
All communication between threads uses `LFQueue<T>` — a single-producer / single-consumer ring buffer backed by `std::atomic`. No mutex, no condition variable on the critical path.

```
OrderServer ──[LFQueue<MEClientRequest>]──▶ MatchingEngine
            ◀─[LFQueue<MEClientResponse>]──
MatchingEngine ──[LFQueue<MEMarketUpdate>]──▶ MarketDataPublisher
```

### Async Logging with Quill
All log calls push a structured message to a lock-free queue; a background thread formats and writes to disk. The trading thread is never blocked by disk I/O. Format uses `{}` placeholders (fmtlib-style).

### CPU Cycle Measurement
Latency is measured at nanosecond granularity using the hardware TSC register:

```cpp
START_MEASURE(Exchange_MEOrderBook_add);
order_book->add(...);
END_MEASURE(Exchange_MEOrderBook_add, logger);
// logs: "RDTSC Exchange_MEOrderBook_add 312"
```

End-to-end timestamps use `TTT_MEASURE` with wall-clock nanoseconds to trace the full order lifecycle across thread boundaries.

### Price-Level Order Book
Each side (bid/ask) is a doubly-linked circular list of `MEOrdersAtPrice` nodes sorted by aggressiveness. Orders within a price level are a doubly-linked circular list in FIFO priority order. Price→level lookup uses `std::unordered_map<Price, MEOrdersAtPrice*>` (pre-reserved) — avoiding the silent hash collision that direct-mapped arrays with modulo indexing produce.

### FIFO Sequencing
When multiple clients send orders in the same epoll poll cycle, the `FIFOSequencer` sorts them by software receive timestamp before forwarding to the matching engine — ensuring fairness independent of TCP connection ordering.

### Thread Affinity
Every thread is pinned to a specific CPU core via `pthread_setaffinity_np`. Pass `core_id = -1` to skip affinity (used in development). The thread factory uses `std::binary_semaphore` to signal the caller once affinity is set — no arbitrary sleep.

---

## Trading Algorithms

### Market Maker (`AlgoType::MAKER`)
Maintains one passive bid and one passive ask at all times. After each order book update:

1. Computes **fair price** from the `FeatureEngine`:
   ```
   fair = (bid_price × ask_qty + ask_price × bid_qty) / (bid_qty + ask_qty)
   ```
2. Places bid one tick below best bid (or at best bid if fair price is far enough above).
3. Places ask one tick above best ask (or at best ask if fair price is far enough below).
4. Moves orders by cancelling and re-submitting when price changes.

Configuration per ticker: `clip` (order quantity), `threshold` (minimum edge to quote at the touch), `max_order_size`, `max_position`, `max_loss`.

### Liquidity Taker (`AlgoType::TAKER`)
Reacts to trade events. After each trade:

1. Computes **aggressive trade qty ratio** from the `FeatureEngine`:
   ```
   ratio = trade_qty / BBO_qty_on_passive_side
   ```
2. If `ratio >= threshold`, sends a market-crossing order in the direction of the aggressor.

---

## Risk Management

The `RiskManager` performs three pre-trade checks before every order:

| Check | Condition | Result |
|---|---|---|
| Order size | `qty > max_order_size` | `ORDER_TOO_LARGE` |
| Position | `|position + side * qty| > max_position` | `POSITION_TOO_LARGE` |
| Loss | `total_pnl < max_loss` | `LOSS_TOO_LARGE` |

`PositionKeeper` tracks position, realized PnL (VWAP-based), unrealized PnL (mid-price based), and volume per ticker. Updated on every fill.

---

## Market Data Recovery

The `MarketDataConsumer` handles packet loss on the UDP incremental stream:

1. Normal path: receives incremental updates in sequence, forwards directly to `TradeEngine`.
2. On gap detection: subscribes to the snapshot multicast stream, queues both snapshot and incremental messages.
3. Recovery: waits for a complete snapshot cycle (`SNAPSHOT_START` → orders → `SNAPSHOT_END`), then applies all queued incremental updates that follow the snapshot's last sequence number.
4. Resumes normal incremental processing.

---

## Building

### Prerequisites

- GCC ≥ 12 with C++20 support
- CMake ≥ 3.20
- Internet access for FetchContent (downloads Quill v4.5.0 automatically)
- Linux (uses epoll, `pthread_setaffinity_np`, `rdtsc`)

### Build

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
```

Or use the provided script:

```bash
./scripts/build.sh
```

---

## Running

### Exchange

```bash
./exchange_main
```

Starts three threads:
- **MatchingEngine** — processes orders
- **MarketDataPublisher** — multicast incremental stream on `233.252.14.3:20001`
- **SnapshotSynthesizer** — multicast snapshot stream on `233.252.14.1:20000`
- **OrderServer** — TCP listener on port `12345`

### Trading Client

```bash
./trading_main <CLIENT_ID> <ALGO_TYPE> [CLIP THRESH MAX_ORDER_SIZE MAX_POS MAX_LOSS] ...
```

One config block per ticker (up to 8 tickers). Examples:

```bash
# Random orders (testing)
./trading_main 0 RANDOM

# Market maker on 2 tickers
./trading_main 1 MAKER \
    10 0.5 100 500 -1000.0 \
    5  0.3 50  200 -500.0

# Liquidity taker on 1 ticker
./trading_main 2 TAKER \
    20 0.7 200 1000 -2000.0
```

### Run Everything

```bash
./scripts/run_exchange_and_clients.sh
```

---

## Configuration Reference

| Parameter | Type | Description |
|---|---|---|
| `ME_MAX_TICKERS` | `size_t` | Maximum instruments (default: 8) |
| `ME_MAX_NUM_CLIENTS` | `size_t` | Maximum connected clients (default: 256) |
| `ME_MAX_ORDER_IDS` | `size_t` | Market order ID space (default: 1M) |
| `ME_MAX_CLIENT_ORDER_IDS` | `size_t` | Per-client order ID space (default: 16K) |
| `ME_MAX_PRICE_LEVELS` | `size_t` | Price level hash map reservation (default: 256) |
| `ME_MAX_CLIENT_UPDATES` | `size_t` | LFQueue depth for client requests/responses (default: 256K) |
| `ME_MAX_MARKET_UPDATES` | `size_t` | LFQueue depth for market updates (default: 256K) |

---

## Latency Instrumentation

Every log file contains two types of latency measurements:

**RDTSC** — CPU cycle count for a specific code section:
```
14:32:01.123456789 RDTSC Exchange_MEOrderBook_add 312
```

**TTT** — Wall-clock nanosecond timestamps at pipeline stage boundaries, used to compute end-to-end order latency:
```
T1_OrderServer_TCP_read        → received from network
T2_OrderServer_LFQueue_write   → queued for matching engine
T3_MatchingEngine_LFQueue_read → dequeued by matching engine
T4_MatchingEngine_LFQueue_write → response queued for order server
T5t_OrderServer_LFQueue_read   → order server picks up response
T6t_OrderServer_TCP_write      → sent back over TCP
```

The Jupyter notebook in `notebooks/perf_analysis.ipynb` parses these logs and plots per-stage latency distributions.

---

## Dependencies

| Dependency | Version | How |
|---|---|---|
| [Quill](https://github.com/odygrd/quill) | v4.5.0 | CMake FetchContent (auto-downloaded) |
| pthreads | system | `-lpthread` |

No other external dependencies.

---

## License

MIT
