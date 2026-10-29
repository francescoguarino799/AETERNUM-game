#!/usr/bin/env bash
# Source this to put the portable toolchain (scripts/setup_toolchain.ps1) on PATH
# in Git Bash on Windows:   source scripts/env.sh
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
T="$ROOT/.toolchain"
export PATH="$T/cmake-4.4.4-windows-x86_64/bin:$T/llvm-mingw-20261006-ucrt-x86_64/bin:$T:$PATH"
export CC=clang CXX=clang++
