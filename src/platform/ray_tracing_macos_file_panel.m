#import <AppKit/AppKit.h>

#include "platform/ray_tracing_macos_file_panel.h"
#include <string.h>

RayTracingFolderPickerResult RayTracing_MacOSFilePanelSelect(const char *prompt,
                                                             const char *initial_directory,
                                                             char *out_path,
                                                             size_t out_path_size) {
    if (!out_path || out_path_size == 0) return RAY_TRACING_FOLDER_PICKER_FAILED;
    out_path[0] = '\0';
    @autoreleasepool {
        NSOpenPanel *panel = [NSOpenPanel openPanel];
        [panel setCanChooseFiles:YES];
        [panel setCanChooseDirectories:NO];
        [panel setAllowsMultipleSelection:NO];
        if (prompt && prompt[0]) [panel setMessage:[NSString stringWithUTF8String:prompt]];
        if (initial_directory && initial_directory[0]) {
            NSString *path = [NSString stringWithUTF8String:initial_directory];
            if (path) [panel setDirectoryURL:[NSURL fileURLWithPath:path isDirectory:YES]];
        }
        [[NSApplication sharedApplication] activateIgnoringOtherApps:YES];
        if ([panel runModal] != NSModalResponseOK) return RAY_TRACING_FOLDER_PICKER_CANCELLED;
        const char *path = [[[panel URLs] firstObject] path].UTF8String;
        if (!path || !path[0]) return RAY_TRACING_FOLDER_PICKER_FAILED;
        size_t length = strlen(path);
        if (length >= out_path_size) return RAY_TRACING_FOLDER_PICKER_FAILED;
        memcpy(out_path, path, length + 1);
        return RAY_TRACING_FOLDER_PICKER_SELECTED;
    }
}

// Scene library only. AppKit runs the sheet and its completion on the main
// thread. The callback never holds a pointer to the SDL menu or its request.
static NSOpenPanel *scenePanel;
static NSUInteger sceneGeneration;
static char sceneDirectory[RAY_TRACING_FOLDER_PICKER_PATH_CAPACITY];
static RayTracingFolderPickerResult sceneResult = RAY_TRACING_FOLDER_PICKER_UNAVAILABLE;

bool RayTracing_SceneFolderBegin(const char *initial) {
    @autoreleasepool {
        NSWindow *parent = NSApp.keyWindow ?: NSApp.mainWindow;
        if (!parent || parent.attachedSheet || scenePanel) return false;
        scenePanel = [[NSOpenPanel openPanel] retain];
        scenePanel.canChooseFiles = NO;
        scenePanel.canChooseDirectories = YES;
        scenePanel.allowsMultipleSelection = NO;
        scenePanel.prompt = @"Choose";
        scenePanel.message = @"Choose the folder containing your optiC scenes";
        if (initial && initial[0] == '/') {
            NSString *path = [NSString stringWithUTF8String:initial];
            if (path) scenePanel.directoryURL = [NSURL fileURLWithPath:path isDirectory:YES];
        }
        NSUInteger generation = ++sceneGeneration;
        sceneResult = RAY_TRACING_FOLDER_PICKER_PENDING;
        [scenePanel beginSheetModalForWindow:parent completionHandler:^(NSModalResponse response) {
            if (generation != sceneGeneration) return;
            sceneResult = RAY_TRACING_FOLDER_PICKER_CANCELLED;
            if (response == NSModalResponseOK) {
                const char *path = scenePanel.URL.fileSystemRepresentation;
                sceneResult = RAY_TRACING_FOLDER_PICKER_FAILED;
                if (path && *path && strlen(path) < sizeof(sceneDirectory)) {
                    memcpy(sceneDirectory, path, strlen(path) + 1);
                    sceneResult = RAY_TRACING_FOLDER_PICKER_SELECTED;
                }
            }
            [scenePanel release];
            scenePanel = nil;
        }];
        return true;
    }
}

RayTracingFolderPickerResult RayTracing_SceneFolderPoll(char *out, size_t size) {
    RayTracingFolderPickerResult result = sceneResult;
    if (result == RAY_TRACING_FOLDER_PICKER_PENDING) return result;
    sceneResult = RAY_TRACING_FOLDER_PICKER_UNAVAILABLE;
    if (result == RAY_TRACING_FOLDER_PICKER_SELECTED) {
        if (!out || strlen(sceneDirectory) >= size) return RAY_TRACING_FOLDER_PICKER_FAILED;
        memcpy(out, sceneDirectory, strlen(sceneDirectory) + 1);
    }
    return result;
}

void RayTracing_SceneFolderCancel(void) {
    ++sceneGeneration;
    [scenePanel cancel:nil];
    [scenePanel release];
    scenePanel = nil;
    sceneResult = RAY_TRACING_FOLDER_PICKER_UNAVAILABLE;
}
