/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#include <algorithm>
#include <utility>

#include "gnodegui/fade.hpp"

namespace gngui
{

namespace
{
bool motion_enabled = true;
} // namespace

Fade::Fade(std::function<void()> on_tick, qreal initial)
    : on_tick(std::move(on_tick)), current(initial), goal(initial)
{
  QObject::connect(&this->animation,
                   &QVariantAnimation::valueChanged,
                   &this->animation,
                   [this](const QVariant &v)
                   {
                     this->current = v.toReal();
                     this->tick();
                   });
}

bool Fade::is_enabled() { return motion_enabled; }

bool Fade::is_running() const
{
  return this->animation.state() == QAbstractAnimation::Running;
}

void Fade::set(qreal new_value)
{
  this->animation.stop();
  this->current = new_value;
  this->goal = new_value;
  this->tick();
}

void Fade::set_enabled(bool new_state) { motion_enabled = new_state; }

qreal Fade::target() const { return this->goal; }

void Fade::tick()
{
  if (this->on_tick)
    this->on_tick();
}

void Fade::to(qreal new_target, int duration_ms, QEasingCurve::Type curve)
{
  if (new_target == this->goal && (this->is_running() || this->current == new_target))
    return;

  this->goal = new_target;
  this->animation.stop();

  if (!Fade::is_enabled() || duration_ms <= 0 || this->current == new_target)
  {
    this->current = new_target;
    this->tick();
    return;
  }

  this->animation.setStartValue(this->current);
  this->animation.setEndValue(new_target);
  this->animation.setDuration(duration_ms);
  this->animation.setEasingCurve(curve);
  this->animation.start();
}

qreal Fade::value() const { return this->current; }

QColor blend(const QColor &a, const QColor &b, qreal t)
{
  t = std::clamp(t, qreal(0), qreal(1));
  return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                          a.greenF() + (b.greenF() - a.greenF()) * t,
                          a.blueF() + (b.blueF() - a.blueF()) * t,
                          a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

} // namespace gngui
