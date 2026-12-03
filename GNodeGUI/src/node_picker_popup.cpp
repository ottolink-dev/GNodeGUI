/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#include <algorithm>
#include <cmath>
#include <numbers>

#include <QFontMetrics>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QShowEvent>
#include <QWheelEvent>

#include "nlohmann/json.hpp"

#include "gnodegui/logger.hpp"
#include "gnodegui/node_picker_popup.hpp"
#include "gnodegui/style.hpp"
#include "gnodegui/utils.hpp"

namespace gngui
{

QColor category_dot_color(const std::string &top_category,
                          const QColor      &fallback,
                          const QColor      &ink)
{
  const auto &cmap = GN_STYLE->node.color_category;
  auto        it = cmap.find(top_category);
  if (it == cmap.end() || !it->second.isValid())
    return fallback;

  QColor color = it->second;
  color.setAlpha(255);
  if (color.lightnessF() < GN_STYLE->picker.dot_min_lightness)
    color = blend(color, ink, GN_STYLE->picker.dot_lift);
  return color;
}

NodePickerPopup::NodePickerPopup(const std::map<std::string, std::string> &inventory,
                                 const QPoint                             &global_anchor,
                                 QWidget                                  *parent)
    : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint),
      anchor(global_anchor), appear_t([this]() { this->update(); }, 0.),
      highlight_y([this]() { this->update(); }, 0.),
      highlight_alpha([this]() { this->update(); }, 0.),
      scroll_y([this]() { this->update(); }, 0.),
      scrollbar_alpha([this]() { this->update(); }, 0.),
      slide_t([this]() { this->update(); }, 1.)
{
  this->setObjectName(QStringLiteral("gnguiNodePicker"));
  this->setAttribute(Qt::WA_TranslucentBackground, true);
  this->setMouseTracking(true);
  this->resolve_colors();
  this->update_shadow_margins();
  this->build_model(inventory);

  // borderless search line, sitting in the header
  this->search = new QLineEdit(this);
  this->search->setObjectName(QStringLiteral("gnguiNodePickerSearch"));
  this->search->setFrame(false);
  this->search->setPlaceholderText(QStringLiteral("Search nodes…"));
  this->search->setStyleSheet(QStringLiteral("QLineEdit#gnguiNodePickerSearch {"
                                             "  background: transparent;"
                                             "  border: none;"
                                             "  padding: 0px;"
                                             "  margin: 0px;"
                                             "  color: %1;"
                                             "}")
                                  .arg(this->text_color.name()));

  QPalette search_palette = this->search->palette();
  search_palette.setColor(QPalette::PlaceholderText, this->muted_color);
  search_palette.setColor(QPalette::Text, this->text_color);
  this->search->setPalette(search_palette);

  this->search->installEventFilter(this);
  this->connect(this->search,
                &QLineEdit::textChanged,
                this,
                [this](const QString &text) { this->on_query_changed(text); });

  this->scrollbar_timer.setSingleShot(true);
  this->scrollbar_timer.setInterval(GN_STYLE->motion.picker_scrollbar_hold_ms);
  this->connect(&this->scrollbar_timer,
                &QTimer::timeout,
                this,
                [this]()
                {
                  if (!this->list_hovered)
                    this->scrollbar_alpha.to(0.,
                                             GN_STYLE->motion.picker_scrollbar_out_ms);
                });

  this->rebuild_rows(0);
  this->place_at_anchor(true);
}

std::string NodePickerPopup::get_chosen_node() const { return this->chosen_node; }

int NodePickerPopup::get_row_count() const { return static_cast<int>(this->rows.size()); }

QString NodePickerPopup::get_row_label(int row) const
{
  if (row < 0 || row >= this->get_row_count())
    return {};
  return this->rows[row].label;
}

bool NodePickerPopup::is_row_category(int row) const
{
  return row >= 0 && row < this->get_row_count() && this->rows[row].is_category;
}

int NodePickerPopup::get_active_row() const { return this->active_row; }

size_t NodePickerPopup::get_hidden_match_count() const { return this->hidden_matches; }

std::vector<std::string> NodePickerPopup::get_browse_path() const
{
  return this->browse_path;
}

// --- Events

bool NodePickerPopup::eventFilter(QObject *watched, QEvent *event)
{
  if (watched == this->search && event->type() == QEvent::KeyPress)
    if (this->handle_nav_key(static_cast<QKeyEvent *>(event)))
      return true;

  return QDialog::eventFilter(watched, event);
}

void NodePickerPopup::keyPressEvent(QKeyEvent *event)
{
  if (this->handle_nav_key(event))
    return;
  QDialog::keyPressEvent(event);
}

void NodePickerPopup::leaveEvent(QEvent *event)
{
  this->list_hovered = false;
  this->back_hovered = false;
  this->clear_hovered = false;
  if (!this->is_searching())
  {
    this->active_row = -1;
    this->highlight_alpha.to(0.,
                             GN_STYLE->motion.picker_highlight_out_ms,
                             QEasingCurve::InCubic);
  }
  this->scrollbar_timer.start();
  this->update();
  QDialog::leaveEvent(event);
}

void NodePickerPopup::mouseMoveEvent(QMouseEvent *event)
{
  this->update_hover_from_pos(event->position());
  QDialog::mouseMoveEvent(event);
}

void NodePickerPopup::mousePressEvent(QMouseEvent *event)
{
  const QPointF pos = event->position();
  if (!this->card_rect().contains(pos) || event->button() == Qt::RightButton)
  {
    this->reject();
    return;
  }

  if (event->button() != Qt::LeftButton)
    return;

  if (this->is_searching() && this->clear_button_rect().contains(pos))
  {
    this->search->clear();
    this->search->setFocus();
    return;
  }

  if (this->has_breadcrumb() && this->breadcrumb_rect().contains(pos))
  {
    this->go_up_category();
    return;
  }

  const int row = this->row_at_pos(pos);
  if (row >= 0)
    this->activate_row(row);
}

void NodePickerPopup::paintEvent(QPaintEvent *)
{
  const auto &style = GN_STYLE->picker;

  const qreal t = std::clamp(this->appear_t.value(), 0., 1.);
  if (t <= 0.)
    return;

  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing, true);
  p.setOpacity(t);

  // the card comes in from the side it opens to, in whole pixels so the text
  // stays crisp
  const QRectF card = this->card_rect();
  const qreal  dy = std::round((this->opens_above ? 1. : -1.) * style.appear_travel *
                              (1. - t));
  p.translate(0., dy);

  // shadow: stacked rounded rects, outermost first
  const int n = style.shadow_layers;
  p.setPen(Qt::NoPen);
  for (int i = n; i >= 1; i--)
  {
    const qreal weight = n > 1 ? 1. - (1. - style.shadow_falloff) * (i - 1) / (n - 1)
                               : 1.;
    const qreal grow = i * style.shadow_spread;
    const qreal drop = i * style.shadow_offset;

    QColor color = GN_STYLE->node.shadow_color;
    color.setAlphaF(std::clamp(color.alphaF() * style.shadow_alpha * weight, 0., 1.));
    p.setBrush(color);
    p.drawRoundedRect(card.adjusted(-grow, -grow + drop, grow, grow + drop),
                      style.rounding_radius + grow,
                      style.rounding_radius + grow);
  }

  // surface, then the content clipped to it, then the hairline
  QPainterPath card_path;
  card_path.addRoundedRect(card, style.rounding_radius, style.rounding_radius);
  p.fillPath(card_path, this->surface_color);

  p.save();
  p.setClipPath(card_path);
  this->paint_header(p, card);
  if (this->has_breadcrumb())
    this->paint_breadcrumb(p, card);
  this->paint_list(p, card);
  this->paint_footer(p, card);
  p.restore();

  p.setPen(QPen(this->border_color, 1.));
  p.setBrush(Qt::NoBrush);
  p.drawRoundedRect(card.adjusted(0.5, 0.5, -0.5, -0.5),
                    style.rounding_radius - 0.5,
                    style.rounding_radius - 0.5);
}

void NodePickerPopup::showEvent(QShowEvent *event)
{
  QDialog::showEvent(event);

  if (this->search)
  {
    this->search->setFocus();
    QTimer::singleShot(0,
                       this->search,
                       [this]()
                       {
                         if (this->search)
                           this->search->setFocus();
                       });
  }

  this->appear_t.set(0.);
  this->appear_t.to(1., GN_STYLE->motion.picker_appear_ms);
}

void NodePickerPopup::wheelEvent(QWheelEvent *event)
{
  event->accept();

  const qreal max_sc = this->max_scroll();
  if (max_sc <= 0.)
    return;

  qreal delta = 0.;
  if (!event->pixelDelta().isNull())
    delta = -event->pixelDelta().y();
  else
    delta = -(event->angleDelta().y() / 120.) * GN_STYLE->picker.row_height *
            GN_STYLE->picker.wheel_rows;

  const qreal target = std::clamp(this->scroll_y.target() + delta, 0., max_sc);
  this->scroll_y.to(target, GN_STYLE->motion.picker_scroll_ms);
  this->scrollbar_alpha.to(1., GN_STYLE->motion.picker_scrollbar_in_ms);
  this->scrollbar_timer.start();

  // the list moved under the pointer
  this->update_hover_from_pos(this->mapFromGlobal(QCursor::pos()));
}

// --- Model

void NodePickerPopup::build_model(const std::map<std::string, std::string> &inventory)
{
  this->entries.reserve(inventory.size());
  for (const auto &[name, category] : inventory)
  {
    NodeEntry e;
    e.raw_name = name;
    e.name = QString::fromStdString(name);
    e.name_lower = e.name.toLower();
    e.parts = split_string(category, '/');
    e.top_category = e.parts.empty() ? std::string() : e.parts.front();

    QStringList pretty_parts;
    for (const std::string &part : e.parts)
      pretty_parts << QString::fromStdString(part);
    e.category_pretty = pretty_parts.join(QStringLiteral(" › "));

    e.haystack_lower = e.name_lower + QLatin1Char(' ') +
                       QString::fromStdString(category).toLower();
    this->entries.push_back(std::move(e));
  }

  std::sort(this->entries.begin(),
            this->entries.end(),
            [](const NodeEntry &a, const NodeEntry &b)
            { return a.name_lower < b.name_lower; });
}

void NodePickerPopup::resolve_colors()
{
  const auto &style = GN_STYLE->picker;

  const QColor window = this->palette().color(QPalette::Window);
  this->text_color = this->palette().color(QPalette::Text);
  this->surface_color = blend(window, this->text_color, style.surface_mix);

  const auto mix = [this](float amount)
  { return blend(this->surface_color, this->text_color, amount); };

  this->border_color = mix(style.border_mix);
  this->divider_color = mix(style.divider_mix);
  this->hover_color = mix(style.hover_mix);
  this->faint_color = mix(style.faint_mix);
  this->muted_color = mix(style.muted_mix);
  this->label_color = mix(style.label_mix);
  this->match_color = mix(style.match_mix);
}

void NodePickerPopup::rebuild_rows(int direction)
{
  this->rows.clear();
  this->hidden_matches = 0;
  this->scroll_y.set(0.);

  if (this->is_searching())
    this->list_search_rows(
        this->query_trimmed.split(QLatin1Char(' '), Qt::SkipEmptyParts));
  else
    this->list_browse_rows();

  this->slide_direction = direction;
  if (direction != 0)
  {
    this->slide_t.set(0.);
    this->slide_t.to(1., GN_STYLE->motion.picker_slide_ms);
  }
  else
  {
    this->slide_t.set(1.);
  }
}

void NodePickerPopup::list_browse_rows()
{
  // the categories one level below browse_path, then the nodes right in it
  const size_t                   depth = this->browse_path.size();
  std::map<std::string, int>     sub_counts;
  std::vector<const NodeEntry *> direct_nodes;

  for (const auto &e : this->entries)
  {
    if (e.parts.size() < depth ||
        !std::equal(this->browse_path.begin(), this->browse_path.end(), e.parts.begin()))
      continue;

    if (e.parts.size() == depth)
      direct_nodes.push_back(&e);
    else
      sub_counts[e.parts[depth]]++;
  }

  for (const auto &[sub, count] : sub_counts)
  {
    const std::string top = this->browse_path.empty() ? sub : this->browse_path.front();

    RowItem item;
    item.is_category = true;
    item.label = QString::fromStdString(sub);
    item.subtitle = QString::number(count);
    item.target_id = sub;
    // "Erosion/Hydraulic"; a top-level category as "Erosion/", which cannot
    // be mistaken for a node of the same name
    for (const std::string &part : this->browse_path)
      item.icon += part + "/";
    item.icon += this->browse_path.empty() ? sub + "/" : sub;
    item.dot_color = category_dot_color(top, this->muted_color, this->text_color);
    this->rows.push_back(std::move(item));
  }

  for (const NodeEntry *e : direct_nodes)
  {
    RowItem item;
    item.label = e->name;
    item.target_id = e->raw_name;
    item.icon = e->raw_name;
    item.dot_color = category_dot_color(e->top_category,
                                        this->muted_color,
                                        this->text_color);
    this->rows.push_back(std::move(item));
  }

  this->active_row = -1;
  this->highlight_alpha.set(0.);
}

void NodePickerPopup::list_search_rows(const QStringList &tokens)
{
  // every token has to be in the name or the category path; names starting
  // with the query come first, then names containing it, then the rest. A
  // search of spaces only lists every node, as the old menu did.
  struct Match
  {
    int              rank = 2;
    int              pos = -1;
    const NodeEntry *entry = nullptr;
  };

  std::vector<Match> matches;
  matches.reserve(this->entries.size());

  for (const auto &e : this->entries)
  {
    const bool all_found = std::all_of(tokens.begin(),
                                       tokens.end(),
                                       [&e](const QString &token)
                                       { return e.haystack_lower.contains(token); });
    if (!all_found)
      continue;

    Match m{2, -1, &e};
    if (!tokens.isEmpty())
    {
      m.pos = static_cast<int>(e.name_lower.indexOf(this->query_trimmed));
      if (m.pos >= 0)
        m.rank = m.pos == 0 ? 0 : 1;
      else
        m.pos = static_cast<int>(e.name_lower.indexOf(tokens.front()));
    }
    matches.push_back(m);
  }

  if (!tokens.isEmpty())
    std::stable_sort(matches.begin(),
                     matches.end(),
                     [](const Match &a, const Match &b)
                     {
                       if (a.rank != b.rank)
                         return a.rank < b.rank;
                       return a.entry->name.size() < b.entry->name.size();
                     });

  const size_t count = std::min(matches.size(), GN_STYLE->viewer.max_filtered_nodes);
  this->hidden_matches = matches.size() - count;
  this->rows.reserve(count);

  for (size_t k = 0; k < count; ++k)
  {
    const Match     &m = matches[k];
    const NodeEntry *e = m.entry;

    RowItem item;
    item.label = e->name;
    item.subtitle = e->category_pretty;
    item.target_id = e->raw_name;
    item.icon = e->raw_name;
    item.dot_color = category_dot_color(e->top_category,
                                        this->muted_color,
                                        this->text_color);
    if (m.pos >= 0)
    {
      item.match_pos = m.pos;
      item.match_len = static_cast<int>(
          (m.rank <= 1 ? this->query_trimmed : tokens.front()).size());
    }
    this->rows.push_back(std::move(item));
  }

  this->set_active_row(this->rows.empty() ? -1 : 0, false, true);
}

void NodePickerPopup::on_query_changed(const QString &text)
{
  this->query_trimmed = text.trimmed().toLower();
  this->layout_search_box();
  this->rebuild_rows(0);
  this->place_at_anchor(false);
  this->update();
}

// --- Navigation

void NodePickerPopup::activate_row(int row)
{
  if (row < 0 || row >= this->get_row_count())
    return;

  const RowItem &item = this->rows[row];
  if (item.is_category)
  {
    this->enter_category(item.target_id);
  }
  else
  {
    this->chosen_node = item.target_id;
    this->accept();
  }
}

void NodePickerPopup::enter_category(const std::string &category)
{
  this->browse_path.push_back(category);
  this->rebuild_rows(1);
  this->place_at_anchor(false);
  this->set_active_row(this->rows.empty() ? -1 : 0, false, true);
  this->update();
}

void NodePickerPopup::go_up_category()
{
  if (this->browse_path.empty())
    return;

  const std::string left = this->browse_path.back();
  this->browse_path.pop_back();
  this->rebuild_rows(-1);
  this->place_at_anchor(false);

  // back on the category just left
  for (int i = 0; i < this->get_row_count(); ++i)
    if (this->rows[i].is_category && this->rows[i].target_id == left)
    {
      this->set_active_row(i, true, true);
      break;
    }

  this->update();
}

bool NodePickerPopup::handle_nav_key(QKeyEvent *event)
{
  const int  count = this->get_row_count();
  const bool on_row = this->active_row >= 0 && this->active_row < count;

  switch (event->key())
  {
  case Qt::Key_Down:
    if (count > 0)
      this->set_active_row((this->active_row + 1) % count, true);
    return true;

  case Qt::Key_Up:
    if (count > 0)
      this->set_active_row(this->active_row <= 0 ? count - 1 : this->active_row - 1,
                           true);
    return true;

  case Qt::Key_Right:
    if (!this->is_searching() && on_row && this->rows[this->active_row].is_category)
    {
      this->enter_category(this->rows[this->active_row].target_id);
      return true;
    }
    return false;

  case Qt::Key_Left:
    if (this->has_breadcrumb())
    {
      this->go_up_category();
      return true;
    }
    return false;

  case Qt::Key_Backspace:
    if (this->has_breadcrumb())
    {
      this->go_up_category();
      return true;
    }
    return false;

  case Qt::Key_Return:
  case Qt::Key_Enter:
    this->activate_row(on_row ? this->active_row : 0);
    return true;

  case Qt::Key_Escape:
    if (this->is_searching())
      this->search->clear();
    else
      this->reject();
    return true;

  default:
    return false;
  }
}

void NodePickerPopup::set_active_row(int row, bool ensure_visible, bool snap_pill)
{
  const auto &style = GN_STYLE->picker;
  const auto &motion = GN_STYLE->motion;

  if (row < 0 || row >= this->get_row_count())
  {
    this->active_row = -1;
    this->highlight_alpha.to(0., motion.picker_highlight_out_ms, QEasingCurve::InCubic);
    this->update();
    return;
  }

  this->active_row = row;
  const qreal target_y = style.list_padding + row * style.row_height;
  if (snap_pill || this->highlight_alpha.value() < 0.03)
    this->highlight_y.set(target_y);
  else
    this->highlight_y.to(target_y, motion.picker_highlight_move_ms);

  this->highlight_alpha.to(1., motion.picker_highlight_in_ms);

  if (ensure_visible)
  {
    const qreal list_h = this->list_rect().height();
    const qreal scroll = this->scroll_y.target();
    const qreal top = target_y - style.list_padding;
    const qreal bottom = target_y + style.row_height + style.list_padding;

    if (top < scroll)
      this->scroll_y.to(std::max(0., top), motion.picker_scroll_ms);
    else if (bottom > scroll + list_h)
      this->scroll_y.to(std::min(this->max_scroll(), bottom - list_h),
                        motion.picker_scroll_ms);
  }

  this->update();
}

void NodePickerPopup::update_hover_from_pos(const QPointF &pos)
{
  const bool over_clear = this->is_searching() && this->clear_button_rect().contains(pos);
  const bool over_back = this->has_breadcrumb() && this->breadcrumb_rect().contains(pos);
  const bool over_list = this->list_rect().contains(pos);

  if (over_clear != this->clear_hovered || over_back != this->back_hovered)
  {
    this->clear_hovered = over_clear;
    this->back_hovered = over_back;
    this->update();
  }

  this->setCursor((over_clear || over_back || over_list) ? Qt::PointingHandCursor
                                                         : Qt::ArrowCursor);

  if (over_list)
  {
    if (!this->list_hovered)
    {
      this->list_hovered = true;
      if (this->max_scroll() > 0.)
        this->scrollbar_alpha.to(GN_STYLE->picker.scrollbar_rest_alpha,
                                 GN_STYLE->motion.picker_scrollbar_in_ms);
    }

    const int row = this->row_at_pos(pos);
    if (row != this->active_row)
      this->set_active_row(row, false);
  }
  else
  {
    if (this->list_hovered)
    {
      this->list_hovered = false;
      this->scrollbar_timer.start();
    }
    // while searching the top match stays highlighted for Return
    if (!this->is_searching() && this->active_row != -1)
      this->set_active_row(-1, false);
  }
}

// --- Geometry

bool NodePickerPopup::is_searching() const
{
  return this->search && !this->search->text().isEmpty();
}

bool NodePickerPopup::has_breadcrumb() const
{
  return !this->is_searching() && !this->browse_path.empty();
}

QRectF NodePickerPopup::breadcrumb_rect() const
{
  const QRectF c = this->card_rect();
  return QRectF(c.left(),
                c.top() + GN_STYLE->picker.header_height,
                c.width(),
                GN_STYLE->picker.breadcrumb_height);
}

QRectF NodePickerPopup::card_rect() const
{
  return QRectF(this->margin_side,
                this->margin_top,
                this->width() - 2 * this->margin_side,
                this->height() - this->margin_top - this->margin_bottom);
}

QRectF NodePickerPopup::clear_button_rect() const
{
  const auto  &style = GN_STYLE->picker;
  const QRectF c = this->card_rect();
  const qreal  size = 2. * style.row_inset + 2. * style.glyph_size;
  // centered on the column of the rows' chevrons
  return QRectF(c.right() - style.margin - 0.5 * style.glyph_size - 0.5 * size,
                c.top() + std::round((style.header_height - size) * 0.5),
                size,
                size);
}

QRectF NodePickerPopup::list_rect() const
{
  const auto  &style = GN_STYLE->picker;
  const QRectF c = this->card_rect();
  const qreal  top = c.top() + style.header_height +
                    (this->has_breadcrumb() ? style.breadcrumb_height : 0.);
  const qreal bottom = c.bottom() - style.footer_height;
  return QRectF(c.left(), top, c.width(), std::max(0., bottom - top));
}

qreal NodePickerPopup::content_height() const
{
  const auto &style = GN_STYLE->picker;
  return this->rows.empty() ? 0.
                            : static_cast<qreal>(this->rows.size()) * style.row_height +
                                  2. * style.list_padding;
}

qreal NodePickerPopup::max_scroll() const
{
  return std::max(0., this->content_height() - this->list_rect().height());
}

int NodePickerPopup::row_at_pos(const QPointF &pos) const
{
  const QRectF list = this->list_rect();
  if (!list.contains(pos) || this->rows.empty())
    return -1;

  const qreal y = pos.y() - list.top() + std::round(this->scroll_y.value()) -
                  GN_STYLE->picker.list_padding;
  if (y < 0.)
    return -1;

  const int row = static_cast<int>(y / GN_STYLE->picker.row_height);
  return row < this->get_row_count() ? row : -1;
}

QRectF NodePickerPopup::row_rect(int row, const QRectF &list) const
{
  const auto &style = GN_STYLE->picker;
  return QRectF(list.left() + style.row_inset,
                list.top() + style.list_padding + row * style.row_height -
                    std::round(this->scroll_y.value()),
                list.width() - 2. * style.row_inset,
                style.row_height);
}

void NodePickerPopup::layout_search_box()
{
  if (!this->search)
    return;

  // the text starts where the row labels do, and stops short of the clear
  // button once there is something to clear
  const auto  &style = GN_STYLE->picker;
  const QRectF c = this->card_rect();
  const qreal  left = c.left() + style.row_inset + style.text_indent;
  const qreal  right = this->is_searching() ? this->clear_button_rect().left()
                                            : c.right() - style.margin;
  const int    h = this->search->sizeHint().height();

  this->search->setGeometry(
      static_cast<int>(std::round(left)),
      static_cast<int>(std::round(c.top() + (style.header_height - h) * 0.5)),
      std::max(1, static_cast<int>(std::round(right - left))),
      h);
}

void NodePickerPopup::place_at_anchor(bool initial)
{
  const auto &style = GN_STYLE->picker;

  const qreal full_list = this->content_height();
  const qreal max_list = style.visible_rows * style.row_height + style.list_padding;
  const qreal list_h = this->rows.empty() ? style.empty_height
                                          : std::min(full_list, max_list);

  const int card_w = static_cast<int>(std::round(style.width));
  const int card_h = static_cast<int>(std::round(
      style.header_height + (this->has_breadcrumb() ? style.breadcrumb_height : 0.) +
      list_h + style.footer_height));
  const int total_w = card_w + 2 * this->margin_side;
  const int total_h = card_h + this->margin_top + this->margin_bottom;

  const QScreen *screen = QGuiApplication::screenAt(this->anchor);
  if (!screen)
    screen = QGuiApplication::primaryScreen();
  const QRect avail = screen ? screen->availableGeometry()
                             : QRect(this->anchor, QSize(total_w, total_h));

  // x, y: the card's top left corner on screen
  int x = initial ? this->anchor.x() : this->x() + this->margin_side;
  int y = 0;

  if (initial)
  {
    // below the pointer, or above it when it does not fit below
    y = this->anchor.y();
    this->opens_above = false;
    if (y + card_h > avail.bottom() + 1 && this->anchor.y() - card_h >= avail.top())
    {
      y = this->anchor.y() - card_h;
      this->opens_above = true;
    }
  }
  else
  {
    // keep the edge on the pointer still while the height follows the list
    const int top = this->y() + this->margin_top;
    const int bottom = top + this->height() - this->margin_top - this->margin_bottom;
    y = this->opens_above ? bottom - card_h : top;
  }

  x = std::clamp(x, avail.left(), std::max(avail.left(), avail.right() + 1 - card_w));
  y = std::clamp(y, avail.top(), std::max(avail.top(), avail.bottom() + 1 - card_h));

  this->setGeometry(x - this->margin_side, y - this->margin_top, total_w, total_h);
  this->layout_search_box();
}

void NodePickerPopup::update_shadow_margins()
{
  // room for the outermost shadow layer, and for the card sliding in
  const auto &style = GN_STYLE->picker;
  const int   n = std::max(0, style.shadow_layers);
  const qreal spread = n * style.shadow_spread;
  const qreal drop = n * style.shadow_offset;

  this->margin_side = static_cast<int>(std::ceil(spread)) + 1;
  this->margin_top = static_cast<int>(
                         std::ceil(std::max(0., spread - drop) + style.appear_travel)) +
                     1;
  this->margin_bottom = static_cast<int>(std::ceil(spread + drop + style.appear_travel)) +
                        1;
}

// --- Painting

QFont NodePickerPopup::small_font() const
{
  QFont font = this->font();
  if (font.pointSizeF() > 0.)
    font.setPointSizeF(font.pointSizeF() * GN_STYLE->picker.small_font);
  else
    font.setPixelSize(
        std::max(1, qRound(font.pixelSize() * GN_STYLE->picker.small_font)));
  return font;
}

namespace
{

QPen glyph_pen(const QColor &color)
{
  QPen pen(color, GN_STYLE->picker.glyph_width);
  pen.setCapStyle(Qt::RoundCap);
  pen.setJoinStyle(Qt::RoundJoin);
  return pen;
}

// a chevron pointing left (direction -1) or right (+1), its tip at tip
void draw_chevron(QPainter &p, const QPointF &tip, int direction, const QColor &color)
{
  const qreal s = GN_STYLE->picker.glyph_size;
  p.setPen(glyph_pen(color));
  p.setBrush(Qt::NoBrush);
  p.drawPolyline(QPolygonF() << QPointF(tip.x() - direction * s, tip.y() - s) << tip
                             << QPointF(tip.x() - direction * s, tip.y() + s));
}

} // namespace

void NodePickerPopup::paint_breadcrumb(QPainter &p, const QRectF &card)
{
  const auto  &style = GN_STYLE->picker;
  const QRectF br = this->breadcrumb_rect();

  if (this->back_hovered)
  {
    p.setPen(Qt::NoPen);
    p.setBrush(this->hover_color);
    p.drawRoundedRect(br.adjusted(style.row_inset, 1., -style.row_inset, -1.),
                      style.pill_radius,
                      style.pill_radius);
  }

  // the back chevron sits where the row glyphs do, the path where their
  // labels start
  const QColor ink = this->back_hovered ? this->text_color : this->muted_color;
  const qreal  icon_x = br.left() + style.row_inset + style.icon_inset;
  draw_chevron(
      p,
      QPointF(icon_x + style.icon_size * 0.5 - style.glyph_size * 0.5, br.center().y()),
      -1,
      ink);

  QStringList crumbs;
  for (const std::string &part : this->browse_path)
    crumbs << QString::fromStdString(part);

  QFont font = this->small_font();
  font.setWeight(QFont::Medium);
  const qreal left = br.left() + style.row_inset + style.text_indent;

  p.setFont(font);
  p.setPen(ink);
  p.drawText(
      QRectF(left, br.top(), br.right() - style.margin - left, br.height()),
      Qt::AlignLeft | Qt::AlignVCenter,
      QFontMetrics(font).elidedText(crumbs.join(QStringLiteral("  ›  ")),
                                    Qt::ElideLeft,
                                    static_cast<int>(br.right() - style.margin - left)));

  p.fillRect(QRectF(card.left() + style.row_inset,
                    br.bottom() - 1.,
                    card.width() - 2. * style.row_inset,
                    1.),
             this->divider_color);
}

void NodePickerPopup::paint_footer(QPainter &p, const QRectF &card)
{
  const auto  &style = GN_STYLE->picker;
  const QRectF fr(card.left(),
                  card.bottom() - style.footer_height,
                  card.width(),
                  style.footer_height);

  p.fillRect(QRectF(card.left() + style.row_inset,
                    fr.top(),
                    card.width() - 2. * style.row_inset,
                    1.),
             this->divider_color);

  const auto plural = [](size_t n, const char *one, const char *many)
  { return QStringLiteral("%1 %2").arg(n).arg(QLatin1String(n == 1 ? one : many)); };

  QString left_text;
  if (this->is_searching())
  {
    const size_t shown = this->rows.size();
    left_text = this->hidden_matches > 0 ? QStringLiteral("%1 of %2 matches")
                                               .arg(shown)
                                               .arg(shown + this->hidden_matches)
                                         : plural(shown, "match", "matches");
  }
  else
  {
    const auto   categories = static_cast<size_t>(std::count_if(this->rows.begin(),
                                                              this->rows.end(),
                                                              [](const RowItem &r)
                                                              { return r.is_category; }));
    const size_t nodes = this->rows.size() - categories;

    QStringList parts;
    if (categories > 0)
      parts << plural(categories, "category", "categories");
    if (nodes > 0 || categories == 0)
      parts << plural(nodes, "node", "nodes");
    left_text = parts.join(QStringLiteral(", "));
  }

  const QString right_text = this->has_breadcrumb() ? QStringLiteral("← back   ↵ add")
                                                    : QStringLiteral("↑↓ move   ↵ add");

  const QRectF text_rect = fr.adjusted(style.margin, 0., -style.margin, 0.);
  p.setFont(this->small_font());
  p.setPen(this->faint_color);
  p.drawText(text_rect, Qt::AlignLeft | Qt::AlignVCenter, left_text);
  p.drawText(text_rect, Qt::AlignRight | Qt::AlignVCenter, right_text);
}

void NodePickerPopup::paint_header(QPainter &p, const QRectF &card)
{
  const auto &style = GN_STYLE->picker;
  const qreal cy = card.top() + style.header_height * 0.5;

  // magnifier, centered on the row glyphs' column
  const QColor  ink = this->is_searching() ? this->text_color : this->muted_color;
  const qreal   r = style.glyph_size * 1.25;
  const QPointF center(card.left() + style.row_inset + style.icon_inset +
                           style.icon_size * 0.5 - r * 0.25,
                       cy - r * 0.25);
  p.setPen(glyph_pen(ink));
  p.setBrush(Qt::NoBrush);
  p.drawEllipse(center, r, r);
  p.drawLine(center + QPointF(r, r) / std::numbers::sqrt2, center + QPointF(r, r) * 1.45);

  // clear button once there is something to clear
  if (this->is_searching())
  {
    const QRectF cb = this->clear_button_rect();
    if (this->clear_hovered)
    {
      p.setPen(Qt::NoPen);
      p.setBrush(this->hover_color);
      p.drawRoundedRect(cb, style.pill_radius, style.pill_radius);
    }

    const qreal s = style.glyph_size * 0.9;
    p.setPen(glyph_pen(this->clear_hovered ? this->text_color : this->muted_color));
    p.drawLine(cb.center() + QPointF(-s, -s), cb.center() + QPointF(s, s));
    p.drawLine(cb.center() + QPointF(s, -s), cb.center() + QPointF(-s, s));
  }

  p.fillRect(QRectF(card.left() + style.row_inset,
                    card.top() + style.header_height - 1.,
                    card.width() - 2. * style.row_inset,
                    1.),
             this->divider_color);
}

void NodePickerPopup::paint_list(QPainter &p, const QRectF &card)
{
  const auto  &style = GN_STYLE->picker;
  const QRectF list = this->list_rect();

  p.save();
  p.setClipRect(list);

  // entering or leaving a category: the rows slide in from that side
  const qreal st = std::clamp(this->slide_t.value(), 0., 1.);
  if (st < 1.)
  {
    p.setOpacity(p.opacity() * (style.slide_alpha + (1. - style.slide_alpha) * st));
    p.translate(std::round(this->slide_direction * style.slide_travel * (1. - st)), 0.);
  }

  if (this->rows.empty())
  {
    p.setFont(this->font());
    p.setPen(this->muted_color);
    p.drawText(list, Qt::AlignCenter, QStringLiteral("No matching nodes"));
    p.restore();
    return;
  }

  // highlight pill, gliding from row to row
  const qreal h_alpha = std::clamp(this->highlight_alpha.value(), 0., 1.);
  if (h_alpha > 0.)
  {
    const QRectF pill(list.left() + style.row_inset,
                      list.top() + std::round(this->highlight_y.value()) -
                          std::round(this->scroll_y.value()) + 1.,
                      list.width() - 2. * style.row_inset,
                      style.row_height - 2.);
    QColor       fill = this->hover_color;
    fill.setAlphaF(fill.alphaF() * h_alpha);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(pill, style.pill_radius, style.pill_radius);
  }

  const qreal scroll = std::round(this->scroll_y.value());
  const int   first = std::max(
      0,
      static_cast<int>((scroll - style.list_padding) / style.row_height) - 1);
  const int last = std::min(
      this->get_row_count() - 1,
      static_cast<int>((scroll + list.height()) / style.row_height) + 1);

  for (int i = first; i <= last; ++i)
    this->paint_row(p, i, this->row_rect(i, list));

  p.restore();

  this->paint_scroll_hints(p, card, list);
}

void NodePickerPopup::paint_row(QPainter &p, int row, const QRectF &rect)
{
  const auto    &style = GN_STYLE->picker;
  const RowItem &item = this->rows[row];
  const bool     active = row == this->active_row;

  // the node's glyph (or the category's) leaning to the category color, or a
  // small dot of that color where the host has none
  const QRectF icon_box(rect.left() + style.icon_inset,
                        std::round(rect.center().y() - style.icon_size * 0.5),
                        style.icon_size,
                        style.icon_size);
  const QColor icon_ink = blend(this->text_color,
                                item.dot_color,
                                active ? style.icon_tint_active : style.icon_tint);

  bool has_glyph = false;
  if (GN_STYLE->icon_painter)
  {
    p.save();
    has_glyph = GN_STYLE->icon_painter(&p, icon_box, icon_ink, item.icon);
    p.restore();
  }

  if (!has_glyph)
  {
    QColor dot = item.dot_color;
    dot.setAlphaF(dot.alphaF() * (active ? style.dot_alpha_active : style.dot_alpha));
    p.setPen(Qt::NoPen);
    p.setBrush(dot);
    p.drawEllipse(icon_box.center(), style.dot_radius, style.dot_radius);
  }

  const QFont        main_font = this->font();
  const QFont        sub_font = this->small_font();
  const QFontMetrics main_fm(main_font);
  const QFontMetrics sub_fm(sub_font);

  // right-hand side: chevron and node count for a category, category path
  // for a search result
  const qreal text_left = rect.left() + style.text_indent;
  qreal       right_edge = rect.right() - style.margin + style.row_inset;

  if (item.is_category)
  {
    draw_chevron(p,
                 QPointF(right_edge, rect.center().y()),
                 1,
                 active ? this->text_color : this->muted_color);
    right_edge -= 2. * style.glyph_size + style.row_inset;

    if (!item.subtitle.isEmpty())
    {
      p.setFont(sub_font);
      p.setPen(this->faint_color);
      p.drawText(QRectF(text_left, rect.top(), right_edge - text_left, rect.height()),
                 Qt::AlignRight | Qt::AlignVCenter,
                 item.subtitle);
      right_edge -= sub_fm.horizontalAdvance(item.subtitle) + style.row_inset;
    }
  }
  else if (!item.subtitle.isEmpty())
  {
    const qreal sub_left = text_left + main_fm.horizontalAdvance(item.label) +
                           style.margin;
    const qreal sub_w = right_edge - sub_left;
    if (sub_w > 2. * style.margin)
    {
      p.setFont(sub_font);
      p.setPen(active ? this->muted_color : this->faint_color);
      p.drawText(
          QRectF(sub_left, rect.top(), sub_w, rect.height()),
          Qt::AlignRight | Qt::AlignVCenter,
          sub_fm.elidedText(item.subtitle, Qt::ElideLeft, static_cast<int>(sub_w)));
      right_edge = sub_left - style.row_inset;
    }
  }

  // label, the matched part in full ink and bold when searching
  const qreal text_w = std::max(0., right_edge - text_left);

  if (item.match_pos >= 0 && item.match_len > 0 && item.match_pos < item.label.size())
  {
    QFont bold_font = main_font;
    bold_font.setWeight(QFont::DemiBold);

    const QString parts[3] = {item.label.left(item.match_pos),
                              item.label.mid(item.match_pos, item.match_len),
                              item.label.mid(item.match_pos + item.match_len)};

    qreal x = text_left;
    for (int k = 0; k < 3 && x < right_edge; ++k)
    {
      if (parts[k].isEmpty())
        continue;

      const QFont       &font = k == 1 ? bold_font : main_font;
      const QFontMetrics fm(font);
      const qreal        room = right_edge - x;
      const QString      text = fm.elidedText(parts[k],
                                         Qt::ElideRight,
                                         static_cast<int>(room));

      p.setFont(font);
      p.setPen(k == 1 ? this->text_color : this->match_color);
      p.drawText(QRectF(x, rect.top(), room, rect.height()),
                 Qt::AlignLeft | Qt::AlignVCenter,
                 text);
      x += fm.horizontalAdvance(text);
    }
  }
  else
  {
    p.setFont(main_font);
    p.setPen(active ? this->text_color : this->label_color);
    p.drawText(QRectF(text_left, rect.top(), text_w, rect.height()),
               Qt::AlignLeft | Qt::AlignVCenter,
               main_fm.elidedText(item.label, Qt::ElideRight, static_cast<int>(text_w)));
  }
}

void NodePickerPopup::paint_scroll_hints(QPainter     &p,
                                         const QRectF &card,
                                         const QRectF &list)
{
  const auto &style = GN_STYLE->picker;
  const qreal max_sc = this->max_scroll();
  if (max_sc <= 0.)
    return;

  // where the list runs on past an edge it fades into the card rather than
  // being cut by it, which also says there is more that way
  const qreal scroll = this->scroll_y.value();
  const qreal fade_h = style.edge_fade;
  const qreal above = std::clamp(scroll / fade_h, 0., 1.);
  const qreal below = std::clamp((max_sc - scroll) / fade_h, 0., 1.);

  QColor solid = this->surface_color;
  QColor clear = this->surface_color;
  clear.setAlpha(0);

  if (above > 0.)
  {
    solid.setAlphaF(above);
    QLinearGradient g(0., list.top(), 0., list.top() + fade_h);
    g.setColorAt(0., solid);
    g.setColorAt(1., clear);
    p.fillRect(QRectF(list.left(), list.top(), list.width(), fade_h), g);
  }
  if (below > 0.)
  {
    solid.setAlphaF(below);
    QLinearGradient g(0., list.bottom() - fade_h, 0., list.bottom());
    g.setColorAt(0., clear);
    g.setColorAt(1., solid);
    p.fillRect(QRectF(list.left(), list.bottom() - fade_h, list.width(), fade_h), g);
  }

  // slim overlay scrollbar on the right edge
  const qreal sb_alpha = std::clamp(this->scrollbar_alpha.value(), 0., 1.);
  if (sb_alpha <= 0.)
    return;

  const qreal track_top = list.top() + style.list_padding;
  const qreal track_h = list.height() - 2. * style.list_padding;
  const qreal thumb_h = std::max<qreal>(style.scrollbar_min_length,
                                        track_h * list.height() / this->content_height());
  const qreal frac = std::clamp(scroll / max_sc, 0., 1.);
  const qreal w = style.scrollbar_width;

  QColor thumb = this->text_color;
  thumb.setAlphaF(style.scrollbar_alpha * sb_alpha);
  p.setPen(Qt::NoPen);
  p.setBrush(thumb);
  p.drawRoundedRect(QRectF(card.right() - w - 0.5 * style.row_inset,
                           track_top + (track_h - thumb_h) * frac,
                           w,
                           thumb_h),
                    0.5 * w,
                    0.5 * w);
}

} // namespace gngui
