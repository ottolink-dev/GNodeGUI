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

  // Draws a glyph into a box, in one color; return false when there is no
  // glyph for that name. The library has no artwork of its own.
  //
  // - Nodes call it with their caption, in a box ahead of the caption. While it
  //   is set, every caption keeps the box, so captions line up; without it,
  //   nodes go without glyphs and the caption leaves no room for one.
  // - The node picker calls it for each row: with a node type ("Gradient"),
  //   or with a category path ending in a slash ("Erosion/" for a top-level
  //   category, "Erosion/Hydraulic" for one below it). Rows without a glyph get
  //   a small dot in the category color.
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

    // maximum number of matching entries listed when searching in the node
    // picker (the add-node popup)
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

    // Icon box ahead of the caption (only with Style::icon_painter set)
    float icon_size = 1.7f;  // in cap heights of the caption font
    float icon_gap = 0.45f;  // between icon and caption, in icon sizes
    float icon_tint = 0.35f; // ink leans to the category color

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

  // The node picker (the add-node popup). Its shades come from the
  // application palette (Window and Text) and mixes of the two, the row dots
  // from Node::color_category, the shadow color from Node::shadow_color.
  // Lengths are in pixels.
  struct Picker
  {
    float width = 312.f;
    float rounding_radius = 10.f;
    float header_height = 40.f;     // search line
    float breadcrumb_height = 28.f; // path back up, inside a category
    float footer_height = 26.f;     // counts and key hints
    float row_height = 29.f;
    float list_padding = 5.f;  // above the first row and below the last
    float visible_rows = 9.5f; // list grows up to this many rows, then scrolls
    float empty_height = 74.f; // list height with nothing to show
    float row_inset = 6.f;     // rows and highlight pill, from the card edges
    float pill_radius = 6.5f;  // highlight pill under the active row
    float icon_size = 16.f;    // glyph or dot ahead of each row
    float icon_inset = 6.f;    // from the row's left edge
    float text_indent = 31.f;  // row label, from the row's left edge
    float margin = 14.f;       // header and footer text from the card edges
    float glyph_size = 3.5f;   // half size of the drawn chevrons and cross
    float glyph_width = 1.4f;  // their stroke
    float dot_radius = 3.f;    // ahead of a row without a glyph
    float small_font = 0.84f;  // counts, paths and hints, of the font size
    float edge_fade = 22.f;    // list fades out this far where it scrolls on
    float wheel_rows = 2.6f;   // rows per wheel notch
    float scrollbar_width = 3.f;
    float scrollbar_min_length = 24.f;

    // shades: the card is the palette's Window with this much Text mixed in,
    // the rest mix Text into the card (0: card, 1: Text)
    float surface_mix = 0.08f;  // card surface, a little off the window
    float border_mix = 0.16f;   // hairline around the card
    float divider_mix = 0.085f; // lines under the header and above the footer
    float hover_mix = 0.09f;    // highlight pill
    float faint_mix = 0.34f;    // counts and hints
    float muted_mix = 0.5f;     // icons, paths, placeholder
    float label_mix = 0.86f;    // row label at rest; active rows get Text
    float match_mix = 0.7f;     // label around the matched part when searching

    float dot_alpha = 0.72f; // row dot at rest
    float dot_alpha_active = 0.95f;
    float dot_min_lightness = 0.272f; // a category color darker than 70/255
    float dot_lift = 0.55f;           // leans this much to dot_lift_color
    float icon_tint = 0.6f;           // glyph ink leans to the category color
    float icon_tint_active = 0.85f;
    float scrollbar_alpha = 0.24f;      // thumb while scrolling
    float scrollbar_rest_alpha = 0.65f; // of that, while the pointer is on the list

    QColor dot_lift_color = QColor(200, 200, 200, 255); // see dot_min_lightness

    // shadow: stacked rounded rects, like the nodes' (0 layers: none)
    int   shadow_layers = 4;
    float shadow_alpha = 0.07f;   // innermost layer
    float shadow_falloff = 0.33f; // outermost layer, relative to innermost
    float shadow_spread = 2.4f;   // each layer grows this much
    float shadow_offset = 1.35f;  // and drops this much

    float appear_travel = 6.f; // the card slides this far in as it appears
    float slide_travel = 8.f;  // rows slide this far when entering or leaving a category
    float slide_alpha = 0.35f; // and start from this opacity
  } picker;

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

    int picker_appear_ms = 170;         // node picker fades in
    int picker_highlight_in_ms = 115;   // highlight pill shows under a row
    int picker_highlight_out_ms = 180;  // and goes
    int picker_highlight_move_ms = 80;  // pill glides to the next row
    int picker_scroll_ms = 115;         // list scrolls
    int picker_slide_ms = 145;          // rows slide in a category level
    int picker_scrollbar_in_ms = 120;   // overlay scrollbar shows
    int picker_scrollbar_out_ms = 260;  // and fades
    int picker_scrollbar_hold_ms = 700; // after the last scroll, before fading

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
