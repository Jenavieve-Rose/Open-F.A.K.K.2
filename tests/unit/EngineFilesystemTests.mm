// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the engine filesystem on the retail data: census (T1.4),
// search order (T1.5), mixed-case and backslash paths (T1.9) and the write
// guard (audit A1.4). Retail tests skip when the game data is absent.

#import "EngineSupport.h"
#import "TestSupport.h"

#include "fakk/gamedata.h"

#include <cctype>
#include <cstring>
#include <map>
#include <sys/stat.h>
#include <unistd.h>

using enginetest::FilesystemUp;
using enginetest::MakeTempDirectory;
using enginetest::ReadDiskFile;
using enginetest::ReadEngineFile;
using enginetest::WriteDiskFile;

static std::string PakBytes(XCTestCase *test, const std::string &pakPath, const std::string &name)
{
    std::string error;
    auto        pak = fakk::PakFile::Open(pakPath, &error);
    if (!pak) {
        XCTFail(@"cannot open %s: %s", pakPath.c_str(), error.c_str());
        return std::string();
    }
    const fakk::PakEntry *entry = pak->find(name);
    if (!entry) {
        XCTFail(@"%s has no %s", pakPath.c_str(), name.c_str());
        return std::string();
    }
    std::vector<uint8_t> bytes;
    if (!pak->read(*entry, bytes, &error)) {
        XCTFail(@"cannot read %s from %s: %s", name.c_str(), pakPath.c_str(), error.c_str());
    }
    (void)test;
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

@interface EngineFilesystemTests : XCTestCase
@end

@implementation EngineFilesystemTests

- (void)setUp
{
    enginetest::CoreInit();
}

// MARK: T1.4

- (void)testEngineCensusMatchesFormatLibrary
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);
    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t14")));

    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(fakkDir, data, &error), @"%s", error.c_str());

    XCTAssertEqual(static_cast<size_t>(FS_PackFileCount()), data.fileCount());
    XCTAssertEqual(FS_PackFileCount(), 12246, @"the retail game has 12,246 files in pak0, pak1, pak4 and pak5");
}

// MARK: T1.5

- (void)testLaterPaksOverrideEarlierOnes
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
        const std::string winner = PakBytes(self, fakkDir + "/" + c.winner + ".pk3", c.file);
        const std::string loser  = PakBytes(self, fakkDir + "/" + c.loser + ".pk3", c.file);
        XCTAssertNotEqual(winner, loser, @"%s should differ between %s and %s", c.file, c.winner, c.loser);

        std::string engine;
        XCTAssertTrue(ReadEngineFile(c.file, &engine), @"%s", c.file);
        XCTAssertTrue(engine == winner, @"%s should come from %s", c.file, c.winner);
    }
}

- (void)testLanguagePakOverlaysPak1Only
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);
    const std::string deuPak   = fakkDir + "/deu/pak1.pk3";
    const std::string lip      = "sound/dialog/eden/aerial/badman.lip";
    const std::string english  = PakBytes(self, fakkDir + "/pak1.pk3", lip);
    const std::string german   = PakBytes(self, deuPak, lip);
    const std::string pak5Urc  = PakBytes(self, fakkDir + "/pak5.pk3", "ui/cheats.urc");
    XCTAssertNotEqual(english, german);

    std::string engine;
    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t15-enu")));
    XCTAssertTrue(ReadEngineFile(lip, &engine));
    XCTAssertTrue(engine == english, @"no fs_language: pak1 wins");

    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t15-deu"), "deu"));
    XCTAssertTrue(ReadEngineFile(lip, &engine));
    XCTAssertTrue(engine == german, @"fs_language deu: deu/pak1 overlays pak1");
    XCTAssertTrue(ReadEngineFile("ui/cheats.urc", &engine));
    XCTAssertTrue(engine == pak5Urc, @"the language pak sits below pak4 and pak5");

    // Back to the default for the tests that follow.
    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t15-reset")));
}

- (void)testWritePathBeatsRetailFolderBeatsPk3
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);

    // A copy of the retail layout (symbolic links to the paks) with one loose
    // file that shadows a pk3 entry, so the real retail folder is never written.
    const std::string base   = MakeTempDirectory("t15-base");
    const std::string mirror = base + "/fakk";
    mkdir(mirror.c_str(), 0755);
    for (const char *pak : {"pak0.pk3", "pak1.pk3", "pak4.pk3", "pak5.pk3"}) {
        XCTAssertEqual(symlink((fakkDir + "/" + pak).c_str(), (mirror + "/" + pak).c_str()), 0);
    }
    std::string defaultCfg;
    XCTAssertTrue(ReadDiskFile(fakkDir + "/default.cfg", &defaultCfg));
    XCTAssertTrue(WriteDiskFile(mirror + "/default.cfg", defaultCfg));

    const std::string file      = "ui/maps.urc";
    const std::string pakCopy   = PakBytes(self, fakkDir + "/pak5.pk3", file);
    const std::string looseCopy = "// loose copy in the retail folder\n";
    const std::string homeCopy  = "// copy in the write path\n";
    XCTAssertTrue(WriteDiskFile(mirror + "/" + file, looseCopy));

    const std::string writePath = MakeTempDirectory("t15-home");
    XCTAssertTrue(FilesystemUp(mirror, writePath));

    std::string engine;
    XCTAssertTrue(ReadEngineFile(file, &engine));
    XCTAssertTrue(engine == looseCopy, @"retail folder beats pk3");

    XCTAssertTrue(WriteDiskFile(writePath + "/" BASEGAME "/" + file, homeCopy));
    XCTAssertTrue(ReadEngineFile(file, &engine));
    XCTAssertTrue(engine == homeCopy, @"write path beats retail folder");

    unlink((writePath + "/" BASEGAME "/" + file).c_str());
    unlink((mirror + "/" + file).c_str());
    XCTAssertTrue(ReadEngineFile(file, &engine));
    XCTAssertTrue(engine == pakCopy, @"with no loose copies the pk3 is used");

    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t15-reset")));
}

// MARK: T1.9

// 40 pk3 files and 10 loose files, each read back through a mangled path.
- (void)checkMixedCasePathsWithWritePath:(const std::string &)writePath fakkDir:(const std::string &)fakkDir
{
    XCTAssertTrue(FilesystemUp(fakkDir, writePath));

    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(fakkDir, data, &error), @"%s", error.c_str());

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
            XCTFail(@"pk3 path did not resolve: %s", mangled.c_str());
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
            XCTFail(@"loose path did not resolve: %s (on disk %s)", mangled.c_str(), onDisk.c_str());
        }
    }
    XCTAssertEqual(resolved, 50);
}

- (void)testMixedCaseAndBackslashPathsResolve
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);
    [self checkMixedCasePathsWithWritePath:MakeTempDirectory("t19") fakkDir:fakkDir];
    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t19-reset")));
}

static int RunTool(NSString *tool, NSArray<NSString *> *arguments)
{
    NSTask *task        = [[NSTask alloc] init];
    task.executableURL  = [NSURL fileURLWithPath:tool];
    task.arguments      = arguments;
    task.standardOutput = NSFileHandle.fileHandleWithNullDevice;
    task.standardError  = NSFileHandle.fileHandleWithNullDevice;
    NSError *error      = nil;
    if (![task launchAndReturnError:&error]) {
        return -1;
    }
    [task waitUntilExit];
    return task.terminationStatus;
}

- (void)testMixedCaseAndBackslashPathsResolveOnCaseSensitiveVolume
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);

    const std::string scratch = MakeTempDirectory("t19-cs");
    NSString         *image   = [@(scratch.c_str()) stringByAppendingPathComponent:@"cs.dmg"];
    NSString         *mount   = [@(scratch.c_str()) stringByAppendingPathComponent:@"volume"];
    [NSFileManager.defaultManager createDirectoryAtPath:mount withIntermediateDirectories:YES attributes:nil error:nil];

    XCTAssertEqual(RunTool(@"/usr/bin/hdiutil", @[ @"create", @"-size", @"32m", @"-fs", @"Case-sensitive APFS",
                                                   @"-volname", @"OpenFAKK2CS", image ]),
                   0, @"hdiutil create");
    XCTAssertEqual(RunTool(@"/usr/bin/hdiutil", @[ @"attach", @"-nobrowse", @"-noverify", @"-mountpoint", mount, image ]), 0,
                   @"hdiutil attach");

    // Prove the volume really is case-sensitive.
    const std::string volume = mount.fileSystemRepresentation;
    XCTAssertTrue(WriteDiskFile(volume + "/probe.txt", "x"));
    struct stat info;
    XCTAssertNotEqual(stat((volume + "/PROBE.TXT").c_str(), &info), 0, @"volume is not case-sensitive");

    [self checkMixedCasePathsWithWritePath:volume + "/home" fakkDir:fakkDir];

    XCTAssertTrue(FilesystemUp(fakkDir, MakeTempDirectory("t19-cs-reset")));
    RunTool(@"/usr/bin/hdiutil", @[ @"detach", @"-force", mount ]);
}

// MARK: A1.4

- (void)testWritePathGuardRejectsTraversalAndAbsolutePaths
{
    const char *refused[] = {
        "", "/etc/passwd", "\\windows\\system.ini", "C:/autoexec.bat", "c:relative", "../escape.txt",
        "..", "a/../../b", "a\\..\\..\\b", "maps/..", "foo::bar", "tab\there", "line\nbreak",
    };
    for (const char *path : refused) {
        XCTAssertFalse(FS_IsSafeWritePath(path), @"should refuse \"%s\"", path);
    }
    XCTAssertFalse(FS_IsSafeWritePath(NULL));

    const char *allowed[] = {
        "config.cfg", "save/slot1/quick.ssv", "screenshots\\shot0001.tga", "a..b/name..ext", ".hidden", "dir/./file",
    };
    for (const char *path : allowed) {
        XCTAssertTrue(FS_IsSafeWritePath(path), @"should allow \"%s\"", path);
    }
}

- (void)testWritesOutsideTheWritePathAreRefused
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

    struct stat info;
    XCTAssertNotEqual(stat((writePath + "/escape.txt").c_str(), &info), 0);
    XCTAssertNotEqual(stat((writePath + "/escape.cfg").c_str(), &info), 0);
    XCTAssertNotEqual(stat((writePath + "/escape.bin").c_str(), &info), 0);
    XCTAssertNotEqual(stat("/tmp/openfakk2-absolute.txt", &info), 0);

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

@end
