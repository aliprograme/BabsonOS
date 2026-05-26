# Grep Implementation Design

## Overview
Implement a simple `grep` utility to search for patterns within text files.

## Requirements
- Usage: `grep <pattern> <filename>`
- Functionality: Read file line by line, print lines that contain the pattern.
- Minimal dependencies: `stdio.h`, `syscall.h`, `vfs.h`.

## Implementation Strategy
1.  **File Reading:** Open the file using `sys_open`. Read the file content into a buffer or line-by-line using `sys_read`.
2.  **Search:** Implement a basic string search using standard C library functions (e.g., `strstr`).
3.  **Output:** Print matching lines using `sys_write` or `printf`.

## Components
- `user/programs/grep.c`: Main logic.
- Build process: Update `build_user.sh` to compile and link the new `grep` utility.
