#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
source_dir="$(cd -- "$script_dir/.." && pwd -P)"
repo="$(dirname "$source_dir")"
build_dir="${RELOADED_MAC_BUILD_DIR:-$repo/build/asato-macos-arm64}"
juce_dir="${RELOADED_MAC_JUCE_DIR:-$build_dir/juce}"
juce_commit=d60b7a78030661574a615b586d9325ba7a7fa7dd

if [[ $(uname -s) != Darwin || $(uname -m) != arm64 ]]; then
    printf '%s\n' 'An Apple Silicon Mac is required.' >&2
    exit 1
fi
case "$(xcrun --sdk macosx --show-sdk-version)" in
    27.2|27.2.*) ;;
    *) printf '%s\n' 'Select the macOS 27.2 SDK before building.' >&2; exit 1 ;;
esac
sdk="$(xcrun --sdk macosx --show-sdk-path)"

for tool in cmake ctest ninja python3; do command -v "$tool" >/dev/null; done
volume="$build_dir"
while [[ ! -d "$volume" ]]; do volume="$(dirname "$volume")"; done
available="$(LC_ALL=C df -Pk "$volume" | awk 'NR == 2 {print int($4 / 1024)}')"
if [[ -z "$available" || "$available" -lt 1024 ]]; then
    printf '%s\n' 'The build needs at least 1 GiB of free space.' >&2
    exit 1
fi

mkdir -p "$build_dir"
if [[ ! -d "$juce_dir/.git" ]]; then
    git clone --depth 1 --branch 9.0.5 https://github.com/juce-framework/JUCE.git "$juce_dir"
fi
if [[ $(git -C "$juce_dir" rev-parse HEAD) != "$juce_commit" || -n $(git -C "$juce_dir" status --porcelain) ]]; then
    printf '%s\n' 'Use the pinned, unmodified 9.0.5 dependency checkout.' >&2
    exit 1
fi

python3 "$script_dir/verify_asato_resources.py" "$source_dir/resources/reconstruction"
cmake -S "$source_dir" -B "$build_dir" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=27.2 \
    "-DCMAKE_OSX_SYSROOT=$sdk" "-DJUCE_DIR=$juce_dir" -DRELOADED_UI_SMOKE_FLOWS=OFF
cmake --build "$build_dir" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-2}" --target ReloadedStandalone \
    RecoveredProductViewTests NativeProductSurfaceTests RecoveredOfflineRender StandaloneRuntimeTests \
    NativeMidiControllerTests NativeAudioAdapterTests NativeIRCacheTests RecoveredStateTests
tests=(recovered-product-view native-product-surface recovered-offline-render recovered-state-roundtrip
    standalone-adapter native-midi-controller native-host-stream native-custom-ir-files)
test_pattern="$(IFS='|'; printf '%s' "${tests[*]}")"
junit="$build_dir/asato-release-ctest.xml"
ctest --test-dir "$build_dir" --no-tests=error --output-on-failure --output-junit "$junit" \
    -R "^($test_pattern)$"
python3 - "$junit" "${tests[@]}" <<'PY'
from collections import Counter
from xml.etree import ElementTree
import sys

cases = list(ElementTree.parse(sys.argv[1]).iter("testcase"))
expected = Counter(sys.argv[2:])
actual = Counter(case.get("name") for case in cases)
if actual != expected or any(case.get("status", "run") != "run"
                             or {child.tag for child in case} & {"failure", "error", "skipped"}
                             for case in cases):
    raise SystemExit(f"Release tests incomplete or failed. Expected {dict(expected)}, reported {dict(actual)}.")
print(f"All {len(cases)} release tests passed.")
PY

app="$build_dir/ReloadedStandalone_artefacts/Release/Reloaded Standalone.app"
executable="$app/Contents/MacOS/Reloaded Standalone"
test "$(xcrun lipo -archs "$executable")" = arm64
test "$(/usr/libexec/PlistBuddy -c 'Print :LSMinimumSystemVersion' "$app/Contents/Info.plist")" = 27.2
/usr/bin/codesign --verify --deep --strict "$app"
python3 "$script_dir/verify_asato_resources.py" "$app/Contents/Resources/reconstruction"

dist="$build_dir/dist"
mkdir -p "$dist"
staging="$(mktemp -d "$dist/.package.XXXXXX")"
package_name="Reloaded-Asato-macOS-arm64.zip"
trap 'rm -f -- "$staging/$package_name" "$staging/$package_name.sha256"; rmdir -- "$staging"' EXIT
/usr/bin/ditto -c -k --sequesterRsrc --keepParent "$app" "$staging/$package_name"
python3 "$script_dir/verify_asato_resources.py" "$staging/$package_name"
(cd "$staging" && /usr/bin/shasum -a 256 "$package_name" > "$package_name.sha256")
mv -f -- "$staging/$package_name" "$staging/$package_name.sha256" "$dist/"
printf 'Validated package at %s\n' "$dist/$package_name"
