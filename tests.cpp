// tests.cpp - Unit tests for jam_tps
//
// Simple test framework to verify transaction processing system functionality.
// No external dependencies required.

#include "jam_tps.h"
#include <iostream>
#include <string>
#include <cassert>
#include <sstream>

// =============================================================================
// Simple Test Framework
// =============================================================================

static int g_tests_run = 0;
static int g_tests_passed = 0;
static int g_tests_failed = 0;

#define TEST(name) \
    void test_##name(); \
    namespace { \
        struct test_##name##_runner { \
            test_##name##_runner() { \
                g_tests_run++; \
                std::cout << "Running: " << #name << "... "; \
                try { \
                    test_##name(); \
                    std::cout << "PASSED\n"; \
                    g_tests_passed++; \
                } catch (const std::exception& e) { \
                    std::cout << "FAILED: " << e.what() << "\n"; \
                    g_tests_failed++; \
                } catch (...) { \
                    std::cout << "FAILED: unknown exception\n"; \
                    g_tests_failed++; \
                } \
            } \
        }; \
        static test_##name##_runner test_##name##_instance; \
    } \
    void test_##name()

#define ASSERT(condition) \
    do { \
        if (!(condition)) { \
            throw std::runtime_error("Assertion failed: " #condition); \
        } \
    } while (false)

#define ASSERT_EQ(a, b) \
    do { \
        if ((a) != (b)) { \
            throw std::runtime_error("Assertion failed: " #a " == " #b); \
        } \
    } while (false)

#define ASSERT_THROW(expr, exception_type) \
    do { \
        bool caught = false; \
        try { \
            expr; \
        } catch (const exception_type&) { \
            caught = true; \
        } catch (...) { \
        } \
        if (!caught) { \
            throw std::runtime_error("Expected exception not thrown"); \
        } \
    } while (false)

// =============================================================================
// Basic Transaction Tests
// =============================================================================

TEST(basic_transaction_creation) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    ASSERT(txn.is_active());
    ASSERT_EQ(txn.state(), jam_tps::transaction_state::active);
    ASSERT_EQ(txn.operation_count(), 0);
}

TEST(transaction_commit) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int value = 10;
    txn.increment(value, 5, "increment");
    ASSERT_EQ(value, 15);

    txn.commit();
    ASSERT_EQ(txn.state(), jam_tps::transaction_state::committed);
    ASSERT_EQ(value, 15);
}

TEST(transaction_rollback_on_scope_exit) {
    jam_tps::transaction_manager tm;
    int value = 10;

    {
        auto txn = tm.begin_transaction();
        txn.increment(value, 5, "increment");
        ASSERT_EQ(value, 15);
        // Don't commit - should auto-rollback
    }

    ASSERT_EQ(value, 10); // Rolled back
}

TEST(transaction_manual_rollback) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int value = 10;
    txn.increment(value, 5, "increment");
    ASSERT_EQ(value, 15);

    txn.rollback();
    ASSERT_EQ(txn.state(), jam_tps::transaction_state::aborted);
    ASSERT_EQ(value, 10);
}

TEST(transaction_cannot_commit_twice) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int value = 10;
    txn.increment(value, 5, "increment");
    txn.commit();

    ASSERT_THROW(txn.commit(), jam_tps::transaction_error);
}

TEST(transaction_cannot_add_operation_after_commit) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int value = 10;
    txn.increment(value, 5, "increment");
    txn.commit();

    ASSERT_THROW(txn.increment(value, 5, "increment2"), jam_tps::transaction_error);
}

// =============================================================================
// Transfer Operation Tests
// =============================================================================

TEST(transfer_basic) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int source = 100;
    int dest = 50;

    txn.transfer(source, dest, 30, "transfer");
    ASSERT_EQ(source, 70);
    ASSERT_EQ(dest, 80);

    txn.commit();
}

TEST(transfer_insufficient_funds) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int source = 20;
    int dest = 50;

    ASSERT_THROW(txn.transfer(source, dest, 30, "transfer"), jam_tps::operation_failed);
    ASSERT_EQ(source, 20); // Should be rolled back
    ASSERT_EQ(dest, 50);
}

TEST(transfer_rollback) {
    jam_tps::transaction_manager tm;
    int source = 100;
    int dest = 50;

    {
        auto txn = tm.begin_transaction();
        txn.transfer(source, dest, 30, "transfer");
        ASSERT_EQ(source, 70);
        ASSERT_EQ(dest, 80);
        // Auto-rollback
    }

    ASSERT_EQ(source, 100);
    ASSERT_EQ(dest, 50);
}

// =============================================================================
// Modify Operation Tests
// =============================================================================

TEST(modify_basic) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int value = 10;
    txn.modify(value, 25, "modify");
    ASSERT_EQ(value, 25);

    txn.commit();
    ASSERT_EQ(value, 25);
}

TEST(modify_rollback) {
    jam_tps::transaction_manager tm;
    int value = 10;

    {
        auto txn = tm.begin_transaction();
        txn.modify(value, 25, "modify");
        ASSERT_EQ(value, 25);
    }

    ASSERT_EQ(value, 10);
}

// =============================================================================
// Increment/Decrement Operation Tests
// =============================================================================

TEST(increment_basic) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int value = 10;
    txn.increment(value, 5, "increment");
    ASSERT_EQ(value, 15);

    txn.commit();
    ASSERT_EQ(value, 15);
}

TEST(decrement_basic) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int value = 10;
    txn.decrement(value, 3, "decrement");
    ASSERT_EQ(value, 7);

    txn.commit();
    ASSERT_EQ(value, 7);
}

TEST(increment_rollback) {
    jam_tps::transaction_manager tm;
    int value = 10;

    {
        auto txn = tm.begin_transaction();
        txn.increment(value, 5, "increment");
        ASSERT_EQ(value, 15);
    }

    ASSERT_EQ(value, 10);
}

// =============================================================================
// Multiple Operations Tests
// =============================================================================

TEST(multiple_operations_commit) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int a = 100;
    int b = 50;
    int c = 0;

    txn.increment(a, 10, "inc_a");
    txn.decrement(b, 5, "dec_b");
    txn.modify(c, 25, "mod_c");

    ASSERT_EQ(a, 110);
    ASSERT_EQ(b, 45);
    ASSERT_EQ(c, 25);

    txn.commit();

    ASSERT_EQ(a, 110);
    ASSERT_EQ(b, 45);
    ASSERT_EQ(c, 25);
}

TEST(multiple_operations_rollback) {
    jam_tps::transaction_manager tm;
    int a = 100;
    int b = 50;
    int c = 0;

    {
        auto txn = tm.begin_transaction();
        txn.increment(a, 10, "inc_a");
        txn.decrement(b, 5, "dec_b");
        txn.modify(c, 25, "mod_c");

        ASSERT_EQ(a, 110);
        ASSERT_EQ(b, 45);
        ASSERT_EQ(c, 25);
    }

    ASSERT_EQ(a, 100);
    ASSERT_EQ(b, 50);
    ASSERT_EQ(c, 0);
}

TEST(multiple_operations_rollback_on_failure) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int a = 100;
    int b = 50;
    int c = 10;

    try {
        txn.increment(a, 10, "inc_a");
        txn.decrement(b, 5, "dec_b");
        txn.transfer(c, b, 20, "transfer_fail"); // This will fail
        ASSERT(false); // Should not reach here
    } catch (const jam_tps::operation_failed&) {
        // Expected
    }

    // All operations should be rolled back
    ASSERT_EQ(a, 100);
    ASSERT_EQ(b, 50);
    ASSERT_EQ(c, 10);
}

// =============================================================================
// Lambda Operation Tests
// =============================================================================

TEST(lambda_operation_basic) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int value = 10;
    int old_value = value;

    txn.execute(
        [&]() { value = 20; },
        [&]() { value = old_value; },
        "lambda");

    ASSERT_EQ(value, 20);
    txn.commit();
    ASSERT_EQ(value, 20);
}

TEST(lambda_operation_rollback) {
    jam_tps::transaction_manager tm;
    int value = 10;
    int old_value = value;

    {
        auto txn = tm.begin_transaction();
        txn.execute(
            [&]() { value = 20; },
            [&]() { value = old_value; },
            "lambda");
        ASSERT_EQ(value, 20);
    }

    ASSERT_EQ(value, 10);
}

TEST(lambda_operation_with_exception) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int value = 10;

    ASSERT_THROW(
        txn.execute(
            [&]() { throw jam_tps::operation_failed("test error"); },
            [&]() { value = 10; },
            "lambda"),
        jam_tps::operation_failed);

    ASSERT_EQ(value, 10);
}

// =============================================================================
// Complex Scenario Tests
// =============================================================================

TEST(complex_game_scenario_crafting) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    // Player has 100 gold, 5 iron, 3 wood
    int gold = 100;
    int iron = 5;
    int wood = 3;
    int sword = 0;

    // Craft sword: costs 3 iron, 1 wood, 10 gold
    txn.decrement(iron, 3, "use_iron");
    txn.decrement(wood, 1, "use_wood");
    txn.decrement(gold, 10, "pay_gold");
    txn.increment(sword, 1, "craft_sword");

    ASSERT_EQ(iron, 2);
    ASSERT_EQ(wood, 2);
    ASSERT_EQ(gold, 90);
    ASSERT_EQ(sword, 1);

    txn.commit();
}

TEST(complex_game_scenario_crafting_failure) {
    jam_tps::transaction_manager tm;

    // Player has 100 gold, 2 iron, 3 wood (not enough iron!)
    int gold = 100;
    int iron = 2;
    int wood = 3;
    int sword = 0;

    try {
        auto txn = tm.begin_transaction();
        // Properly check iron before using it
        txn.execute(
            [&]() {
                if (iron < 3) {
                    throw jam_tps::operation_failed("Not enough iron");
                }
                iron -= 3;
            },
            [&]() {
                iron += 3;
            },
            "use_iron");
        txn.decrement(wood, 1, "use_wood");
        txn.decrement(gold, 10, "pay_gold");
        txn.increment(sword, 1, "craft_sword");
        txn.commit();
        ASSERT(false); // Should not reach
    } catch (const std::exception&) {
        // Expected - operation failed
    }

    // Everything should be rolled back
    ASSERT_EQ(iron, 2);
    ASSERT_EQ(wood, 3);
    ASSERT_EQ(gold, 100);
    ASSERT_EQ(sword, 0);
}

TEST(complex_game_scenario_player_trade) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    // Player 1: 100 gold, 3 swords
    // Player 2: 50 gold, 5 potions
    // Trade: 1 sword for 20 gold

    int p1_gold = 100;
    int p1_swords = 3;
    int p2_gold = 50;
    int p2_swords = 0;

    txn.transfer(p1_swords, p2_swords, 1, "transfer_sword");
    txn.transfer(p2_gold, p1_gold, 20, "transfer_gold");

    ASSERT_EQ(p1_gold, 120);
    ASSERT_EQ(p1_swords, 2);
    ASSERT_EQ(p2_gold, 30);
    ASSERT_EQ(p2_swords, 1);

    txn.commit();
}

TEST(complex_game_scenario_quest_completion) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int gold = 50;
    int xp = 100;
    int level = 1;
    bool quest_complete = false;
    bool new_quest_unlocked = false;

    // Complete quest: +100 gold, +250 xp, level up, unlock new quest
    txn.increment(gold, 100, "quest_gold");
    txn.increment(xp, 250, "quest_xp");
    txn.increment(level, 1, "level_up");
    txn.modify(quest_complete, true, "mark_complete");
    txn.modify(new_quest_unlocked, true, "unlock_quest");

    ASSERT_EQ(gold, 150);
    ASSERT_EQ(xp, 350);
    ASSERT_EQ(level, 2);
    ASSERT(quest_complete);
    ASSERT(new_quest_unlocked);

    txn.commit();
}

// =============================================================================
// Edge Cases
// =============================================================================

TEST(empty_transaction_commit) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();
    txn.commit();
    ASSERT_EQ(txn.state(), jam_tps::transaction_state::committed);
}

TEST(empty_transaction_rollback) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();
    txn.rollback();
    ASSERT_EQ(txn.state(), jam_tps::transaction_state::aborted);
}

TEST(transaction_with_zero_transfer) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int source = 100;
    int dest = 50;

    txn.transfer(source, dest, 0, "zero_transfer");
    ASSERT_EQ(source, 100);
    ASSERT_EQ(dest, 50);

    txn.commit();
}

TEST(transaction_with_negative_increment) {
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    int value = 10;
    txn.increment(value, -5, "negative_increment");
    ASSERT_EQ(value, 5);

    txn.commit();
}

// =============================================================================
// Transaction Manager Tests
// =============================================================================

TEST(transaction_manager_multiple_transactions) {
    jam_tps::transaction_manager tm;

    auto txn1 = tm.begin_transaction();
    auto txn2 = tm.begin_transaction();

    ASSERT(txn1.id() != txn2.id());
    ASSERT(txn1.is_active());
    ASSERT(txn2.is_active());
}

TEST(transaction_manager_unique_ids) {
    jam_tps::transaction_manager tm;

    auto txn1 = tm.begin_transaction();
    auto id1 = txn1.id();
    txn1.commit();

    auto txn2 = tm.begin_transaction();
    auto id2 = txn2.id();

    ASSERT(id1 != id2);
}

// =============================================================================
// Test Runner
// =============================================================================

int main() {
    std::cout << "==============================================\n";
    std::cout << "JAM_TPS Unit Tests\n";
    std::cout << "==============================================\n\n";

    std::cout << "\n==============================================\n";
    std::cout << "Test Results:\n";
    std::cout << "  Total:  " << g_tests_run << "\n";
    std::cout << "  Passed: " << g_tests_passed << "\n";
    std::cout << "  Failed: " << g_tests_failed << "\n";

    if (g_tests_failed == 0) {
        std::cout << "\nAll tests passed! ✓\n";
        std::cout << "==============================================\n";
        return 0;
    } else {
        std::cout << "\nSome tests failed! ✗\n";
        std::cout << "==============================================\n";
        return 1;
    }
}
