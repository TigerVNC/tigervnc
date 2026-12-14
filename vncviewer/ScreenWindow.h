/* Copyright 2026 TigerVNC Team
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

#ifndef __SCREENWINDOW_H__
#define __SCREENWINDOW_H__

#include <core/Rect.h>

#include <FL/Fl_Widget.H>
#include <FL/Fl_Window.H>

#include "FramebufferMapping.h"

class Fl_RGB_Image;

class Viewport;

// Shows a part of the framebuffer of a Viewport, typically one of the
// screens of a multi-screen remote session. All input is passed on to
// the Viewport.

class ScreenView : public Fl_Widget {
public:
  ScreenView(int x, int y, int w, int h, Viewport* viewport);
  ~ScreenView();

  void setSourceRect(const core::Rect& r);
  const core::Rect& sourceRect() { return srcRect; }

  // Part of the framebuffer has changed
  void damageFramebuffer(const core::Rect& fbRect);

  // The remote cursor has changed
  void updateCursor();

  void draw() override;
  void resize(int x, int y, int w, int h) override;
  int handle(int event) override;

private:
  FramebufferMapping mapping();

private:
  Viewport* viewport;
  core::Rect srcRect;

  Fl_RGB_Image* cursor;
  core::Point cursorHotspot;
};

// A top level window showing a single ScreenView, scaled according to
// the Scaling parameter (but always shrunk to fit the window).

class ScreenWindow : public Fl_Window {
public:
  ScreenWindow(Viewport* viewport, const core::Rect& src, int index);

  void setSourceRect(const core::Rect& src);

  void updateCaption(const char* name);

  void draw() override;
  void resize(int x, int y, int w, int h) override;

private:
  void layoutView();

  static void handleClose(Fl_Widget* wnd, void* data);

private:
  ScreenView* view;
  int index;
};

#endif
