// JabulaniNX: included after the generated PCH by the localized copies (tools/native/localize_guest.py).
//
// Guest memory without volatile. The generated code reaches guest memory through volatile pointers, so every load is
// redone and nothing is kept in a register. The functions copied here own the buffers they touch (audio sample and
// voice state: no MMIO, no spin on a value another thread writes), so plain accesses are safe: every value is still
// computed by the same statements, only the compiler may keep it in a register and drop a reload.
#pragma once

#undef REX_LOAD_U8
#undef REX_LOAD_U16
#undef REX_LOAD_U32
#undef REX_LOAD_U64
#undef REX_STORE_U8
#undef REX_STORE_U16
#undef REX_STORE_U32
#undef REX_STORE_U64
#define REX_LOAD_U8(x) (*(u8*)REX_RAW_ADDR(x))
#define REX_LOAD_U16(x) __builtin_bswap16(*(u16*)REX_RAW_ADDR(x))
#define REX_LOAD_U32(x) __builtin_bswap32(*(u32*)REX_RAW_ADDR(x))
#define REX_LOAD_U64(x) __builtin_bswap64(*(u64*)REX_RAW_ADDR(x))
#define REX_STORE_U8(x, y) (*(u8*)REX_RAW_ADDR(x) = (y))
#define REX_STORE_U16(x, y) (*(u16*)REX_RAW_ADDR(x) = __builtin_bswap16(y))
#define REX_STORE_U32(x, y) (*(u32*)REX_RAW_ADDR(x) = __builtin_bswap32(y))
#define REX_STORE_U64(x, y) (*(u64*)REX_RAW_ADDR(x) = __builtin_bswap64(y))

#if defined(REX_ADDR_D)
#undef REX_LOAD_D_U8
#undef REX_LOAD_D_U16
#undef REX_LOAD_D_U32
#undef REX_LOAD_D_U64
#undef REX_STORE_D_U8
#undef REX_STORE_D_U16
#undef REX_STORE_D_U32
#undef REX_STORE_D_U64
#define REX_LOAD_D_U8(r, d) (*(u8*)REX_ADDR_D(r, d))
#define REX_LOAD_D_U16(r, d) __builtin_bswap16(*(u16*)REX_ADDR_D(r, d))
#define REX_LOAD_D_U32(r, d) __builtin_bswap32(*(u32*)REX_ADDR_D(r, d))
#define REX_LOAD_D_U64(r, d) __builtin_bswap64(*(u64*)REX_ADDR_D(r, d))
#define REX_STORE_D_U8(r, d, y) (*(u8*)REX_ADDR_D(r, d) = (y))
#define REX_STORE_D_U16(r, d, y) (*(u16*)REX_ADDR_D(r, d) = __builtin_bswap16(y))
#define REX_STORE_D_U32(r, d, y) (*(u32*)REX_ADDR_D(r, d) = __builtin_bswap32(y))
#define REX_STORE_D_U64(r, d, y) (*(u64*)REX_ADDR_D(r, d) = __builtin_bswap64(y))
#endif

// The constraint of a floating-point register in the flush-mode pins of the copies (localize_guest.py, flush_switch):
// "+" REX_PIN_FP(x) is the string "+w" or "+x" followed by (x).
#if defined(__aarch64__)
#define REX_PIN_FP(x) "w"(x)
#else
#define REX_PIN_FP(x) "x"(x)
#endif
