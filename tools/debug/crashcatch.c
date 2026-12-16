// crashcatch: runs a program under the Win32 debug API and, on its first unhandled (second-chance) exception,
// prints the exception, the faulting module + offset and a minidump next to it. Usage: crashcatch <dump.dmp> <exe> [args]
#include <windows.h>
#include <dbghelp.h>
#include <psapi.h>
#include <stdio.h>

static void module_of(HANDLE proc, void *addr, char *out, size_t n, DWORD64 *off) {
  HMODULE mods[1024]; DWORD need;
  out[0] = 0; *off = (DWORD64)addr;
  if (!EnumProcessModulesEx(proc, mods, sizeof mods, &need, LIST_MODULES_ALL)) return;
  for (DWORD i = 0; i < need / sizeof(HMODULE); i++) {
    MODULEINFO mi;
    if (GetModuleInformation(proc, mods[i], &mi, sizeof mi) && (char *)addr >= (char *)mi.lpBaseOfDll &&
        (char *)addr < (char *)mi.lpBaseOfDll + mi.SizeOfImage) {
      GetModuleBaseNameA(proc, mods[i], out, (DWORD)n);
      *off = (char *)addr - (char *)mi.lpBaseOfDll;
      return;
    }
  }
}

int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "usage: crashcatch <dump.dmp> <exe> [args]\n"); return 2; }
  char cmd[32768] = "";
  for (int i = 2; i < argc; i++) { strcat(cmd, "\""); strcat(cmd, argv[i]); strcat(cmd, "\" "); }
  STARTUPINFOA si = {sizeof si}; PROCESS_INFORMATION pi;
  if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, DEBUG_ONLY_THIS_PROCESS, NULL, NULL, &si, &pi)) {
    fprintf(stderr, "CreateProcess failed %lu\n", GetLastError()); return 2;
  }
  DEBUG_EVENT ev; int code = 0;
  // A breakpoint on ntdll!RtlExitUserProcess (same address in every process this boot) shows who ends the process.
  // NtTerminateProcess as well (TerminateProcess(GetCurrentProcess()) skips RtlExitUserProcess); only the first hit of
  // either is reported, then both are restored.
  void *exit_bp = (void *)GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlExitUserProcess");
  void *term_bp = (void *)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtTerminateProcess");
  unsigned char exit_orig = 0, term_orig = 0; int exit_armed = 0;
  for (;;) {
    if (!WaitForDebugEvent(&ev, INFINITE)) break;
    DWORD cont = DBG_CONTINUE;
    if (ev.dwDebugEventCode == EXCEPTION_DEBUG_EVENT) {
      EXCEPTION_RECORD *er = &ev.u.Exception.ExceptionRecord;
      if (er->ExceptionCode == EXCEPTION_BREAKPOINT && (er->ExceptionAddress == exit_bp || er->ExceptionAddress == term_bp) && exit_armed) {
        char mod[MAX_PATH]; DWORD64 off;
        HANDLE th = OpenThread(THREAD_ALL_ACCESS, FALSE, ev.dwThreadId);
        CONTEXT ctx = {0}; ctx.ContextFlags = CONTEXT_FULL;
        GetThreadContext(th, &ctx);
        printf("EXIT requested: %s(0x%llX, 0x%llX) on thread %lu\n",
               er->ExceptionAddress == exit_bp ? "RtlExitUserProcess" : "NtTerminateProcess", ctx.Rcx, ctx.Rdx,
               ev.dwThreadId);
        ULONG64 stack[2048]; SIZE_T got = 0;
        ReadProcessMemory(pi.hProcess, (void *)ctx.Rsp, stack, sizeof stack, &got);
        int shown = 0;
        for (SIZE_T i = 0; i < got / 8 && shown < 60; i++) {
          module_of(pi.hProcess, (void *)stack[i], mod, sizeof mod, &off);
          if (mod[0]) { printf("  [rsp+%03llX] %s+0x%llX\n", (unsigned long long)i * 8, mod, (unsigned long long)off); shown++; }
        }
        fflush(stdout);
        WriteProcessMemory(pi.hProcess, exit_bp, &exit_orig, 1, NULL);
        WriteProcessMemory(pi.hProcess, term_bp, &term_orig, 1, NULL);
        FlushInstructionCache(pi.hProcess, NULL, 0);
        ctx.Rip -= 1; SetThreadContext(th, &ctx); exit_armed = 0;
        cont = DBG_CONTINUE;
      } else if (er->ExceptionCode == EXCEPTION_BREAKPOINT) {
        if (!exit_armed && exit_bp && !exit_orig) {
          unsigned char cc = 0xCC;
          ReadProcessMemory(pi.hProcess, exit_bp, &exit_orig, 1, NULL);
          WriteProcessMemory(pi.hProcess, exit_bp, &cc, 1, NULL);
          ReadProcessMemory(pi.hProcess, term_bp, &term_orig, 1, NULL);
          WriteProcessMemory(pi.hProcess, term_bp, &cc, 1, NULL);
          FlushInstructionCache(pi.hProcess, NULL, 0);
          exit_armed = 1;
        }
        cont = DBG_CONTINUE;
      }
      else if (ev.u.Exception.dwFirstChance) cont = DBG_EXCEPTION_NOT_HANDLED;
      else {
        char mod[MAX_PATH]; DWORD64 off;
        module_of(pi.hProcess, er->ExceptionAddress, mod, sizeof mod, &off);
        printf("UNHANDLED exception 0x%08lX at %p (%s+0x%llX) thread %lu", er->ExceptionCode, er->ExceptionAddress,
               mod, (unsigned long long)off, ev.dwThreadId);
        if (er->NumberParameters >= 2)
          printf(" info[0]=%llu info[1]=0x%llX", (unsigned long long)er->ExceptionInformation[0],
                 (unsigned long long)er->ExceptionInformation[1]);
        printf("\n");
        HANDLE th = OpenThread(THREAD_ALL_ACCESS, FALSE, ev.dwThreadId);
        CONTEXT ctx = {0}; ctx.ContextFlags = CONTEXT_FULL;
        if (th && GetThreadContext(th, &ctx)) {
          printf("rip %llX rsp %llX rax %llX rbx %llX rcx %llX rdx %llX rsi %llX rdi %llX r8 %llX r9 %llX\n",
                 ctx.Rip, ctx.Rsp, ctx.Rax, ctx.Rbx, ctx.Rcx, ctx.Rdx, ctx.Rsi, ctx.Rdi, ctx.R8, ctx.R9);
          // Return addresses on the stack that land in a module: a poor man's backtrace.
          ULONG64 stack[512]; SIZE_T got = 0;
          ReadProcessMemory(pi.hProcess, (void *)ctx.Rsp, stack, sizeof stack, &got);
          int shown = 0;
          for (SIZE_T i = 0; i < got / 8 && shown < 40; i++) {
            module_of(pi.hProcess, (void *)stack[i], mod, sizeof mod, &off);
            if (mod[0]) { printf("  [rsp+%03llX] %s+0x%llX\n", (unsigned long long)i * 8, mod, (unsigned long long)off); shown++; }
          }
        }
        HANDLE f = CreateFileA(argv[1], GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        MINIDUMP_EXCEPTION_INFORMATION mei = {ev.dwThreadId, NULL, FALSE};
        EXCEPTION_POINTERS ep = {er, &ctx}; (void)ep;
        if (f != INVALID_HANDLE_VALUE) {
          MiniDumpWriteDump(pi.hProcess, pi.dwProcessId, f, MiniDumpWithThreadInfo | MiniDumpWithIndirectlyReferencedMemory, NULL, NULL, NULL);
          CloseHandle(f);
        }
        fflush(stdout);
        TerminateProcess(pi.hProcess, 1); code = 1;
      }
    } else if (ev.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT) {
      printf("process exited with code 0x%lX\n", ev.u.ExitProcess.dwExitCode);
      ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, cont);
      break;
    } else if (ev.dwDebugEventCode == LOAD_DLL_DEBUG_EVENT && ev.u.LoadDll.hFile) {
      CloseHandle(ev.u.LoadDll.hFile);
    }
    ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, cont);
  }
  fflush(stdout);
  return code;
}
