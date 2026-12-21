/* Copyright (c) 2025 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#include <climits>

#include <QApplication>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QInputDialog>
#include <QPainter>

#include "gnodegui/graphics_comment.hpp"
#include "gnodegui/logger.hpp"
#include "gnodegui/style.hpp"

namespace gngui
{

GraphicsComment::GraphicsComment(QGraphicsItem *parent) : QGraphicsRectItem(parent)
{
  this->setFlag(QGraphicsItem::ItemIsSelectable, true);
  this->setFlag(QGraphicsItem::ItemIsMovable, true);
  this->setAcceptHoverEvents(true);
  this->setZValue(-2);

  this->set_comment_text("Comment.");
}

void GraphicsComment::json_from(const nlohmann::json &json)
{
  if (json.contains("position") && json["position"].is_array() &&
      json["position"].size() == 2 && json["position"][0].is_number() &&
      json["position"][1].is_number())
  {
    const float x = json["position"][0].get<float>();
    const float y = json["position"][1].get<float>();
    this->setPos(x, y);
  }

  if (json.contains("comment_text") && json["comment_text"].is_string())
    this->set_comment_text(json["comment_text"].get<std::string>());
}

nlohmann::json GraphicsComment::json_to() const
{
  nlohmann::json json;

  json["comment_text"] = this->comment_text;
  json["position"] = {this->pos().x(), this->pos().y()};

  return json;
}

void GraphicsComment::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
  // use the window that displays the scene as parent
  QWidget *parent = nullptr;

  if (this->scene() && !this->scene()->views().isEmpty())
    parent = this->scene()->views().first()->window();

  // dialog
  bool    ok = false;
  QString new_comment = QInputDialog::getMultiLineText(
      parent,
      "Edit Comment",
      "Enter new comment:",
      QString::fromStdString(this->comment_text),
      &ok);

  if (ok)
    this->set_comment_text(new_comment.toStdString());

  QGraphicsRectItem::mouseDoubleClickEvent(event);
}

void GraphicsComment::paint(QPainter                       *painter,
                            const QStyleOptionGraphicsItem *option,
                            QWidget                        *widget)
{
  Q_UNUSED(option);
  Q_UNUSED(widget);

  painter->save();

  // background
  QColor fill_color = GN_STYLE->comment.color_bg;
  fill_color.setAlphaF(GN_STYLE->comment.background_fill_alpha);
  painter->setBrush(fill_color);
  painter->setPen(Qt::NoPen);

  painter->drawRoundedRect(this->rect(),
                           GN_STYLE->comment.rounding_radius,
                           GN_STYLE->comment.rounding_radius);

  // comment text
  painter->setPen(QPen(GN_STYLE->comment.color_text));

  QRectF text_rect = this->rect();
  text_rect.adjust(2.f * GN_STYLE->comment.rounding_radius,
                   2.f * GN_STYLE->comment.rounding_radius,
                   -2.f * GN_STYLE->comment.rounding_radius,
                   -2.f * GN_STYLE->comment.rounding_radius);

  painter->drawText(text_rect,
                    Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                    this->comment_text.c_str());

  painter->restore();
}

void GraphicsComment::set_comment_text(const std::string &new_comment_text)
{
  this->comment_text = new_comment_text;

  // match the horizontal padding applied in paint() so wrapped lines do not clip
  const float padding = 2.f * GN_STYLE->comment.rounding_radius;
  const int   text_width = std::max(1, static_cast<int>(GN_STYLE->comment.width -
                                                        2.f * padding));

  QFontMetrics fm(QApplication::font());
  QRect        bounding_rect = fm.boundingRect(
      QRect(0, 0, text_width, INT_MAX),
      Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
      QString::fromStdString(new_comment_text));

  const float height = static_cast<float>(bounding_rect.height()) + 2.f * padding;

  this->setRect(0.f, 0.f, GN_STYLE->comment.width, height);

  this->update();
}

} // namespace gngui
