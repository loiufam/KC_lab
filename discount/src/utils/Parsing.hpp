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

#include <stdio.h>
#include <stdlib.h>

#include <cassert>
#include <fstream>
#include <iostream>
#include <limits>
#include <vector>

#include "src/formula/ProblemTypes.hpp"
#include "src/utils/BufferRead.hpp"

namespace discount {
namespace mpz = boost::multiprecision;
class Parsing {
 public:
  static void readListIntTerminatedByZero(BufferRead &in,
                                          std::vector<int> &list);

  static void parseNextWeightedLits(BufferRead &in,
                                    std::vector<mpz::mpf_float> &weightLit);

  static void parseRandonVars(BufferRead &in,
                              std::vector<mpz::mpf_float> &weightLit,
                              std::vector<Var> &vars);
};
}  // namespace discount
