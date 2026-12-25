
## MES Ultimate

This is a repository with the goal to make a Multi platform emulator.\
Most of the code will be AI-assisted, but I'll review all the changes and try to make it human-readable.\
This README.md will be completely written by human, and it will describe the features only. INSTALL.md will describe how to install.

AI models used so far:
Deepseek V4.1 Flash 1214 low\[1m\].

## Structure

- /agent AI only persistent plans and memory
- /docs will include some documentation written by LLM
- /docs-human will include some documentation written by human about the code (TODO)
- /include include files
- /src source files
- /tests tests
- /ui screens used by Qt6
- README.md this file (Human made)
- INSTALL.md guide about how to install (Human made)
- USAGE.md guide about how to run games (Human made)
- AGENTS.md instructions for agents modifying this repository (Human made)
- CMakeLists.txt and CMakePresets.json files to build using Cmake

## Features

- NES Emulator with Mappers 0, 1, 2, 3, 4, 5, 7, 19 & 71.
- Atari Emulator with all mappers implemented based on heuristics.
- Debugger for Atari. (Under Tools)
- Switch from NTSC to PAL. (Under Settings/Video)

## Plan

The current goal is to support as many games as possible, what means to implement as many accurate emulators as possible. \
For now, this project has only one maintainer, but you can open issues or PRs if you have new ideas/found bugs.

## Contributions 

As a general rule, any contribution must be released under MIT, don't copy code you don't own, make the code by documentation only. \
If you are using LLM, watch its commands to be sure it is not copying code from internet.

