#import <Foundation/Foundation.h>
#include <dispatch/dispatch.h>
#include "appearance.h"

bool appearance_is_dark(void) {
  // AppleInterfaceStyle is "Dark" in dark mode and missing in light mode.
  // Synchronize first, otherwise a cached value from before a switch could
  // be returned.
  CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
  CFPropertyListRef style = CFPreferencesCopyAppValue(
      CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication);
  bool dark = style
              && CFGetTypeID(style) == CFStringGetTypeID()
              && CFStringCompare((CFStringRef)style, CFSTR("Dark"),
                                 kCFCompareCaseInsensitive)
                 == kCFCompareEqualTo;
  if (style) CFRelease(style);
  return dark;
}

static appearance_callback appearance_changed_callback = NULL;

// Key-value observing on NSUserDefaults also reports changes made by other
// processes, and it does so immediately. Measured on macOS 27: the
// distributed AppleInterfaceThemeChangedNotification is no longer posted,
// and the global preferences file is only written up to 10 s later.
@interface JBAppearanceObserver : NSObject
@end

@implementation JBAppearanceObserver
- (void)observeValueForKeyPath:(NSString*)key_path
                      ofObject:(id)object
                        change:(NSDictionary*)change
                       context:(void*)context {
  (void)key_path;
  (void)object;
  (void)change;
  (void)context;
  dispatch_async(dispatch_get_main_queue(), ^{
    if (appearance_changed_callback) appearance_changed_callback();
  });
}
@end

void appearance_observe(appearance_callback callback) {
  appearance_changed_callback = callback;

  // Process-lifetime observer, never removed.
  static JBAppearanceObserver* observer = nil;
  static dispatch_once_t once_token;
  dispatch_once(&once_token, ^{
    @autoreleasepool {
      observer = [[JBAppearanceObserver alloc] init];
      [[NSUserDefaults standardUserDefaults]
          addObserver:observer
           forKeyPath:@"AppleInterfaceStyle"
              options:NSKeyValueObservingOptionNew
              context:NULL];
    }
  });
}
