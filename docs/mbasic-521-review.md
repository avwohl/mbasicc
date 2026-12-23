# MBASICC compatibility with MBASIC 5.21

23 December 2026 · [Original C++ interpreter at d411b5c][cpp] · [5.21 specification at 607067f][spec] · [Python interpreter at c1340c43][python]

## Results after the fixes

**The prompt and the file runner now match the original binary on all 19 runnable examples.**
The comparison checks spaces and line breaks. It excludes the two examples of binary program files.
The [regression tests](../tests/test_compatibility.py) cover 32 groups of cases, including failures that the examples miss.
They run in temporary directories and check the file contents as well as the output.
The 25 lexer checks and the regression tests passed on macOS, including builds with AddressSanitizer and UndefinedBehaviorSanitizer.

| Area | Change | Example |
| --- | --- | --- |
| [Program files and edits](../src/program_io.cpp) | Validate ranges, line numbers, file options and binary headers before a change. Refuse an existing destination for `NAME`. | An invalid `RENUM` leaves the source intact. `SAVE "P",P` gives error 54. |
| [Session](../src/main.cpp) | Keep the program and variables between commands. Share the transfer code between both entry points. | `CONT` continues after `STOP`, including on the same line. A failed open leaves the previous program available. |
| [Execution](../src/interpreter.cpp) | Track loop order, branch positions, active handlers and the original error line. | `NEXT J,I` completes the inner loop first. `RESUME 0` retries the condition after a failure just after `THEN`. |
| [Declarations](../src/runtime.cpp) | Apply type declarations at execution, keep function parameters local and scan the source for `DATA` and `COMMON`. | `CHAIN` can pass a typed scalar and an array of the same name. |
| [Input and records](../src/interpreter_io.cpp) | Keep quoted fields together. Use the length from `OPEN` for record offsets and the buffer size. | With four bytes per record, a two-byte field at the start of record 2 starts at byte offset 4. |
| [Expressions](../src/value.cpp) | Keep literal types, round integer conversions, compare strings by byte and evaluate each operand once. | `CINT(-2.5)` gives −3. `1D3` gives 1000. |
| [Math](../src/math_521.cpp) | Use the 5.21 random number sequence and logarithm. Round each step of single-precision decimal conversion. | `PRINT RND;RND(0);RND` gives .245121, .245121 and .305003. |
| [Output](../src/print.cpp) | Write each item before evaluation of the next one. Reuse a format while values remain. | `PRINT USING "A#B#C";7;8;9` prints `A7B8CA9B`. |

### Random numbers and logarithms

The [5.21 math routines][math521] define the initial state, the constants for `RND` and the polynomial for `LOG`.
The [interpreter][seed521] replaces two bytes of the current state for `RANDOMIZE` and advances the sequence once.

A second `RANDOMIZE 42` can give different results.
The Python project also has a [5.21 generator][pyrnd].
The C++ interpreter keeps a separate sequence for each session. `RUN` and `CLEAR` reset it. `CONT` preserves it.

The prompt and the file runner matched the binary for the first **10,000 calls to `RND`** after `RUN`.
They also matched for **`LOG` of each integer from 1 through 10,000**.
The comparison checks each numeric value and the complete line from `PRINT`.
It decodes the Microsoft Binary Format and IEEE records from `MKS$` before it compares the values.

### Differences after the fixes

The [39 programs with saved output][fixtures] now have **35 matches**, up from 26.
The output of `test_randomize` now matches, including the message `Same seed test: FAIL`.
That test assumes that the seed alone determines the sequence.
I checked the four remaining differences on the 5.21 binary.

| Program | Result | Recommendation |
| --- | --- | --- |
| `test_file_io` | The saved output retains quotes around Alice and Bob. Both 5.21 and MBASICC remove the quotes when they read the fields. | Keep the reader. Update the saved output separately. |
| `log10k` | The benchmark gives .5461504873528611 in MBASICC, .5461504873501326 in 5.21 and .5457254793072934 in the saved output. The individual logarithms match. | Keep IEEE double precision. Use an absolute tolerance of `1E-10` around the 5.21 result. |
| `test_type_conversion` | Both interpreters print 3.139999866485596 for `CDBL(3.14)`. The saved output gives 3.140000104904175. | Keep the 5.21 rounding rule. Update the saved output separately. |
| `test_random_files` | The saved output says `PASS`. Both interpreters print `FAIL` for the numeric field test. The record contains the correct text. | Compare the field text or use a tolerance for the numeric check. |

The last two cases show why the saved output can change after a correction.
For a single-precision literal, 5.21 rounds after each division by ten.
[The `VAL` routine][val521] starts in double precision.
After `A=VAL("99.99")`, the single-precision variable holds 99.98999786376953.
The literal `99.99` gives 99.99000549316406. The comparison `A=99.99` is false in both interpreters.

MBASICC keeps the entire old listing if a new ASCII file contains an unnumbered statement.
The original interpreter keeps the lines it read before the error.
A failed load thus preserves the previous program.

The host still uses ASCII program files, IEEE binary fields, host paths and LF line endings on macOS.
`LOF` counts 128-byte blocks without CP/M extent rules.
The terminal uses the host line editor. Printer output goes to standard output.
See [differences to keep or defer](#differences-to-keep-or-defer) and [the test commands](#reproduce-the-comparison).

## Original review at d411b5c

The findings and proposals below describe the original revision through the section on host facilities.
The MBASICC columns give the results **before the fixes**.

**MBASICC matched 11 of the 19 runnable examples in the specification.**
The prompt and the file runner failed the same eight examples.
The Python CLI matched all 19 after the changes on 22 December.
These counts describe the examples only.

## Original recommendations

| Priority | Change | Reason |
| --- | --- | --- |
| First | [Protect files and program lines](#files-and-program-lines). Check `NAME`, `DELETE`, `RENUM` and program formats before any change. | A command can replace a file, remove source lines or save readable text when the user requests protection. |
| First | [Repair the session](#session-and-continuation) and [error recovery](#error-recovery). Catch invalid types and command arguments. | `CONT`, `LIST .` and `LEN(1)` can terminate the process. `CLEAR` and a second error in a handler can cause an endless loop. |
| First | [Correct record offsets and input](#data-files). [Evaluate each operand once](#comparisons-and-evaluation-order). | `PUT` can overwrite the wrong bytes. `INPUT #` can lose fields. An expression can consume extra input. |
| Next | Correct [types and arithmetic](#values-and-expressions), [control flow](#control-flow), [program transfers](#program-transfers) and [declarations](#declarations-and-data). | Valid programs can take a different branch, skip work or lose variables. |
| Next | Correct [syntax](#names-and-syntax) and [reports](#reports-and-console-io). | Some programs cannot start. `PRINT USING` can omit values or the minus sign. |
| Later | Add optional [file exchange and device support](#differences-to-keep-or-defer). | Original binary files, disk geometry and printers need separate tests. |

**Keep IEEE single and double precision.** Correct `1D3`, integer conversion and comparisons independently.
For example, MBASICC reads `1D3` as 1. Both numeric formats can represent 1000 exactly.

## Evidence

I built the C++ command-line interpreter on macOS with CMake and Apple Clang 21.
I ran the original [24,320-byte program][binary] under `cpmemu` in separate temporary directories.
The copy in `../mbasic/com` matched byte for byte.
I tested the prompt and `mbasicc file.bas`. I did not test FreeDOS, WebAssembly or custom I/O handlers.

The [specification tests][suite] passed all 10 tests, including the comparison of 141 keyword entries with the binary.
The C++ lexer passed all 25 checks. The lexer tests do not execute BASIC programs.

### Specification examples

The numbers identify the BASIC blocks on each page, in order.
[Reproduce the comparison](#reproduce-the-comparison) with the local interpreter and reference binary.
The comparison retains spaces and line breaks in program output. It excludes command echoes, prompts and banners.
The table shows the first difference or a short example from each failure.

| Example | 5.21 | MBASICC |
| --- | --- | --- |
| [Files][files] 1, sequential transfer | `Red, green 5 -1  1  1` | `"Red 0 -1  1 -1` |
| [Files][files] 3, `COMMON A(),N` | `42 1` | Syntax error at `(` |
| [Grammar][grammar] 2, powers | `64 -4 .25 .0625` | Rejects `2^-2` before any output |
| [Numbers][numbers] 1 | `CINT(-2.5)` gives −3 | −2. The precision and display of the second line also differ. |
| [PRINT USING][formats] 1, cost | `***$12.50` | `$*12.50` |
| [PRINT USING][formats] 2, repeated fields | `A7B8CA9B` and `(1)(2)(3)` | `A7B8C` and `(1)` |
| [Statements][statements] 2, `NEXT J,I` | Six pairs from `3 1` through `1 2` | `3 1`, `2 1`, `1 1`, `0 2`, then `NEXT without FOR` |
| [Statements][statements] 5, `WRITE` | `"ID",42,"OK"` | `"ID", 42 ,"OK"` |

The matches include [Index][spec] 1, [Lexical rules][lexical] 1–2, Grammar 1 and [Functions][functions] 1–2.
Files 2, PRINT USING 3 and Statements 1, 3–4 also match.
They cover nested `IF`, dotted names, quoted `DATA`, a complete random record, string fields, `MID$` assignment and same-line `RESUME NEXT`.
I checked the two saved-file examples separately.

### What the Python review contributes

I checked the [review][review], [changes][python] and [regression tests][regression] for Python release 1.0.1072.
All 21 regression tests passed. I also ran the 19 examples through that CLI and compared the output with the binary.

- The same tests expose problems here with `DELETE`, `CHAIN`, `ERL`, local parameters, integer literals, `DATA` after a colon and formatted output.
- Several cases passed in C++ before this review. A failed direct `RUN "MISSING"` leaves the old source intact and does not run it.
  A stored `RUN 40` or `RUN "P"` transfers control without a return to the caller.
  The C++ interpreter also preserves byte `E9` on sequential output.
- The Python tests for `CONT` assume that the program still exists.
  The C++ session must first retain the parsed program.
  The file runner also needs its own `CHAIN` test.

As a separate check, I ran the 39 [BASIC programs with saved output][fixtures] in fresh directories.
I ignored trailing whitespace on each line and final blank lines, as in [run_tests.sh](../run_tests.sh).
**26 matched and 13 differed.** The saved outputs include host extensions and choices about numeric output.
A difference here alone does not establish a 5.21 defect.

| First visible difference | Programs with different output |
| --- | --- |
| Numeric text or rounding | `log10k`, `test_binary_conversion`, `test_def_fn`, `test_for_next`, `test_mod_intdiv`, `test_rounding`, `test_type_conversion` |
| Execution or comparison | `test_chain`, `test_if_then_else`, `test_randomize` |
| Reports and trace | `test_print_using`, `test_tab_spc`, `test_tron_troff` |

Unless a row specifies the prompt, each test below starts a fresh program.
A single statement or sequence without a line number goes on line 10.
The MBASICC column gives the file runner result unless the test uses the prompt.
For clarity, I sometimes omit spaces, diagnostic prefixes and line numbers.
The [error table][errors] gives the 5.21 messages.

## Files and program lines

**Warning** — Use disposable files for tests with the original revision.
In that revision a stored `NAME` could replace an existing file on macOS.
`SAVE "LOCK",P` wrote readable source.

### File replacement and line edits

For the edit tests, the initial program contains `10 PRINT 1` and `20 PRINT 2`.
The tests use [program management][management] and [directory operations][files].

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| Both files exist. Run `10 NAME "A.DAT" AS "B.DAT"`. | Error 58. Both files remain. | Only `B.DAT` remains. It contains the former contents of `A.DAT`. The direct command correctly refuses the change. |
| `DELETE 10-15` | Error 5. Both lines remain. | Deletes line 10 |
| `DELETE 10-` or bare `DELETE` | Error 5. Both lines remain. | Deletes both lines |
| `DELETE 10+5` | Error 2. Both lines remain. | Deletes line 10 |
| `DELETE 15-20` | Deletes only line 20 | Same. The first line can be absent. |
| `RENUM 100,,0` | Error 5. Both lines remain. | Only `100 PRINT 2` remains |
| `RENUM 10,20` | Error 5. Both lines remain. | Only `10 PRINT 2` remains |
| `RENUM 65520,,20` | Error 5. Both lines remain. | Creates line 65540. Plain `LIST` hides it. |

`RENUM` can also change literal data and miss a real branch.
For this separate program, `RENUM 100` should leave both occurrences of `GOTO 20` on line 100 intact.
It should change the branch on line 110 to `GOTO 100`.

```basic
10 DATA GOTO 20:REM GOTO 20
20 GO TO 10
```

MBASICC changes both occurrences to `GOTO 110` and leaves `GO TO 10` unchanged.

**Proposed fix.** Use the same file operation for direct and stored `NAME`. Refuse to replace an existing destination.
In [main.cpp](../src/main.cpp), validate the entire command and the proposed line numbers before `delete_lines` or `renum` changes the map.
Use the [line reference rules][tokens] in `update_line_references`. Skip strings, comments and `DATA`.

### Program formats

The [tokenized example][tokens] uses `10 PRINT "A"` and `20 GOTO 10`.
The [protected example][protected] uses `10 PRINT "GOOD"` and `20 END`.

| Prompt command | 5.21 | MBASICC |
| --- | --- | --- |
| `SAVE "TINY"` | `TINY.BAS` starts with `FF D4 61 0A 00 91` | `TINY` starts with `31 30 20 50`, the text `10 P` |
| `SAVE "P",A` | ASCII listing in `P.BAS` | ASCII listing in a file named `P",A` |
| `SAVE "LOCK",P` | File with header `FE` in `LOCK.BAS` | ASCII listing in a file named `LOCK",P` |
| `LOAD "P.BAS"` with an original `FF` or `FE` file | Loads the program. Protection restricts `LIST` for `FE`. | Clears the resident program and reports `Direct statement in file` |
| `MERGE "P.BAS"` with either binary header | Error 54 before any edit | Reports success. MBASICC interpreted part of each sample file as line 2. |

**Proposed fix.** Parse options separately from the path. Reject an unsupported option before any write.
Check the header before `BasicSession::load` calls `new_program` or a merge changes lines.
Use error 54 for an unsupported binary format.

Keep ASCII as the host default.
Optional `FF` import can follow later. Reject `,P` explicitly while protection is unavailable.

### ASCII input

| Contents of `P.BAS` in file order | 5.21 | MBASICC |
| --- | --- | --- |
| `10 PRINT 7`, CR LF, Ctrl+Z | `LOAD` retains line 10 | `LOAD` reports error 66 and clears the program |
| `30 PRINT 3`, `PRINT 4`, `50 PRINT 5` | `LOAD` stops at the unnumbered line with error 66. Line 30 remains. `MERGE` also retains the old lines. | `LOAD` clears everything. Direct `MERGE` skips the bad line and accepts line 50. |
| `10 PRINT 1:PRINT 2`, `10 PRINT 3`, `20 PRINT 4` | `RUN "P.BAS"` prints `3 4` | Prompt agrees. `mbasicc P.BAS` prints `3 2 4`. |
| `30 DATA 3`, `10 READ X:PRINT X`, `20 DATA 2` | Prints `2` | Prompt agrees. File runner prints `3`. |

The prompt stores lines in a map. The file runner parses all lines in physical order.
[StatementTable::build](../src/runtime.cpp) sorts line numbers but keeps old statement slots for a shorter replacement.
`collect_data` uses the physical order.

**Proposed fix.** Share the ASCII reader across the two paths.
Stop at Ctrl+Z, validate numbered edits, replace whole lines and collect declarations in line number order.
Keep open failures separate from errors after a valid text transfer starts.

## Session and continuation

`STOP` should print a break message and keep the program, variables and open files.
After `RUN` stops at line 20, `CONT` should print 3.

```basic
10 PRINT 1
20 STOP
30 PRINT 3
```

MBASICC printed 1 without a break message. `CONT` crashed.
AddressSanitizer reported `heap-use-after-free` in `Interpreter::tick` through `BasicSession::cont`.
[BasicSession::run](../src/main.cpp) creates a local `Program`.
[StatementTable::build](../src/runtime.cpp) stores pointers into it.

The session keeps the interpreter after `run` destroys the program.
Also, `exec_stop` leaves the position on `STOP` itself.

**Proposed fix.** Let the session own the program for the lifetime of the runtime.
Save the next statement on `STOP`. Check `STOP:PRINT 3` as well as a stop at the end of a line.
Invalidate the position after a successful edit, replacement or `CLEAR`.
The binary rejects `CONT` after `15 X=2` but permits it after `LOAD "MISSING"` fails.

| Other session test | 5.21 | MBASICC |
| --- | --- | --- |
| Direct `A=7`, then `PRINT A` | `7` | `0` |
| `10 X=7:END`, then `RUN` and direct `PRINT X` | `7` | `0` |
| Direct `PRINT SQR(-1)` or `DEF FNA(X)=X` | Error 5 or 12 | No diagnostic |
| `10 OPEN "O",1,"F.DAT":STOP`, then `RUN` and `PRINT LOC(1)` | Break, then `0` | No output |
| Replace `STOP` with `END` | Error 52 on `LOC` | No output |
| `10 SYSTEM`, then `RUN` and `PRINT 3` | Exits BASIC | Accepts the next command and prints 3 |

`run_repl` creates a new runtime for each immediate statement and ignores its error state.
`exec_end` does not close the files in the retained runtime. `parse_statement` translates stored `SYSTEM` to `END`.
Share the session state with direct statements. Keep `STOP`, `END`, the end of the last line and `SYSTEM` distinct.

### Input that terminates the session

| Input | 5.21 | MBASICC |
| --- | --- | --- |
| `LIST .` after lines 10 and 20 | Lists line 20 | Aborts in `std::stoi`. `DELETE .`, `EDIT .` and `AUTO 30,` also abort. |
| `10 PRINT "abc` with no final quote | Prints `abc` | File runner reports a lexer error. Prompt aborts on `RUN`. |
| `10 DIM A[2]:A[1]=4:PRINT A[1]` | `4` | Same lexer failure at `[` |
| `PRINT LEN(1)` or `PRINT "A"=1` in a program | Error 13 | Aborts with `std::bad_variant_access` |

**Proposed fix.** Check command syntax before integer conversion.
Catch lexer errors in the prompt as the file runner already does.
Check the value type before `std::get` and raise a BASIC error that `ON ERROR` can catch.
Keep the host line editor. Support the current line and the previous `AUTO` increment first.

## Error recovery

An active [5.21 error handler][control] cannot catch a second error until `RESUME`.
The following tests change only line 100.

```basic
10 ON ERROR GOTO 100
20 ERROR 5
30 END
100 PRINT ERR;ERL:RESUME NEXT
```

| Line 100 | 5.21 | MBASICC |
| --- | --- | --- |
| `PRINT ERR;ERL:RESUME NEXT` | `5 20`, then stops | Same |
| `PRINT ERR;ERL:END` | `5 20`, then stops | Prints `5 20`, then repeats `19 100` |
| `PRINT ERR;ERL` with no more lines | `5 20`, then `No RESUME in 100` | Prints `5 20` and stops silently |
| `ERROR 6` | `Overflow in 100` | Enters the handler repeatedly |
| `ON ERROR GOTO 0` | Reports the original error 5 in 20 | Stops silently |

Other cases show why the error number, line and resume position need separate tests.

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| `ON ERROR GOTO 200:PRINT 7` with no line 200 | Error 8 at registration | `7` |
| Replace line 20 above with `IF 1 THEN ERROR 5:PRINT 2` | `5 20`, then `2` | Skips `PRINT 2` |
| Line 20 is `IF X=0 THEN ERROR 5` and line 100 is `X=1:RESUME 0` | Retries and reaches `END` | Tries a jump to line 0 and enters the handler again |
| `ERROR 0` | Error 5 | `Unknown error` |
| Untrapped `ERROR 200` | `Unprintable error` | `Unknown error` |

This program isolates `ERL` without an `END` inside the handler.
The binary prints `5 40000`. MBASICC prints `5 -25536`.

```basic
10 ON ERROR GOTO 100:GOTO 40000
100 PRINT ERR;ERL:RESUME 200
200 END
40000 ERROR 5
```

**Proposed fix.** In [Interpreter::tick](../src/interpreter.cpp), distinguish an installed handler from an active handler.
Keep the original error until `RESUME`. Retry the failed statement for both `RESUME` and `RESUME 0`.

Retain the full line number through 65529. Check the signed range when a program assigns `ERL` to an integer variable.
Check explicit `END` separately from the end of the program.

[error.hpp](../include/mbasic/error.hpp) matches 36 of the 40 [messages][errors] exactly.
It omits code 21. Codes 10, 26 and 50 differ in capitalization.
Some operations supply their own text. Give the correct error code and source line priority over punctuation.

## Data files

### Random records

The [record length][records] comes from `OPEN`, with a default of 128.
`FIELD` describes part or all of that record. This program writes two bytes into record 2 of a new file.

```basic
10 OPEN "R",1,"F.DAT",4
20 FIELD 1,2 AS A$
30 LSET A$="ZZ":PUT 1,2:CLOSE
```

The binary writes `ZZ` at byte offsets 4 and 5. MBASICC writes at offsets 2 and 3, inside record 1.
The example in the specification uses 12 bytes of fields in a 12-byte record. It cannot detect this error.

For the next tests, `F.DAT` contains `ABCDxx12` and 120 spaces.
Each test starts with `OPEN "R",1,"F.DAT",4` unless the row specifies another length.

| Statements after `OPEN` | 5.21 | MBASICC |
| --- | --- | --- |
| `FIELD 1,2 AS A$:GET 1,2:PRINT A$;LOC(1);LOF(1)` | `xx 2 1` | `CD 1 128` |
| `FIELD 1,5 AS A$` | Error 50 | Accepts the field |
| `FIELD 1,4 AS A$:PRINT LEN(A$)` | `4` | `0` |
| `FIELD 1,4 AS A$:FIELD 1,4 AS B$:GET 1,1:PRINT A$;"-";B$` | `ABCD-ABCD` | `-ABCD` |
| `FIELD 1,4 AS A$:RSET A$="ABCDE":PRINT A$` | `ABCD` | `BCDE` |
| `FIELD 1,4 AS A$:LSET A$="X"`, then `A$="Q":PUT 1,1:GET 1,1:PRINT A$` | `Q`. Assignment detaches the variable. | `X` and three spaces |
| `FIELD 1,4 AS A$:GET 1,1:PRINT INPUT$(2,1)` | `AB` | `xx` from the next record |
| `PRINT #1,"AB";:PUT 1,2` on a new file | Writes `AB` in record 2 | Writes at offset 0 immediately, then rejects `PUT` without `FIELD` |
| Default length, new file. `GET 1,1:PRINT LOC(1);EOF(1)` | `1 -1` | `No FIELD defined for file` |
| Default length, original file. `FIELD 1,128 AS A$:GET 1,1:PRINT EOF(1)` | `0` after a successful read | `-1` at the physical end |

An ordinary string also has a fixed length during `LSET`.
For `A$="1234":LSET A$="A":PRINT "[";A$;"]"`, 5.21 prints `[A   ]` and MBASICC prints `[A]`.

**Proposed fix.** Allocate a logical buffer when `exec_open` opens the file.
`parse_open` already records the length, but `exec_field` sizes the buffer from the sum of field widths.
Store the mode, record number, cursor and last read result with the buffer.

Let several field layouts refer to the same bytes.
Use that buffer for character transfers. On each open, use the new record length.
Test a partial field, a record across a 128-byte boundary and a successful `GET` after a failed read.

**Check channel reuse.** With `ABCDxx12YYYY4567` at the start of the file, the next program prints `YYYY` on 5.21.
The field still refers to the channel buffer. MBASICC keeps the old record length and prints `xx12`.

```basic
10 OPEN "R",1,"F.DAT",4:FIELD 1,4 AS A$:GET 1,1:CLOSE
20 OPEN "R",1,"F.DAT",8:GET 1,2:PRINT A$
```

### Sequential transfers

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| `WRITE #1,"Red, green",5` and then `INPUT #1,T$,N` after reopening | `T$` contains `Red, green` and `N` is 5 | `T$` contains `"Red` and `N` is 0 |
| File begins with `1,2`, CR LF and Ctrl+Z. Two successive `INPUT #1` statements each read one number. | `1 2` | `1 0` with space padding after Ctrl+Z |
| Same file. `LINE INPUT #1,A$:PRINT LEN(A$);EOF(1)` | `3 -1` | `4 0`. The CR remains. |
| File begins with `A`, Ctrl+Z and `B`. `PRINT INPUT$(1,1);EOF(1)` | `A-1` | `A 0` |
| Same file. `PRINT LEN(INPUT$(3,1))` | Error 62 | `3` |
| `INPUT$(2,#1)` on an input file with `ABCD` | `AB` | Syntax error. `INPUT$(2,1)` works. |
| `M$="I":OPEN M$,1,"F.DAT"` or `OPEN "INPUT",1,"F.DAT"` for an existing file | Opens the file | Requires a single-letter literal |
| Open the same input file twice on channel 1 | Error 55 | Error 53 |
| `PRINT #1,7` on an input file | Error 54 | Continues without a BASIC error |
| `PRINT EOF(1)` on an output file | Error 54 | `-1` |
| `PRINT LOC(1)` just after opening for output | `0` | `1` |

**Proposed fix.** In [interpreter.cpp](../src/interpreter.cpp), replace the comma split in `exec_input` with a reader that retains the current field position.
Recognize quoted fields, CR LF, LF, Ctrl+Z and physical end of file.
Require the requested number of bytes for `INPUT$`. Check the mode before each operation.

Give `LOC` and `LOF` explicit units. `builtin_lof` currently returns a byte count and can return −1 after `EOF` changes the stream state.
For a single 128-byte input record, 5.21 returns 1 and MBASICC returns 128 before any read.
Exact CP/M extent counts can wait.

## Program transfers

For these tests, `P.BAS` is an ASCII file with `100 PRINT 7`.
The host accepted `P.bas` and `P.BAS` as the same path.

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| Direct `RUN 20` after `10 PRINT 1` and `20 PRINT 2` | `2` | Looks for a file named `20` |
| Direct `RUN "P"`, `LOAD "P"` or `MERGE "P"` | Uses `P.BAS` | Looks for `P`. An explicit extension works. |
| Direct `LOAD "P.BAS",R` | `7` | Looks for `P.BAS",R` |
| Direct `RUN "P.BAS",R` | `7` | `7` |
| `10 PRINT 10`, `20 LOAD "P"`, `30 PRINT 30` | `10`, then returns to the prompt | Rejects `LOAD` before line 10 runs |
| `10 MERGE "P.BAS"`, `20 PRINT 20:END` | Returns to the prompt | Prints `20` |

In the next test, `MISS.BAS` does not exist. The binary prints `53 20`.
Both interpreters print `53 20` with `MERGE` in place of `RUN`.

```basic
10 ON ERROR GOTO 100
20 RUN "MISS"
30 END
100 PRINT ERR;ERL:RESUME NEXT
```

With `RUN`, MBASICC reports a file error outside the handler.
With `CHAIN`, the prompt reports a file error and the file runner stops silently.
With `LOAD`, the parser rejects the statement.

**Proposed fix.** Use one transfer routine for the prompt, file runner and `CONT`.
Check the name, default extension, options and file open result while the caller can still handle an error.
On success, install the new program once and honor the [transfer rules][transfer].
Decide explicitly whether to retain continuation after `MERGE` as a Python-compatible extension.

### CHAIN and COMMON

The [specification example][chain] uses `100 PRINT A(1);N` in `PART2.BAS`.

```basic
10 DIM A(5):A(1)=42:N=1
20 COMMON A(),N
30 CHAIN "PART2",100
```

The binary prints `42 1`. Both C++ paths reject `A()`.
For the scalar tests below, `P.BAS` contains `100 PRINT N`.

| Main program | 5.21 | MBASICC prompt | MBASICC file runner |
| --- | --- | --- | --- |
| `10 N=7:COMMON N:CHAIN "P"` | `7` | `7` | No output |
| `10 N=7:CHAIN "P"` followed by `20 COMMON N` | `7` | `0` | No output |
| `10 COMMON N:CHAIN "P"` | Error 5 in 10 | `0` | No output |
| `10 N=7:CHAIN "P",,ALL` | `7` | `0` | No output |
| `10 CHAIN "P",200` | Error 8 | Starts at line 100 and prints `0` | No output |
| `10 N=7:CHAIN MERGE "P",100,ALL,DELETE 10-10` | `7` | Syntax error | Syntax error |

For a merge test, the target contains `100 N=1.8:PRINT N:B(0)=1:PRINT B(0)`.
On 5.21, `10 DEFINT N:OPTION BASE 1:CHAIN MERGE "P",100` prints 2 and raises error 9.
The C++ prompt prints 2 and 1. It rebuilds the default type map from the source but loses the array base.

`run_program` handles only `run_request`. `BasicSession::run` has separate loops for `chain_request` and `run_request`.

**Proposed fix.** Handle any sequence of transfers in the same loop.

`parse_common` must retain the array marker. Scan the old program for declarations even if execution skipped them.
Both `ALL` branches now copy only the scalar names that `exec_common` collected.

Keep typed scalars, dimensions and array contents. Validate the start line and the full `DELETE` range.
The [Python review][review] covers duplicate declarations and the base change on replacement.
Plain `CHAIN` resets the base to zero and keeps the element count. A merge retains the base.

The Python review also qualifies the open-file rule in the specification.
I confirmed that an ASCII `RUN "P.BAS",R` loses an open input channel on 5.21 and MBASICC.
Test tokenized targets separately if the project adds that format.

## Control flow

[The loop rules][loops] explain the `NEXT J,I` failure.
If `J` continues, control must return to the inner loop immediately.
Only when `J` finishes can `NEXT` advance `I`.
`exec_next` continues through both names even after it schedules a jump.
For a bare `NEXT`, it uses the first entry in a map. That choice does not guarantee the innermost loop.

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| `FOR I=3 TO 1:FOR J=1 TO 2:NEXT J:NEXT I:PRINT 1` | `1` | `FOR without NEXT` |
| `FOR I#=1 TO 1:PRINT I#:NEXT` | Error 13 | `1` |
| `FOR I%=1 TO 2.8:PRINT I%:NEXT` | `1 2 3` | `1 2` |
| `FOR I%=32767 TO 32767:NEXT:PRINT I%` | Error 6 | `32767` |
| `ON 1.8 GOTO 20,30` | Selects line 30 | Selects line 20 |
| `ON 1.8 GOSUB 30,40` | Calls line 40 | Calls line 30 |
| `ON 256 GOTO 20` | Error 5 | Continues |
| `10 X=1:CLEAR:PRINT X` | `0` | Does not finish |

**Proposed fix.** Use a stack for loop entries.
Convert the start, limit, step and increment to the counter type.
Skip nested loops correctly when the outer loop has no iterations.
Separate `CLEAR` from the restart operation. `Runtime::reset` sets the position to the first statement, so the normal advance can reach `CLEAR` again.

The next program should print only 3. MBASICC prints 2 before 3.

```basic
10 IF 1 THEN GOTO 30:PRINT 2
20 END
30 PRINT 3
```

With `GOSUB 30` and `30 PRINT 3:RETURN`, the binary prints 3 before 2. MBASICC prints 2 before 3.
`exec_if` runs more statements after a transfer sets `next_pc`.
Give each statement in a branch its own execution position.
Use that position for `GOSUB`, `RETURN` and `RESUME NEXT`.

## Values and expressions

### Comparisons and evaluation order

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| `PRINT "A"<"B";"B"<>"A"` | `-1 -1` | `0 0` |
| `PRINT 1000000=1000001;1000000<1000001` | `0 -1` | `-1 0` |
| `A="X":PRINT A` | Error 13 | `0` |
| `A$=3:PRINT A$` | Error 13 | Empty string |
| `PRINT "a"+1` | Error 13 | `a` |
| `A=1:B%=2:SWAP A,B%:PRINT A;B%` | Error 13 | `2 1` |

If `F.DAT` starts with `ABCD`, 5.21 prints 65 and `B`. MBASICC prints 66 and `C`.

```basic
10 OPEN "I",1,"F.DAT"
20 PRINT ASC(INPUT$(1,1))+0
30 PRINT INPUT$(1,1)
```

**Proposed fix.** In `eval_binary`, evaluate each operand once and retain its type.
The test for concatenation reads `A`. Numeric addition evaluates the same operand again and reads `B`.
Equality can also repeat an operand.

Compare strings by byte for every relation. Reject mixed types in [value.hpp](../include/mbasic/value.hpp).
Replace `float_equal` with a comparison at the wider operand precision. Its tolerance treats even distinct whole numbers as equal.

### Numbers and operators

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| `PRINT 2^3^2;-2^2` | `64 -4` | `512 -4` |
| `PRINT 2^-2;2^-2^2` | `.25 .0625` | Syntax error |
| `PRINT 1D3;1D-2` | `1000 .01` | `1 1` |
| `PRINT 1.9%*10;2.5%` | `20 3` | `19 2.5` |
| Enter `10 PRINT 1`, then `10 PRINT 40000%` and `LIST` | Overflow at entry. The first line remains. | Stores the replacement |
| `PRINT &HFFFF;&177777;&H8000` | `-1 -1 -32768` | `65535 65535 32768` |
| `PRINT &H10000` | Overflow | `65536` |
| `PRINT CINT(2.5);CINT(-2.5)` | `3 -3` | `2 -2` |
| `I%=40000:PRINT I%` | Error 6 | `32767` |
| `PRINT 2.9\1.1;5.5 MOD 2` | `3 0` | `2 1` |
| `PRINT 2.9 AND 1;NOT 1.8` | `1 -3` | `0 -2` |
| `PRINT (-2)^.5` | Error 5 | `nan` |
| `PRINT 1/0;2` without a handler | Diagnostic, limit value and `2` | Stops at division by zero |
| `PRINT 1E-7=0;1E-7` | `0 .0000001` | `0 0`. The nonzero value prints as zero. |

**Proposed fix.** In [lexer.cpp](../src/lexer.cpp), retain the literal type and convert the `D` exponent before decimal conversion.
`std::stod` currently accepts only the prefix of `1D3`.
Apply the [16-bit conversion rules][numbers] before an edit replaces the old line.
Use signed bit patterns for hex and octal. Treat `DATA` as text.

Use one checked integer conversion for assignment, `CINT`, integer operators, `MKI$`, subscripts, byte arguments and `ON`.
Round halves away from zero. Check the result against the range for the operation.
`to_integer` currently rounds halves to even and clamps overflow. Several callers truncate instead.
Check the divisor after conversion.

In [parser.cpp](../src/parser.cpp), make `parse_power` associate unsigned powers from left to right and accept a signed exponent.
Keep the existing result for `-2^2`. Handle invalid domains as BASIC errors.
The untrapped division diagnostic can follow later. With a handler, both systems already report `11 20` for `20 PRINT 1/0`.

## Declarations and data

### Names, types and arrays

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| `A=1:PRINT A!;A` | `1 1` | `0 1` |
| `A(1)=4:PRINT A!(1)` | `4` | `0` |
| `10 GOTO 30`, `20 DEFINT I`, `30 I=2.5:PRINT I` | `2.5` | `2` |
| `PRINT 1:DEFINT I:I=2.8:PRINT I` | `1 3` | `1 2.8` |
| `DEFINT I:DEFSNG I:I=2.8:PRINT I` | `2.8` | `3` |
| `PRINT 1:DEFSTR X:X="Yes":PRINT X` | `1`, then `Yes` | `1`, then `0` |
| `PRINT 1:DEFDBL A:A=16777217:PRINT A-16777216` | `1 1` | `1 0` |
| `DIM A(2):A(1.9)=7:PRINT A(2)` | `7` | `0` |
| `ERASE A:PRINT 3` without an array | Error 5 | `3` |
| `OPTION BASE 1:OPTION BASE 1` or `DIM A(2):OPTION BASE 1` | Error 10 | Accepts both |

**Proposed fix.** Use the name without a suffix, the resolved type and scalar or array status as the key.
Apply `DEFINT` and the other default types when execution reaches them.
`collect_def_types` checks the start of each line before execution. `exec_def_type` ignores the declaration.

Reject a late or repeated `OPTION BASE` before it changes existing array access.
`array_index` varies the last subscript fastest. The [first subscript][declarations] varies fastest on 5.21.
That internal layout difference can wait while addresses remain unavailable.

### DEF FN

`Runtime::load` registers functions before execution. `eval_user_function` restores only existing variables and only after a successful call.

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| `10 PRINT FNA(3)` before `20 DEF FNA(X)=X+1` | Error 18 | `4` |
| `DEF FNA(X)=X+1:PRINT FNA(3);X` | `4 0` | `4 3` |
| `DEF FNA%(X)=X:PRINT FNA%(1.8)` | `2` | `1.8` |
| `DEF FNX(A,B)=A+B:PRINT FNX(2)` | Error 2 | Error 5 |

This [Python regression case][regression] also fails here.
The binary prints 7 twice. MBASICC prints −1 twice.

```basic
10 X=7:DEF FNA(X)=SQR(X):ON ERROR GOTO 100
20 PRINT FNA(-1)
30 PRINT X:END
100 PRINT X:RESUME NEXT
```

**Proposed fix.** Register the function at `DEF FN`. Use a local scope for the parameters.
Restore the original variables on every exit, even if a parameter conversion fails.
Convert the result to the declared type. Keep separate definitions for `FNA` and `FNA$`, which already work here.

### DATA, READ and RESTORE

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| `DATA 123:READ A$:PRINT "[";A$;"]"` | `[123]` | `[]` |
| `DATA Red blue:READ A$:PRINT A$` | `Red blue` | Syntax error |
| `10 DATA blue`, `20 READ X:PRINT X` | Syntax error in 10 | `0` |
| `DATA 1:DATA 2:RESTORE 10:READ X:PRINT X` | `1` | `2` |
| `10 RESTORE 15`, `20 DATA 7`, `30 READ A:PRINT A` | Error 8 | `7` |
| `10 IF 0 THEN X=1:DATA 7`, `20 READ A:PRINT A` | `7` | Error 4 |

**Proposed fix.** Retain each field as text with its line number until `READ` selects a destination type.
Index the first field on each line. Check that a `RESTORE` line exists even when it contains no data.
Scan line starts and unquoted colons for `DATA`.
With `10 IF 0 THEN DATA 7` instead, both interpreters correctly report error 4.

## Names and syntax

The [keyword table][keywords] and [lexical rules][lexical] distinguish reserved words from words that have special meanings only in certain statements.
[The standalone parser][parser] deliberately omits some forms that the binary accepts.

| Input | 5.21 | MBASICC |
| --- | --- | --- |
| `AS=7:PRINT AS`, repeated with `ALL`, `BASE`, `OUTPUT`, `APPEND`, `HELP`, `TAB` and `SPC` | `7` for each | Syntax errors |
| `REMARK=7:PRINT REMARK` | `7` | Treats the line as a comment |
| `NAME$="X":PRINT NAME$` | Error 2 | `X` |
| A name of 41 letters followed by `=7:PRINT 1` | Error 2 | `1` |
| `PRINT TAB (3);"X"` | Reads array element `TAB(3)` and prints `0 X` | Moves to column 3 |
| `GO TO 20` or `GO SUB 30` with a valid target | Transfers control | Syntax error |
| `IF 1,THEN PRINT 8` or `IF 1,GOTO 20` | Accepts the comma | Syntax error |
| `PRINT 1=<2;2=>1` or `PRINT 2<=>1` | True for each | Syntax error |
| `PRINT 1+NOT 0` | `0` | Syntax error |
| `PRINT .` | `0` | Lexer error |
| `PRINT 1 2` | `12` | Two values |
| `PRINT 1E2#` | `100`, then error 2 | `100` without an error |
| `RETURN 10` without a subroutine | Error 2 | Error 3 |
| `10 GOTO 30`, `20 PRINT *`, `30 PRINT 3` | `3` | Syntax error before execution |

**Proposed fix.** Update [tokens.cpp](../src/tokens.cpp) and the scanner together.
Recognize `TAB(` and `SPC(` only with the adjacent parenthesis.
Keep `PRINT1`, `TOTAL` and names with periods intact.
Handle the alternate relations and branch forms in the parser.

Later, report a syntax error when execution reaches the invalid statement. Keep `--parse` available for a full syntax check.

### Function arguments and conversions

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| `PRINT LEN(STR$(7));VAL("&HFF");VAL("1 2")` | `2 255 12` | `3 0 1` |
| `PRINT HEX$(-1)` | `FFFF` | `FFFFFFFF` |
| `PRINT OCT$(-1)` | `177777` | `37777777777` |
| `PRINT CVI(MKI$(1.9))` | `2` | `1` |
| `PRINT CVI("A")` | Error 5 | `65` |
| `PRINT CHR$(65.8)` | `B` | `A` |
| `PRINT INSTR(0,"A","A")` | Error 5 | `1` |
| `PRINT LEFT$("ABC",256)` | Error 5 | `ABC` |
| `PRINT LEN(STRING$(1,""))` | Error 5 | `1` |
| `S$="AB":MID$(S$,3)="Z":PRINT S$` | Error 5 | `AB` |
| `PRINT SQR(4,5)` or `PRINT RND()` | Error 2 | Returns a value |
| `PRINT LEN(SPC(3))` | Error 2 | `3` |

Use the [function signatures][functions] for argument counts, types and limits.
Share the number scanner with `VAL`. Remove the final print space from `STR$`.
Check short `CVI`, `CVS` and `CVD` inputs before the copy, independently of the floating-point format.

## Reports and console I/O

### PRINT USING

| Statement | 5.21 | MBASICC |
| --- | --- | --- |
| `PRINT USING "#";"A"` | Error 13 | `0` |
| `PRINT USING "!";7` or `PRINT USING 1;2` | Error 13 | Aborts |
| `PRINT USING "#";` | Error 22 | Prints `#` |
| `PRINT USING "HELLO";7` | `HELLO`, then error 5 | `HELLO` without an error |
| `PRINT USING "A#B#";1;SQR(-1)` | `A1B`, then error 5 | Error without the prefix |
| `PRINT USING "A#";POS(0)` | `A2` | `A1` |
| `PRINT USING "&";"x";:PRINT "y"` | `xy` | Two lines |
| `PRINT USING "##.##";123.456` | `%123.46` | `123.46` |
| `PRINT USING "**$###.##";-12.5` | `**-$12.50` | `$*12.50` |
| `PRINT USING ".##";.4` | `.40` | `0.40` |
| `PRINT USING "###-";42` | A space after 42 | A plus sign after 42 |
| Numeric field of 25 number signs | Error 5 | Prints the value |
| `PRINT "PRE"; USING "##";1` | `PRE 1` | Syntax error |
| `PRINT #1,USING "(#)";1;2` | File contains `(1)(2)` before the line break | Only `(1)` |

**Proposed fix.** Share a [format scanner][formats] between `exec_print_using` and `exec_lprint_using`.
Emit literal text before evaluation of each field. Check the value type and update the column immediately.

Reuse the format until the scanner consumes all values. Stop before the next unused field.
Test the sign, currency, padding, overflow mark and 24-position limit separately.

### Other output and input

| Test | 5.21 | MBASICC |
| --- | --- | --- |
| `PRINT "X";POS(0)` | `X 2` | `X 1` |
| `PRINT "A""B"` | `AB` | `A B` |
| `PRINT "A";SPC(2):PRINT "B"` | `A  B` | `B` starts a new line |
| `PRINT "ABCDE";TAB(2);"X"` | `X` in column 2 of the next line | `X` on the same line |
| `WIDTH 5:PRINT "ABCDEFG"` | `ABCDE` and `FG` | One line. Formatted output also ignores the width. |
| `WRITE "A";2` | `"A",2` | Syntax error |
| `INPUT "Q",A` with response `7` | Prompt `Q` | Prompt `Q? ` |
| `INPUT "Q";A` with response `BAD` | `?Redo from start` | Accepts 0 |
| `LINE INPUT;"Q";A$:PRINT POS(0);A$` with response `A,B` | Column 5 and `A,B` | Syntax error |
| Direct `TRON` before `RUN` | Line numbers in brackets | No trace. Stored `TRON` traces each statement on a separate line. |

Use a common output path for column changes, tabs, width and the final line break.
In [console_io.cpp](../src/console_io.cpp), `ConsoleIO::print` counts columns but does not wrap.
Use separate numeric text rules for `PRINT`, `WRITE` and `STR$`.
Share the quoted-field reader with console `INPUT`. Preserve the prompt separator and the initial semicolon as separate options.

## Differences to keep or defer

### Numeric representation

Keep host IEEE arithmetic and existing data files. 5.21 uses [Microsoft Binary Format][numbers] (MBF) for floating-point values.
The C++ conversion functions copy the native representation. These are the bytes on the test host.

| Value | 5.21 | MBASICC |
| --- | --- | --- |
| `MKI$(-2)` | `FE FF` | `FE FF` |
| `MKS$(1.5)` | `00 00 40 81` | `00 00 C0 3F` |
| `MKD$(1.5)` | `00 00 00 00 00 00 40 81` | `00 00 00 00 00 00 F8 3F` |

The specification example writes and reads its own data. That test can pass even when the files differ.
For data exchange with 5.21, offer an explicit MBF option and test both directions.
The records contain no format tag. Keep the precision of host math functions and allow differences in the last digits.

### Host facilities

| Area | Difference and recommendation |
| --- | --- |
| Files | Keep host paths, LF output on macOS, append mode and file numbers 1–15. The binary defaults to 1–3 and rejects `OPEN "A"`. Offer CR LF output only for interchange. |
| Source | Keep source case and the original spelling in ASCII listings. The binary expands tokens. Keep the 255-character prompt check. Extend that check to file input for compatibility. |
| Directory | Direct `FILES` defaults to `*.bas` here. The binary lists all extensions. Use file name matching in the host file API and accept an explicit BASIC filter. |
| Extensions | Retain `CLS`, `DATE$`, `TIME$`, `TIMER` and `ENVIRON$` where they do not hide valid 5.21 names. |
| Memory and ports | Keep the host memory model. `FRE` returns 32767. `PEEK` and `INP` return zero. `POKE`, `OUT` and `WAIT` do no device I/O. Document unsupported machine calls. The reference build has no cassette commands. |
| Terminal and printer | The default `INKEY$` always returns the empty string. `LPRINT` and `LLIST` use standard output. `LPOS` returns 0. Consider keyboard input and a separate printer stream if needed. Accept `NULL n` without terminal delays. |
| Random numbers | The binary starts with `.245121 .245121 .305003` for `RND;RND(0);RND(1)`. The original C++ revision used the host clock. See the [new sequence and reset rules](#random-numbers-and-logarithms). |

## Reproduce the comparison

The [comparison script](../tests/compare_521.py) runs each program with the file runner, the prompt and the original interpreter.
It needs Python 3, the `mbasic2025` checkout and an executable `cpmemu`.
It uses a new temporary directory per run. It supplies `PART2.BAS` for `CHAIN` and skips the two saved-file examples.

From the MBASICC root, run these commands with the three repositories in the same parent directory.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
python3 tests/compare_521.py build/mbasicc ../mbasic2025 ../cpmemu/src/cpmemu --math
```

The current build gives 19 matches. The original build gave 11 matches, five output differences and three errors.
The `--math` option adds the 20,000 numeric checks for each entry point.
The script returns status 1 if any comparison fails.
The script uses the local specification, so a later revision can change the cases.

To check the prompt, run the next two commands from the same directory.

```sh
printf '%s\n' '10 PRINT 2^3^2;-2^2' RUN '' '' '' '' SYSTEM SYSTEM |
    ../cpmemu/src/cpmemu ../mbasic2025/mbasic_521/com/mbasic.com
printf '%s\n' '10 PRINT 2^3^2;-2^2' RUN SYSTEM | build/mbasicc
```

The blank lines allow the original interpreter to poll the console.
Both interpreters now print 64 and −4.

[math521]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/mbasic_521/mbasic_src/f4.mac

[seed521]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/mbasic_521/mbasic_src/bintrp.mac

[val521]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/mbasic_521/mbasic_src/bistrs.mac

[pyrnd]: https://github.com/avwohl/mbasic/blob/c1340c432da413a7c9ca9a42b9835f5e03ae35a0/src/mbasic_rnd.py

[cpp]: https://github.com/avwohl/mbasicc/tree/d411b5c82706fcd6628f4de4a60387e65e98accc

[python]: https://github.com/avwohl/mbasic/commit/c1340c432da413a7c9ca9a42b9835f5e03ae35a0

[review]: https://github.com/avwohl/mbasic/blob/c1340c432da413a7c9ca9a42b9835f5e03ae35a0/docs/dev/MBASIC_521_INTERPRETER_REVIEW.md

[regression]: https://github.com/avwohl/mbasic/blob/c1340c432da413a7c9ca9a42b9835f5e03ae35a0/tests/regression/integration/test_mbasic_521_review.py

[fixtures]: https://github.com/avwohl/mbasic/tree/c1340c432da413a7c9ca9a42b9835f5e03ae35a0/basic/dev/tests_with_results

[spec]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/index.md

[binary]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/mbasic_521/com/mbasic.com

[suite]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/parser/test_mbasic521.py

[files]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/files.md

[transfer]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/files.md#program-transfer

[chain]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/files.md#chain-and-common

[records]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/files.md#random-records

[grammar]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/grammar.md

[numbers]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/numbers.md

[formats]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/print-using.md

[statements]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/statements.md

[management]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/statements.md#program-management

[control]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/statements.md#error-control

[loops]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/statements.md#loops

[declarations]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/statements.md#variables-and-declarations

[lexical]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/lexical.md

[functions]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/functions.md

[errors]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/errors.md

[keywords]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/keywords.md

[tokens]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/tokens.md

[protected]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/protected.md

[parser]: https://github.com/avwohl/mbasic2025/blob/607067fc66de3d5aaf0b372bf01bb0347c4ad06e/docs/parser.md
