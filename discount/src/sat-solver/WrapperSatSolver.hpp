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

#include <iostream>
#include <vector>

#include "src/formula/ProblemTypes.hpp"

#pragma once

namespace discount {

/**
 * @brief Give the list of the available SAT solvers.
 */
enum SatSolver { CADICAL };

/**
 * @brief Give the list of possible outcome for the solver.
 */
enum SatSolverResult { RESULT_SOLVER_SAT, RESULT_SOLVER_UNS };

/**
 * @brief This class is used to manage the solvers' options.
 */
class OptionWrapperSatSolver {
 public:
  SatSolver satSolver;
};

/**
 * @brief This class provides an interface for interacting with SAT solvers.
 *
 */
class WrapperSatSolver {
 public:
  /**
   * @brief Virtual destructor for the WrapperSatSolver class.
   *
   * Ensures proper cleanup of resources in derived classes.
   */
  virtual ~WrapperSatSolver() {}

  /**
   * @brief Returns the human-readable name of a given SatSolver enum value.
   *
   * This function takes a SatSolver enum type and returns the corresponding
   * solver name in a format that is easy for humans to understand.
   *
   * @param m The SatSolver enum value.
   * @return The human-readable name of the solver associated with the enum
   * value.
   */
  static std::string getWrapperSolver(const SatSolver &m) {
    if (m == CADICAL) return "cadical";

    throw std::invalid_argument("Received an unknown solver.");
  }  // getWrapperSolver

  /**
   * @brief Maps the name of a SAT solver to its corresponding enum value.
   *
   * This function takes the name of a SAT solver and returns the associated
   * enumeration value used internally.
   *
   * @param m The name of the SAT solver.
   * @return The corresponding enum value for the solver name.
   */
  static SatSolver getWrapperSolver(const std::string &m) {
    if (m == "cadical") return CADICAL;

    throw std::invalid_argument("Received an unknown solver.");
  }  // getWrapperSolver

  /**
   * @brief Factory method for creating a SAT solver instance.
   *
   * This function constructs and returns a SAT solver based on the provided
   * options.
   *
   * @param options The configuration options for the solver.
   * @param out The output stream where the solver will write its logs.
   * @return A wrapper object representing the created SAT solver.
   */
  static WrapperSatSolver *makeWrapperSatSolver(
      const OptionWrapperSatSolver &options, std::ostream &out);

  /**
   * @brief Initializes the CNF formula in the SAT solver.
   *
   * This function sets up the solver with the provided number of Boolean
   * variables and the set of clauses representing the CNF (Conjunctive Normal
   * Form) formula.
   *
   * @param nbVar The number of Boolean variables.
   * @param clauses The set of clauses that define the CNF formula.
   */
  virtual void setCnf(unsigned nbVar,
                      const std::vector<std::vector<Lit>> &clauses) = 0;

  /**
   * @brief Invokes the SAT solver with a given list of assumptions.
   *
   * This function passes a list of literals to the SAT solver, assuming them to
   * be true, and determines if the problem is satisfiable under these
   * conditions.
   *
   * @param assums The list of literals assumed to be true.
   * @return True if the problem is satisfiable, false otherwise.
   */
  virtual bool solve(const std::vector<Lit> &assums) = 0;
};

}  // namespace discount