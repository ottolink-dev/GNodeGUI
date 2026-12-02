/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */

/**
 * @file fade.hpp
 * @brief One animated number owned by a graphics item.
 * @copyright Copyright (c) 2026 Otto Link. Distributed under the terms of the
 * GNU General Public License. See the file LICENSE for the full license.
 */
#pragma once
#include <functional>

#include <QColor>
#include <QEasingCurve>
#include <QVariantAnimation>

namespace gngui
{

/**
 * @brief One animated number owned by a graphics item: how hovered a node is,
 * how selected, how far it has faded in.
 *
 * Graphics items are not QObjects, so the animation lives here and reports
 * each step through a callback (usually the item's update()). Retargeting
 * starts from the value currently shown, so a transition interrupted half way
 * never jumps. With motion switched off (see set_enabled), to() lands on its
 * end value at once and callers need no second code path.
 */
class Fade
{
public:
  explicit Fade(std::function<void()> on_tick, qreal initial = 0.);

  Fade(const Fade &) = delete;
  Fade &operator=(const Fade &) = delete;

  qreal value() const;
  qreal target() const;
  bool  is_running() const;

  /** @brief Jump to a value, no transition. */
  void set(qreal new_value);

  /** @brief Travel to a value from wherever the number stands now. */
  void to(qreal              new_target,
          int                duration_ms,
          QEasingCurve::Type curve = QEasingCurve::OutCubic);

  /**
   * @brief The host's switch for motion in the graph: off, every Fade lands
   * at once and the view zooms without gliding. On by default.
   */
  static void set_enabled(bool new_state);
  static bool is_enabled();

private:
  void tick();

  std::function<void()> on_tick;
  QVariantAnimation     animation;
  qreal                 current = 0.;
  qreal                 goal = 0.;
};

/** @brief Blend two colors channel by channel, alpha included, t in [0, 1]. */
QColor blend(const QColor &a, const QColor &b, qreal t);

} // namespace gngui
