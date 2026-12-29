// iOS platform helpers for Paper Cut Encore (modeled on Paper Cut 0.7.0 port/ios/ios_app.m).
#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <objc/runtime.h>
#include <SDL3/SDL.h>

extern "C" void pce_ios_restore_bookmarks();

extern "C" const char* pce_ios_documents_dir() {
    pce_ios_restore_bookmarks();
    static char s_Path[1024] = {};
    if (s_Path[0] == '\0') {
        NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
        if (dirs.count > 0) {
            strlcpy(s_Path, [dirs[0] UTF8String], sizeof(s_Path));
        }
    }
    return s_Path;
}

extern "C" const char* pce_ios_bundle_dir() {
    pce_ios_restore_bookmarks();
    static char s_Path[1024] = {};
    if (s_Path[0] == '\0') {
        NSString* path = NSBundle.mainBundle.bundlePath;
        if (path != nil) {
            strlcpy(s_Path, path.fileSystemRepresentation, sizeof(s_Path));
        }
    }
    return s_Path;
}

/** One knock of the phone, 0 to 1: a row of them is the game's rumble (host/src/input.cpp). */
extern "C" void pce_ios_haptic_knock(float strength) {
    dispatch_async(dispatch_get_main_queue(), ^{
        static UIImpactFeedbackGenerator* s_Heavy = nil;
        if (s_Heavy == nil) {
            s_Heavy = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleHeavy];
        }
        [s_Heavy impactOccurredWithIntensity:strength];
        [s_Heavy prepare];
    });
}

extern "C" void pce_ios_haptic_tap() {
    dispatch_block_t fire = ^{
        static UIImpactFeedbackGenerator* s_Gen = nil;
        if (s_Gen == nil) {
            s_Gen = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
        }
        [s_Gen impactOccurred];
        [s_Gen prepare];
    };
    if ([NSThread isMainThread]) {
        fire();
    } else {
        dispatch_async(dispatch_get_main_queue(), fire);
    }
}

extern "C" void pce_ios_flush_runloop() {
    if ([NSThread isMainThread]) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    }
}

extern "C" bool pce_ios_is_backgrounded() {
    if ([NSThread isMainThread]) {
        return UIApplication.sharedApplication.applicationState == UIApplicationStateBackground;
    }
    return false;
}

extern "C" int pce_ios_provisioning_days_left() {
    NSString* path = [[NSBundle mainBundle] pathForResource:@"embedded" ofType:@"mobileprovision"];
    if (path == nil) return -1;
    NSData* data = [NSData dataWithContentsOfFile:path];
    if (data == nil || data.length == 0) return -1;
    NSString* text = [[NSString alloc] initWithData:data encoding:NSISOLatin1StringEncoding];
    if (text == nil) return -1;
    NSRange key = [text rangeOfString:@"<key>ExpirationDate</key>"];
    if (key.location == NSNotFound) return -1;
    NSRange start = [text rangeOfString:@"<date>" options:0 range:NSMakeRange(key.location, text.length - key.location)];
    NSRange end = start.location != NSNotFound
                      ? [text rangeOfString:@"</date>" options:0 range:NSMakeRange(start.location, text.length - start.location)]
                      : NSMakeRange(NSNotFound, 0);
    if (start.location == NSNotFound || end.location == NSNotFound) return -1;
    NSUInteger s0 = start.location + start.length;
    NSString* iso = [text substringWithRange:NSMakeRange(s0, end.location - s0)];
    NSDateFormatter* fmt = [[NSDateFormatter alloc] init];
    fmt.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
    fmt.dateFormat = @"yyyy-MM-dd'T'HH:mm:ssZ";
    NSDate* exp = [fmt dateFromString:iso];
    if (exp == nil) return -1;
    return static_cast<int>(floor([exp timeIntervalSinceNow] / 86400.0));
}

// Keep security-scoped folder URLs alive for the session and persist bookmarks across launches.
static NSString* const kFolderBookmarksKey = @"pce.folderBookmarks.v1";
static NSMutableArray<NSURL*>* s_ScopedFolders = nil;
static const char kPickerDelegateKey = 0;

static NSString* pceStandardPath(NSURL* url) {
    if (url == nil) {
        return nil;
    }
    return url.URLByStandardizingPath.path ?: url.path;
}

static BOOL pceTrackScopedFolder(NSURL* url) {
    if (url == nil || !url.isFileURL) {
        return NO;
    }
    if (![url startAccessingSecurityScopedResource]) {
        return NO;
    }
    NSString* stdPath = pceStandardPath(url);
    @synchronized(NSFileManager.class) {
        if (s_ScopedFolders == nil) {
            s_ScopedFolders = [NSMutableArray array];
        }
        for (NSUInteger i = 0; i < s_ScopedFolders.count; i++) {
            NSURL* existing = s_ScopedFolders[i];
            NSString* existingPath = pceStandardPath(existing);
            if (stdPath != nil && existingPath != nil && [existingPath isEqualToString:stdPath]) {
                if (existing != url) {
                    [existing stopAccessingSecurityScopedResource];
                    s_ScopedFolders[i] = url;
                } else {
                    [url stopAccessingSecurityScopedResource];
                }
                return YES;
            }
        }
        [s_ScopedFolders addObject:url];
    }
    return YES;
}

static NSData* pceCreateBookmarkData(NSURL* url) {
    NSError* error = nil;
    NSData* data = [url bookmarkDataWithOptions:0
                 includingResourceValuesForKeys:nil
                                  relativeToURL:nil
                                          error:&error];
    if (data == nil) {
        NSLog(@"[pce] cannot create bookmark for %@: %@", url.path, error);
    }
    return data;
}

static void pceSaveFolderBookmark(NSURL* url) {
    NSString* key = url.path;
    if (key.length == 0) {
        return;
    }
    NSData* data = pceCreateBookmarkData(url);
    if (data == nil) {
        return;
    }
    @synchronized(NSFileManager.class) {
        NSUserDefaults* defaults = NSUserDefaults.standardUserDefaults;
        NSDictionary* existing = [defaults dictionaryForKey:kFolderBookmarksKey];
        NSMutableDictionary* updated = existing != nil ? [existing mutableCopy] : [NSMutableDictionary dictionary];
        updated[key] = data;
        [defaults setObject:updated forKey:kFolderBookmarksKey];
    }
}

extern "C" void pce_ios_restore_bookmarks() {
    static dispatch_once_t s_Once;
    dispatch_once(&s_Once, ^{
        @autoreleasepool {
            NSDictionary* snapshot = nil;
            @synchronized(NSFileManager.class) {
                NSDictionary* saved = [NSUserDefaults.standardUserDefaults dictionaryForKey:kFolderBookmarksKey];
                if (saved.count == 0) {
                    return;
                }
                snapshot = [saved copy];
            }
            NSMutableDictionary* updated = [snapshot mutableCopy];
            BOOL dirty = NO;
            for (id rawKey in snapshot) {
                id rawData = snapshot[rawKey];
                if (![rawKey isKindOfClass:NSString.class] || ![rawData isKindOfClass:NSData.class]) {
                    continue;
                }
                NSString* key = (NSString*)rawKey;
                NSData* data = (NSData*)rawData;
                BOOL isStale = NO;
                NSError* error = nil;
                NSURL* url = [NSURL URLByResolvingBookmarkData:data
                                                       options:0
                                                 relativeToURL:nil
                                           bookmarkDataIsStale:&isStale
                                                         error:&error];
                if (url == nil || !url.isFileURL) {
                    NSLog(@"[pce] failed to resolve folder bookmark for %@: %@", key, error);
                    continue;
                }
                const BOOL started = pceTrackScopedFolder(url);
                if (!started) {
                    NSLog(@"[pce] no security scope started for %@", url.path);
                }
                if (isStale) {
                    NSData* refreshed = pceCreateBookmarkData(url);
                    if (refreshed != nil) {
                        NSString* resolvedKey = url.path.length > 0 ? url.path : key;
                        if (![resolvedKey isEqualToString:key]) {
                            [updated removeObjectForKey:key];
                        }
                        updated[resolvedKey] = refreshed;
                        dirty = YES;
                    }
                }
            }
            if (dirty) {
                @synchronized(NSFileManager.class) {
                    [NSUserDefaults.standardUserDefaults setObject:updated forKey:kFolderBookmarksKey];
                }
            }
        }
    });
}

@interface PCEBookmarkBootstrap : NSObject
@end

@implementation PCEBookmarkBootstrap

+ (void)load {
    @autoreleasepool {
        [NSNotificationCenter.defaultCenter addObserver:self
                                               selector:@selector(pceDidFinishLaunching:)
                                                   name:UIApplicationDidFinishLaunchingNotification
                                                 object:nil];
    }
}

+ (void)pceDidFinishLaunching:(NSNotification*)note {
    (void)note;
    [NSNotificationCenter.defaultCenter removeObserver:self
                                                  name:UIApplicationDidFinishLaunchingNotification
                                                object:nil];
    pce_ios_restore_bookmarks();
}

@end

@interface PCEFolderPicker : NSObject <UIDocumentPickerDelegate>
@property(atomic) int state; // -1 open, 0 cancelled, 1 picked
@property(atomic, copy) NSString* path;
@end

@implementation PCEFolderPicker

- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
    (void)controller;
    NSURL* url = urls.firstObject;
    if (url == nil || !url.isFileURL) {
        self.state = 0;
        return;
    }
    if (pceTrackScopedFolder(url)) {
        pceSaveFolderBookmark(url);
    }
    self.path = url.path;
    self.state = 1;
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller {
    (void)controller;
    self.state = 0;
}

@end

@interface PCEFilePicker : NSObject <UIDocumentPickerDelegate>
@property(atomic) int state; // -1 open, 0 cancelled, 1 picked
@property(atomic, copy) NSString* path;
@end

@implementation PCEFilePicker

- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
    (void)controller;
    NSURL* url = urls.firstObject;
    if (url == nil || !url.isFileURL) {
        self.state = 0;
        return;
    }
    self.path = url.path;
    self.state = 1;
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller {
    (void)controller;
    self.state = 0;
}

@end

static PCEFolderPicker* s_FolderPicker = nil;
static PCEFilePicker* s_FilePicker = nil;

static UIViewController* pceTopController() {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    UIWindow* uiWindow = nil;
    if (windows != nullptr) {
        for (int i = 0; i < count && uiWindow == nil; i++) {
            uiWindow = (__bridge UIWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(windows[i]),
                                                                  SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
        }
        SDL_free(windows);
    }
    if (uiWindow == nil) {
        for (UIScene* scene in UIApplication.sharedApplication.connectedScenes) {
            if (![scene isKindOfClass:UIWindowScene.class]) continue;
            for (UIWindow* w in ((UIWindowScene*)scene).windows) {
                if (w.isKeyWindow || uiWindow == nil) uiWindow = w;
            }
        }
    }
    UIViewController* root = uiWindow.rootViewController;
    while (root.presentedViewController != nil) {
        root = root.presentedViewController;
    }
    return root;
}

extern "C" int pce_ios_pick_folder_begin() {
    PCEFolderPicker* delegate = nil;
    @synchronized(PCEFolderPicker.class) {
        if (s_FolderPicker != nil && s_FolderPicker.state < 0) {
            return 1;
        }
        delegate = [[PCEFolderPicker alloc] init];
        delegate.state = -1;
        s_FolderPicker = delegate;
    }
    __block int started = 1;
    dispatch_block_t present = ^{
        UIViewController* root = pceTopController();
        if (root == nil) {
            delegate.state = 0;
            @synchronized(PCEFolderPicker.class) {
                if (s_FolderPicker == delegate) {
                    s_FolderPicker = nil;
                }
            }
            started = 0;
            return;
        }
        UIDocumentPickerViewController* picker =
            [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeFolder ] asCopy:NO];
        picker.delegate = delegate;
        picker.allowsMultipleSelection = NO;
        objc_setAssociatedObject(picker, &kPickerDelegateKey, delegate, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [root presentViewController:picker animated:YES completion:nil];
    };
    if ([NSThread isMainThread]) {
        present();
        return started;
    }
    dispatch_async(dispatch_get_main_queue(), present);
    return 1;
}

extern "C" int pce_ios_pick_folder_poll(char* out, size_t size) {
    PCEFolderPicker* picker = nil;
    @synchronized(PCEFolderPicker.class) {
        picker = s_FolderPicker;
    }
    if (picker == nil) {
        return 0;
    }
    int state = picker.state;
    if (state < 0) {
        return -1;
    }
    if (state == 1 && out != nullptr && size > 0) {
        NSString* path = picker.path;
        const char* fsPath = path != nil ? path.fileSystemRepresentation : nullptr;
        if (fsPath != nullptr) {
            strlcpy(out, fsPath, size);
        } else {
            state = 0;
        }
    }
    @synchronized(PCEFolderPicker.class) {
        if (s_FolderPicker == picker) {
            s_FolderPicker = nil;
        }
    }
    return state;
}

extern "C" int pce_ios_pick_file_begin() {
    PCEFilePicker* delegate = nil;
    @synchronized(PCEFilePicker.class) {
        if (s_FilePicker != nil && s_FilePicker.state < 0) {
            return 1;
        }
        delegate = [[PCEFilePicker alloc] init];
        delegate.state = -1;
        s_FilePicker = delegate;
    }
    __block int started = 1;
    dispatch_block_t present = ^{
        UIViewController* root = pceTopController();
        if (root == nil) {
            delegate.state = 0;
            @synchronized(PCEFilePicker.class) {
                if (s_FilePicker == delegate) {
                    s_FilePicker = nil;
                }
            }
            started = 0;
            return;
        }
        UIDocumentPickerViewController* picker =
            [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeItem, UTTypeData ] asCopy:YES];
        picker.delegate = delegate;
        picker.allowsMultipleSelection = NO;
        objc_setAssociatedObject(picker, &kPickerDelegateKey, delegate, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [root presentViewController:picker animated:YES completion:nil];
    };
    if ([NSThread isMainThread]) {
        present();
        return started;
    }
    dispatch_async(dispatch_get_main_queue(), present);
    return 1;
}

extern "C" int pce_ios_pick_file_poll(char* out, size_t size) {
    PCEFilePicker* picker = nil;
    @synchronized(PCEFilePicker.class) {
        picker = s_FilePicker;
    }
    if (picker == nil) {
        return 0;
    }
    int state = picker.state;
    if (state < 0) {
        return -1;
    }
    if (state == 1 && out != nullptr && size > 0) {
        NSString* path = picker.path;
        const char* fsPath = path != nil ? path.fileSystemRepresentation : nullptr;
        if (fsPath != nullptr) {
            strlcpy(out, fsPath, size);
        } else {
            state = 0;
        }
    }
    @synchronized(PCEFilePicker.class) {
        if (s_FilePicker == picker) {
            s_FilePicker = nil;
        }
    }
    return state;
}

static NSString* pceBareIosPath(NSString* path) {
    if (path == nil) return @"";
    return [path hasPrefix:@"/private/var/"] ? [path substringFromIndex:8] : path;
}

extern "C" void pce_ios_store_path(const char* path, char* out, size_t size) {
    if (out == nullptr || size == 0) return;
    if (path == nullptr || path[0] == '\0') { out[0] = '\0'; return; }
    NSFileManager* fm = NSFileManager.defaultManager;
    NSString* p = pceBareIosPath([fm stringWithFileSystemRepresentation:path length:strlen(path)]);
    NSString* home = pceBareIosPath(NSHomeDirectory());
    NSString* homeSlash = [home stringByAppendingString:@"/"];
    if ([p hasPrefix:homeSlash]) {
        p = [@"~" stringByAppendingString:[p substringFromIndex:home.length]];
    }
    const char* fs = p.fileSystemRepresentation;
    strlcpy(out, (fs != nullptr && strlen(fs) < size) ? fs : path, size);
}

extern "C" void pce_ios_resolve_path(const char* stored, char* out, size_t size) {
    if (out == nullptr || size == 0) return;
    if (stored == nullptr || stored[0] == '\0') { out[0] = '\0'; return; }
    pce_ios_restore_bookmarks();
    NSFileManager* fm = NSFileManager.defaultManager;
    NSString* raw = [fm stringWithFileSystemRepresentation:stored length:strlen(stored)];
    NSString* p = pceBareIosPath(raw);
    NSString* home = pceBareIosPath(NSHomeDirectory());
    if ([p hasPrefix:@"~/"]) {
        p = [home stringByAppendingString:[p substringFromIndex:1]];
    } else if (![fm fileExistsAtPath:raw] && ![fm fileExistsAtPath:p]) {
        NSString* marker = @"/Containers/Data/Application/";
        NSRange at = [p rangeOfString:marker];
        if (at.location != NSNotFound) {
            NSUInteger from = at.location + marker.length;
            NSRange slash = [p rangeOfString:@"/" options:0 range:NSMakeRange(from, p.length - from)];
            if (slash.location != NSNotFound) {
                NSString* candidate = [home stringByAppendingString:[p substringFromIndex:slash.location]];
                if ([fm fileExistsAtPath:candidate]) {
                    p = candidate;
                }
            }
        }
        if (![fm fileExistsAtPath:p] && p.lastPathComponent.length > 0) {
            const char* docs = pce_ios_documents_dir();
            if (docs != nullptr && docs[0] != '\0') {
                NSString* inDocs = [@(docs) stringByAppendingPathComponent:p.lastPathComponent];
                if ([fm fileExistsAtPath:inDocs]) {
                    p = inDocs;
                }
            }
        }
    }
    const char* fs = p.fileSystemRepresentation;
    strlcpy(out, (fs != nullptr && strlen(fs) < size) ? fs : stored, size);
}

// --- A text or a yes asked for in the system's own window (host/src/window.cpp) ---

static int s_AskState = 0;  // -1 open, 0 cancelled, 1 answered
static NSString* s_AskAnswer = nil;

/** Keeps the text within its length while it is typed; a letter of several parts counts as one. */
@interface PCEAskField : NSObject <UITextFieldDelegate>
@property(nonatomic) int maxLength;
@end

@implementation PCEAskField
- (void)changed:(UITextField*)field {
    if (field.markedTextRange != nil) {
        return;  // still being put together
    }
    NSString* text = field.text ?: @"";
    __block int count = 0;
    __block NSUInteger end = text.length;
    [text enumerateSubstringsInRange:NSMakeRange(0, text.length)
                             options:NSStringEnumerationByComposedCharacterSequences
                          usingBlock:^(NSString* part, NSRange range, NSRange, BOOL* stop) {
                              (void)part;
                              if (count++ >= self.maxLength) {
                                  end = range.location;
                                  *stop = YES;
                              }
                          }];
    if (end < text.length) {
        field.text = [text substringToIndex:end];
    }
}
@end

static void pceAskEnded(int state, NSString* answer) {
    @synchronized(PCEAskField.class) {
        s_AskAnswer = [answer copy];
        s_AskState = state;
    }
}

extern "C" void pce_ios_ask_begin(const char* question, const char* text, int maxLength) {
    NSString* message = @(question != nullptr ? question : "") ?: @"";
    NSString* first = text != nullptr ? (@(text) ?: @"") : nil;
    pceAskEnded(-1, nil);
    dispatch_async(dispatch_get_main_queue(), ^{
        UIViewController* root = pceTopController();
        if (root == nil) {
            pceAskEnded(0, nil);
            return;
        }
        UIAlertController* alert = [UIAlertController alertControllerWithTitle:message message:nil preferredStyle:UIAlertControllerStyleAlert];
        PCEAskField* guard = [[PCEAskField alloc] init];
        guard.maxLength = maxLength;
        if (first != nil) {
            [alert addTextFieldWithConfigurationHandler:^(UITextField* field) {
                field.text = first;
                field.clearButtonMode = UITextFieldViewModeWhileEditing;
                field.autocorrectionType = UITextAutocorrectionTypeNo;
                field.returnKeyType = UIReturnKeyDone;
                [field addTarget:guard action:@selector(changed:) forControlEvents:UIControlEventEditingChanged];
            }];
        }
        objc_setAssociatedObject(alert, &kPickerDelegateKey, guard, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        __weak UIAlertController* weak = alert;
        [alert addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction*) {
            pceAskEnded(0, nil);
        }]];
        UIAlertAction* yes = [UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:^(UIAlertAction*) {
            pceAskEnded(1, first != nil ? weak.textFields.firstObject.text : @"");
        }];
        [alert addAction:yes];
        alert.preferredAction = yes;
        [root presentViewController:alert animated:YES completion:nil];
    });
}

extern "C" int pce_ios_ask_poll(char* out, size_t size) {
    @synchronized(PCEAskField.class) {
        if (s_AskState == 1 && out != nullptr && size > 0) {
            strlcpy(out, s_AskAnswer != nil ? s_AskAnswer.UTF8String : "", size);
        }
        return s_AskState;
    }
}
