// JabulaniNX (2026-12-18, the owner: "rewrite by hand the heaviest functions of the main and render threads"):
// sub_82A82ED0 written by hand. The render thread's heaviest game function in a match (10.5 % of the RenderThread in
// the console profile of log 054): a model's pose from its packed animation keys.
//
// What it does (reverse engineered from the 9328 build's code):
//   sub_82A82ED0(r3 anim, r4 stream, r5 out, r6 mask, r7 root_flag, f1 angle)
//   - anim+32: the skeleton (+0 bones with keys N, +4 bones M, +16 a key kind a bone, +20 the parents (u16),
//     +24 the bones' matrix slots (s16), +28 an optional table where 0xFFFF marks a bone with no parent);
//     anim+4: the bind pose (copied to out first, M matrices); anim+36: the rest keys (30 bytes a bone, a frame) and
//     the critical section the pose is built under.
//   - stream+0 (and stream+4 when a second pose is blended in, its weight at stream+8, the flag at stream+12): a key
//     reader, +4 its byte pointer. Each starts with a root position (sub_82A80340).
//   - For each of the N bones: its key kind (0-7) says which of its scale (3 halves), rotation (4) and position (3)
//     come from the stream and which from the rest keys; with a second pose, the two are blended (the rotation by a
//     normalized lerp on the shorter arc). Bone 1 may be turned about the up axis by f1 (root_flag). The rotation
//     becomes a 3x3 matrix, scaled, with the position as the fourth row, at out + 64 * slot; with a mask, the bone's
//     raw scale / rotation / position after the M matrices.
//   - Then each bone's matrix times its parent's (the hierarchy), bones 1 to M-1 in order.
//
// Every value is computed with the recompiled code's own expressions (jnx_hand_ops.h), in the same order: equal to
// the original on the PC harness (tools/native/harness, the ABI comparison: memory outside the function's own frame,
// and the registers a caller keeps). What changes is where the values live: in host registers, not the PPCContext
// (the generated code reloads every register from memory after each guest store), and no condition registers, count
// register or frame saves; a guest frame is still made for the functions it calls, with the same layout.
#include "fifadll_pch.h"

#include "native/jnx_native_prelude.h"
#include "native/jnx_hand_ops.h"

#ifndef JNX_HAND_NAME
#define JNX_HAND_NAME(name) jnxh_##name
#endif

DECLARE_REX_FUNC(sub_82A80340);
DECLARE_REX_FUNC(sub_82827178);
DECLARE_REX_FUNC(sub_826C63B8);
DECLARE_REX_FUNC(__imp__RtlEnterCriticalSection);
DECLARE_REX_FUNC(__imp__RtlLeaveCriticalSection);

namespace {
using namespace jnx::hand;

constexpr uint32_t kFrame = 624;
constexpr uint32_t kConstK = 0x823CDAD0;     // lis -32195; addi -9520
constexpr uint32_t kConstNeg = 0x823CEDD0;   // lis -32195; addi -4656
constexpr uint32_t kConstF31 = 0x82302804;   // lis -32208; lfs 10244

// The key kind's pointers: p0 the scale, p1 the rotation, p2 the position; n the halves taken from the stream.
struct Keys {
  uint32_t p0, p1, p2, n;
};
inline Keys Pick(uint32_t kind, uint32_t rest, uint32_t s) {
  switch (kind) {
    case 0: return {rest, rest + 6, rest + 14, 0};
    case 1: return {rest, s, rest + 14, 4};
    case 2: return {rest, rest + 6, s, 3};
    case 3: return {rest, s, s + 8, 7};
    case 4: return {s, rest + 6, rest + 14, 3};
    case 5: return {s, s + 6, rest + 14, 7};
    case 6: return {s, rest + 6, s + 6, 6};
    case 7: return {s, s + 6, s + 14, 10};
    default: return {0, 0, 0, 0};
  }
}

// The skip in front of a reader's next field: a byte 10 is a pad of the next byte's length, then one byte.
inline void Skip(uint8_t* base, uint32_t reader) {
  uint32_t p = REX_LOAD_U32(reader + 4);
  if (REX_LOAD_U8(p) == 10) p += REX_LOAD_U8(p + 1);
  REX_STORE_U32(reader + 4, p + 1);
}

// A unit quaternion to the three rows of its rotation, each scaled (the sequence of loc_82A833F8).
inline void Rows(VR q, VR c118, VR c120, VR& row0, VR& row1, VR& row2) {
  const VR t2q = Add(q, q);
  const VR s3 = Shuf<0x00>(q);
  VR p7 = Shuf<0xF8>(q);
  const VR qq = Mul(q, t2q);
  const VR a155 = Shuf<0x64>(t2q);
  VR a99 = Shuf<0x9C>(t2q);
  a99 = Mul(s3, a99);
  VR b64 = Shuf<0xBF>(qq);
  p7 = Mul(p7, a155);
  const VR b164 = Shuf<0x5B>(qq);
  b64 = Sub(c118, b64);
  const VR sum = Add(p7, a99);
  const VR dif = Sub(p7, a99);
  VR r62 = Sub(b64, b164);
  VR r61 = Shuf<0xBD>(sum);
  const VR r57a = Sldoi<8>(dif, sum);
  r62 = Rlimi<57, 1>(r62, c120);
  r61 = Rlimi<57, 6>(r61, dif);
  VR r63 = Shuf<0x77>(r57a);
  VR r57 = Shuf<0xF8>(r62);
  r63 = Rlimi<228, 3>(r63, r62);
  r62 = Rlimi<57, 6>(r62, r61);
  r57 = Mrglw(r61, r57);
  row0 = r62;
  row1 = r57;
  row2 = r63;
}

// The position (stored at sp+off by the original and read back unaligned) with the fourth lane from c119.
inline VR Position(uint8_t* base, uint32_t ea, VR pos, VR c119, VR mask) {
  VR v;
  if ((ea & 0xF) == 0) {
    v = pos;  // lvlx of an aligned vector is the vector; the lvrx part adds nothing
  } else {
    Stvx(base, ea, pos);
    VR r = Lvrx(base, ea + 12);
    r = Sldoi<4>(r, r);
    v = Or(Lvlx(base, ea), r);
  }
  return Sel(v, c119, mask);
}

}  // namespace

extern "C" REX_FUNC(JNX_HAND_NAME(sub_82A82ED0)) {
  const uint64_t lr0 = ctx.lr;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t anim = ctx.r3.u32, stream = ctx.r4.u32, out = ctx.r5.u32, mask = ctx.r6.u32;
  const uint32_t root_flag = ctx.r7.u32 & 0xFF;
  const uint32_t sp = uint32_t(sp0) - kFrame;
  ctx.r1.u64 = sp0 - kFrame;
  REX_STORE_U32(sp, uint32_t(sp0));  // stwu: the back chain

  ctx.fpscr.disableFlushMode();
  const double angle = ctx.f1.f64;
  Stfs(base, sp + 684, angle);

  uint32_t reader_a = REX_LOAD_U32(stream + 0);
  const uint32_t n_bones = REX_LOAD_U32(REX_LOAD_U32(anim + 32) + 0);
  REX_STORE_U32(sp + 128, n_bones);
  Skip(base, reader_a);
  ctx.r3.u64 = reader_a;
  ctx.r4.u64 = sp + 144;
  ctx.lr = 0x82A82F40;
  sub_82A80340(ctx, base);
  Skip(base, reader_a);
  if (const uint32_t bind = REX_LOAD_U32(anim + 4)) {
    ctx.r3.u64 = out;
    ctx.r4.u64 = bind;
    ctx.r5.u64 = Mat(REX_LOAD_U32(REX_LOAD_U32(anim + 32) + 4));
    ctx.lr = 0x82A82F80;
    sub_82827178(ctx, base);
  }
  const uint32_t a_start = REX_LOAD_U32(REX_LOAD_U32(stream + 0) + 4);
  const uint32_t kinds = REX_LOAD_U32(REX_LOAD_U32(anim + 32) + 16);
  uint32_t a = a_start;
  REX_STORE_U32(sp + 96, a_start);
  ctx.r3.u64 = REX_LOAD_U32(anim + 36) + 16;
  ctx.lr = 0x82A82FA4;
  __imp__RtlEnterCriticalSection(ctx, base);
  const uint32_t restobj = REX_LOAD_U32(anim + 36);
  const uint32_t blend = REX_LOAD_U8(stream + 12);
  const uint32_t frame_no = REX_LOAD_U32(stream + 20);
  const uint32_t per_frame = REX_LOAD_U32(REX_LOAD_U32(restobj + 0));
  const uint32_t rest0 = uint32_t(int64_t(int32_t(frame_no)) * int64_t(int32_t(per_frame)) * 30) +
                         REX_LOAD_U32(restobj + 12);

  const VR c120 = [] {
    VR v;
    v.f32[3] = 3.0f;
    v.f32[2] = 3.0f;
    v.f32[1] = 0.0f;
    v.f32[0] = 1.0f;
    return v;
  }();  // vupkd3d128 vD,0,4
  const VR c118 = Shuf<0x01>(c120);
  const VR zero = SplatI(0);

  if (blend) {
    const uint32_t reader_b = REX_LOAD_U32(stream + 4);
    Skip(base, reader_b);
    ctx.r3.u64 = reader_b;
    ctx.r4.u64 = sp + 176;
    ctx.lr = 0x82A83000;
    sub_82A80340(ctx, base);
    Skip(base, reader_b);
    const uint32_t b_reader = REX_LOAD_U32(stream + 4);
    ctx.fpscr.disableFlushMode();
    const float w = Lfs(base, stream + 8);
    Stfs(base, sp + 112, w);
    const VR wv = Lvlx(base, stream + 8);
    const uint32_t b_start = REX_LOAD_U32(b_reader + 4);
    const double f30 = double(Lfs(base, kConstK));
    Stfs(base, sp + 116, w);
    Stfs(base, sp + 120, w);
    Stfs(base, sp + 124, w);
    const float one_minus_w = float(f30 - double(w));
    const VR c121 = Lvx(base, kConstNeg);
    Stfs(base, sp + 80, one_minus_w);
    Stfs(base, sp + 84, one_minus_w);
    const VR c117 = Shuf<0xFF>(wv);
    Stfs(base, sp + 88, one_minus_w);
    Stfs(base, sp + 92, one_minus_w);
    uint32_t b = b_start;
    if (n_bones != 0) {
      const VR c124 = Lvx(base, sp + 80);  // 1 - w
      const double f31 = double(Lfs(base, kConstF31));
      const VR c119 = Lvx(base, kConstK + 2720);
      const VR c125 = Lvx(base, sp + 112);  // w
      uint32_t extra = 0;
      for (uint32_t i = 0; i < REX_LOAD_U32(sp + 128); ++i) {
        const uint32_t kind = REX_LOAD_U8(kinds + i);
        const uint32_t rest = rest0 + i * 30;
        const Keys ka = Pick(kind, rest, a);
        const VR a0 = LoadUnaligned(base, ka.p0), a1 = LoadUnaligned(base, ka.p1), a2 = LoadUnaligned(base, ka.p2);
        a += ka.n * 2;
        const VR as = UnpackHalf4(a0), aq = UnpackHalf4(a1), ap = UnpackHalf4(a2);
        const Keys kb = Pick(kind, rest, b);
        const VR b1 = LoadUnaligned(base, kb.p1), b0 = LoadUnaligned(base, kb.p0), b2 = LoadUnaligned(base, kb.p2);
        b += kb.n * 2;
        const VR bq = UnpackHalf4(b1), bs = UnpackHalf4(b0), bp = UnpackHalf4(b2);
        ctx.fpscr.enableFlushMode();
        VR len = Dp<0xFF>(aq, aq);
        const VR bq_w = Mul(bq, c125);
        const VR bs_w = Mul(bs, c125);
        len = RsqrteSplat(len);  // len: Dp<0xFF>, four equal lanes
        const VR bp_w = Mul(bp, c125);
        const VR scale = Madd(as, c124, bs_w);
        const VR aqn = Mul(aq, len);
        const VR pos = Madd(ap, c124, bp_w);
        const VR dot = Dp<0xFF>(aqn, bq);
        const VR aqn_neg = Mul(aqn, c121);
        const VR side = CmpGt(dot, zero);
        const VR aq_near = Sel(aqn_neg, aqn, side);
        const VR mixed = Madd(aq_near, c124, bq_w);
        VR q = Mul(mixed, RsqrteSplat(Dp<0xFF>(mixed, mixed)));
        if (root_flag && i == 1) {
          ctx.fpscr.disableFlushModeUnconditional();
          Stfs(base, sp + 80, f31);
          Stfs(base, sp + 84, f30);
          Stfs(base, sp + 88, f31);
          const VR half = Cvt1(SplatI(1));
          const VR ang = Shuf<0xFF>(Lvlx(base, sp + 684));
          REX_STORE_U32(sp + 92, 0);
          ctx.fpscr.enableFlushModeUnconditional();
          const VR v1 = Mul(ang, half);
          std::memcpy(ctx.v1.u8, &v1, 16);
          ctx.r3.u64 = sp + 192;
          ctx.r4.u64 = sp + 160;
          ctx.lr = 0x82A8339C;
          sub_826C63B8(ctx, base);
          ctx.fpscr.enableFlushMode();
          const VR q99 = Shuf<0x9C>(q);
          const VR q3 = Shuf<0x00>(q);
          VR t = Mul(Lvx(base, sp + 80), Lvx(base, sp + 192));
          t = Rlimi<228, 1>(t, Lvx(base, sp + 160));
          VR u = Mul(t, q99);
          const VR t99 = Shuf<0x9C>(t);
          const VR t3 = Shuf<0x00>(t);
          VR d = Dp<0xEF>(t, q);
          const VR e = Mul(t3, q3);
          u = Nmsub(t99, q, u);
          d = Sub(e, d);
          VR r = Shuf<0x9C>(u);
          r = Madd(q, t3, r);
          r = Madd(t, q3, r);
          r = Rlimi<147, 1>(r, d);
          q = r;
        }
        ctx.fpscr.enableFlushMode();
        VR row0, row1, row2;
        const uint32_t slots = REX_LOAD_U32(REX_LOAD_U32(anim + 32) + 24);
        const VR m3 = Lvx(base, kConstK + 2736);
        const VR row3 = Position(base, sp + 112, pos, c119, m3);
        const int32_t slot = int16_t(REX_LOAD_U16(slots + i * 2));
        Rows(q, c118, c120, row0, row1, row2);
        const uint32_t dst = Mat(uint32_t(slot)) + out;
        Stvx(base, dst + 48, row3);
        row2 = Mul(row2, Shuf<0x55>(scale));
        row0 = Mul(row0, Shuf<0xFF>(scale));
        row1 = Mul(row1, Shuf<0xAA>(scale));
        Stvx(base, dst + 32, row2);
        Stvx(base, dst + 0, row0);
        Stvx(base, dst + 16, row1);
        if (mask != 0 && REX_LOAD_U8(uint32_t(slot) + mask) != 0) {
          const uint32_t raw = Mat(REX_LOAD_U32(REX_LOAD_U32(anim + 32) + 4)) + extra + out;
          extra += 48;
          Stvx(base, raw + 16, q);
          Stvx(base, raw + 0, scale);
          Stvx(base, raw + 32, pos);
        }
      }
    }
    // the root: the two root positions blended
    const uint32_t slots = REX_LOAD_U32(REX_LOAD_U32(anim + 32) + 24);
    const VR rb = Lvx(base, sp + 176), ra = Lvx(base, sp + 144);
    const VR one = Cvt0(SplatI(1));
    ctx.fpscr.enableFlushMode();
    const VR diff = Sub(rb, ra);
    const uint32_t root = Mat(uint32_t(int32_t(int16_t(REX_LOAD_U16(slots + 2))))) + out + 48;
    const VR rp = Madd(diff, c117, ra);
    Stvx(base, root, rp);
    Stvx(base, root, Rlimi<228, 1>(rp, one));
    const uint32_t rb_reader = REX_LOAD_U32(stream + 4);
    REX_STORE_U32(rb_reader + 4, REX_LOAD_U32(rb_reader + 4) - b_start + b);
  } else {
    if (n_bones != 0) {
      const VR c119 = Lvx(base, kConstK + 2720);
      uint32_t extra = 0;
      for (uint32_t i = 0; i < n_bones; ++i) {
        const uint32_t kind = REX_LOAD_U8(kinds + i);
        const uint32_t rest = rest0 + i * 30;
        const Keys k = Pick(kind, rest, a);
        const VR k1 = LoadUnaligned(base, k.p1), k2 = LoadUnaligned(base, k.p2), k0 = LoadUnaligned(base, k.p0);
        a += k.n * 2;
        const uint32_t slots = REX_LOAD_U32(REX_LOAD_U32(anim + 32) + 24);
        VR q = UnpackHalf4(k1);
        const VR pos = UnpackHalf4(k2);
        const VR m3 = Lvx(base, kConstK + 2736);
        ctx.fpscr.enableFlushMode();
        const VR len = RsqrteSplat(Dp<0xFF>(q, q));
        const VR scale = UnpackHalf4(k0);
        const int32_t slot = int16_t(REX_LOAD_U16(slots + i * 2));
        const VR row3 = Position(base, sp + 80, pos, c119, m3);
        const uint32_t dst = Mat(uint32_t(slot)) + out;
        q = Mul(q, len);
        Stvx(base, dst + 48, row3);
        VR row0, row1, row2;
        Rows(q, c118, c120, row0, row1, row2);
        row2 = Mul(row2, Shuf<0x55>(scale));
        row0 = Mul(row0, Shuf<0xFF>(scale));
        row1 = Mul(row1, Shuf<0xAA>(scale));
        Stvx(base, dst + 32, row2);
        Stvx(base, dst + 0, row0);
        Stvx(base, dst + 16, row1);
        if (mask != 0 && REX_LOAD_U8(uint32_t(slot) + mask) != 0) {
          const uint32_t raw = Mat(REX_LOAD_U32(REX_LOAD_U32(anim + 32) + 4)) + extra + out;
          extra += 48;
          Stvx(base, raw + 16, q);
          Stvx(base, raw + 0, scale);
          Stvx(base, raw + 32, pos);
        }
      }
    }
    const uint32_t slots = REX_LOAD_U32(REX_LOAD_U32(anim + 32) + 24);
    const VR one = Cvt0(SplatI(1));
    const VR ra = Lvx(base, sp + 144);
    const uint32_t root = Mat(uint32_t(int32_t(int16_t(REX_LOAD_U16(slots + 2))))) + out + 48;
    Stvx(base, root, ra);
    Stvx(base, root, Rlimi<228, 1>(ra, one));
  }
  {
    const uint32_t ra_reader = REX_LOAD_U32(stream + 0);
    REX_STORE_U32(ra_reader + 4, REX_LOAD_U32(ra_reader + 4) - a_start + a);
  }

  // the hierarchy: each bone's matrix times its parent's
  const uint32_t m_bones = REX_LOAD_U32(REX_LOAD_U32(anim + 32) + 4);
  if (m_bones > 1) {
    ctx.fpscr.enableFlushMode();
    uint32_t row = out + 96;
    for (uint32_t k = 1; k < m_bones; ++k, row += 64) {
      const uint32_t skel = REX_LOAD_U32(anim + 32);
      const uint32_t roots = REX_LOAD_U32(skel + 28);
      if (roots != 0 && REX_LOAD_U16(roots + k * 2) == 0xFFFF) continue;
      const VR c0 = Lvx(base, row - 32), c2 = Lvx(base, row), c1 = Lvx(base, row - 16), c3 = Lvx(base, row + 16);
      const uint32_t parent = (uint32_t(REX_LOAD_U16(REX_LOAD_U32(skel + 20) + k * 2)) << 6) + out;
      const VR p0 = Lvx(base, parent), p1 = Lvx(base, parent + 16), p2 = Lvx(base, parent + 32),
               p3 = Lvx(base, parent + 48);
      const VR o0 = Madd(p3, Shuf<0x00>(c0), Madd(p2, Shuf<0x55>(c0), Madd(p1, Shuf<0xAA>(c0), Mul(p0, Shuf<0xFF>(c0)))));
      const VR o1 = Madd(p3, Shuf<0x00>(c1), Madd(p2, Shuf<0x55>(c1), Madd(p1, Shuf<0xAA>(c1), Mul(p0, Shuf<0xFF>(c1)))));
      const VR o2 = Madd(p3, Shuf<0x00>(c2), Madd(p2, Shuf<0x55>(c2), Madd(p1, Shuf<0xAA>(c2), Mul(p0, Shuf<0xFF>(c2)))));
      const VR o3 = Madd(p3, Shuf<0x00>(c3), Madd(p2, Shuf<0x55>(c3), Madd(p1, Shuf<0xAA>(c3), Mul(p0, Shuf<0xFF>(c3)))));
      Stvx(base, row - 32, o0);
      Stvx(base, row - 16, o1);
      Stvx(base, row, o2);
      Stvx(base, row + 16, o3);
    }
  }

  ctx.r3.u64 = REX_LOAD_U32(anim + 36) + 16;
  ctx.lr = 0x82A83950;
  __imp__RtlLeaveCriticalSection(ctx, base);
  ctx.r1.u64 = sp0;
  ctx.fpscr.disableFlushMode();
  ctx.lr = lr0;
}
