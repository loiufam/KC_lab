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

#include "WrapperCounter.hpp"

#include "WrapperCounterD4.hpp"

#include "WrapperCounterSharpSatTD.hpp"

namespace discount {
/**
 * @brief WrapperCounter::makeCounter implementation.
 */
WrapperCounter* WrapperCounter::makeCounter(const OptionCounter& option,
                                            const FormulaTypeEnum& type) {
  switch (option.getCounterMethod()) {
    case OptionCounter::CounterMethod::COUNTER_D4:
      switch (type) {
        case MP_INT:
          return new WrapperCounterD4<mpz::mpz_int>();
        case MP_FLOAT:
          return new WrapperCounterD4<mpz::mpf_float>();
        default:
          throw std::runtime_error("Formula type unsupported");
      }
    case OptionCounter::CounterMethod::COUNTER_SHARPSATTD:
      switch (type) {
        case MP_INT:
          return new WrapperCounteSharpSatTD<sstd::Smpz>();
        case MP_FLOAT:
          return new WrapperCounteSharpSatTD<sstd::Smpr>();
        default:
          throw std::runtime_error("Formula type unsupported");
      }
    default:
      throw std::runtime_error("Is not an available counter.");
  }

  return NULL;
}  // makeCounter

}  // namespace discount