#STRUCTURE AND GENERAL

You are allowed to read, create, rename, delete and move any file and directory, except those under /roms, /docs-human and the files AGENTS.md INSTALL.md README.md USAGE.md.
You will modify the files local/INSTALL.md and local/USAGE.md as a draft to humans working with you currently, humans will write INSTALL.md and USAGE.md from those files and remove already incorporated changes.
You must not commit files under roms/ and local/ tmp/.
You may structure src/, include/, tests/ local/ and docs/ tmp/ the way you want to.
Files under /docs are maintained by both humans and AI agents. Do not overwrite existing documentation without inspecting its contents and preserving relevant information.
You are allowed to copy functional tests in the repo, but stay aware this repository will be open, but will be not GPL/LGPL. (TBD: probably MIT or some other open license).
From above instruction, you are allowed to include GPL and LGPL binaries (like Klaus2m5 i6502_65C02_functional_tests), but this will require to include all "git clone" and "curl" commands in the tests/README.md file, so the user can copy the files and use by itself. Those files may be under some sub-directory of tests/. 
You are allowed to fetch documentation, articles, papers, specifications and hardware manuals from the internet (store under /docs), but you must not copy or read/inspect code from other emulators. Tests and documentations from other emulators are fine.
Make the code under /src and includes under /include.
You are allowed to use any CLI toolkit to inspect image/pdf/audio etc...
Some urls may be blocked to AI, if you need any file, give me the command you tried to run and I will try to get the file for you.

#CODE

The repository will be written 100% in C++ (except dependencies) using C-like syntax.
Avoid using auto, shared_ptr/unique_ptr,dynamic/const/reinterpret cast and other modern C++ features. Incremental (TBD) list of allowed: class/structs with operators and methods and templates; STL containers (<vector>, <map>, <set>, <stack>, <queue>, <unordered_map>, <unordered_set>, <array>); static_cast.
Avoid declaring methods in .hpp.
Prefer concise, straightforward implementations. Avoid unnecessary abstractions, excessive comments, redundant wrappers and overengineering.
Dependencies must be compatible with Linux, Windows and MacOS. You will use cmake.
From above line, use FetchContent to include dependencies. You must include the version
This is not an AI-only repository, so the code may be modified by humans. You may inspect the commit list to modify your /docs when some human change is made.

#IMPLEMENTATION INTEGRITY

Implement hardware behavior according to official documentation and specifications.
Do not introduce game-specific hacks, test-specific behavior, hardcoded outputs or shortcuts that bypass actual hardware behavior.
Functional tests are evidence of correctness, not a complete specification of the hardware.
Do not modify tests simply to accommodate an incorrect implementation.

