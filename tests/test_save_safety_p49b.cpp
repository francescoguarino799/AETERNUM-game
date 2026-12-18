// Phase 4.9B (docs/reports/PHASE_4_9B_SAVE_SAFETY_REPORT.md): the pieces under the quick save, the autosave streams and
// every manual save between sessions of the game: a file's version by its bytes (game::file_version), the lock between
// processes (game::ProcessLock) and the write checked under it (game::write_save_guarded). Two real processes are run by
// the scripts in artifacts/phase-4.9B; here, the same calls in one process, on temporary folders only.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "game/save_catalog.hpp"

namespace fs = std::filesystem;
using namespace aeternum;

namespace {

fs::path fresh_dir(const std::string& name) {
    const fs::path d = fs::temp_directory_path() / ("aeternum_p49b_" + name + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(d);
    return d;
}

void write_all(const fs::path& p, const std::string& text) { std::ofstream(p, std::ios::binary) << text; }

std::string read_all(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream o;
    o << in.rdbuf();
    return o.str();
}

}  // namespace

// The version follows the bytes: a change that keeps the size and the date (what the stamp of 4.9 could not see) is seen.
TEST(SaveSafety49B, VersionSeesAChangeOfTheSameSizeAndDate) {
    const fs::path d = fresh_dir("version");
    const fs::path f = d / "quicksave.json";
    EXPECT_FALSE(game::file_version(f).exists);
    write_all(f, "{\"a\":1}");
    const auto when = fs::last_write_time(f);
    const game::FileVersion before = game::file_version(f);
    EXPECT_TRUE(before.exists);
    EXPECT_TRUE(before.readable);
    EXPECT_EQ(before.size, 7u);
    write_all(f, "{\"a\":2}");
    fs::last_write_time(f, when);
    EXPECT_EQ(game::file_stamp(f), game::file_stamp(f));
    const game::FileVersion after = game::file_version(f);
    EXPECT_EQ(after.size, before.size);
    EXPECT_NE(after, before);
    std::string why;
    EXPECT_FALSE(game::save_unchanged(f, before, why));
    EXPECT_NE(why.find("un'altra sessione"), std::string::npos) << why;
    EXPECT_TRUE(game::save_unchanged(f, after, why)) << why;
    fs::remove_all(d);
}

// One holder at a time; released by its destructor, and the lock file goes with it (Windows: deleted on close).
TEST(SaveSafety49B, LockHasOneHolderAndIsReleased) {
    const fs::path d = fresh_dir("lock");
    const fs::path l = d / "sub" / "x.lock";
    {
        auto first = game::ProcessLock::acquire(l, 0);
        ASSERT_TRUE(first);
        EXPECT_FALSE(game::ProcessLock::acquire(l, 0));
        const auto t0 = std::chrono::steady_clock::now();
        EXPECT_FALSE(game::ProcessLock::acquire(l, 120));  // waits, then gives up
        EXPECT_GE(std::chrono::steady_clock::now() - t0, std::chrono::milliseconds(100));
    }
    auto again = game::ProcessLock::acquire(l, 0);
    EXPECT_TRUE(again);
    again.reset();
#ifdef _WIN32
    EXPECT_FALSE(fs::exists(l));
#endif
    fs::remove_all(d);
}

// The guarded write: checked and written in one hold of the folder's lock. Another holder (another session writing)
// makes it give up without writing; a file changed since it was known is not replaced; the expected one is.
TEST(SaveSafety49B, GuardedWriteChecksUnderTheLock) {
    const fs::path d = fresh_dir("guarded");
    const fs::path f = d / "quicksave.json";
    std::string error;
    game::FileVersion written;
    // A new file: expected absent.
    ASSERT_TRUE(game::write_save_guarded("uno", f, game::FileVersion{}, written, error, 50)) << error;
    EXPECT_EQ(read_all(f), "uno");
    EXPECT_EQ(written, game::file_version(f));
    const game::FileVersion known = written;
    // Expected absent, but there: refused.
    EXPECT_FALSE(game::write_save_guarded("due", f, game::FileVersion{}, written, error, 50));
    EXPECT_NE(error.find("comparso"), std::string::npos) << error;
    EXPECT_EQ(read_all(f), "uno");
    // Another session writes it: the known version no longer matches, the write is refused and the file stays.
    write_all(f, "dell'altra sessione");
    EXPECT_FALSE(game::write_save_guarded("tre", f, known, written, error, 50));
    EXPECT_NE(error.find("un'altra sessione"), std::string::npos) << error;
    EXPECT_EQ(read_all(f), "dell'altra sessione");
    // The version of now (a "Sovrascrivi comunque" after a question) is accepted.
    EXPECT_TRUE(game::write_save_guarded("quattro", f, game::file_version(f), written, error, 50)) << error;
    EXPECT_EQ(read_all(f), "quattro");
    // The folder's lock held by someone else: nothing written, in words.
    {
        auto other = game::ProcessLock::acquire(d / game::kWriteLockFile, 0);
        ASSERT_TRUE(other);
        EXPECT_FALSE(game::write_save_guarded("cinque", f, game::file_version(f), written, error, 50));
        EXPECT_NE(error.find("occupata"), std::string::npos) << error;
        EXPECT_EQ(read_all(f), "quattro");
    }
    EXPECT_TRUE(game::write_save_guarded("sei", f, game::file_version(f), written, error, 50)) << error;
    EXPECT_EQ(read_all(f), "sei");
    fs::remove_all(d);
}
