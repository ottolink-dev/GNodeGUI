/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#pragma once

#include <QBrush>
#include <QColor>
#include <QPainterPath>
#include <QPen>
#include <QString>

namespace gngui
{

enum class ToolbarIconKind
{
  ClearAll,
  Dots,
  FitContent,
  Group,
  Import,
  LinkType,
  Load,
  New,
  Reload,
  Save,
  Screenshot,
  SelectAll,
  Viewport
};

struct IconGlyph
{
  QPainterPath path;
  QPen         pen;
  QBrush       brush = Qt::NoBrush;
  float        width = 0.f;
  QString      tooltip;
};

IconGlyph make_toolbar_icon_glyph(ToolbarIconKind kind,
                                  float           width,
                                  const QColor   &color,
                                  float           pen_width = 1.f);

} // namespace gngui
