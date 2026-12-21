#pragma once

#include <cstdint>
#include <limits>
#include <stdexcept>

namespace motive {

// Reduced 32-bit fractions; checked 64-bit intermediates keep arithmetic bounded.
class RationalBeat {
    std::int32_t numerator_ = 0;
    std::int32_t denominator_ = 1;

    static std::int64_t magnitude(std::int64_t value) {
        if (value == std::numeric_limits<std::int64_t>::min())
            throw std::overflow_error("RationalBeat magnitude overflow");
        return value < 0 ? -value : value;
    }

    static std::int64_t gcd(std::int64_t a, std::int64_t b) {
        a = magnitude(a);
        b = magnitude(b);
        while (b) {
            std::int64_t remainder = a % b;
            a = b;
            b = remainder;
        }
        return a;
    }

public:
    RationalBeat() = default;

    RationalBeat(std::int64_t numerator, std::int64_t denominator = 1) {
        if (!denominator)
            throw std::invalid_argument("RationalBeat denominator is zero");
        if (denominator == std::numeric_limits<std::int64_t>::min() ||
            numerator == std::numeric_limits<std::int64_t>::min())
            throw std::overflow_error("RationalBeat input overflow");
        if (denominator < 0) {
            numerator = -numerator;
            denominator = -denominator;
        }
        std::int64_t divisor = gcd(numerator, denominator);
        numerator /= divisor;
        denominator /= divisor;
        if (numerator < std::numeric_limits<std::int32_t>::min() ||
            numerator > std::numeric_limits<std::int32_t>::max() ||
            denominator > std::numeric_limits<std::int32_t>::max())
            throw std::overflow_error("RationalBeat reduced value is out of range");
        numerator_ = std::int32_t(numerator);
        denominator_ = std::int32_t(denominator);
    }

    std::int32_t numerator() const { return numerator_; }
    std::int32_t denominator() const { return denominator_; }
    double beats() const { return double(numerator_) / denominator_; }

    static RationalBeat fromLegacyTicks(std::int64_t ticks) {
        return RationalBeat(ticks, 96);
    }

    bool legacyTicks(int& ticks) const {
        std::int64_t value = std::int64_t(numerator_) * 96;
        if (value % denominator_)
            return false;
        value /= denominator_;
        if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
            return false;
        ticks = int(value);
        return true;
    }

    friend bool operator==(const RationalBeat& a, const RationalBeat& b) {
        return a.numerator_ == b.numerator_ && a.denominator_ == b.denominator_;
    }
    friend bool operator!=(const RationalBeat& a, const RationalBeat& b) { return !(a == b); }
    friend bool operator<(const RationalBeat& a, const RationalBeat& b) {
        return std::int64_t(a.numerator_) * b.denominator_ <
               std::int64_t(b.numerator_) * a.denominator_;
    }
    friend bool operator>(const RationalBeat& a, const RationalBeat& b) { return b < a; }
    friend bool operator<=(const RationalBeat& a, const RationalBeat& b) { return !(b < a); }
    friend bool operator>=(const RationalBeat& a, const RationalBeat& b) { return !(a < b); }

    friend RationalBeat operator+(const RationalBeat& a, const RationalBeat& b) {
        std::int64_t common = gcd(a.denominator_, b.denominator_);
        std::int64_t left = b.denominator_ / common;
        std::int64_t right = a.denominator_ / common;
        return RationalBeat(std::int64_t(a.numerator_) * left +
                            std::int64_t(b.numerator_) * right,
                            std::int64_t(a.denominator_) * left);
    }
    friend RationalBeat operator-(const RationalBeat& a, const RationalBeat& b) {
        std::int64_t common = gcd(a.denominator_, b.denominator_);
        std::int64_t left = b.denominator_ / common;
        std::int64_t right = a.denominator_ / common;
        return RationalBeat(std::int64_t(a.numerator_) * left -
                            std::int64_t(b.numerator_) * right,
                            std::int64_t(a.denominator_) * left);
    }
    friend RationalBeat operator*(const RationalBeat& a, const RationalBeat& b) {
        std::int64_t left = gcd(a.numerator_, b.denominator_);
        std::int64_t right = gcd(b.numerator_, a.denominator_);
        return RationalBeat((std::int64_t(a.numerator_) / left) * (std::int64_t(b.numerator_) / right),
                            (std::int64_t(a.denominator_) / right) * (std::int64_t(b.denominator_) / left));
    }
    friend RationalBeat operator/(const RationalBeat& a, const RationalBeat& b) {
        if (!b.numerator_)
            throw std::invalid_argument("RationalBeat division by zero");
        std::int64_t left = gcd(a.numerator_, b.numerator_);
        std::int64_t right = gcd(a.denominator_, b.denominator_);
        return RationalBeat((std::int64_t(a.numerator_) / left) * (std::int64_t(b.denominator_) / right),
                            (std::int64_t(a.denominator_) / right) * (std::int64_t(b.numerator_) / left));
    }
};

}
