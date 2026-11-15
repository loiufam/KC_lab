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

#include "CubeGenerator.hpp"

#include "src/agent/MessageInformation.hpp"

namespace discount {
/**
 * @brief CubeGenerator::CubeGenerator implementation.
 */
CubeGenerator::CubeGenerator(int root, std::vector<int> &workers) {
  assert(workers.size());
  m_root = root;
  m_workers = workers;
  srand(1024);
}  // constructor

/**
 * @brief CubeGenerator::~CubeGenerator implementation.
 */
CubeGenerator::~CubeGenerator() {}  // destructor

/**
 * @brief RandomCubeGenerator::createCubes implementation.
 */
void CubeGenerator::createCubes(Formula *formula,
                                std::vector<std::vector<Lit>> &cubes,
                                PriorityQueue &queue, TaskSolverSAT &task1,
                                TaskSolverSAT &task2) {
  const Cube &cBest = queue.top();

  // fill the propagator.
  m_propagator->restart();
  for (auto &l : cBest.lits) {
    bipe::Lit lb = bipe::Lit::makeLit(l.var(), l.sign());
    if (m_propagator->value(lb) > 1) m_propagator->uncheckedEnqueue(lb);
  }
  assert(m_propagator->propagate() && !m_propagator->getIsUnsat());
  assert(cBest.lits.size() == m_propagator->getTrailSize());

  // select a variable to extend the cube.
  Var v = m_branchingCubeHeuristic->next(cBest.lits, m_partialOrderHeuristic);

  // we cannot extend this cube, then go on with another one.
  if (v == var_Undef) {
    cubes.push_back(cBest.lits);
    queue.pop();
    return;
  }

  // put the new cubes in the task list but with the status PENDING.
  for (unsigned i = 0; i < cBest.lits.size(); i++)
    task1.lits[i] = task2.lits[i] = cBest.lits[i];

  bipe::Lit *trail = m_propagator->getTrail();
  int sizeTrail = m_propagator->getTrailSize(), count = 0;
  m_propagator->uncheckedEnqueue(bipe::Lit::makeLitTrue(v));

  if (m_propagator->propagate()) {
    for (unsigned i = sizeTrail; i < m_propagator->getTrailSize(); i++)
      task1.lits[i] = Lit::makeLit(trail[i].var(), trail[i].sign());
    task1.sizeLits = m_propagator->getTrailSize();
    count = 1;
  }

  m_propagator->cancelUntilPos(sizeTrail);
  m_propagator->uncheckedEnqueue(bipe::Lit::makeLitFalse(v));
  if (m_propagator->propagate()) {
    TaskSolverSAT &task = (count) ? task2 : task1;
    for (unsigned i = sizeTrail; i < m_propagator->getTrailSize(); i++)
      task.lits[i] = Lit::makeLit(trail[i].var(), trail[i].sign());
    task.sizeLits = m_propagator->getTrailSize();
  }

  // pop the element from the queue.
  queue.pop();
}  // createCubes

/**
 * @brief CubeGenerator::collectTerminatedTask implementation.
 */
void CubeGenerator::collectTerminatedTask(std::vector<TaskSolverSAT> &taskPull,
                                          std::vector<int> &taskIdxRunning,
                                          std::vector<int> &availableIdxTask,
                                          PriorityQueue &queue) {
  unsigned j = 0;
  for (unsigned i = 0; i < taskIdxRunning.size(); i++) {
    TaskSolverSAT &t = taskPull[taskIdxRunning[i]];
    int flag;
    MPI_Test(&t.recvRequest, &flag, MPI_STATUS_IGNORE);

    if (!flag)
      taskIdxRunning[j++] = taskIdxRunning[i];
    else {
      MPI_Wait(&t.sendRequest, MPI_STATUS_IGNORE);
      MPI_Wait(&t.recvRequest, MPI_STATUS_IGNORE);
      if (t.result == RESULT_SOLVER_SAT) {
        queue.push((Cube){std::vector<Lit>(t.lits, t.lits + t.sizeLits),
                          (double)t.sizeLits});
      }

      availableIdxTask.push_back(taskIdxRunning[i]);
      t.sizeLits = 0;
    }
  }

  taskIdxRunning.resize(j);
}  // collectTerminatedTask

/**
 * @brief CubeGenerator::assignTasksToWorkers implementation.
 */
void CubeGenerator::assignTasksToWorkers(std::vector<TaskSolverSAT> &taskPull,
                                         std::vector<int> &taskIdxRunning,
                                         std::vector<int> &availableIdxTask,
                                         TaskSolverSAT &task) {
  if (!task.sizeLits || !availableIdxTask.size()) return;

  // select an available worker.
  assert(availableIdxTask.size());
  int indexWorked = availableIdxTask.back();
  availableIdxTask.pop_back();

  assert(indexWorked < (int)m_workers.size());

  // send/recv the message in an asynchronous way.
  assert(indexWorked < (int)taskPull.size());
  TaskSolverSAT &tw = taskPull[indexWorked];
  taskIdxRunning.push_back(indexWorked);

  // copy the message.
  for (unsigned i = 0; i < task.sizeLits; i++) tw.lits[i] = task.lits[i];
  tw.sizeLits = task.sizeLits;
  MPI_Isend(tw.lits, tw.sizeLits, MPI_INT, tw.idWorker, 0, MPI_COMM_WORLD,
            &tw.sendRequest);
  MPI_Irecv(&tw.result, 1, MPI_INT, tw.idWorker, 0, MPI_COMM_WORLD,
            &tw.recvRequest);

  // now this task is not more pending.
  task.sizeLits = 0;
}  // assignTasksToWorkers

/**
 * @brief CubeGenerator::initPropagator implementation.
 */
void CubeGenerator::initPropagator(Formula *formula) {
  std::vector<std::vector<bipe::Lit>> clauses;
  for (auto &cl : formula->getClauses()) {
    clauses.push_back(std::vector<bipe::Lit>());
    for (auto &l : cl)
      clauses.back().push_back(bipe::Lit::makeLit(l.var(), l.sign()));
  }

  m_propagator =
      new bipe::reducer::Propagator(formula->getNbVar(), clauses, false);
}  // initPropagator

/**
 * @brief CubeGenerator::initQueue implementation.
 */
void CubeGenerator::initQueue(PriorityQueue &queue) {
  std::vector<Lit> units;

  // get the unit literals from the propagator.
  m_propagator->propagate();
  bipe::Lit *trail = m_propagator->getTrail();
  for (unsigned i = 0; i < m_propagator->getTrailSize(); i++)
    units.push_back(Lit::makeLit(trail[i].var(), trail[i].sign()));

  queue.push((Cube){units, (double)units.size()});
}  // initQueue

/**
 * @brief CubeGenerator::generate implementation.
 */
void CubeGenerator::generate(Formula *formula,
                             std::vector<std::vector<Lit>> &cubes,
                             const OptionCubeGenerator &options,
                             unsigned limitNbCubes) {
  // preapre the heuristic.
  m_nbVariable = formula->getNbVar();
  m_branchingCubeHeuristic =
      BranchingCubeHeuristic::makeBranchingCubeHeuristic(formula, options);
  m_partialOrderHeuristic = PartialOrderHeuristic::makePartialOrderHeuristic(
      formula, m_root, m_workers, options);

  std::vector<int> taskIdxRunning, availableIdxTask;

  // we associate a task with each agent to avoid allocated memory
  std::vector<TaskSolverSAT> taskPull(m_workers.size());
  for (unsigned i = 0; i < m_workers.size(); i++) {
    taskPull[i].init(formula->getNbVar(), m_workers[i]);
    availableIdxTask.push_back(i);
  }

  // we considere two pending task.
  TaskSolverSAT task1(formula->getNbVar(), 0), task2(formula->getNbVar(), 0);

  // contact the workers in order to reach them (we suppose that all the workers
  // are waiting for instructions).
  for (auto &rank : m_workers) {
    int msg = MSG_TASK_SAT;
    MPI_Send(&msg, 1, MPI_INT, rank, 0, MPI_COMM_WORLD);
  }

  // prepare the propagator.
  initPropagator(formula);

  // create the cubes.
  std::priority_queue<Cube, std::vector<Cube>, auto (*)(Cube, Cube)->bool>
  queue([](Cube c1, Cube c2) -> bool { return c1.weight > c2.weight; });
  initQueue(queue);

  double limitTime = 10.0, elapsed;
  clock_t start = clock();

  while (queue.size() < limitNbCubes || taskIdxRunning.size()) {
    // try to generate new cubes if possible.
    if (queue.size() && queue.size() < limitNbCubes && task1.sizeLits == 0)
      createCubes(formula, cubes, queue, task1, task2);

    elapsed = double(clock() - start) / CLOCKS_PER_SEC;
    if (elapsed > limitTime) {
      std::cout << "c Elapsed time: " << elapsed << " seconds." << std::endl;
      std::cout << "c Number of cubes generated: " << queue.size() << '/'
                << limitNbCubes << '\n';
      limitTime = elapsed + 10.0;
    }

    // check if some workers already finished their works (RUNNING).
    collectTerminatedTask(taskPull, taskIdxRunning, availableIdxTask, queue);

    // if some task1 or task2 are pending, then find an available worker.
    assignTasksToWorkers(taskPull, taskIdxRunning, availableIdxTask, task2);
    assignTasksToWorkers(taskPull, taskIdxRunning, availableIdxTask, task1);

    assert(task1.sizeLits || !task2.sizeLits);
    if (!queue.size() && !taskIdxRunning.size()) {
      break;  // nothing to do: UNSAT
    }
  }

  elapsed = double(clock() - start) / CLOCKS_PER_SEC;
  std::cout << "c Time needed for generated the cubed: " << elapsed << '\n';

  delete m_propagator;  // delete the propagator.

  // collect the cubes.
  while (!queue.empty()) {
    cubes.push_back(queue.top().lits);
    queue.pop();
  }

  // Notify the workers that the SAT mode has completed.
  for (auto &rank : m_workers) {
    int msg = MSG_TASK_STOP;
    MPI_Send(&msg, 0, MPI_INT, rank, 0, MPI_COMM_WORLD);
  }
}  // generate

/**
 * @brief CubeGenerator::getPartialOrderComputed implementation.
 */
void CubeGenerator::getPartialOrderComputed(
    std::vector<unsigned> &partialOrder) {
  partialOrder.clear();
  partialOrder.resize(m_nbVariable + 1, 1);
  if (m_partialOrderHeuristic) {
    for (int i = 1; i <= m_nbVariable; i++)
      partialOrder[i] = m_partialOrderHeuristic->getLevel(i);
  }
}  // getPartialOrderComputed

}  // namespace discount