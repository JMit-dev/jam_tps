# JAM_TPS - Transaction Processing System for Games

A lightweight, single-header transaction processing system designed specifically for game development in C++. Provides ACID properties for game state management with zero external dependencies.

## Features

- **Single Header** - Just include `jam_tps.h` and you're ready to go
- **Zero Dependencies** - Only requires C++ standard library
- **Thread-Safe** - Built-in synchronization for concurrent operations
- **RAII-Based** - Automatic rollback on scope exit if not committed
- **Game-Focused** - Designed for common game scenarios like trading, crafting, saves, etc.
- **Lightweight** - Minimal overhead, suitable for performance-critical games
- **Easy to Use** - Simple, intuitive API

## Why Use JAM_TPS?

Game development often requires atomic operations where multiple state changes must succeed or fail together. Without transactions, you risk:

- **Item Duplication Exploits** - Items appearing in both inventories during trades
- **Corrupted Save Files** - Game crashes mid-save leaving partial data
- **Inconsistent State** - Gold deducted but item not received in crafting
- **Unfair Gameplay** - Abilities firing without consuming resources
- **Rating Bugs** - Some players' MMR updating but not others after a match

JAM_TPS solves these problems by ensuring all operations in a transaction complete successfully or rollback entirely.

## Quick Start

### Installation

Simply copy `jam_tps.h` to your project and include it:

```cpp
#include "jam_tps.h"
```

### Basic Usage

```cpp
#include "jam_tps.h"

int main() {
    jam_tps::transaction_manager tm;

    int player_gold = 100;
    int player_items = 0;

    // Begin a transaction
    auto txn = tm.begin_transaction();

    // Perform operations
    txn.decrement(player_gold, 50, "buy_item");
    txn.increment(player_items, 1, "add_item");

    // Commit changes (or let it auto-rollback on scope exit)
    txn.commit();

    return 0;
}
```

## Use Cases

### 1. Item Trading (MMO/Online Games)

```cpp
void trade_items(player& p1, player& p2) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    // Transfer sword from player1 to player2
    txn.execute(
        [&]() {
            if (p1.inventory["sword"] < 1) {
                throw jam_tps::operation_failed("Not enough swords");
            }
            p1.inventory["sword"]--;
            p2.inventory["sword"]++;
        },
        [&]() {
            p2.inventory["sword"]--;
            p1.inventory["sword"]++;
        },
        "trade_sword");

    // Transfer gold from player2 to player1
    txn.transfer(p2.gold, p1.gold, 50, "payment");

    txn.commit(); // All or nothing!
}
```

### 2. Boss Loot Drops

```cpp
void defeat_boss(boss& b, player& p) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    // Mark boss defeated
    txn.modify(b.is_defeated, true, "mark_defeated");

    // Award loot
    for (const auto& item : b.loot_table) {
        txn.execute(
            [&, item]() { p.inventory[item]++; },
            [&, item]() { p.inventory[item]--; },
            "award_" + item);
    }

    // Award experience and gold
    txn.increment(p.experience, 1000, "boss_xp");
    txn.increment(p.gold, 500, "boss_gold");

    txn.commit();
}
```

### 3. Crafting System

```cpp
void craft_sword(player& p) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    // Deduct materials
    txn.execute(
        [&]() {
            if (p.inventory["iron"] < 3) {
                throw jam_tps::operation_failed("Not enough iron");
            }
            p.inventory["iron"] -= 3;
        },
        [&]() {
            p.inventory["iron"] += 3;
        },
        "use_iron");

    // Deduct gold
    txn.decrement(p.gold, 50, "crafting_cost");

    // Add crafted item
    txn.increment(p.inventory["sword"], 1, "craft_sword");

    txn.commit();
}
```

### 4. Quest Completion

```cpp
void complete_quest(player& p, const quest& q) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    // Mark quest complete
    txn.execute(
        [&]() { p.quest_flags[q.name] = true; },
        [&]() { p.quest_flags.erase(q.name); },
        "mark_complete");

    // Award rewards
    txn.increment(p.gold, q.gold_reward, "quest_gold");
    txn.increment(p.experience, q.xp_reward, "quest_xp");

    // Award items
    for (const auto& [item, qty] : q.item_rewards) {
        txn.increment(p.inventory[item], qty, "award_" + item);
    }

    // Check level up
    if (p.experience >= p.level * 1000) {
        txn.increment(p.level, 1, "level_up");
    }

    txn.commit();
}
```

### 5. Save System

```cpp
void save_game(const player& current, save_data& save) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    // Save all data atomically
    txn.modify(save.name, current.name, "save_name");
    txn.modify(save.gold, current.gold, "save_gold");
    txn.modify(save.level, current.level, "save_level");

    txn.execute(
        [&]() { save.inventory = current.inventory; },
        [&]() { save.inventory.clear(); },
        "save_inventory");

    // Mark save as valid only if everything succeeded
    txn.modify(save.is_valid, true, "validate_save");

    txn.commit();
    // If any operation fails, save file remains in previous state
}
```

### 6. Matchmaking MMR Updates

```cpp
void update_match_ratings(std::vector<player>& winners,
                          std::vector<player>& losers) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    // Update all winners
    for (auto& p : winners) {
        txn.increment(p.mmr, 25, "mmr_gain_" + p.name);
    }

    // Update all losers
    for (auto& p : losers) {
        txn.decrement(p.mmr, 20, "mmr_loss_" + p.name);
    }

    txn.commit();
    // All ratings update together or none at all
}
```

### 7. Ability Usage with Resources

```cpp
void cast_fireball(character& caster, character& target) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    // Check and consume mana
    txn.execute(
        [&]() {
            if (caster.mana < 30) {
                throw jam_tps::operation_failed("Not enough mana");
            }
            caster.mana -= 30;
        },
        [&]() {
            caster.mana += 30;
        },
        "consume_mana");

    // Apply damage
    txn.decrement(target.health, 40, "fireball_damage");

    // Set cooldown
    txn.modify(caster.cooldowns[0], 5.0f, "fireball_cooldown");

    txn.commit();
    // If any check fails, no resources are consumed
}
```

## API Reference

### Core Classes

#### `transaction_manager`

Manages transaction lifecycle and ID generation.

```cpp
jam_tps::transaction_manager tm;
auto txn = tm.begin_transaction();
```

**Methods:**
- `transaction begin_transaction()` - Start a new transaction
- `size_t active_transaction_count() const` - Get number of active transactions
- `void wait_for_all_transactions()` - Block until all transactions complete

#### `transaction`

Represents an active transaction. RAII-based - automatically rolls back if not committed.

**Methods:**
- `void commit()` - Commit all operations
- `void rollback()` - Rollback all operations (noexcept)
- `bool is_active() const` - Check if transaction is still active
- `transaction_state state() const` - Get current state
- `size_t operation_count() const` - Get number of operations

**Convenience Methods:**
```cpp
// Transfer value between two variables
txn.transfer(source, dest, amount, "description");

// Modify a variable
txn.modify(target, new_value, "description");

// Increment/decrement
txn.increment(target, delta, "description");
txn.decrement(target, delta, "description");

// Custom operation with lambda
txn.execute(
    []() { /* do operation */ },
    []() { /* undo operation */ },
    "description");
```

### Operation Types

#### `transfer_operation<T>`

Transfer value between two variables atomically.

```cpp
auto op = std::make_unique<jam_tps::transfer_operation<int>>(
    source, destination, amount, "transfer_gold");
txn.add_operation(std::move(op));
```

#### `modify_operation<T>`

Set a variable to a new value with rollback to old value.

```cpp
auto op = std::make_unique<jam_tps::modify_operation<int>>(
    target, new_value, "set_health");
txn.add_operation(std::move(op));
```

#### `increment_operation<T>`

Increment or decrement a value atomically.

```cpp
auto op = std::make_unique<jam_tps::increment_operation<int>>(
    target, delta, "add_xp");
txn.add_operation(std::move(op));
```

#### `lambda_operation`

Create custom operations using lambdas.

```cpp
auto op = std::make_unique<jam_tps::lambda_operation>(
    []() { /* execute */ },
    []() { /* rollback */ },
    "custom_op");
txn.add_operation(std::move(op));
```

### Custom Operations

Create your own operation types by inheriting from `jam_tps::operation`:

```cpp
class custom_operation : public jam_tps::operation {
public:
    void execute() override {
        // Perform operation
        // Throw jam_tps::operation_failed on error
    }

    void rollback() noexcept override {
        // Undo operation
        // Must not throw
    }

    std::string description() const override {
        return "custom_operation";
    }
};
```

### Exception Types

- `transaction_error` - Base exception for all transaction errors
- `transaction_aborted` - Transaction was aborted
- `transaction_timeout` - Transaction timed out
- `operation_failed` - An operation within the transaction failed

### Transaction States

```cpp
enum class transaction_state {
    active,      // Transaction is ongoing
    committed,   // Successfully committed
    aborted,     // Rolled back
    failed       // Failed during commit
};
```

## Building Examples and Tests

### Using CMake (recommended)

```bash
mkdir build
cd build
cmake ..
make
```

Run examples:
```bash
./jam_tps_examples
```

Run tests:
```bash
./jam_tps_tests
```

### Manual Compilation

```bash
# Compile examples
g++ -std=c++17 -o examples examples.cpp

# Compile tests
g++ -std=c++17 -o tests tests.cpp

# Run
./examples
./tests
```

## Best Practices

### 1. Always Commit or Use RAII

```cpp
// Good - explicit commit
auto txn = tm.begin_transaction();
txn.increment(value, 1, "increment");
txn.commit();

// Good - RAII with guard
auto txn = tm.begin_transaction();
jam_tps::transaction_guard guard(txn);
txn.increment(value, 1, "increment");
guard.set_success(); // Commits on scope exit

// Bad - forgetting to commit (will rollback)
auto txn = tm.begin_transaction();
txn.increment(value, 1, "increment");
// Oops, forgot to commit!
```

### 2. Handle Exceptions

```cpp
try {
    auto txn = tm.begin_transaction();
    txn.transfer(source, dest, amount, "transfer");
    txn.commit();
} catch (const jam_tps::operation_failed& e) {
    // Handle error - transaction already rolled back
    std::cerr << "Transaction failed: " << e.what() << "\n";
}
```

### 3. Use Descriptive Names

```cpp
// Good
txn.transfer(player_gold, shop_gold, 50, "buy_health_potion");

// Bad
txn.transfer(a, b, 50, "op");
```

### 4. Keep Transactions Short

```cpp
// Good - one logical operation
{
    auto txn = tm.begin_transaction();
    txn.transfer(p1.gold, p2.gold, amount, "trade");
    txn.commit();
}

// Bad - mixing unrelated operations
{
    auto txn = tm.begin_transaction();
    txn.transfer(p1.gold, p2.gold, amount, "trade");
    txn.increment(p1.xp, 100, "quest_complete");
    txn.modify(boss.health, 0, "boss_defeated");
    txn.commit();
}
```

### 5. Rollback Operations Must Not Throw

When creating custom operations, ensure `rollback()` never throws:

```cpp
void rollback() noexcept override {
    try {
        // Undo operation
    } catch (...) {
        // Log or handle silently - must not propagate
    }
}
```

## Thread Safety

The transaction manager is thread-safe for creating new transactions. Individual transactions are NOT thread-safe and should only be used from a single thread. If you need concurrent access to shared state, protect it with appropriate synchronization primitives.

```cpp
// Safe - each thread has its own transaction
std::thread t1([&]() {
    auto txn = tm.begin_transaction();
    // ... operations
    txn.commit();
});

std::thread t2([&]() {
    auto txn = tm.begin_transaction();
    // ... operations
    txn.commit();
});
```

## Performance Considerations

- Operations are executed immediately, not batched
- Rollback is O(n) where n is number of operations
- No dynamic memory allocation during execution (operations stored in vector)
- Minimal overhead - suitable for real-time games

## Limitations

- No nested transactions (may be added in future versions)
- No distributed transactions
- No persistence (in-memory only)
- Rollback assumes operations are reversible

## License

MIT License - See LICENSE file for details

## Contributing

Contributions welcome! Please ensure:
- Follow the existing code style
- Add tests for new features
- Update documentation
- Ensure all tests pass

## Support

For issues, questions, or suggestions, please open an issue on GitHub.

## Changelog

### Version 1.0.0
- Initial release
- Core transaction functionality
- Common game operations (transfer, modify, increment)
- Lambda-based operations
- RAII-based transaction management
- Thread-safe transaction manager
- Comprehensive examples and tests

## Acknowledgments

Designed for game developers who need reliable state management without the complexity of full database systems.
