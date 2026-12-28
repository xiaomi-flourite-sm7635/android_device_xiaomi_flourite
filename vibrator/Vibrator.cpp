// SPDX-License-Identifier: Apache-2.0
#include "Vibrator.h"

#include <android-base/logging.h>

#include <cerrno>
#include <cmath>
#include <utility>

namespace flourite {
namespace {

using vib::CompositePrimitive;
using vib::Effect;
using vib::EffectStrength;
using Ms = std::chrono::milliseconds;

constexpr int kMaxDelayMs = 1000;
constexpr int kMaxSteps = 32;
constexpr int16_t kContinuous = -2;
constexpr int16_t kSilence = -1;

// Zero-based SIH6887 RAM indices in aw8697_haptic.bin. Slots 5 and 7
// contain 243 and 254 samples, versus 443 for the default wave (slot 0).
// The driver reports 20 ms per pulse for all the slots used here.
constexpr int kPulseMs = 20;
struct Pulse {
    int16_t wave;
    int peak;
};
constexpr Pulse kClick{7, 120};
constexpr Pulse kTick{5, 96};
constexpr Pulse kHeavy{2, 128};
constexpr Pulse kTexture{5, 72};
constexpr Pulse kThud{0, 112};
constexpr Pulse kPop{6, 112};

struct EffectEntry {
    Effect effect;
    Pulse pulse;
};
constexpr EffectEntry kEffects[] = {
    {Effect::CLICK, kClick},       {Effect::DOUBLE_CLICK, kClick},   {Effect::TICK, kTick},
    {Effect::HEAVY_CLICK, kHeavy}, {Effect::TEXTURE_TICK, kTexture}, {Effect::THUD, kThud},
    {Effect::POP, kPop},
};

struct Primitive {
    CompositePrimitive id;
    Pulse pulse;
    int count = 1;
    bool falling = false;
};

constexpr Primitive kPrimitives[] = {
    {CompositePrimitive::NOOP, {kSilence, 0}},
    {CompositePrimitive::CLICK, kClick},
    {CompositePrimitive::LIGHT_TICK, kTick},
    {CompositePrimitive::THUD, kThud},
    {CompositePrimitive::QUICK_RISE, kClick, 3},
    {CompositePrimitive::SLOW_RISE, kClick, 6},
    {CompositePrimitive::QUICK_FALL, kClick, 3, true},
};

const Primitive* lookup(CompositePrimitive primitive) {
    for (const auto& entry : kPrimitives) {
        if (primitive == entry.id) return &entry;
    }
    return nullptr;
}

int scaled(int peak, float scale) {
    // Scale within the driver's usable 30..128 range, including the minimum
    // perceptible level specified by AIDL for a primitive with scale zero.
    return 30 + std::lround((peak - 30) * scale);
}

Status unsupported() {
    return Status::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
}

Status invalid() {
    return Status::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
}

Status ioError() {
    return Status::fromServiceSpecificError(EIO);
}

void complete(const Callback& callback) {
    if (callback && !callback->onComplete().isOk()) LOG(WARNING) << "Vibration callback failed";
}

}  // namespace

Vibrator::Vibrator(android::base::unique_fd fd)
    : device_(std::move(fd)), worker_(&Vibrator::run, this) {}

Vibrator::~Vibrator() {
    {
        std::lock_guard lock(mutex_);
        exiting_ = true;
        device_.stop();
    }
    changed_.notify_one();
    worker_.join();
}

Status Vibrator::getCapabilities(int32_t* result) {
    *result = static_cast<int32_t>(CAP_ON_CALLBACK) | CAP_PERFORM_CALLBACK |
              CAP_AMPLITUDE_CONTROL | CAP_COMPOSE_EFFECTS;
    return Status::ok();
}

Status Vibrator::off() {
    Callback cancelled;
    bool ok;
    {
        std::lock_guard lock(mutex_);
        ok = device_.stop();
        steps_.clear();
        running_ = continuous_ = false;
        gain_ = 128;
        cancelled = std::move(callback_);
    }
    changed_.notify_one();
    complete(cancelled);
    return ok ? Status::ok() : ioError();
}

Status Vibrator::on(int32_t timeoutMs, const Callback& callback) {
    if (timeoutMs <= 0 || timeoutMs > UINT16_MAX) return invalid();
    return start({{0, kContinuous, 0, timeoutMs}}, callback);
}

Status Vibrator::setAmplitude(float amplitude) {
    if (!(amplitude > 0 && amplitude <= 1)) return invalid();
    std::lock_guard lock(mutex_);
    gain_ = scaled(128, amplitude);
    if (continuous_ && !device_.setGain(gain_)) return ioError();
    return Status::ok();
}

Status Vibrator::getSupportedEffects(std::vector<Effect>* result) {
    result->clear();
    for (const auto& entry : kEffects) result->push_back(entry.effect);
    return Status::ok();
}

Status Vibrator::perform(Effect effect, EffectStrength strength, const Callback& callback,
                         int32_t* durationMs) {
    *durationMs = 0;
    float scale;
    switch (strength) {
        case EffectStrength::LIGHT:
            scale = 0.55f;
            break;
        case EffectStrength::MEDIUM:
            scale = 0.85f;
            break;
        case EffectStrength::STRONG:
            scale = 1.0f;
            break;
        default:
            return unsupported();
    }
    for (const auto& [key, pulse] : kEffects) {
        if (key != effect) continue;
        Step tap{0, pulse.wave, scaled(pulse.peak, scale), kPulseMs};
        std::deque<Step> steps{tap};
        int total = kPulseMs;
        if (effect == Effect::DOUBLE_CLICK) {
            tap.delayMs = 45;
            steps.push_back(tap);
            total += tap.delayMs + kPulseMs;
        }
        auto status = start(std::move(steps), callback);
        if (status.isOk()) *durationMs = total;
        return status;
    }
    return unsupported();
}

Status Vibrator::getCompositionDelayMax(int32_t* result) {
    *result = kMaxDelayMs;
    return Status::ok();
}

Status Vibrator::getCompositionSizeMax(int32_t* result) {
    *result = kMaxSteps;
    return Status::ok();
}

Status Vibrator::getSupportedPrimitives(std::vector<CompositePrimitive>* result) {
    result->clear();
    for (const auto& entry : kPrimitives) result->push_back(entry.id);
    return Status::ok();
}

Status Vibrator::getPrimitiveDuration(CompositePrimitive primitive, int32_t* durationMs) {
    const auto* entry = lookup(primitive);
    if (!entry) return unsupported();
    *durationMs = primitive == CompositePrimitive::NOOP ? 0 : entry->count * kPulseMs;
    return Status::ok();
}

Status Vibrator::compose(const std::vector<vib::CompositeEffect>& effects,
                         const Callback& callback) {
    if (effects.empty() || effects.size() > kMaxSteps) return invalid();
    std::deque<Step> steps;
    for (const auto& item : effects) {
        const auto* entry = lookup(item.primitive);
        if (!entry) return unsupported();
        if (item.delayMs < 0 || item.delayMs > kMaxDelayMs || !(item.scale >= 0 && item.scale <= 1))
            return invalid();
        // Build rises and falls from short RAM pulses. Each step remains
        // cancellable and only the first one inherits the requested delay.
        const auto pulse = entry->pulse;
        for (int i = 0; i < entry->count; ++i) {
            const float level = float(entry->falling ? entry->count - i : i + 1) / entry->count;
            steps.push_back({i == 0 ? item.delayMs : 0, pulse.wave,
                             scaled(pulse.peak, item.scale * level),
                             pulse.wave == kSilence ? 0 : kPulseMs});
        }
    }
    return start(std::move(steps), callback);
}

// Start the first pulse synchronously. A single worker handles deferred steps
// and completions, so off() also cancels a pending second click or composition.
Status Vibrator::start(std::deque<Step> steps, const Callback& callback) {
    Callback cancelled;
    bool ok;
    {
        std::lock_guard lock(mutex_);
        if (running_ && !device_.stop()) return ioError();
        cancelled = std::move(callback_);
        steps_ = std::move(steps);
        continuous_ = false;
        deadline_ = Clock::now() + Ms(steps_.front().delayMs);
        ok = steps_.front().delayMs > 0 || advanceLocked();
        running_ = ok;
        if (ok)
            callback_ = callback;
        else
            steps_.clear();
    }
    changed_.notify_one();
    complete(cancelled);
    return ok ? Status::ok() : ioError();
}

bool Vibrator::advanceLocked() {
    const auto step = steps_.front();
    steps_.pop_front();
    if (step.wave == kContinuous) {
        if (!device_.continuous(step.durationMs, gain_)) return false;
        continuous_ = true;
    } else if (step.wave != kSilence && !device_.pulse(step.wave, step.gain)) {
        return false;
    }
    deadline_ = Clock::now() + Ms(step.durationMs);
    if (!steps_.empty()) deadline_ += Ms(steps_.front().delayMs);
    return true;
}

void Vibrator::run() {
    std::unique_lock lock(mutex_);
    while (!exiting_) {
        if (!running_) {
            changed_.wait(lock);
        } else if (Clock::now() < deadline_) {
            const auto deadline = deadline_;
            changed_.wait_until(lock, deadline);
        } else if (steps_.empty() || !advanceLocked()) {
            steps_.clear();
            running_ = continuous_ = false;
            auto done = std::move(callback_);
            lock.unlock();
            complete(done);
            lock.lock();
        }
    }
}

Status Vibrator::getSupportedAlwaysOnEffects(std::vector<Effect>* result) {
    result->clear();
    return Status::ok();
}

Status Vibrator::alwaysOnEnable(int32_t, Effect, EffectStrength) {
    return unsupported();
}
Status Vibrator::alwaysOnDisable(int32_t) {
    return unsupported();
}
Status Vibrator::setExternalControl(bool) {
    return unsupported();
}

}  // namespace flourite
