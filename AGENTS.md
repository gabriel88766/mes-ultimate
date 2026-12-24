## STRUCTURE AND GENERAL

- You are allowed to read, create, rename, delete and move any file and directory, except those under /roms, /docs-human and the files AGENTS.md INSTALL.md README.md USAGE.md
- You will modify the files agent/INSTALL.md and agent/USAGE.md as a draft to humans working with you currently, humans will write INSTALL.md and USAGE.md from those files
- You must not commit files under roms/, local/ and tmp/
- You may structure src/, include/, tests/, local/, docs/ and tmp/ the way you want to
- Files under /docs are maintained by both humans and AI agents. Do not overwrite existing documentation without inspecting its contents and preserving relevant information
- You are allowed to copy functional tests in the repo, but stay aware this repository will be open, but will be not GPL/LGPL. (TBD: probably MIT or some other open license)
- From above instruction, you are allowed to include GPL and LGPL binaries (like Klaus2m5 i6502_65C02_functional_tests). These binaries must not be committed to git. Include all "git clone" and "curl" commands necessary to test in tests/README.md
- You are allowed to fetch documentation, articles, papers, specifications and hardware manuals from the internet (store under /docs), but you must not copy or read/inspect code from other emulators. Tests and documentations from other emulators are fine
- Make the code under /src and includes under /include
- You are allowed to use any CLI toolkit to inspect image/pdf/audio etc...
- Some urls may be blocked to AI, if you need any file, give me the command you tried to run and I will try to get the file for you
- You must not write or read from files outside this directory, this includes /tmp
- You are encouraged to commit your changes to the local repository after the task is complete.
- When you are unsure of some behavior because the documentation is poor, never forget to state it after you finish the task.

## CODE

- The repository will be written 100% in C++ (except dependencies) using C-like syntax
- Try to match the coding style of current files.
- Avoid using auto, shared\_ptr/unique\_ptr,dynamic/const/reinterpret cast and other modern C++ features. Incremental (TBD) list of allowed: class/structs with operators and methods and templates; STL containers (vector, map, set, stack, queue, unordered\_map, unordered\_set, array); static\_cast
- Avoid defining methods in .hpp
- Prefer concise, straightforward implementations. Avoid unnecessary abstractions, excessive comments, redundant wrappers and overengineering
- Dependencies must be compatible with Linux, Windows and MacOS. You will use cmake
- Use FetchContent to include dependencies whenever possible, subject to license compatibility. Only fetch dependencies whose licenses permit their intended use, including modification and redistribution when applicable. Always specify a fixed version or commit hash
- For Qt6, use find\_package() instead of FetchContent. Require Qt6 to be installed on the development machine. Use dynamically linked Qt Libraries.
- This is not an AI-only repository, so the code may be modified by humans. You may inspect the commit list to modify your /docs when some human change is made.

## IMPLEMENTATION INTEGRITY

- Implement hardware behavior according to official documentation and specifications.
- Do not introduce game-specific hacks, test-specific behavior, hardcoded outputs or shortcuts that bypass actual hardware behavior.
- Functional tests are evidence of correctness, not a complete specification of the hardware.
- Do not modify tests simply to accommodate an incorrect implementation.
