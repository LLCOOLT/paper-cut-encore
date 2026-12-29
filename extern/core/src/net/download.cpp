// A release's files downloaded and checked against the sums it lists.
#include <fstream>

#include "files.h"
#include "get_file.h"
#include "pcc/file.h"
#include "pcc/log.h"
#include "pcc/path.h"
#include "pcc/update.h"

namespace pcc {
namespace update {
namespace {

const uint64_t MAX_MANIFEST = 8u << 20;

/** The sum the release lists for `name`: in its notes, else in its SHA256SUMS*.txt; empty: none. */
std::string GetListedSum(const Program& program, const Release& release, const std::string& name) {
    std::string sum = FindSum(release.notes, name);
    for (size_t i = 0; sum.empty() && i < release.sumUrls.size(); i++) {
        std::string text, ignored;
        if (FetchText(program, release.sumUrls[i], &text, &ignored)) {
            sum = FindSum(text, name);
        }
    }
    return sum;
}

/** The release's file `name` to `path`, checked. When it isn't ready, no file is left there. */
Result GetChecked(const Program& program, const Release& release, const std::string& url, const std::string& name,
                  uint64_t maxBytes, const std::string& path, Job* job) {
    Result result;
    job->isChecking = false;
    job->progress.done = 0;
    job->progress.total = 0;
    std::ofstream file(ToPath(path), std::ios::binary | std::ios::trunc);
    if (!file) {
        result.outcome = OUTCOME_NO_FOLDER;
        return result;
    }
    const http::Sink sink = [&file](const uint8_t* data, size_t size) {
        return bool(file.write(reinterpret_cast<const char*>(data), std::streamsize(size)));
    };
    bool ok = GetFile(program, url, sink, maxBytes, &job->progress, &result.why);
    file.close();
    if (ok && !file) {
        result.why = "can't be written to the disk (is it full?)";
        ok = false;
    }
    if (!ok) {
        RemoveFile(path);
        result.outcome = job->progress.cancel ? OUTCOME_STOPPED : OUTCOME_BROKE_OFF;
        return result;
    }
    job->isChecking = true;
    result.sum = GetFileSum(path);
    const std::string listed = GetListedSum(program, release, name);
    result.outcome = listed.empty() ? OUTCOME_NO_SUM : listed != result.sum ? OUTCOME_WRONG_SUM : OUTCOME_READY;
    if (result.outcome != OUTCOME_READY) {
        RemoveFile(path);
    }
    return result;
}

std::string Describe(const Result& result) {
    switch (result.outcome) {
        case OUTCOME_READY: return "checked";
        case OUTCOME_STOPPED: return "stopped";
        case OUTCOME_NO_FOLDER: return "can't write the download";
        case OUTCOME_BROKE_OFF: return "the download: " + result.why;
        case OUTCOME_NO_SUM: return "the release lists no checksum for it";
        case OUTCOME_WRONG_SUM: return "it doesn't match the release's checksum";
        case OUTCOME_NOT_PLACED: return result.why;
    }
    return std::string();
}

/** The smaller download. */
Result GetDelta(const Program& program, const Release& release, const Install& install, Job* job) {
    const std::string manifestPath = JoinPath(install.stage, "manifest.json"), zip = JoinPath(install.stage, "delta.zip");
    Result result = GetChecked(program, release, release.manifestUrl, GetManifestName(program, release.version),
                               MAX_MANIFEST, manifestPath, job);
    if (result.outcome != OUTCOME_READY) {
        result.why = "the file list: " + Describe(result);
        return result;
    }
    std::vector<uint8_t> manifest;
    ReadFile(manifestPath, &manifest, MAX_MANIFEST);
    RemoveFile(manifestPath);
    result = GetChecked(program, release, release.deltaUrl, GetDeltaName(program, release.version, program.version),
                        program.maxBytes, zip, job);
    if (result.outcome != OUTCOME_READY) {
        result.why = Describe(result);
        return result;
    }
    DeltaCounts counts;
    if (!StageDelta(std::string(manifest.begin(), manifest.end()), zip, release.version, install, &counts, &result.why)) {
        result.outcome = OUTCOME_NOT_PLACED;
    } else {
        Log("[update] the smaller download: %d files downloaded, %d kept from this install", counts.fromDelta, counts.kept);
    }
    RemoveFile(zip);
    return result;
}

Result GetWhole(const Program& program, const Release& release, const Install& install, Job* job) {
    const std::string zip = JoinPath(install.stage, "download.zip");
    Result result = GetChecked(program, release, release.packageUrl, GetPackageName(program, release.version),
                               program.maxBytes, zip, job);
    if (result.outcome == OUTCOME_READY) {
        if (!Stage(zip, release.version, install, &result.why)) {
            result.outcome = OUTCOME_NOT_PLACED;
        }
        RemoveFile(zip);
    }
    return result;
}

Result Finish(const Program& program, const Release& release, const Result& result) {
    Log("[update] %s %s: %s%s", program.title.c_str(), release.version.c_str(), Describe(result).c_str(),
        result.sum.empty() ? "" : (", SHA-256 " + result.sum).c_str());
    return result;
}

}  // namespace

Result Download(const Program& program, const Release& release, const Install& install, Job* job) {
    Result result;
    if (install.root.empty() || release.packageUrl.empty() || !MakeFolder(install.stage)) {
        result.outcome = OUTCOME_NO_FOLDER;
        return Finish(program, release, result);
    }
    if (!release.manifestUrl.empty() && !release.deltaUrl.empty()) {
        result = GetDelta(program, release, install, job);
        if (result.outcome == OUTCOME_READY) {
            return Finish(program, release, result);
        }
        if (job->progress.cancel) {
            result.outcome = OUTCOME_STOPPED;
            return Finish(program, release, result);
        }
        Log("[update] the smaller download didn't fit (%s): the whole release instead", result.why.c_str());
    }
    return Finish(program, release, GetWhole(program, release, install, job));
}

Result DownloadPackage(const Program& program, const Release& release, const std::string& folder, Job* job) {
    Result result;
    if (folder.empty() || release.packageUrl.empty() || !MakeFolder(folder)) {
        result.outcome = OUTCOME_NO_FOLDER;
        return Finish(program, release, result);
    }
    for (const std::string& name : ListFolder(folder)) {
        RemoveFile(JoinPath(folder, name));
    }
    const std::string name = GetPackageName(program, release.version), path = JoinPath(folder, name);
    result = GetChecked(program, release, release.packageUrl, name, program.maxBytes, path, job);
    if (result.outcome == OUTCOME_READY) {
        result.file = path;
    }
    return Finish(program, release, result);
}

}  // namespace update
}  // namespace pcc
