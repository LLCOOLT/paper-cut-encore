#!/bin/sh
# Makes the shader tool of what native.sh compiled: link.sh FOLDER OUT, on the system it is for (Android: anywhere with its NDK).
#   FOLDER   local/shaders/native/RID
#   OUT      the program to make, "shader-tool" beside the game's; on iPhone and iPad a folder ShaderTool.framework
# CC: the clang to link with; for Android the NDK's aarch64-linux-android28-clang.
set -eu
from=$1; out=$2; rid=$(basename "$from"); cc=${CC:-clang}
parts="$from/shader-tool.o"; a() { for n in "$@"; do [ -f "$from/$n" ] && parts="$parts $from/$n"; done; return 0; }
case $rid in ios*) start=libbootstrapperdll.o;; *) start=libbootstrapper.o;; esac
a libSystem.Native.a libSystem.IO.Compression.Native.a libSystem.Net.Security.Native.a libSystem.Security.Cryptography.Native.Apple.a \
  libSystem.Security.Cryptography.Native.OpenSsl.a $start libRuntime.WorkstationGC.a libeventpipe-disabled.a libRuntime.VxsortDisabled.a \
  libstandalonegc-disabled.a libaotminipal.a libstdc++compat.a libz.a libbrotlienc.a libbrotlidec.a libbrotlicommon.a
apple="-Wl,-dead_strip -ldl -lobjc -lswiftCore -lswiftFoundation -lz -licucore -lm -L/usr/lib/swift -framework CoreFoundation -framework CryptoKit
  -framework Foundation -framework Network -framework Security -framework GSS"
elf="-Wl,--as-needed -pthread -ldl -lm -pie -Wl,-z,relro -Wl,-z,now -Wl,--eh-frame-hdr -Wl,--discard-all -Wl,--gc-sections -Wl,--strip-debug -fuse-ld=lld"
case $rid in
osx-arm64) $cc $parts -o "$out" --target=arm64-apple-macos13.0 $apple; strip -x "$out"; codesign -f -s - "$out" ;;
osx-x64) $cc $parts -o "$out" --target=x86_64-apple-macos13.0 $apple; strip -x "$out"; codesign -f -s - "$out" ;;
ios-arm64|iossimulator-arm64)
    sdk=iphoneos; target=arm64-apple-ios15.0; platform=iPhoneOS
    [ "$rid" = ios-arm64 ] || { sdk=iphonesimulator; target=arm64-apple-ios15.0-simulator; platform=iPhoneSimulator; }
    mkdir -p "$out"
    xcrun --sdk $sdk clang $parts -o "$out/ShaderTool" --target=$target -isysroot "$(xcrun --sdk $sdk --show-sdk-path)" -dynamiclib \
        -Wl,-install_name,@rpath/ShaderTool.framework/ShaderTool -Wl,-exported_symbol,_pce_shader_tool -Wl,-exported_symbol,_pce_shader_tool_stop $apple
    strip -x "$out/ShaderTool"
    cat > "$out/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleExecutable</key><string>ShaderTool</string>
  <key>CFBundleIdentifier</key><string>io.github.paper-cut-encore.shadertool</string>
  <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
  <key>CFBundleName</key><string>ShaderTool</string>
  <key>CFBundlePackageType</key><string>FMWK</string>
  <key>CFBundleShortVersionString</key><string>1.0</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>CFBundleSupportedPlatforms</key><array><string>$platform</string></array>
  <key>MinimumOSVersion</key><string>15.0</string>
</dict></plist>
PLIST
    ;;
linux-bionic-*)
    target=aarch64-linux-android28; [ "$rid" = linux-bionic-arm64 ] || target=x86_64-linux-android28
    # (memory pages of 16 KB, as newer phones have)
    [ -f "$from/sections.ld" ] && elf="$elf -Wl,-T,$from/sections.ld"
    $cc $parts -o "$out" --target=$target $elf -llog -lz -Wl,-z,max-page-size=16384 ;;
linux-*) $cc $parts -o "$out" $elf -Wl,-z,nostart-stop-gc -lrt ;;
*) echo "link.sh doesn't know $rid"; exit 1 ;;
esac
