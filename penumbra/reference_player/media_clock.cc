#include "penumbra/reference_player/media_clock.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

namespace penumbra {
namespace {

constexpr int64_t kResyncThresholdUs = 60'000;
constexpr double kMaxCorrectionRate = 0.0025;

int64_t Clamp(int64_t value) {
  return std::clamp(
      value,
      MediaTime::FromMicroseconds(std::numeric_limits<int64_t>::min() + 2)
          .InMicroseconds(),
      MediaTime::FromMicroseconds(std::numeric_limits<int64_t>::max() - 1)
          .InMicroseconds());
}

int64_t SaturatingDifference(int64_t a, int64_t b) {
  if (b < 0 && a > std::numeric_limits<int64_t>::max() + b) {
    return std::numeric_limits<int64_t>::max();
  }
  if (b > 0 && a < std::numeric_limits<int64_t>::min() + b) {
    return std::numeric_limits<int64_t>::min();
  }
  return a - b;
}

int64_t SaturatingSum(int64_t a, int64_t b) {
  if (b > 0 && a > std::numeric_limits<int64_t>::max() - b) {
    return std::numeric_limits<int64_t>::max();
  }
  if (b < 0 && a < std::numeric_limits<int64_t>::min() - b) {
    return std::numeric_limits<int64_t>::min();
  }
  return a + b;
}

int64_t ApplyCompensationChange(int64_t position, int64_t from, int64_t to) {
  if ((position < 0 && from > 0) || (position > 0 && from < 0)) {
    return Clamp(SaturatingDifference(position + from, to));
  }
  if ((position < 0 && to < 0) || (position > 0 && to > 0)) {
    return Clamp(SaturatingSum(position - to, from));
  }
  return Clamp(SaturatingDifference(SaturatingSum(position, from), to));
}

uint64_t Elapsed(int64_t now, int64_t then) {
  return now > then ? static_cast<uint64_t>(now) - static_cast<uint64_t>(then)
                    : 0;
}

int64_t AddCorrection(int64_t position, int64_t correction) {
  constexpr int64_t kMax = std::numeric_limits<int64_t>::max() - 1;
  constexpr int64_t kMin = std::numeric_limits<int64_t>::min() + 2;
  if (correction > 0 && position > kMax - correction) {
    return kMax;
  }
  if (correction < 0 && position < kMin - correction) {
    return kMin;
  }
  return Clamp(position + correction);
}

int64_t CorrectionLimit(uint64_t elapsed, double rate) {
  if (elapsed == 0) {
    return 0;
  }
  const long double limit =
      static_cast<long double>(elapsed) * rate * kMaxCorrectionRate;
  if (limit >= 0x1p63L) {
    return std::numeric_limits<int64_t>::max();
  }
  return static_cast<int64_t>(limit);
}

int64_t Advance(int64_t position, uint64_t elapsed_us, double rate) {
  if (elapsed_us == 0) {
    return Clamp(position);
  }
  const long double amount = static_cast<long double>(elapsed_us) * rate;
  constexpr int64_t kMax = std::numeric_limits<int64_t>::max() - 1;
  constexpr int64_t kMin = std::numeric_limits<int64_t>::min() + 2;
  constexpr long double kSignedRange = 0x1p63L;
  if (amount >= kSignedRange) {
    if (position >= 0 || amount >= 2 * kSignedRange) {
      return kMax;
    }
    const int64_t base = position - std::numeric_limits<int64_t>::min();
    const auto remainder = static_cast<int64_t>(amount - kSignedRange);
    return remainder > kMax - base ? kMax : base + remainder;
  }
  if (amount <= -kSignedRange) {
    return kMin;
  }
  const auto delta = static_cast<int64_t>(amount);
  if (delta > 0 && position > kMax - delta) {
    return kMax;
  }
  if (delta < 0 && position < kMin - delta) {
    return kMin;
  }
  return Clamp(position + delta);
}

}

MediaClock::MediaClock() = default;

int64_t MediaClock::CompensationAt(const State& state, int64_t monotonic_us) {
  if (state.slew_duration_us <= 0) {
    return SaturatingSum(state.latency_us, state.offset_us);
  }
  const uint64_t elapsed = Elapsed(monotonic_us, state.slew_start_us);
  if (std::cmp_greater_equal(elapsed, state.slew_duration_us)) {
    return state.slew_to_us;
  }
  constexpr uint64_t kSignBit = uint64_t{1} << 63;
  const uint64_t from = std::bit_cast<uint64_t>(state.slew_from_us) ^ kSignBit;
  const uint64_t to = std::bit_cast<uint64_t>(state.slew_to_us) ^ kSignBit;
  const uint64_t distance = from < to ? to - from : from - to;
  const long double scaled = static_cast<long double>(distance) *
                             static_cast<long double>(elapsed) /
                             static_cast<long double>(state.slew_duration_us);
  const uint64_t step = scaled >= 0x1p64L
                            ? distance
                            : std::min(distance, static_cast<uint64_t>(scaled));
  const uint64_t result = from < to ? from + step : from - step;
  return std::bit_cast<int64_t>(result ^ kSignBit);
}

MediaClock::State MediaClock::ReadState() const {
  State state;
  for (;;) {
    const uint64_t before = sequence_.load(std::memory_order_acquire);
    if ((before & 1U) != 0U) {
      continue;
    }
    state.anchor_monotonic_us =
        anchor_monotonic_us_.load(std::memory_order_relaxed);
    state.anchor_media_us = anchor_media_us_.load(std::memory_order_relaxed);
    state.last_media_us = last_media_us_.load(std::memory_order_relaxed);
    state.audio_media_us = audio_media_us_.load(std::memory_order_relaxed);
    state.audio_observed_us =
        audio_observed_us_.load(std::memory_order_relaxed);
    state.latency_us = latency_us_.load(std::memory_order_relaxed);
    state.offset_us = offset_us_.load(std::memory_order_relaxed);
    state.slew_start_us = slew_start_us_.load(std::memory_order_relaxed);
    state.slew_duration_us = slew_duration_us_.load(std::memory_order_relaxed);
    state.slew_from_us = slew_from_us_.load(std::memory_order_relaxed);
    state.slew_to_us = slew_to_us_.load(std::memory_order_relaxed);
    state.playback_rate = playback_rate_.load(std::memory_order_relaxed);
    state.resample_ratio = resample_ratio_.load(std::memory_order_relaxed);
    state.audio_active = audio_active_.load(std::memory_order_relaxed);
    state.holding_for_audio =
        holding_for_audio_.load(std::memory_order_relaxed);
    state.paused = paused_.load(std::memory_order_relaxed);
    if (before == sequence_.load(std::memory_order_acquire)) {
      return state;
    }
  }
}

void MediaClock::WriteState(const State& state) {
  sequence_.fetch_add(1, std::memory_order_acq_rel);
  anchor_monotonic_us_.store(state.anchor_monotonic_us,
                             std::memory_order_relaxed);
  anchor_media_us_.store(state.anchor_media_us, std::memory_order_relaxed);
  last_media_us_.store(std::max(last_media_us_.load(std::memory_order_relaxed),
                                state.last_media_us),
                       std::memory_order_relaxed);
  audio_media_us_.store(state.audio_media_us, std::memory_order_relaxed);
  audio_observed_us_.store(state.audio_observed_us, std::memory_order_relaxed);
  latency_us_.store(state.latency_us, std::memory_order_relaxed);
  offset_us_.store(state.offset_us, std::memory_order_relaxed);
  slew_start_us_.store(state.slew_start_us, std::memory_order_relaxed);
  slew_duration_us_.store(state.slew_duration_us, std::memory_order_relaxed);
  slew_from_us_.store(state.slew_from_us, std::memory_order_relaxed);
  slew_to_us_.store(state.slew_to_us, std::memory_order_relaxed);
  playback_rate_.store(state.playback_rate, std::memory_order_relaxed);
  resample_ratio_.store(state.resample_ratio, std::memory_order_relaxed);
  audio_active_.store(state.audio_active, std::memory_order_relaxed);
  holding_for_audio_.store(state.holding_for_audio, std::memory_order_relaxed);
  paused_.store(state.paused, std::memory_order_relaxed);
  sequence_.fetch_add(1, std::memory_order_release);
}

void MediaClock::Reanchor(State& state, int64_t monotonic_us,
                          int64_t media_us) const {
  const int64_t current = Now(monotonic_us).InMicroseconds();
  if (state.audio_active && monotonic_us >= state.audio_observed_us) {
    if (!state.paused) {
      state.audio_media_us = Advance(
          state.audio_media_us, Elapsed(monotonic_us, state.audio_observed_us),
          state.playback_rate * state.resample_ratio);
    }
    state.audio_observed_us = monotonic_us;
  }
  state.anchor_monotonic_us = monotonic_us;
  state.anchor_media_us = std::max(current, media_us);
  state.last_media_us = state.anchor_media_us;
}

void MediaClock::Reset(MediaTime position, int64_t monotonic_us) {
  const int64_t media_us = position.is_finite() ? position.InMicroseconds() : 0;
  State state = ReadState();
  state.anchor_monotonic_us = monotonic_us;
  state.anchor_media_us = media_us;
  state.last_media_us = media_us;
  state.audio_media_us = media_us;
  state.audio_observed_us = monotonic_us;
  state.latency_us = 0;
  state.offset_us = 0;
  state.slew_start_us = 0;
  state.slew_duration_us = 0;
  state.slew_from_us = 0;
  state.slew_to_us = 0;
  state.audio_active = false;
  state.holding_for_audio = false;
  state.paused = true;
  WriteState(state);
  last_media_us_.store(media_us, std::memory_order_relaxed);
}

void MediaClock::SetRate(double rate, int64_t monotonic_us) {
  if (!std::isfinite(rate) || rate < 0.0) {
    return;
  }
  State state = ReadState();
  Reanchor(state, monotonic_us, Now(monotonic_us).InMicroseconds());
  state.playback_rate = rate;
  WriteState(state);
}

void MediaClock::SetResampleRatio(double ratio, int64_t monotonic_us) {
  if (!std::isfinite(ratio) || ratio <= 0.0) {
    return;
  }
  State state = ReadState();
  Reanchor(state, monotonic_us, Now(monotonic_us).InMicroseconds());
  state.resample_ratio = ratio;
  WriteState(state);
}

void MediaClock::SetPaused(bool paused, int64_t monotonic_us) {
  State state = ReadState();
  Reanchor(state, monotonic_us, Now(monotonic_us).InMicroseconds());
  state.paused = paused;
  WriteState(state);
}

void MediaClock::SetAudioActive(bool active, int64_t monotonic_us) {
  State state = ReadState();
  Reanchor(state, monotonic_us, Now(monotonic_us).InMicroseconds());
  state.audio_active = active;
  if (!active) {
    state.holding_for_audio = false;
    state.slew_start_us = 0;
    state.slew_duration_us = 0;
  }
  WriteState(state);
}

void MediaClock::UpdateAudio(const AudioClockUpdate& update,
                             int64_t monotonic_us) {
  if (!update.media_time.is_finite()) {
    return;
  }
  State state = ReadState();
  if (update.observed_at_us < state.audio_observed_us) {
    return;
  }
  const int64_t latency = update.output_latency.is_finite()
                              ? update.output_latency.InMicroseconds()
                              : state.latency_us;
  const int64_t offset = update.audio_offset.is_finite()
                             ? update.audio_offset.InMicroseconds()
                             : state.offset_us;
  const uint64_t sample_age =
      state.paused ? 0 : Elapsed(monotonic_us, update.observed_at_us);
  const bool has_slew = state.slew_duration_us > 0;
  const auto duration = static_cast<uint64_t>(state.slew_duration_us);
  const bool slewing =
      has_slew && Elapsed(monotonic_us, state.slew_start_us) < duration;
  const bool stale_slew_update =
      has_slew &&
      Elapsed(update.observed_at_us, state.slew_start_us) < duration;
  const int64_t compensation = (slewing || stale_slew_update)
                                   ? CompensationAt(state, monotonic_us)
                                   : SaturatingSum(latency, offset);
  const int64_t raw =
      Advance(Clamp(SaturatingDifference(update.media_time.InMicroseconds(),
                                         compensation)),
              sample_age, state.playback_rate * state.resample_ratio);
  const int64_t current = Now(monotonic_us).InMicroseconds();
  const uint64_t elapsed = Elapsed(monotonic_us, state.anchor_monotonic_us);
  const int64_t difference = SaturatingDifference(raw, current);
  if (!slewing && !stale_slew_update && has_slew) {
    state.anchor_media_us = current;
    state.anchor_monotonic_us = monotonic_us;
    state.slew_start_us = 0;
    state.slew_duration_us = 0;
  }
  if (state.holding_for_audio && difference < 0) {
    state.anchor_media_us = current;
    state.anchor_monotonic_us = monotonic_us;
  } else if (!state.paused && state.playback_rate > 0.0 && !slewing &&
             (difference > kResyncThresholdUs ||
              difference < -kResyncThresholdUs)) {
    if (difference > 0) {
      state.anchor_media_us = raw;
      state.holding_for_audio = false;
    } else {
      state.anchor_media_us = current;
      state.holding_for_audio = true;
    }
    state.anchor_monotonic_us = monotonic_us;
  } else if (!state.paused && state.playback_rate > 0.0) {
    state.holding_for_audio = false;
    const int64_t correction_limit =
        CorrectionLimit(elapsed, state.playback_rate);
    const int64_t correction =
        std::clamp(difference, -correction_limit, correction_limit);
    state.anchor_media_us = AddCorrection(current, correction);
    state.anchor_monotonic_us = monotonic_us;
  }
  state.audio_media_us = update.media_time.InMicroseconds();
  state.audio_observed_us = update.observed_at_us;
  if (!slewing && !stale_slew_update) {
    state.latency_us = latency;
    state.offset_us = offset;
  }
  state.audio_active = true;
  state.last_media_us = std::max(state.last_media_us, current);
  WriteState(state);
}

void MediaClock::SlewAudioLatency(TimeDelta latency, TimeDelta audio_offset,
                                  int64_t monotonic_us, TimeDelta duration) {
  if (!latency.is_finite() || !audio_offset.is_finite() ||
      !duration.is_finite() || duration <= TimeDelta::Zero()) {
    return;
  }
  State state = ReadState();
  const int64_t now_us = Now(monotonic_us).InMicroseconds();
  const int64_t compensation = CompensationAt(state, monotonic_us);
  if (state.audio_active && !state.paused &&
      monotonic_us >= state.audio_observed_us) {
    const int64_t audible =
        Advance(Clamp(SaturatingDifference(state.audio_media_us, compensation)),
                Elapsed(monotonic_us, state.audio_observed_us),
                state.playback_rate * state.resample_ratio);
    if (SaturatingDifference(now_us, audible) > kResyncThresholdUs) {
      state.holding_for_audio = true;
    }
  }
  state.slew_start_us = monotonic_us;
  state.slew_duration_us = duration.InMicroseconds();
  state.slew_from_us = compensation;
  state.slew_to_us =
      SaturatingSum(latency.InMicroseconds(), audio_offset.InMicroseconds());
  state.latency_us = latency.InMicroseconds();
  state.offset_us = audio_offset.InMicroseconds();
  state.anchor_monotonic_us = monotonic_us;
  state.anchor_media_us = now_us;
  WriteState(state);
}

MediaTime MediaClock::Now(int64_t monotonic_us) const {
  const State state = ReadState();
  const uint64_t elapsed =
      state.paused ? 0 : Elapsed(monotonic_us, state.anchor_monotonic_us);
  int64_t clock_us = Advance(state.anchor_media_us, elapsed,
                             state.playback_rate * state.resample_ratio);
  if (state.audio_active && !state.paused && state.playback_rate > 0.0 &&
      state.slew_duration_us > 0) {
    clock_us = ApplyCompensationChange(
        clock_us, CompensationAt(state, state.anchor_monotonic_us),
        CompensationAt(state, monotonic_us));
  }
  int64_t result = clock_us;
  if (state.audio_active && !state.paused &&
      monotonic_us < state.audio_observed_us && state.holding_for_audio) {
    result = state.anchor_media_us;
  } else if (state.audio_active && !state.paused &&
             monotonic_us >= state.audio_observed_us) {
    const int64_t compensation = CompensationAt(state, monotonic_us);
    const int64_t audible =
        Advance(Clamp(SaturatingDifference(state.audio_media_us, compensation)),
                Elapsed(monotonic_us, state.audio_observed_us),
                state.playback_rate * state.resample_ratio);
    if (state.holding_for_audio) {
      result = std::min(clock_us, std::max(state.anchor_media_us, audible));
    } else {
      const int64_t difference = SaturatingDifference(audible, clock_us);
      const int64_t correction_limit =
          CorrectionLimit(elapsed, state.playback_rate);
      result = AddCorrection(clock_us, std::clamp(difference, -correction_limit,
                                                  correction_limit));
    }
  }
  result = std::max(result, state.last_media_us);
  int64_t previous = last_media_us_.load(std::memory_order_relaxed);
  while (result > previous &&
         !last_media_us_.compare_exchange_weak(previous, result,
                                               std::memory_order_relaxed)) {
  }
  return MediaTime::FromMicroseconds(std::max(result, previous));
}

double MediaClock::Rate() const {
  const State state = ReadState();
  return state.playback_rate * state.resample_ratio;
}

}
