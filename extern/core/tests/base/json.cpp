#include "pcc/json.h"

#include "check.h"

using namespace pcc::json;

namespace {

/** The text read and written again; what the reader said, after a "!", when it refused it. */
std::string Again(const std::string& text) {
    Json value;
    std::string error;
    return Parse(text, &value, &error) ? Dump(value) : "!" + error;
}

void TestReading() {
    Json value;
    std::string error;
    CHECK(Parse(std::string(" {\"name\": \"Test\", \"size\": 12.5, \"on\": true, \"list\": [1, -2, null], \"in\": {\"a\": false}}\r\n"),
                &value, &error));
    CHECK(value.type == Json::Object && value.fields.size() == 5);
    CHECK(value.GetString("name") == "Test");
    CHECK(value.GetString("size").empty() && value.GetString("none").empty());
    CHECK(value.Get("none") == nullptr);
    CHECK(value.Get("size") != nullptr && value.Get("size")->n == 12.5);
    CHECK(value.Get("on") != nullptr && value.Get("on")->b);
    CHECK(value.Get("list") != nullptr && value.Get("list")->items.size() == 3 && value.Get("list")->items[1].n == -2);
    CHECK(value.Get("in") != nullptr && value.Get("in")->Get("a") != nullptr);
    // the same Json used again holds nothing of before
    CHECK(Parse(std::string("[]"), &value, &error) && value.type == Json::Array && value.fields.empty());
    // bytes of a file, with a byte order mark
    const std::vector<uint8_t> bytes = {0xEF, 0xBB, 0xBF, '[', '7', ']'};
    CHECK(Parse(bytes, &value, &error) && value.items.size() == 1 && value.items[0].n == 7);
    CHECK(!Parse(std::vector<uint8_t>(), &value, &error) && error == "unexpected end");
}

void TestStrings() {
    CHECK(Again("\"a\\n\\t\\\"\\\\\\/\"") == "\"a\\u000a\\u0009\\\"\\\\/\"");
    CHECK(Again("\"\\u00e9\\u3042\"") == "\"\xC3\xA9\xE3\x81\x82\"");
    CHECK(Again("\"\\ud83d\\ude00\"") == "\"\xF0\x9F\x98\x80\"");
    // half of a pair: a mark in its place, the next escape as itself
    CHECK(Again("\"\\ud83d\\u0041\"") == "\"\xEF\xBF\xBD" "A\"");
    CHECK(Again("\"\\u12\"") == "!bad \\u escape");
    CHECK(Again("\"\\u12g4\"") == "!bad \\u escape");
    CHECK(Again("\"open") == "!unterminated string");
    CHECK(Again("\"open\\") == "!unterminated string");
}

void TestRefused() {
    CHECK(Again("") == "!unexpected end");
    CHECK(Again("{\"a\" 1}") == "!expected ':'");
    CHECK(Again("{a: 1}") == "!expected a key");
    CHECK(Again("{\"a\": 1") == "!expected ',' or '}'");
    CHECK(Again("[1 2]") == "!expected ',' or ']'");
    CHECK(Again("[1] 2") == "!text after the end");
    CHECK(Again("what") == "!unexpected character");
    CHECK(Again("nan") == "!a number out of range");
    CHECK(Again("[1e999]") == "!a number out of range");
    CHECK(Again(std::string(64, '[') + std::string(64, ']')) == std::string(64, '[') + std::string(64, ']'));
    CHECK(Again(std::string(100000, '[')) == "!nested too deeply");
}

void TestWriting() {
    const Json value = MakeObject({{"cmd", MakeString("Say")},
                                   {"n", MakeNumber(3)},
                                   {"big", MakeNumber(9007199254740991.0)},
                                   {"part", MakeNumber(0.1)},
                                   {"on", MakeBool(true)},
                                   {"none", Json()},
                                   {"list", MakeArray({MakeNumber(-1), MakeString("")})}});
    const std::string text = Dump(value);
    CHECK(text == "{\"cmd\":\"Say\",\"n\":3,\"big\":9007199254740991,\"part\":0.10000000000000001,\"on\":true,"
                  "\"none\":null,\"list\":[-1,\"\"]}");
    CHECK(Again(text) == text);
}

}  // namespace

int main() {
    TestReading();
    TestStrings();
    TestRefused();
    TestWriting();
    return Finish();
}
