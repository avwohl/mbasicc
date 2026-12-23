# MBASIC 5.21 Feature Reference

Back to the [README](../README.md).

## Implementation Status

The tables list the forms that MBASICC supports.
See the [compatibility review](mbasic-521-review.md#results-after-the-fixes) for tests and [remaining differences](mbasic-521-review.md#differences-after-the-fixes).

### Files and numbers

- `SAVE` and `SAVE "file",A` write an ASCII listing. MBASICC adds `.bas` if the program name has no extension.
- `SAVE "file",P` and program files with a binary header of `FF` or `FE` give error 54.
- `LOAD`, `MERGE`, `CHAIN` and `RUN` read numbered ASCII lines. A failed read leaves the old listing intact.
- A random file has a default record length of 128 bytes. `FIELD` can describe all or part of the buffer.
- Single and double precision use IEEE storage. `MKS$`, `MKD$`, `CVS` and `CVD` use the host format.

### Hardware limits

MBASICC does not emulate CP/M memory, ports or machine code calls.
MBASIC 5.21 for CP/M has no cassette commands.

## Interactive Commands

| Command | Description |
|---------|-------------|
| `NEW` | Clear program from memory |
| `RUN` | Execute program |
| `LIST [n[-m]]` | List program lines |
| `LOAD "file"` | Load program from file |
| `SAVE "file"` | Save program to file |
| `FILES [pattern]` | List all files or the names that match a pattern |
| `AUTO [start[,step]]` | Auto line numbering mode |
| `EDIT line` | Edit a program line |
| `DELETE line[-line]` | Delete a range. The last line must exist. |
| `RENUM [new[,old[,inc]]]` | Renumber program lines |
| `CONT` | Continue after STOP |
| `TRON` / `TROFF` | Enable/disable trace mode |
| `SYSTEM` / `QUIT` | Exit interpreter |

## Commands (REPL/Direct Mode)

### General Commands
| Command | Status | Description |
|---------|--------|-------------|
| `AUTO [line][,increment]` | Implemented | Auto-generate line numbers |
| `CONT` | Implemented | Continue with the statement after STOP |
| `DELETE [line][-line]` | Implemented | Delete a range. The last line must exist. |
| `EDIT line` | Host editor | Edit the line with the host line editor |
| `LIST [line][-[line]]` | Implemented | List program lines. A period selects the current line. |
| `LLIST [line][-[line]]` | [Partial](mbasic-521-review.md#host-facilities) | List on standard output |
| `NEW` | Implemented | Clear memory and all variables |
| `RENUM [[new][,[old][,inc]]]` | Implemented | Renumber program lines |
| `RUN [line]` | Implemented | Run from the start or the specified line |
| `RUN filename[,R]` | Implemented | Load and run from disk |
| `TRON` | Implemented | Enable trace mode |
| `TROFF` | Implemented | Disable trace mode |

### File Management Commands
| Command | Status | Description |
|---------|--------|-------------|
| `FILES [pattern]` | Host file system | List all files or apply a file name pattern |
| `KILL filename` | Implemented | Delete disk file |
| `LOAD filename[,R]` | Implemented | Load ASCII source. Add `,R` to run it. |
| `MERGE filename` | Implemented | Merge ASCII program lines from disk |
| `NAME old AS new` | Implemented | Rename a file. An existing destination gives error 58. |
| `RESET` | Implemented | Close all files |
| `SAVE filename[,A]` | ASCII only | Save the current listing. The `,P` option gives error 54. |
| `SYSTEM` | Implemented | Exit interpreter |

---

## Statements

### Program Flow Control
| Statement | Status | Description |
|-----------|--------|-------------|
| `CHAIN [MERGE] file[,...]` | Implemented | Transfer control to another ASCII program |
| `END` | Implemented | End execution and close files |
| `FOR var=start TO end [STEP n]` | Implemented | Begin loop |
| `GOSUB line` | Implemented | Call subroutine |
| `GOTO line` | Implemented | Unconditional branch |
| `IF...THEN...ELSE` | Implemented | Conditional execution |
| `NEXT [var[,var...]]` | Implemented | End loop |
| `ON expr GOTO line-list` | Implemented | Computed GOTO |
| `ON expr GOSUB line-list` | Implemented | Computed GOSUB |
| `ON ERROR GOTO line` | Implemented | Enable error trapping |
| `RESUME [0\|NEXT\|line]` | Implemented | Continue after error |
| `RETURN` | Implemented | Return from subroutine |
| `STOP` | Implemented | Pause execution and keep files open |
| `WHILE...WEND` | Implemented | Loop while true |

### Data and Variables
| Statement | Status | Description |
|-----------|--------|-------------|
| `CLEAR` | Implemented | Clear variables, close files and continue with the next statement |
| `COMMON variable-list` | Implemented | Pass scalars and arrays to the next program |
| `DATA constant-list` | Implemented | Store data for READ |
| `DEF FN name[(params)]=expr` | Implemented | Define user function |
| `DEFDBL letter-range` | Implemented | Declare double precision |
| `DEFINT letter-range` | Implemented | Declare integer |
| `DEFSNG letter-range` | Implemented | Declare single precision |
| `DEFSTR letter-range` | Implemented | Declare string |
| `DIM array(subscripts)` | Implemented | Dimension arrays |
| `ERASE array-list` | Implemented | Remove arrays |
| `LET variable=expression` | Implemented | Assign value |
| `OPTION BASE n` | Implemented | Set array base (0 or 1) |
| `RANDOMIZE [seed]` | Implemented | Change the current sequence. Without a seed, ask for an integer from −32768 to 32767. |
| `READ variable-list` | Implemented | Read from DATA |
| `RESTORE [line]` | Implemented | Reset DATA pointer |
| `SWAP variable,variable` | Implemented | Exchange values |

### Input/Output
| Statement | Status | Description |
|-----------|--------|-------------|
| `CLS` | Implemented | Clear screen |
| `WIDTH n` | Implemented | Set the console width. The default is 80. A width of 255 disables automatic line breaks. |
| `NULL n` | Host terminal | Check the argument and omit the terminal delay. |
| `INPUT [;]["prompt";]var-list` | Implemented | Get user input |
| `LINE INPUT [;]["prompt";]str$` | Implemented | Input entire line |
| `PRINT [expr-list]` | Implemented | Output to terminal |
| `PRINT USING fmt;expr-list` | Implemented | Formatted output |
| `LPRINT [expr-list]` | [Partial](mbasic-521-review.md#host-facilities) | Write to standard output |
| `WRITE [expr-list]` | Implemented | Output with delimiters |

### File I/O
| Statement | Status | Description |
|-----------|--------|-------------|
| `CLOSE [[#]file-list]` | Implemented | Close files |
| `FIELD [#]file,width AS str...` | Implemented | Define fields in a random record |
| `GET [#]file[,record]` | Implemented | Read random record |
| `INPUT# file,var-list` | Implemented | Input from file |
| `LINE INPUT# file,str$` | Implemented | Read a line from a file |
| `LSET string=expression` | Implemented | Left-justify in field |
| `OPEN mode,[#]file,name[,len]` | Implemented | Open file |
| `PRINT# file,expr-list` | Implemented | Output to file |
| `PUT [#]file[,record]` | Implemented | Write random record |
| `RSET string=expression` | Implemented | Right-justify in field |
| `WRITE# file,expr-list` | Implemented | Write with delimiters |

---

## Functions

### Mathematical Functions
| Function | Description |
|----------|-------------|
| `ABS(x)` | Absolute value |
| `ATN(x)` | Arctangent (radians) |
| `COS(x)` | Cosine (radians) |
| `EXP(x)` | e^x |
| `FIX(x)` | Truncate to integer |
| `INT(x)` | Largest integer <= x |
| `LOG(x)` | Single-precision natural logarithm. A zero or negative argument gives error 5. |
| `RND[(x)]` | Next value in the 5.21 sequence. Zero repeats the last value. A negative argument starts a new sequence. |
| `SGN(x)` | Sign (-1, 0, 1) |
| `SIN(x)` | Sine (radians) |
| `SQR(x)` | Square root |
| `TAN(x)` | Tangent (radians) |

Each session has its own [random number sequence](mbasic-521-review.md#random-numbers-and-logarithms).
`RUN` and `CLEAR` restore the initial state. `STOP` and `CONT` preserve the state.
`RANDOMIZE` changes part of the current state. The same seed can give different results on successive calls.

### Type Conversion Functions
| Function | Description |
|----------|-------------|
| `CDBL(x)` | Convert to double |
| `CINT(x)` | Round to the nearest integer. A half rounds away from zero. |
| `CSNG(x)` | Convert to single |
| `CVD(str)` | 8-byte string to double |
| `CVI(str)` | 2-byte string to integer |
| `CVS(str)` | 4-byte string to single |
| `MKD$(dbl)` | Double to 8-byte string |
| `MKI$(int)` | Integer to 2-byte string |
| `MKS$(sng)` | Single to 4-byte string |

### String Functions
| Function | Description |
|----------|-------------|
| `ASC(str)` | ASCII code of first char |
| `CHR$(code)` | Character from ASCII code |
| `HEX$(n)` | Hexadecimal string |
| `INSTR([start,]s1,s2)` | Find substring position |
| `LEFT$(str,n)` | Leftmost n characters |
| `LEN(str)` | Length of string |
| `MID$(str,start[,len])` | Substring |
| `OCT$(n)` | Octal string |
| `RIGHT$(str,n)` | Rightmost n characters |
| `SPACE$(n)` | String of n spaces |
| `SPC(n)` | Print n spaces in a print list |
| `STR$(n)` | Convert number to string |
| `STRING$(n,char)` | Repeated character string |
| `TAB(column)` | Move to a column in a print list |
| `VAL(str)` | Read a number from the start of a string. Decimal input defaults to double precision. |

### System Functions
| Function | Description |
|----------|-------------|
| `DATE$` | Current date (MM-DD-YYYY) |
| `EOF(file)` | Test for end of file |
| `ENVIRON$(name)` | Environment variable value |
| `ERL` | Line number of last error |
| `ERR` | Error code of last error |
| `FRE(x)` | Free memory (stub) |
| `INKEY$` | Empty string with the default console |
| `INPUT$(n[,#file])` | Read n characters |
| `LOC(file)` | Logical record number for random access or block count for sequential I/O |
| `LOF(file)` | Number of 128-byte blocks. Excludes partial output blocks until close. |
| `LPOS(x)` | Always 0 |
| `POS(x)` | Current cursor column |
| `TIME$` | Current time (HH:MM:SS) |
| `TIMER` | Seconds since midnight |

---

## Operators

| Operator | Description | Precedence |
|----------|-------------|------------|
| `^` | Exponentiation from left to right | Highest |
| `-` (unary) | Negation | |
| `*`, `/` | Multiply, Divide | |
| `\` | Integer division | |
| `MOD` | Modulus | |
| `+`, `-` | Add, Subtract | |
| `=`, `<>`, `<`, `>`, `<=`, `>=` | Comparison | |
| `NOT` | Bitwise NOT | |
| `AND` | Bitwise AND | |
| `OR` | Bitwise OR | |
| `XOR` | Bitwise XOR | |
| `EQV` | Equivalence | |
| `IMP` | Implication | Lowest |

---

## Error Codes

| Code | Name | Description |
|------|------|-------------|
| 1 | NF | NEXT without FOR |
| 2 | SN | Syntax error |
| 3 | RG | RETURN without GOSUB |
| 4 | OD | Out of DATA |
| 5 | FC | Illegal function call |
| 6 | OV | Overflow |
| 7 | OM | Out of memory |
| 8 | UL | Undefined line number |
| 9 | BS | Subscript out of range |
| 10 | DD | Duplicate Definition |
| 11 | /0 | Division by zero |
| 12 | ID | Illegal direct |
| 13 | TM | Type mismatch |
| 14 | — | Out of string space |
| 15 | LS | String too long |
| 16 | — | String formula too complex |
| 17 | CN | Can't continue |
| 18 | UF | Undefined user function |
| 19 | NR | No RESUME |
| 20 | RE | RESUME without error |
| 21 | — | Unprintable error |
| 22 | — | Missing operand |
| 23 | — | Line buffer overflow |
| 26 | — | FOR Without NEXT |
| 29 | — | WHILE without WEND |
| 30 | — | WEND without WHILE |
| 50 | — | FIELD overflow |
| 51 | — | Internal error |
| 52 | BN | Bad file number |
| 53 | FF | File not found |
| 54 | BM | Bad file mode |
| 55 | AO | File already open |
| 57 | IO | Disk I/O error |
| 58 | — | File already exists |
| 61 | — | Disk full |
| 62 | IE | Input past end |
| 63 | — | Bad record number |
| 64 | BF | Bad file name |
| 66 | — | Direct statement in file |
| 67 | — | Too many files |
