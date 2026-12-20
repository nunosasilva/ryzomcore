# Passwords in the logs

`NLMISC::maskPasswords(str)` (`nel/include/nel/misc/string_common.h`) returns a copy of `str` where the value of every password key is replaced by `***`. Use it on any command line or module parameter string before it goes to a log.

- Keys: `password=`, `pass=`, `pwd=`, any case, matched anywhere in a word (`mypassword=x` and `bypass=1` are masked too: masking too much is the safe side). No space is allowed around `=`.
- Value: quoted (`"a b"`, a backslash escapes the next character, an unclosed quote runs to the end of the string), else up to the first space, tab, `)` or `,`.

Already used by: the three "Executing command" lines and the "thrown an exception" line of `nel/src/misc/command.cpp` (so the `StartCommands` of every service), `moduleManager.createModule` ("Creating module ... with params"), `ADMIN: Executing command from network` (`nel/src/net/admin.cpp`), the parse warnings and `TParsedCommandLine::toString` (`nel/src/net/module_common.cpp`; `toString` writes `***` for a parameter whose name is a password key, which covers the `ring_db`/`nel_db` text of the module warnings). Only the logged text is masked, a command always gets the real value.

A new log line that can hold a command or a parameter string (a connection string, a `createModule` line) must use it. Tests: `nel/tools/nel_unit_test/ut_misc_string_common.test.cpp` (`maskPasswords*`), `ut_misc_command.test.cpp`.

[MEASURED] syntax check and a standalone harness only; the unit tests and a real service start are not run yet.
