# Round-Robin Racing Game

A multithreaded race simulation written in **C (C11)** using **POSIX Threads (`pthreads`)**, **Mutexes (`pthread_mutex_t`)**, and **Condition Variables (`pthread_cond_t`)** to demonstrate Round-Robin scheduling without busy waiting.

## Required Environment
- **GCC** or **Clang** with POSIX threads support (`-pthread`).
- **OS:** Linux, WSL (Ubuntu on Windows), or macOS.
- *(Optional)* `make` utility.

## Time Quantum Definition
The **Time Quantum** is measured in **simulation steps per turn**.
When the Round-Robin scheduler grants a car its turn, the car thread executes up to `Q` movement steps (scaled by its base speed, current weather, and active boost). After completing `Q` steps or immediately upon crossing the finish line or hitting an obstacle the car yields control back to the scheduler.

## How to Compile & Run

```bash
make          # Compiles both bin/race and bin/test_suite
make run      # Runs the interactive racing game
make test     # Runs the automated suite for all 6 required test cases
make clean    # Removes compiled binaries
```