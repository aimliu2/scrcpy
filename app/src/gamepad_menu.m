#include "gamepad_menu.h"

#import <Cocoa/Cocoa.h>

#include "events.h"
#include "gamepad_touch.h"
#include "screen.h"

@interface ScGamepadMenu : NSObject <NSMenuItemValidation> {
@public
    struct sc_screen *screen;
    NSMenuItem *root;
}
- (void)onItem:(NSMenuItem *)item;
@end

@implementation ScGamepadMenu

- (void)onItem:(NSMenuItem *)item {
    // The menu blocks the event loop while it is open, so post an event
    sc_push_event_with_data(SC_EVENT_GAMEPAD_MENU,
                            (void *) (intptr_t) item.tag);
}

// Called for every item when the menu opens
- (BOOL)validateMenuItem:(NSMenuItem *)item {
    const struct sc_gamepad_touch *gt = screen->im.gamepad_touch;
    const char *mod = gt->shortcut_mod_name;
    bool editing = gt->mapper.active;
    bool enabled = !screen->disconnected;

    // The shortcuts are handled by SDL. Declaring them as key equivalents would
    // trigger them twice, so only show them in the titles.
    switch (item.tag) {
        case SC_GAMEPAD_MENU_ACTION_TOGGLE_MAPPER:
            item.title = [NSString stringWithFormat:@"%s  (%s+E)",
                          editing ? "Save and Return to Game" : "Mapper Mode",
                          mod];
            return enabled;
        case SC_GAMEPAD_MENU_ACTION_CANCEL_MAPPER:
            return enabled && editing;
        case SC_GAMEPAD_MENU_ACTION_TOGGLE_MARKERS:
            item.title = [NSString stringWithFormat:@"%s  (%s+Shift+E)",
                          gt->markers_visible ? "Hide Markers" : "Show Markers",
                          mod];
            return enabled && !editing;
        case SC_GAMEPAD_MENU_ACTION_TOGGLE_PAUSE:
            item.title = [NSString stringWithFormat:@"%s  (%s+%sZ)",
                          screen->paused ? "Unfreeze Picture"
                                         : "Freeze Picture",
                          mod, screen->paused ? "Shift+" : ""];
            return enabled;
        case SC_GAMEPAD_MENU_ACTION_RENAME_PROFILE:
            item.title = [NSString stringWithFormat:@"Rename Profile %d...%s",
                          gt->slot, editing ? "  (N)" : ""];
            return enabled && !(gt->slot == 1 && gt->custom_path);
        default: {
            int slot = 1 + item.tag - SC_GAMEPAD_MENU_ACTION_SELECT_PROFILE_1;
            char path[sizeof(gt->profile_path)];
            NSString *name = nil;
            if (sc_gamepad_touch_find_profile(gt, slot, path, sizeof(path))) {
                // nil if it is not valid UTF-8
                name = [[NSString stringWithUTF8String:path] lastPathComponent];
            } else {
                name = @"empty";
            }
            item.title = [NSString stringWithFormat:@"Profile %d: %@  (%s+%d)",
                          slot, name, mod, slot];
            item.state = slot == gt->slot ? NSControlStateValueOn
                                          : NSControlStateValueOff;
            return enabled;
        }
    }
}

@end

static ScGamepadMenu *instance;

void
sc_gamepad_menu_init(struct sc_screen *screen) {
    assert(!instance);
    assert(screen->im.gamepad_touch);

    @autoreleasepool {
        instance = [[ScGamepadMenu alloc] init];
        instance->screen = screen;

        NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Gamepad"];
        static const enum sc_gamepad_menu_action actions[] = {
            SC_GAMEPAD_MENU_ACTION_TOGGLE_MAPPER,
            SC_GAMEPAD_MENU_ACTION_CANCEL_MAPPER,
            SC_GAMEPAD_MENU_ACTION_TOGGLE_MARKERS,
            SC_GAMEPAD_MENU_ACTION_TOGGLE_PAUSE,
        };
        for (size_t i = 0; i < ARRAY_LEN(actions); ++i) {
            // The other titles are set on validation
            NSMenuItem *item = [menu addItemWithTitle:@"Discard Changes  (Esc)"
                                               action:@selector(onItem:)
                                        keyEquivalent:@""];
            item.target = instance;
            item.tag = actions[i];
        }

        [menu addItem:[NSMenuItem separatorItem]];
        for (int i = 0; i < SC_GAMEPAD_PROFILE_SLOTS; ++i) {
            NSMenuItem *item = [menu addItemWithTitle:@"Profile"
                                               action:@selector(onItem:)
                                        keyEquivalent:@""];
            item.target = instance;
            item.tag = SC_GAMEPAD_MENU_ACTION_SELECT_PROFILE_1 + i;
        }
        NSMenuItem *rename = [menu addItemWithTitle:@"Rename Profile..."
                                             action:@selector(onItem:)
                                      keyEquivalent:@""];
        rename.target = instance;
        rename.tag = SC_GAMEPAD_MENU_ACTION_RENAME_PROFILE;

        instance->root = [[NSMenuItem alloc] initWithTitle:@"Gamepad"
                                                    action:nil
                                             keyEquivalent:@""];
        instance->root.submenu = menu;
        [menu release];
        [NSApp.mainMenu addItem:instance->root];
    }
}

void
sc_gamepad_menu_destroy(void) {
    if (instance) {
        [NSApp.mainMenu removeItem:instance->root];
        [instance->root release];
        [instance release];
        instance = nil;
    }
}
