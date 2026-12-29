# Prisoner’s Dilemma (Dylemat Więźnia): Documentation

Repository: [SimpleProgrammr/dylemat_wieznia](https://github.com/SimpleProgrammr/dylemat_wieznia) · as of 29 December 2026 (commit `728d690`)

## 1. Overview

An operating systems course project written in C++20. The program evolves strategies for the iterated prisoner’s dilemma. Each strategy is a small neural network. In every generation the networks play a round-robin tournament (including against themselves), and the network with the highest total score becomes the parent of the next generation.

The educational goal is to use IPC mechanisms: processes, a message queue, shared memory, named semaphores, FIFO pipes and signals.

**Game rules.** In every round, two players independently choose to cooperate (C) or defect (D). Default payouts:

| Player 1 \ Player 2 | C | D |
|---|---|---|
| **C** | 3, 3 | 0, 5 |
| **D** | 5, 0 | 1, 1 |

## 2. Requirements and building

- Linux (the program uses POSIX queues, `/proc`, `/dev/shm` and `prctl`).
- A C++20 compiler.
- CMake 4.2 or newer, if you build with `CMakeLists.txt`.

Building with CMake:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Building without CMake (tested with g++ 13.3 on Ubuntu 24.04):

```bash
g++ -std=c++20 -O2 GameMaster.cpp misc/NewDataTypes.cpp \
    opensource-lib/cpp-properties/*.cpp -o dylemat_wieznia
```

The `release_run.sh` script has a hard-coded path to the CMake bundled with CLion (JetBrains Toolbox), so it needs changes on another machine. It also runs `shift`, which **discards the first argument**. To pass `-i file`, call `./release_run.sh x -i file`.

## 3. Running

```bash
./dylemat_wieznia                        # start from a random network
./dylemat_wieznia -i saved_network.nn    # start from a saved network
```

The `./config/...` paths are relative to the **current directory**. CMake copies `config/` to the build directory only at configure time, so after editing these files, run `cmake` again or start the program from the repository root.

While running, the screen is cleared and shows a leaderboard (up to 30 networks), progress, generation number, elapsed time, games per second and ETA. `Ctrl+C` stops the program without saving the winner.

## 4. Configuration

### 4.1. `config/run.properties`

The format is `key=value`; comments start with `#`. A missing file terminates the program. A malformed line throws an exception, while an unknown key only produces a warning.

| Key | In file | In code | Meaning |
|---|---|---|---|
| `prisoners-per-generation` | 100 | 100 | Number of networks per generation |
| `generations-limit` | 5 | 20 | Number of generations |
| `max-parallel-games` | 6 | 50 | Number of parallel games (judges) |
| `rounds-min` | 90 | 100 | Lower bound of the random round count |
| `rounds-limit` | 110 | 200 | Upper bound of the random round count |
| `round-timeout` | 100 | 100 | **Not used** by the program |
| `input-nodes` | 10 | 5 | Memory length (number of network inputs) |
| `hidden-nodes` | 5 | 3 | Number of hidden neurons |
| `min-weight`, `max-weight` | -1.0, 1.0 | -5.0, 5.0 | Weight range of the first network |
| `min-w-offset`, `max-w-offset` | -1.0, 1.0 | -1, 1 | Mutation range applied to each weight |
| `zero-offset` | 1.0 | 1 | Number added to the input; read as an integer |

The “In code” column lists the values used when a key is absent from the file. The number of rounds is drawn **once per run** and is shared by all generations.

### 4.2. `config/payout_table.txt`

Three lines of numbers separated by a semicolon:

```text
3;3    <- C vs C
5;0    <- defector; cooperator
1;1    <- D vs D
```

The file must not contain comments (the arrows above are for explanation only). Lines shorter than 3 characters are skipped. With fewer than three valid lines, the default table is used. More than three lines containing `;` cause an out-of-bounds write.

**Warning:** when the file is missing, the program prints that it will use the default table, but it actually sends itself `SIGQUIT` and terminates (exit code 131).

### 4.3. Network files (`.nn`)

After the last generation, the winner is saved in the current directory to a file named after the date, e.g. `Tue-Dec-29-16:14:29-2026.nn`. The first line is `inputs/hidden` (e.g. `10/5`). It is followed by the input→hidden weight matrix (one row per input) and then the hidden→output weights. Values are written with the default precision (6 significant digits).

When loading (`-i`), the dimensions must match the configuration. **If they do not, the program silently generates a new random network.** If the file cannot be opened or is incomplete, the program prints an error, waits 10 s and also generates a random network.

## 5. Architecture

```text
GameMaster (main process)
 ├─ main thread: sends jobs to the /judges-line queue
 └─ dispatcher thread: fork()s judges, collects exit codes
      └─ Judge (one process per game)
           ├─ Prisoner 1 (fork)
           └─ Prisoner 2 (fork)
```

Child processes are created with `fork()` alone, without `exec()`, so they inherit the network collection from the parent’s memory. With N networks, a generation consists of N(N+1)/2 games and three processes per game. For N = 100, that is 5050 games and 15,150 processes.

### 5.1. Communication

| Resource | Name | Purpose |
|---|---|---|
| Message queue | `/judges-line` | Job for a judge: `NN1_id`, `NN2_id`, round count, `zero_offset` |
| Shared memory | `/scoreboard` | N×N score table of type `long`; `-1` means no result |
| Semaphore | `/scoreboard-sem` | Protects the score table |
| Semaphore | `process-count-limiter` | Limits the number of parallel judges |
| Semaphore | `<id>_game` | Game-in-progress flag |
| Semaphores | `<id>_p1_round`, `<id>_p2_round` | Start of a round for a player |
| Semaphore | `<id>_response_ready` | Player ready / response ready |
| Semaphores | `<id>_p1_response_flag`, `<id>_p2_response_flag` | The move itself: 1 is C, 0 is D |
| FIFO | `/dev/shm/<id>_p1_pipe`, `..._p2_pipe` | Judge → player: last payout |

`<id>` is a random 8-character string. The queue capacity is the smaller of `max-parallel-games + 1` and `/proc/sys/fs/mqueue/msg_max`.

### 5.2. Course of a game

1. The judge takes a job from the queue, creates the semaphores and FIFOs, and starts two players.
2. It waits until both report that they are ready (10 s limit per wait).
3. In each round it sends each player their payout from the previous round plus `zero_offset`, and raises the start semaphore.
4. The player computes a response, sets the flag semaphore to 0 or 1 and signals that it is ready.
5. The judge waits for the responses (1 s each by default), reads the flags and awards points.
6. After the last round it writes the totals to shared memory, closes the pipes and ends the players.

## 6. Neural network and evolution

**Inputs** are the player’s last `input-nodes` payouts (after adding `zero_offset`), newest first. At the start of a game the remaining positions are zeros. The player does not receive the opponent’s move directly; that information is contained in the payout.

**Computation:** the hidden layer is a weighted sum of the inputs, and the output is a weighted sum of the hidden layer. The player cooperates when `tanh(output) > 0`, that is, when `output > 0`. There is no bias and no activation function in the hidden layer, so the network is effectively a **linear model**.

**Evolution:**

1. The first network is random or loaded from a file.
2. A generation consists of the current champion (ID 0) and N−1 copies of it, with a random number from the mutation range added to every weight.
3. A network’s score is the sum of its row in the score table. A game against itself counts once (the first player’s points).
4. The highest total wins; ties go to the lower ID. There is no crossover, and weights are not clamped to any range.

## 7. Errors and cleanup

- After the tournament, games without a result are rerun once, one at a time. Another failure terminates the program.
- A failed `fork()` of a judge is retried; after a series of errors the program terminates.
- The main process handles `SIGINT`, `SIGTERM`, `SIGHUP` and `SIGFPE`: it releases IPC resources and forwards the signal to the process group.
- Players receive `SIGTERM` when their judge dies (`PR_SET_PDEATHSIG`).
- The `Intercoms` class keeps track of created resources and removes them in its destructor. Child processes call `doom()` so that they do not remove the parent’s resources.

After a hard kill (`SIGKILL`, a crash), resources may remain in the system. When no instance is running, check `/dev/shm` and `/dev/mqueue` and remove any leftovers (`sem.scoreboard-sem`, `scoreboard`, `judges-line`, `sem.process-count-limiter`, `*_pipe` files).

## 8. Code structure

| File | Contents |
|---|---|
| `GameMaster.cpp` | `main`, configuration loading, IPC setup, dispatcher, selection, saving |
| `subproc/Judge.h` | `judge::run`, `launch_prisoner`: game flow and scoring |
| `subproc/Prisoner.h` | `prisoner::run`: move computation; `STOP` flag |
| `subproc/Logger.h` | `logger::log`, `logger::log_scores`, `split` |
| `misc/Intercoms.h` | Handling of semaphores, shared memory, queues and FIFOs |
| `misc/NewDataTypes.h/.cpp` | `Weights`, `NeuralNetwork`, `Msg2Judge`, `PrisonerBundle` |
| `misc/Array2D.h` | Two-dimensional array template |
| `misc/Generators.h` | Random numbers and strings (`std::mt19937`) |
| `opensource-lib/cpp-properties/` | [cpp-properties](https://github.com/fredyw/cpp-properties) library (MIT license) |
| `Idea.md` | Original project assumptions (in Polish) |

## 9. Known limitations and differences from the original design

- The result of waiting for a player’s move is not checked. After a timeout, the judge uses the previous flag value.
- Fixed resource names make it unsafe to run two instances at once.
- From the second generation on, games per second and ETA are wrong: time is measured from program start, while the game counter starts from the beginning of the generation.
- Colons in the `.nn` file name may cause problems on some file systems.
- The repository has no automated tests and no license file.
