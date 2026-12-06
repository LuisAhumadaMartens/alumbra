#include "penumbra/desktop/desktop_port.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "absl/status/status.h"
#include "absl/time/time.h"
#include "gtest/gtest.h"
#include "http_test_server.h"
#include "penumbra/desktop/av_sync_capture.h"
#include "penumbra/interface/decoder_types.h"
#include "penumbra/interface/interface.h"
#include "penumbra/interface/media_time.h"
#include "penumbra/interface/player.h"
#include "penumbra/interface/port.h"
#include "penumbra/interface/port_types.h"
#include "penumbra/interface/rational.h"
#include "penumbra/interface/stream_info.h"
#include "penumbra/interface/stream_provider.h"
#include "penumbra/interface/task_runner.h"

namespace penumbra::desktop {
namespace {

DesktopPortOptions HeadlessOptions() {
  DesktopPortOptions options;
  options.headless = true;
  return options;
}

class TestPlayerCallbacks final : public PlayerCallbacks {
 public:
  absl::Status OnEvent(PlayerEvent event) override {
    static_cast<void>(event);
    return absl::OkStatus();
  }
};

class TestByteStreamCallbacks final : public ByteStreamCallbacks {
 public:
  explicit TestByteStreamCallbacks(absl::Status error_result)
      : error_result_(std::move(error_result)) {}

  absl::Status OnOpen([[maybe_unused]] ByteStreamInfo info) override {
    const std::scoped_lock lock(mutex_);
    ++opens_;
    return absl::OkStatus();
  }
  absl::Status OnData([[maybe_unused]] ByteStreamChunk chunk) override {
    const std::scoped_lock lock(mutex_);
    ++chunks_;
    return absl::OkStatus();
  }
  absl::Status OnEnd() override {
    const std::scoped_lock lock(mutex_);
    ++ends_;
    condition_.notify_all();
    return absl::OkStatus();
  }
  absl::Status OnError(absl::Status error) override {
    const std::scoped_lock lock(mutex_);
    errors_.push_back(std::move(error));
    condition_.notify_all();
    return error_result_;
  }

  bool WaitForError() {
    std::unique_lock lock(mutex_);
    return condition_.wait_for(lock, std::chrono::seconds(3),
                               [this] { return !errors_.empty(); });
  }

  bool WaitForEnd() {
    std::unique_lock lock(mutex_);
    return condition_.wait_for(lock, std::chrono::seconds(3),
                               [this] { return ends_ != 0; });
  }

  void ExpectOnlyError(absl::StatusCode code) {
    const std::scoped_lock lock(mutex_);
    EXPECT_EQ(opens_, 0);
    EXPECT_EQ(chunks_, 0);
    EXPECT_EQ(ends_, 0);
    ASSERT_EQ(errors_.size(), 1U);
    EXPECT_EQ(errors_[0].code(), code);
  }

  void ExpectSuccess() {
    const std::scoped_lock lock(mutex_);
    EXPECT_EQ(opens_, 1);
    EXPECT_GT(chunks_, 0);
    EXPECT_EQ(ends_, 1);
    EXPECT_TRUE(errors_.empty());
  }

 private:
  std::mutex mutex_;
  std::condition_variable condition_;
  int opens_ = 0;
  int chunks_ = 0;
  int ends_ = 0;
  std::vector<absl::Status> errors_;
  absl::Status error_result_;
};

TEST(DesktopPortTest, HttpErrorStopsBodyWhileStreamIsRetained) {
  for (const auto& [status, code, callback_failure] :
       std::vector<std::tuple<int, absl::StatusCode, bool>>{
           {404, absl::StatusCode::kNotFound, false},
           {410, absl::StatusCode::kNotFound, false},
           {503, absl::StatusCode::kUnavailable, false},
           {503, absl::StatusCode::kUnavailable, true}}) {
    SCOPED_TRACE(status);
    SCOPED_TRACE(callback_failure);
    std::atomic<bool> stop = false;
    std::mutex mutex;
    std::condition_variable condition;
    bool disconnected = false;
    auto server = test::HttpTestServer::Start(
        false,
        [&](test::ServerConnection& connection, const test::ServerRequest&) {
          if (!test::SendHead(connection, status, {})) {
            return;
          }
          while (!stop.load()) {
            if (!connection.Write("error body")) {
              const std::scoped_lock lock(mutex);
              disconnected = true;
              condition.notify_all();
              return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
          }
        });
    ASSERT_TRUE(server.ok()) << server.status();
    auto port = CreatePort(HeadlessOptions());
    ASSERT_TRUE(port.ok()) << port.status();
    auto callbacks = std::make_shared<TestByteStreamCallbacks>(
        callback_failure ? absl::InternalError("callback failed")
                         : absl::OkStatus());
    ByteStreamRequest request;
    request.url = (*server)->BaseUrl() + "/error";
    auto stream =
        (*port)->ByteStreamProviders()[1]->Open(std::move(request), callbacks);
    ASSERT_TRUE(stream.ok()) << stream.status();
    EXPECT_TRUE(callbacks->WaitForError());
    {
      std::unique_lock lock(mutex);
      EXPECT_TRUE(condition.wait_for(lock, std::chrono::seconds(3),
                                     [&] { return disconnected; }));
    }
    stop = true;
    (*server)->Stop();
    callbacks->ExpectOnlyError(code);
  }
}

TEST(DesktopPortTest, HttpByteStreamDeliversSuccessAndEmptyError) {
  for (const int status : {200, 404}) {
    SCOPED_TRACE(status);
    auto server = test::HttpTestServer::Start(
        false, [status](test::ServerConnection& connection,
                        const test::ServerRequest&) {
          test::SendResponse(connection, status, {},
                             status == 200 ? "body" : "");
        });
    ASSERT_TRUE(server.ok()) << server.status();
    auto port = CreatePort(HeadlessOptions());
    ASSERT_TRUE(port.ok()) << port.status();
    auto callbacks =
        std::make_shared<TestByteStreamCallbacks>(absl::OkStatus());
    ByteStreamRequest request;
    request.url = (*server)->BaseUrl() + "/test";
    auto stream =
        (*port)->ByteStreamProviders()[1]->Open(std::move(request), callbacks);
    ASSERT_TRUE(stream.ok()) << stream.status();
    if (status == 200) {
      ASSERT_TRUE(callbacks->WaitForEnd());
      callbacks->ExpectSuccess();
    } else {
      ASSERT_TRUE(callbacks->WaitForError());
      (*server)->Stop();
      callbacks->ExpectOnlyError(absl::StatusCode::kNotFound);
    }
  }
}

absl::Status CreateVideoPlayer(DesktopPortOptions options,
                               DecoderSettings incoming) {
  auto port = CreatePort(std::move(options));
  if (!port.ok()) {
    return port.status();
  }
  auto runner = (*port)->CreateTaskRunner(TaskPriority::kControl,
                                          BlockingPolicy::kNonBlocking);
  if (!runner.ok()) {
    return runner.status();
  }
  StreamConfig stream;
  stream.info.track_id = 1;
  stream.info.codec = CodecId::kH264;
  stream.info.codec_string = "avc1.64001e";
  stream.info.time_base = Rational::Of(1, 90000);
  VideoInfo video;
  video.coded_width = 16;
  video.coded_height = 16;
  video.display_width = 16;
  video.display_height = 16;
  stream.info.format = video;
  PlayerConfig config;
  config.streams = {stream};
  config.decoder = std::move(incoming);

  std::promise<absl::Status> result;
  auto future = result.get_future();
  auto posted = (*runner)->PostTask(
      [&port, config = std::move(config),
       result = std::move(result)]() mutable {
        auto player = (*port)->CreatePlayer(
            std::move(config), std::make_shared<TestPlayerCallbacks>());
        if (!player.ok()) {
          result.set_value(player.status());
          return;
        }
        auto status = (*player)->Stop();
        player->reset();
        result.set_value(std::move(status));
      },
      absl::ZeroDuration());
  if (!posted.ok()) {
    return posted;
  }
  return future.get();
}

TEST(DesktopPortTest, CreatesHeadlessPortWithCurrentContractVersion) {
  auto port = CreatePort(HeadlessOptions());
  ASSERT_TRUE(port.ok()) << port.status();
  auto limits = (*port)->GetLimits();
  ASSERT_TRUE(limits.ok()) << limits.status();
  EXPECT_EQ(limits->api_version, kApiVersion);
  EXPECT_EQ(limits->max_players, 1U);
}

TEST(DesktopPortTest, CapturePresentationClockUsesPlaybackRate) {
  const auto elapsed = std::chrono::seconds(4);
  EXPECT_EQ(AvSyncCapture(0.5).PlaybackMediaTime(elapsed),
            MediaTime::FromSeconds(2));
  EXPECT_EQ(AvSyncCapture(2.0).PlaybackMediaTime(elapsed),
            MediaTime::FromSeconds(8));
}

TEST(DesktopPortTest, ExposesFileAndHttpByteStreamProviders) {
  auto port = CreatePort(HeadlessOptions());
  ASSERT_TRUE(port.ok()) << port.status();
  const auto providers = (*port)->ByteStreamProviders();
  ASSERT_EQ(providers.size(), 2U);
  EXPECT_EQ(providers[0]->Schemes(), (std::vector<std::string>{"file"}));
  EXPECT_EQ(providers[1]->Schemes(),
            (std::vector<std::string>{"http", "https"}));
  EXPECT_TRUE((*port)->ElementaryStreamProviders().empty());
}

TEST(DesktopPortTest, ExposesFallbackDemuxerProvider) {
  auto port = CreatePort(HeadlessOptions());
  ASSERT_TRUE(port.ok()) << port.status();
  const auto probe = (*port)->ProbeFallbackDemuxer({}, "");
  ASSERT_TRUE(probe.ok()) << probe.status();
  EXPECT_FALSE(probe->supported);
}

TEST(DesktopPortTest, RunsPostedTasksOnItsTaskRunnerSequence) {
  auto port = CreatePort(HeadlessOptions());
  ASSERT_TRUE(port.ok()) << port.status();
  std::mutex mutex;
  std::condition_variable condition;
  bool completed = false;
  bool on_sequence = false;
  auto runner = (*port)->CreateTaskRunner(TaskPriority::kControl,
                                          BlockingPolicy::kNonBlocking);
  ASSERT_TRUE(runner.ok()) << runner.status();
  ASSERT_TRUE((*runner)
                  ->PostTask(
                      [&] {
                        {
                          const std::scoped_lock lock(mutex);
                          completed = true;
                          on_sequence = (*runner)->RunsTasksInCurrentSequence();
                          condition.notify_one();
                        }
                      },
                      absl::ZeroDuration())
                  .ok());
  std::unique_lock lock(mutex);
  condition.wait(lock, [&] { return completed; });
  EXPECT_TRUE(on_sequence);
}

TEST(DesktopPortTest, ReturnsConfiguredBufferBudgets) {
  BufferBudgets expected;
  expected.video_max_bytes = 32U * 1024U * 1024U;
  expected.audio_max_bytes = 4U * 1024U * 1024U;
  DesktopPortOptions options = HeadlessOptions();
  options.buffer_budgets = expected;
  auto port = CreatePort(std::move(options));
  ASSERT_TRUE(port.ok()) << port.status();
  const BufferBudgets actual = (*port)->GetBufferBudgets();
  EXPECT_EQ(actual.video_max_bytes, expected.video_max_bytes);
  EXPECT_EQ(actual.audio_max_bytes, expected.audio_max_bytes);
}

TEST(DesktopPortTest, CombinesOptionAndIncomingDecoderExclusions) {
  DesktopPortOptions options = HeadlessOptions();
  options.decoder_settings.blocklist_extra_decoders = {"ffmpeg.h264:vp9"};
  DecoderSettings incoming;
  incoming.blocklist_extra_decoders = {"ffmpeg.h264:vp9"};
  EXPECT_TRUE(CreateVideoPlayer(options, incoming).ok());

  options.decoder_settings.blocklist_extra_decoders = {"ffmpeg.h264:h264"};
  auto status = CreateVideoPlayer(options, incoming);
  EXPECT_EQ(status.code(), absl::StatusCode::kUnimplemented);
  EXPECT_EQ(status.message(),
            "no decoder remains after filtering for the stream");

  options.decoder_settings.blocklist_extra_decoders = {"ffmpeg.h264:vp9"};
  incoming.blocklist_extra_decoders = {"ffmpeg.h264:h264"};
  status = CreateVideoPlayer(options, incoming);
  EXPECT_EQ(status.code(), absl::StatusCode::kUnimplemented);
  EXPECT_EQ(status.message(),
            "no decoder remains after filtering for the stream");
}

TEST(DesktopPortTest,
     KeepsOptionHardwarePreferenceInsteadOfIncomingPreference) {
  DesktopPortOptions options = HeadlessOptions();
  DecoderSettings incoming;
  incoming.prefer_hardware = HardwarePreference::kAlways;
  EXPECT_TRUE(CreateVideoPlayer(options, incoming).ok());

  options.decoder_settings.prefer_hardware = HardwarePreference::kAlways;
  incoming.prefer_hardware = HardwarePreference::kNever;
  const auto status = CreateVideoPlayer(options, incoming);
  EXPECT_EQ(status.code(), absl::StatusCode::kUnimplemented);
  EXPECT_EQ(status.message(),
            "no decoder remains after filtering for the stream");
}

}
}
