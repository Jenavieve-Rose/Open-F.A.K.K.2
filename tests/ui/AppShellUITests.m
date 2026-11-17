// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - UI tests for the phase 0 app shell. (Suite T0, test T0.8)
//
// The shell must accept a "fakk" folder, reject a folder without pak0.pk3,
// and remember the accepted folder across launches. The folders are built in
// a temporary directory, so no retail data is needed. Settings go to a
// private defaults suite so the user's own choice is left alone.

#import <XCTest/XCTest.h>

static NSString *const kSuite = @"org.openfakk2.uitests";

@interface AppShellUITests : XCTestCase
@end

@implementation AppShellUITests {
    NSString *_root;
    NSString *_goodFolder;
    NSString *_badFolder;
}

- (BOOL)setUpWithError:(NSError **)error
{
    self.continueAfterFailure = NO;

    NSFileManager *fm = NSFileManager.defaultManager;
    _root       = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    _goodFolder = [_root stringByAppendingPathComponent:@"good/fakk"];
    _badFolder  = [_root stringByAppendingPathComponent:@"bad/fakk"];
    [fm createDirectoryAtPath:_goodFolder withIntermediateDirectories:YES attributes:nil error:error];
    [fm createDirectoryAtPath:_badFolder withIntermediateDirectories:YES attributes:nil error:error];

    // An empty but valid zip archive: just the end-of-central-directory record.
    const uint8_t emptyZip[22] = {0x50, 0x4b, 0x05, 0x06};
    [[NSData dataWithBytes:emptyZip length:sizeof emptyZip]
        writeToFile:[_goodFolder stringByAppendingPathComponent:@"pak0.pk3"]
         atomically:YES];
    [@"not a game folder" writeToFile:[_badFolder stringByAppendingPathComponent:@"readme.txt"]
                           atomically:YES
                             encoding:NSUTF8StringEncoding
                                error:error];
    return YES;
}

- (void)tearDown
{
    [NSFileManager.defaultManager removeItemAtPath:_root error:nil];
}

- (XCUIApplication *)launchWithArguments:(NSArray<NSString *> *)extra
{
    XCUIApplication *app = [[XCUIApplication alloc] init];
    app.launchArguments  = [@[ @"-OpenFAKK2DefaultsSuite", kSuite ] arrayByAddingObjectsFromArray:extra];
    [app launch];
    return app;
}

- (NSString *)statusOf:(XCUIApplication *)app
{
    XCUIElement *status = app.staticTexts[@"status"];
    if (![status waitForExistenceWithTimeout:10]) {
        status = app.textFields[@"status"];
        XCTAssertTrue([status waitForExistenceWithTimeout:5], @"status label not found");
    }
    id value = status.value;
    return [value isKindOfClass:NSString.class] ? value : status.label;
}

- (void)testAcceptsRejectsAndRemembersTheGameFolder
{
    // 1. Fresh start: nothing saved.
    XCUIApplication *app = [self launchWithArguments:@[ @"-OpenFAKK2ResetDefaults", @"YES" ]];
    XCTAssertTrue([[self statusOf:app] containsString:@"No game data selected"]);
    XCTAssertTrue(app.buttons[@"chooseFolder"].exists);
    [app terminate];

    // 2. A folder without pak0.pk3 is rejected.
    app = [self launchWithArguments:@[ @"-OpenFAKK2SelectFolder", _badFolder ]];
    XCTAssertTrue([[self statusOf:app] containsString:@"has no pak0.pk3"]);
    [app terminate];

    // 3. The rejected folder was not remembered.
    app = [self launchWithArguments:@[]];
    XCTAssertTrue([[self statusOf:app] containsString:@"No game data selected"]);
    [app terminate];

    // 4. A folder with pak0.pk3 is accepted.
    app = [self launchWithArguments:@[ @"-OpenFAKK2SelectFolder", _goodFolder ]];
    NSString *accepted = [self statusOf:app];
    XCTAssertTrue([accepted containsString:@"Data located"], @"%@", accepted);
    XCTAssertTrue([accepted containsString:_goodFolder], @"%@", accepted);
    [app terminate];

    // 5. The accepted folder is remembered on the next launch.
    app = [self launchWithArguments:@[]];
    NSString *remembered = [self statusOf:app];
    XCTAssertTrue([remembered containsString:_goodFolder], @"%@", remembered);
    [app terminate];

    // 6. Picking a bad folder later does not replace the remembered one.
    app = [self launchWithArguments:@[ @"-OpenFAKK2SelectFolder", _badFolder ]];
    XCTAssertTrue([[self statusOf:app] containsString:@"has no pak0.pk3"]);
    [app terminate];
    app = [self launchWithArguments:@[]];
    XCTAssertTrue([[self statusOf:app] containsString:_goodFolder]);
    [app terminate];

    // Leave the suite empty.
    app = [self launchWithArguments:@[ @"-OpenFAKK2ResetDefaults", @"YES" ]];
    [app terminate];
}

@end
