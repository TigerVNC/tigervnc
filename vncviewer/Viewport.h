/* Copyright (C) 2002-2005 RealVNC Ltd.  All Rights Reserved.
 * Copyright 2011-2021 Pierre Ossman <ossman@cendio.se> for Cendio AB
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

#ifndef __VIEWPORT_H__
#define __VIEWPORT_H__

#include <set>

#include <core/Rect.h>

#include <FL/Fl_Widget.H>

#include "EmulateMB.h"
#include "FramebufferMapping.h"
#include "Keyboard.h"
#include "ShortcutHandler.h"

class Fl_Menu_Button;
class Fl_RGB_Image;
class Fl_Window;

class CConn;
class Keyboard;
class PlatformPixelBuffer;
class ScreenView;
class Surface;

class Viewport : public Fl_Widget, protected EmulateMB,
                 protected KeyboardHandler {
public:

  Viewport(int w, int h, CConn* cc_);
  ~Viewport();

  // Flush updates to screen
  void updateWindow();

  // Change the size of the remote framebuffer. This is independent of
  // the widget size, which is the size it is displayed at.
  void resizeFramebuffer(int w, int h);
  PlatformPixelBuffer* framebuffer();

  // Which part of the framebuffer is shown by this widget (the entire
  // framebuffer by default)
  void setSourceRect(const core::Rect& r);
  const core::Rect& sourceRect();

  // Is the source rectangle displayed at a size other than its own?
  bool isScaled();

  // Convert between widget and framebuffer coordinates
  core::Point toFramebuffer(const core::Point& pos);
  core::Point fromFramebuffer(const core::Point& pos);

  // Other widgets showing parts of the framebuffer, which share the
  // input handling of this one
  void addView(ScreenView* view);
  void removeView(ScreenView* view);

  // Pointer and focus events from this widget or any of the views
  void handlePointerEvent(int event, const core::Point& fbPos);
  void handleFocusIn();
  void handleFocusOut();

  // Cursor images for showing the remote cursor at a given scale
  Fl_RGB_Image* createCursor(double scale_x, double scale_y,
                             core::Point* hotspot);
  static void freeCursor(Fl_RGB_Image* image);
  void applyCursor(Fl_Window* win, Fl_RGB_Image* image,
                   const core::Point& hotspot);

  // New image for the locally rendered cursor
  void setCursor();

  // Change client LED state
  void setLEDState(unsigned int state);

  void draw(Surface* dst);

  // Clipboard events
  void handleClipboardRequest();
  void handleClipboardAnnounce(bool available);
  void handleClipboardData(const char* data);

  // Fl_Widget callback methods

  void draw() override;

  void resize(int x, int y, int w, int h) override;

  int handle(int event) override;

protected:
  void sendPointerEvent(const core::Point& pos,
                        uint16_t buttonMask) override;

private:
  bool hasFocus();

  FramebufferMapping mapping();

  // Show the currently set (or system) cursor
  void showCursor();

  static void handleClipboardChange(int source, void *data);

  void flushPendingClipboard();

  static void handlePointerTimeout(void *data);

  void resetKeyboard();

  void handleKeyPress(int systemKeyCode,
                      uint32_t keyCode, uint32_t keySym) override;
  void sendKeyPress(int systemKeyCode,
                    uint32_t keyCode, uint32_t keySym);
  void handleKeyRelease(int systemKeyCode) override;
  void sendKeyRelease(int systemKeyCode);

  static int handleSystemEvent(void *event, void *data);

  void pushLEDState();

  void initContextMenu();
  void popupContextMenu();

  static void handleOptions(void *data);

private:
  CConn* cc;

  PlatformPixelBuffer* frameBuffer;
  core::Rect srcRect;

  std::set<ScreenView*> views;

  core::Point lastPointerPos;
  uint16_t lastButtonMask;

  Keyboard* keyboard;
  ShortcutHandler shortcutHandler;
  bool shortcutBypass;
  bool shortcutActive;
  std::set<int> pressedKeys;

  bool firstLEDState;

  bool pendingClientClipboard;

  int clipboardSource;

  Fl_Menu_Button *contextMenu;

  bool menuCtrlKey;
  bool menuAltKey;

  Fl_RGB_Image *cursor;
  core::Point cursorHotspot;
  bool cursorIsBlank;
};

#endif
