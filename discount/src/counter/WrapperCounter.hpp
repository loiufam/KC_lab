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

#include "src/formula/Formula.hpp"
#include "src/option/OptionCounter.hpp"

namespace discount {
class WrapperCounter {
 public:
  /**
   * @brief Virtual destructor for the `WrapperCounter` interface.
   *
   * Ensures proper cleanup of derived classes when deleted through a base class
   * pointer.
   */
  virtual ~WrapperCounter() {}

  /**
   * @brief Factory method for creating a counter based on the provided
   * options.
   *
   * This static function constructs and returns a wrapper for the counter
   * that matches the specified configuration options.
   *
   * @param option The configuration options for creating the counter.
   * @param type The type of the counter we want (int or float).
   *
   * @return A pointer to a `WrapperCounter` representing the selected
   * counter.
   */
  static WrapperCounter* makeCounter(const OptionCounter& option,
                                     const FormulaTypeEnum& type);

  /**
   * @brief Initializes the counter using the specified formula and options.
   *
   * This function sets up the counter with a given CNF formula and
   * configuration options.
   *
   * @param formula The CNF formula to be used for initialization.
   * @param option The configuration options for the counter.
   */
  virtual void initCounter(Formula* formula, const OptionCounter& option) = 0;

  /**
   * @brief Counts the number of models for the underlying formula with applied
   * assumptions.
   *
   * This function computes the number of satisfying assignments (models) for
   * the formula after conditioning it with the provided assumption literals.
   *
   * @param[in] assums A vector of literals representing the assumptions to be
   * applied to the formula.
   *
   * @return The number of models as a string.
   */
  virtual std::string count(const std::vector<Lit>& assums) = 0;

  /**
   * @brief Counts the number of models for the underlying formula with applied
   * assumptions and accumulates the result.
   *
   * This function calculates the number of satisfying assignments (models) for
   * the formula after conditioning it with the given assumption literals.
   * Instead of returning the result directly, the function stores the computed
   * count in an internal variable, allowing the result to be retrieved later.
   *
   * @param[in] assums A vector of literals representing the assumptions to be
   * applied to the formula.
   */
  virtual void countAndAccumulate(const std::vector<Lit>& assums) = 0;

  /**
   * @brief Retrieves the stored count of models.
   *
   * This function returns the accumulated count of models computed during
   * previous operations. The result is typically stored as a string.
   *
   * @return A string representing the stored count of models.
   */
  virtual std::string getStoreCount() = 0;

  /**
   * @brief Resets the stored count of models.
   *
   * This function clears the accumulated count of models, resetting the
   * internal storage to 0.
   */
  virtual void resetStoreCount() = 0;
};

}  // namespace discount