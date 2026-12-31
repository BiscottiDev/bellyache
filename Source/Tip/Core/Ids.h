// Small tools for the many lists of things in this game (upgrades, relics, perks ...).
//
// Every list has an enum class like
//     enum class LootId : std::int8_t { Invalid = -1, Herring, Boot, Tuna, Gem, Chest, Crystal, Count };
// in the order of the original game. Do not reorder them: random draws go through the lists in this order.
//
// key(id) gives the short name used in save files and for icons ("herring"), fromKey<LootId>("herring") the way back.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace tip {

template <class E> constexpr int countOf() { return static_cast<int>(E::Count); }
template <class E> constexpr int num(E id) { return static_cast<int>(id); }
template <class E> constexpr bool isValid(E id) { return num(id) >= 0 && num(id) < countOf<E>(); }
template <class E> constexpr E idAt(int i) { return i >= 0 && i < countOf<E>() ? static_cast<E>(i) : E::Invalid; }

// for (UpgradeId id : each<UpgradeId>()) ...
template <class E> class EachId {
public:
    class Step {
    public:
        constexpr explicit Step(int at) : at_(at) {}
        constexpr E operator*() const { return static_cast<E>(at_); }
        constexpr Step& operator++() { ++at_; return *this; }
        constexpr bool operator!=(const Step& other) const { return at_ != other.at_; }
    private:
        int at_;
    };
    constexpr Step begin() const { return Step(0); }
    constexpr Step end() const { return Step(countOf<E>()); }
};
template <class E> constexpr EachId<E> each() { return {}; }

// The id with this key, or E::Invalid.
template <class E> E fromKey(std::string_view text) {
    for (const E id : each<E>()) if (text == key(id)) return id;
    return E::Invalid;
}

// One value for every id: levels[UpgradeId::Tool]. The id has to be a valid one.
template <class E, class T> class PerId {
public:
    constexpr T& operator[](E id) { return values_[static_cast<std::size_t>(num(id))]; }
    constexpr const T& operator[](E id) const { return values_[static_cast<std::size_t>(num(id))]; }
    constexpr auto begin() { return values_.begin(); }
    constexpr auto end() { return values_.end(); }
    constexpr auto begin() const { return values_.begin(); }
    constexpr auto end() const { return values_.end(); }
    constexpr void fill(const T& v) { for (T& x : values_) x = v; }
    bool operator==(const PerId& other) const { return values_ == other.values_; }
private:
    std::array<T, static_cast<std::size_t>(countOf<E>())> values_{};
};

// A set of ids that remembers the order in which things were added. The order counts: bonuses are multiplied in that
// order, and every machine has to get exactly the same product.
template <class E> class IdSet {
public:
    bool has(E id) const { return isValid(id) && have_[id]; }
    bool add(E id) {                                   // false if it was there already
        if (!isValid(id) || have_[id]) return false;
        have_[id] = true;
        order_[static_cast<std::size_t>(size_++)] = id;
        return true;
    }
    void clear() { *this = IdSet(); }
    int size() const { return size_; }
    bool empty() const { return size_ == 0; }
    const E* begin() const { return order_.data(); }
    const E* end() const { return order_.data() + size_; }
    bool operator==(const IdSet& other) const {
        if (size_ != other.size_) return false;
        for (int i = 0; i < size_; i++) if (order_[static_cast<std::size_t>(i)] != other.order_[static_cast<std::size_t>(i)]) return false;
        return true;
    }
private:
    std::array<E, static_cast<std::size_t>(countOf<E>())> order_{};
    PerId<E, bool> have_{};
    int size_ = 0;
};

} // namespace tip
