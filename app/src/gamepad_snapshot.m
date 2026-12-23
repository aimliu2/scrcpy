#include "gamepad_snapshot.h"

#import <Cocoa/Cocoa.h>
#include <stdlib.h>

#include "events.h"
#include "gamepad_touch.h"
#include "screen.h"
#include "util/log.h"

struct sc_snapshot_result {
    struct sc_screen *screen;
    char notice[96];
};

// Only accessed from the main thread
static dispatch_queue_t queue;

static bool
is_folder(NSString *path) {
    BOOL is_dir;
    return [NSFileManager.defaultManager fileExistsAtPath:path
                                              isDirectory:&is_dir] && is_dir;
}

// location is the value of the macOS setting, nil if not set
static NSString *
resolve_folder(id location) {
    if ([location isKindOfClass:[NSString class]]) {
        NSString *path = [location stringByExpandingTildeInPath];
        if (path.isAbsolutePath && is_folder(path)) {
            return path;
        }
        LOGW("Screenshot folder not found, using the desktop: %s",
             path.UTF8String);
    }
    return NSSearchPathForDirectoriesInDomains(NSDesktopDirectory,
                                               NSUserDomainMask,
                                               YES).firstObject;
}

static NSString *
get_folder(void) {
    // The setting may have changed since the last snapshot
    CFStringRef app = CFSTR("com.apple.screencapture");
    CFPreferencesAppSynchronize(app);
    id location = (id) CFPreferencesCopyAppValue(CFSTR("location"), app);
    return resolve_folder([location autorelease]);
}

static NSData *
encode_png(SDL_Surface *surface) {
    SDL_Surface *rgb = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGB24);
    if (!rgb) {
        LOGE("Could not convert snapshot: %s", SDL_GetError());
        return nil;
    }

    unsigned char *planes[] = {rgb->pixels};
    NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:planes
                      pixelsWide:rgb->w
                      pixelsHigh:rgb->h
                   bitsPerSample:8
                 samplesPerPixel:3
                        hasAlpha:NO
                        isPlanar:NO
                  colorSpaceName:NSDeviceRGBColorSpace
                     bytesPerRow:rgb->pitch
                    bitsPerPixel:24] autorelease];
    rep = [rep bitmapImageRepByRetaggingWithColorSpace:
                                                [NSColorSpace sRGBColorSpace]];
    NSData *data = [rep representationUsingType:NSBitmapImageFileTypePNG
                                     properties:@{}];
    // The image refers to the pixels of the surface
    SDL_DestroySurface(rgb);
    if (!data) {
        LOGE("Could not encode snapshot");
    }
    return data;
}

// Return the name of the file, or nil on error
static NSString *
write_file(NSData *data, NSString *folder, NSString *name) {
    for (int i = 1;; ++i) {
        NSString *file = i == 1
                       ? [name stringByAppendingString:@".png"]
                       : [NSString stringWithFormat:@"%@ (%d).png", name, i];
        NSString *path = [folder stringByAppendingPathComponent:file];
        NSError *error = nil;
        // Never replace an existing file
        if ([data writeToFile:path
                      options:NSDataWritingWithoutOverwriting
                        error:&error]) {
            LOGI("Snapshot saved: %s", path.UTF8String);
            return file;
        }
        if (error.code != NSFileWriteFileExistsError) {
            LOGE("Could not save snapshot to %s: %s", path.UTF8String,
                 error.localizedDescription.UTF8String);
            return nil;
        }
    }
}

// Draw the current device picture, without the overlay, at its own size
static SDL_Surface *
capture(struct sc_screen *screen) {
    SDL_Renderer *renderer = screen->renderer;
    SDL_Texture *texture = sc_texture_get(&screen->tex);
    if (!texture) {
        LOGW("No picture to save yet");
        return NULL;
    }

    struct sc_size frame_size = sc_texture_get_frame_size(&screen->tex);
    enum sc_orientation orientation = screen->orientation;
    bool swap = sc_orientation_is_swap(orientation);
    float w = frame_size.width;
    float h = frame_size.height;
    float out_w = swap ? h : w;
    float out_h = swap ? w : h;

    SDL_Texture *target =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                          SDL_TEXTUREACCESS_TARGET, out_w, out_h);
    if (!target) {
        LOGE("Could not create snapshot texture: %s", SDL_GetError());
        return NULL;
    }

    SDL_Surface *surface = NULL;
    SDL_Texture *previous = SDL_GetRenderTarget(renderer);
    if (SDL_SetRenderTarget(renderer, target)) {
        SDL_FRect src = {0, 0, w, h};
        // The rotation is applied around the center
        SDL_FRect dst = {(out_w - w) / 2, (out_h - h) / 2, w, h};
        double angle = 90 * sc_orientation_get_rotation(orientation);
        SDL_FlipMode flip = sc_orientation_is_mirror(orientation)
                          ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
        if (SDL_RenderTextureRotated(renderer, texture, &src, &dst, angle, NULL,
                                     flip)) {
            surface = SDL_RenderReadPixels(renderer, NULL);
        }
    }
    if (!surface) {
        LOGE("Could not capture snapshot: %s", SDL_GetError());
    }

    SDL_SetRenderTarget(renderer, previous);
    SDL_DestroyTexture(target);
    return surface;
}

static void
show_notice(struct sc_screen *screen, const char *notice) {
    sc_gamepad_touch_set_notice(screen->im.gamepad_touch, notice);
    sc_screen_refresh_gamepad_pointer(screen);
}

static void
on_result(void *userdata) {
    struct sc_snapshot_result *result = userdata;
    show_notice(result->screen, result->notice);
    free(result);
}

void
sc_gamepad_snapshot_take(struct sc_screen *screen) {
    assert(screen->im.gamepad_touch);

    if (!screen->video || screen->is_icon_active) {
        return;
    }

    static const char *const failure = "Snapshot failed, see the terminal";

    struct sc_snapshot_result *result = malloc(sizeof(*result));
    if (!result) {
        LOG_OOM();
        return;
    }

    SDL_Surface *surface = capture(screen);
    if (!surface) {
        free(result);
        show_notice(screen, failure);
        return;
    }

    result->screen = screen;
    if (!queue) {
        queue = dispatch_queue_create("scrcpy-snapshot", DISPATCH_QUEUE_SERIAL);
    }

    @autoreleasepool {
        NSDateFormatter *formatter =
            [[[NSDateFormatter alloc] init] autorelease];
        formatter.locale =
            [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
        formatter.dateFormat = @"'scrcpy' yyyy-MM-dd 'at' HH.mm.ss";
        NSString *name = [formatter stringFromDate:[NSDate date]];

        // Compressing the picture is slow, do not block the game
        dispatch_async(queue, ^{
            @autoreleasepool {
                NSData *data = encode_png(surface);
                SDL_DestroySurface(surface);
                NSString *file =
                    data ? write_file(data, get_folder(), name) : nil;
                if (file) {
                    snprintf(result->notice, sizeof(result->notice),
                             "Snapshot saved: %s", file.UTF8String);
                } else {
                    snprintf(result->notice, sizeof(result->notice), "%s",
                             failure);
                }
                if (!sc_run_on_main_thread(on_result, result, false)) {
                    // scrcpy is quitting
                    free(result);
                }
            }
        });
    }
}

void
sc_gamepad_snapshot_join(void) {
    if (queue) {
        dispatch_sync(queue, ^{});
        dispatch_release(queue);
        queue = NULL;
    }
}
