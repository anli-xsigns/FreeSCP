#!/bin/bash
# Regenerate with full Xcode. The offline build guest only has Command Line Tools.
set -eu
src="$(cd "$(dirname "$0")" && pwd)"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
echo '["AppIntent","AppShortcutsProvider","AppEntity","EntityQuery","AppEnum"]' > protocols.json
echo "$PWD/actions.swiftconstvalues" > const.list
echo "$src/Actions.swift" > files.list
target=arm64-apple-macosx12.0
xcrun swiftc -Xfrontend -emit-const-values-path -Xfrontend actions.swiftconstvalues \
  -Xfrontend -const-gather-protocols-file -Xfrontend protocols.json -parse-as-library \
  -emit-library -module-name FreeSCP -target "$target" -module-cache-path "$tmp/cache" \
  "$src/Actions.swift" -o actions.dylib
mkdir metadata
xcrun appintentsmetadataprocessor --xcode-version "$(xcodebuild -version | tail -1 | cut -d' ' -f3)" \
  --toolchain-dir "$(xcode-select -p)/Toolchains/XcodeDefault.xctoolchain" --module-name FreeSCP \
  --sdk-root "$(xcrun --show-sdk-path)" --target-triple "$target" --platform-family macOS \
  --deployment-target 12.0 --bundle-identifier org.freescp.app --swift-const-vals-list "$PWD/const.list" \
  --binary-file "$PWD/actions.dylib" --output "$PWD/metadata" --source-file-list "$PWD/files.list"
cp -R metadata/Metadata.appintents "$src/"
