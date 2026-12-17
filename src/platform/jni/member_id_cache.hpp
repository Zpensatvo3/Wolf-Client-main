#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <shared_mutex>
#include <type_traits>
#include <unordered_map>

namespace platform::jni_detail
{
    // Shared backing store per (Owner, Id) pair so hundreds of JNI bindings do
    // not emit duplicate unordered_map/shared_mutex/unwind code into every TU.
    template<class Owner, class Id>
    class member_id_table
    {
    public:
        struct entry { Owner owner{}; Id id{}; };
        struct key
        {
            Owner owner{};
            const void* tag = nullptr;
            bool operator==(const key&) const = default;
        };
        struct key_hash
        {
            std::size_t operator()(const key& value) const noexcept
            {
                const std::size_t first = std::hash<Owner>{}(value.owner);
                const std::size_t second = static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(value.tag));
                return first ^ (second + 0x9e3779b97f4a7c15ULL + (first << 6) + (first >> 2));
            }
        };

        static member_id_table& shared()
        {
            static member_id_table instance;
            return instance;
        }

        Id resolve_slow(Owner owner, const void* tag, std::array<entry, 2>& recent,
            Id (*resolver)(void*), void* context)
        {
            Id value{};
            bool found = false;
            {
                std::shared_lock lock(mutex_);
                const auto item = values_.find(key{owner, tag});
                if (item != values_.end()) { value = item->second; found = true; }
            }
            if (!found)
            {
                // Resolving a JNI member can initialize Java classes. Never hold
                // a native cache lock across that reentrant Java operation.
                value = resolver(context);
                std::unique_lock lock(mutex_);
                value = values_.emplace(key{owner, tag}, value).first->second;
            }
            recent[1] = recent[0];
            recent[0] = {owner, value};
            return value;
        }

    private:
        mutable std::shared_mutex mutex_;
        std::unordered_map<key, Id, key_hash> values_;
    };

    // JNI IDs belong to a declaring class. A name/signature alone is not a key:
    // unrelated constructors and record/enum name() accessors otherwise collide.
    // Owners are the SDK's cached global class references, valid for this JNI session.
    template<class Owner, class Id, class Binding>
    class member_id_cache
    {
        using table_type = member_id_table<Owner, Id>;
        using entry = typename table_type::entry;

        // Non-const function-local static ensures a unique address per Binding
        // even under /OPT:ICF, with zero dynamic initializer or atexit overhead.
        static const void* tag() noexcept
        {
            static char marker = 0;
            return &marker;
        }

        // Kept out of get<Resolve> so the thread_local symbol is never mangled
        // with per-callsite lambda types.
        static std::array<entry, 2>& recent_slots() noexcept
        {
            thread_local std::array<entry, 2> recent{};
            return recent;
        }

    public:
        template<class Resolve> static Id get(Owner owner, Resolve&& resolve)
        {
            if (owner == Owner{}) return {};
            auto& recent = recent_slots();
            if (recent[0].owner == owner) return recent[0].id;
            if (recent[1].owner == owner)
            {
                const auto found = recent[1];
                recent[1] = recent[0];
                recent[0] = found;
                return found.id;
            }
            using fn_type = std::remove_reference_t<Resolve>;
            auto thunk = [](void* ctx) -> Id { return (*static_cast<fn_type*>(ctx))(); };
            return table_type::shared().resolve_slow(owner, tag(), recent, thunk, &resolve);
        }
    };
}
