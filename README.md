# TaskQueue Server-Worker (CN Lab)

A simple **TCP task queue** system where a central server loads arithmetic tasks from a file and multiple worker clients connect to fetch, compute, and submit results.

## What it does

- **Server (`server`)**
  - Loads tasks from `tasks.txt`
  - Accepts multiple TCP worker connections on port `8080`
  - Assigns one unassigned task per worker on request
  - Receives results and removes completed tasks from the queue
  - If a worker disconnects mid-task, the task is made available again

- **Worker (`worker`)**
  - Connects to the server
  - Requests a task, computes it, and sends back the result

## Build

```sh
make
```

This produces:
- `server`
- `worker`

## Run

### Start the server

```sh
./server tasks.txt
```

(or)

```sh
make run-server
```

### Start a worker

```sh
./worker 127.0.0.1
```

(or)

```sh
make run-worker
```

Run multiple workers in different terminals to simulate multiple clients.

## Task file format (`tasks.txt`)

Each line should contain a simple arithmetic expression:

```txt
20 + 67
32 * 34
78 / 12
```

Supported operators:
- `+`, `-`, `*`, `/`

## Simple protocol (worker <-> server)

- Worker requests a task:
  - `GET_TASK`
- Server replies:
  - `Task: <expression>`
  - or `No tasks available`
  - or `Error: ...`
- Worker submits the computed result:
  - `RESULT <number>`
- Worker exits:
  - `exit`

## Notes

- **Default port:** `8080` (defined in both `server.c` and `worker.c`).
- This code uses POSIX APIs (e.g., `unistd.h`, shared memory calls). On Windows, build/run using **WSL / Linux environment**.
