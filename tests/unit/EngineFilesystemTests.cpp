// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the engine filesystem on the retail data: census (T1.4),
// search order (T1.5), mixed-case and backslash paths (T1.9) and the write
// guard (audit A1.4). Retail tests skip when the game data is absent.

#include "EngineSupport.h"
#include "TestSupport.h"

#include "fakk/gamedata.h"

#include <cctype>
#include <cstring>
#include <map>
#include <cstdio>

using enginetest::FilesystemUp;
using enginetest::MakeTempDirectory;
using enginetest::ReadDiskFile;
using enginetest::ReadEngineFile;
using enginetest::WriteDiskFile;

static std::string PakBytes(const std::string &pakPath, const std::string &name)
{
    std::string error;
    auto        pak = fakk::PakFile::Open(pakPath, &error);
    if (!pak) {
        XCTFail("cannot open %s: %s", pakPath.c_str(), error.c_str());
        return std::string();
    }
    const fakk::PakEntry *entry = pak->find(name);
    if (!entry) {
        XCTFail("%s has no %s", pakPath.c_str(), name.c_str());
        return std::string();
    }
    std::vector<uint8_t> bytes;
    if (!pak->read(*entry, bytes, &error)) {
        XCTFail("cannot read %s from %s: %s", name.c_str(), pakPath.c_str(), error.c_str());
    }
    return std::string(bytes.begin(), bytes.end());
}

// Scrambles letter case and swaps some separators for backslashes.
static std::string Mangle(const std::string &path, uint32_t &state)
{
    std::string out = path;
    for (char &c : out) {
        state = state * 1664525u + 1013904223u;
        if (c == '/') {
            c = (state >> 28) & 1 ? '\\' : '/';
        } else if (std::isalpha(static_cast<unsigned char>(c))) {
            c = static_cast<char>((state >> 30) & 1 ? std::toupper(static_cast<unsigned char>(c))
                                                     : std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return out;
}


FAKK_SETUP(EngineFilesystemTests)
{
    enginetest::CoreInit();
}

// T1.4

FAKK_TEST(EngineFilesystemTests, testEngineCensusMatchesFormatLibrary)
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);
    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t14")));

    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(fakkDir, data, &error), "%s", error.c_str());

    XCTAssertEqual(static_cast<size_t>(FS_PackFileCount()), data.fileCount());
    XCTAssertEqual(FS_PackFileCount(), 12246, "the retail game has 12,246 files in pak0, pak1, pak4 and pak5");
}

// T1.5

FAKK_TEST(EngineFilesystemTests, testLaterPaksOverrideEarlierOnes)
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);
    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t15-paks")));

    // Each file exists, with different bytes, in both paks named.
    const struct {
        const char *file;
        const char *winner;
        const char *loser;
    } cases[] = {
        {"fonts/verdana-12.ritualfont", "pak5", "pak0"},
        {"ui/cheats.urc", "pak5", "pak4"},
        {"textures/menu/exit.ftx", "pak5", "pak1"},
        {"maps/blood.scr", "pak4", "pak0"},
    };
    for (const auto &c : cases) {
        const std::string winner = PakBytes(fakkDir + "/" + c.winner + ".pk3", c.file);
        const std::string loser  = PakBytes(fakkDir + "/" + c.loser + ".pk3", c.file);
        XCTAssertNotEqual(winner, loser, "%s should differ between %s and %s", c.file, c.winner, c.loser);

        std::string engine;
        XCTAssertTrue(ReadEngineFile(c.file, &engine), "%s", c.file);
        XCTAssertTrue(engine == winner, "%s should come from %s", c.file, c.winner);
    }
}

FAKK_TEST(EngineFilesystemTests, testLanguagePakOverlaysPak1Only)
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);
    const std::string deuPak   = fakkDir + "/deu/pak1.pk3";
    const std::string lip      = "sound/dialog/eden/aerial/badman.lip";
    const std::string english  = PakBytes(fakkDir + "/pak1.pk3", lip);
    const std::string german   = PakBytes(deuPak, lip);
    const std::string pak5Urc  = PakBytes(fakkDir + "/pak5.pk3", "ui/cheats.urc");
    XCTAssertNotEqual(english, german);

    std::string engine;
    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t15-enu")));
    XCTAssertTrue(ReadEngineFile(lip, &engine));
    XCTAssertTrue(engine == english, "no fs_language: pak1 wins");

    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t15-deu"), "deu"));
    XCTAssertTrue(ReadEngineFile(lip, &engine));
    XCTAssertTrue(engine == german, "fs_language deu: deu/pak1 overlays pak1");
    XCTAssertTrue(ReadEngineFile("ui/cheats.urc", &engine));
    XCTAssertTrue(engine == pak5Urc, "the language pak sits below pak4 and pak5");

    // Back to the default for the tests that follow.
    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t15-reset")));
}

FAKK_TEST(EngineFilesystemTests, testWritePathBeatsRetailFolderBeatsPk3)
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);

    // A copy of the retail layout (links to the paks) with one loose
    // file that shadows a pk3 entry, so the real retail folder is never written.
    const std::string base   = MakeTempDirectory("t15-base");
    const std::string mirror = base + "/fakk";
    fakktest::MakeDirectories(mirror);
    for (const char *pak : {"pak0.pk3", "pak1.pk3", "pak4.pk3", "pak5.pk3"}) {
        XCTAssertTrue(fakktest::LinkFile(fakkDir + "/" + pak, mirror + "/" + pak));
    }
    std::string defaultCfg;
    XCTAssertTrue(ReadDiskFile(fakkDir + "/default.cfg", &defaultCfg));
    XCTAssertTrue(WriteDiskFile(mirror + "/default.cfg", defaultCfg));

    const std::string file      = "ui/maps.urc";
    const std::string pakCopy   = PakBytes(fakkDir + "/pak5.pk3", file);
    const std::string looseCopy = "// loose copy in the retail folder\n";
    const std::string homeCopy  = "// copy in the write path\n";
    XCTAssertTrue(WriteDiskFile(mirror + "/" + file, looseCopy));

    const std::string writePath = MakeTempDirectory("t15-home");
    XCTAssertTrue(FilesystemUp(mirror, writePath));

    std::string engine;
    XCTAssertTrue(ReadEngineFile(file, &engine));
    XCTAssertTrue(engine == looseCopy, "retail folder beats pk3");

    XCTAssertTrue(WriteDiskFile(writePath + "/" BASEGAME "/" + file, homeCopy));
    XCTAssertTrue(ReadEngineFile(file, &engine));
    XCTAssertTrue(engine == homeCopy, "write path beats retail folder");

    std::remove((writePath + "/" BASEGAME "/" + file).c_str());
    std::remove((mirror + "/" + file).c_str());
    XCTAssertTrue(ReadEngineFile(file, &engine));
    XCTAssertTrue(engine == pakCopy, "with no loose copies the pk3 is used");

    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t15-reset")));
}

// T1.9

// 40 pk3 files and 10 loose files, each read back through a mangled path.
static void CheckMixedCasePaths(const std::string &writePath, const std::string &fakkDir)
{
    XCTAssertTrue(FilesystemUp(fakkDir, writePath));

    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(fakkDir, data, &error), "%s", error.c_str());

    std::map<std::string, bool> seen;
    std::vector<std::string>    picks;
    size_t                      index = 0;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.isDirectory() || seen[entry.key]) {
                continue;
            }
            seen[entry.key] = true;
            if (index++ % 300 == 7 && picks.size() < 40) {
                picks.push_back(entry.key);
            }
        }
    }
    XCTAssertEqual(picks.size(), 40u);

    uint32_t state = 0x7191u;
    int      resolved = 0;
    for (const std::string &key : picks) {
        const fakk::PakFile  *owner = nullptr;
        const fakk::PakEntry *entry = data.find(key, &owner);
        std::vector<uint8_t>  expected;
        XCTAssertTrue(entry && owner->read(*entry, expected, &error));

        const std::string mangled = Mangle(key, state);
        std::string       engine;
        if (ReadEngineFile(mangled, &engine) && engine == std::string(expected.begin(), expected.end())) {
            ++resolved;
        } else {
            XCTFail("pk3 path did not resolve: %s", mangled.c_str());
        }
    }

    for (int i = 0; i < 10; ++i) {
        const std::string onDisk   = "Mixed/CaseDir" + std::to_string(i % 3) + "/Loose_File" + std::to_string(i) + ".TxT";
        const std::string contents = "loose file " + std::to_string(i);
        XCTAssertTrue(WriteDiskFile(writePath + "/" BASEGAME "/" + onDisk, contents));

        const std::string mangled = Mangle(onDisk, state);
        std::string       engine;
        if (ReadEngineFile(mangled, &engine) && engine == contents) {
            ++resolved;
        } else {
            XCTFail("loose path did not resolve: %s (on disk %s)", mangled.c_str(), onDisk.c_str());
        }
    }
    XCTAssertEqual(resolved, 50);
}

FAKK_TEST(EngineFilesystemTests, testMixedCaseAndBackslashPathsResolve)
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);
    CheckMixedCasePaths(MakeTempDirectory("t19"), fakkDir);
    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t19-reset")));
}

// The same check on a case-sensitive file system: a disk image formatted
// case-sensitive APFS on macOS, the temporary folder on Linux. Windows file
// systems are case-insensitive, so there the test has nothing to prove.
FAKK_TEST(EngineFilesystemTests, testMixedCaseAndBackslashPathsResolveOnCaseSensitiveVolume)
{
#if defined(_WIN32)
    XCTSkip("Windows file systems are case-insensitive");
#else
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);
    const std::string scratch = MakeTempDirectory("t19-cs");
#if defined(__APPLE__)
    const std::string image = scratch + "/cs.dmg";
    const std::string mount = scratch + "/volume";
    fakktest::MakeDirectories(mount);
    XCTAssertEqual(fakktest::RunProcess("/usr/bin/hdiutil",
                                        {"create", "-size", "32m", "-fs", "Case-sensitive APFS", "-volname",
                                         "OpenFAKK2CS", image},
                                        {}, nullptr),
                   0, "hdiutil create");
    XCTAssertEqual(fakktest::RunProcess("/usr/bin/hdiutil",
                                        {"attach", "-nobrowse", "-noverify", "-mountpoint", mount, image}, {}, nullptr),
                   0, "hdiutil attach");
    const std::string volume = mount;
#else
    const std::string volume = scratch;
#endif

    // Prove the volume really is case-sensitive.
    XCTAssertTrue(WriteDiskFile(volume + "/probe.txt", "x"));
    std::string ignored;
    XCTAssertFalse(ReadDiskFile(volume + "/PROBE.TXT", &ignored), "volume is not case-sensitive");

    CheckMixedCasePaths(volume + "/home", fakkDir);

    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t19-cs-reset")));
#if defined(__APPLE__)
    fakktest::RunProcess("/usr/bin/hdiutil", {"detach", "-force", mount}, {}, nullptr);
#endif
#endif // !_WIN32
}

// A1.4

FAKK_TEST(EngineFilesystemTests, testWritePathGuardRejectsTraversalAndAbsolutePaths)
{
    const char *refused[] = {
        "", "/etc/passwd", "\\windows\\system.ini", "C:/autoexec.bat", "c:relative", "../escape.txt",
        "..", "a/../../b", "a\\..\\..\\b", "maps/..", "foo::bar", "tab\there", "line\nbreak",
    };
    for (const char *path : refused) {
        XCTAssertFalse(FS_IsSafeWritePath(path), "should refuse \"%s\"", path);
    }
    XCTAssertFalse(FS_IsSafeWritePath(NULL));

    const char *allowed[] = {
        "config.cfg", "save/slot1/quick.ssv", "screenshots\\shot0001.tga", "a..b/name..ext", ".hidden", "dir/./file",
    };
    for (const char *path : allowed) {
        XCTAssertTrue(FS_IsSafeWritePath(path), "should allow \"%s\"", path);
    }
}

FAKK_TEST(EngineFilesystemTests, testWritesOutsideTheWritePathAreRefused)
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);
    const std::string writePath = MakeTempDirectory("a14");
    XCTAssertTrue(FilesystemUp(fakkDir, writePath));

    XCTAssertEqual(FS_FOpenFileWrite_HomeData("../escape.txt"), 0);
    XCTAssertEqual(FS_FOpenTextFileWrite_HomeData("../escape.cfg"), 0);
    XCTAssertEqual(FS_FOpenFileAppend_HomeData("../../escape.log"), 0);
    XCTAssertEqual(FS_FOpenFileWrite_HomeData("/tmp/openfakk2-absolute.txt"), 0);
    XCTAssertTrue(FS_PrepFileWrite("../escape.dat") == NULL);
    FS_WriteFile("a/../../escape.bin", "x", 1);

    std::string ignored;
    XCTAssertFalse(ReadDiskFile(writePath + "/escape.txt", &ignored));
    XCTAssertFalse(ReadDiskFile(writePath + "/escape.cfg", &ignored));
    XCTAssertFalse(ReadDiskFile(writePath + "/escape.bin", &ignored));
    XCTAssertFalse(ReadDiskFile("/tmp/openfakk2-absolute.txt", &ignored));

    // An ordinary relative write still works and lands under the write path.
    fileHandle_t handle = FS_FOpenFileWrite_HomeData("save/test/ok.txt");
    XCTAssertNotEqual(handle, 0);
    FS_Write("ok", 2, handle);
    FS_FCloseFile(handle);
    std::string contents;
    XCTAssertTrue(ReadDiskFile(writePath + "/" BASEGAME "/save/test/ok.txt", &contents));
    XCTAssertEqual(contents, std::string("ok"));

    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("a14-reset")));
}

