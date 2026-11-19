// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - zone and hunk memory: alignment, totals past 2 GB, tag
// free and overflow detection. (Suite T1.3)

#include "EngineSupport.h"

#include <cstdint>
#include <vector>


FAKK_SETUP(EngineMemoryTests)
{
    enginetest::CoreInit();
}

static bool Aligned16(const void *pointer)
{
    return (reinterpret_cast<uintptr_t>(pointer) & 15u) == 0;
}

FAKK_TEST(EngineMemoryTests, testEveryAllocatorReturnsSixteenByteAlignedMemory)
{
    std::vector<void *> blocks;
    for (int size = 1; size <= 600; ++size) {
        void *zone = Z_Malloc(size);
        void *tagged = Z_TagMalloc(size, TAG_GAME);
        void *temp = Hunk_AllocateTempMemory(size);
        XCTAssertTrue(Aligned16(zone), "Z_Malloc(%d)", size);
        XCTAssertTrue(Aligned16(tagged), "Z_TagMalloc(%d)", size);
        XCTAssertTrue(Aligned16(temp), "Hunk_AllocateTempMemory(%d)", size);
        blocks.push_back(zone);
        blocks.push_back(tagged);
        Hunk_FreeTempMemory(temp);
    }
    for (int size = 1; size <= 200; ++size) {
        void *hunk = Hunk_Alloc(size, h_low);
        XCTAssertTrue(Aligned16(hunk), "Hunk_Alloc(%d)", size);
    }
    for (void *block : blocks) {
        Z_Free(block);
    }
    Hunk_Clear();
}

FAKK_TEST(EngineMemoryTests, testZoneMemoryIsZeroedAndIntact)
{
    unsigned char *bytes = static_cast<unsigned char *>(Z_Malloc(4096));
    bool           zero  = true;
    for (int i = 0; i < 4096; ++i) {
        zero = zero && bytes[i] == 0;
    }
    XCTAssertTrue(zero, "Z_Malloc clears memory");
    XCTAssertTrue(Z_IsIntact(bytes));
    Z_Free(bytes);
}

FAKK_TEST(EngineMemoryTests, testTagTotalsPassTwoGigabytes)
{
    // Three 768 MB blocks: 2.25 GB on one tag. Large blocks are mapped lazily,
    // so only the header and trailer pages are touched.
    const int    blockSize = 768 * 1024 * 1024;
    const size_t before    = Z_TagBytes(TAG_EXE);
    void        *blocks[3];
    for (void *&block : blocks) {
        block = Z_TagMalloc(blockSize, TAG_EXE);
        XCTAssertTrue(block != NULL);
        XCTAssertTrue(Aligned16(block));
    }
    const size_t total = Z_TagBytes(TAG_EXE) - before;
    XCTAssertGreaterThan(total, static_cast<size_t>(INT32_MAX), "totals must not wrap at 2 GB");
    XCTAssertGreaterThanOrEqual(total, 3u * static_cast<size_t>(blockSize));
    XCTAssertEqual(Z_TagBlocks(TAG_EXE), 3u);

    Z_FreeTags(TAG_EXE);
    XCTAssertEqual(Z_TagBytes(TAG_EXE), 0u);
    XCTAssertEqual(Z_TagBlocks(TAG_EXE), 0u);
}

FAKK_TEST(EngineMemoryTests, testFreeTagsReleasesOnlyThatTag)
{
    void *keep = Z_TagMalloc(64, TAG_GENERAL);
    for (int i = 0; i < 100; ++i) {
        Z_TagMalloc(32 + i, TAG_SKEL);
    }
    XCTAssertEqual(Z_TagBlocks(TAG_SKEL), 100u);
    XCTAssertGreaterThan(Z_TagBytes(TAG_SKEL), 0u);

    Z_FreeTags(TAG_SKEL);
    XCTAssertEqual(Z_TagBlocks(TAG_SKEL), 0u);
    XCTAssertEqual(Z_TagBytes(TAG_SKEL), 0u);
    XCTAssertTrue(Z_IsIntact(keep), "other tags are untouched");
    Z_Free(keep);
}

FAKK_TEST(EngineMemoryTests, testOverrunPastTheEndIsDetected)
{
    for (int size = 1; size <= 64; ++size) {
        unsigned char *bytes = static_cast<unsigned char *>(Z_Malloc(size));
        XCTAssertTrue(Z_IsIntact(bytes));

        // One byte past the end lands on the trailer.
        const unsigned char saved = bytes[size];
        bytes[size] = static_cast<unsigned char>(saved ^ 0x5A);
        XCTAssertFalse(Z_IsIntact(bytes), "one-byte overrun of a %d-byte block", size);

        bytes[size] = saved;   // repair, or Z_Free would stop the process
        XCTAssertTrue(Z_IsIntact(bytes));
        Z_Free(bytes);
    }
}

FAKK_TEST(EngineMemoryTests, testHunkBudgetDefaultsTo256MegabytesAndTracksUse)
{
    cvar_t *megs = Cvar_Get("com_hunkmegs", "", 0);
    XCTAssertEqual(megs->integer, DEF_COMHUNKMEGS);
    XCTAssertEqual(DEF_COMHUNKMEGS, 256);

    Hunk_Clear();
    XCTAssertEqual(Hunk_BytesUsed(), 0u);
    XCTAssertEqual(Hunk_MemoryRemaining(), 256 * 1024 * 1024);

    void *block = Hunk_Alloc(1 << 20, h_high);
    XCTAssertTrue(block != NULL);
    XCTAssertGreaterThanOrEqual(Hunk_BytesUsed(), static_cast<size_t>(1 << 20));
    XCTAssertEqual(static_cast<size_t>(Hunk_MemoryRemaining()), 256u * 1024 * 1024 - Hunk_BytesUsed());

    Hunk_Clear();
    XCTAssertEqual(Hunk_BytesUsed(), 0u);
}

FAKK_TEST(EngineMemoryTests, testConstantStringsAreNeverFreed)
{
    const char *empty = Z_EmptyStringPointer();
    const char *seven = Z_NumberStringPointer('7');   // takes the digit character
    XCTAssertEqual(empty[0], '\0');
    XCTAssertEqual(seven[0], '7');
    Z_Free(const_cast<char *>(empty));   // a no-op for constant blocks
    Z_Free(const_cast<char *>(seven));
    XCTAssertTrue(Z_IsIntact(empty));
}

