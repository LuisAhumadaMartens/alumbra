#include "umbra/pipeline/progressive_source.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "absl/status/statusor.h"
#include "absl/time/time.h"
#include "fake_data_source.h"
#include "fake_port.h"
#include "gtest/gtest.h"
#include "penumbra/interface/encoded_sample.h"
#include "penumbra/interface/media_time.h"
#include "penumbra/interface/player.h"
#include "penumbra/interface/port_types.h"
#include "penumbra/interface/stream_info.h"
#include "penumbra/interface/task_runner.h"
#include "umbra/base/error_detail.h"
#include "umbra/base/task_runner.h"
#include "umbra/base/test_support/test_task_environment.h"
#include "umbra/base/url_redactor.h"
#include "umbra/pipeline/media_events.h"
#include "umbra/pipeline/playback_state_machine.h"
#include "umbra/pipeline/sample_source.h"

namespace umbra::pipeline {
namespace {

class RecordingSink final : public SampleSink {
 public:
  void OnOpened(SourceDescription value) override {
    description = std::move(value);
  }
  void OnOpenFailed(base::ErrorDetail value) override {
    error = std::move(value);
  }
  void OnDurationChanged(penumbra::MediaTime value) override {
    duration = value;
  }
  void OnSamples(penumbra::SeekTicket ticket, uint32_t track_id,
                 std::vector<penumbra::EncodedSample> values) override {
    static_cast<void>(ticket);
    static_cast<void>(track_id);
    samples += values.size();
  }
  void OnEndOfStream(penumbra::SeekTicket ticket, uint32_t track_id) override {
    static_cast<void>(ticket);
    static_cast<void>(track_id);
    ++eos;
  }
  void OnSourceError(base::ErrorDetail value) override {
    error = std::move(value);
  }

  std::optional<SourceDescription> description;
  std::optional<base::ErrorDetail> error;
  penumbra::MediaTime duration = penumbra::MediaTime::Unknown();
  size_t samples = 0;
  size_t eos = 0;
};

class ProgressiveSourceTest : public ::testing::Test {
 protected:
  ProgressiveSourceTest()
      : runner_(environment_.CreateSequencedTaskRunner(
            base::TaskPriority::kControl)),
        redactor_(std::make_shared<const base::UrlRedactor>()) {}

  static std::vector<uint8_t> Fixture(std::string name) {
    const std::string path =
        std::string(ALUMBRA_PROGRESSIVE_FIXTURE_DIR) + "/" + std::move(name);
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file),
            std::istreambuf_iterator<char>()};
  }

  void PlayFixture(std::string name, bool finite_duration,
                   bool expects_range_seek = false) {
    source_data_ = std::make_shared<source::test::FakeDataSource>(
        Fixture(std::move(name)), true, true, runner_);
    auto created = ProgressiveSource::Create(source_data_, runner_, redactor_);
    ASSERT_TRUE(created.ok());
    auto source = std::move(*created);
    auto sink = std::make_shared<RecordingSink>();
    ASSERT_TRUE(runner_->PostTask(
        [source = source.get(), sink] { source->Open(sink); }));
    Run();
    ASSERT_TRUE(sink->description.has_value());
    ASSERT_FALSE(sink->description->streams.empty());
    if (finite_duration) {
      EXPECT_TRUE(sink->description->duration.is_finite());
    }
    for (const penumbra::StreamConfig& stream : sink->description->streams) {
      ASSERT_TRUE(
          runner_->PostTask([source = source.get(), id = stream.info.track_id] {
            source->RequestSamples(1, id, 1000);
          }));
      Run();
    }
    EXPECT_GT(sink->samples, 0U);
    EXPECT_GT(sink->eos, 0U);
    EXPECT_FALSE(sink->error.has_value());
    if (expects_range_seek) {
      EXPECT_TRUE(std::ranges::any_of(
          source_data_->Log(), [](const source::test::ReadLogEntry& read) {
            return read.offset != 0;
          }));
    }
  }

  void Run() {
    for (size_t i = 0; i < 20; ++i) {
      source_data_->DeliverAll();
      environment_.RunUntilIdle();
    }
  }

  base::TestTaskEnvironment environment_;
  std::shared_ptr<base::SequencedTaskRunner> runner_;
  std::shared_ptr<const base::UrlRedactor> redactor_;
  std::shared_ptr<source::test::FakeDataSource> source_data_;
};

TEST_F(ProgressiveSourceTest, PlaysProgressiveMp4ToEndOfStream) {
  PlayFixture("progressive_faststart.mp4", true);
}

TEST_F(ProgressiveSourceTest, ReadsTheTailRangeForAnMp4WithTrailingMoov) {
  PlayFixture("progressive_moov_end.mp4", true, true);
}

TEST_F(ProgressiveSourceTest, PlaysWebmToEndOfStream) {
  PlayFixture("webm_vp8_vorbis.webm", false);
}

TEST_F(ProgressiveSourceTest, PlaysTransportStreamToEndOfStream) {
  PlayFixture("h264_aac.ts", false);
}

TEST_F(ProgressiveSourceTest, PlaysMp3ToEndOfStream) {
  PlayFixture("packed_mp3.mp3", false);
}

class ProgressivePortFactory final : public penumbra::PlayerFactory {
 public:
  explicit ProgressivePortFactory(
      std::shared_ptr<penumbra::ControlTaskRunner> runner)
      : port_(std::move(runner)) {}

  absl::StatusOr<penumbra::PortLimits> GetLimits() const override {
    return port_.GetLimits();
  }

  absl::StatusOr<std::unique_ptr<penumbra::Player>> CreatePlayer(
      penumbra::PlayerConfig config,
      std::shared_ptr<penumbra::PlayerCallbacks> callbacks) override {
    for (auto& stream : config.streams) {
      if (stream.info.type() == penumbra::StreamType::kAudio) {
        auto& audio = std::get<penumbra::AudioInfo>(stream.info.format);
        audio.channel_count = 2;
        audio.sample_format = penumbra::SampleFormat::kF32;
      }
    }
    return port_.CreatePlayer(std::move(config), std::move(callbacks));
  }

  penumbra::test::FakePlayer* Player() { return port_.LatestPlayer(); }

 private:
  penumbra::test::FakePort port_;
};

class ProgressivePlaybackTest : public ProgressiveSourceTest {
 protected:
  ProgressivePlaybackTest()
      : control_(std::make_shared<penumbra::test::RunnerAdapter>(runner_)),
        factory_(control_) {}

  void TearDown() override {
    EXPECT_TRUE(
        control_->PostTask([this] { machine_.reset(); }, absl::ZeroDuration())
            .ok());
    environment_.RunUntilIdle();
  }

  std::shared_ptr<penumbra::ControlTaskRunner> control_;
  ProgressivePortFactory factory_;
  std::unique_ptr<PlaybackStateMachine> machine_;
};

TEST_F(ProgressivePlaybackTest, DeliversEveryFaststartSampleToPort) {
  const auto bytes = Fixture("progressive_faststart.mp4");
  ASSERT_FALSE(bytes.empty());
  source_data_ = std::make_shared<source::test::FakeDataSource>(bytes, true,
                                                                true, runner_);
  auto created = ProgressiveSource::Create(source_data_, runner_, redactor_);
  ASSERT_TRUE(created.ok());
  auto source = std::move(*created);
  ASSERT_TRUE(control_
                  ->PostTask(
                      [this, &source] {
                        machine_ = std::make_unique<PlaybackStateMachine>(
                            factory_, control_, PlaybackStateMachine::Config{});
                        machine_->Load(std::move(source));
                      },
                      absl::ZeroDuration())
                  .ok());
  Run();
  ASSERT_NE(factory_.Player(), nullptr);
  ASSERT_FALSE(machine_->GetError().has_value());
  const auto& streams = machine_->GetSourceDescription().streams;
  ASSERT_EQ(streams.size(), 2U);
  const auto video = std::ranges::find_if(streams, [](const auto& stream) {
    return stream.info.type() == penumbra::StreamType::kVideo;
  });
  const auto audio = std::ranges::find_if(streams, [](const auto& stream) {
    return stream.info.type() == penumbra::StreamType::kAudio;
  });
  ASSERT_NE(video, streams.end());
  ASSERT_NE(audio, streams.end());
  const uint32_t video_track = video->info.track_id;
  const uint32_t audio_track = audio->info.track_id;
  bool video_done = false;
  bool audio_done = false;
  for (size_t i = 0; i < 200 && (!video_done || !audio_done); ++i) {
    ASSERT_TRUE(
        control_
            ->PostTask(
                [this, video_track, audio_track, &video_done, &audio_done] {
                  if (!video_done) {
                    video_done =
                        !factory_.Player()->RequestData(video_track, 8).ok();
                  }
                  if (!audio_done) {
                    audio_done =
                        !factory_.Player()->RequestData(audio_track, 16).ok();
                  }
                },
                absl::ZeroDuration())
            .ok());
    Run();
    ASSERT_NE(factory_.Player(), nullptr);
    ASSERT_FALSE(machine_->GetError().has_value());
  }
  const auto& samples = factory_.Player()->Samples();
  EXPECT_EQ(std::ranges::count_if(samples,
                                  [video_track](const auto& sample) {
                                    return sample.track_id == video_track;
                                  }),
            50);
  EXPECT_EQ(std::ranges::count_if(samples,
                                  [audio_track](const auto& sample) {
                                    return sample.track_id == audio_track;
                                  }),
            88);
  EXPECT_EQ(machine_->GetNetworkState(), NetworkState::kIdle);
}

}
}
