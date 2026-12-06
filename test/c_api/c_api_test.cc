#include "umbra/c_api/c_api.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "absl/status/status.h"
#include "absl/status/statusor.h"
#include "absl/time/time.h"
#include "fake_port.h"
#include "gtest/gtest.h"
#ifdef LUX_C_API_DESKTOP_PLAYBACK
#include "penumbra/desktop/desktop_port.h"
#include "penumbra/interface/components.h"
#include "umbra/base/task_runner.h"
#include "umbra/base/test_support/test_task_environment.h"
#endif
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
#ifdef LUX_C_API_DESKTOP_PLAYBACK
#include "umbra/source/file_url.h"
#endif

extern "C" int RunCConsumerBegin(void);
extern "C" int RunCConsumerFinish(void);
extern "C" int RunCLegacyConfig(void);
extern "C" int RunCPlaybackStart(const char* source, lux_handle* player);
extern "C" int RunCPlaybackPoll(lux_handle player, uint8_t* ended_event,
                                uint8_t* error_event, uint8_t* ended_state,
                                double* duration, double* current_time);
extern "C" int RunCPlaybackFinish(lux_handle player);

namespace {

#ifdef LUX_C_API_DESKTOP_PLAYBACK
struct PlaybackConsumption {
  std::atomic<std::size_t> audio_bytes = 0;
  std::atomic<std::size_t> non_silent_samples = 0;
};

class CApiAudioSink final : public penumbra::AudioSink {
 public:
  explicit CApiAudioSink(std::shared_ptr<PlaybackConsumption> consumption)
      : consumption_(std::move(consumption)) {}
  CApiAudioSink(const CApiAudioSink&) = delete;
  CApiAudioSink& operator=(const CApiAudioSink&) = delete;
  CApiAudioSink(CApiAudioSink&&) = delete;
  CApiAudioSink& operator=(CApiAudioSink&&) = delete;

  ~CApiAudioSink() override { static_cast<void>(Stop()); }

  absl::Status Start(penumbra::AudioInfo format,
                     std::shared_ptr<penumbra::AudioSource> audio) override {
    if (audio == nullptr || worker_.joinable() ||
        format.sample_format != penumbra::SampleFormat::kF32 ||
        format.channel_count <= 0) {
      return absl::InvalidArgumentError("invalid test audio source");
    }
    audio_ = std::move(audio);
    stopping_.store(false);
    worker_ = std::thread([this] {
      std::vector<uint8_t> buffer(8192);
      while (!stopping_.load()) {
        const std::size_t bytes_read = audio_->Read(buffer);
        consumption_->audio_bytes.fetch_add(bytes_read);
        const std::span<const uint8_t> samples(buffer.data(), bytes_read);
        for (std::size_t offset = 0; offset + sizeof(float) <= bytes_read;
             offset += sizeof(float)) {
          float sample = 0.0F;
          std::memcpy(&sample, samples.subspan(offset, sizeof(sample)).data(),
                      sizeof(sample));
          if (std::isfinite(sample) && std::abs(sample) > 1e-6F) {
            consumption_->non_silent_samples.fetch_add(1);
          }
        }
        if (bytes_read == 0) {
          std::this_thread::yield();
        }
      }
    });
    return absl::OkStatus();
  }

  absl::StatusOr<penumbra::TimeDelta> GetOutputLatency() const override {
    return penumbra::TimeDelta::Zero();
  }

  absl::Status Stop() override {
    stopping_.store(true);
    if (worker_.joinable()) {
      worker_.join();
    }
    audio_.reset();
    return absl::OkStatus();
  }

 private:
  std::shared_ptr<PlaybackConsumption> consumption_;
  std::shared_ptr<penumbra::AudioSource> audio_;
  std::atomic<bool> stopping_ = false;
  std::thread worker_;
};

class DesktopAudioSinkFactoryReset final {
 public:
  DesktopAudioSinkFactoryReset() = default;
  DesktopAudioSinkFactoryReset(const DesktopAudioSinkFactoryReset&) = delete;
  DesktopAudioSinkFactoryReset& operator=(const DesktopAudioSinkFactoryReset&) =
      delete;

  ~DesktopAudioSinkFactoryReset() {
    penumbra::desktop::SetDefaultAudioSinkFactoryForTesting({});
    umbra::c_api::testing::SetPlayerCreator({});
  }
};
#endif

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

class CApiTextCueTest : public ::testing::Test {
 protected:
  void SetUp() override {
    umbra::c_api::testing::SetPlayerCreator(
        [this](umbra::player::PlayerOptions options) {
          auto control = std::make_shared<OptionsRunner>(options);
          port_ = std::make_shared<penumbra::test::FakePort>(control);
          umbra::player::internal::PlayerDependencies dependencies;
          dependencies.factory = BorrowFactory(*port_);
          dependencies.capabilities = BorrowCapabilities(*port_);
          auto player = umbra::player::internal::PlayerAccess::Create(
              std::move(options), control, std::move(dependencies));
          player_ = player.get();
          return player;
        });
    lux_player_config config{};
    config.struct_size = sizeof(config);
    ASSERT_EQ(lux_player_create(&config, &handle_), LUX_STATUS_OK);
    ASSERT_EQ(lux_player_add_text_track(handle_, LUX_TEXT_TRACK_SUBTITLES,
                                        "English", 7, "en", 2, &track_),
              LUX_STATUS_OK);
    text_track_ = player_->text_tracks().item(0);
    ASSERT_NE(text_track_, nullptr);
  }

  void TearDown() override {
    if (handle_ != 0) {
      EXPECT_EQ(lux_player_destroy(handle_), LUX_STATUS_OK);
    }
    umbra::c_api::testing::SetPlayerCreator({});
  }

  std::shared_ptr<penumbra::test::FakePort> port_;
  umbra::player::Player* player_ = nullptr;
  std::shared_ptr<umbra::player::TextTrack> text_track_;
  lux_handle handle_ = 0;
  lux_track_handle track_ = 0;
};

TEST_F(CApiTextCueTest, CopiesOrderedCueMetadataAndTextWithoutOwningCues) {
  umbra::player::TextCue later;
  later.id = UINT64_MAX;
  later.start_time = 1.25;
  later.end_time = 3.5;
  umbra::player::StyledTextRun first_run;
  first_run.text = "Hé";
  first_run.bold = true;
  umbra::player::StyledTextRun second_run;
  second_run.text = std::string("\0\nworld", 7);
  second_run.italic = true;
  later.runs = {std::move(first_run), std::move(second_run)};
  ASSERT_TRUE(text_track_->AddCue(std::move(later)));
  umbra::player::TextCue earlier;
  earlier.id = 42;
  earlier.start_time = 0.5;
  earlier.end_time = 2.0;
  ASSERT_TRUE(text_track_->AddCue(std::move(earlier)));
  text_track_->Update(1.25);
  size_t count = 99;
  EXPECT_EQ(lux_text_track_active_cue_count(track_, &count), LUX_STATUS_OK);
  EXPECT_EQ(count, 0U);
  ASSERT_EQ(lux_text_track_set_mode(track_, LUX_TEXT_TRACK_HIDDEN),
            LUX_STATUS_OK);
  EXPECT_EQ(lux_text_track_active_cue_count(track_, &count), LUX_STATUS_OK);
  ASSERT_EQ(count, 2U);
  lux_text_cue cue{};
  cue.struct_size = sizeof(cue);
  size_t size = 0;
  ASSERT_EQ(lux_text_track_active_cue_at(track_, 0, &cue, nullptr, &size),
            LUX_STATUS_OK);
  EXPECT_EQ(cue.id, 42U);
  EXPECT_DOUBLE_EQ(cue.start_time, 0.5);
  EXPECT_DOUBLE_EQ(cue.end_time, 2.0);
  EXPECT_EQ(size, 0U);
  ASSERT_EQ(lux_text_track_active_cue_at(track_, 1, &cue, nullptr, &size),
            LUX_STATUS_BUFFER_TOO_SMALL);
  EXPECT_EQ(cue.id, UINT64_MAX);
  EXPECT_DOUBLE_EQ(cue.start_time, 1.25);
  EXPECT_DOUBLE_EQ(cue.end_time, 3.5);
  const std::string expected = std::string("Hé") + std::string("\0\nworld", 7);
  ASSERT_EQ(size, expected.size());
  std::vector<char> text(size + 1, '!');
  size_t capacity = size - 1;
  EXPECT_EQ(
      lux_text_track_active_cue_at(track_, 1, &cue, text.data(), &capacity),
      LUX_STATUS_BUFFER_TOO_SMALL);
  EXPECT_EQ(capacity, size);
  EXPECT_EQ(text, std::vector<char>(size + 1, '!'));
  capacity = size;
  ASSERT_EQ(
      lux_text_track_active_cue_at(track_, 1, &cue, text.data(), &capacity),
      LUX_STATUS_OK);
  EXPECT_EQ(std::string(text.data(), capacity), expected);
  EXPECT_EQ(text.back(), '!');
  text_track_->Update(2.0);
  ASSERT_EQ(lux_text_track_active_cue_count(track_, &count), LUX_STATUS_OK);
  EXPECT_EQ(count, 1U);
  text_track_->Update(3.5);
  EXPECT_EQ(lux_text_track_active_cue_count(track_, &count), LUX_STATUS_OK);
  EXPECT_EQ(count, 0U);
  text_track_->Update(2.0);
  text_track_->RemoveCue(UINT64_MAX);
  EXPECT_EQ(lux_text_track_active_cue_count(track_, &count), LUX_STATUS_OK);
  EXPECT_EQ(count, 0U);
  ASSERT_EQ(lux_text_track_release(track_), LUX_STATUS_OK);
  ASSERT_EQ(lux_player_destroy(handle_), LUX_STATUS_OK);
  handle_ = 0;
  EXPECT_EQ(std::string(text.data(), capacity), expected);
  EXPECT_EQ(cue.id, UINT64_MAX);
}

TEST_F(CApiTextCueTest, RejectsInvalidOutputsHandlesAndWrongThreads) {
  umbra::player::TextCue value;
  value.id = 9;
  value.end_time = 2.0;
  umbra::player::StyledTextRun run;
  run.text = "cue";
  value.runs = {std::move(run)};
  ASSERT_TRUE(text_track_->AddCue(std::move(value)));
  ASSERT_EQ(lux_text_track_set_mode(track_, LUX_TEXT_TRACK_SHOWING),
            LUX_STATUS_OK);
  lux_text_cue cue{};
  cue.struct_size = sizeof(cue);
  cue.id = 123;
  size_t size = 0;
  size_t count = 123;
  EXPECT_EQ(lux_text_track_active_cue_count(0, &count),
            LUX_STATUS_INVALID_HANDLE);
  EXPECT_EQ(count, 123U);
  EXPECT_EQ(lux_text_track_active_cue_count(track_, nullptr),
            LUX_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(lux_text_track_active_cue_at(track_, 1, &cue, nullptr, &size),
            LUX_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(lux_text_track_active_cue_at(track_, 0, nullptr, nullptr, &size),
            LUX_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(lux_text_track_active_cue_at(track_, 0, &cue, nullptr, nullptr),
            LUX_STATUS_INVALID_ARGUMENT);
  cue.struct_size = sizeof(cue) - 1;
  EXPECT_EQ(lux_text_track_active_cue_at(track_, 0, &cue, nullptr, &size),
            LUX_STATUS_INVALID_ARGUMENT);
  cue.struct_size = sizeof(cue);
  size = 1;
  EXPECT_EQ(lux_text_track_active_cue_at(track_, 0, &cue, nullptr, &size),
            LUX_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(size, 1U);
  size = 0;
  lux_status count_status = LUX_STATUS_OK;
  lux_status cue_status = LUX_STATUS_OK;
  std::thread other([&] {
    count_status = lux_text_track_active_cue_count(track_, &count);
    cue_status = lux_text_track_active_cue_at(track_, 0, &cue, nullptr, &size);
  });
  other.join();
  EXPECT_EQ(count_status, LUX_STATUS_WRONG_THREAD);
  EXPECT_EQ(cue_status, LUX_STATUS_WRONG_THREAD);
  EXPECT_EQ(cue.id, 123U);
  EXPECT_EQ(size, 0U);
  EXPECT_EQ(count, 123U);
  struct ExtendedCue {
    lux_text_cue cue;
    uint64_t trailing;
  } extended{};
  extended.cue.struct_size = sizeof(extended);
  extended.trailing = 456;
  EXPECT_EQ(
      lux_text_track_active_cue_at(track_, 0, &extended.cue, nullptr, &size),
      LUX_STATUS_BUFFER_TOO_SMALL);
  EXPECT_EQ(extended.cue.struct_size, sizeof(extended));
  EXPECT_EQ(extended.trailing, 456U);
  EXPECT_EQ(extended.cue.id, 9U);
  ASSERT_EQ(lux_text_track_release(track_), LUX_STATUS_OK);
  EXPECT_EQ(lux_text_track_active_cue_count(track_, &count),
            LUX_STATUS_INVALID_HANDLE);
  EXPECT_EQ(lux_text_track_active_cue_at(track_, 0, &cue, nullptr, &size),
            LUX_STATUS_INVALID_HANDLE);
  lux_track_handle another = 0;
  ASSERT_EQ(lux_player_text_track_at(handle_, 0, &another), LUX_STATUS_OK);
  ASSERT_EQ(lux_text_track_active_cue_count(another, &count), LUX_STATUS_OK);
  EXPECT_EQ(count, 1U);
  ASSERT_EQ(lux_player_destroy(handle_), LUX_STATUS_OK);
  handle_ = 0;
  EXPECT_EQ(lux_text_track_active_cue_count(another, &count),
            LUX_STATUS_INVALID_HANDLE);
  EXPECT_EQ(lux_text_track_active_cue_at(another, 0, &cue, nullptr, &size),
            LUX_STATUS_INVALID_HANDLE);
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

#ifdef LUX_C_API_DESKTOP_PLAYBACK
TEST(CApiConsumerTest, ReadsNonSilentPcmFromProgressiveFileAtEos) {
  umbra::base::TestTaskEnvironment environment;
  const auto runner = environment.CreateSequencedTaskRunner(
      umbra::base::TaskPriority::kControl);
  const auto consumption = std::make_shared<PlaybackConsumption>();
  const DesktopAudioSinkFactoryReset reset_sink;
  penumbra::desktop::SetDefaultAudioSinkFactoryForTesting([consumption] {
    return absl::StatusOr<std::unique_ptr<penumbra::AudioSink>>(
        std::make_unique<CApiAudioSink>(consumption));
  });
  umbra::c_api::testing::SetPlayerCreator(
      [runner](umbra::player::PlayerOptions options) {
        options.preroll_ms = 100;
        options.post_task = [runner](std::function<void()> task,
                                     std::chrono::microseconds delay) {
          static_cast<void>(runner->PostDelayedTask(
              std::move(task), absl::Microseconds(delay.count())));
        };
        options.runs_on_sequence = [runner] {
          return runner->RunsTasksInCurrentSequence();
        };
        return umbra::player::Player::Create(std::move(options));
      });

  const std::filesystem::path fixture =
      std::filesystem::path(LUX_PROGRESSIVE_FIXTURE_DIR) /
      "progressive_faststart.mp4";
  const auto source = umbra::source::FileUrlFromPath(
      std::filesystem::absolute(fixture).string());
  ASSERT_TRUE(source.ok()) << source.status();
  const auto run_on_sequence = [&environment,
                                &runner](std::function<void()> task) {
    EXPECT_TRUE(runner->PostTask(std::move(task)));
    environment.RunUntilIdle();
  };
  int start_status = 1;
  lux_handle player = 0;
  run_on_sequence(
      [&] { start_status = RunCPlaybackStart(source->c_str(), &player); });
  ASSERT_EQ(start_status, 0);

  uint8_t ended_event = 0;
  uint8_t error_event = 0;
  uint8_t ended_state = 0;
  double duration = 0.0;
  double current_time = 0.0;
  int poll_status = 0;
  for (std::size_t index = 0;
       index < 100000 &&
       (ended_event == 0 || consumption->non_silent_samples.load() == 0) &&
       poll_status == 0 && error_event == 0;
       ++index) {
    environment.FastForwardBy(absl::Milliseconds(10));
    uint8_t observed_ended = 0;
    uint8_t observed_error = 0;
    run_on_sequence([&] {
      poll_status = RunCPlaybackPoll(player, &observed_ended, &observed_error,
                                     &ended_state, &duration, &current_time);
    });
    ended_event |= observed_ended;
    error_event |= observed_error;
    if (poll_status != 0 || error_event != 0) {
      break;
    }
    std::this_thread::yield();
  }
  int finish_status = 1;
  run_on_sequence([&] { finish_status = RunCPlaybackFinish(player); });

  EXPECT_EQ(poll_status, 0);
  EXPECT_EQ(finish_status, 0);
  EXPECT_EQ(error_event, 0);
  EXPECT_NE(ended_event, 0);
  EXPECT_EQ(ended_state, 1);
  EXPECT_GT(duration, 0.0);
  EXPECT_GT(current_time, 0.0);
  EXPECT_GT(consumption->audio_bytes.load(), 0U);
  EXPECT_GT(consumption->non_silent_samples.load(), 0U);
}
#endif

}
