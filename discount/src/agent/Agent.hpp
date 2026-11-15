/*
 * discount
 * Copyright (C) 2024  Univ. Artois & CNRS
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301 USA
 */

#pragma once

#include "src/formula/WeightedCNF.hpp"
#include "src/option/Option.hpp"

namespace discount {

class Agent {
 protected:
  int m_id;  // the MPI rank of the agent.

 public:
  /**
   * @brief Virtual destructor for the Agent class.
   *
   * Ensures proper cleanup of resources in derived classes.
   */
  virtual ~Agent() {}

  /**
   * @brief Executes the main routine of the agent process.
   *
   * This function contains the core logic for running the agnet process.
   *
   * @param option is the list of options.
   */
  virtual void run(const Option &option) = 0;

  /**
   * @brief Broadcasts an integer message to all destinations except the source.
   *
   * This function sends a specified integer message (`msg`) to all participants
   * in the world except the one identified as the source (`src`).
   *
   * @param[in] msg The integer message to be broadcasted.
   * @param[in] src The rank or identifier of the source that should not receive
   * the message.
   * @param[in] worldSize The total number of participants in the communication
   * world.
   */
  void simpleBroadcastInt(int msg, int src, int worldSize);
};
}  // namespace discount