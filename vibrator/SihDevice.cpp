// SPDX-License-Identifier: Apache-2.0
#include "SihDevice.h"

#include <android-base/logging.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>

namespace flourite {
namespace {

// Invert sih_effect_strength_gain_adapter(). Values below 0x1e all produce
// the same output. A linear 0..0x7fff scale loses most of the usable range.
int16_t magnitude(int gain) {
    return 0x3fff + std::clamp(gain, 0x1e, 0x80) * 128;
}

}  // namespace

android::base::unique_fd SihDevice::find() {
    std::unique_ptr<DIR, decltype(&closedir)> dir(opendir("/dev/input"), closedir);
    if (!dir) return {};
    while (const auto* entry = readdir(dir.get())) {
        if (strncmp(entry->d_name, "event", 5) != 0) continue;
        android::base::unique_fd fd(
            openat(dirfd(dir.get()), entry->d_name, O_RDWR | O_CLOEXEC | O_NOFOLLOW));
        char name[80] = {};
        if (fd < 0 || ioctl(fd.get(), EVIOCGNAME(sizeof(name) - 1), name) < 0 ||
            strcmp(name, "si_haptic") != 0)
            continue;

        uint8_t bits[(FF_CNT + 7) / 8] = {};
        const auto has = [&](int bit) { return bits[bit / 8] & (1u << (bit % 8)); };
        int slots = 0;
        if (ioctl(fd.get(), EVIOCGBIT(EV_FF, sizeof(bits)), bits) >= 0 && has(FF_PERIODIC) &&
            has(FF_CUSTOM) && has(FF_GAIN) && has(FF_CONSTANT) &&
            ioctl(fd.get(), EVIOCGEFFECTS, &slots) >= 0 && slots >= 2) {
            LOG(INFO) << "SIH6887 force feedback on " << entry->d_name;
            return fd;
        }
    }
    return {};
}

bool SihDevice::send(uint16_t code, int value) {
    input_event event = {};
    event.type = EV_FF;
    event.code = code;
    event.value = value;
    if (TEMP_FAILURE_RETRY(write(fd_.get(), &event, sizeof(event))) != sizeof(event)) {
        PLOG(ERROR) << "Cannot send force feedback event " << code;
        return false;
    }
    return true;
}

bool SihDevice::play(ff_effect& effect, int16_t& slot) {
    // SI keeps one hardware playback state. Refresh it on every request but
    // reuse the evdev slot, since EVIOCRMFF also queues a stop on this driver.
    effect.id = slot;
    if (TEMP_FAILURE_RETRY(ioctl(fd_.get(), EVIOCSFF, &effect)) < 0) {
        PLOG(ERROR) << "Cannot upload force feedback effect";
        return false;
    }
    slot = effect.id;
    if (!send(slot, 1)) return false;
    playing_ = slot;
    return true;
}

bool SihDevice::pulse(int16_t wave, int gain) {
    // SIH6887 consumes the zero-based RAM index and returns seconds and ms.
    int16_t data[3] = {wave, 0, 0};
    ff_effect effect = {};
    effect.type = FF_PERIODIC;
    effect.u.periodic.waveform = FF_CUSTOM;
    effect.u.periodic.custom_data = data;
    effect.u.periodic.custom_len = 3;
    effect.u.periodic.magnitude = magnitude(gain);
    return play(effect, pulseSlot_);
}

bool SihDevice::continuous(int durationMs, int gain) {
    ff_effect effect = {};
    effect.type = FF_CONSTANT;
    effect.replay.length = durationMs;
    effect.u.constant.level = magnitude(gain);
    // SI uses the last uploaded gain for FF_CONSTANT, including after a tick.
    return setGain(gain) && play(effect, continuousSlot_);
}

bool SihDevice::setGain(int gain) {
    return send(FF_GAIN, magnitude(gain));
}

bool SihDevice::stop() {
    if (playing_ < 0) return true;
    if (!send(playing_, 0)) return false;
    playing_ = -1;
    return true;
}

}  // namespace flourite
