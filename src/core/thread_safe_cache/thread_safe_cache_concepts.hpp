#pragma once

#include <memory>

namespace jobbuddy {

template <typename T>
struct is_unique_ptr : std::false_type{};

template <typename T, typename Deleter>
struct is_unique_ptr<std::unique_ptr<T, Deleter>> : std::true_type{};

template <typename T>
inline constexpr bool is_unique_ptr_v = is_unique_ptr<std::remove_cvref_t<T>>::value;

}