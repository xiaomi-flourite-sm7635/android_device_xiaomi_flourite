#!/bin/bash
# Apply only the compatibility fixes shipped with this device tree.
set -euo pipefail

check_only=false
if [[ "${1:-}" == --check ]]; then
    check_only=true
    shift
fi
if (( $# > 1 )) || [[ "${1:-}" == -* ]]; then
    printf 'Usage: bash %s [--check] [ANDROID_ROOT]\n' "$0" >&2
    exit 1
fi

device_dir=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
android_root=$(CDPATH= cd -- "${1:-$device_dir/../../..}" && pwd -P)
patch_dir="$device_dir/patches/lineage-24.0"

fail() {
    printf 'Flourite: ERROR: %s\n' "$*" >&2
    exit 1
}

[[ -f "$android_root/build/envsetup.sh" ]] || fail "Not an Android source tree: $android_root"

# Explicit destinations: never infer the target from the current directory.
patches=(
    'hardware/lineage/compat:0002-compat-link-wfd-shim-against-libaudiobase.patch'
    'hardware/nxp/keymint:0004-keymint-isolate-source-transport-soname.patch'
    'system/sepolicy:0005-sepolicy-test-only-older-platform-versions.patch'
    'hardware/nxp/keymint:0006-keymint-support-sku-manifests.patch'
    'frameworks/av:0007-codec2-reject-invalid-hidl-configurables.patch'
    'hardware/qcom-caf/sm8650/audio/primary-hal:0009-audio-support-xiaomi-prebuilt-stack.patch'
)
pending=()

# Check the entire series before writing anything. Never reset, stash, commit,
# or resolve conflicts in a shared source repository automatically.
for entry in "${patches[@]}"; do
    project=${entry%%:*}
    patch_name=${entry#*:}
    repo="$android_root/$project"
    patch="$patch_dir/$patch_name"

    [[ -f "$patch" ]] || fail "Missing patch: $patch"
    [[ -d "$repo" ]] || fail "Missing project: $project; sync its sources first."
    repo_top=$(git -C "$repo" rev-parse --show-toplevel) || fail "Not a Git checkout: $project"
    [[ "$repo_top" -ef "$repo" ]] || fail "Not a standalone Git checkout: $project"

    for state in MERGE_HEAD CHERRY_PICK_HEAD REVERT_HEAD rebase-apply rebase-merge; do
        state_path=$(git -C "$repo" rev-parse --path-format=absolute --git-path "$state")
        [[ ! -e "$state_path" ]] || fail "Unfinished Git operation in $project; finish it first."
    done

    if git -C "$repo" apply --reverse --check "$patch" 2>/dev/null; then
        printf 'Flourite: already applied: %s\n' "$patch_name"
        continue
    fi

    if ! git -C "$repo" apply --check "$patch"; then
        fail "$patch_name does not apply cleanly to $project. No patches applied; resolve this before building."
    fi

    # Already-applied local fixes are accepted above. For a missing fix, leave
    # any staged or unstaged changes to its target files for manual review.
    files=()
    while IFS=$'\t' read -r added removed path; do
        files+=("$path")
    done < <(git -C "$repo" apply --numstat "$patch")
    (( ${#files[@]} > 0 )) || fail "Empty patch: $patch_name"
    if ! git -C "$repo" diff --quiet -- "${files[@]}" ||
            ! git -C "$repo" diff --cached --quiet -- "${files[@]}"; then
        fail "Local changes in $project overlap $patch_name. No patches applied; review them first."
    fi
    pending+=("$entry")
done

if $check_only; then
    printf 'Flourite: check passed; %s patch(es) pending. No files changed.\n' "${#pending[@]}"
    exit 0
fi

for entry in "${pending[@]}"; do
    project=${entry%%:*}
    patch_name=${entry#*:}
    if ! git -C "$android_root/$project" apply "$patch_dir/$patch_name"; then
        fail "Could not apply $patch_name. Earlier patches were kept; inspect the checkout before building."
    fi
    printf 'Flourite: applied: %s\n' "$patch_name"
done

printf '%s\n' 'Flourite: source patches ready.'
