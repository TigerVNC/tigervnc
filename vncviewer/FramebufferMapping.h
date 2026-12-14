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

#ifndef __FRAMEBUFFERMAPPING_H__
#define __FRAMEBUFFERMAPPING_H__

#include <math.h>

#include <core/Rect.h>

// Describes how a rectangle of the remote framebuffer is shown in a
// local display area of a given size, and converts coordinates between
// the two. Local coordinates are relative to the display area.

struct FramebufferMapping {
  FramebufferMapping(const core::Rect& src_, int w_, int h_)
    : src(src_), w(w_), h(h_) {}

  // Is the source shown at a size other than its own?
  bool isScaled() const {
    return (src.width() != w) || (src.height() != h);
  }

  core::Point toFramebuffer(const core::Point& pos) const {
    core::Point fbPos;

    if (!isScaled() || (w <= 0) || (h <= 0))
      return pos.translate(src.tl);

    // Map from the centre of the local pixel to avoid a bias towards
    // the top left
    fbPos.x = (int)floor((pos.x + 0.5) * src.width() / w);
    fbPos.y = (int)floor((pos.y + 0.5) * src.height() / h);

    return fbPos.translate(src.tl);
  }

  // Like toFramebuffer(), but never leaves the source rectangle
  core::Point toFramebufferClamped(const core::Point& pos) const {
    core::Point fbPos;

    fbPos = toFramebuffer(pos);

    if (fbPos.x < src.tl.x)
      fbPos.x = src.tl.x;
    if (fbPos.x >= src.br.x)
      fbPos.x = src.br.x - 1;
    if (fbPos.y < src.tl.y)
      fbPos.y = src.tl.y;
    if (fbPos.y >= src.br.y)
      fbPos.y = src.br.y - 1;

    return fbPos;
  }

  core::Point fromFramebuffer(const core::Point& fbPos) const {
    core::Point pos;

    pos = fbPos.subtract(src.tl);

    if (!isScaled() || src.is_empty())
      return pos;

    return {(int)floor((pos.x + 0.5) * w / src.width()),
            (int)floor((pos.y + 0.5) * h / src.height())};
  }

  // Which local pixels need to be redrawn when the given framebuffer
  // rectangle changes
  core::Rect damageToLocal(const core::Rect& fbRect) const {
    core::Rect r;
    double sx, sy;

    r = fbRect.intersect(src);
    if (r.is_empty())
      return core::Rect();

    r = r.translate(src.tl.negate());

    if (!isScaled())
      return r;

    sx = (double)w / src.width();
    sy = (double)h / src.height();

    // Round outwards, plus an extra pixel as the scaling filter blends
    // in neighbouring pixels
    r = core::Rect((int)floor(r.tl.x * sx) - 1,
                   (int)floor(r.tl.y * sy) - 1,
                   (int)ceil(r.br.x * sx) + 1,
                   (int)ceil(r.br.y * sy) + 1);

    return r.intersect(core::Rect(0, 0, w, h));
  }

  core::Rect src;
  int w, h;
};

#endif
