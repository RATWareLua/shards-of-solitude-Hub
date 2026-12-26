#pragma once
#include <windows.h>  // ix-lint: allow osapi — only the error mode of the test process

#include <crtdbg.h>

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

// Every failure goes to the console: a window with "Abort, Retry, Ignore" stops the whole run until somebody clicks it.
// Call it first in main.
inline void report_to_console() {
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
  _set_error_mode(_OUT_TO_STDERR);  // assert
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
  for (const int kind : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
    // Without the debug library these two are macros that leave the kind unused.
    static_cast<void>(kind);
    static_cast<void>(_CrtSetReportMode(kind, _CRTDBG_MODE_FILE));
    static_cast<void>(_CrtSetReportFile(kind, _CRTDBG_FILE_STDERR));
  }
  std::setvbuf(stdout, nullptr, _IONBF, 0);  // what was printed before a crash is not lost
}
