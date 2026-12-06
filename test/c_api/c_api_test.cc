#include "umbra/c_api/c_api.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include "absl/status/status.h"
#include "absl/time/time.h"
#include "fake_port.h"
#include "gtest/gtest.h"
#include "penumbra/interface/media_time.h"
#include "penumbra/interface/player.h"
#include "penumbra/interface/port_types.h"
#include "penumbra/interface/rational.h"
#include "penumbra/interface/stream_info.h"
#include "penumbra/interface/task_runner.h"
#include "umbra/c_api/abi.h"
#include "umbra/c_api/testing.h"
#include "umbra/pipeline/cmcd_options.h"
#include "umbra/pipeline/sample_source.h"
#include "umbra/player/player.h"
#include "umbra/player/player_access.h"
#include "umbra/player/source_router.h"
#include "umbra/player/text_track.h"

extern "C" int RunCConsumerBegin(void);
extern "C" int RunCConsumerFinish(void);
extern "C" int RunCLegacyConfig(void);

namespace {

class OptionsRunner final : public penumbra::ControlTaskRunner {
 public:
  explicit OptionsRunner(umbra::player::PlayerOptions& options)
      : post_task_(options.post_task),
        runs_on_sequence_(options.runs_on_sequence) {}

  absl::Status PostTask(Task task, absl::Duration delay) override {
    auto task_ptr = std::make_shared<Task>(std::move(task));
    post_task_([task_ptr] { std::move (*task_ptr)(); },
               absl::ToChronoMicroseconds(delay));
    return absl::OkStatus();
  }

  [[nodiscard]] bool RunsTasksInCurrentSequence() const override {
    return !runs_on_sequence_ || runs_on_sequence_();
  }

 private:
  std::function<void(std::function<void()>, std::chrono::microseconds)>
      post_task_;
  std::function<bool()> runs_on_sequence_;
};

class FakeSource final : public umbra::pipeline::SampleSource {
 public:
  void Open(std::shared_ptr<umbra::pipeline::SampleSink> sink) override {
    umbra::pipeline::SourceDescription description;
    description.duration = penumbra::MediaTime::FromMilliseconds(3000);
    penumbra::StreamConfig stream;
    stream.info.track_id = 7;
    stream.info.codec = penumbra::CodecId::kH264;
    stream.info.codec_string = "avc1.64001f";
    stream.info.time_base = penumbra::Rational::Of(1, 1000);
    penumbra::VideoInfo video;
    video.coded_width = 640;
    video.coded_height = 360;
    video.display_width = 640;
    video.display_height = 360;
    stream.info.format = video;
    description.streams.push_back(std::move(stream));
    sink->OnOpened(std::move(description));
  }

  void RequestSamples(penumbra::SeekTicket ticket, uint32_t track_id,
                      size_t max_samples) override {
    static_cast<void>(ticket);
    static_cast<void>(track_id);
    static_cast<void>(max_samples);
  }
  [[nodiscard]] umbra::pipeline::SeekPoint ResolveSeek(
      penumbra::MediaTime position,
      [[maybe_unused]] umbra::pipeline::SeekMode mode,
      [[maybe_unused]] umbra::pipeline::FastSeekSnap snap) const override {
    return {.presentation_time = position, .decode_time = position};
  }
  void Seek(penumbra::SeekTicket ticket,
            penumbra::MediaTime position) override {
    static_cast<void>(ticket);
    static_cast<void>(position);
  }
  void Close() override {}
};

std::shared_ptr<penumbra::PlayerFactory> BorrowFactory(
    penumbra::test::FakePort& port) {
  return {std::shared_ptr<void>(),
          static_cast<penumbra::PlayerFactory*>(&port)};
}

std::shared_ptr<penumbra::CapabilityProvider> BorrowCapabilities(
    penumbra::test::FakePort& port) {
  return {std::shared_ptr<void>(),
          static_cast<penumbra::CapabilityProvider*>(&port)};
}

TEST(CApiConsumerTest, HeadlessConfigIsOptionalAndPropagated) {
  std::shared_ptr<penumbra::test::FakePort> port;
  std::vector<bool> headless_values;
  struct ResetCreator {
    ResetCreator() = default;
    ResetCreator(const ResetCreator&) = delete;
    ResetCreator& operator=(const ResetCreator&) = delete;
    ResetCreator(ResetCreator&&) = delete;
    ResetCreator& operator=(ResetCreator&&) = delete;
    ~ResetCreator() { umbra::c_api::testing::SetPlayerCreator({}); }
  };
  const ResetCreator reset_creator;
  umbra::c_api::testing::SetPlayerCreator(
      [&port, &headless_values](umbra::player::PlayerOptions options) {
        headless_values.push_back(options.headless);
        auto control = std::make_shared<OptionsRunner>(options);
        port = std::make_shared<penumbra::test::FakePort>(control);
        umbra::player::internal::PlayerDependencies dependencies;
        dependencies.factory = BorrowFactory(*port);
        dependencies.capabilities = BorrowCapabilities(*port);
        return umbra::player::internal::PlayerAccess::Create(
            std::move(options), control, std::move(dependencies));
      });

  EXPECT_EQ(RunCLegacyConfig(), 0);
  ASSERT_EQ(headless_values.size(), 1U);
  EXPECT_FALSE(headless_values.back());

  lux_player_config config{};
  config.headless = 2;
  for (std::size_t size = offsetof(lux_player_config, headless);
       size < offsetof(lux_player_config, headless) + sizeof(config.headless);
       ++size) {
    config.struct_size = static_cast<uint32_t>(size);
    lux_handle player = 0;
    ASSERT_EQ(lux_player_create(&config, &player), LUX_STATUS_OK);
    ASSERT_NE(player, 0U);
    EXPECT_FALSE(headless_values.back());
    EXPECT_EQ(lux_player_destroy(player), LUX_STATUS_OK);
  }

  config.struct_size = static_cast<uint32_t>(
      offsetof(lux_player_config, headless) + sizeof(config.headless));
  lux_handle player = 123;
  const auto count = headless_values.size();
  EXPECT_EQ(lux_player_create(&config, &player), LUX_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(player, 0U);
  EXPECT_EQ(headless_values.size(), count);

  for (const uint32_t value : {0U, 1U}) {
    config.headless = value;
    player = 0;
    ASSERT_EQ(lux_player_create(&config, &player), LUX_STATUS_OK);
    ASSERT_NE(player, 0U);
    EXPECT_EQ(headless_values.back(), value == 1U);
    EXPECT_EQ(lux_player_destroy(player), LUX_STATUS_OK);
  }
}

TEST(CApiConsumerTest, DrivesFakePortAndReadsSettingsAndErrors) {
  std::shared_ptr<penumbra::test::FakePort> port;
  umbra::player::Player* player = nullptr;
  umbra::c_api::testing::SetPlayerCreator(
      [&port, &player](umbra::player::PlayerOptions options) {
        auto control = std::make_shared<OptionsRunner>(options);
        port = std::make_shared<penumbra::test::FakePort>(control);
        umbra::player::internal::PlayerDependencies dependencies;
        dependencies.factory = BorrowFactory(*port);
        dependencies.capabilities = BorrowCapabilities(*port);
        dependencies.resolve_source =
            [](std::string_view, umbra::player::TextTrackList*,
               const umbra::player::internal::TextTrackRoutingOptions&,
               const std::vector<std::string>&, bool,
               umbra::pipeline::CmcdOptions,
               std::size_t) -> std::unique_ptr<umbra::pipeline::SampleSource> {
          return std::make_unique<FakeSource>();
        };
        auto created = umbra::player::internal::PlayerAccess::Create(
            std::move(options), control, std::move(dependencies));
        EXPECT_FALSE(
            created->settings()
                .Set("player.events.timeupdate_interval_ms", std::int64_t{250})
                .has_value());
        player = created.get();
        return created;
      });

  EXPECT_EQ(RunCConsumerBegin(), 0);
  ASSERT_NE(player, nullptr);
  const auto interval =
      player->settings().Get("player.events.timeupdate_interval_ms");
  ASSERT_TRUE(interval.has_value());
  EXPECT_EQ(std::get<std::int64_t>(*interval), 100);
  EXPECT_FALSE(
      player->settings()
          .Set("player.events.timeupdate_interval_ms", std::int64_t{200})
          .has_value());
  EXPECT_EQ(std::get<std::int64_t>(*player->settings().Get(
                "player.events.timeupdate_interval_ms")),
            100);
  ASSERT_NE(port, nullptr);
  ASSERT_GE(port->PlayersCreated(), 1U);
  ASSERT_NE(port->LatestPlayer(), nullptr);
  ASSERT_FALSE(port->LatestPlayer()->Seeks().empty());
  ASSERT_TRUE(
      port->LatestPlayer()
          ->ReportError({.status = absl::InternalError("fake port failure"),
                         .category = penumbra::PortErrorCategory::kPlatform,
                         .recovery = penumbra::RecoveryHint::kFatal})
          .ok());
  EXPECT_EQ(RunCConsumerFinish(), 0);
  EXPECT_EQ(port->ActivePlayers(), 0U);
  umbra::c_api::testing::SetPlayerCreator({});
}

}
