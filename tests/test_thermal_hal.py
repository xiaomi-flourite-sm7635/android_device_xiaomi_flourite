#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check that the stock thermal reporting HAL remains reproducibly installed."""

import hashlib
from pathlib import Path
import re
import runpy
import unittest
import xml.etree.ElementTree as ET


DEVICE = Path(__file__).resolve().parents[1]
VENDOR = DEVICE.parents[2] / 'vendor/xiaomi/flourite'
STOCK_SERVICE = 'android.hardware.thermal-service.qti'
SERVICE = STOCK_SERVICE + '-flourite'
MODULE = SERVICE
PATHS = (
    f'vendor/bin/hw/{SERVICE}',
    f'vendor/etc/init/{SERVICE}.rc',
    f'vendor/etc/vintf/manifest/{SERVICE}.xml',
)


class ThermalHalTest(unittest.TestCase):
    def test_extraction_preserves_the_stock_service_bundle(self):
        generator = runpy.run_path(str(DEVICE / 'tools/generate-proprietary-files.py'))
        lines = (DEVICE / 'proprietary-files.txt').read_text().splitlines()
        for destination in PATHS:
            with self.subTest(path=destination):
                source = destination.replace(SERVICE, STOCK_SERVICE)
                self.assertIn(source, generator['EXTRA_STOCK_FILES'])
                line = generator['FORCED_REFERENCE_LINES'][source]
                self.assertTrue(line.startswith(f'{source}:{destination}'))
                self.assertEqual(lines.count(line), 1)
                _, pinned_hash = line.rsplit('|', 1)
                blob = VENDOR / 'proprietary' / destination
                self.assertEqual(hashlib.sha1(blob.read_bytes()).hexdigest(), pinned_hash)

    def test_init_and_manifest_register_the_same_stock_interface(self):
        rc = (VENDOR / 'proprietary' / PATHS[1]).read_text()
        self.assertIn(f'service vendor.thermal-hal /vendor/bin/hw/{SERVICE}', rc)
        self.assertIn('interface aidl android.hardware.thermal.IThermal/default', rc)
        self.assertRegex(rc, r'(?m)^\s+class hal$')
        self.assertNotRegex(rc, r'(?m)^\s+disabled$')
        root = ET.parse(VENDOR / 'proprietary' / PATHS[2]).getroot()
        self.assertEqual(root.attrib, {'version': '1.0', 'type': 'device'})
        hal, = root.findall('hal')
        self.assertEqual(hal.attrib['format'], 'aidl')
        self.assertEqual(hal.findtext('name'), 'android.hardware.thermal')
        self.assertEqual(hal.findtext('version'), '1')
        self.assertEqual(hal.findtext('fqname'), 'IThermal/default')

    def test_build_avoids_generic_qti_outputs_and_keeps_elf_checks(self):
        bp = (VENDOR / 'Android.bp').read_text()
        block, = re.findall(
            r'cc_prebuilt_binary \{\n    name: "' + re.escape(MODULE)
            + r'",.*?\n\}', bp, re.DOTALL)
        self.assertNotIn(f'stem: "{STOCK_SERVICE}"', block)
        self.assertIn(f'"proprietary/{PATHS[0]}"', block)
        self.assertIn('compile_multilib: "64"', block)
        self.assertIn('relative_install_path: "hw"', block)
        self.assertIn('soc_specific: true', block)
        self.assertIn('"android.hardware.thermal-V1-ndk"', block)
        self.assertIn(f'"{SERVICE}.xml"', block)
        self.assertNotIn('check_elf_files: false', block)
        self.assertNotIn('allow_undefined_symbols: true', block)
        mk = (VENDOR / 'flourite-vendor.mk').read_text()
        self.assertIn(f'    {MODULE} \\', mk)
        self.assertIn(f'    {SERVICE}.xml \\', mk)
        self.assertNotIn(f'    {STOCK_SERVICE} \\', mk)
        self.assertNotIn(f'    {STOCK_SERVICE}.xml \\', mk)
        self.assertIn(
            f'{PATHS[1]}:$(TARGET_COPY_OUT_VENDOR)/etc/init/{SERVICE}.rc', mk)

    def test_renamed_executable_uses_the_existing_thermal_selinux_domain(self):
        contexts = (DEVICE / 'sepolicy/vendor/file_contexts').read_text()
        entries = [line.split() for line in contexts.splitlines()
                   if line.strip() and not line.startswith('#')]
        matching = [context for pattern, context in entries
                    if re.fullmatch(pattern, f'/vendor/bin/hw/{SERVICE}')]
        self.assertEqual(matching, ['u:object_r:hal_thermal_default_exec:s0'])


if __name__ == '__main__':
    unittest.main()
