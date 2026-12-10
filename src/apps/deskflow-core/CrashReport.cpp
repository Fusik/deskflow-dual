/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "CrashReport.h"

#if defined(_WIN32)

#include <windows.h>

#include <dbghelp.h>

#include <cstdio>

namespace {

DWORD s_mainThreadId = 0;

void writeLine(FILE *file, const char *text)
{
  if (file)
    std::fputs(text, file);
  std::fputs(text, stderr);
}

LONG WINAPI onCrash(EXCEPTION_POINTERS *info)
{
  char path[MAX_PATH] = {};
  const auto length = GetTempPathA(MAX_PATH, path);
  if (length > 0 && length < MAX_PATH - 32)
    strcat_s(path, "deskflow-core-crash.txt");
  FILE *file = nullptr;
  fopen_s(&file, path, "a");

  char line[1024];
  SYSTEMTIME now;
  GetLocalTime(&now);
  const auto thread = GetCurrentThreadId();
  sprintf_s(
      line, "\n=== deskflow-core crash %04d-%02d-%02d %02d:%02d:%02d, code 0x%08lx, thread %lu (%s), pid %lu\n",
      now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, info->ExceptionRecord->ExceptionCode,
      thread, thread == s_mainThreadId ? "main/Qt" : "other", GetCurrentProcessId()
  );
  writeLine(file, line);

  const auto process = GetCurrentProcess();
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
  SymInitialize(process, nullptr, TRUE);

  CONTEXT context = *info->ContextRecord;
  STACKFRAME64 frame = {};
  frame.AddrPC.Offset = context.Rip;
  frame.AddrPC.Mode = AddrModeFlat;
  frame.AddrFrame.Offset = context.Rbp;
  frame.AddrFrame.Mode = AddrModeFlat;
  frame.AddrStack.Offset = context.Rsp;
  frame.AddrStack.Mode = AddrModeFlat;

  alignas(SYMBOL_INFO) char symbolBuffer[sizeof(SYMBOL_INFO) + 512] = {};
  auto *symbol = reinterpret_cast<SYMBOL_INFO *>(symbolBuffer);

  for (int i = 0; i < 48; ++i) {
    if (!StackWalk64(
            IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context, nullptr, SymFunctionTableAccess64,
            SymGetModuleBase64, nullptr
        ))
      break;
    const auto address = frame.AddrPC.Offset;
    if (address == 0)
      break;

    char module[MAX_PATH] = "?";
    if (const auto base = SymGetModuleBase64(process, address)) {
      GetModuleFileNameA(reinterpret_cast<HMODULE>(base), module, MAX_PATH);
    }
    const char *moduleName = strrchr(module, '\\') ? strrchr(module, '\\') + 1 : module;

    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 511;
    DWORD64 displacement = 0;
    const bool hasSymbol = SymFromAddr(process, address, &displacement, symbol);

    IMAGEHLP_LINE64 source = {};
    source.SizeOfStruct = sizeof(source);
    DWORD lineDisplacement = 0;
    const bool hasLine = SymGetLineFromAddr64(process, address, &lineDisplacement, &source);

    sprintf_s(
        line, "  #%02d %s!%s+0x%llx%s%s:%lu\n", i, moduleName, hasSymbol ? symbol->Name : "?",
        static_cast<unsigned long long>(displacement), hasLine ? "  " : "", hasLine ? source.FileName : "",
        hasLine ? source.LineNumber : 0
    );
    writeLine(file, line);
  }

  if (file)
    std::fclose(file);
  return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

void installCrashReport()
{
  s_mainThreadId = GetCurrentThreadId();
  SetUnhandledExceptionFilter(onCrash);
}

#else

void installCrashReport()
{
  // only Windows for now
}

#endif
