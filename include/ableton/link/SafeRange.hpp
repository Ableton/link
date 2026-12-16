/* Copyright 2025, Ableton AG, Berlin. All rights reserved.
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 *  If you would like to incorporate Link into a proprietary software application,
 *  please contact <link-devs@ableton.com>.
 */

#pragma once

#include <cstdint>
#include <stdexcept>

namespace ableton
{
namespace link
{

// Time and beat values received from the network are combined with local
// values in 64 bit integer arithmetic (Timeline::toBeats, GhostXForm, ...)
// and converted through double. Values near the int64 limits overflow those
// computations, which is undefined behaviour and hands garbage to the
// application. Legitimate values are many orders of magnitude smaller:
// 2^52 microseconds is about 142 years, 2^52 microbeats about 4.5e9 beats.
constexpr std::int64_t kMaxSafeMagnitude = INT64_C(1) << 52;

inline void checkSafeMagnitude(const std::int64_t value, const char* what)
{
  if (value > kMaxSafeMagnitude || value < -kMaxSafeMagnitude)
  {
    throw std::range_error(what);
  }
}

} // namespace link
} // namespace ableton
