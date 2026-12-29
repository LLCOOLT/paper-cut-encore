#!/bin/sh
# Builds the shader tool into local/shaders/bin. DOTNET: a .NET 10 SDK's dotnet.
set -eu
here=$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)
local=$here/../../local/shaders
export DOTNET_CLI_HOME=$local/home NUGET_PACKAGES=$local/nuget DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1
"${DOTNET:-dotnet}" build "$here/tool/ShaderTool.csproj" -c Release -o "$local/bin" -m:2 -v q "$@"
