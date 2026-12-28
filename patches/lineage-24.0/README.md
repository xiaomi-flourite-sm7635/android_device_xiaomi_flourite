# LineageOS 24 compatibility patches

`device/xiaomi/flourite/vendorsetup.sh` applies this series automatically when
you source `build/envsetup.sh`. Source it again after `repo sync` to restore
any missing fixes. No network access or Git commits are performed.

The helper checks all patches before applying any missing ones. Already-applied
fixes are detected from their contents, including uncommitted changes. Missing
projects, unfinished Git operations, conflicts, and local edits to files needing
a patch stop the helper without applying the series. Unrelated edits are left
untouched. An upstream rewrite may require updating a patch manually.

These are shared source changes, not per-product overlays: they affect other
devices built in the same checkout too. Envsetup discovers device hooks before
product selection. If your tree uses `allowed-vendorsetup_sh-files`, include
`device/xiaomi/flourite/vendorsetup.sh` in that list.

Check without writing, or apply manually from the Android source root:

```sh
bash device/xiaomi/flourite/apply_source_patches.sh --check
bash device/xiaomi/flourite/apply_source_patches.sh
```

The helper also accepts an explicit Android source root as its last argument.
Errors are printed prominently: envsetup may continue loading other devices'
hooks, so a returned shell prompt does not mean patch application succeeded.
Fix the reported error and run the helper again before building.

- 0002 supplies the WFD shim's AudioSystem dependency.
- 0004 separates the source KeyMint transport from the stock Weaver transport.
- 0005 limits Treble compatibility tests to older platform versions.
- 0006 allows the device to select StrongBox declarations by hardware variant.
- 0007 rejects failed or null HIDL codec configurables before constructing a client.
- 0009 supplies the source SM8650 audio HAL's Xiaomi amplifier and karaoke ABI
  hooks, plus the AGM/PAL IPC headers. It combines the two older audio commits
  so the helper can check and apply their dependent changes together. The xlog
  hooks are no-ops; this does not enable telemetry, change audio routing or
  replace the product's selected prebuilt HAL.
