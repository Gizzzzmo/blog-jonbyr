#ifndef IN_RANGE_NAIVE_HPP
#define IN_RANGE_NAIVE_HPP

#include <cstddef>
#include <optional>

using std::optional;

template <typename T, T n, T m>
class InRange {
    using Self = InRange<T, n, m>;

public:
    consteval InRange(T value) : x(value) {
        if (!check_constraint(value)) {
            throw 1;
        }
    }

    consteval Self& operator=(T value) {
        if (!check_constraint(value)) {
            throw 1;
        }
        x = value;
        return *this;
    }

    operator T() { return x; }
    static optional<InRange<T, n, m>> try_create(T value) {
        if (check_constraint(value)) {
            return InRange<T, n, m>(value, true);
        }
        return std::nullopt;
    }

private:
    InRange(T value, bool) : x(value) {}

    constexpr static bool check_constraint(T x) { return (x >= n && x < m); }
    T x;
};

template <typename T, size_t size>
class safe_array {
public:
    const T& operator[](InRange<int, 0, size> i) const { return data[static_cast<int>(i)]; }

    template <typename TT>
    T& operator[](InRange<TT, 0, size> i) {
        return data[static_cast<TT>(i)];
    }

private:
    T data[size];
};

#endif
