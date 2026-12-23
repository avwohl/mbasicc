# Changelog

## [Unreleased]

## [1.0.0] - 2026-12-23

MBASICC is a C++17 interpreter for Microsoft BASIC-80 5.21. Version 1.0.0 is the first release.

### Features

- Run a BASIC file or enter commands at the interactive prompt.
- Edit numbered lines, renumber programs and save ASCII source files.
- Use integer, single-precision, double-precision and string variables, arrays and user functions.
- Read and write sequential files and fixed-length records.
- Format output with `PRINT USING`, handle errors with `ON ERROR` and transfer control between programs with `CHAIN`.
- Build with Make or CMake. The FreeDOS build uses DJGPP.

### Compatibility

- The prompt and the file runner match the original 5.21 binary on all 19 runnable examples in the specification.
- `RND`, `RANDOMIZE` and `LOG` use the 5.21 algorithms. Single-precision decimal conversion rounds at each step.
- MBASICC uses IEEE storage for floating-point fields and host file paths.
- MBASICC rejects tokenized and protected programs. It does not emulate CP/M hardware.

The [compatibility review](docs/mbasic-521-review.md) describes the differences and the tests.
Use `make test` to run the lexer and compatibility tests with Python 3.
