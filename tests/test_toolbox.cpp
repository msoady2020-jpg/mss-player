#include <string>

#include "mss/media/Toolbox.h"
#include "test_framework.h"

using namespace mss::media;

namespace {
bool contains(const std::vector<std::string>& args, const std::string& value) {
    return std::find(args.begin(), args.end(), value) != args.end();
}
}  // namespace

TEST(toolbox_convert_builds_a_real_command) {
    ToolboxRequest request;
    request.task = ToolboxTask::Convert;
    request.input = "C:/media/in.mkv";
    request.output = "C:/media/out.mp4";
    const auto args = buildToolboxArgs(request);
    CHECK(contains(args, "-i"));
    CHECK(contains(args, request.input));
    CHECK(contains(args, request.output));
    CHECK(contains(args, "libx264"));
    CHECK(contains(args, "pipe:1"));
}

TEST(toolbox_extract_audio_drops_the_video) {
    ToolboxRequest request;
    request.task = ToolboxTask::ExtractAudio;
    request.input = "in.mp4";
    request.output = "out.mp3";
    const auto args = buildToolboxArgs(request);
    CHECK(contains(args, "-vn"));
    CHECK(contains(args, "libmp3lame"));
}

TEST(toolbox_contact_sheet_tiles_stills) {
    ToolboxRequest request;
    request.task = ToolboxTask::ContactSheet;
    request.input = "in.mkv";
    request.output = "sheet.png";
    request.frames = 12;
    request.columns = 4;
    const auto args = buildToolboxArgs(request);
    bool hasTile = false;
    for (const auto& arg : args) {
        if (arg.find("tile=4x3") != std::string::npos) hasTile = true;
    }
    CHECK(hasTile);
    CHECK(contains(args, "-frames:v"));
}

TEST(toolbox_integrity_check_decodes_to_null) {
    ToolboxRequest request;
    request.task = ToolboxTask::IntegrityCheck;
    request.input = "in.mkv";
    const auto args = buildToolboxArgs(request);
    CHECK(contains(args, "-f"));
    CHECK(contains(args, "null"));
    CHECK(!contains(args, "-progress"));
}

TEST(toolbox_progress_parsing) {
    bool done = false;
    const double half = parseFfmpegProgress("out_time_us=30000000", 60.0, done);
    CHECK(half > 0.49 && half < 0.51);
    CHECK(!done);
    const double end = parseFfmpegProgress("progress=end", 60.0, done);
    CHECK(end < 0.0);
    CHECK(done);
    const double nothing = parseFfmpegProgress("frame=12", 60.0, done);
    CHECK(nothing < 0.0);
}

TEST(toolbox_batch_rename_previews_names) {
    const auto plan = planBatchRename({"C:/media/a.mkv", "C:/media/b.mkv"}, "Trip", 1, true);
    CHECK_EQ(static_cast<int>(plan.size()), 2);
    CHECK_EQ(plan[0].to, std::string("C:/media/Trip 01.mkv"));
    CHECK_EQ(plan[1].to, std::string("C:/media/Trip 02.mkv"));
    CHECK(!plan[0].collision);

    const auto noExt = planBatchRename({"C:/media/a.mkv"}, "Clip", 1, false);
    CHECK_EQ(noExt[0].to, std::string("C:/media/Clip 01"));
}
