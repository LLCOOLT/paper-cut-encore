// The page of this app in the phone's own Settings (Settings.bundle): what stands there for a key, and what shall stand there.
#import <Foundation/Foundation.h>

#include <string.h>

/** The value of a key there, in `value`. False: nobody has set it yet, there or here. */
extern "C" bool pce_ios_settings_app_get(const char* key, int* value) {
    id const found = [NSUserDefaults.standardUserDefaults objectForKey:@(key)];
    if (![found respondsToSelector:@selector(doubleValue)]) {
        return false;
    }
    *value = static_cast<int>([found doubleValue] + 0.5);  // (a slider gives a broken number, a switch 0 or 1)
    return true;
}

extern "C" void pce_ios_settings_app_set(const char* key, int value) {
    [NSUserDefaults.standardUserDefaults setObject:@(value) forKey:@(key)];
}
