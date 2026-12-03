/* Copyright (c) 2024 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */

/**
 * @file style.hpp
 * @author Otto Link (otto.link.bv@gmail.com)
 * @brief
 * @copyright Copyright (c) 2024 Otto Link. Distributed under the terms of the
 * GNU General Public License. See the file LICENSE for the full license.
 */
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>

#include <QColor>
#include <QFont>
#include <QPoint>
#include <QRectF>

class QPainter;

#define GN_STYLE gngui::Style::get_style()

namespace gngui
{

class Style
{
public:
  Style() = default;

  static std::shared_ptr<Style> &get_style();

  // Draws the glyph of a node into a box, in one color. It gets the node's
  // caption; return false when there is no glyph for it. While it is set,
  // every header keeps the box, so captions line up. The library has no
  // artwork of its own: without this, nodes go without glyphs and the header
  // leaves no room for one. Only used with node.caption_inside_header.
  std::function<bool(QPainter          *painter,
                     const QRectF      &rect,
                     const QColor      &color,
                     const std::string &name)>
      icon_painter;

  struct Viewer
  {
    QColor color_bg = QColor(42, 42, 42, 255);
    QColor color_toolbar = Qt::lightGray;

    bool   add_toolbar = true;
    QPoint toolbar_window_pos = QPoint(10, 40);
    float  toolbar_width = 32.f;
    bool   add_viewport_icon = true;
    bool   add_new_icon = true;
    bool   add_import_icon = true;
    bool   add_load_save_icons = true;
    bool   add_group = true;

    bool disable_during_update = true;

    // zoom range (view scale); zooming out goes past zoom_min only as far as
    // needed to fit the whole graph in the view
    float zoom_min = 0.15f;
    float zoom_max = 3.f;

    // maximum number of matching entries displayed when filtering the new-node
    // context menu
    size_t max_filtered_nodes = 15;
  } viewer;

  struct Node
  {
    float width = 128.f;
    float padding = 6.f;
    float padding_widget_width = 4.f;
    float padding_widget_height = 6.f;
    float rounding_radius = 8.f;
    float port_radius = 6.f;
    float port_radius_not_selectable = 5.f;
    float vertical_stretching = 1.3f;
    float header_height_scale = 1.2f;

    bool reload_button = true;
    bool settings_button = true;
    bool show_compute_time = true; // running while computed, then the last one

    QColor color_bg = QColor(102, 102, 102, 255);
    QColor color_bg_light = QColor(108, 108, 108, 255);
    QColor color_border = Qt::black;
    QColor color_border_hovered = Qt::black;
    QColor color_caption = Qt::white;
    QColor color_selected = QColor(80, 250, 123, 255);
    QColor color_pinned = QColor(139, 233, 253, 255);
    QColor color_icon = Qt::lightGray;
    QColor color_comment = QColor(255, 121, 198, 255);
    QColor color_footer = QColor(255, 184, 108, 255); // see GraphicsNode::set_footer
    QColor color_port_label = Qt::white;

    QColor color_port_hovered = Qt::white; // QColor(180, 180, 180, 255);
    QColor color_port_selected = QColor(80, 250, 123, 255);

    float pen_width = 1.5;
    float pen_width_hovered = 2;
    float pen_width_selected = 2;

    QColor color_port_data_default = Qt::lightGray;
    QColor color_port_not_selectable = QColor(102, 102, 102, 255);

    std::map<std::string, QColor> color_port_data = {};
    std::map<std::string, QColor> color_category = {};

    // Caption: inside the header band, in a heavier cut; a long caption
    // widens the node. false puts it back above the node.
    bool          caption_inside_header = true;
    QFont::Weight caption_weight = QFont::DemiBold;
    float         caption_indent = 4.f;      // past padding, from the body's left edge
    float         caption_highlight = 0.55f; // ink leans to color_port_hovered when
                                             // hovered or selected

    // Icon box ahead of the caption (only with Style::icon_painter set)
    float icon_size = 1.7f;  // in cap heights of the caption font
    float icon_gap = 0.45f;  // between icon and caption, in icon sizes
    float icon_tint = 0.35f; // ink leans to the category color

    // Header: a wash of the category color with a solid line along the top.
    // header_alpha 1 and header_line_width 0 give a solid header.
    float header_alpha = 0.16f;
    float header_alpha_hovered = 0.21f;
    float header_alpha_computing = 0.5f; // the wash deepens while computing
    float header_line_width = 2.5f;

    // Shadow: stacked rounded rects under the body, lifted when hovered or
    // selected and more while dragged. shadow_layers 0: no shadow.
    QColor shadow_color = Qt::black;
    int    shadow_layers = 4;
    float  shadow_alpha = 0.09f;         // innermost layer at rest
    float  shadow_alpha_lifted = 0.125f; // innermost layer when hovered or selected
    float  shadow_falloff = 0.37f;       // outermost layer, relative to innermost
    float  shadow_spread = 1.6f;         // each layer grows this much
    float  shadow_spread_lifted = 2.3f;
    float  shadow_offset = 2.4f;        // innermost layer drops this much
    float  shadow_offset_step = 0.9f;   // each further layer drops this much more
    float  shadow_offset_lifted = 1.2f; // extra drop when lifted
    float  shadow_drag_lift = 0.85f;    // dragging lifts this much past hover
    float  shadow_min_lod = 0.35f;      // not drawn when zoomed out further

    // Selection: a faint wider ring around the selection ring (alpha 0: none)
    float select_aura_width = 3.5f;
    float select_aura_offset = 2.5f;
    float select_aura_alpha = 0.16f;

    // Pinned: a thin halo off the body
    float pin_halo_width = 1.5f;
    float pin_halo_offset = 4.f;
    float pin_halo_alpha = 0.75f;

    // Ports: a dot of the data color, ringed in color_bg
    float port_dot_inset = 1.5f; // dot radius is port_radius minus this
    float port_ring_width = 2.f;
  } node;

  struct Link
  {
    float  pen_width = 1.f;
    float  pen_width_hovered = 2.f;
    float  pen_width_selected = 3.f;
    float  port_tip_radius = 2.f;
    float  curvature = 0.5f;
    float  underlay_width = 5.f;  // soft stroke under a hovered or selected
    float  underlay_alpha = 0.2f; // solid link, this much wider; alpha 0: none
    QColor color_default = Qt::lightGray;
    QColor color_selected = QColor(80, 250, 123, 255);
  } link;

  struct Group
  {
    float default_width = 256.f;
    float default_height = 256.f;
    float pen_width = 1.f;
    float pen_width_hovered = 1.f;
    float pen_width_selected = 3.f;
    float rounding_radius = 16.f;

    QColor color = Qt::white;
    float  background_fill_alpha = 0.1f;
    QColor color_selected = QColor(80, 250, 123, 255);

    bool bold_caption = true;

    std::map<std::string, QColor> color_map = {{"White", Qt::white},
                                               {"Cyan", QColor(139, 233, 253)},
                                               {"Green", QColor(80, 250, 123)},
                                               {"Orange", QColor(255, 184, 108)},
                                               {"Pink", QColor(255, 121, 198)},
                                               {"Purple", QColor(189, 147, 249)},
                                               {"Red", QColor(255, 85, 85)},
                                               {"Yellow", QColor(241, 250, 140)},
                                               {"Black", Qt::black}};
  } group;

  struct Comment
  {
    float rounding_radius = 4.f;
    float width = 256.f;

    QColor color_text = Qt::lightGray;
    QColor color_bg = QColor(108, 108, 108, 255);
    float  background_fill_alpha = 0.1f;
  } comment;

  // Durations of the graph's transitions, in milliseconds; 0 makes that one
  // instant. Fade::set_enabled(false) turns all of them off at once.
  struct Motion
  {
    int node_appear_ms = 190;      // a node added to a graph on screen fades in
    int node_hover_in_ms = 130;    // border to its hovered color and width
    int node_hover_out_ms = 220;   // and back
    int node_select_in_ms = 200;   // selection ring lands on the border
    int node_select_out_ms = 150;  // and lets go
    int node_pin_in_ms = 200;      // pinned outline fades in
    int node_pin_out_ms = 160;     // and out
    int node_compute_in_ms = 140;  // header turns to the computing hatch
    int node_compute_out_ms = 520; // and settles back once the result is in
    int node_drag_in_ms = 120;     // shadow lifts while the node is dragged
    int node_drag_out_ms = 200;    // and settles once it is dropped
    int port_hover_in_ms = 120;    // port ring brightens under the pointer
    int port_hover_out_ms = 180;   // and dims
    int link_appear_ms = 160;      // a new link fades in
    int link_hover_in_ms = 120;    // color and width towards hovered
    int link_hover_out_ms = 200;   // and back
    int link_select_in_ms = 180;   // towards selected
    int link_select_out_ms = 140;  // and back
    int zoom_glide_ms = 170;       // mouse wheel zoom
    int fit_glide_ms = 260;        // zoom to content

    float node_appear_scale = 0.96f; // scale a node fades in from
    float node_select_travel = 3.f;  // selection ring starts this far out
    float node_pin_travel = 2.5f;    // pinned halo starts this far further out
    float port_hover_growth = 0.2f;  // port radius grows by this fraction
  } motion;

private:
  // Disable copy constructor
  Style(const Style &) = delete;

  // Disable assignment operator
  Style &operator=(const Style &) = delete;

  // Static member to hold the singleton instance
  static std::shared_ptr<Style> instance;
};

QColor get_color_from_data_type(const std::string &data_type);

} // namespace gngui
