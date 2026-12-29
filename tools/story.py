"""Plays the story from core's scripts, or from tests/story's where this game's way differs: see extern/core/tools/story_runner.py."""
import os, sys
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
sys.path.insert(0, R + '/extern/core/tools')
sys.dont_write_bytecode = True
import story_runner
sys.exit(story_runner.run({
    'exe': R + '/build-win/paper-cut-encore.exe', 'scripts': R + '/tests/story', 'out': R + '/build-win/story', 'prefix': 'PCE_',
    'env': {'PCE_SHADERS': os.environ.get('PCE_SHADERS', R + '/local/shaders'), 'PCE_PLACES': R + '/tests/story/places.txt'},
    'lldb': os.environ.get('PCE_MINGW', 'C:/tools/llvm-mingw') + '/bin/lldb.exe'}) > 0)
