/* Auto-generated Stage 4 differential shadow verification runner (`semantic_bridge_gen.py --emit-harness`). */
#include "semantic_bridge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HARNESS_RDRAM_BYTES (32u * 1024u * 1024u)
#define HARNESS_SCRATCH_BASE 0x00200000u
#define HARNESS_SCRATCH_STRIDE 0x1000u
#define HARNESS_SP_DEFAULT 0x01FFF000u

static uint32_t harness_prng(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static void harness_seed_buffer(uint8_t *rdram, uint32_t guest_addr, uint32_t size, uint32_t *rng) {
    uint32_t off;
    for (off = 0u; off + 4u <= size; off += 4u) {
        uint32_t v = harness_prng(rng);
        memcpy(rdram + ((guest_addr + off) & SEMANTIC_RDRAM_MASK), &v, sizeof(v));
    }
}

int main(int argc, char **argv) {
    const char *report_path = (argc > 1 && argv[1] && argv[1][0]) ? argv[1] : "build/semantic_verify_report.json";
    static const int32_t kIntVectors[8] = {0, 1, -1, 2, -5, 16, 255, 0x00010000};
    static const float kFloatVectors[8] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, -0.25f, 3.1415927f, 100.0f};
    uint32_t rng = 0x2468ACE1u;
    uint8_t *rdram = (uint8_t *)calloc(1u, HARNESS_RDRAM_BYTES);
    if (rdram == NULL) {
        fprintf(stderr, "[stage4_shadow] failed to allocate guest RDRAM\n");
        return 2;
    }

    g_semantic_verify_enabled = 1;
    g_semantic_verify_calls = 0u;
    g_semantic_verify_mismatches = 0u;
    (void)kIntVectors;
    (void)kFloatVectors;

    /* Test 8 vectors for BatchSummary_AddChunk (0x00128580) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_BatchSummary_AddChunk(rdram, &ctx);
        }
    }

    /* Test 8 vectors for WorldBounds_IsEquipSlotActive (0x0013BA70) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 368u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            bridge_WorldBounds_IsEquipSlotActive(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ItemDescriptor_GetCategory (0x0013E220) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_ItemDescriptor_GetCategory(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ItemDescriptor_IsEmpty (0x0013EE30) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_ItemDescriptor_IsEmpty(rdram, &ctx);
        }
    }

    /* Test 8 vectors for UnitController_ComputeVecYawAngle (0x0013FC10) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_UnitController_ComputeVecYawAngle(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ActorAi_Noop (0x00143890) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 132u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_ActorAi_Noop(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ActorMath_MirrorVector (0x00145ED0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            bridge_ActorMath_MirrorVector(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ActorMath_BuildBasisFromDir (0x00146020) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            ctx.f[13] = kFloatVectors[(vec + 13u) & 7u];
            ctx.f[14] = kFloatVectors[(vec + 14u) & 7u];
            bridge_ActorMath_BuildBasisFromDir(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ActorMath_BuildYawMatrixFromDirXZ (0x00146140) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            ctx.f[13] = kFloatVectors[(vec + 13u) & 7u];
            bridge_ActorMath_BuildYawMatrixFromDirXZ(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ActorMath_WrapAnglePositive (0x001462D0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            (void)rng;
            bridge_ActorMath_WrapAnglePositive(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ActorMath_DistanceBetweenVec3 (0x00146940) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_ActorMath_DistanceBetweenVec3(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ObjectBehavior_SetFlagBit3 (0x0014C870) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 288u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_ObjectBehavior_SetFlagBit3(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ObjectBehavior_NoopExit (0x0014DA00) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 288u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_ObjectBehavior_NoopExit(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ObjectBehavior_NoopStepA (0x0014DA10) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 288u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_ObjectBehavior_NoopStepA(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ObjectBehavior_NoopStepB (0x0014DA20) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 288u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_ObjectBehavior_NoopStepB(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ObjBehavior_TestSegmentAabb (0x0014F0C0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_ObjBehavior_TestSegmentAabb(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Collision_ComputeRayBounds (0x001502A0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_Collision_ComputeRayBounds(rdram, &ctx);
        }
    }

    /* Test 8 vectors for MeshIntersect_TestSegmentPlaneSweep (0x00150C00) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (3u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[7].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (3u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (4u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[8].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (4u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (5u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[9].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (5u * HARNESS_SCRATCH_STRIDE));
            bridge_MeshIntersect_TestSegmentPlaneSweep(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Collision_TestBoxSweep (0x00151B20) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            bridge_Collision_TestBoxSweep(rdram, &ctx);
        }
    }

    /* Test 8 vectors for StageEnv_InitLensEffect (0x00159480) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_StageEnv_InitLensEffect(rdram, &ctx);
        }
    }

    /* Test 8 vectors for VoiceBank_PackLightColor (0x0015B6B0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_VoiceBank_PackLightColor(rdram, &ctx);
        }
    }

    /* Test 8 vectors for LightRig_ScaleIntensities (0x0015CC40) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 160u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_LightRig_ScaleIntensities(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Particle_DistanceSqXZ (0x0015DEB0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Particle_DistanceSqXZ(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Particle_DistanceXZ (0x0015DEE0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Particle_DistanceXZ(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Particle_DistanceSq3D (0x0015DF20) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Particle_DistanceSq3D(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Particle_Distance3D (0x0015DF50) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Particle_Distance3D(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Math_LerpF32 (0x0015DF90) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            ctx.f[13] = kFloatVectors[(vec + 13u) & 7u];
            ctx.f[14] = kFloatVectors[(vec + 14u) & 7u];
            (void)rng;
            bridge_Math_LerpF32(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Math_SlerpQuat (0x0015DFA0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_Math_SlerpQuat(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Math_QuatToMat44 (0x0015E180) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Math_QuatToMat44(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Math_AxisAngleToQuat (0x0015E500) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_Math_AxisAngleToQuat(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Math_QuatToRotMat44 (0x0015E580) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Math_QuatToRotMat44(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ParticleCore_LerpNormalizeMat33 (0x0015E690) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_ParticleCore_LerpNormalizeMat33(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ParticleCore_SlerpMat33 (0x0015E730) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_ParticleCore_SlerpMat33(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ParticleCore_LerpNormalizeMat44 (0x0015E8C0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_ParticleCore_LerpNormalizeMat44(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ParticleCore_SlerpMat44 (0x0015E970) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_ParticleCore_SlerpMat44(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ParticleCore_LerpMat44 (0x0015EB20) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_ParticleCore_LerpMat44(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Math_BuildAxisRotationMatrix (0x0015EBB0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_Math_BuildAxisRotationMatrix(rdram, &ctx);
        }
    }

    /* Test 8 vectors for SpriteFx_DegToRad (0x00161030) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            (void)rng;
            bridge_SpriteFx_DegToRad(rdram, &ctx);
        }
    }

    /* Test 8 vectors for LightTex_HashLightParams (0x00164A60) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 160u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_LightTex_HashLightParams(rdram, &ctx);
        }
    }

    /* Test 8 vectors for LightTex_InitPacket (0x00164BB0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 1248u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_LightTex_InitPacket(rdram, &ctx);
        }
    }

    /* Test 8 vectors for TriggerScript_OpNoopA (0x00164CD0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_TriggerScript_OpNoopA(rdram, &ctx);
        }
    }

    /* Test 8 vectors for TriggerScript_OpNoopB (0x00164EC0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_TriggerScript_OpNoopB(rdram, &ctx);
        }
    }

    /* Test 8 vectors for TriggerScript_OpNoopC (0x00164ED0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_TriggerScript_OpNoopC(rdram, &ctx);
        }
    }

    /* Test 8 vectors for TriggerScript_OpNoopD (0x00164EF0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_TriggerScript_OpNoopD(rdram, &ctx);
        }
    }

    /* Test 8 vectors for TriggerScript_OpNoopE (0x00164F00) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_TriggerScript_OpNoopE(rdram, &ctx);
        }
    }

    /* Test 8 vectors for AnimPlayer_Noop (0x00171260) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_AnimPlayer_Noop(rdram, &ctx);
        }
    }

    /* Test 8 vectors for AnimPlayer_ComputeMatrixMaxAxisScale (0x00171550) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_AnimPlayer_ComputeMatrixMaxAxisScale(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Gfx_BuildProjectionMatrix (0x00178870) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            ctx.f[13] = kFloatVectors[(vec + 13u) & 7u];
            ctx.f[14] = kFloatVectors[(vec + 14u) & 7u];
            bridge_Gfx_BuildProjectionMatrix(rdram, &ctx);
        }
    }

    /* Test 8 vectors for EventCmd_NoOpPrimary (0x0017ABB0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_EventCmd_NoOpPrimary(rdram, &ctx);
        }
    }

    /* Test 8 vectors for EventCmd_NoOpSecondary (0x0017ABC0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_EventCmd_NoOpSecondary(rdram, &ctx);
        }
    }

    /* Test 8 vectors for RingMixer_Noop (0x0017EDB0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_RingMixer_Noop(rdram, &ctx);
        }
    }

    /* Test 8 vectors for HudStatus_NoopStub (0x00180F40) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_HudStatus_NoopStub(rdram, &ctx);
        }
    }

    /* Test 8 vectors for MovieUi_ComputePointAngle (0x00187460) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_MovieUi_ComputePointAngle(rdram, &ctx);
        }
    }

    /* Test 8 vectors for MovieUi_ApproachFloat (0x00187770) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            ctx.f[13] = kFloatVectors[(vec + 13u) & 7u];
            ctx.f[14] = kFloatVectors[(vec + 14u) & 7u];
            (void)rng;
            bridge_MovieUi_ApproachFloat(rdram, &ctx);
        }
    }

    /* Test 8 vectors for EquipMenu_GetSecondaryRingMask (0x001905E0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_EquipMenu_GetSecondaryRingMask(rdram, &ctx);
        }
    }

    /* Test 8 vectors for EquipMenu_GetPrimaryRingMask (0x00190630) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_EquipMenu_GetPrimaryRingMask(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ShopMenu_UnpackCreatureStats (0x00196D10) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (3u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[7].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (3u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (4u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[8].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (4u * HARNESS_SCRATCH_STRIDE));
            bridge_ShopMenu_UnpackCreatureStats(rdram, &ctx);
        }
    }

    /* Test 8 vectors for DialogPanel_Noop (0x001A35A0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_DialogPanel_Noop(rdram, &ctx);
        }
    }

    /* Test 8 vectors for CombatCalc_ComputeDirectDamage (0x001AB500) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_CombatCalc_ComputeDirectDamage(rdram, &ctx);
        }
    }

    /* Test 8 vectors for StageValue_ClassifyTier (0x001AFBD0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_StageValue_ClassifyTier(rdram, &ctx);
        }
    }

    /* Test 8 vectors for EquipStats_AccumulateBase (0x001D0610) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_EquipStats_AccumulateBase(rdram, &ctx);
        }
    }

    /* Test 8 vectors for EquipStats_CalcSecondaryScore (0x001D10B0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_EquipStats_CalcSecondaryScore(rdram, &ctx);
        }
    }

    /* Test 8 vectors for EquipStats_CalcPrimaryScore (0x001D1110) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_EquipStats_CalcPrimaryScore(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ItemKind_UsesWeaponOverride (0x001D1CB0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_ItemKind_UsesWeaponOverride(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ItemKind_ClassifySubType (0x001D1D50) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_ItemKind_ClassifySubType(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ItemKind_IsRangedOrStaff (0x001D1DA0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_ItemKind_IsRangedOrStaff(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ItemKind_IsDualOrThrown (0x001D1DD0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_ItemKind_IsDualOrThrown(rdram, &ctx);
        }
    }

    /* Test 8 vectors for ItemKind_IsShield (0x001D1E00) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_ItemKind_IsShield(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Projectile_DecodeHitMaskEntry (0x001D2B80) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_Projectile_DecodeHitMaskEntry(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Pad_UpdateRepeatButtons (0x001D71E0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 448u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            bridge_Pad_UpdateRepeatButtons(rdram, &ctx);
        }
    }

    /* Test 8 vectors for HudGauge_LookupCosFixed (0x001DBEA0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_HudGauge_LookupCosFixed(rdram, &ctx);
        }
    }

    /* Test 8 vectors for HudGauge_LookupSinFixed (0x001DC0F0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_HudGauge_LookupSinFixed(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_CopyVector (0x001DC328) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_CopyVector(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_CopyVector4 (0x001DC338) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_CopyVector4(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_MulMatrix (0x001DC6F8) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_MulMatrix(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_ApplyMatrix (0x001DC770) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_ApplyMatrix(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_MulVector (0x001DC7A0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_MulVector(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_FloatToFixed4 (0x001DC7B8) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_FloatToFixed4(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_FloatToInt0 (0x001DC7C8) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_FloatToInt0(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_Fixed4ToFloat (0x001DC7D8) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_Fixed4ToFloat(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_Int0ToFloat (0x001DC7E8) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_Int0ToFloat(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_AddVector (0x001DC7F8) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_AddVector(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_AddVector4 (0x001DC810) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_AddVector4(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_SubVector (0x001DC828) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_SubVector(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_SubVector4 (0x001DC840) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_SubVector4(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_ScaleVector (0x001DC858) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_Vu0_ScaleVector(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_ScaleVector4 (0x001DC870) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            ctx.f[12] = kFloatVectors[(vec + 12u) & 7u];
            bridge_Vu0_ScaleVector4(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_OuterProduct (0x001DC888) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_OuterProduct(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_BlendBasisVectors (0x001DC8A0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[6].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (2u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (3u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[7].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (3u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (4u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[8].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (4u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (5u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[9].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (5u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_BlendBasisVectors(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Vu0_NormalizeVector (0x001DC8D0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[4].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (0u * HARNESS_SCRATCH_STRIDE));
            harness_seed_buffer(rdram, (HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE)), 64u, &rng);
            ctx.r[5].u64 = (uint64_t)(HARNESS_SCRATCH_BASE + (1u * HARNESS_SCRATCH_STRIDE));
            bridge_Vu0_NormalizeVector(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Font_AlignUp (0x001E1E50) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            ctx.r[5].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 5u) & 7u];
            (void)rng;
            bridge_Font_AlignUp(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Font_CalcDmaBufferSize (0x001E1EE0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            ctx.r[5].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 5u) & 7u];
            (void)rng;
            bridge_Font_CalcDmaBufferSize(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Font_CalcWorkMemorySize (0x001E1FC8) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_Font_CalcWorkMemorySize(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Font_CalcVertexBufferSize (0x001E1FD8) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_Font_CalcVertexBufferSize(rdram, &ctx);
        }
    }

    /* Test 8 vectors for FontAux_HexDigitValue (0x001E2FF8) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_FontAux_HexDigitValue(rdram, &ctx);
        }
    }

    /* Test 8 vectors for FontAux_Noop (0x001E3DD0) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            (void)rng;
            bridge_FontAux_Noop(rdram, &ctx);
        }
    }

    /* Test 8 vectors for Font_IsSjisLeadByte (0x001E5E40) */
    {
        size_t vec;
        for (vec = 0u; vec < 8u; ++vec) {
            RecompCtx ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.r[29].u32[0] = HARNESS_SP_DEFAULT;
            ctx.r[4].u64 = (uint64_t)(int64_t)kIntVectors[(vec + 4u) & 7u];
            (void)rng;
            bridge_Font_IsSjisLeadByte(rdram, &ctx);
        }
    }

    if (SemanticVerify_WriteReport(report_path) != 0) {
        fprintf(stderr, "[stage4_shadow] warning: could not write report to %s\n", report_path);
    }
    printf("[stage4_shadow] calls=%llu mismatches=%llu report=%s\n",
           (unsigned long long)g_semantic_verify_calls,
           (unsigned long long)g_semantic_verify_mismatches,
           report_path);
    free(rdram);
    return (g_semantic_verify_calls > 0u && g_semantic_verify_mismatches == 0u) ? 0 : 1;
}
