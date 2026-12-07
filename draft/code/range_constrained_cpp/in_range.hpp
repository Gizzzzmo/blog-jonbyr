#ifndef IN_RANGE_NAIVE_HPP
#define IN_RANGE_NAIVE_HPP

#include <cstddef>
#include <optional>
#include <type_traits>

using std::optional;

template <typename T, T n, T m>
    requires(m > n)
class InRange {
    template <typename TT, TT n2, TT m2>
    friend class InRange;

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

    template <T n2, T m2>
        requires(n2 <= n && m2 >= m)
    operator InRange<T, n2, m2>() {
        return InRange<T, n2, m2>(x, true);
    }

    static auto try_create(T value) -> optional<InRange<T, n, m>> {
        if (check_constraint(value)) {
            return InRange<T, n, m>(value, true);
        }
        return std::nullopt;
    }

    template <typename TT, TT n2, TT m2>
    auto operator-(InRange<TT, n2, m2> other) -> auto {
        using Result = InRange<std::common_type_t<TT, T>, n - m2 + 1, m - n2>;
        return Result(x - other.x, true);
    }

    template <typename TT, TT n2, TT m2>
    auto operator+(InRange<TT, n2, m2> other) -> auto {
        using Result = InRange<std::common_type_t<TT, T>, n + n2, m + m2 - 1>;
        return Result(x + other.x, true);
    }

    template <typename TT, TT n2, TT m2>
    auto operator*(InRange<TT, n2, m2> other) -> auto {
        using Result = InRange<std::common_type_t<TT, T>, n + n2, m + m2 - 1>;
        return Result(x + other.x, true);
    }

    template <typename TT, TT n2, TT m2>
    auto operator+(InRange<TT, n2, m2> other) -> auto {
        using Result = InRange<std::common_type_t<TT, T>, n + n2, m + m2 - 1>;
        return Result(x + other.x, true);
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
