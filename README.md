# Operating Systems Coursework — MP0–MP4 (xv6)

Overview
--------
This repository is a consolidated record of undergraduate Operating Systems coursework built around the xv6 teaching operating system. It contains machine problems (MP0–MP4), each packaged with source code, tests, graders, and documentation used during development and evaluation. The collection documents implemented kernel changes, user programs, test harnesses, and grading utilities intended to demonstrate practical systems concepts such as memory management, scheduling, and basic filesystem interactions.

Repository structure (top-level)
--------------------------------
- `mp0/` — introductory setup and onboarding exercises for xv6.
- `mp1/` — small kernel and user-space exercises with grader helpers.
- `mp2/` — extensive kernel work, including memory allocators, slab caches, tests, and automated graders.
- `mp3/` — scheduling and process-management assignments with multiple grading scripts.
- `mp4/` — advanced kernel exercises and optional feature implementations.

Per-MP summaries
----------------

MP0 — Environment and fundamentals
- Goal: establish a working xv6 toolchain and development workflow.
- Core OS concepts practiced:
  - Boot and build pipeline (Makefile, linking, kernel image layout)
  - Basic kernel/user boundary (how user programs are built and loaded)
  - Using the emulator/tooling to run and inspect kernel output

MP1 — Kernel/User interfaces and basic process mechanics
- Goal: implement small kernel features and user utilities to validate understanding of core interfaces.
- Core OS concepts practiced:
  - System calls and user/kernel transitions
  - Process creation and lifecycle (fork, exec, wait, exit)
  - File descriptors and simple I/O semantics
  - Basic synchronization of kernel data structures where applicable

MP2 — Memory allocation, slab caches, and filesystem testing (primary)
- Goal: extend the xv6 kernel to implement and validate memory allocation subsystems and exercise filesystem interactions.
- Core OS concepts practiced:
  - Physical page allocation and the kernel allocator (kalloc/kfree)
  - Slab/cache design: object caching, fragmentation avoidance, per-size caches
  - Memory safety and correctness under concurrent allocations
  - Interaction between allocator and other subsystems (VM, file system buffers)
  - Basic filesystem tools (`mkfs`), inode layout, and consistency checks exercised via user tests
  - Writing and running automated tests and graders to verify correctness under varied workloads

MP3 — Scheduling algorithms and process-management evaluation
- Goal: implement, compare, and evaluate different CPU-scheduling policies.
- Core OS concepts practiced:
  - Preemptive scheduling and context switching
  - Design and implementation of schedulers (round-robin variants, priority, EDF/DM, HRRN)
  - Measuring scheduler metrics (throughput, latency, deadline miss rate)
  - Trade-offs between fairness, responsiveness, and real-time guarantees

MP4 — Advanced kernel features and concurrency primitives
- Goal: implement larger kernel facilities and optional features that extend earlier MPs.
- Core OS concepts practiced:
  - Advanced synchronization (spinlocks, sleep locks, lock hierarchies)
  - Concurrency correctness and deadlock avoidance
  - I/O and device interaction patterns, and optimizations
  - Performance-oriented kernel changes and reasoning about complexity
