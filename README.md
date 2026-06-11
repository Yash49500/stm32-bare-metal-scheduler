# STM32 Bare-Metal Task Scheduler

A preemptive task scheduler implemented from scratch on STM32F411CEU6 BlackPill.
No FreeRTOS. No HAL for core drivers. Pure bare-metal C with inline assembly.

## What It Does
- 3 concurrent tasks running on a single Cortex-M4 core
- SysTick-driven context switch every 1ms
- Manual stack frame construction per task
- Round-robin scheduling with priority support

## How It Works
Each task has a Task Control Block (TCB) containing its own stack, stack pointer,
priority, and state. SysTick fires every 1ms, saves R4-R11 of the current task,
switches PSP to the next task's stack, restores R4-R11, and returns.
Hardware automatically saves/restores R0-R3, R12, LR, PC, xPSR.

## Hardware
- STM32F411CEU6 BlackPill (100MHz Cortex-M4)
- ST-Link V2 for programming

## Tasks
- task_led: Blinks onboard LED every 500ms
- task_counter: Increments counter every 100ms
- task_idle: Idle task, runs when no other task is ready

## Key Concepts Demonstrated
- Bare-metal register access (no HAL)
- Cortex-M4 exception frame layout
- PSP/MSP stack separation
- Inline assembly for context switch
- Task Control Block design
