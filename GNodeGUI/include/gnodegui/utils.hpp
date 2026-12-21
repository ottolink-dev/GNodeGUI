/* Copyright (c) 2024 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */

/**
 * @file utils.hpp
 * @author Otto Link (otto.link.bv@gmail.com)
 * @brief
 * @copyright Copyright (c) 2024 Otto Link. Distributed under the terms of the
 * GNU General Public License. See the file LICENSE for the full license.
 */
#pragma once
#include <string>
#include <vector>

#include <QGraphicsItem>
#include <QRectF>

#include "nlohmann/json.hpp"

#include "gnodegui/logger.hpp"

namespace gngui
{

void   clean_delete_graphics_item(QGraphicsItem *item);
QRectF compute_bounding_rect(const std::vector<QGraphicsItem *> &items);

std::vector<std::string> split_string(const std::string &string, char delimiter);

template <typename T>
inline void json_safe_get(const nlohmann::json &j, const std::string &key, T &value)
{
  if (!j.is_object() || !j.contains(key))
  {
    Logger::log()->error("Required json key \"{}\" not found.", key);
    return;
  }

  const auto &entry = j.at(key);
  if (entry.is_null())
  {
    Logger::log()->error("Json key \"{}\" is null.", key);
    return;
  }

  try
  {
    value = entry.get<T>();
  }
  catch (const nlohmann::json::exception &e)
  {
    Logger::log()->error("Json key \"{}\" has invalid type: {}", key, e.what());
  }
}

} // namespace gngui
