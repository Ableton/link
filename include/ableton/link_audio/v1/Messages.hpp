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

#include <ableton/discovery/Payload.hpp>
#include <ableton/link/NodeId.hpp>
#include <array>
#include <string>

namespace ableton
{
namespace link_audio
{
namespace v1
{

// To define the maximum message size, we need to consider the maximum transmission unit
// (MTU) of the network and the IP and UDP header sizes. To avoid fragmentation, the
// message size should be smaller than the MTU. For IPv4 ethernet networks the standard is
// 1500 bytes and for IPv6 it's 1280 bytes. The IPv4 header can be extended to 60 bytes
// while the IPv6 header is fixed at 40 bytes. The UPD header's size is 8 bytes.
static constexpr std::size_t kMaxMessageSize = 1200;
static constexpr std::size_t kHeaderSize = 24;
static constexpr std::size_t kMaxPayloadSize = kMaxMessageSize - kHeaderSize;
static constexpr std::size_t kMaxNameSize = 256;
// Received time-to-live values are clamped to this many seconds
static constexpr std::uint8_t kMaxTtl = 10;
// Upper bound on the bookkeeping that peers can populate.
static constexpr std::size_t kMaxChannels = 1024;

// Truncate to at most maxBytes without cutting a UTF-8 sequence in half.
inline std::string truncateUtf8(std::string s, const std::size_t maxBytes)
{
  if (s.size() > maxBytes)
  {
    auto cut = maxBytes;
    while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80)
    {
      --cut;
    }
    s.resize(cut);
  }
  return s;
}

inline std::string sanitizeReceivedName(std::string name)
{
  name = truncateUtf8(std::move(name), kMaxNameSize);
  for (auto& c : name)
  {
    const auto byte = static_cast<unsigned char>(c);
    if (byte < 0x20 || byte == 0x7f)
    {
      c = ' ';
    }
  }
  return name;
}
// Utility typedef for an array of bytes of maximum message size
using MessageBuffer = std::array<uint8_t, v1::kMaxMessageSize>;

using MessageType = uint8_t;
using SessionGroupId = uint16_t;

const MessageType kInvalid = 0;
const MessageType kPeerAnnouncement = 1;
const MessageType kChannelByes = 2;
const MessageType kPong = 3;
const MessageType kChannelRequest = 4;
const MessageType kStopChannelRequest = 5;
const MessageType kAudioBuffer = 6;

struct MessageHeader
{
  MessageType messageType;
  uint8_t ttl;
  SessionGroupId groupId;
  link::NodeId ident;

  friend std::uint32_t sizeInByteStream(const MessageHeader& header)
  {
    return discovery::sizeInByteStream(header.messageType)
           + discovery::sizeInByteStream(header.ttl)
           + discovery::sizeInByteStream(header.groupId)
           + discovery::sizeInByteStream(header.ident);
  }

  template <typename It>
  friend It toNetworkByteStream(const MessageHeader& header, It out)
  {
    return discovery::toNetworkByteStream(
      header.ident,
      discovery::toNetworkByteStream(
        header.groupId,
        discovery::toNetworkByteStream(
          header.ttl,
          discovery::toNetworkByteStream(header.messageType, std::move(out)))));
  }

  template <typename It>
  static std::pair<MessageHeader, It> fromNetworkByteStream(It begin, const It end)
  {
    using namespace std;

    MessageHeader header;
    tie(header.messageType, begin) =
      discovery::Deserialize<decltype(header.messageType)>::fromNetworkByteStream(
        begin, end);
    tie(header.ttl, begin) =
      discovery::Deserialize<decltype(header.ttl)>::fromNetworkByteStream(begin, end);
    tie(header.groupId, begin) =
      discovery::Deserialize<decltype(header.groupId)>::fromNetworkByteStream(begin, end);
    tie(header.ident, begin) =
      discovery::Deserialize<decltype(header.ident)>::fromNetworkByteStream(begin, end);

    return make_pair(std::move(header), std::move(begin));
  }
};

namespace detail
{

// Types that are only used in the sending/parsing of messages, not
// publicly exposed.
using ProtocolHeader = std::array<char, 8>;
const ProtocolHeader kProtocolHeader = {{'c', 'h', 'n', 'n', 'l', 's', 'v', 1}};

// Must have at least kMaxMessageSize bytes available in the output stream
template <typename Payload, typename It>
It encodeMessage(link::NodeId from,
                 const uint8_t ttl,
                 const MessageType messageType,
                 const Payload& payload,
                 It out)
{
  using namespace std;
  const MessageHeader header = {messageType, ttl, 0, std::move(from)};
  const auto messageSize =
    kProtocolHeader.size() + sizeInByteStream(header) + sizeInByteStream(payload);

  if (messageSize <= kMaxMessageSize)
  {
    return toNetworkByteStream(
      payload,
      toNetworkByteStream(
        header, copy(begin(kProtocolHeader), end(kProtocolHeader), std::move(out))));
  }
  else
  {
    throw range_error("Exceeded maximum message size");
  }
}

} // namespace detail

template <typename Payload, typename It>
It audioBufferMessage(link::NodeId from, const Payload& payload, It out)
{
  return detail::encodeMessage(std::move(from), 0, kAudioBuffer, payload, std::move(out));
}

template <typename It>
std::pair<MessageHeader, It> parseMessageHeader(It bytesBegin, const It bytesEnd)
{
  using namespace std;
  using ItDiff = typename iterator_traits<It>::difference_type;

  MessageHeader header = {};
  const auto protocolHeaderSize = discovery::sizeInByteStream(detail::kProtocolHeader);
  const auto minMessageSize =
    static_cast<ItDiff>(protocolHeaderSize + sizeInByteStream(header));

  // If there are enough bytes in the stream to make a header and if
  // the first bytes in the stream are the protocol header, then
  // proceed to parse the stream.
  if (distance(bytesBegin, bytesEnd) >= minMessageSize
      && equal(begin(detail::kProtocolHeader), end(detail::kProtocolHeader), bytesBegin))
  {
    tie(header, bytesBegin) =
      MessageHeader::fromNetworkByteStream(bytesBegin + protocolHeaderSize, bytesEnd);
  }
  return make_pair(std::move(header), std::move(bytesBegin));
}

} // namespace v1
} // namespace link_audio
} // namespace ableton
