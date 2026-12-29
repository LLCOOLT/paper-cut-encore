#pragma once
// Shared setup-code codec (PCSET1:<base64url of "key=value;key=value...">) and changed-settings diff helpers.
// Compatible with Paper Cut's settings presets format.

#include <map>
#include <string>
#include <vector>

namespace pcc {
namespace settings {

constexpr const char* PRESET_PREFIX = "PCSET1:";

/** Base64url-encodes raw bytes (no padding). */
std::string Base64UrlEncode(const std::string& input);

/** Base64url-decodes raw bytes (no padding). Returns false on invalid input. */
bool Base64UrlDecode(const std::string& input, std::string& output);

/** Encodes a key/value map into a setup code with the given prefix (default "PCSET1:"). */
std::string EncodeSetupCode(const std::map<std::string, std::string>& values, const char* prefix = PRESET_PREFIX,
                            const char* suffix = "");

/** Decodes a setup code (ignoring whitespace; scans for `prefix`) into `outValues`. Returns false if invalid. */
bool DecodeSetupCode(const std::string& code, std::map<std::string, std::string>& outValues, const char* prefix = PRESET_PREFIX);

/** Serializes a key/value map to "key=value\n" text (sorted by key). */
std::string FormatSettingsText(const std::map<std::string, std::string>& values);

/** Parses "key=value" lines (ignoring blank lines and # comments). */
std::map<std::string, std::string> ParseSettingsText(const std::string& text);

/** Returns keys whose current value differs from `defaults`. */
std::vector<std::string> DiffFromDefaults(const std::map<std::string, std::string>& current,
                                          const std::map<std::string, std::string>& defaults);

}  // namespace settings
}  // namespace pcc
