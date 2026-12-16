# tools/debug/

Small Windows debuggers for the PC build (build: `clang -O1 -o crashcatch.exe crashcatch.c -ldbghelp -lpsapi`,
`clang -O1 -o stackdump.exe stackdump.c -lpsapi`).

| Tool | What it does |
| --- | --- |
| `crashcatch.c` | `crashcatch <dump.dmp> <exe> [args]`: runs the game under the debug API. On an unhandled exception it prints the faulting module + RVA, the registers, the return addresses on the stack and writes a minidump; on an exit request (RtlExitUserProcess / NtTerminateProcess) it prints the stack that asked for it |
| `stackdump.c` | `stackdump <pid> [depth]`: attaches to a running (frozen) game, prints every thread's return addresses (module + RVA), detaches. Symbolize with `llvm-symbolizer --relative-address --obj=<module> <RVA>` |

## sampler.c / profile_report.py

`sampler.exe <pid> <seconds> [ms]` suspends each thread of a running game every few milliseconds, reads its
instruction pointer and resumes it (no debugger, so it works next to crashcatch). With `SAMPLER_CALLERS=1` it also
records, for a thread waiting outside our code, the first return addresses on its stack that are inside it.
`profile_report.py samples.txt` symbolizes the result with llvm-symbolizer and the PDBs in `out/pc`.
