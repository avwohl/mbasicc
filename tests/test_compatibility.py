"""MBASIC 5.21 regression tests for the file runner and the prompt."""

from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest


EXECUTABLE = Path(__file__).resolve().parents[1] / "mbasicc"


class CompatibilityTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.target = self.folder / "P.bas"
        self.data = self.folder / "F.DAT"

    def invoke(self, *args, stdin="", status=0):
        result = subprocess.run(
            [EXECUTABLE, *args], input=stdin.encode("ascii"), cwd=self.folder,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=5,
        )
        output = result.stdout.decode("latin1").replace("\r\n", "\n")
        self.assertEqual(result.returncode, status, output)
        return output

    def prompt(self, commands):
        text = self.invoke(stdin=commands + "\nSYSTEM\n")
        _, banner, output = text.partition("\n\n")
        self.assertTrue(banner, text)
        return output.replace("Ok\n", "")

    def program(self, source, expected, *, stdin="", status=0):
        (self.folder / "main.bas").write_text(source + "\n", encoding="ascii")
        actual = self.invoke("main.bas", stdin=stdin, status=status)
        self.assertEqual(actual, expected, source)

    def test_failed_edits_leave_source_intact(self):
        lines = "10 PRINT 1\n20 PRINT 2"
        for command in ("DELETE", "DELETE 10-", "DELETE 10-15", "DELETE 15", "DELETE 10+5",
                        "DELETE 10.5", "DELETE 10-20,30", "RENUM 100,,0", "RENUM 10,20",
                        "RENUM 65520,,20", "10 PRINT -32768%", "10 PRINT &H10000"):
            with self.subTest(command=command):
                output = self.prompt(f"{lines}\n{command}\nLIST")
                self.assertTrue(output.startswith("?"), output)
                self.assertEqual(output.partition("\n")[2], lines + "\n")
        self.assertEqual(self.prompt(lines + "\nDELETE 15-20\nLIST"), "10 PRINT 1\n")
        self.assertEqual(self.prompt(lines + "\nLIST .\nDELETE .\nLIST"), "20 PRINT 2\n10 PRINT 1\n")

    def test_renumber_only_changes_targets(self):
        source = ('10 PRINT "GOTO 20":DATA GOTO 20:REM GOTO 20\n'
                  '20 IF 1 THEN GOTO 10\n30 ON X GOSUB 10,20')
        expected = ('100 PRINT "GOTO 20":DATA GOTO 20:REM GOTO 20\n'
                    '110 IF 1 THEN GOTO 100\n120 ON X GOSUB 100,110\n')
        self.assertEqual(self.prompt(source + "\nRENUM 100\nLIST"), expected)

    def test_rename_keeps_both_files(self):
        self.target.write_bytes(b"old")
        self.data.write_bytes(b"new")
        statement = 'NAME "P.bas" AS "F.DAT"'
        self.program("10 " + statement, "?File already exists in 10\n", status=1)
        self.assertEqual(self.prompt(statement), "?File already exists\n")
        self.assertEqual(self.target.read_bytes(), b"old")
        self.assertEqual(self.data.read_bytes(), b"new")
        self.program('10 NAME "F.DAT" AS "G.DAT"', "")
        self.assertEqual((self.folder / "G.DAT").read_bytes(), b"new")
        self.assertFalse(self.data.exists())

    def test_unsupported_program_formats(self):
        for header in (b"\xfe", b"\xff"):
            image = header + b"\x00\x00\x1a"
            self.target.write_bytes(image)
            for command in ('LOAD "P"', 'RUN "P"', 'MERGE "P"', 'CHAIN MERGE "P",,DELETE 10-10',
                            'SAVE "P",A'):
                with self.subTest(header=header, command=command):
                    self.assertEqual(self.prompt(f"10 PRINT 1\n{command}\nLIST"),
                                     "?Bad file mode\n10 PRINT 1\n")
                    self.assertEqual(self.target.read_bytes(), image)
        self.assertEqual(self.prompt('10 PRINT 7\nSAVE "LOCK",P'), "?Bad file mode\n")
        self.assertEqual(list(self.folder.iterdir()), [self.target])

    def test_ascii_reader_and_writer(self):
        self.assertEqual(self.prompt('10 PRINT 7\nSAVE "P",A\nNEW\nLOAD "P",R'), " 7 \n")
        self.assertEqual(self.target.read_text(), "10 PRINT 7\n")
        self.target.write_bytes(b"10 PRINT 7\r\n\x1a20 PRINT 2\r\n")
        self.assertEqual(self.prompt('LOAD "P"\nLIST'), "10 PRINT 7\n")
        self.target.write_text("30 PRINT 3\nPRINT 4\n50 PRINT 5\n")
        for command in ("LOAD", "MERGE"):
            self.assertEqual(self.prompt(f'10 PRINT 1\n{command} "P"\nLIST'),
                             "?Direct statement in file\n10 PRINT 1\n")
        self.program("10 PRINT 1:PRINT 2\n10 PRINT 3\n20 PRINT 4", " 3 \n 4 \n")
        self.program("30 DATA 3\n10 READ X:PRINT X\n20 DATA 2", " 2 \n")
        self.program("10 REM " + "A"*249, "?Line buffer overflow\n", status=1)

    def test_stop_and_continuation(self):
        stopped = "10 A=7:STOP:PRINT A\nRUN\n"
        self.assertEqual(self.prompt(stopped + "PRINT A\nA=9\nCONT"), "Break in 10\n 7 \n 9 \n")
        for edit in ("CLEAR", "DELETE 10", "20 PRINT 2", "NEW"):
            self.assertEqual(self.prompt(stopped + edit + "\nCONT"), "Break in 10\n?Can't continue\n")
        for edit in ("DELETE 10-15", 'LOAD "MISSING"', "10 PRINT 40000%"):
            self.assertTrue(self.prompt(stopped + edit + "\nCONT").endswith("\n 7 \n"))
        self.assertEqual(self.prompt("10 STOP\n20 RUN 40\n30 PRINT 30\n40 PRINT 40\nRUN\nCONT"),
                         "Break in 10\n 40 \n")

    def test_session_state(self):
        self.assertEqual(self.prompt("A=7\nPRINT A\nCLEAR\nPRINT A"), " 7 \n 0 \n")
        self.assertEqual(self.prompt("10 A=7:END\nRUN\nPRINT A"), " 7 \n")
        self.assertEqual(self.prompt("10 SYSTEM\nRUN\nPRINT 8"), "")
        self.assertEqual(self.prompt("10 PRINT 1\n20 PRINT 2\nRUN 20"), " 2 \n")
        self.assertEqual(self.prompt("10 PRINT 1\nTRON\nRUN"), "[10] 1 \n")
        self.assertEqual(self.prompt("PRINT LEN(1)\nDEF FNA(X)=X\nPRINT 4"),
                         "?Type mismatch\n?Illegal direct\n 4 \n")

    def test_end_and_stop_channels(self):
        for tail, expected in [(":END", "?Bad file number\n"), (":STOP", "Break in 10\n 0 \n"),
                               ("", " 0 \n")]:
            self.assertEqual(self.prompt(f'10 OPEN "O",1,"F.DAT"{tail}\nRUN\nPRINT LOC(1)'), expected)

    def test_error_handler_exit(self):
        first = "10 ON ERROR GOTO 100\n20 ERROR 5\n30 END\n100 "
        self.program(first + "PRINT ERR;ERL:END", " 5  20 \n")
        self.program(first + "PRINT ERR;ERL", " 5  20 \n?No RESUME in 100\n", status=1)
        self.program(first + "ERROR 6", "?Overflow in 100\n", status=1)
        self.program(first + "ON ERROR GOTO 0", "?Illegal function call in 20\n", status=1)
        self.program("10 ON ERROR GOTO 200:PRINT 7", "?Undefined line number in 10\n", status=1)
        self.program("10 ERROR 200", "?Unprintable error in 10\n", status=1)

    def test_error_position_and_retry(self):
        self.program("10 ON ERROR GOTO 100\n20 IF 1 THEN ERROR 5:PRINT 2\n30 END\n"
                     "100 PRINT ERR;ERL:RESUME NEXT", " 5  20 \n 2 \n")
        self.program("10 ON ERROR GOTO 100\n20 IF X=0 THEN ERROR 5\n30 PRINT X;ERR;ERL:END\n"
                     "100 X=1:RESUME 0", " 1  0  20 \n")
        self.program("10 ON ERROR GOTO 100\n20 IF 1 THEN PRINT 8:Y=1/X\n30 PRINT Y:END\n"
                     "100 X=1:RESUME", " 8 \n 1 \n")
        for number in (0, 32768, 40000, 65529):
            if number == 0:
                self.program("0 ON ERROR GOTO 100:ERROR 5\n100 PRINT ERR;ERL:END", " 5  0 \n")
            else:
                self.program(f"10 ON ERROR GOTO 100:GOTO {number}\n100 PRINT ERR;ERL:END\n"
                             f"{number} ERROR 5", f" 5  {number} \n")

    def test_failed_transfers_reach_the_handler(self):
        for action in ('RUN "X"', 'LOAD "X"', 'LOAD "X",R', 'MERGE "X"', 'CHAIN "X"'):
            with self.subTest(action=action):
                self.program(f"10 ON ERROR GOTO 100\n20 {action}\n30 PRINT 3:END\n"
                             "100 PRINT ERR;ERL:RESUME NEXT", " 53  20 \n 3 \n")
        self.program("10 ON ERROR GOTO 100\n20 DELETE 10-15\n30 END\n100 PRINT ERR;ERL:END",
                     " 5  20 \n")
        self.program("10 PRINT 10\n20 DELETE 10\n30 PRINT 30", " 10 \n")

    def test_transfers_replace_the_caller(self):
        self.target.write_text("100 PRINT 7\n")
        for action in ('RUN "P"', 'RUN "P",R', 'LOAD "P",R', 'CHAIN "P"'):
            self.program(f"10 PRINT 10\n20 {action}\n30 PRINT 30", " 10 \n 7 \n")
        for action in ('LOAD "P"', 'MERGE "P"'):
            self.program(f"10 PRINT 10\n20 {action}\n30 PRINT 30", " 10 \n")
        for action in ('LOAD "P"X', 'RUN "P"X', 'MERGE "P"X', 'CHAIN "P"X'):
            result = self.prompt(f"10 PRINT 1\n{action}\nLIST")
            self.assertTrue(result.startswith("?Syntax error"), result)
            self.assertTrue(result.endswith("\n10 PRINT 1\n"), result)
        self.program("10 PRINT 10\n20 RUN 40\n30 END\n40 PRINT 40", " 10 \n 40 \n")
        self.assertEqual(self.prompt('10 PRINT 1\nMERGE "P"\nLIST'), "10 PRINT 1\n100 PRINT 7\n")

    def test_common_and_chain(self):
        self.target.write_text("100 PRINT A(1);A;A%;N\n")
        start = "10 DIM A(2):A(1)=7:A=5:A%=8:N=6\n"
        self.program(start + '20 CHAIN "P"\n30 COMMON A(),A%', " 7  0  8  0 \n")
        self.program(start + '20 CHAIN "P",,ALL', " 7  5  8  6 \n")
        self.program(start + '20 CHAIN MERGE "P",100,ALL,DELETE 10-10', " 7  5  8  6 \n")
        self.program('10 ON ERROR GOTO 100\n20 COMMON N\n30 CHAIN "P"\n40 END\n'
                     '100 PRINT ERR;ERL:RESUME NEXT', " 5  20 \n")
        self.program('10 N=7:COMMON N\n20 COMMON N!\n30 CHAIN "P"',
                     "?Illegal function call in 20\n", status=1)

    def test_chain_array_base(self):
        self.target.write_text("100 PRINT A(0);A(1);A(2)\n")
        source = "10 OPTION BASE 1:DIM A(2):A(1)=41:A(2)=42\n20 COMMON A():CHAIN "
        self.program(source + '"P"', " 41  42 \n?Subscript out of range in 100\n", status=1)
        self.target.write_text("100 PRINT A(1);A(2);LOC(1)\n")
        self.program('5 OPEN "O",1,"F.DAT"\n' + source + 'MERGE "P",100', " 41  42  0 \n")

    def test_control_flow(self):
        self.program("10 IF 1 THEN GO SUB 30:PRINT 2\n20 END\n30 PRINT 3:RETURN", " 3 \n 2 \n")
        self.program("10 IF 1,THEN GO TO 30:PRINT 2\n20 END\n30 PRINT 3", " 3 \n")
        self.program("10 IF 0 THEN 30:PRINT 2 ELSE PRINT 4\n20 END\n30 PRINT 9", " 4 \n")
        self.program("10 IF 0 GOTO 30:PRINT 2\n20 END\n30 PRINT 9", "")
        self.program("10 FOR I=1 TO 2:FOR J=1 TO 2:PRINT I;J:NEXT J,I",
                     " 1  1 \n 1  2 \n 2  1 \n 2  2 \n")
        self.program("10 FOR I=3 TO 1:FOR J=1 TO 2:NEXT J:NEXT I:PRINT 1", " 1 \n")
        self.program("10 FOR I%=1 TO 2.8:PRINT I%;:NEXT", " 1  2  3 ")
        self.program("10 ON 1.8 GOTO 20,30\n20 END\n30 X=1:CLEAR:PRINT X", " 0 \n")

    def test_types_and_functions(self):
        self.program("10 GOTO 30\n20 DEFINT I\n30 I=2.5:PRINT I:DEFINT I:I=2.5:PRINT I;I!",
                     " 2.5 \n 3  2.5 \n")
        self.program("10 A=1:A(1.9)=4:PRINT A!;A!(2):DEFSTR X:X=\"Yes\":PRINT X", " 1  4 \nYes\n")
        self.program("10 DEF FNA%(X)=X:PRINT FNA%(1.8);X", " 2  0 \n")
        self.program("10 PRINT FNA(2)\n20 DEF FNA(X)=X", "?Undefined user function in 10\n", status=1)
        for body, args in (("SQR(X)", "-1,2"), ("X", "1,40000")):
            self.program(f"10 X=7:DEF FNA(X,Y%)={body}:ON ERROR GOTO 100\n20 PRINT FNA({args})\n"
                         "30 PRINT X:END\n100 PRINT X:RESUME NEXT", " 7 \n 7 \n")

    def test_data_and_restore(self):
        self.program('10 DATA 123,Red blue,"U,V",1:READ A$,B$,C$,N:PRINT A$;"|";B$;"|";C$;N',
                     "123|Red blue|U,V 1 \n")
        self.program("10 IF 0 THEN X=1:DATA 7:DATA 8\n20 READ A:RESTORE 10:READ B:PRINT A;B", " 7  7 \n")
        self.program("10 DATA blue\n20 READ X", "?Syntax error in 10\n", status=1)
        self.program("10 RESTORE 15\n20 DATA 7", "?Undefined line number in 10\n", status=1)

    def test_syntax(self):
        names = "AS ALL BASE OUTPUT APPEND HELP REMARK TAB SPC".split()
        self.program("\n".join(f"{i} {name}=7:PRINT {name}" for i, name in enumerate(names, 1)),
                     " 7 \n"*len(names))
        self.program('10 DIM A[2]:A[1]=4:PRINT A[1]:PRINT "abc', " 4 \nabc\n")
        self.program("10 GOTO 30\n20 PRINT *\n30 PRINT 3:END:PRINT *", " 3 \n")
        self.assertIn("Syntax error", self.invoke("--parse", "main.bas", status=1))
        self.program("10 PRINT 1=<2;2=>1;2<=>1;1+NOT 0;.;1 2;1. 2 3", "-1 -1 -1  0  0  12  1.23 \n")
        self.program("10 ON ERROR GOTO 20:PRINT 1E2#\n20 PRINT ERR:END", " 100  2 \n")

    def test_numeric_conversions(self):
        self.program("10 PRINT 2^+3^2", " 64 \n")
        self.program("10 PRINT 2^3^2;-2^2;2^-2;2^-2^2;1D3;1D-2", " 64 -4  .25  .0625  1000  .01 \n")
        self.program("10 PRINT &HFFFF;&177777;&H8000;CINT(-2.5);2.5%;1.9%*10", "-1 -1 -32768 -3  3  20 \n")
        self.program(r"10 PRINT 2.9\1.1;5.5 MOD 2;2.9 AND 1;NOT 1.8", " 3  0  1 -3 \n")
        self.program('10 PRINT "A"<"B";"B"<>"A";1000000=1000001;1000000<1000001', "-1 -1  0 -1 \n")
        self.program('10 PRINT LEN(STR$(7));VAL("&HFF");VAL("1 2");CVI(MKI$(1.9))', " 2  255  12  2 \n")
        self.program("10 PRINT 78.53975;1.23E-6;1E-7;12345678E0", " 78.5398  1.23E-06  .0000001  12345678 \n")
        self.program("10 PRINT 1/0;2", "Division by zero\n 1.70141E+38  2 \n")

    def test_decimal_precision(self):
        self.program('10 PRINT CDBL(3.14);CDBL(VAL("3.14"));VAL("1")/3',
                     " 3.139999866485596  3.14  .3333333333333333 \n")
        self.program('10 A=VAL("99.99"):PRINT A=99.99;CDBL(A);CDBL(99.99)',
                     " 0  99.98999786376953  99.99000549316406 \n")
        self.program('10 PRINT LOG(1.00001);LOG(100001E-5);LOG(VAL("1.00001!"));1E-39',
                     " 9.79161E-06  9.79161E-06  9.79161E-06  0 \n")
        both = " 9.79161E-06  9.91555E-06 \n"
        self.program("10 DATA 1.00001,1.00001:READ X,X#:PRINT LOG(X);LOG(X#)", both)
        self.program("10 INPUT X,X#:PRINT LOG(X);LOG(X#)", "? " + both, stdin="1.00001,1.00001\n")
        self.data.write_bytes(b"1.00001,1.00001\r\n")
        self.program('10 OPEN "I",1,"F.DAT":INPUT #1,X,X#:PRINT LOG(X);LOG(X#)', both)

    def test_rnd_sequence(self):
        self.program("10 PRINT RND(0);RND;RND(0);RND(1);RND(5)",
                     " .811635  .245121  .245121  .305003  .311866 \n")
        self.program("10 PRINT RND(-1);RND;RND(-2);RND;RND(-1000);RND",
                     " .308601  .498871  .308601  .498871  .308609  .99498 \n")
        self.program("10 PRINT RND:CLEAR:PRINT RND(0);RND", " .245121 \n .811635  .245121 \n")
        self.assertEqual(self.prompt("10 PRINT RND:STOP:PRINT RND\nRUN\nCONT\nRUN"),
                         " .245121 \nBreak in 10\n .305003 \n .245121 \nBreak in 10\n")

    def test_randomize(self):
        self.program("10 RANDOMIZE 42:PRINT RND(0);RND;RND;RND\n"
                     "20 RANDOMIZE 42:PRINT RND(0);RND;RND;RND",
                     " .841514  .270013  .722112  .992766 \n .106684  .681987  .870682  .121608 \n")
        self.program("10 RANDOMIZE -32768:PRINT RND(0);RND:RANDOMIZE 32767:PRINT RND(0);RND",
                     " .594192  .950834 \n .651799  .380932 \n")
        self.program("10 RANDOMIZE 2.5:PRINT RND(0);RND", " .828651  .88598 \n")
        prompt = "Random number seed (-32768 to 32767)? "
        self.program("10 RANDOMIZE:PRINT RND(0);RND;RND", 2 * prompt + " .0123667  .0434961  .930039 \n",
                     stdin="bad\n7\n")
        self.program("10 RANDOMIZE", prompt + "?Input past end in 10\n", status=1)

    def test_math_single_precision(self):
        # Compare the numbers before PRINT rounds them to six digits.
        self.program('10 OPEN "O",1,"F.DAT"\n'
                     '20 FOR I%=1 TO 350:PRINT #1,MKS$(RND);MKS$(LOG(I%));:NEXT I%\n30 CLOSE', "")
        pairs = list(struct.iter_unpack("=ff", self.data.read_bytes()))
        self.assertEqual(len(pairs), 350)
        self.assertEqual([pairs[i-1][0] for i in (170, 171, 172, 341, 342, 343)],
                         [0.30103448033332825, 0.5494452714920044, 0.06261692196130753,
                          0.6345192790031433, 0.32633230090141296, 0.9243083596229553])
        self.assertEqual([pairs[i-1][1] for i in (1, 5, 7, 19)],
                         [0.0, 1.6094378232955933, 1.9459102153778076, 2.944439172744751])

    def test_trappable_errors(self):
        cases = {
            2: ("PRINT SQR(4,5)", "PRINT RND()", "PRINT LEN(SPC(3))", 'NAME$="X"', "RETURN 10",
                "A"*41 + "=7", "PRINT 2<<1"),
            5: ("PRINT (-2)^.5", 'PRINT CVI("X")', 'PRINT LEFT$("ABC",256)', 'PRINT STRING$(1,"")',
                'S$="AB":MID$(S$,3)="Z"', 'PRINT INSTR(0,"A","A")', "ERASE A", "ERROR 0",
                "PRINT LOG(0)", "PRINT LOG(-1)"),
            6: ("I%=40000", "FOR I%=32767 TO 32767:NEXT", "RANDOMIZE 32768"),
            10: ("DIM A(2):OPTION BASE 1", "OPTION BASE 1:OPTION BASE 1"),
            11: ("X=1/0",),
            13: ('A="X"', "A$=3", 'PRINT "a"+1', 'PRINT "A"=1', "SWAP A,B%", "FOR I#=1 TO 2"),
            15: ('A$=SPACE$(255)+"A"',),
        }
        for code, statements in cases.items():
            for statement in statements:
                with self.subTest(statement=statement):
                    self.program(f"10 ON ERROR GOTO 100:{statement}\n20 END\n100 PRINT ERR;ERL:END",
                                 f" {code}  10 \n")

    def test_sequential_fields(self):
        self.program('10 OPEN "O",1,"F.DAT":WRITE #1,"Red, green",5:CLOSE\n'
                     '20 M$="INPUT":OPEN M$,1,"F.DAT":INPUT #1,T$,N:PRINT T$;N;EOF(1);LOC(1);LOF(1)',
                     "Red, green 5 -1  1  1 \n")
        self.assertEqual(self.data.read_bytes(), b'"Red, green",5\n')
        self.data.write_bytes(b"1,2\r\n\x1a".ljust(128))
        self.program('10 OPEN "I",1,"F.DAT":INPUT #1,A:INPUT #1,B:PRINT A;B;EOF(1)', " 1  2 -1 \n")
        self.program('10 OPEN "I",1,"F.DAT":LINE INPUT #1,A$:PRINT LEN(A$);EOF(1)', " 3 -1 \n")

    def test_input_bytes_and_evaluation_order(self):
        self.data.write_bytes(b"AB\x1aCD")
        self.program('10 OPEN "I",1,"F.DAT":PRINT ASC(INPUT$(1,1))+0:PRINT INPUT$(1,#1);EOF(1)',
                     " 65 \nB-1 \n")
        self.program('10 OPEN "I",1,"F.DAT":PRINT INPUT$(3,1)', "?Input past end in 10\n", status=1)
        self.program('10 OPEN "O",1,"F.DAT":FOR I=0 TO 255:PRINT #1,CHR$(I);:NEXT:CLOSE', "")
        self.assertEqual(self.data.read_bytes(), bytes(range(256)))

    def test_channel_errors(self):
        self.data.write_bytes(b"keep")
        self.program('10 OPEN "I",1,"F.DAT":OPEN "O",1,"F.DAT"', "?File already open in 10\n", status=1)
        self.program('10 OPEN "I",1,"F.DAT":PRINT #1,7', "?Bad file mode in 10\n", status=1)
        self.assertEqual(self.data.read_bytes(), b"keep")
        self.program('10 OPEN "O",1,"F.DAT":PRINT EOF(1)', "?Bad file mode in 10\n", status=1)

    def test_random_offsets_and_overlap(self):
        self.data.write_bytes(b"ABCDxx12YYYY4567".ljust(128))
        start = '10 OPEN "R",1,"F.DAT",4:'
        self.program(start + 'FIELD 1,2 AS A$:GET 1,2:PRINT A$;LOC(1);LOF(1):LSET A$="ZZ":PUT 1,2',
                     "xx 2  1 \n")
        self.assertEqual(self.data.read_bytes()[:8], b"ABCDZZ12")
        self.program(start + 'FIELD 1,4 AS A$:FIELD 1,4 AS B$:GET 1,1:RSET A$="ABCDE":PRINT A$;"-";B$',
                     "ABCD-ABCD\n")
        self.program(start + 'FIELD 1,4 AS A$:A$="Q":GET 1,1:PRINT A$;INPUT$(2,1);INPUT$(2,#1)', "QABCD\n")
        self.program(start + 'FIELD 1,4 AS A$:CLOSE:OPEN "R",1,"F.DAT",8:GET 1,2:PRINT A$', "YYYY\n")
        self.program(start + "FIELD 1,5 AS A$", "?FIELD overflow in 10\n", status=1)

    def test_random_buffer_without_field(self):
        self.program('10 OPEN "R",1,"F.DAT",4:PRINT #1,"AB";:PUT 1,2', "")
        self.assertEqual(self.data.read_bytes()[4:6], b"AB")
        self.data.write_bytes(b"ABCD".ljust(128))
        self.program('10 OPEN "R",1,"F.DAT":GET 1,2:PRINT EOF(1):GET 1,1:PRINT EOF(1)', "-1 \n 0 \n")
        self.program('10 OPEN "R",1,"F.DAT",6:FIELD 1,6 AS A$:LSET A$="ABCDEF":PUT 1,22', "")
        self.assertEqual(self.data.read_bytes()[126:132], b"ABCDEF")

    def test_report_fields(self):
        self.program('10 PRINT USING "A#B#C";7;8;9\n20 PRINT USING "(#)";1,2,3', "A7B8CA9B\n(1)(2)(3)\n")
        self.program('10 PRINT USING "&";"x";:PRINT "y"\n20 PRINT "PRE"; USING "##";1', "xy\nPRE 1\n")
        self.program('10 PRINT USING "[\\  \\][!]";"XY";"":PRINT USING "_! _# _& &";"Hi"', "[XY  ][ ]\n! # & Hi\n")
        for fmt, value, expected in [
                ("**$###.##", "-12.5", "**-$12.50"), ("##.##", "123.456", "%123.46"),
                ("###-", "42", " 42 "), (".##", ".4", ".40"), ("##.##", "9.995", "10.00"),
                ("##.##^^^^", "1234#", " 1.23D+03"), ("###.##^^^^", "12345", " 12.35E+03"),
                ("##,###.##", "12345.67", "12,345.70"), ("A#", "POS(0)", "A2")]:
            with self.subTest(fmt=fmt):
                self.program(f'10 PRINT USING "{fmt}";{value}', expected + "\n")

    def test_partial_output_before_error(self):
        self.program('10 PRINT USING "A#B#";1;SQR(-1)', "A1B\n?Illegal function call in 10\n", status=1)
        self.program('10 PRINT USING "#";', "?Missing operand in 10\n", status=1)
        self.program('10 PRINT USING "' + "#"*25 + '";1', "?Illegal function call in 10\n", status=1)
        self.program('10 OPEN "O",1,"F.DAT":PRINT #1,"PRE"; USING "A#B#";1;"x"',
                     "?Type mismatch in 10\n", status=1)
        self.assertEqual(self.data.read_bytes(), b"PREA1B")
        self.program('10 ON ERROR GOTO 20:PRINT USING "A#B#";1,,2\n20 PRINT ERR:END', "A1B 2 \n")

    def test_console(self):
        self.program('10 NULL 3:PRINT "X";POS(0):PRINT "A""B":WRITE "A";2', 'X 2 \nAB\n"A",2\n')
        self.program('10 PRINT "A";SPC(2):PRINT "B":PRINT "ABCDE";TAB(2);"X"', "A  B\nABCDE\n X\n")
        self.program('10 WIDTH 5:PRINT "A";SPC(7);"B"', "A  B\n")
        self.program('10 WIDTH 5:PRINT USING "&";"ABCDEFG"', "ABCDE\nFG\n")
        self.program('10 LINE INPUT;"Q";A$:PRINT POS(0);A$', "Q 5 A,B\n", stdin="A,B\n")
        self.program('10 INPUT "Q",A:PRINT A', "Q 7 \n", stdin="7\n")
        self.program('10 INPUT "Q";A:PRINT A', "Q? ?Redo from start\nQ?  7 \n", stdin="BAD\n7\n")


if __name__ == "__main__":
    if len(sys.argv) > 1 and not sys.argv[1].startswith("-"):
        EXECUTABLE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
