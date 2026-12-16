/* Copyright 2016, Ableton AG, Berlin. All rights reserved.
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

#include <ableton/discovery/Payload.hpp>
#include <ableton/discovery/test/Socket.hpp>
#include <ableton/link/Measurement.hpp>
#include <ableton/link/MeasurementService.hpp>
#include <ableton/link/SessionId.hpp>
#include <ableton/link/v1/Messages.hpp>
#include <ableton/platforms/stl/Random.hpp>
#include <ableton/test/CatchWrapper.hpp>
#include <ableton/util/test/IoService.hpp>
#include <array>
#include <optional>
#include <stdexcept>

namespace ableton
{
namespace link
{
namespace
{

struct MockClock
{
  std::chrono::microseconds micros() const { return std::chrono::microseconds{4}; }
};

struct MockIoContext
{
  template <std::size_t BufferSize>
  using Socket = discovery::test::Socket;

  template <std::size_t BufferSize>
  Socket<BufferSize> openUnicastSocket(const discovery::IpAddress&)
  {
    return Socket<BufferSize>(mIo);
  }

  using Timer = util::test::Timer;

  Timer makeTimer() { return {}; }

  using Log = util::NullLog;

  Log log() const { return {}; }

  template <typename Handler>
  void async(Handler handler)
  {
    handler();
  }

  ableton::util::test::IoService mIo;
};

struct TFixture
{
  TFixture()
    : mIo(MockIoContext{})
    , mSocket(mIo.openUnicastSocket<512>({}))
    , mMeasurement(
        mStateQuery(),
        [](std::vector<double>) {},
        {},
        MockClock{},
        util::Injected<MockIoContext>(mIo),
        mSocket)
  {
    listen();
  }

  discovery::test::Socket socket() const { return mMeasurement.mpImpl->mSocket; }

  struct StateQuery
  {
    StateQuery()
    {
      using Random = ableton::platforms::stl::Random;
      mState.nodeState.sessionId = NodeId::random<Random>();
      mState.measurementEndpoint =
        discovery::UdpEndpoint(discovery::makeAddress("127.0.0.1"), 9999);
    }

    PeerState operator()() const { return mState; }
    PeerState mState;
  };

  template <typename It>
  void dispatch(const discovery::UdpEndpoint& from,
                const It messageBegin,
                const It messageEnd)
  {
    mMeasurement(from, messageBegin, messageEnd);
    listen();
  }

  void listen()
  {
    mSocket.receive([&](const auto& from, const auto messageBegin, const auto messageEnd)
                    { dispatch(from, messageBegin, messageEnd); });
  }

  MockIoContext mIo;
  discovery::test::Socket mSocket;
  StateQuery mStateQuery;
  Measurement<MockClock, MockIoContext> mMeasurement;
};

PeerState makePeerStateWithMeasurementEndpoint(discovery::UdpEndpoint endpoint)
{
  using Random = ableton::platforms::stl::Random;
  auto state = PeerState{};
  state.nodeState.nodeId = NodeId::random<Random>();
  state.nodeState.sessionId = NodeId::random<Random>();
  state.measurementEndpoint = std::move(endpoint);
  return state;
}

} // anonymous namespace

TEST_CASE("PeerMeasurement")
{
  using Micros = std::chrono::microseconds;
  TFixture fixture;
  const auto endpoint = fixture.mStateQuery.mState.measurementEndpoint;

  SECTION("SendPingsOnConstruction")
  {
    CHECK(1 == fixture.socket().sentMessages.size());

    const auto messageBuffer = fixture.socket().sentMessages[0].first;
    const auto result =
      v1::parseMessageHeader(std::begin(messageBuffer), std::end(messageBuffer));
    const auto& header = result.first;

    std::chrono::microseconds gt{0};
    std::chrono::microseconds ht{0};
    discovery::parsePayload<GHostTime, HostTime>(
      result.second,
      std::end(messageBuffer),
      [&gt](GHostTime ghostTime) { gt = ghostTime.time; },
      [&ht](HostTime hostTime) { ht = hostTime.time; });

    CHECK(v1::kPing == header.messageType);
    CHECK(std::chrono::microseconds{4} == ht);
    CHECK(std::chrono::microseconds{0} == gt);
  }

  SECTION("ReceiveInitPong")
  {
    const auto id = SessionMembership{fixture.mStateQuery.mState.nodeState.sessionId};
    const auto ht = HostTime{Micros(0)};
    const auto gt = GHostTime{Micros(0)};
    const auto payload = discovery::makePayload(id, gt, ht);

    v1::MessageBuffer buffer;
    const auto msgBegin = std::begin(buffer);
    const auto msgEnd = v1::pongMessage(payload, msgBegin);

    fixture.socket().incomingMessage(endpoint, msgBegin, msgEnd);

    CHECK(2 == fixture.socket().sentMessages.size());
    CHECK(0 == fixture.mMeasurement.mpImpl->mData.size());
  }

  SECTION("ReceivePong")
  {
    const auto id = SessionMembership{fixture.mStateQuery.mState.nodeState.sessionId};
    const auto ht = HostTime{Micros(2)};
    const auto gt = GHostTime{Micros(3)};
    const auto pgt = PrevGHostTime{Micros(1)};
    const auto payload = discovery::makePayload(id, gt, ht, pgt);

    v1::MessageBuffer buffer;
    const auto msgBegin = std::begin(buffer);
    const auto msgEnd = v1::pongMessage(payload, msgBegin);

    fixture.socket().incomingMessage(endpoint, msgBegin, msgEnd);

    CHECK(2 == fixture.socket().sentMessages.size());
    CHECK(2 == fixture.mMeasurement.mpImpl->mData.size());
  }

  SECTION("IgnorePongFromUnexpectedEndpoint")
  {
    const auto id = SessionMembership{fixture.mStateQuery.mState.nodeState.sessionId};
    const auto ht = HostTime{Micros(2)};
    const auto gt = GHostTime{Micros(3)};
    const auto pgt = PrevGHostTime{Micros(1)};
    const auto payload = discovery::makePayload(id, gt, ht, pgt);

    v1::MessageBuffer buffer;
    const auto msgBegin = std::begin(buffer);
    const auto msgEnd = v1::pongMessage(payload, msgBegin);

    fixture.socket().incomingMessage(
      discovery::UdpEndpoint(discovery::makeAddress("127.0.0.1"), 7777),
      msgBegin,
      msgEnd);
    fixture.socket().incomingMessage(
      discovery::UdpEndpoint(discovery::makeAddress("10.0.0.1"), 9999), msgBegin, msgEnd);

    CHECK(1 == fixture.socket().sentMessages.size());
    CHECK(0 == fixture.mMeasurement.mpImpl->mData.size());
  }
}

TEST_CASE("PeerMeasurement | IPv6EndpointOnIPv4GatewayIsRejected")
{
  MockIoContext io;
  auto socket = io.openUnicastSocket<512>({});
  const auto state = makePeerStateWithMeasurementEndpoint(
    discovery::UdpEndpoint(discovery::makeAddress("::1"), 9999));

  CHECK_THROWS_AS((Measurement<MockClock, MockIoContext>(
                    state,
                    [](std::vector<double>) {},
                    discovery::makeAddress("10.0.0.1"),
                    MockClock{},
                    util::Injected<MockIoContext>(io),
                    socket)),
                  std::runtime_error);
  CHECK(socket.sentMessages.empty());
}

TEST_CASE("MeasurementService | IPv6EndpointOnIPv4GatewayFailsMeasurement")
{
  MockIoContext io;
  MeasurementService<MockClock, MockIoContext&> service(
    {}, {}, GhostXForm{}, MockClock{}, util::injectRef(io));

  REQUIRE(service.endpoint().address().is_v4());

  const auto state = makePeerStateWithMeasurementEndpoint(
    discovery::UdpEndpoint(discovery::makeAddress("::1"), 9999));

  std::optional<GhostXForm> result;
  CHECK_NOTHROW(service.measurePeer(state, [&](GhostXForm xform) { result = xform; }));
  REQUIRE(result.has_value());
  CHECK(GhostXForm{} == *result);
}

} // namespace link
} // namespace ableton
