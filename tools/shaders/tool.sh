#!/bin/sh
# Runs the built shader tool. DOTNET: a .NET 10 runtime's dotnet.
here=$(cd "$(dirname "$0")" && pwd)
export DOTNET_ROOT="${DOTNET_ROOT:-$(dirname "${DOTNET:-dotnet}")}" DOTNET_CLI_TELEMETRY_OPTOUT=1
exec "${DOTNET:-dotnet}" "$here/../../local/shaders/bin/ShaderTool.dll" "$@"
