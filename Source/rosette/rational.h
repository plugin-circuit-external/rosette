/* Copyright 2026 Maddie Lim
 *
 * rosette is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * rosette is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with rosette.  If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <numeric>
#include <string>

namespace roset {
  typedef int percent;
  struct rat {
    int num;
    int den;

    // 64 bits, because sums of different divisions soon need more than 32 on the way
    rat(std::int64_t n, std::int64_t d) {
      if (d == 0) {
        n = 0;
        d = 1;
      } else if (d < 0) {
        n = -n;
        d = -d;
      }
      if (reduce(n, d); d > maxDen) {
        n = std::llround((double) n / (double) d * 40320.0);
        d = 40320;
        reduce(n, d);
      }
      this->num = (int) std::clamp<std::int64_t>(n, -std::numeric_limits<int>::max(), std::numeric_limits<int>::max());
      this->den = (int) d;
    }

    static constexpr int maxDen = 1 << 20;
    static void reduce(std::int64_t& n, std::int64_t& d) {
      const auto gcd = std::gcd(d, n);
      n /= gcd;
      d /= gcd;
    }

    rat(int n)
      : num(n)
      , den(1) {}

    rat()
      : num(0)
      , den(1) {}

    bool isZero() const { return this->num == 0; }

    bool isNegative() const { return this->num < 0; }
    bool isPositive() const { return this->num >= 0; }

    float toFloat() const { return (float) num / (float) den; }

    int toTicks(int ppqn) const { return (num * ppqn) / den; }

    int toWhole() const { return num / den; }

    bool divisibleBy(int d) const { return d % this->den == 0; }

    bool operator==(const rat& b) const { return num == b.num && den == b.den; }

    bool operator<(const rat& b) const {
      return (std::int64_t) num * b.den < (std::int64_t) b.num * den;
    }

    bool operator>(const rat& b) const {
      return (std::int64_t) num * b.den > (std::int64_t) b.num * den;
    }

    bool operator>=(const rat& b) const { return *this == b || *this > b; }

    bool operator<=(const rat& b) const { return *this == b || *this < b; }

    friend rat operator+(const rat& a, const rat& b) {
      std::int64_t lcm = std::lcm<std::int64_t, std::int64_t>(a.den, b.den);
      std::int64_t aNum = a.num * (lcm / a.den);
      std::int64_t bNum = b.num * (lcm / b.den);
      return rat(aNum + bNum, lcm);
    }

    friend rat operator-(const rat& a, const rat& b) {
      std::int64_t lcm = std::lcm<std::int64_t, std::int64_t>(a.den, b.den);
      std::int64_t aNum = a.num * (lcm / a.den);
      std::int64_t bNum = b.num * (lcm / b.den);
      return rat(aNum - bNum, lcm);
    }

    friend rat operator*(const rat& a, const rat& b) { return rat((std::int64_t) a.num * b.num, (std::int64_t) a.den * b.den); }

    friend rat operator/(const rat& a, const rat& b) { return rat((std::int64_t) a.num * b.den, (std::int64_t) a.den * b.num); }

    friend rat operator+=(rat& a, const rat& b) {
      a = a + b;
      return a;
    }

    friend rat operator-=(rat& a, const rat& b) {
      a = a - b;
      return a;
    }

    friend rat operator*=(rat& a, const rat& b) {
      a = a * b;
      return a;
    }

    friend rat operator/=(rat& a, const rat& b) {
      a = a / b;
      return a;
    }

    rat operator-() { return -1 * *this; }

    rat convert(int newDen) const {
      float f = ((float) num / (float) den) * (float) newDen;
      return rat(f, newDen);
    }

    rat quantize(int newDen) const {
      float f = ((float) num / (float) den) * (float) newDen;
      return rat(round(f), newDen);
    }

    rat fractionalPart() const { return rat(num % den, den); }

//    std::string formatInDen(int newDen, bool fromOne = false) const {
//      int m = newDen / den;
//      int n = num * m;
//      return std::format("{}/{}", n + (fromOne ? 1 : 0), newDen);
//    }
  };
} // namespace nu


//template <>
//struct std::formatter<rosette::rat> {
//    constexpr auto parse(std::format_parse_context& ctx) {
//        return ctx.begin();
//    }
//
//    auto format(const rosette::rat& o, std::format_context& ctx) const {
//        if (o.num == 0) {
//            return std::format_to(ctx.out(), "0r");
//        }
//       auto whole = o.num / o.den;
//       if (whole > 0) {
//           if (o.num % o.den == 0) {
//               return std::format_to(ctx.out(),"{}r", whole);
//           }
//           auto part = rosette::rat(o.num % o.den, o.den);
//           return std::format_to(ctx.out(),"{} + {}/{}r", whole, part.num, part.den);
//       } else {
//           return std::format_to(ctx.out(),"{}/{}r", o.num, o.den);
//       }
//    }
//};
