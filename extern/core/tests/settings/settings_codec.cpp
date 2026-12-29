#include "pcc/settings_codec.h"

#include "check.h"

using namespace pcc::settings;

int main() {
    // Base64url round-trip across lengths 0..6 and bytes that yield '-' and '_'.
    const std::string samples[] = {"", "a", "ab", "abc", "abcd", "key=value;x=1", std::string("\xfb\xef\xff\xf8", 4)};
    for (const std::string& sample : samples) {
        const std::string enc = Base64UrlEncode(sample);
        CHECK(enc.find('=') == std::string::npos);
        CHECK(enc.find('+') == std::string::npos);
        CHECK(enc.find('/') == std::string::npos);
        std::string dec;
        CHECK(Base64UrlDecode(enc, dec));
        CHECK(dec == sample);
    }
    std::string dec;
    CHECK(Base64UrlDecode("YWJj==", dec) && dec == "abc");
    CHECK(!Base64UrlDecode("bad!char", dec));
    CHECK(!Base64UrlDecode(std::string("ab\0cd", 5), dec));

    // Setup code encode/decode with default prefix, custom prefix/suffix, whitespace, and trailing text.
    const std::map<std::string, std::string> values = {
        {"colorblind", "2"},
        {"hardcore", "1"},
        {"name", "hello"},
    };
    const std::string code = EncodeSetupCode(values);
    CHECK(code.find(PRESET_PREFIX) == 0);
    std::map<std::string, std::string> decoded;
    CHECK(DecodeSetupCode("  note:\n  " + code.substr(0, 10) + " \r\n\t" + code.substr(10) + " !trailing", decoded));
    CHECK(decoded == values);

    const std::string encoreCode = EncodeSetupCode(values, "PCESET1:", ".");
    CHECK(encoreCode.find("PCESET1:") == 0 && encoreCode.back() == '.');
    CHECK(!DecodeSetupCode(encoreCode, decoded));  // wrong prefix
    CHECK(DecodeSetupCode(encoreCode, decoded, "PCESET1:"));
    CHECK(decoded == values);

    // Empty setup code round-trips cleanly.
    const std::string emptyCode = EncodeSetupCode({}, "PCESET1:", ".");
    CHECK(emptyCode == "PCESET1:.");
    CHECK(DecodeSetupCode(emptyCode, decoded, "PCESET1:"));
    CHECK(decoded.empty());

    // Malformed payloads fail cleanly.
    CHECK(!DecodeSetupCode("NO_PREFIX", decoded));
    CHECK(!DecodeSetupCode(std::string(PRESET_PREFIX) + Base64UrlEncode("badentry"), decoded));
    CHECK(!DecodeSetupCode(std::string(PRESET_PREFIX) + Base64UrlEncode("=noname"), decoded));

    // Text formatting, parsing, and diffing.
    const std::string text = "# comment\r\n\r\n a = 1 \n b=two\ninvalid\n=skip\n";
    const auto parsed = ParseSettingsText(text);
    CHECK(parsed.size() == 2);
    CHECK(parsed.at("a") == "1");
    CHECK(parsed.at("b") == "two");
    const std::string formatted = FormatSettingsText(parsed);
    CHECK(formatted == "a=1\nb=two\n");
    CHECK(ParseSettingsText(formatted) == parsed);

    const std::map<std::string, std::string> defaults = {{"a", "1"}, {"b", "old"}, {"c", "3"}};
    const auto diff = DiffFromDefaults(parsed, defaults);
    CHECK(diff.size() == 1 && diff[0] == "b");
    const std::map<std::string, std::string> extra = {{"a", "1"}, {"new_key", "9"}};
    const auto extraDiff = DiffFromDefaults(extra, defaults);
    CHECK(extraDiff.size() == 1 && extraDiff[0] == "new_key");

    return Finish();
}
