# SPDX-FileCopyrightText: 2024 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
"""Camera HAL blob fixups shared by Aperture and MiCamera."""

from extract_utils.fixups_blob import blob_fixup, blob_fixups_user_type

from .fixups.graphicbuffer import fixup_camera_graphicbuffer
from .fixups.night_metadata import fixup_camera_night_metadata
from .fixups.night_tuning import fixup_camera_night_tuning
from .fixups.performance import fixup_camera_performance
from .fixups.raw_metadata import fixup_camera_raw_metadata, verify_camera_raw_metadata

blob_fixups: blob_fixups_user_type = {
    'vendor/etc/init/vendor.qti.camera.provider-service_64.rc': blob_fixup()
        .regex_replace(
            r'\n    interface vendor\.xiaomi\.hardware\.intentaware@1\.0::IIntentAwareService default',
            '',
        ),
    'vendor/etc/camera/cameraopt_perf.json': blob_fixup()
        .call(fixup_camera_performance),
    # Dedicated Night profile for OVX8000; leave S5KHPE tuning unchanged.
    (
        'odm/lib64/camera/com.qti.tuned.flourite_sunny_ovx8000_wide_gl_ii.bin',
        'odm/lib64/camera/com.qti.tuned.flourite_ofilm_ovx8000_wide_gl_i.bin',
    ): blob_fixup()
        .call(fixup_camera_night_tuning),
    # Keep CHI sensor clients on the legacy NCS transport.
    (
        'odm/etc/camera/camxoverridesettings.txt',
        'odm/etc/camera/camxoverridesettings_global.txt',
        'odm/etc/camera/camxoverridesettings_global_poco.txt',
    ): blob_fixup()
        .regex_replace(r'(?m)^[ \t]*enableNCSQSEE2[ \t]*=[^\r\n]*(?:\r?\n|$)', '')
        .regex_replace(r'\A', 'enableNCSQSEE2=FALSE\n'),
    # The current LLNDK libsync exports sync_wait without a symbol version.
    # Keep the ABI and dependency intact; only drop the obsolete LIBSYNC tag.
    'vendor/lib64/com.qti.feature2.offlinestatsregeneration.so': blob_fixup()
        .clear_symbol_version('sync_wait'),
    (
        'odm/etc/camera/enhance_motiontuning.xml',
        'odm/etc/camera/enhance_motiontuning_gl.xml',
        'odm/etc/camera/motiontuning.xml',
        'odm/etc/camera/motiontuning_gl.xml',
        'odm/etc/camera/night_motiontuning.xml'
    ): blob_fixup()
        .regex_replace('xml=version', 'xml version'),
    (
        'odm/lib64/camera/plugins/com.xiaomi.plugin.gainmap.so',
        'odm/lib64/camera/plugins/com.xiaomi.plugin.jpegrAggr.so',
    ): blob_fixup()
        .replace_needed(
            'libultrahdr.so',
            'libultrahdr_prebuilt.so'
    ),
    # These flourite camera blobs live in vendor. Unlike the old ODM stack,
    # only libcameraopt imports the legacy, unmangled SetTaskProfiles symbol.
    'vendor/lib64/libcameraopt.so': blob_fixup()
        .add_needed('libprocessgroup_shim.so'),
    'odm/lib64/camera/plugins/com.xiaomi.plugin.arcsoftsll.so': blob_fixup()
        .call(fixup_camera_night_metadata),
    # VNDK 34 camera objects reserve 0x100 bytes; current libui needs 0xd30.
    # Patch only audited allocation instructions, with normalized text hashes.
    (
        'odm/lib64/camera/components/com.jigan.node.videobokeh.so',
        'odm/lib64/camera/plugins/com.xiaomi.plugin.filter.so',
        'vendor/lib64/libcom.xiaomi.grallocutils.so',
        'vendor/lib64/libcom.xiaomi.mawutils.so',
        'vendor/lib64/libcom.xiaomi.mawutilsold.so',
    ): blob_fixup()
        .call(fixup_camera_graphicbuffer),
    'vendor/lib64/libmicamera_hal_core.so': blob_fixup()
        .call(fixup_camera_graphicbuffer)
        .call(fixup_camera_raw_metadata)
        .add_needed('libflourite_camera_metadata.so')
        .add_needed('libui_shim.so')
        .replace_needed('libtinyxml2.so', 'libtinyxml2-v34.so')
        .call(verify_camera_raw_metadata),
    (
        'odm/lib64/libAncHumanPreviewBokeh.so',
        'odm/lib64/libAncHumanVideoBokehV4.so',
        'odm/lib64/libTrueSight.so',
        'odm/lib64/libalLDC.so',
        'odm/lib64/libarcsoft_beautyshot.so',
        'odm/lib64/libwa_widelens_undistort.so',
        'odm/lib64/libmorpho_ubwc.so',
        'vendor/lib64/libMiPhotoFilter.so',
    ): blob_fixup()
        .clear_symbol_version('AHardwareBuffer_allocate')
        .clear_symbol_version('AHardwareBuffer_describe')
        .clear_symbol_version('AHardwareBuffer_isSupported')
        .clear_symbol_version('AHardwareBuffer_lock')
        .clear_symbol_version('AHardwareBuffer_lockPlanes')
        .clear_symbol_version('AHardwareBuffer_release')
        .clear_symbol_version('AHardwareBuffer_unlock'),
}  # fmt: skip
