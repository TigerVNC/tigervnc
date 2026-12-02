/* Copyright 2011-2025 Pierre Ossman <ossman@cendio.se> for Cendio AB
 * 
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 * 
 * This software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this software; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307,
 * USA.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <assert.h>
#include <dlfcn.h>

#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/x.H>

#import <Cocoa/Cocoa.h>
#import <ApplicationServices/ApplicationServices.h>
#import <Security/Security.h>

#include "cocoa.h"

static CFMachPortRef event_tap;
static CFRunLoopSourceRef tap_source;

void cocoa_prevent_native_fullscreen(Fl_Window *win)
{
  NSWindow *nsw;
  nsw = (NSWindow*)fl_xid(win);
  assert(nsw);
#if MAC_OS_X_VERSION_MAX_ALLOWED >= 100700
  nsw.collectionBehavior |= NSWindowCollectionBehaviorFullScreenNone;
#endif
}

void cocoa_allow_native_fullscreen(Fl_Window *win)
{
  static bool observing = false;
  NSWindow *nsw;

  nsw = (NSWindow*)fl_xid(win);
  assert(nsw);
  nsw.collectionBehavior |= NSWindowCollectionBehaviorFullScreenPrimary;

  if (observing)
    return;
  observing = true;

  // FLTK only sends FL_FULLSCREEN for transitions it starts itself, so
  // also forward those done by the system (e.g. the green button)
  for (NSNotificationName name in @[NSWindowDidEnterFullScreenNotification,
                                    NSWindowDidExitFullScreenNotification]) {
    [[NSNotificationCenter defaultCenter]
      addObserverForName:name object:nil queue:nil
              usingBlock:^(NSNotification *note) {
      Fl_Window *w = fl_find((Window)note.object);
      if (w != nullptr)
        Fl::handle(FL_FULLSCREEN, w);
    }];
  }
}

bool cocoa_is_trusted(bool prompt)
{
  CFStringRef keys[1];
  CFBooleanRef values[1];
  CFDictionaryRef options;

  Boolean trusted;

#if !defined(MAC_OS_X_VERSION_10_9) || MAC_OS_X_VERSION_MAX_ALLOWED < MAC_OS_X_VERSION_10_9
  // FIXME: Raise system requirements so this isn't needed
  void *lib;
  typedef Boolean (*AXIsProcessTrustedWithOptionsRef)(CFDictionaryRef);
  AXIsProcessTrustedWithOptionsRef AXIsProcessTrustedWithOptions;
  CFStringRef kAXTrustedCheckOptionPrompt;

  lib = dlopen(nullptr, 0);
  if (lib == nullptr)
    return false;

  AXIsProcessTrustedWithOptions =
    (AXIsProcessTrustedWithOptionsRef)dlsym(lib, "AXIsProcessTrustedWithOptions");

  dlclose(lib);

  if (AXIsProcessTrustedWithOptions == nullptr)
    return false;

  kAXTrustedCheckOptionPrompt = CFSTR("AXTrustedCheckOptionPrompt");
#endif

  keys[0] = kAXTrustedCheckOptionPrompt;
  values[0] = prompt ? kCFBooleanTrue : kCFBooleanFalse;
  options = CFDictionaryCreate(kCFAllocatorDefault,
                               (const void**)keys,
                               (const void**)values, 1,
                               &kCFCopyStringDictionaryKeyCallBacks,
                               &kCFTypeDictionaryValueCallBacks);
  if (options == nullptr)
    return false;

  trusted = AXIsProcessTrustedWithOptions(options);
  CFRelease(options);

  // For some reason, the authentication popups isn't set as active and
  // is hidden behind our window(s). Try to find it and manually switch
  // to it.
  if (!trusted && prompt) {
    long long pid;

    pid = 0;
    for (int attempt = 0; attempt < 5; attempt++) {
      CFArrayRef windowList;

      windowList = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly,
                                              kCGNullWindowID);
      for (int i = 0; i < CFArrayGetCount(windowList); i++) {
        CFDictionaryRef window;
        CFStringRef owner;
        CFNumberRef cfpid;

        window = (CFDictionaryRef)CFArrayGetValueAtIndex(windowList, i);
        assert(window != nullptr);
        owner = (CFStringRef)CFDictionaryGetValue(window,
                                                  kCGWindowOwnerName);
        if (owner == nullptr)
          continue;

        // FIXME: Unknown how stable this identifier is
        CFStringRef authOwner = CFSTR("universalAccessAuthWarn");
        if (CFStringCompare(owner, authOwner, 0) != kCFCompareEqualTo)
          continue;

        cfpid = (CFNumberRef)CFDictionaryGetValue(window,
                                                  kCGWindowOwnerPID);
        if (cfpid == nullptr)
          continue;

        CFNumberGetValue(cfpid, kCFNumberLongLongType, &pid);
        break;
      }

      CFRelease(windowList);

      if (pid != 0)
        break;

      usleep(100000);
    }

    if (pid != 0) {
      NSRunningApplication* authApp;

      authApp = [NSRunningApplication runningApplicationWithProcessIdentifier:pid];
      if (authApp != nil) {
        // Seems to work fine even without yieldActivationToApplication,
        // or NSApplicationActivateIgnoringOtherApps
        [authApp activateWithOptions:0];
      }
    }
  }

  return trusted;
}

static CGEventRef cocoa_event_tap(CGEventTapProxy /*proxy*/,
                                  CGEventType type, CGEventRef event,
                                  void* /*refcon*/)
{
  ProcessSerialNumber psn;
  OSErr err;

  // We should just be getting these events, but just in case
  if ((type != kCGEventKeyDown) &&
      (type != kCGEventKeyUp) &&
      (type != kCGEventFlagsChanged))
    return event;

  // Redirect the event to us, no matter the original target
  // (note that this will loop if kCGAnnotatedSessionEventTap is used)
  err = GetCurrentProcess(&psn);
  if (err != noErr)
    return event;

  // FIXME: macOS refuses to pass events on with the repeat flag set.
  //        Fortunately, we don't actually care about the flag.
  CGEventSetIntegerValueField(event, kCGKeyboardEventAutorepeat, 0);

  // FIXME: CGEventPostToPid() in macOS 10.11+
  CGEventPostToPSN(&psn, event);

  // Stop delivery to original target
  return nullptr;
}

bool cocoa_tap_keyboard()
{
  CGEventMask mask;

  if (event_tap != nullptr)
    return true;

  if (!cocoa_is_trusted())
    return false;

  mask = CGEventMaskBit(kCGEventKeyDown) |
         CGEventMaskBit(kCGEventKeyUp) |
         CGEventMaskBit(kCGEventFlagsChanged);

  // Cannot be kCGAnnotatedSessionEventTap as window manager intercepts
  // before that (e.g. Ctrl+Up)
  event_tap = CGEventTapCreate(kCGSessionEventTap,
                               kCGHeadInsertEventTap,
                               kCGEventTapOptionDefault,
                               mask, cocoa_event_tap, nullptr);
  if (event_tap == nullptr)
    return false;

  tap_source = CFMachPortCreateRunLoopSource(kCFAllocatorDefault,
                                             event_tap, 0);
  CFRunLoopAddSource(CFRunLoopGetCurrent(), tap_source,
                     kCFRunLoopCommonModes);

  return true;
}

void cocoa_untap_keyboard()
{
  if (event_tap == nullptr)
    return;

  // Need to explicitly disable the tap first, or we get a short delay
  // where all events are dropped
  CGEventTapEnable(event_tap, false);

  CFRunLoopRemoveSource(CFRunLoopGetCurrent(), tap_source,
                        kCFRunLoopCommonModes);
  CFRelease(tap_source);
  tap_source = nullptr;

  CFRelease(event_tap);
  event_tap = nullptr;
}

bool cocoa_screens_have_separate_spaces()
{
  return [NSScreen screensHaveSeparateSpaces];
}

bool cocoa_win_is_native_fullscreen(Fl_Window *win)
{
  NSWindow *nsw;
  nsw = (NSWindow*)fl_xid(win);
  return nsw && (nsw.styleMask & NSWindowStyleMaskFullScreen);
}

bool cocoa_win_is_zoomed(Fl_Window *win)
{
  NSWindow *nsw;
  nsw = (NSWindow*)fl_xid(win);
  assert(nsw);
  return [nsw isZoomed];
}

void cocoa_win_zoom(Fl_Window *win)
{
  NSWindow *nsw;
  nsw = (NSWindow*)fl_xid(win);
  assert(nsw);
  [nsw zoom:nsw];
}

void cocoa_enable_minimize(Fl_Window *win)
{
  NSWindow *nsw;
  nsw = (NSWindow*)fl_xid(win);
  assert(nsw);
  nsw.styleMask |= NSWindowStyleMaskMiniaturizable;
}

void cocoa_event_delay(double seconds)
{
  CGEventSourceRef event = CGEventSourceCreate(kCGEventSourceStateCombinedSessionState);
  CGEventSourceSetLocalEventsSuppressionInterval(event, seconds);
  CFRelease(event);
}

void cocoa_set_cursor_pos(int x, int y)
{
  CGPoint new_pos;
  new_pos.x = x;
  new_pos.y = y;
  CGWarpMouseCursorPosition(new_pos);
}

static NSMutableDictionary *keychain_query(const char *server)
{
  return [NSMutableDictionary dictionaryWithDictionary:@{
    (id)kSecClass: (id)kSecClassGenericPassword,
    (id)kSecAttrService: @"TigerVNC",
    (id)kSecAttrAccount: [NSString stringWithUTF8String:server],
  }];
}

bool cocoa_keychain_load(const char *server, std::string *user,
                         std::string *password)
{
  NSMutableDictionary *query;
  CFTypeRef result;
  NSDictionary *item;
  NSData *data;

  query = keychain_query(server);
  query[(id)kSecReturnAttributes] = @YES;
  query[(id)kSecReturnData] = @YES;
  query[(id)kSecMatchLimit] = (id)kSecMatchLimitOne;

  result = nullptr;
  if (SecItemCopyMatching((CFDictionaryRef)query, &result) != errSecSuccess)
    return false;

  item = (NSDictionary*)result;

  data = item[(id)kSecValueData];
  password->assign((const char*)data.bytes, data.length);

  // The user name (if any) is kept in the generic attribute
  data = item[(id)kSecAttrGeneric];
  if (user != nullptr)
    user->assign(data ? (const char*)data.bytes : "", data ? data.length : 0);

  CFRelease(result);

  return true;
}

void cocoa_keychain_save(const char *server, const std::string &user,
                         const std::string &password)
{
  NSMutableDictionary *item;
  OSStatus status;

  cocoa_keychain_delete(server);

  item = keychain_query(server);
  item[(id)kSecAttrLabel] =
    [NSString stringWithFormat:@"TigerVNC: %s", server];
  item[(id)kSecAttrGeneric] = [NSData dataWithBytes:user.data()
                                             length:user.size()];
  item[(id)kSecValueData] = [NSData dataWithBytes:password.data()
                                           length:password.size()];

  status = SecItemAdd((CFDictionaryRef)item, nullptr);
  if (status != errSecSuccess)
    NSLog(@"Unable to save password in the keychain: %d", (int)status);
}

void cocoa_keychain_delete(const char *server)
{
  SecItemDelete((CFDictionaryRef)keychain_query(server));
}
