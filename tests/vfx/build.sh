#!/bin/bash
# Builds the effect library and its tests into build-vfx/ and runs them; see build.py.
here=$(cd "$(dirname "$0")" && pwd)
. "$here/../../tools/env.sh"
exec py "$here/build.py" "$@"
