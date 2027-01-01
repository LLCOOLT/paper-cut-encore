#!/bin/sh
# Builds the shader tool as players get it: local/shaders/aot/ShaderTool.exe, one program that needs no .NET.
# package.sh win-arm64 makes the one for Windows on ARM: local/shaders/aot-arm64/ShaderTool.exe.
# DOTNET: a .NET 10 SDK's dotnet. Needs the C++ build tools of Visual Studio, for the linker. The first time it gets
# Microsoft's compiler package from nuget.org; NUGET_CONFIG names another nuget.config, to build without the internet.
set -eu
here=$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)
local=$here/../../local/shaders; rid=${1:-win-x64}; out=$local/aot; [ "$rid" = win-x64 ] || out=$out-${rid#win-}
export DOTNET_CLI_HOME=$local/home NUGET_PACKAGES=$local/nuget DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1
export PATH="$PATH:/c/Program Files (x86)/Microsoft Visual Studio/Installer"  # vswhere, which finds the linker
"${DOTNET:-dotnet}" publish "$here/tool/ShaderTool.csproj" -c Release -r "$rid" -p:PublishAot=true -p:DebugType=none \
    ${NUGET_CONFIG:+"-p:RestoreConfigFile=$NUGET_CONFIG"} -o "$out" -m:2 -v q
