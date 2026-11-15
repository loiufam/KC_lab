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

#include "Agent.hpp"

#include <mpi.h>

namespace discount {
/**
 * @brief Agent::simpleBroadcastInt implementation.
 */
void Agent::simpleBroadcastInt(int msg, int src, int worldSize) {
  for (int i = 0; i < worldSize; i++) {
    if (i == src) continue;
    MPI_Send(&msg, 1, MPI_INT, i, 0, MPI_COMM_WORLD);
  }
}  // simpleBroadcastInt

}  // namespace discount
