// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <android-base/unique_fd.h>
#include <linux/input.h>

#include <cstdint>
#include <utility>

namespace flourite {

class SihDevice {
  public:
    static android::base::unique_fd find();
    explicit SihDevice(android::base::unique_fd fd) : fd_(std::move(fd)) {}

    bool pulse(int16_t wave, int gain);
    bool continuous(int durationMs, int gain);
    bool setGain(int gain);
    bool stop();

  private:
    bool play(ff_effect& effect, int16_t& slot);
    bool send(uint16_t code, int value);
    android::base::unique_fd fd_;
    int16_t pulseSlot_ = -1;
    int16_t continuousSlot_ = -1;
    int16_t playing_ = -1;
};

}  // namespace flourite
