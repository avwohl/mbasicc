# Development

Back to the [README](../README.md).

## Project Structure

```
mbasicc/
├── include/mbasic/      # Header files
│   ├── ast.hpp          # Abstract Syntax Tree definitions
│   ├── error.hpp        # Error codes and messages
│   ├── file_handler.hpp # File I/O abstraction (for WASM portability)
│   ├── interpreter.hpp  # Interpreter class
│   ├── io_handler.hpp   # Console I/O abstraction (for WASM portability)
│   ├── lexer.hpp        # Lexical analyzer
│   ├── math_521.hpp     # Random number state and math functions
│   ├── parser.hpp       # Parser
│   ├── program_io.hpp   # ASCII source and line edits
│   ├── readline.hpp     # Line editing wrapper
│   ├── runtime.hpp      # Runtime state
│   ├── tokens.hpp       # Token definitions
│   └── value.hpp        # Value types
├── src/                 # Implementation files
│   ├── ast.cpp
│   ├── console_io.cpp   # Console I/O implementation (std::cin/std::cout)
│   ├── error.cpp
│   ├── file_handler.cpp # File I/O implementation (std::fstream)
│   ├── interpreter.cpp
│   ├── interpreter_io.cpp # File channels, records and input
│   ├── lexer.cpp
│   ├── main.cpp
│   ├── math_521.cpp     # RND, RANDOMIZE, LOG and decimal conversion
│   ├── parser.cpp
│   ├── print.cpp        # PRINT, PRINT USING and WRITE
│   ├── program_io.cpp   # ASCII source and line edits
│   ├── readline.cpp     # editline wrapper (portable)
│   ├── runtime.cpp
│   ├── tokens.cpp
│   └── value.cpp
├── man/                 # Documentation
│   └── mbasicc.1        # Man page
├── tests/
│   ├── compare_521.py   # Comparison with the original binary
│   ├── test_compatibility.py
│   └── test_lexer.cpp
├── .github/workflows/   # CI/CD configuration
│   ├── ci.yml           # Continuous integration
│   └── release.yml      # Release builds
├── Makefile
├── README.md
├── CHANGELOG.md
└── LICENSE
```

### Build the library

Use this command to build the core library for another project.

```bash
make lib
```

The archive `libmbasic.a` contains the lexer, parser, runtime, interpreter and program file routines.
Pass an `IOHandler` to the interpreter for custom console I/O.
The default `ConsoleIO` uses standard input and output.

## Run the tests

Run this command from the project root.

```bash
make test
```

The command builds the interpreter and runs the lexer and compatibility tests.
The compatibility tests need Python 3. Each test uses a temporary directory for its files.

For a CMake build, use these commands.

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

CMake includes the compatibility tests if it finds Python 3.
See [Reproduce the comparison](mbasic-521-review.md#reproduce-the-comparison) to test both entry points against the original interpreter.

### Programs from the Python project

Some programs in `../mbasic/basic/dev/tests_with_results` create or remove files.
After a Makefile build, run `./run_tests.sh` from the project root.
The script uses a separate temporary directory for each program.
It expects the Python checkout at `~/src/mbasic`.
The [compatibility review](mbasic-521-review.md#differences-after-the-fixes) explains the differences from the saved output.

## Publish a release

A push to `main` starts [CI](../.github/workflows/ci.yml).
A push of a tag that starts with `v` starts [Build and Release](../.github/workflows/release.yml).
The workflow takes the package version from the tag and removes the initial `v`.

1. Update the [changelog](../CHANGELOG.md) with the version and release date.
2. Commit the changes and push `main`. Check that CI passes for that commit.
3. At that commit, replace `X.Y.Z` with the release version and run these commands.

   ```sh
   git tag -a vX.Y.Z -m "MBASICC vX.Y.Z"
   git push origin refs/tags/vX.Y.Z
   ```

4. Check [Build and Release](https://github.com/avwohl/mbasicc/actions/workflows/release.yml).
   After the builds succeed, GitHub publishes the [release](https://github.com/avwohl/mbasicc/releases) automatically.
5. Check the Debian and RPM packages, the Linux x86-64 binary archive and the source archive.

The FreeDOS executable is a separate CI artifact named `mbasicc-freedos`.
