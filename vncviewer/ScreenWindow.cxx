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

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <algorithm>

#include <math.h>

#include <core/Configuration.h>
#include <core/i18n.h>
#include <core/string.h>

#include <FL/Fl.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_RGB_Image.H>
#include <FL/fl_draw.H>

#include "PlatformPixelBuffer.h"
#include "ScreenWindow.h"
#include "Viewport.h"
#include "parameters.h"
#include "vncviewer.h"

ScreenView::ScreenView(int x, int y, int w, int h, Viewport* viewport_)
  : Fl_Widget(x, y, w, h), viewport(viewport_), cursor(nullptr)
{
  viewport->addView(this);
}

ScreenView::~ScreenView()
{
  viewport->removeView(this);
  Viewport::freeCursor(cursor);
}

void ScreenView::setSourceRect(const core::Rect& r)
{
  if (r == srcRect)
    return;

  srcRect = r;

  damage(FL_DAMAGE_ALL);
  updateCursor();
}

FramebufferMapping ScreenView::mapping()
{
  return FramebufferMapping(srcRect, w(), h());
}

void ScreenView::damageFramebuffer(const core::Rect& fbRect)
{
  core::Rect r;

  r = mapping().damageToLocal(fbRect);
  if (r.is_empty())
    return;

  damage(FL_DAMAGE_USER1, r.tl.x + x(), r.tl.y + y(),
         r.width(), r.height());
}

void ScreenView::updateCursor()
{
  Viewport::freeCursor(cursor);
  cursor = nullptr;

  if (srcRect.is_empty() || (w() <= 0) || (h() <= 0))
    return;

  cursor = viewport->createCursor((double)w() / srcRect.width(),
                                  (double)h() / srcRect.height(),
                                  &cursorHotspot);

  if (Fl::belowmouse() == this)
    viewport->applyCursor(window(), cursor, cursorHotspot);
}

void ScreenView::draw()
{
  PlatformPixelBuffer* fb;
  core::Rect src;
  int X, Y, W, H;

  fl_clip_box(x(), y(), w(), h(), X, Y, W, H);
  if ((W == 0) || (H == 0))
    return;

  fb = viewport->framebuffer();

  // The framebuffer might have changed under us
  src = srcRect.intersect(core::Rect(0, 0, fb->width(), fb->height()));
  if (src.is_empty())
    return;

  if (!mapping().isScaled() && (src == srcRect))
    fb->draw(X - x() + src.tl.x, Y - y() + src.tl.y, X, Y, W, H);
  else
    fb->drawScaled(src, core::Rect(x(), y(), x() + w(), y() + h()),
                   core::Rect(X, Y, X + W, Y + H));
}

void ScreenView::resize(int x, int y, int w, int h)
{
  bool resizing;

  resizing = (w != this->w()) || (h != this->h());

  Fl_Widget::resize(x, y, w, h);

  // The scale factor might have changed
  if (resizing)
    updateCursor();
}

int ScreenView::handle(int event)
{
  core::Point pos;

  switch (event) {
  case FL_ENTER:
    viewport->applyCursor(window(), cursor, cursorHotspot);
    // Yes, we would like some pointer events please!
    return 1;

  case FL_PUSH:
    if (Fl::focus() != this)
      take_focus();
    /* fall through */
  case FL_LEAVE:
  case FL_RELEASE:
  case FL_DRAG:
  case FL_MOVE:
  case FL_MOUSEWHEEL:
    if (event == FL_LEAVE)
      window()->cursor(FL_CURSOR_DEFAULT);

    // Never let the pointer wander off to the other screens
    pos = mapping().toFramebufferClamped({Fl::event_x() - x(),
                                          Fl::event_y() - y()});
    viewport->handlePointerEvent(event, pos);
    return 1;

  case FL_FOCUS:
    viewport->handleFocusIn();
    // Yes, we would like some focus please!
    return 1;

  case FL_UNFOCUS:
    viewport->handleFocusOut();
    return 1;

  case FL_KEYDOWN:
  case FL_KEYUP:
    // Keys are handled by the Viewport via a system event handler
    return 1;
  }

  return Fl_Widget::handle(event);
}

ScreenWindow::ScreenWindow(Viewport* viewport, const core::Rect& src,
                           int index_)
  : Fl_Window(src.width(), src.height()), view(nullptr), index(index_)
{
  Fl_Group* group;
  int mx, my, sx, sy, sw, sh;
  int w, h;

  // Dummy group to prevent FLTK from moving our widgets around
  group = new Fl_Group(0, 0, this->w(), this->h());
  group->resizable(nullptr);
  resizable(group);

  view = new ScreenView(0, 0, this->w(), this->h(), viewport);
  view->setSourceRect(src);

  group->end();

  end();

  callback(handleClose, this);

  // Don't make the window larger than the monitor the window manager
  // is likely to place it on (i.e. the one with the pointer)
  Fl::get_mouse(mx, my);
  Fl::screen_work_area(sx, sy, sw, sh, mx, my);

  w = std::min(src.width(), sw);
  h = std::min(src.height(), sh);
  size(w, h);

  layoutView();
}

void ScreenWindow::setSourceRect(const core::Rect& src)
{
  if (src == view->sourceRect())
    return;

  view->setSourceRect(src);
  layoutView();
}

void ScreenWindow::updateCaption(const char* name)
{
  std::string title;

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"

  title = core::format(_("%s (screen %d) - TigerVNC"), name, index);

#pragma GCC diagnostic pop

  copy_label(title.c_str());
}

void ScreenWindow::draw()
{
  // Only the margins around the view need a background
  if (damage() & ~FL_DAMAGE_CHILD) {
    fl_rectf(0, 0, w(), view->y(), 40, 40, 40);
    fl_rectf(0, view->y() + view->h(),
             w(), h() - view->y() - view->h(), 40, 40, 40);
    fl_rectf(0, view->y(), view->x(), view->h(), 40, 40, 40);
    fl_rectf(view->x() + view->w(), view->y(),
             w() - view->x() - view->w(), view->h(), 40, 40, 40);

    draw_child(*view);
  } else {
    update_child(*view);
  }
}

void ScreenWindow::resize(int x, int y, int w, int h)
{
  bool resizing;

  resizing = (w != this->w()) || (h != this->h());

  Fl_Window::resize(x, y, w, h);

  if (resizing)
    layoutView();
}

void ScreenWindow::layoutView()
{
  const core::Rect& src = view->sourceRect();
  int new_w, new_h;
  double scale;

  if (src.is_empty() || (w() <= 0) || (h() <= 0))
    return;

  // Preserve the aspect ratio, and always shrink to fit as this
  // window has no scroll bars
  scale = std::min((double)w() / src.width(),
                   (double)h() / src.height());
  if ((scaling != "Fit") && (scale > 1.0))
    scale = 1.0;

  new_w = std::max(1L, lround(src.width() * scale));
  new_h = std::max(1L, lround(src.height() * scale));

  view->resize((w() - new_w) / 2, (h() - new_h) / 2, new_w, new_h);

  damage(FL_DAMAGE_ALL);
}

void ScreenWindow::handleClose(Fl_Widget* /*wnd*/, void* /*data*/)
{
  // These windows are just parts of the session, so closing one ends
  // the session, just like closing the main window
  disconnect();
}
