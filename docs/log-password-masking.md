# Passwords in the logs

`NLMISC::maskPasswords(str)` (`nel/include/nel/misc/string_common.h`) returns a copy of `str` where the value of every password key is replaced by `***`. Use it on any command line or module parameter string before it goes to a log.

- Keys: `password=`, `pass=`, `pwd=`, any case, matched anywhere in a word (`mypassword=x` and `bypass=1` are masked too: masking too much is the safe side). No space is allowed around `=`.
- Value: quoted (`"a b"`, a backslash escapes the next character, an unclosed quote runs to the end of the string), else up to the first space, tab, `)` or `,`.

Already used by: the three "Executing command" lines and the "thrown an exception" line of `nel/src/misc/command.cpp` (so the `StartCommands` of every service), the "Execute command" line of the commands of an object (macro `NLMISC_COMMAND_HANDLER_TABLE_BEGIN`, `nel/include/nel/misc/command.h`: `moduleManager.createModule` and every `<object>.<command>`), `moduleManager.createModule` ("Creating module ... with params"), `ADMIN: Executing command from network` (`nel/src/net/admin.cpp`), the parse warnings and `TParsedCommandLine::toString` (`nel/src/net/module_common.cpp`; `toString` writes `***` for a parameter whose name is a password key, which covers the `ring_db`/`nel_db` text of the module warnings). Only the logged text is masked, a command always gets the real value.

Also masked (2026-12-22): the commands logged by the admin modules (`as_module.cpp`, `aes_module.cpp`), the patchman SPM, the GUS (`ss_service_comms_manager.cpp`), the `SystemCmd` lines of the IOS and the AIS, and the command `test` of the naming service.

`NLMISC::maskPasswordValue(name, value)` is for a value logged with its name: `***` when the name ends with `password`, `pass` or `pwd` (`DatabasePassword`, `DBNelPass`), else `maskPasswords(value)`. Used by the command `displayConfigFile` (`CConfigFile::display`), the display of a string variable (`nel/include/nel/misc/variable.h`, quiet or not) and "Setting variable ... from config file" (`nel/src/misc/variable.cpp`).

Not covered: a password given as a plain argument, without its key (`MongoPassword SECRET` typed as a command: the "Executing command" line shows it).

A new log line that can hold a command or a parameter string (a connection string, a `createModule` line) must use it. Tests: `nel/tools/nel_unit_test/ut_misc_string_common.test.cpp` (`maskPasswords*`), `ut_misc_command.test.cpp`, `ut_misc_variable.test.cpp`.

[MEASURED] on arma, 2026-12-22 (logs of the start of 2026-12-21 22:13, build with the first fix): only "Execute command" still wrote the SQL password (7 lines, `session_browser_server.log` and `shard_unifier_service.log`); masked since 2026-12-22, checked first in a standalone harness (the old macro prints the password, the new one `***`), then on arma the same day: password changed with the shard stopped, then a start: the new password is in none of the 115 log files written since, and 7 "Execute command" lines show `***`. The unit tests are not run yet.
