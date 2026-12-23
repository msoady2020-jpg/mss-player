#include <string>

#include "mss/core/Json.h"
#include "test_framework.h"

using mss::JsonValue;

TEST(json_parses_scalars) {
    auto v = JsonValue::parse("{\"a\":1,\"b\":true,\"c\":\"x\",\"d\":null,\"e\":[1,2,3]}");
    CHECK(v.ok());
    CHECK_EQ(v.value().intAt("a"), 1);
    CHECK_EQ(v.value().boolAt("b"), true);
    CHECK_EQ(v.value().stringAt("c"), std::string("x"));
    CHECK(v.value().find("d") != nullptr);
    CHECK(v.value().find("d")->isNull());
    CHECK_EQ(v.value().find("e")->items().size(), static_cast<size_t>(3));
    CHECK_EQ(v.value().find("e")->items()[2].asInt(), 3);
}

TEST(json_handles_escapes_and_utf8) {
    auto v = JsonValue::parse(R"({"t":"a\"b\\c\n\u0645\u0631\u062d\u0628\u0627"})");
    CHECK(v.ok());
    const std::string text = v.value().stringAt("t");
    CHECK(text.find("a\"b\\c") == 0);
    CHECK(text.find("\n") != std::string::npos);
    CHECK(text.find("مرحبا") != std::string::npos);
}

TEST(json_rejects_garbage) {
    CHECK(!JsonValue::parse("{").ok());
    CHECK(!JsonValue::parse("{\"a\":}").ok());
    CHECK(!JsonValue::parse("[1,2").ok());
    CHECK(!JsonValue::parse("{\"a\":1} trailing").ok());
    CHECK(JsonValue::parse("").ok() == false);
}

TEST(json_roundtrip) {
    JsonValue root = JsonValue::object();
    root["name"] = JsonValue("MSS \"Player\"");
    root["version"] = JsonValue(2.1);
    JsonValue list = JsonValue::array();
    list.push(JsonValue(1));
    list.push(JsonValue(true));
    root["flags"] = list;

    const std::string dumped = root.dump();
    auto parsed = JsonValue::parse(dumped);
    CHECK(parsed.ok());
    CHECK_EQ(parsed.value().stringAt("name"), std::string("MSS \"Player\""));
    CHECK_NEAR(parsed.value().numberAt("version"), 2.1, 1e-9);
    CHECK_EQ(parsed.value().find("flags")->items()[1].asBool(), true);
}

TEST(json_numbers_keep_precision) {
    auto v = JsonValue::parse("{\"d\":7384.137,\"big\":1712345678901,\"neg\":-2.5e3}");
    CHECK(v.ok());
    CHECK_NEAR(v.value().numberAt("d"), 7384.137, 1e-9);
    CHECK_EQ(v.value().intAt("big"), static_cast<int64_t>(1712345678901LL));
    CHECK_NEAR(v.value().numberAt("neg"), -2500.0, 1e-9);
}

TEST(json_ffprobe_shape) {
    // Trimmed shape of `ffprobe -print_format json -show_format -show_streams`.
    const char* probe = R"({
      "streams": [
        {"index":0,"codec_type":"video","codec_name":"h264","width":1920,"height":1080,
         "r_frame_rate":"24000/1001","pix_fmt":"yuv420p","bit_rate":"5000000",
         "color_primaries":"bt709","color_transfer":"bt709"},
        {"index":1,"codec_type":"audio","codec_name":"aac","channels":6,"sample_rate":"48000",
         "tags":{"language":"ara","title":"Arabic 5.1"}}
      ],
      "format": {"filename":"/media/film.mkv","format_name":"matroska,webm","duration":"7384.137",
                 "size":"6200000000","bit_rate":"6700000","tags":{"title":"Film"}}
    })";
    auto v = JsonValue::parse(probe);
    CHECK(v.ok());
    CHECK_EQ(v.value().find("streams")->items().size(), static_cast<size_t>(2));
    CHECK_NEAR(v.value().find("format")->numberAt("duration"), 7384.137, 1e-6);
}
