#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace freerouting::board {

class Item;

/**
 * Per-thread memo of Item::calculate_normal_contacts() (C++ only; performance, results are
 * unchanged). Ported from fastroute (board/connectivity.rs, ContactsCache).
 *
 * The contacts of an item on the board depend only on the item entries of the default search
 * tree and on item properties (nets, layers, corners, centers, areas). Both carry content epochs
 * (datastructures/ContentEpoch.h): ShapeTree::get_item_epoch() and
 * BasicBoard::get_item_content_epoch(). An epoch pair names one board content, never reused, so
 * the cache needs no invalidation: a change makes the old slot unreachable, and it is evicted
 * when the slots run out. Item pointers are valid keys because removing an item from the tree
 * (and so before it can be deleted) renews the tree epoch.
 *
 * Per thread, because the optimizer routes board copies on several threads at once.
 *
 * Environment (read once):
 *   FREEROUTING_CONTACTS_CACHE=0   computes every call (A/B timing)
 *   FREEROUTING_VERIFY_CACHES=1    recomputes every hit and aborts if it differs
 */
class NormalContactsCache
{
public:
    struct Key
    {
        std::uint64_t tree_item_epoch = 0;
        std::uint64_t item_content_epoch = 0;

        bool operator==(const Key& p_other) const = default;
    };

    /** Number of board contents kept per thread (the optimizer switches between few copies). */
    static constexpr std::size_t kSlotCount = 4;

    /** The cached contacts of p_item for p_key, or nullptr. Valid until the next put(). */
    const std::vector<Item*>* find(const Key& p_key, const Item* p_item) const;

    /** Stores the contacts of p_item for p_key; evicts the oldest slot if p_key is new. */
    void put(const Key& p_key, const Item* p_item, std::vector<Item*> p_contacts);

    /** Drops all entries. */
    void clear();

    /** Number of cached items for p_key (0 if the slot does not exist). */
    std::size_t size(const Key& p_key) const;

    /** The cache of the calling thread. */
    static NormalContactsCache& for_this_thread();

    /** False if FREEROUTING_CONTACTS_CACHE=0. */
    static bool enabled();

    /** True if FREEROUTING_VERIFY_CACHES is set to anything but 0. */
    static bool verify_enabled();

    /** Logs and aborts if p_cached differs from p_fresh (verify mode). */
    static void verify(const Item& p_item, const std::vector<Item*>& p_cached, const std::vector<Item*>& p_fresh);

private:
    struct Slot
    {
        Key key;
        bool used = false;
        std::uint64_t age = 0;
        std::unordered_map<const Item*, std::vector<Item*>> contacts;
    };

    const Slot* find_slot(const Key& p_key) const;

    std::array<Slot, kSlotCount> slots_;
    std::uint64_t clock_ = 0;
};

} // namespace freerouting::board
