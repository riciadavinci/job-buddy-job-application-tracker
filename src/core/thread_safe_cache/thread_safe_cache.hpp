#pragma once

#include <unordered_map>
#include <shared_mutex>
#include <optional>
#include <algorithm>
#include <mutex>
#include <utility>

#include "thread_safe_cache_concepts.hpp"

namespace jobbuddy {

template <typename KeyType, typename ValueType>
class thread_safe_cache {
public:

    // template <typename T>
    // using get_return_t = std::conditional_t<
    //     is_unique_ptr<ValueType>,
    //     std::optional<typename std::remove_cvref_t<ValueType>::element_type>,
    //     std::optional<ValueType>
    // >;

    explicit thread_safe_cache() = default;

    [[nodiscard]] bool push(const KeyType& key, const ValueType& item);

    [[nodiscard]] bool push(const KeyType& key, ValueType&& item);

    [[nodiscard]] std::optional<ValueType> get(const KeyType& key) const;

    [[nodiscard]] bool remove(const KeyType& key);

    template <typename Predicate>
    [[nodiscard]] std::optional<ValueType> find(Predicate&& pr) const;

private:
    std::unordered_map<KeyType, ValueType> m_cache;
    mutable std::shared_mutex m_mutex;
};


template <typename KeyType, typename ValueType>
bool thread_safe_cache<KeyType, ValueType>::push(const KeyType& key, const ValueType& item) {
    std::unique_lock lock(m_mutex);
    auto [it, inserted] = m_cache.insert_or_assign(key, item);
    return inserted;
}

template <typename KeyType, typename ValueType>
bool thread_safe_cache<KeyType, ValueType>::push(const KeyType& key, ValueType&& item) {
    std::unique_lock lock(m_mutex);
    auto [it, inserted] = m_cache.insert_or_assign(key, std::move(item));
    return inserted;
}

template <typename KeyType, typename ValueType>
std::optional<ValueType> thread_safe_cache<KeyType, ValueType>::get(const KeyType& key) const {
    std::shared_lock lock(m_mutex);
    auto it = m_cache.find(key);
    if (it == m_cache.end()) {
        return std::nullopt;
    }
    return it->second;
}

template <typename KeyType, typename ValueType>
bool thread_safe_cache<KeyType, ValueType>::remove(const KeyType& key) {
    std::unique_lock lock(m_mutex);
    return m_cache.erase(key) > 0;
}

template <typename KeyType, typename ValueType>
template <typename Predicate>
std::optional<ValueType> thread_safe_cache<KeyType, ValueType>::find(Predicate&& pr) const {
    std::shared_lock lock(m_mutex);
    auto it = std::find_if(m_cache.begin(), m_cache.end(),
        [&pr](const auto& entry){
            return pr(entry.second);
        });
    if (it == m_cache.end()) {
        return std::nullopt;
    }
    return it->second;
}

}