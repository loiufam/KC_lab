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

#include <mpi.h>

#include <cassert>
#include <queue>

#include "3rdParty/d4/3rdParty/bipe/src/reducer/Propagator.hpp"
#include "branchingHeuristic/BranchingCubeHeuristic.hpp"
#include "src/cube-generator/partialOrderHeuristic/PartialOrderHeuristic.hpp"
#include "src/formula/Formula.hpp"
#include "src/formula/ProblemTypes.hpp"
#include "src/option/OptionCubeGenerator.hpp"
#include "src/sat-solver/WrapperSatSolver.hpp"
#include "src/task/Task.hpp"

namespace discount {

struct Cube {
  std::vector<Lit> lits;
  double weight;
};

using PriorityQueue =
    std::priority_queue<Cube, std::vector<Cube>, auto (*)(Cube, Cube)->bool>;

class CubeGenerator {
 private:
  int m_root;
  int m_nbVariable;
  std::vector<int> m_workers;
  bipe::reducer::Propagator *m_propagator;
  BranchingCubeHeuristic *m_branchingCubeHeuristic;
  PartialOrderHeuristic *m_partialOrderHeuristic;

  /**
   * @brief Initializes the propagator with a given CNF formula.
   *
   * @param formula The CNF formula to be used by the propagator.
   */
  void initPropagator(Formula *formula);

  /**
   * @brief Initializes the queue with a single cube derived from the set of
   * unit literals computed by the propagator.
   *
   * @param queue The queue to be initialized.
   */
  void initQueue(PriorityQueue &queue);

  /**
   * @brief Generates two additional cubes based on the next cube in the queue.
   *
   * This function processes the next cube in the queue to generate two new
   * cubes (tasks). If the next cube cannot be extended, the function uses the
   * provided list of already generated cubes as a fallback.
   *
   * @param formula The formula being evaluated.
   * @param cubes The set of already generated cubes, used as a fallback if the
   * next cube cannot be extended.
   * @param queue The queue of cubes to be processed.
   * @param t1 The first generated cube (task) from the current cube.
   * @param t2 The second generated cube (task) from the current cube.
   */
  void createCubes(Formula *formula, std::vector<std::vector<Lit>> &cubes,
                   PriorityQueue &queue, TaskSolverSAT &t1, TaskSolverSAT &t2);

  /**
   * @brief Checks the set of running tasks and collects the outcomes of
   * completed tasks.
   *
   * This function inspects the running tasks, gathers results from tasks that
   * have completed, and, if a task outcome is SAT (satisfiable), adds the
   * corresponding cube to the `queue`.
   *
   * @param[in] taskPull The collection of all possible tasks.
   * @param[out] taskIndexRunning Contains indices of currently running tasks,
   * mapping elements to `taskPull`.
   * @param[out] availableIndexWorkers The indices of tasks that are newly
   * available, indicating which workers have completed their tasks.
   * @param[out] queue The storage for cubes identified as satisfiable.
   */
  void collectTerminatedTask(std::vector<TaskSolverSAT> &taskPull,
                             std::vector<int> &taskIndexRunning,
                             std::vector<int> &availableIndexWorkers,
                             PriorityQueue &queue);

  /**
   * @brief Try to assign a given task to an available worker.
   *
   * @param[in] taskPull The collection of all possible tasks.
   * @param[out] taskIndexRunning Contains indices of currently running tasks,
   * mapping elements to `taskPull`.
   * @param[out] availableIndexWorkers The indices of tasks that are available,
   * indicating which workers can receive a new cube to be solved.
   * @param[in] task is a task that has to be realized
   */
  void assignTasksToWorkers(std::vector<TaskSolverSAT> &taskPull,
                            std::vector<int> &taskIndexRunning,
                            std::vector<int> &availableIndexWorkers,
                            TaskSolverSAT &task);

 public:
  /**
   * @brief Initializes a CubeGenerator with the specified root process and
   * worker processes.
   *
   * This constructor sets up the cube generator by defining the root process ID
   * and the list of worker processes that will participate in cube generation.
   *
   * @param[in] root The rank of the root process responsible for coordination.
   * @param[in] workers A vector containing the ranks of worker processes
   * involved in cube generation.
   */
  CubeGenerator(int root, std::vector<int> &workers);

  /**
   * @brief Destructor for the CubeGenerator class.
   *
   * Ensures proper cleanup of class resources when deleting a CubeGenerator
   * object.
   */
  ~CubeGenerator();

  /**
   * @brief This function generates a set of cubes to split the search space
   * into smaller sub-problems based on a given formula. The cubes are
   * generated using a specified cube generator with given options.
   *
   * @param formula The formula representing the search space.
   * @param cubes The list of generated cubes, each of which represents a
   * smaller sub-problem.
   * @param generator The cube generator used for generating the cubes.
   * @param options The options used by the cube generator.
   * @param limitNbCubes The maximum number of cubes that can be generated.
   */
  void generate(Formula *formula, std::vector<std::vector<Lit>> &cubes,
                const OptionCubeGenerator &options, unsigned limitNbCubes);

  /**
   * @brief Retrieves the computed partial order.
   *
   * This function populates the provided vector with the computed partial
   * order, which represents the structured arrangement of elements based on the
   * tree decomposition or other heuristics used.
   *
   * @param[out] partialOrder A reference to a vector where the computed partial
   * order will be stored.
   */
  void getPartialOrderComputed(std::vector<unsigned> &partialOrder);
};
}  // namespace discount