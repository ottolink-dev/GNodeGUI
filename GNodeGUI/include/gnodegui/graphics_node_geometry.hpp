/* Copyright (c) 2024 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#pragma once
#include <string>
#include <vector>

#include <QFontMetrics>
#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include "gnodegui/node_proxy.hpp"

namespace gngui
{

/**
 * The `GraphicsNodeGeometry` class provides the geometry specifications for
 * node layout, such as caption positioning, widget placement, and dimensions
 * for key elements like ports and settings. It allows customization of node
 * dimensions and facilitates the layout process for graphical nodes.
 */
class GraphicsNodeGeometry
{
public:
  GraphicsNodeGeometry() = default;
  GraphicsNodeGeometry(NodeProxy *p_node_proxy,
                       QSizeF     widget_size = QSizeF(0.f, 0.f),
                       bool       footer = false); // a line under the node

  QSizeF  caption_size;
  QPointF caption_pos;
  QRectF  caption_icon_rect; // empty without Style::icon_painter
  QPointF widget_pos;
  QRectF  body_rect;
  QRectF  header_rect;
  QRectF  comment_rect;
  QRectF  footer_rect;
  int     full_width = 0;
  int     full_height = 0;

  std::vector<QRectF> port_label_rects;
  std::vector<QRectF> port_rects;

private:
  void compute_base_metrics(const QFontMetrics &fm);

  void compute_body_and_header();
  void compute_caption(const QFontMetrics &fm, const NodeProxy &node_proxy);
  void compute_comment_height(const QFontMetrics &fm, const std::string &comment);
  void compute_full_dimensions(const QSizeF &widget_size, const NodeProxy &node_proxy);
  void compute_node_width(const QSizeF &widget_size);
  void compute_ports(const QFontMetrics &fm, const NodeProxy &node_proxy);
  void compute_widget_position();

  float line_height = 0.f;
  float margin = 0.f;
  float header_gap = 0.f;
  float node_width = 0.f;
  float comment_height = 0.f;
  float footer_height = 0.f;

  float ports_end_y = 0.f;
};

} // namespace gngui
