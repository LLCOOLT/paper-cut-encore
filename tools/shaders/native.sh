#!/bin/sh
# Compiles the shader tool for another system, on this computer: native.sh RID [lib]
#   RID   linux-x64, linux-arm64, osx-arm64, osx-x64, ios-arm64, iossimulator-arm64, linux-bionic-arm64 (Android) or linux-bionic-x64
#   lib   as a library with the functions of tool/Library.cs, for iPhone and iPad, where an app can't start a program
# Output: local/shaders/native/RID/ with shader-tool.o and the archives of .NET's runtime that go with it. link.sh, which needs
# nothing of .NET, makes the program of them on the system itself.
# DOTNET: a .NET 10 SDK's dotnet; a clang has to be in PATH. The first time it gets the compiler and the runtime from nuget.org.
set -eu
rid=$1; here=$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)
mkdir -p "$here/../../local/shaders/native/$rid"; local=$(cd "$here/../../local/shaders" && pwd -W 2>/dev/null || pwd)
export DOTNET_CLI_HOME=$local/home NUGET_PACKAGES=$local/nuget DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1
out=$local/native/$rid
object=$local/obj/Release/net10.0/$rid/native/ShaderTool.o
rm -f "$object"
# For Apple's systems .NET looks for Xcode, which only the linking needs: on Windows a stand-in answers that it is there.
if [ "${OS:-}" = Windows_NT ]; then
    mkdir -p "$out/stand-in"; printf '@exit /b 0\r\n' > "$out/stand-in/command.bat"; PATH="$(cd "$out/stand-in" && pwd):$PATH"
fi
# (the linking that follows by itself can't work here and may fail: only the object counts)
"${DOTNET:-dotnet}" publish "$here/tool/ShaderTool.csproj" -c Release -r "$rid" -t:IlcCompile -p:PublishAot=true -p:DisableUnsupportedError=true -p:PublishAotUsingRuntimePack=true \
    -p:DebugType=none -p:NativeDebugSymbols=false -p:SysRoot="$out" -p:PublishDir="$out/publish/" -p:OutputPath="$out/il/" ${2:+-p:PceLibrary=true} -m:2 -v "${V:-q}" < /dev/null > "$out/log.txt" 2>&1 || true
[ -f "$object" ] || { cat "$out/log.txt"; exit 1; }
cp "$object" "$out/shader-tool.o"
[ ! -f "$(dirname "$object")/sections.ld" ] || cp "$(dirname "$object")/sections.ld" "$out/"
pack=$(ls -d "$local/nuget/microsoft.netcore.app.runtime.nativeaot.$rid"/*/ | tail -n 1)
cp "$pack"runtimes/"$rid"/native/*.a "$pack"runtimes/"$rid"/native/*.o "$out/" 2>/dev/null || true
cp "$pack"LICENSE.TXT "$pack"THIRD-PARTY-NOTICES.TXT "$out/"
rm -rf "$out/publish" "$out/il" "$out/stand-in"
