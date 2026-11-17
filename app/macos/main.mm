// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - macOS entry point.
//
// Phase 0 shell: locates the retail game data and reports what it finds.
// The engine main loop replaces the window contents in phase 5.

#import <Cocoa/Cocoa.h>

#import "AppDelegate.h"

int main(int argc, const char *argv[])
{
    (void)argc;
    (void)argv;
    @autoreleasepool {
        NSApplication *app      = [NSApplication sharedApplication];
        AppDelegate   *delegate = [[AppDelegate alloc] init];
        app.delegate            = delegate;
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app run];
    }
    return 0;
}
