// stackdump <pid>: attaches as a debugger, prints every thread's rip and the return addresses on its stack that land
// in a module (module, RVA), then detaches and leaves the process running. Symbolize with llvm-symbolizer
// --relative-address --obj=<module> <RVA>.
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <stdio.h>

static struct { ULONG64 base, size; char name[64]; } g_mods[1024];
static int g_nmods;

static void load_modules(HANDLE proc) {
  HMODULE mods[1024]; DWORD need;
  if (!EnumProcessModulesEx(proc, mods, sizeof mods, &need, LIST_MODULES_ALL)) return;
  for (DWORD i = 0; i < need / sizeof(HMODULE) && g_nmods < 1024; i++) {
    MODULEINFO mi;
    if (!GetModuleInformation(proc, mods[i], &mi, sizeof mi)) continue;
    g_mods[g_nmods].base = (ULONG64)mi.lpBaseOfDll;
    g_mods[g_nmods].size = mi.SizeOfImage;
    GetModuleBaseNameA(proc, mods[i], g_mods[g_nmods].name, sizeof g_mods[g_nmods].name);
    g_nmods++;
  }
}

static int module_of(HANDLE proc, ULONG64 addr, char *out, size_t n, ULONG64 *rva) {
  (void)proc;
  for (int i = 0; i < g_nmods; i++) {
    if (addr >= g_mods[i].base && addr < g_mods[i].base + g_mods[i].size) {
      snprintf(out, n, "%s", g_mods[i].name);
      *rva = addr - g_mods[i].base;
      return 1;
    }
  }
  return 0;
}

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  DWORD pid = (DWORD)atoi(argv[1]);
  int depth = argc > 2 ? atoi(argv[2]) : 25;
  if (!DebugActiveProcess(pid)) { fprintf(stderr, "attach failed %lu\n", GetLastError()); return 1; }
  DebugSetProcessKillOnExit(FALSE);
  DEBUG_EVENT ev;
  // Drain the attach events up to the initial breakpoint; every thread is suspended while we hold it.
  for (;;) {
    if (!WaitForDebugEvent(&ev, 5000)) break;
    if (ev.dwDebugEventCode == EXCEPTION_DEBUG_EVENT &&
        ev.u.Exception.ExceptionRecord.ExceptionCode == EXCEPTION_BREAKPOINT) break;
    if (ev.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT && ev.u.CreateProcessInfo.hFile) CloseHandle(ev.u.CreateProcessInfo.hFile);
    if (ev.dwDebugEventCode == LOAD_DLL_DEBUG_EVENT && ev.u.LoadDll.hFile) CloseHandle(ev.u.LoadDll.hFile);
    ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE);
  }
  HANDLE proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
  load_modules(proc);
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
  THREADENTRY32 te = {sizeof te};
  for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
    if (te.th32OwnerProcessID != pid) continue;
    HANDLE th = OpenThread(THREAD_ALL_ACCESS, FALSE, te.th32ThreadID);
    CONTEXT ctx = {0}; ctx.ContextFlags = CONTEXT_FULL;
    if (!th || !GetThreadContext(th, &ctx)) continue;
    char mod[MAX_PATH]; ULONG64 rva;
    printf("thread %lu rip ", te.th32ThreadID);
    if (module_of(proc, ctx.Rip, mod, sizeof mod, &rva)) printf("%s+0x%llX\n", mod, rva); else printf("%llX\n", ctx.Rip);
    ULONG64 stack[4096]; SIZE_T got = 0;
    ReadProcessMemory(proc, (void *)ctx.Rsp, stack, sizeof stack, &got);
    int shown = 0;
    for (SIZE_T i = 0; i < got / 8 && shown < depth; i++) {
      if (module_of(proc, stack[i], mod, sizeof mod, &rva) && rva > 0x1000) {
        printf("  %s+0x%llX\n", mod, rva); shown++;
      }
    }
    CloseHandle(th);
  }
  ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, DBG_CONTINUE);
  DebugActiveProcessStop(pid);
  return 0;
}
