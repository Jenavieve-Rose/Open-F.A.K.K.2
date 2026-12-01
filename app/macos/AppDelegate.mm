// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - application delegate.

#import "AppDelegate.h"

#include "fakk/gamedata.h"

#include <string>

static NSString *const kGameDataPathKey = @"GameDataPath";

// Launch arguments used by the UI tests (suite T0, test T0.8):
//   -OpenFAKK2DefaultsSuite <name>   keep settings in this suite, not the app's own domain
//   -OpenFAKK2ResetDefaults YES      forget the saved game folder before starting
//   -OpenFAKK2SelectFolder <path>    act as if <path> was picked in the Choose panel
static NSUserDefaults *Settings()
{
    static NSUserDefaults *settings;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSString *suite = [[NSUserDefaults standardUserDefaults] stringForKey:@"OpenFAKK2DefaultsSuite"];
        settings        = suite.length > 0 ? [[NSUserDefaults alloc] initWithSuiteName:suite]
                                           : [NSUserDefaults standardUserDefaults];
    });
    return settings;
}

@implementation AppDelegate {
    NSWindow    *_window;
    NSTextField *_status;
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification
{
    [self buildMenu];
    [self buildWindow];

    NSUserDefaults *launchArgs = [NSUserDefaults standardUserDefaults];
    if ([launchArgs boolForKey:@"OpenFAKK2ResetDefaults"]) {
        [Settings() removeObjectForKey:kGameDataPathKey];
    }

    NSString *selected = [launchArgs stringForKey:@"OpenFAKK2SelectFolder"];
    NSString *saved    = [Settings() stringForKey:kGameDataPathKey];
    if (selected.length > 0) {
        [self inspectGameDirectory:selected];
    } else if (saved.length > 0) {
        [self inspectGameDirectory:saved];
    } else {
        _status.stringValue = @"No game data selected.\n\nChoose the \"fakk\" folder from your Heavy Metal: F.A.K.K.2 "
                              @"installation. On its next start the game copies the files it needs into "
                              @"~/Library/Application Support/Open-F.A.K.K.2/Game; the installation is left as it is.";
    }

    [_window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender
{
    return YES;
}

- (void)buildMenu
{
    NSMenu     *bar     = [[NSMenu alloc] init];
    NSMenuItem *appItem = [[NSMenuItem alloc] init];
    NSMenu     *appMenu = [[NSMenu alloc] init];
    [appMenu addItemWithTitle:@"Choose Game Folder…" action:@selector(chooseGameFolder:) keyEquivalent:@"o"];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"Quit Open-F.A.K.K.2" action:@selector(terminate:) keyEquivalent:@"q"];
    appItem.submenu = appMenu;
    [bar addItem:appItem];
    NSApp.mainMenu = bar;
}

- (void)buildWindow
{
    const NSRect frame = NSMakeRect(0, 0, 560, 360);
    _window            = [[NSWindow alloc] initWithContentRect:frame
                                          styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                                                     | NSWindowStyleMaskMiniaturizable)
                                            backing:NSBackingStoreBuffered
                                              defer:NO];
    _window.title = @"Open-F.A.K.K.2";
    [_window center];

    _status                 = [NSTextField wrappingLabelWithString:@""];
    _status.selectable      = YES;
    _status.identifier      = @"status";
    _status.font            = [NSFont monospacedSystemFontOfSize:12 weight:NSFontWeightRegular];
    _status.translatesAutoresizingMaskIntoConstraints = NO;

    NSButton *choose = [NSButton buttonWithTitle:@"Choose Game Folder…" target:self action:@selector(chooseGameFolder:)];
    choose.translatesAutoresizingMaskIntoConstraints = NO;
    choose.identifier = @"chooseFolder";

    NSView *content = _window.contentView;
    [content addSubview:_status];
    [content addSubview:choose];
    [NSLayoutConstraint activateConstraints:@[
        [_status.topAnchor constraintEqualToAnchor:content.topAnchor constant:20],
        [_status.leadingAnchor constraintEqualToAnchor:content.leadingAnchor constant:20],
        [_status.trailingAnchor constraintEqualToAnchor:content.trailingAnchor constant:-20],
        [choose.bottomAnchor constraintEqualToAnchor:content.bottomAnchor constant:-20],
        [choose.trailingAnchor constraintEqualToAnchor:content.trailingAnchor constant:-20],
        [_status.bottomAnchor constraintLessThanOrEqualToAnchor:choose.topAnchor constant:-12],
    ]];
}

- (void)chooseGameFolder:(id)sender
{
    NSOpenPanel *panel            = [NSOpenPanel openPanel];
    panel.canChooseDirectories    = YES;
    panel.canChooseFiles          = NO;
    panel.allowsMultipleSelection = NO;
    panel.message                 = @"Choose the \"fakk\" folder that contains pak0.pk3";
    panel.prompt                  = @"Choose";
    if ([panel runModal] != NSModalResponseOK || panel.URL == nil) {
        return;
    }
    [self inspectGameDirectory:panel.URL.path];
}

- (void)inspectGameDirectory:(NSString *)path
{
    const std::string directory = path.fileSystemRepresentation;

    if (!fakk::LooksLikeGameDirectory(directory)) {
        _status.stringValue = [NSString stringWithFormat:@"%@\n\nThis folder has no pak0.pk3. Choose the \"fakk\" "
                                                         @"folder inside the game installation.", path];
        return;
    }

    fakk::GameData data;
    std::string    error;
    if (!fakk::OpenGameData(directory, data, &error)) {
        _status.stringValue = [NSString stringWithFormat:@"%@\n\nCould not read the game data:\n%s", path, error.c_str()];
        return;
    }

    [Settings() setObject:path forKey:kGameDataPathKey];

    const auto       census = data.census();
    const auto       count  = [&census](const char *ext) {
        const auto it = census.find(ext);
        return it == census.end() ? static_cast<size_t>(0) : it->second;
    };
    NSMutableString *text = [NSMutableString string];
    [text appendFormat:@"Game data: %@\n\n", path];
    [text appendFormat:@"%zu archives, %zu files\n\n", data.paks.size(), data.fileCount()];
    [text appendFormat:@"maps      %zu\n", count("bsp")];
    [text appendFormat:@"textures  %zu\n", count("ftx")];
    [text appendFormat:@"models    %zu\n", count("tik")];
    [text appendFormat:@"sounds    %zu\n", count("wav") + count("mp3")];
    [text appendFormat:@"scripts   %zu\n\n", count("scr")];
    [text appendString:@"Data located. The engine is not built yet: see the design doc for the phase plan."];
    _status.stringValue = text;
}

@end
