#include "board/NormalContactsCache.h"

#include "board/Item.h"
#include "logger/FRLogger.h"

#include <cstdlib>
#include <sstream>
#include <string_view>

namespace freerouting::board {

namespace {

bool env_flag(const char* p_name, bool p_default)
{
    const char* value = std::getenv(p_name);
    if (value == nullptr || *value == '\0')
    {
        return p_default;
    }
    return std::string_view(value) != "0";
}

std::string ids_of(const std::vector<Item*>& p_items)
{
    std::ostringstream out;
    out << '[';
    for (std::size_t i = 0; i < p_items.size(); ++i)
    {
        out << (i == 0 ? "" : ", ") << (p_items[i] != nullptr ? p_items[i]->get_id() : -1);
    }
    out << ']';
    return out.str();
}

} // namespace

const NormalContactsCache::Slot* NormalContactsCache::find_slot(const Key& p_key) const
{
    for (const Slot& slot : slots_)
    {
        if (slot.used && slot.key == p_key)
        {
            return &slot;
        }
    }
    return nullptr;
}

const std::vector<Item*>* NormalContactsCache::find(const Key& p_key, const Item* p_item) const
{
    const Slot* slot = find_slot(p_key);
    if (slot == nullptr)
    {
        return nullptr;
    }
    const auto it = slot->contacts.find(p_item);
    return it != slot->contacts.end() ? &it->second : nullptr;
}

void NormalContactsCache::put(const Key& p_key, const Item* p_item, std::vector<Item*> p_contacts)
{
    Slot* target = const_cast<Slot*>(find_slot(p_key));
    if (target == nullptr)
    {
        target = &slots_[0];
        for (Slot& slot : slots_)
        {
            if (!slot.used)
            {
                target = &slot;
                break;
            }
            if (slot.age < target->age)
            {
                target = &slot;
            }
        }
        target->key = p_key;
        target->used = true;
        target->contacts.clear();
    }
    target->age = ++clock_;
    target->contacts.insert_or_assign(p_item, std::move(p_contacts));
}

void NormalContactsCache::clear()
{
    for (Slot& slot : slots_)
    {
        slot.used = false;
        slot.contacts.clear();
    }
}

std::size_t NormalContactsCache::size(const Key& p_key) const
{
    const Slot* slot = find_slot(p_key);
    return slot != nullptr ? slot->contacts.size() : 0;
}

NormalContactsCache& NormalContactsCache::for_this_thread()
{
    thread_local NormalContactsCache cache;
    return cache;
}

bool NormalContactsCache::enabled()
{
    static const bool value = env_flag("FREEROUTING_CONTACTS_CACHE", true);
    return value;
}

bool NormalContactsCache::verify_enabled()
{
    static const bool value = env_flag("FREEROUTING_VERIFY_CACHES", false);
    return value;
}

void NormalContactsCache::verify(const Item& p_item, const std::vector<Item*>& p_cached,
                                 const std::vector<Item*>& p_fresh)
{
    if (p_cached == p_fresh)
    {
        return;
    }
    logger::FRLogger::instance().error("NormalContactsCache: out of date for item " + std::to_string(p_item.get_id())
                                       + ": cached " + ids_of(p_cached) + ", fresh " + ids_of(p_fresh));
    std::abort();
}

} // namespace freerouting::board
