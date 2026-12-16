/* Copyright 2023, Ableton AG, Berlin. All rights reserved.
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

#include <ableton/platforms/asio/AsioWrapper.hpp>

namespace ableton
{
namespace discovery
{

using IpAddress = ::asio::ip::address;
using IpAddressV4 = ::asio::ip::address_v4;
using IpAddressV6 = ::asio::ip::address_v6;
using UdpSocket = ::asio::ip::udp::socket;
using UdpEndpoint = ::asio::ip::udp::endpoint;

template <typename... Args>
inline IpAddress makeAddress(Args&&... args)
{
  return ::asio::ip::make_address(std::forward<Args>(args)...);
}

template <typename AsioAddrType>
AsioAddrType makeAddressFromBytes(const char* pAddr)
{
  using namespace std;
  typename AsioAddrType::bytes_type bytes;
  copy(pAddr, pAddr + bytes.size(), begin(bytes));
  return AsioAddrType{bytes};
}

template <typename AsioAddrType>
AsioAddrType makeAddressFromBytes(const char* pAddr, uint32_t scopeId)
{
  using namespace std;
  typename AsioAddrType::bytes_type bytes;
  copy(pAddr, pAddr + bytes.size(), begin(bytes));
  return AsioAddrType{bytes, scopeId};
}

inline bool sameAddressIgnoringScope(const IpAddress& lhs, const IpAddress& rhs)
{
  if (lhs.is_v4() && rhs.is_v4())
  {
    return lhs.to_v4() == rhs.to_v4();
  }
  if (lhs.is_v6() && rhs.is_v6())
  {
    return lhs.to_v6().to_bytes() == rhs.to_v6().to_bytes();
  }
  return false;
}

inline bool sameEndpointIgnoringScope(const UdpEndpoint& lhs, const UdpEndpoint& rhs)
{
  return lhs.port() == rhs.port()
         && sameAddressIgnoringScope(lhs.address(), rhs.address());
}

} // namespace discovery
} // namespace ableton
