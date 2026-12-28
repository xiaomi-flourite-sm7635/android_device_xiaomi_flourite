// SPDX-License-Identifier: Apache-2.0
#include <android-base/logging.h>
#include <android-base/properties.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>

#include "Vibrator.h"

int main() {
    // Match the physical evdev device, not the sales region. RT6010 uses a
    // different effect format and must keep the original Xiaomi implementation.
    android::base::unique_fd fd;
    if (!android::base::GetBoolProperty("persist.vendor.flourite.haptics.stock", false)) {
        fd = flourite::SihDevice::find();
    }
    if (fd < 0) {
        LOG(INFO) << "Using the Xiaomi vibrator HAL";
        // init starts the stock HAL once this process has been reaped.
        return EXIT_SUCCESS;
    }

    ABinderProcess_setThreadPoolMaxThreadCount(0);
    auto service = ndk::SharedRefBase::make<flourite::Vibrator>(std::move(fd));
    const auto binder = service->asBinder();
    // Both names are declared by the existing ODM AIDL v1 manifest.
    for (const char* instance : {"/default", "/vibratorfeature"}) {
        const std::string name = std::string(flourite::Vibrator::descriptor) + instance;
        if (AServiceManager_addService(binder.get(), name.c_str()) != STATUS_OK) {
            LOG(ERROR) << "Cannot register " << name;
            return EXIT_FAILURE;
        }
    }
    ABinderProcess_joinThreadPool();
    return EXIT_FAILURE;
}
