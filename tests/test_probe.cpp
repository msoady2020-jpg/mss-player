#include <string>

#include "mss/core/Json.h"
#include "mss/media/MediaProbe.h"
#include "mss/media/SceneDetector.h"
#include "test_framework.h"

using namespace mss;
using namespace mss::media;

namespace {

const char* kFfprobeUhdHevc = R"({
  "streams": [
    {
      "index": 0,
      "codec_name": "hevc",
      "codec_type": "video",
      "width": 3840,
      "height": 2160,
      "pix_fmt": "yuv420p10le",
      "r_frame_rate": "24000/1001",
      "avg_frame_rate": "24000/1001",
      "bit_rate": "18000000",
      "color_primaries": "bt2020",
      "color_transfer": "smpte2084",
      "color_space": "bt2020nc",
      "disposition": {"default": 1, "forced": 0},
      "tags": {"language": "und", "title": "Main"}
    },
    {
      "index": 1,
      "codec_name": "aac",
      "codec_type": "audio",
      "channels": 6,
      "sample_rate": "48000",
      "bit_rate": "384000",
      "disposition": {"default": 1},
      "tags": {"language": "ara", "title": "Arabic 5.1"}
    },
    {
      "index": 2,
      "codec_name": "subrip",
      "codec_type": "subtitle",
      "disposition": {"default": 0, "forced": 0},
      "tags": {"language": "eng"}
    }
  ],
  "format": {
    "filename": "/media/Movie.mkv",
    "format_name": "matroska,webm",
    "duration": "7384.137000",
    "size": "6200000000",
    "bit_rate": "6700000",
    "tags": {"title": "The Movie"}
  }
})";

}  // namespace

TEST(probe_parses_uhd_hevc) {
    const ProbeResult result = MediaProbe::parseJson(kFfprobeUhdHevc, "/media/Movie.mkv");
    CHECK(result.ok);
    CHECK(result.info.hasVideo);
    CHECK(result.info.hasAudio);
    CHECK_EQ(result.info.width, 3840);
    CHECK_EQ(result.info.height, 2160);
    CHECK_NEAR(result.info.durationSec, 7384.137, 1e-6);
    CHECK_EQ(result.info.videoCodec, std::string("hevc"));
    CHECK_EQ(result.info.audioCodec, std::string("aac"));
    CHECK_EQ(result.info.audioChannels, 6);
    CHECK_EQ(result.info.bitDepth, 10);
    CHECK(result.info.hdr10);
    CHECK(!result.info.dolbyVision);
    CHECK_EQ(result.info.container, std::string("matroska,webm"));
    CHECK_EQ(result.info.title, std::string("The Movie"));
    CHECK_NEAR(result.info.fps, 24000.0 / 1001.0, 1e-6);
    CHECK(result.info.is4K());
    CHECK_EQ(result.info.tracks.size(), static_cast<size_t>(3));
    CHECK(result.info.tracks[1].type == TrackType::Audio);
    CHECK_EQ(result.info.tracks[1].lang, std::string("ara"));
    CHECK_EQ(result.info.tracks[1].title, std::string("Arabic 5.1"));
    CHECK(result.info.tracks[0].isDefault);
    CHECK(result.info.tracks[2].type == TrackType::Subtitle);
}

TEST(probe_handles_dolby_vision_side_data) {
    const char* json = R"({
      "streams": [{"index":0,"codec_name":"hevc","codec_type":"video","width":1920,"height":1080,
                   "pix_fmt":"yuv420p10le","r_frame_rate":"25/1",
                   "side_data_list":[{"side_data_type":"DOVI configuration record","dv_profile":8}]}],
      "format": {"format_name":"mov,mp4","duration":"60.0","size":"1000"}
    })";
    const ProbeResult result = MediaProbe::parseJson(json, "clip.mp4");
    CHECK(result.ok);
    CHECK(result.info.dolbyVision);
}

TEST(probe_rejects_garbage) {
    const ProbeResult result = MediaProbe::parseJson("not json", "x.mkv");
    CHECK(!result.ok);
    CHECK(!result.error.empty());

    const ProbeResult empty = MediaProbe::parseJson("{}", "x.mkv");
    CHECK(!empty.ok);
}

TEST(probe_reads_rotation_and_audio_only) {
    const char* json = R"({
      "streams": [{"index":0,"codec_name":"mp3","codec_type":"audio","channels":2,"sample_rate":"44100",
                   "tags":{"language":"eng"}}],
      "format": {"format_name":"mp3","duration":"215.5","size":"5000000"}
    })";
    const ProbeResult result = MediaProbe::parseJson(json, "song.mp3");
    CHECK(result.ok);
    CHECK(!result.info.hasVideo);
    CHECK(result.info.hasAudio);
    CHECK_NEAR(result.info.durationSec, 215.5, 1e-6);
}

TEST(scene_parser_reads_showinfo_lines) {
    const std::string log =
        "[Parsed_showinfo_1 @ 0x55] n:0 pts:1234 pts_time:12.345 pos:1234 fmt:yuv420p\n"
        "[Parsed_showinfo_1 @ 0x55] n:1 pts:2234 pts_time:22.345 pos:2234 fmt:yuv420p\n"
        "[Parsed_showinfo_1 @ 0x55] n:2 pts:3234 pts_time:32.345 pos:3234 fmt:yuv420p\n"
        "[out#0/null @ 0x55] frame= 120 fps=0.0 q=-0.0 size=N/A time=00:00:04.80\n";
    const auto markers = SceneDetector::parseShowInfo(log);
    CHECK_EQ(markers.size(), static_cast<size_t>(3));
    CHECK_NEAR(markers[1].timeSec, 22.345, 1e-6);

    const auto chapters = SceneDetector::toChapters(markers);
    CHECK_EQ(chapters.size(), static_cast<size_t>(4));
    CHECK_EQ(chapters[0].title, std::string("Start"));
    CHECK_NEAR(chapters[1].startSec, 12.345, 1e-6);
}
