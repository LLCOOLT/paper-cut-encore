#pragma once
// The one long job before the first start: the game's shaders are made for the console's graphics chip, and the shader tool
// (tools/shaders) translates them for this one. It takes a minute or two and about 800 MB, and is done once. The tool is
// "shader-tool" beside the program; on Android libshader-tool.so among the app's libraries, on iPhone and iPad
// ShaderTool.framework in the app.
//
//   DATA/shaders/       modules.bin, units.tsv and index.tsv, as pce::gfx::UseShaderFolder reads them
//   DATA/shaders/prepared.txt   written last: all of it is there, and by which version of the translation
//   DATA/shaders.new/   the work in progress; what an interrupted run left is thrown away

#include <functional>
#include <string>

#include "pce/rom_files.h"

namespace pce {
namespace host {

bool IsPrepared(const std::string& data);

/**
 * Prints "progress NUMBER TEXT" lines to stdout, from 0 to 1, as RecompLauncher shows them. Returns 0 or an ExitCode, with
 * the reason in `*reason`.
 */
int Prepare(const files::RomSource& game, const std::string& data, std::string* reason);

/** Tells the progress to `listener` too, in the thread that prepares. An empty function: no longer. */
void SetProgressListener(std::function<void(double progress, const std::string& text)> listener);

/** Requests cancellation of an in-progress Prepare(), terminating the shader tool job if running. */
void CancelPrepare();

}  // namespace host
}  // namespace pce
