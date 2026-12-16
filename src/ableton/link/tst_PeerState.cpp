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

#include <ableton/discovery/AsioTypes.hpp>
#include <ableton/link/NodeId.hpp>
#include <ableton/link/PeerState.hpp>
#include <ableton/link/StartStopState.hpp>
#include <ableton/link/Timeline.hpp>
#include <ableton/platforms/stl/Random.hpp>
#include <ableton/test/CatchWrapper.hpp>

namespace ableton
{
namespace link
{

TEST_CASE("PeerState")
{
  auto nodeId = NodeId::random<platforms::stl::Random>();
  const auto timeline = Timeline{Tempo{60.}, Beats{1.}, std::chrono::microseconds{100}};
  const auto startStop =
    StartStopState{true, Beats{1234.}, std::chrono::microseconds{5678}};
  const auto nodeState = NodeState{
    nodeId,
    nodeId,
    timeline,
    startStop,
    ArrangementTimeline{Beats{42.}, Beats{40.}, std::chrono::microseconds{6789}}};

  SECTION("V4RoundtripByteStreamEncoding")
  {
    PeerState state{nodeState,
                    discovery::UdpEndpoint({discovery::makeAddress("123.123.1.2"), 6780}),
                    {}};

    const auto payload = toPayload(state);
    std::vector<std::uint8_t> bytes(sizeInByteStream(payload));
    const auto end = toNetworkByteStream(payload, begin(bytes));

    const auto result = PeerState::fromPayload(nodeId, bytes.begin(), end);
    CHECK(state == result);
  }

  SECTION("V6RoundtripByteStreamEncoding")
  {
    PeerState state{nodeState,
                    discovery::UdpEndpoint({discovery::makeAddress("fe80::8080"), 6780}),
                    {}};

    const auto payload = toPayload(state);
    std::vector<std::uint8_t> bytes(sizeInByteStream(payload));
    const auto end = toNetworkByteStream(payload, begin(bytes));

    const auto result = PeerState::fromPayload(nodeId, bytes.begin(), end);
    CHECK(state == result);
  }

  SECTION("V4EndpointsMustMatchSourceAddress")
  {
    const auto from = discovery::UdpEndpoint{discovery::makeAddress("10.0.0.7"), 40000};
    PeerState state{
      nodeState, discovery::UdpEndpoint({discovery::makeAddress("10.0.0.7"), 6780}), {}};
    CHECK(isPeerStateFromSource(state, from));

    state.audioEndpoint = discovery::UdpEndpoint({discovery::makeAddress("10.0.0.7"), 1});
    CHECK(isPeerStateFromSource(state, from));

    state.audioEndpoint = discovery::UdpEndpoint({discovery::makeAddress("10.0.0.8"), 1});
    CHECK(!isPeerStateFromSource(state, from));

    state.audioEndpoint = std::nullopt;
    state.measurementEndpoint =
      discovery::UdpEndpoint({discovery::makeAddress("198.51.100.9"), 6780});
    CHECK(!isPeerStateFromSource(state, from));
  }

  SECTION("V6EndpointsMustMatchSourceAddressIgnoringScope")
  {
    const auto from =
      discovery::UdpEndpoint{discovery::makeAddress("fe80::8080%3"), 40000};
    PeerState state{nodeState,
                    discovery::UdpEndpoint({discovery::makeAddress("fe80::8080"), 6780}),
                    {}};
    CHECK(isPeerStateFromSource(state, from));

    state.measurementEndpoint =
      discovery::UdpEndpoint({discovery::makeAddress("fe80::8081"), 6780});
    CHECK(!isPeerStateFromSource(state, from));

    // Address family must match as well
    state.measurementEndpoint =
      discovery::UdpEndpoint({discovery::makeAddress("10.0.0.7"), 6780});
    CHECK(!isPeerStateFromSource(state, from));
  }
}

} // namespace link
} // namespace ableton
