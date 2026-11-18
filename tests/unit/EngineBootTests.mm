// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - headless boot: fakkded mounts the retail data, runs
// default.cfg and quits cleanly. (Suite T1.8)

#import "EngineSupport.h"
#import "TestSupport.h"

@interface EngineBootTests : XCTestCase
@end

@implementation EngineBootTests

// fakkded is built beside the test bundle (the test target depends on it).
static NSString *FakkdedPath(void)
{
    NSURL *products = [NSBundle bundleForClass:[EngineBootTests class]].bundleURL.URLByDeletingLastPathComponent;
    return [products URLByAppendingPathComponent:@"fakkded"].path;
}

- (void)testHeadlessBootExitsCleanlyWithinFiveSeconds
{
    FAKK_REQUIRE_RETAIL_DATA(fakkDir);

    NSString *tool = FakkdedPath();
    XCTAssertTrue([NSFileManager.defaultManager isExecutableFileAtPath:tool], @"fakkded not found at %@", tool);

    const std::string writePath = enginetest::MakeTempDirectory("t18");

    NSTask *task       = [[NSTask alloc] init];
    task.executableURL = [NSURL fileURLWithPath:tool];
    task.arguments     = @[ @"+set", @"dedicated", @"1", @"+set", @"fs_homepath", @(writePath.c_str()), @"+exec",
                            @"default.cfg", @"+quit" ];
    NSMutableDictionary *environment = [NSProcessInfo.processInfo.environment mutableCopy];
    environment[@"FAKK2_DATA_DIR"]   = @(fakkDir.c_str());
    task.environment                 = environment;

    NSPipe *output      = [NSPipe pipe];
    task.standardOutput = output;
    task.standardError  = output;

    NSError *error = nil;
    XCTAssertTrue([task launchAndReturnError:&error], @"%@", error);
    const CFAbsoluteTime start = CFAbsoluteTimeGetCurrent();

    // Read while it runs so a full pipe cannot stall it.
    NSData *bytes = [output.fileHandleForReading readDataToEndOfFile];
    while (task.running && CFAbsoluteTimeGetCurrent() - start < 10.0) {
        [NSThread sleepForTimeInterval:0.01];
    }
    const double seconds = CFAbsoluteTimeGetCurrent() - start;
    if (task.running) {
        [task terminate];
        XCTFail(@"fakkded did not exit");
        return;
    }

    NSString *log = [[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding];
    XCTAssertEqual(task.terminationReason, NSTaskTerminationReasonExit);
    XCTAssertEqual(task.terminationStatus, 0, @"%@", log);
    XCTAssertLessThan(seconds, 5.0);

    XCTAssertTrue([log containsString:@"12246 files in pk3 files"], @"%@", log);
    XCTAssertTrue([log containsString:@"execing default.cfg"], @"%@", log);
    XCTAssertTrue([log containsString:@"Common Initialization Complete"], @"%@", log);

    for (NSString *line in [log componentsSeparatedByCharactersInSet:NSCharacterSet.newlineCharacterSet]) {
        NSString *lower = line.lowercaseString;
        XCTAssertFalse([lower containsString:@"error"] || [lower containsString:@"warning"], @"log line: %@", line);
    }
}

@end
