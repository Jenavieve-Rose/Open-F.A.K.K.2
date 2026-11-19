// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - runs the portable C++ tests under XCTest (macOS only).
//
// Each FAKK_TEST suite becomes an XCTestCase subclass of the same name, with
// one test method per test, so Xcode's test navigator and
// `xcodebuild test -only-testing:OpenFAKK2Tests/<Suite>[/<test>]` work as
// they did when the tests were written in Objective-C. A failed assertion
// becomes an XCTest issue at the assertion's file and line; XCTSkip becomes
// an XCTest skip.
#include "fakktest.h"

// The portable macros share XCTest's names; XCTest's own definitions win here.
#undef XCTFail
#undef XCTSkip
#undef XCTAssertTrue
#undef XCTAssertFalse
#undef XCTAssertEqual
#undef XCTAssertNotEqual
#undef XCTAssertGreaterThan
#undef XCTAssertGreaterThanOrEqual
#undef XCTAssertLessThan
#undef XCTAssertLessThanOrEqual
#undef XCTAssertEqualWithAccuracy

#import <XCTest/XCTest.h>
#import <objc/runtime.h>

#include <map>
#include <set>

namespace {

XCTestCase *g_current = nil; // the test case whose C++ body is running

void RecordIssue(const char *file, int line, const std::string &message)
{
    XCTSourceCodeLocation *location = [[XCTSourceCodeLocation alloc] initWithFilePath:@(file) lineNumber:line];
    XCTSourceCodeContext  *context  = [[XCTSourceCodeContext alloc] initWithLocation:location];
    XCTIssue *issue = [[XCTIssue alloc] initWithType:XCTIssueTypeAssertionFailure
                                  compactDescription:@(message.c_str())
                                 detailedDescription:nil
                                   sourceCodeContext:context
                                     associatedError:nil
                                         attachments:@[]];
    [g_current recordIssue:issue];
}

// Suite name -> its generated XCTestCase subclass.
std::map<std::string, Class> &Classes()
{
    static std::map<std::string, Class> classes;
    return classes;
}

void BuildClasses()
{
    if (!Classes().empty()) {
        return;
    }
    const std::vector<fakktest::TestCase> &tests = fakktest::Registry();
    for (size_t index = 0; index < tests.size(); ++index) {
        const fakktest::TestCase &test = tests[index];
        __strong Class           &cls  = Classes()[test.suite];
        if (!cls) {
            cls = objc_allocateClassPair([XCTestCase class], test.suite.c_str(), 0);
            if (!cls) {
                // A class of that name exists already; keep the suites apart.
                cls = objc_allocateClassPair([XCTestCase class], ("FakkTest_" + test.suite).c_str(), 0);
            }
            objc_registerClassPair(cls);
        }
        IMP body = imp_implementationWithBlock(^(XCTestCase *self) {
            const fakktest::TestCase &t = fakktest::Registry()[index];
            g_current                   = self;
            fakktest::SetFailureHandler(RecordIssue);
            std::string skipped;
            bool        skip = false;
            try {
                if (fakktest::TestFunction setUp = fakktest::SetUpFor(t.suite)) {
                    setUp();
                }
                t.body();
            } catch (const fakktest::Skip &s) {
                skip    = true;
                skipped = s.message;
            } catch (const std::exception &e) {
                RecordIssue(t.file, t.line, std::string("uncaught exception: ") + e.what());
            }
            fakktest::SetFailureHandler(nullptr);
            g_current = nil;
            if (skip) {
                XCTSkip(@"%s", skipped.c_str());
            }
        });
        class_addMethod(cls, sel_registerName(test.name.c_str()), body, "v@:");
    }
}

} // namespace

// The one statically declared case: it builds the generated classes before
// XCTest enumerates XCTestCase subclasses, and contributes no tests itself.
@interface FakkTestRegistration : XCTestCase
@end

@implementation FakkTestRegistration

+ (void)initialize
{
    if (self == [FakkTestRegistration class]) {
        BuildClasses();
    }
}

+ (XCTestSuite *)defaultTestSuite
{
    BuildClasses();
    return [XCTestSuite testSuiteWithName:@"FakkTestRegistration"];
}

@end

// XCTest instantiates the bundle's principal class when it loads the bundle,
// after C++ static initialisers have filled the registry and before test
// discovery; creating the classes there makes them visible to discovery.
@interface FakkTestPrincipal : NSObject
@end

@implementation FakkTestPrincipal

- (instancetype)init
{
    if ((self = [super init])) {
        BuildClasses();
    }
    return self;
}

@end
