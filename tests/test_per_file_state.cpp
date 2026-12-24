#include "mss/settings/PerFileState.h"
#include "test_framework.h"

using namespace mss;

TEST(per_file_state_stores_and_reads) {
    PerFileStore store;
    FilePlaybackState state;
    state.volume = 1.25;
    state.hasVolume = true;
    store.set("C:/media/a.mkv", state);
    const auto found = store.get("C:/media/a.mkv");
    CHECK(found.has_value());
    CHECK(found && found->hasVolume);
    CHECK(found && found->volume > 1.2);
    CHECK(!store.get("C:/media/missing.mkv").has_value());
}

TEST(per_file_state_drops_oldest_when_full) {
    PerFileStore store;
    for (int i = 0; i < 5; ++i) {
        FilePlaybackState state;
        state.speed = 1.0 + i * 0.1;
        state.hasSpeed = true;
        store.set("file" + std::to_string(i), state, 3);
    }
    CHECK_EQ(static_cast<int>(store.size()), 3);
    CHECK(!store.get("file0").has_value());
    CHECK(store.get("file4").has_value());
}

TEST(per_file_state_forgets_cleared_entries) {
    PerFileStore store;
    FilePlaybackState state;
    state.volume = 0.5;
    state.hasVolume = true;
    store.set("a", state);
    store.set("a", FilePlaybackState{});
    CHECK_EQ(static_cast<int>(store.size()), 0);
}

TEST(per_file_state_round_trips_through_load) {
    PerFileStore store;
    FilePlaybackState state;
    state.volume = 0.8;
    state.speed = 1.5;
    state.hasVolume = true;
    state.hasSpeed = true;
    store.set("b", state);
    PerFileStore other;
    other.load(store.entries());
    const auto found = other.get("b");
    CHECK(found.has_value());
    CHECK(found && found->hasSpeed);
    CHECK(found && found->speed > 1.4);
}

TEST(series_audio_prefs_remember_the_track_per_show) {
    SeriesAudioPrefs prefs;
    CHECK(!prefs.get("Dark S01").has_value());
    prefs.set("Dark S01", "ara");
    const auto found = prefs.get("Dark S01");
    CHECK(found.has_value());
    CHECK(found && *found == "ara");
    prefs.set("Dark S01", "");
    CHECK(!prefs.get("Dark S01").has_value());
}

TEST(series_audio_prefs_derive_a_key_from_the_path) {
    CHECK_EQ(SeriesAudioPrefs::seriesKeyFor("C:/tv/Dark/S01E01.mkv", "Dark"), std::string("Dark"));
    CHECK_EQ(SeriesAudioPrefs::seriesKeyFor("C:/tv/Dark/S01E01.mkv", ""), std::string("Dark"));
    CHECK_EQ(SeriesAudioPrefs::seriesKeyFor("episode.mkv", ""), std::string());
}
