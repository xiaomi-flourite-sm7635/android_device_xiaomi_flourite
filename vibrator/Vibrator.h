// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <aidl/android/hardware/vibrator/BnVibrator.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

#include "SihDevice.h"

namespace flourite {

namespace vib = aidl::android::hardware::vibrator;
using Callback = std::shared_ptr<vib::IVibratorCallback>;
using Status = ndk::ScopedAStatus;

class Vibrator final : public vib::BnVibrator {
  public:
    explicit Vibrator(android::base::unique_fd fd);
    ~Vibrator() override;

    Status getCapabilities(int32_t* result) override;
    Status off() override;
    Status on(int32_t timeoutMs, const Callback& callback) override;
    Status perform(vib::Effect effect, vib::EffectStrength strength, const Callback& callback,
                   int32_t* durationMs) override;
    Status getSupportedEffects(std::vector<vib::Effect>* result) override;
    Status setAmplitude(float amplitude) override;
    Status setExternalControl(bool) override;
    Status getCompositionDelayMax(int32_t* result) override;
    Status getCompositionSizeMax(int32_t* result) override;
    Status getSupportedPrimitives(std::vector<vib::CompositePrimitive>* result) override;
    Status getPrimitiveDuration(vib::CompositePrimitive primitive, int32_t* durationMs) override;
    Status compose(const std::vector<vib::CompositeEffect>& effects,
                   const Callback& callback) override;
    Status getSupportedAlwaysOnEffects(std::vector<vib::Effect>* result) override;
    Status alwaysOnEnable(int32_t, vib::Effect, vib::EffectStrength) override;
    Status alwaysOnDisable(int32_t) override;

  private:
    using Clock = std::chrono::steady_clock;
    struct Step {
        int delayMs;
        int16_t wave;
        int gain;
        int durationMs;
    };
    Status start(std::deque<Step> steps, const Callback& callback);
    bool advanceLocked();
    void run();

    SihDevice device_;
    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<Step> steps_;
    Clock::time_point deadline_;
    Callback callback_;
    bool running_ = false;
    bool continuous_ = false;
    bool exiting_ = false;
    int gain_ = 128;
    std::thread worker_;
};

}  // namespace flourite
