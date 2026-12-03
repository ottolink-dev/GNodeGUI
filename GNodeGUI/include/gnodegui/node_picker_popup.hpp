/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */

/**
 * @file node_picker_popup.hpp
 * @author Otto Link (otto.link.bv@gmail.com)
 * @brief Defines the NodePickerPopup class, the popup GraphViewer opens to add
 *        a node.
 * @details A search line on top, then either the categories of the node
 *          inventory (browsing, one level at a time, with a path back up) or
 *          the nodes matching the search, ranked. Everything is painted by the
 *          popup itself; only the search line is a real QLineEdit. Sizes,
 *          shades and durations come from Style::Picker and Style::Motion.
 *
 * @copyright Copyright (c) 2026 Otto Link. Distributed under the terms of the
 *            GNU General Public License. See the file LICENSE for details.
 */

#pragma once
#include <map>
#include <string>
#include <vector>

#include <QColor>
#include <QDialog>
#include <QTimer>

#include "gnodegui/fade.hpp"

class QLineEdit;

namespace gngui
{

/**
 * @brief Color of the dot (and glyph tint) of a node or category in the picker.
 *
 * The category's Style::Node::color_category, opaque, leaning towards @p ink
 * when it is too dark to read on a dark surface; @p fallback when the category
 * has no color.
 */
QColor category_dot_color(const std::string &top_category,
                          const QColor      &fallback,
                          const QColor      &ink);

/**
 * @class NodePickerPopup
 * @brief Modal popup to pick a node type from an inventory.
 *
 * Open it with exec(); it returns QDialog::Accepted once a node was picked and
 * get_chosen_node() then gives its type. Its object name is "gnguiNodePicker",
 * so a host can find it to style it further.
 *
 * Mouse: click a category to enter it, the path above the list to go back up,
 * a node to pick it; anywhere outside closes the popup. Keyboard: typing
 * searches, Up and Down move, Right or Return enter a category, Left or
 * Backspace (with an empty search) go back up, Return picks, Escape clears the
 * search and then closes. A search lists at most
 * Style::Viewer::max_filtered_nodes nodes; the footer says how many more
 * matched.
 */
class NodePickerPopup : public QDialog
{
  Q_OBJECT

public:
  /**
   * @param inventory Node types and their category path ("Erosion/Hydraulic").
   * @param global_anchor Screen point the card's top left corner sits on (or
   *        its bottom left, when there is no room below).
   * @param parent The parent widget, if any.
   */
  NodePickerPopup(const std::map<std::string, std::string> &inventory,
                  const QPoint                             &global_anchor,
                  QWidget                                  *parent = nullptr);

  /** @brief Type of the picked node, empty until one is picked. */
  std::string get_chosen_node() const;

  // --- What the list shows now (for tests and hosts)

  int     get_row_count() const;
  QString get_row_label(int row) const;
  bool    is_row_category(int row) const;
  int     get_active_row() const;

  /** @brief Matches left out of the list by Style::Viewer::max_filtered_nodes. */
  size_t get_hidden_match_count() const;

  /** @brief Category path being browsed, empty at the top level. */
  std::vector<std::string> get_browse_path() const;

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;
  void keyPressEvent(QKeyEvent *event) override;
  void leaveEvent(QEvent *event) override;
  void mouseMoveEvent(QMouseEvent *event) override;
  void mousePressEvent(QMouseEvent *event) override;
  void paintEvent(QPaintEvent *event) override;
  void showEvent(QShowEvent *event) override;
  void wheelEvent(QWheelEvent *event) override;

private:
  struct NodeEntry
  {
    QString                  name;
    QString                  name_lower;
    QString                  category_pretty;
    QString                  haystack_lower; // name and category path
    std::string              raw_name;
    std::string              top_category;
    std::vector<std::string> parts;
  };

  struct RowItem
  {
    bool        is_category = false;
    QString     label;
    QString     subtitle;  // category path (search) or node count (browse)
    std::string target_id; // category segment or node type
    std::string icon;      // node type or category path, see Style::icon_painter
    QColor      dot_color;
    int         match_pos = -1;
    int         match_len = 0;
  };

  // --- Model

  void build_model(const std::map<std::string, std::string> &inventory);
  void resolve_colors();
  void rebuild_rows(int direction);
  void list_browse_rows();
  void list_search_rows(const QStringList &tokens);
  void on_query_changed(const QString &text);

  // --- Navigation

  void activate_row(int row);
  void enter_category(const std::string &category);
  void go_up_category();
  bool handle_nav_key(QKeyEvent *event);
  void set_active_row(int row, bool ensure_visible, bool snap_pill = false);
  void update_hover_from_pos(const QPointF &pos);

  // --- Geometry

  bool   is_searching() const;
  bool   has_breadcrumb() const;
  QRectF breadcrumb_rect() const;
  QRectF card_rect() const;
  QRectF clear_button_rect() const;
  QRectF list_rect() const;
  qreal  content_height() const;
  qreal  max_scroll() const;
  int    row_at_pos(const QPointF &pos) const;
  QRectF row_rect(int row, const QRectF &list) const;
  void   layout_search_box();
  void   place_at_anchor(bool initial);
  void   update_shadow_margins();

  // --- Painting

  void  paint_breadcrumb(QPainter &p, const QRectF &card);
  void  paint_footer(QPainter &p, const QRectF &card);
  void  paint_header(QPainter &p, const QRectF &card);
  void  paint_list(QPainter &p, const QRectF &card);
  void  paint_row(QPainter &p, int row, const QRectF &rect);
  void  paint_scroll_hints(QPainter &p, const QRectF &card, const QRectF &list);
  QFont small_font() const;

  // --- State

  QPoint                   anchor;
  bool                     opens_above = false;
  QLineEdit               *search = nullptr;
  QString                  query_trimmed;
  std::vector<NodeEntry>   entries;
  std::vector<std::string> browse_path;
  std::vector<RowItem>     rows;
  size_t                   hidden_matches = 0;
  std::string              chosen_node;

  int  active_row = -1;
  bool list_hovered = false;
  bool back_hovered = false;
  bool clear_hovered = false;
  int  slide_direction = 0;

  // room around the card for its shadow, from Style::Picker
  int margin_side = 0;
  int margin_top = 0;
  int margin_bottom = 0;

  QColor surface_color;
  QColor border_color;
  QColor divider_color;
  QColor hover_color;
  QColor text_color;
  QColor label_color;
  QColor match_color;
  QColor muted_color;
  QColor faint_color;

  Fade   appear_t;
  Fade   highlight_y;
  Fade   highlight_alpha;
  Fade   scroll_y;
  Fade   scrollbar_alpha;
  Fade   slide_t;
  QTimer scrollbar_timer;
};

} // namespace gngui
