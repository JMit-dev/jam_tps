// examples.cpp - Comprehensive examples of jam_tps for game development
//
// This file demonstrates practical uses of the transaction processing system
// in various game scenarios including MMO trading, loot drops, crafting,
// save systems, and competitive matchmaking.

#include "jam_tps.h"
#include <iostream>
#include <vector>
#include <string>
#include <map>

// =============================================================================
// Example Game Data Structures
// =============================================================================

struct player {
    std::string name;
    int gold = 0;
    int experience = 0;
    int level = 1;
    int mmr = 1000; // Matchmaking rating
    std::map<std::string, int> inventory; // item_name -> quantity
    std::map<std::string, bool> quest_flags; // quest_name -> completed

    void print() const {
        std::cout << "Player: " << name << "\n";
        std::cout << "  Gold: " << gold << "\n";
        std::cout << "  Level: " << level << " (XP: " << experience << ")\n";
        std::cout << "  MMR: " << mmr << "\n";
        std::cout << "  Inventory: ";
        if (inventory.empty()) {
            std::cout << "(empty)";
        } else {
            for (const auto& [item, qty] : inventory) {
                std::cout << item << "(" << qty << ") ";
            }
        }
        std::cout << "\n";
    }
};

struct boss {
    std::string name;
    int health = 1000;
    bool is_defeated = false;
    std::vector<std::string> loot_table;

    void print() const {
        std::cout << "Boss: " << name << "\n";
        std::cout << "  Health: " << health << "\n";
        std::cout << "  Defeated: " << (is_defeated ? "Yes" : "No") << "\n";
    }
};

struct quest {
    std::string name;
    std::string description;
    int gold_reward = 0;
    int xp_reward = 0;
    std::map<std::string, int> item_rewards;
};

// =============================================================================
// Example 1: Item Trading Between Players
// =============================================================================

void example_item_trading() {
    std::cout << "\n=== Example 1: Item Trading ===\n";

    player player1{"Alice", 100, 0, 1, 1000, {{"sword", 2}, {"potion", 5}}, {}};
    player player2{"Bob", 50, 0, 1, 1000, {{"shield", 1}, {"potion", 3}}, {}};

    std::cout << "\nBefore trade:\n";
    player1.print();
    player2.print();

    // Alice wants to trade: 1 sword + 20 gold for Bob's shield
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    try {
        // Transfer sword from Alice to Bob
        txn.execute(
            [&]() {
                if (player1.inventory["sword"] < 1) {
                    throw jam_tps::operation_failed("Alice doesn't have enough swords");
                }
                player1.inventory["sword"]--;
                player2.inventory["sword"]++;
            },
            [&]() {
                player2.inventory["sword"]--;
                player1.inventory["sword"]++;
            },
            "transfer_sword");

        // Transfer gold from Alice to Bob
        txn.transfer(player1.gold, player2.gold, 20, "transfer_gold");

        // Transfer shield from Bob to Alice
        txn.execute(
            [&]() {
                if (player2.inventory["shield"] < 1) {
                    throw jam_tps::operation_failed("Bob doesn't have a shield");
                }
                player2.inventory["shield"]--;
                player1.inventory["shield"]++;
            },
            [&]() {
                player1.inventory["shield"]--;
                player2.inventory["shield"]++;
            },
            "transfer_shield");

        txn.commit();
        std::cout << "\nTrade successful!\n";
    } catch (const std::exception& e) {
        std::cout << "\nTrade failed: " << e.what() << "\n";
    }

    std::cout << "\nAfter trade:\n";
    player1.print();
    player2.print();
}

// =============================================================================
// Example 2: Boss Loot Drop System
// =============================================================================

void example_loot_drops() {
    std::cout << "\n=== Example 2: Boss Loot Drops ===\n";

    boss dragon{"Ancient Dragon", 100, false, {"dragon_scale", "legendary_sword", "gold_pile"}};
    player player1{"Hero", 50, 1000, 10, 1200, {}, {}};

    std::cout << "\nBefore boss defeat:\n";
    dragon.print();
    player1.print();

    // Player defeats boss - atomically update boss state, generate loot, and credit player
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    try {
        // Deal final damage to boss
        txn.modify(dragon.health, 0, "deal_final_damage");

        // Mark boss as defeated
        txn.modify(dragon.is_defeated, true, "mark_defeated");

        // Award loot to player
        for (const auto& item : dragon.loot_table) {
            txn.execute(
                [&, item]() {
                    player1.inventory[item]++;
                },
                [&, item]() {
                    player1.inventory[item]--;
                },
                "award_" + item);
        }

        // Award bonus gold
        txn.increment(player1.gold, 500, "bonus_gold");

        // Award experience
        txn.increment(player1.experience, 1000, "boss_xp");

        txn.commit();
        std::cout << "\nBoss defeated! Loot awarded!\n";
    } catch (const std::exception& e) {
        std::cout << "\nBoss defeat processing failed: " << e.what() << "\n";
    }

    std::cout << "\nAfter boss defeat:\n";
    dragon.print();
    player1.print();
}

// =============================================================================
// Example 3: Currency and Crafting System
// =============================================================================

void example_crafting() {
    std::cout << "\n=== Example 3: Crafting System ===\n";

    player crafter{"Craftsman", 1000, 5000, 15, 1100, {{"iron_ore", 10}, {"wood", 5}}, {}};

    std::cout << "\nBefore crafting:\n";
    crafter.print();

    // Craft an iron sword: costs 3 iron ore, 1 wood, 50 gold
    jam_tps::transaction_manager tm;

    // Successful craft
    {
        auto txn = tm.begin_transaction();
        try {
            // Deduct materials
            txn.execute(
                [&]() {
                    if (crafter.inventory["iron_ore"] < 3) {
                        throw jam_tps::operation_failed("Not enough iron ore");
                    }
                    crafter.inventory["iron_ore"] -= 3;
                },
                [&]() {
                    crafter.inventory["iron_ore"] += 3;
                },
                "use_iron_ore");

            txn.execute(
                [&]() {
                    if (crafter.inventory["wood"] < 1) {
                        throw jam_tps::operation_failed("Not enough wood");
                    }
                    crafter.inventory["wood"] -= 1;
                },
                [&]() {
                    crafter.inventory["wood"] += 1;
                },
                "use_wood");

            // Deduct gold
            txn.decrement(crafter.gold, 50, "crafting_fee");

            // Add crafted item
            txn.execute(
                [&]() {
                    crafter.inventory["iron_sword"]++;
                },
                [&]() {
                    crafter.inventory["iron_sword"]--;
                },
                "create_sword");

            txn.commit();
            std::cout << "\nCrafting successful!\n";
        } catch (const std::exception& e) {
            std::cout << "\nCrafting failed: " << e.what() << "\n";
        }
    }

    std::cout << "\nAfter crafting iron sword:\n";
    crafter.print();

    // Try to craft another legendary sword (will fail - not enough materials)
    {
        auto txn = tm.begin_transaction();
        try {
            txn.execute(
                [&]() {
                    if (crafter.inventory["iron_ore"] < 10) {
                        throw jam_tps::operation_failed("Not enough iron ore for legendary sword");
                    }
                    crafter.inventory["iron_ore"] -= 10;
                },
                [&]() {
                    crafter.inventory["iron_ore"] += 10;
                },
                "use_iron_ore_legendary");

            txn.decrement(crafter.gold, 200, "legendary_crafting_fee");
            txn.commit();
        } catch (const std::exception& e) {
            std::cout << "\nLegendary sword crafting failed: " << e.what() << "\n";
            std::cout << "All changes rolled back automatically!\n";
        }
    }

    std::cout << "\nAfter failed legendary sword attempt:\n";
    crafter.print();
}

// =============================================================================
// Example 4: Quest Completion System
// =============================================================================

void example_quest_completion() {
    std::cout << "\n=== Example 4: Quest Completion ===\n";

    player adventurer{"Adventurer", 100, 500, 5, 1050, {}, {{"tutorial_quest", true}}};
    quest dragon_quest{
        "Slay the Dragon",
        "Defeat the ancient dragon terrorizing the village",
        500, // gold reward
        2000, // xp reward
        {{"dragon_scale_armor", 1}, {"potion", 5}}
    };

    std::cout << "\nBefore quest completion:\n";
    adventurer.print();

    // Complete quest - update status, give rewards, unlock new content
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    try {
        // Mark quest as completed
        txn.execute(
            [&]() {
                adventurer.quest_flags[dragon_quest.name] = true;
            },
            [&]() {
                adventurer.quest_flags.erase(dragon_quest.name);
            },
            "mark_quest_complete");

        // Award gold
        txn.increment(adventurer.gold, dragon_quest.gold_reward, "quest_gold_reward");

        // Award experience
        txn.increment(adventurer.experience, dragon_quest.xp_reward, "quest_xp_reward");

        // Award items
        for (const auto& [item, qty] : dragon_quest.item_rewards) {
            txn.execute(
                [&, item, qty]() {
                    adventurer.inventory[item] += qty;
                },
                [&, item, qty]() {
                    adventurer.inventory[item] -= qty;
                },
                "award_" + item);
        }

        // Check if player should level up (every 1000 xp)
        if (adventurer.experience >= adventurer.level * 1000) {
            txn.increment(adventurer.level, 1, "level_up");
        }

        // Unlock new quest
        txn.execute(
            [&]() {
                adventurer.quest_flags["legendary_quest_unlocked"] = true;
            },
            [&]() {
                adventurer.quest_flags.erase("legendary_quest_unlocked");
            },
            "unlock_legendary_quest");

        txn.commit();
        std::cout << "\nQuest completed successfully!\n";
    } catch (const std::exception& e) {
        std::cout << "\nQuest completion failed: " << e.what() << "\n";
    }

    std::cout << "\nAfter quest completion:\n";
    adventurer.print();
}

// =============================================================================
// Example 5: Save System with Atomic Writes
// =============================================================================

struct save_data {
    std::string player_name;
    int gold = 0;
    int experience = 0;
    int level = 1;
    std::map<std::string, int> inventory;
    bool is_valid = false;
};

void example_save_system() {
    std::cout << "\n=== Example 5: Save System ===\n";

    player current_player{"SaveTest", 5000, 10000, 20, 1500, {{"rare_item", 3}}, {}};
    save_data save_file;

    std::cout << "\nCurrent player state:\n";
    current_player.print();
    std::cout << "\nSave file valid: " << (save_file.is_valid ? "Yes" : "No") << "\n";

    // Atomically save all game state
    // If any part fails, nothing is written (prevents corrupt saves)
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    try {
        // Save player data
        txn.modify(save_file.player_name, current_player.name, "save_name");
        txn.modify(save_file.gold, current_player.gold, "save_gold");
        txn.modify(save_file.experience, current_player.experience, "save_xp");
        txn.modify(save_file.level, current_player.level, "save_level");

        // Save inventory
        txn.execute(
            [&]() {
                save_file.inventory = current_player.inventory;
            },
            [&]() {
                save_file.inventory.clear();
            },
            "save_inventory");

        // Mark save as valid (atomic flag)
        txn.modify(save_file.is_valid, true, "mark_save_valid");

        txn.commit();
        std::cout << "\nGame saved successfully!\n";
    } catch (const std::exception& e) {
        std::cout << "\nSave failed: " << e.what() << "\n";
        std::cout << "Save file remains in previous state (no corruption).\n";
    }

    std::cout << "\nSave file contents:\n";
    std::cout << "  Valid: " << (save_file.is_valid ? "Yes" : "No") << "\n";
    std::cout << "  Name: " << save_file.player_name << "\n";
    std::cout << "  Gold: " << save_file.gold << "\n";
    std::cout << "  Level: " << save_file.level << " (XP: " << save_file.experience << ")\n";
}

// =============================================================================
// Example 6: Competitive Matchmaking MMR Updates
// =============================================================================

void example_matchmaking_mmr() {
    std::cout << "\n=== Example 6: Matchmaking MMR Update ===\n";

    std::vector<player> team_a = {
        {"Alice", 0, 0, 1, 1500, {}, {}},
        {"Bob", 0, 0, 1, 1520, {}, {}},
        {"Charlie", 0, 0, 1, 1480, {}, {}}
    };

    std::vector<player> team_b = {
        {"Dave", 0, 0, 1, 1510, {}, {}},
        {"Eve", 0, 0, 1, 1490, {}, {}},
        {"Frank", 0, 0, 1, 1505, {}, {}}
    };

    std::cout << "\nBefore match:\n";
    std::cout << "Team A:\n";
    for (const auto& p : team_a) {
        std::cout << "  " << p.name << " - MMR: " << p.mmr << "\n";
    }
    std::cout << "Team B:\n";
    for (const auto& p : team_b) {
        std::cout << "  " << p.name << " - MMR: " << p.mmr << "\n";
    }

    // Team A wins - atomically update all players' MMR
    const int mmr_gain = 25;
    const int mmr_loss = 20;

    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    try {
        // Increase MMR for winning team
        for (auto& p : team_a) {
            txn.increment(p.mmr, mmr_gain, "mmr_gain_" + p.name);
        }

        // Decrease MMR for losing team
        for (auto& p : team_b) {
            txn.decrement(p.mmr, mmr_loss, "mmr_loss_" + p.name);
        }

        txn.commit();
        std::cout << "\nMMR updated successfully!\n";
    } catch (const std::exception& e) {
        std::cout << "\nMMR update failed: " << e.what() << "\n";
        std::cout << "All ratings remain unchanged.\n";
    }

    std::cout << "\nAfter match:\n";
    std::cout << "Team A (Winners):\n";
    for (const auto& p : team_a) {
        std::cout << "  " << p.name << " - MMR: " << p.mmr << " (+25)\n";
    }
    std::cout << "Team B (Losers):\n";
    for (const auto& p : team_b) {
        std::cout << "  " << p.name << " - MMR: " << p.mmr << " (-20)\n";
    }
}

// =============================================================================
// Example 7: Ability Usage with Resource Management
// =============================================================================

struct character {
    std::string name;
    int health = 100;
    int mana = 100;
    int ammo = 30;
    bool ultimate_ready = false;
    float cooldowns[4] = {0.0f, 0.0f, 0.0f, 0.0f}; // Ability cooldowns

    void print() const {
        std::cout << name << " - HP: " << health << ", Mana: " << mana
                  << ", Ammo: " << ammo << ", Ult: " << (ultimate_ready ? "Ready" : "Not Ready") << "\n";
    }
};

void example_ability_usage() {
    std::cout << "\n=== Example 7: Ability Usage ===\n";

    character mage{"Mage", 100, 100, 0, true, {0.0f, 0.0f, 0.0f, 0.0f}};
    character target{"Enemy", 100, 50, 0, false, {0.0f, 0.0f, 0.0f, 0.0f}};

    std::cout << "\nBefore ability cast:\n";
    mage.print();
    target.print();

    // Cast fireball: costs 30 mana, deals 40 damage, 5s cooldown
    jam_tps::transaction_manager tm;
    auto txn = tm.begin_transaction();

    try {
        // Check and deduct mana
        txn.execute(
            [&]() {
                if (mage.mana < 30) {
                    throw jam_tps::operation_failed("Not enough mana");
                }
                mage.mana -= 30;
            },
            [&]() {
                mage.mana += 30;
            },
            "deduct_mana");

        // Apply damage
        txn.decrement(target.health, 40, "apply_damage");

        // Set cooldown
        txn.modify(mage.cooldowns[0], 5.0f, "set_cooldown");

        txn.commit();
        std::cout << "\nFireball cast successfully!\n";
    } catch (const std::exception& e) {
        std::cout << "\nAbility cast failed: " << e.what() << "\n";
    }

    std::cout << "\nAfter fireball:\n";
    mage.print();
    target.print();

    // Try to cast ultimate ability if ready
    {
        auto txn = tm.begin_transaction();
        try {
            txn.execute(
                [&]() {
                    if (!mage.ultimate_ready) {
                        throw jam_tps::operation_failed("Ultimate not ready");
                    }
                    mage.ultimate_ready = false;
                },
                [&]() {
                    mage.ultimate_ready = true;
                },
                "use_ultimate");

            txn.modify(target.health, 0, "ultimate_damage");

            txn.commit();
            std::cout << "\nUltimate ability used!\n";
        } catch (const std::exception& e) {
            std::cout << "\nUltimate failed: " << e.what() << "\n";
        }
    }

    std::cout << "\nAfter ultimate:\n";
    mage.print();
    target.print();
}

// =============================================================================
// Main - Run All Examples
// =============================================================================

int main() {
    std::cout << "==============================================\n";
    std::cout << "JAM_TPS - Transaction Processing System Examples\n";
    std::cout << "==============================================\n";

    try {
        example_item_trading();
        example_loot_drops();
        example_crafting();
        example_quest_completion();
        example_save_system();
        example_matchmaking_mmr();
        example_ability_usage();

        std::cout << "\n==============================================\n";
        std::cout << "All examples completed successfully!\n";
        std::cout << "==============================================\n";
    } catch (const std::exception& e) {
        std::cerr << "\nFatal error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
