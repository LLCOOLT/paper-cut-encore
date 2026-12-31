// The folder for the saves on Apple's systems. A Mac uses the folder "TTYD" in iCloud Drive, as Paper Cut does (the two keep different files there). On an iPhone or iPad the
// player picks one: the system then gives lasting access to it (a "bookmark"), so that the app needs no right to iCloud of its own.
#include "place.h"

#if defined(__APPLE__)

#import <Foundation/Foundation.h>
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#endif
#include <stdlib.h>

#include "port/tr.h"

namespace {

NSURL* s_Folder;
NSString* s_Status = @"";

#if TARGET_OS_IPHONE
NSString* const BOOKMARK = @"save_sync_folder";
BOOL s_IsOpen;  // the access to it has begun

void Forget() {
    if (s_IsOpen) {
        [s_Folder stopAccessingSecurityScopedResource];
    }
    s_Folder = nil;
    s_IsOpen = NO;
}
#endif

NSURL* Find() {
    if (s_Folder != nil) {
        return s_Folder;
    }
    if (const char* const test = getenv("PCE_SYNC_FOLDER")) {
        s_Folder = [NSURL fileURLWithPath:@(test) isDirectory:YES];
        return s_Folder;
    }
#if TARGET_OS_IPHONE
    NSData* const bookmark = [NSUserDefaults.standardUserDefaults dataForKey:BOOKMARK];
    if (bookmark == nil) {
        return nil;
    }
    BOOL isOld = NO;
    NSURL* const url = [NSURL URLByResolvingBookmarkData:bookmark options:0 relativeToURL:nil bookmarkDataIsStale:&isOld error:nil];
    if (url == nil) {
        s_Status = @(portTr("The sync folder can't be reached: choose it again (Settings, Saves)."));
        return nil;
    }
    s_IsOpen = [url startAccessingSecurityScopedResource];
    if (isOld) {
        if (NSData* const fresh = [url bookmarkDataWithOptions:0 includingResourceValuesForKeys:nil relativeToURL:nil error:nil]) {
            [NSUserDefaults.standardUserDefaults setObject:fresh forKey:BOOKMARK];
        }
    }
    s_Folder = url;
#else
    NSFileManager* const files = NSFileManager.defaultManager;
    NSURL* const drive = [files.homeDirectoryForCurrentUser URLByAppendingPathComponent:@"Library/Mobile Documents/com~apple~CloudDocs"
                                                                            isDirectory:YES];
    BOOL isFolder = NO;
    if (![files fileExistsAtPath:drive.path isDirectory:&isFolder] || !isFolder) {
        s_Status = @(portTr("iCloud Drive is off on this Mac (System Settings > Apple Account > iCloud)"));
        return nil;
    }
    NSURL* const folder = [drive URLByAppendingPathComponent:@"TTYD" isDirectory:YES];
    [files createDirectoryAtURL:folder withIntermediateDirectories:YES attributes:nil error:nil];
    s_Status = @"";
    s_Folder = folder;
#endif
    return s_Folder;
}

}  // namespace

std::string pce::save_sync::GetPlace() {
    @autoreleasepool {
        const char* const path = Find().path.UTF8String;
        return path != nullptr ? path : "";
    }
}

void pce::save_sync::FetchPlace() {
    @autoreleasepool {
        NSURL* const folder = Find();
        if (folder == nil) {
            return;
        }
        NSFileManager* const files = NSFileManager.defaultManager;
        for (int wait = 0; wait < 50; wait++) {
            // What isn't here yet lies there as ".NAME.icloud".
            bool isComplete = true;
            for (NSString* entry in [files contentsOfDirectoryAtPath:folder.path error:nil]) {
                if ([entry hasPrefix:@"."] && [entry hasSuffix:@".icloud"]) {
                    isComplete = false;
                    if (wait == 0) {
                        NSString* const name = [[entry substringFromIndex:1] stringByDeletingPathExtension];
                        [files startDownloadingUbiquitousItemAtURL:[folder URLByAppendingPathComponent:name] error:nil];
                    }
                }
            }
            if (isComplete) {
                return;
            }
            [NSThread sleepForTimeInterval:0.1];
        }
    }
}

extern "C" int portCloudAvailable(void) { return Find() != nil ? 1 : 0; }

extern "C" const char* portCloudFolderName(void) {
    static std::string s_Name;
    NSString* const name = Find().lastPathComponent;
    s_Name = name != nil ? name.UTF8String : "";
    return s_Name.c_str();
}

extern "C" const char* portCloudStatus(void) { return s_Status.UTF8String; }

static bool s_IsRefused = false;
/** The folder chosen last couldn't be kept: the settings say why, also while syncing is off. */
extern "C" int portCloudPickRefused(void) { return s_IsRefused ? 1 : 0; }

#if TARGET_OS_IPHONE
@interface PCESyncPicker : NSObject <UIDocumentPickerDelegate>
@end

@implementation PCESyncPicker
- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
    NSURL* const url = urls.firstObject;
    const BOOL isOpen = [url startAccessingSecurityScopedResource];
    NSData* const bookmark = [url bookmarkDataWithOptions:0 includingResourceValuesForKeys:nil relativeToURL:nil error:nil];
    if (isOpen) {
        [url stopAccessingSecurityScopedResource];
    }
    s_IsRefused = url != nil && bookmark == nil;
    if (s_IsRefused) {
        s_Status = @(portTr("The sync folder can't be reached: choose it again (Settings, Saves)."));
    }
    if (bookmark != nil) {
        [NSUserDefaults.standardUserDefaults setObject:bookmark forKey:BOOKMARK];
        Forget();
        s_Status = @(portTr("The sync folder is set: saves go there as you play."));
    }
}
@end

extern "C" int portCloudPickFolder(void) {
    static PCESyncPicker* s_Picker = [[PCESyncPicker alloc] init];
    for (UIScene* scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:UIWindowScene.class]) {
            continue;
        }
        for (UIWindow* window in ((UIWindowScene*)scene).windows) {
            UIViewController* top = window.isKeyWindow ? window.rootViewController : nil;
            while (top.presentedViewController != nil) {
                top = top.presentedViewController;
            }
            if (top != nil) {
                UIDocumentPickerViewController* const picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeFolder ]];
                picker.delegate = s_Picker;
                [top presentViewController:picker animated:YES completion:nil];
                return 1;
            }
        }
    }
    return 0;
}

extern "C" void portCloudForget(void) {
    [NSUserDefaults.standardUserDefaults removeObjectForKey:BOOKMARK];
    Forget();
    s_IsRefused = false;
    s_Status = @"";
}
#else
extern "C" int portCloudPickFolder(void) { return 0; }  // (a Mac has the one place)
extern "C" void portCloudForget(void) {}
#endif

#endif
