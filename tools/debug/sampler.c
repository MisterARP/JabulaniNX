/* Sampling profiler for a running process, no debugger attached: every <ms> milliseconds it suspends each thread,
 * reads its instruction pointer and resumes it, for <seconds>. Prints "module+rva count" per thread and in total,
 * most frequent first, for llvm-symbolizer.
 *   sampler.exe <pid> <seconds> [ms=5] > samples.txt
 */
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tlhelp32.h>

typedef struct { ULONG64 base, size; char name[64]; } Mod;
static Mod mods[1024];
static int nmods;
typedef struct { ULONG64 ip; DWORD tid; unsigned count; } Hit;
static Hit *hits;
static size_t nhits, caphits;

static void load_modules(HANDLE p) {
  HMODULE h[1024]; DWORD need;
  if (!EnumProcessModulesEx(p, h, sizeof h, &need, LIST_MODULES_ALL)) return;
  for (DWORD i = 0; i < need / sizeof(HMODULE) && nmods < 1024; i++) {
    MODULEINFO mi;
    if (!GetModuleInformation(p, h[i], &mi, sizeof mi)) continue;
    mods[nmods].base = (ULONG64)mi.lpBaseOfDll;
    mods[nmods].size = mi.SizeOfImage;
    GetModuleBaseNameA(p, h[i], mods[nmods].name, sizeof mods[nmods].name);
    nmods++;
  }
}

static int in_named(ULONG64 a) {
  for (int i = 0; i < nmods; i++)
    if (a >= mods[i].base && a < mods[i].base + mods[i].size)
      return strncmp(mods[i].name, "rex", 3) == 0 || strncmp(mods[i].name, "jabulani", 8) == 0;
  return 0;
}

static void add(ULONG64 ip, DWORD tid) {
  for (size_t i = 0; i < nhits; i++)
    if (hits[i].ip == ip && hits[i].tid == tid) { hits[i].count++; return; }
  if (nhits == caphits) { caphits = caphits ? caphits * 2 : 4096; hits = realloc(hits, caphits * sizeof *hits); }
  hits[nhits].ip = ip; hits[nhits].tid = tid; hits[nhits].count = 1; nhits++;
}

static int by_count(const void *a, const void *b) { return (int)((const Hit *)b)->count - (int)((const Hit *)a)->count; }

static void where(ULONG64 ip, char *out, size_t n) {
  const char *tag = (ip >> 62) == 1 ? "C1:" : (ip >> 62) == 2 ? "C2:" : "";
  ip &= 0x3FFFFFFFFFFFFFFFull;
  if (*tag) { char inner[150]; where(ip, inner, sizeof inner); snprintf(out, n, "%s%s", tag, inner); return; }
  for (int i = 0; i < nmods; i++)
    if (ip >= mods[i].base && ip < mods[i].base + mods[i].size) {
      snprintf(out, n, "%s+0x%llx", mods[i].name, (unsigned long long)(ip - mods[i].base));
      return;
    }
  snprintf(out, n, "?+0x%llx", (unsigned long long)ip);
}

int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "sampler <pid> <seconds> [ms]\n"); return 1; }
  DWORD pid = strtoul(argv[1], 0, 0);
  double seconds = atof(argv[2]);
  DWORD ms = argc > 3 ? strtoul(argv[3], 0, 0) : 5;
  HANDLE p = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
  int callers = getenv("SAMPLER_CALLERS") != NULL;  /* also count, for a thread outside our modules, the first two
                                                       return addresses on its stack that are inside them */
  if (!p) { fprintf(stderr, "open failed %lu\n", GetLastError()); return 1; }
  load_modules(p);
  timeBeginPeriod(1);
  ULONGLONG end = GetTickCount64() + (ULONGLONG)(seconds * 1000);
  unsigned rounds = 0;
  while (GetTickCount64() < end) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te = {sizeof te};
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
      if (te.th32OwnerProcessID != pid) continue;
      HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID);
      if (!t) continue;
      if (SuspendThread(t) != (DWORD)-1) {
        CONTEXT c = {0};
        c.ContextFlags = CONTEXT_CONTROL;
        if (GetThreadContext(t, &c)) {
          add(c.Rip, te.th32ThreadID);
          if (callers && !in_named(c.Rip)) {
            ULONG64 stack[256]; SIZE_T got = 0;
            ReadProcessMemory(p, (void *)c.Rsp, stack, sizeof stack, &got);
            int found = 0;
            for (size_t k = 0; k < got / 8 && found < 2; k++)
              if (in_named(stack[k])) { add(stack[k] | (found ? 0x8000000000000000ull : 0x4000000000000000ull), te.th32ThreadID); found++; }
          }
        }
        ResumeThread(t);
      }
      CloseHandle(t);
    }
    CloseHandle(snap);
    rounds++;
    Sleep(ms);
  }
  timeEndPeriod(1);
  qsort(hits, nhits, sizeof *hits, by_count);
  printf("# %u rounds\n", rounds);
  char w[160];
  for (size_t i = 0; i < nhits && i < 4000; i++) {
    where(hits[i].ip, w, sizeof w);
    printf("%u %lu %s\n", hits[i].count, hits[i].tid, w);
  }
  return 0;
}
