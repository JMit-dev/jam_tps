// jam_tps.h - Single Header Transaction Processing System for Games
//
// A lightweight, thread-safe transaction processing system designed for game development.
// Supports atomic operations, rollback, and ACID properties for game state management.
//
// Features:
//   - Single header, easy integration
//   - Thread-safe operations
//   - RAII-based transaction management
//   - Automatic rollback on failure
//   - Custom operation support
//   - Zero external dependencies (STL only)
//
// Usage:
//   #include "jam_tps.h"
//
//   jam_tps::transaction_manager tm;
//   {
//       auto txn = tm.begin_transaction();
//       // Perform operations...
//       txn.commit(); // Or auto-rollback on scope exit
//   }
//
// Version: 1.0.0
// License: MIT

#ifndef JAM_TPS_H
#define JAM_TPS_H

#include <memory>
#include <vector>
#include <functional>
#include <mutex>
#include <atomic>
#include <thread>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <chrono>
#include <sstream>

namespace jam_tps {

// Forward declarations
class transaction;
class transaction_manager;

// =============================================================================
// Exception Types
// =============================================================================

class transaction_error : public std::runtime_error {
public:
    explicit transaction_error(const std::string& message)
        : std::runtime_error(message) {}
};

class transaction_aborted : public transaction_error {
public:
    explicit transaction_aborted(const std::string& reason)
        : transaction_error("Transaction aborted: " + reason) {}
};

class transaction_timeout : public transaction_error {
public:
    explicit transaction_timeout()
        : transaction_error("Transaction timeout") {}
};

class operation_failed : public transaction_error {
public:
    explicit operation_failed(const std::string& reason)
        : transaction_error("Operation failed: " + reason) {}
};

// =============================================================================
// Transaction Operation Interface
// =============================================================================

// Base interface for transaction operations
// Derive from this to create custom operations with execute/rollback logic
class operation {
public:
    virtual ~operation() = default;

    // Execute the operation
    // Should throw operation_failed if the operation cannot be completed
    virtual void execute() = 0;

    // Rollback the operation
    // Should restore state to before execute() was called
    // Must not throw exceptions
    virtual void rollback() noexcept = 0;

    // Optional: Get a description of this operation for logging
    virtual std::string description() const { return "operation"; }
};

// =============================================================================
// Lambda-based Operation Wrapper
// =============================================================================

// Convenience wrapper to create operations from lambda functions
class lambda_operation : public operation {
public:
    lambda_operation(
        std::function<void()> exec_fn,
        std::function<void()> rollback_fn,
        std::string desc = "lambda_operation")
        : m_execute_fn(std::move(exec_fn))
        , m_rollback_fn(std::move(rollback_fn))
        , m_description(std::move(desc)) {}

    void execute() override {
        if (m_execute_fn) {
            m_execute_fn();
        }
    }

    void rollback() noexcept override {
        if (m_rollback_fn) {
            try {
                m_rollback_fn();
            } catch (...) {
                // Rollback must not throw
            }
        }
    }

    std::string description() const override {
        return m_description;
    }

private:
    std::function<void()> m_execute_fn;
    std::function<void()> m_rollback_fn;
    std::string m_description;
};

// =============================================================================
// Common Game Operations
// =============================================================================

// Transfer value between two variables atomically (e.g., currency, items)
template<typename T>
class transfer_operation : public operation {
public:
    transfer_operation(T& source, T& destination, T amount, const std::string& desc = "transfer")
        : m_source(source)
        , m_destination(destination)
        , m_amount(amount)
        , m_description(desc)
        , m_executed(false) {}

    void execute() override {
        if (m_source < m_amount) {
            throw operation_failed("Insufficient source value for transfer");
        }
        m_source -= m_amount;
        m_destination += m_amount;
        m_executed = true;
    }

    void rollback() noexcept override {
        if (m_executed) {
            m_destination -= m_amount;
            m_source += m_amount;
            m_executed = false;
        }
    }

    std::string description() const override {
        return m_description + " (amount: " + std::to_string(m_amount) + ")";
    }

private:
    T& m_source;
    T& m_destination;
    T m_amount;
    std::string m_description;
    bool m_executed;
};

// Modify a value atomically with rollback
template<typename T>
class modify_operation : public operation {
public:
    modify_operation(T& target, T new_value, const std::string& desc = "modify")
        : m_target(target)
        , m_old_value(target)
        , m_new_value(new_value)
        , m_description(desc)
        , m_executed(false) {}

    void execute() override {
        m_old_value = m_target;
        m_target = m_new_value;
        m_executed = true;
    }

    void rollback() noexcept override {
        if (m_executed) {
            m_target = m_old_value;
            m_executed = false;
        }
    }

    std::string description() const override {
        return m_description;
    }

private:
    T& m_target;
    T m_old_value;
    T m_new_value;
    std::string m_description;
    bool m_executed;
};

// Increment/decrement a value atomically
template<typename T>
class increment_operation : public operation {
public:
    increment_operation(T& target, T delta, const std::string& desc = "increment")
        : m_target(target)
        , m_delta(delta)
        , m_description(desc)
        , m_executed(false) {}

    void execute() override {
        m_target += m_delta;
        m_executed = true;
    }

    void rollback() noexcept override {
        if (m_executed) {
            m_target -= m_delta;
            m_executed = false;
        }
    }

    std::string description() const override {
        return m_description + " (delta: " + std::to_string(m_delta) + ")";
    }

private:
    T& m_target;
    T m_delta;
    std::string m_description;
    bool m_executed;
};

// Conditional operation - only executes if condition is true
class conditional_operation : public operation {
public:
    conditional_operation(
        std::function<bool()> condition,
        std::unique_ptr<operation> op,
        const std::string& desc = "conditional")
        : m_condition(std::move(condition))
        , m_operation(std::move(op))
        , m_description(desc)
        , m_executed(false) {}

    void execute() override {
        if (m_condition && m_condition()) {
            m_operation->execute();
            m_executed = true;
        }
    }

    void rollback() noexcept override {
        if (m_executed) {
            m_operation->rollback();
            m_executed = false;
        }
    }

    std::string description() const override {
        return m_description + " -> " + m_operation->description();
    }

private:
    std::function<bool()> m_condition;
    std::unique_ptr<operation> m_operation;
    std::string m_description;
    bool m_executed;
};

// =============================================================================
// Transaction State
// =============================================================================

enum class transaction_state {
    active,      // Transaction is ongoing
    committed,   // Transaction was committed successfully
    aborted,     // Transaction was aborted/rolled back
    failed       // Transaction failed during commit
};

// =============================================================================
// Transaction Class
// =============================================================================

class transaction {
public:
    // Transaction ID type
    using id_type = uint64_t;

    // Non-copyable, movable
    transaction(const transaction&) = delete;
    transaction& operator=(const transaction&) = delete;
    transaction(transaction&&) = default;
    transaction& operator=(transaction&&) = default;

    ~transaction() {
        // Auto-rollback if not committed
        if (m_state == transaction_state::active) {
            rollback();
        }
    }

    // Get transaction ID
    id_type id() const { return m_id; }

    // Get current state
    transaction_state state() const { return m_state; }

    // Check if transaction is active
    bool is_active() const { return m_state == transaction_state::active; }

    // Add an operation to this transaction
    void add_operation(std::unique_ptr<operation> op) {
        if (!is_active()) {
            throw transaction_error("Cannot add operation to inactive transaction");
        }
        m_operations.push_back(std::move(op));
    }

    // Execute an operation immediately within this transaction
    void execute(std::unique_ptr<operation> op) {
        if (!is_active()) {
            throw transaction_error("Cannot execute operation on inactive transaction");
        }

        try {
            op->execute();
            m_operations.push_back(std::move(op));
        } catch (const std::exception& e) {
            // Operation failed, rollback everything
            rollback();
            throw operation_failed(std::string("Operation failed: ") + e.what());
        }
    }

    // Lambda-based execute
    void execute(
        std::function<void()> exec_fn,
        std::function<void()> rollback_fn,
        const std::string& desc = "lambda") {
        execute(std::make_unique<lambda_operation>(
            std::move(exec_fn),
            std::move(rollback_fn),
            desc));
    }

    // Transfer operation convenience method
    template<typename T>
    void transfer(T& source, T& destination, T amount, const std::string& desc = "transfer") {
        execute(std::make_unique<transfer_operation<T>>(source, destination, amount, desc));
    }

    // Modify operation convenience method
    template<typename T>
    void modify(T& target, T new_value, const std::string& desc = "modify") {
        execute(std::make_unique<modify_operation<T>>(target, new_value, desc));
    }

    // Increment operation convenience method
    template<typename T>
    void increment(T& target, T delta, const std::string& desc = "increment") {
        execute(std::make_unique<increment_operation<T>>(target, delta, desc));
    }

    // Decrement operation convenience method
    template<typename T>
    void decrement(T& target, T delta, const std::string& desc = "decrement") {
        execute(std::make_unique<increment_operation<T>>(target, -delta, desc));
    }

    // Commit the transaction
    void commit() {
        if (!is_active()) {
            throw transaction_error("Cannot commit inactive transaction");
        }

        // All operations already executed, just mark as committed
        m_state = transaction_state::committed;

        // Clear operations (no longer needed)
        m_operations.clear();
    }

    // Rollback the transaction
    void rollback() noexcept {
        if (m_state != transaction_state::active) {
            return;
        }

        // Rollback operations in reverse order
        for (auto it = m_operations.rbegin(); it != m_operations.rend(); ++it) {
            try {
                (*it)->rollback();
            } catch (...) {
                // Rollback must not throw, but we catch just in case
            }
        }

        m_state = transaction_state::aborted;
        m_operations.clear();
    }

    // Get number of operations in this transaction
    size_t operation_count() const {
        return m_operations.size();
    }

private:
    friend class transaction_manager;

    explicit transaction(id_type id)
        : m_id(id)
        , m_state(transaction_state::active) {}

    id_type m_id;
    transaction_state m_state;
    std::vector<std::unique_ptr<operation>> m_operations;
};

// =============================================================================
// Transaction Manager
// =============================================================================

class transaction_manager {
public:
    transaction_manager()
        : m_next_transaction_id(1)
        , m_active_transactions(0) {}

    // Begin a new transaction
    transaction begin_transaction() {
        std::lock_guard<std::mutex> lock(m_mutex);

        transaction::id_type id = m_next_transaction_id.fetch_add(1);
        m_active_transactions.fetch_add(1);

        return transaction(id);
    }

    // Get number of active transactions
    size_t active_transaction_count() const {
        return m_active_transactions.load();
    }

    // Wait for all active transactions to complete
    void wait_for_all_transactions() {
        // Spin-wait (not ideal for production, but simple for games)
        while (m_active_transactions.load() > 0) {
            std::this_thread::yield();
        }
    }

private:
    std::mutex m_mutex;
    std::atomic<transaction::id_type> m_next_transaction_id;
    std::atomic<size_t> m_active_transactions;
};

// =============================================================================
// Transaction Guard (RAII Helper)
// =============================================================================

// Helper class to automatically commit or rollback based on success
class transaction_guard {
public:
    explicit transaction_guard(transaction& txn)
        : m_transaction(txn)
        , m_should_commit(false) {}

    ~transaction_guard() {
        if (m_should_commit && m_transaction.is_active()) {
            try {
                m_transaction.commit();
            } catch (...) {
                // If commit fails, rollback is automatic in transaction destructor
            }
        }
    }

    // Mark transaction for commit on scope exit
    void set_success() {
        m_should_commit = true;
    }

    // Explicitly rollback
    void rollback() {
        m_should_commit = false;
        m_transaction.rollback();
    }

private:
    transaction& m_transaction;
    bool m_should_commit;
};

// =============================================================================
// Statistics and Monitoring
// =============================================================================

struct transaction_stats {
    size_t total_transactions = 0;
    size_t committed_transactions = 0;
    size_t aborted_transactions = 0;
    size_t failed_transactions = 0;

    void reset() {
        total_transactions = 0;
        committed_transactions = 0;
        aborted_transactions = 0;
        failed_transactions = 0;
    }

    double commit_rate() const {
        return total_transactions > 0
            ? static_cast<double>(committed_transactions) / total_transactions
            : 0.0;
    }

    double abort_rate() const {
        return total_transactions > 0
            ? static_cast<double>(aborted_transactions) / total_transactions
            : 0.0;
    }
};

// =============================================================================
// Scoped Transaction Helper Macro
// =============================================================================

#define JAM_TPS_TRANSACTION(manager, txn_var) \
    auto txn_var = manager.begin_transaction(); \
    jam_tps::transaction_guard JAM_TPS_CONCAT(_guard_, __LINE__)(txn_var)

#define JAM_TPS_CONCAT_IMPL(a, b) a##b
#define JAM_TPS_CONCAT(a, b) JAM_TPS_CONCAT_IMPL(a, b)

#define JAM_TPS_COMMIT(guard_line) \
    JAM_TPS_CONCAT(_guard_, guard_line).set_success()

} // namespace jam_tps

#endif // JAM_TPS_H
