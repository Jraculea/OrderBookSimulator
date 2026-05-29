# <p align="center">Order Book Simulator</p>

*<p align="center">A multithreaded C++20 limit order book engine with price-time priority in-memory matching, multiple order types, and an interactive terminal UI.</p>*

## Table of Contents

- [Features](#features)
- [Architecture](#architecture)
- [Build](#build)
- [Usage](#usage)
- [Configuration](#configuration)
- [Design Notes](#design-notes)
- [License](#license)

## Features

- **Core order book operations**: add, modify, cancel, and match orders with price-time priority
- **Order types**:
  - **Market** — executes against the best available price
  - **GTC** (Good Till Cancel) — rests on the book until filled or cancelled
  - **GFD** (Good For Day) — automatically cancelled at simulated market close if not filled
  - **FOK** (Fill Or Kill) — fills only if the specified quantity is available in full
  - **FAK** (Fill And Kill) — fills what is available of a specified quantity; the rest is cancelled
- **Live simulation**: background threads seed and modify random orders while you interact with the book
- **Event feed**: recent actions are temporarily logged in the terminal; matched trades include bid/ask IDs, prices, and quantities

## Architecture

```
src/
├── main.cpp              # Interactive simulator, UI, and random market activity
├── OrderBook.cpp         # Matching engine and order lifecycle
├── EventManager.cpp      # Thread-safe recent-event buffer for the UI
└── Headers/
    ├── OrderBook.hpp
    ├── Order.hpp
    ├── OrderModify.hpp
    ├── Trade.hpp
    ├── DisplayFormat.hpp # Price formatting and trade summaries for events
    ├── TerminalUtils.hpp # Cross-platform terminal clearing
    ├── EventManager.hpp
    ├── Enums/            # Side, OrderType
    ├── Namespaces/       # Book and simulator constants
    └── Structs/          # TradeInfo, LevelInfo, OperationTimer
```

### Matching Model

- Bids (buy orders) are stored in descending price order, asks (sell orders) in ascending price order
- Orders at the same price level are sorted by FIFO logic (allowing price-time priority)
- Trades occur when the best bid price is greater than or equal to the best ask price
- Level metadata (count and aggregate quantity) is maintained incrementally for fast depth queries

### Concurrency

| Component | Synchronization |
|-----------|-----------------|
| `OrderBook` | `shared_mutex` — shared lock for reads, exclusive lock for writes |
| `EventManager` | `mutex` around the recent-events deque |
| User order registry | `shared_mutex` in `main.cpp` |
| Terminal output | `ioMutex` to avoid interleaved writes |

A background `jthread` prunes GFD orders after a configurable simulated trading day (default: 30 seconds).

## Build

### Requirements

- C++20 compiler (GCC 11+, Clang 14+, or MSVC 19.29+)
- CMake 3.16+ (optional)
- POSIX threads (`-pthread` on GCC/Clang)

### CMake (recommended)

```bash
cmake -S . -B build
cmake --build build
```

The executable is written to `build/OrderBookSimulator` (or `build/OrderBookSimulator.exe` on Windows).

### Direct Compilation

From the `src/` directory:

```bash
g++ -std=c++20 -pthread -Wall -Wextra -I. main.cpp OrderBook.cpp EventManager.cpp -o OrderBookSimulator
```

```powershell
cd src
C:\msys64\ucrt64\bin\g++.exe -std=c++20 -pthread -Wall -Wextra -I. main.cpp OrderBook.cpp EventManager.cpp -o OrderBookSimulator.exe
```

## Usage

Run the simulator from a terminal that supports ANSI colors (Windows Terminal recommended):

```bash
.build/OrderBookSimulator
```

### Commands

| Key | Action |
|-----|--------|
| `A` | Add an order |
| `M` | Modify one of your orders |
| `C` | Cancel one of your orders |
| `Q` / `Ctrl+C` | Quit/shutdown |

The display refreshes every second with the top-of-book, order count, most recent event, and the market-close countdown. User orders are tracked separately from randomly generated market activity — you can only modify or cancel orders you placed.

When an order matches, the event line includes per-trade details (bid/ask order IDs, prices, and fill quantities) via `FormatTradesSummary()`.

### Price format

Prices are entered in dollars and cents (e.g. `100.25` → $100.25). Internally, prices are stored as integer cents.

## Configuration

Constants can be modified if desired (`src/Headers/Namespaces/`):

| Constant | Location | Default | Purpose |
|----------|----------|---------|---------|
| `DailyMarketDuration` | `OrderBookConstants` | 30 | Seconds until GFD orders expire |
| `DisplayDepth` | `SimulatorConstants` | 10 | Price levels shown per side |
| `MinPrice` / `MaxPrice` | `SimulatorConstants` | 9500 / 10500 | Random order price range (cents) |
| `SeedOrderCount` | `SimulatorConstants` | 40 | Initial orders added at startup |

## Design Notes

- **Modify** is implemented as cancel-then-re-add while preserving the original order type. Validation runs before cancellation so a rejected modification does not destroy the existing order.
- **Market orders** are converted to a limit price at the best opposing quote for matching, then any unfilled remainder is removed rather than left on the book.
- **FAK / FOK** are validated before insertion; partial FAK fills are cancelled after matching completes.
- **Terminal clearing** uses `cls` on Windows and `clear` on Unix, with an ANSI escape fallback if the shell command fails.

## License

This project is licensed under the [MIT License](LICENSE).
