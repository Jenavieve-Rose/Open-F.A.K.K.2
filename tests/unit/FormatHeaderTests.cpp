// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - tests for the BSP and FTX header parsers. (Suite T0)

#include "TestSupport.h"

#include <cstring>

#include "fakk/bsp.h"
#include "fakk/ftx.h"

using fakktest::PutU32;

// A syntactically valid header whose lumps sit back to back after it, each
// holding `records` records.
static std::vector<uint8_t> MakeBspHeader(uint32_t records, uint64_t *fileSize)
{
    std::vector<uint8_t> out;
    PutU32(out, fakk::kBspIdent);
    PutU32(out, static_cast<uint32_t>(fakk::kBspVersion));
    PutU32(out, 0x12345678);
    uint32_t offset = static_cast<uint32_t>(fakk::kBspHeaderSize);
    for (int i = 0; i < fakk::kBspLumpCount; ++i) {
        const uint32_t length = records * static_cast<uint32_t>(fakk::BspLumpRecordSize(i));
        PutU32(out, offset);
        PutU32(out, length);
        offset += length;
    }
    if (fileSize) {
        *fileSize = offset;
    }
    return out;
}

static void PatchU32(std::vector<uint8_t> &bytes, size_t at, uint32_t value)
{
    bytes[at + 0] = static_cast<uint8_t>(value);
    bytes[at + 1] = static_cast<uint8_t>(value >> 8);
    bytes[at + 2] = static_cast<uint8_t>(value >> 16);
    bytes[at + 3] = static_cast<uint8_t>(value >> 24);
}

static size_t LumpField(int lump, bool length)
{
    return 12 + static_cast<size_t>(lump) * 8 + (length ? 4 : 0);
}


FAKK_TEST(BspHeaderTests, testHeaderConstantsMatchRitualFormat)
{
    XCTAssertEqual(fakk::kBspHeaderSize, 172u);
    XCTAssertEqual(static_cast<int>(fakk::kBspLumpCount), 20);
    const char ident[4] = {'F', 'A', 'K', 'K'};
    uint32_t   value;
    memcpy(&value, ident, 4);
    XCTAssertEqual(value, fakk::kBspIdent);
    XCTAssertEqual(fakk::BspLumpRecordSize(fakk::kLumpSurfaces), 108u);
    XCTAssertEqual(fakk::BspLumpRecordSize(fakk::kLumpDrawVerts), 44u);
    XCTAssertEqual(fakk::BspLumpRecordSize(fakk::kLumpLightDefs), 52u);
    XCTAssertEqual(fakk::BspLumpRecordSize(-1), 0u);
    XCTAssertEqual(fakk::BspLumpRecordSize(fakk::kBspLumpCount), 0u);
    XCTAssertTrue(std::string(fakk::BspLumpName(fakk::kLumpEntities)) == "entities");
}

FAKK_TEST(BspHeaderTests, testParsesAndValidatesWellFormedHeader)
{
    uint64_t        fileSize = 0;
    auto            bytes    = MakeBspHeader(3, &fileSize);
    fakk::BspHeader header;
    std::string     error;
    XCTAssertTrue(fakk::ParseBspHeader(bytes.data(), bytes.size(), header, &error), "%s", error.c_str());
    XCTAssertEqual(header.checksum, 0x12345678u);
    XCTAssertEqual(header.lumps[fakk::kLumpPlanes].length, 48u);
    XCTAssertTrue(fakk::ValidateBspLumps(header, fileSize, &error), "%s", error.c_str());
}

FAKK_TEST(BspHeaderTests, testRejectsShortBufferWrongIdentAndWrongVersion)
{
    auto            bytes = MakeBspHeader(1, nullptr);
    fakk::BspHeader header;
    std::string     error;

    XCTAssertFalse(fakk::ParseBspHeader(bytes.data(), bytes.size() - 1, header, &error));
    XCTAssertFalse(fakk::ParseBspHeader(nullptr, 0, header, &error));

    auto wrongIdent = bytes;
    PatchU32(wrongIdent, 0, 0x35313032); // "2015", the Allied Assault ident
    XCTAssertFalse(fakk::ParseBspHeader(wrongIdent.data(), wrongIdent.size(), header, &error));
    XCTAssertTrue(error.find("ident") != std::string::npos);

    auto wrongVersion = bytes;
    PatchU32(wrongVersion, 4, 19);
    XCTAssertFalse(fakk::ParseBspHeader(wrongVersion.data(), wrongVersion.size(), header, &error));
    XCTAssertTrue(error.find("version") != std::string::npos);
}

FAKK_TEST(BspHeaderTests, testRejectsLumpPastEndOfFile)
{
    uint64_t        fileSize = 0;
    auto            bytes    = MakeBspHeader(2, &fileSize);
    fakk::BspHeader header;
    std::string     error;
    XCTAssertTrue(fakk::ParseBspHeader(bytes.data(), bytes.size(), header, nullptr));
    XCTAssertFalse(fakk::ValidateBspLumps(header, fileSize - 1, &error));
    XCTAssertTrue(error.find("lightdefs") != std::string::npos, "%s", error.c_str());
}

FAKK_TEST(BspHeaderTests, testRejectsOffsetPlusLengthOverflow)
{
    uint64_t fileSize = 0;
    auto     bytes    = MakeBspHeader(1, &fileSize);
    PatchU32(bytes, LumpField(fakk::kLumpEntities, false), 0xFFFFFFF0u);
    PatchU32(bytes, LumpField(fakk::kLumpEntities, true), 0x00000020u);
    fakk::BspHeader header;
    XCTAssertTrue(fakk::ParseBspHeader(bytes.data(), bytes.size(), header, nullptr));
    XCTAssertFalse(fakk::ValidateBspLumps(header, fileSize, nullptr));
}

FAKK_TEST(BspHeaderTests, testRejectsLumpInsideHeader)
{
    uint64_t fileSize = 0;
    auto     bytes    = MakeBspHeader(1, &fileSize);
    PatchU32(bytes, LumpField(fakk::kLumpPlanes, false), 16);
    fakk::BspHeader header;
    std::string     error;
    XCTAssertTrue(fakk::ParseBspHeader(bytes.data(), bytes.size(), header, nullptr));
    XCTAssertFalse(fakk::ValidateBspLumps(header, fileSize, &error));
    XCTAssertTrue(error.find("planes") != std::string::npos, "%s", error.c_str());
}

FAKK_TEST(BspHeaderTests, testRejectsPartialRecord)
{
    uint64_t fileSize = 0;
    auto     bytes    = MakeBspHeader(2, &fileSize);
    PatchU32(bytes, LumpField(fakk::kLumpNodes, true), 36 + 35);
    fakk::BspHeader header;
    std::string     error;
    XCTAssertTrue(fakk::ParseBspHeader(bytes.data(), bytes.size(), header, nullptr));
    XCTAssertFalse(fakk::ValidateBspLumps(header, fileSize + 1000, &error));
    XCTAssertTrue(error.find("nodes") != std::string::npos, "%s", error.c_str());
}

FAKK_TEST(BspHeaderTests, testEmptyLumpsAreAllowed)
{
    auto            bytes = MakeBspHeader(0, nullptr);
    fakk::BspHeader header;
    XCTAssertTrue(fakk::ParseBspHeader(bytes.data(), bytes.size(), header, nullptr));
    XCTAssertTrue(fakk::ValidateBspLumps(header, fakk::kBspHeaderSize, nullptr));
}


static std::vector<uint8_t> MakeFtx(uint32_t width, uint32_t height, uint32_t alpha)
{
    std::vector<uint8_t> out;
    PutU32(out, width);
    PutU32(out, height);
    PutU32(out, alpha);
    return out;
}

FAKK_TEST(FtxHeaderTests, testParsesHeaderAndComputesSize)
{
    auto            bytes = MakeFtx(256, 128, 1);
    fakk::FtxHeader header;
    std::string     error;
    XCTAssertTrue(fakk::ParseFtxHeader(bytes.data(), bytes.size(), header, &error), "%s", error.c_str());
    XCTAssertEqual(header.width, 256u);
    XCTAssertEqual(header.height, 128u);
    XCTAssertTrue(header.hasAlpha);
    XCTAssertEqual(fakk::FtxBaseLevelBytes(header), 256u * 128u * 4u);
    XCTAssertTrue(fakk::ValidateFtxSize(header, 12 + 256 * 128 * 4, nullptr));
    XCTAssertFalse(fakk::ValidateFtxSize(header, 12 + 256 * 128 * 4 - 1, &error));
}

FAKK_TEST(FtxHeaderTests, testRejectsImplausibleHeaders)
{
    fakk::FtxHeader header;
    auto            zero = MakeFtx(0, 64, 0);
    XCTAssertFalse(fakk::ParseFtxHeader(zero.data(), zero.size(), header, nullptr));
    auto huge = MakeFtx(64, 0x7FFFFFFF, 0);
    XCTAssertFalse(fakk::ParseFtxHeader(huge.data(), huge.size(), header, nullptr));
    auto negative = MakeFtx(0xFFFFFFFF, 64, 0); // a negative int in the original format
    XCTAssertFalse(fakk::ParseFtxHeader(negative.data(), negative.size(), header, nullptr));
    auto good = MakeFtx(64, 64, 0);
    XCTAssertFalse(fakk::ParseFtxHeader(good.data(), good.size() - 1, header, nullptr));
    XCTAssertFalse(fakk::ParseFtxHeader(nullptr, 12, header, nullptr));
}

FAKK_TEST(FtxHeaderTests, testLargestAllowedTextureDoesNotOverflow)
{
    auto            bytes = MakeFtx(fakk::kFtxMaxDimension, fakk::kFtxMaxDimension, 0);
    fakk::FtxHeader header;
    XCTAssertTrue(fakk::ParseFtxHeader(bytes.data(), bytes.size(), header, nullptr));
    XCTAssertEqual(fakk::FtxBaseLevelBytes(header), 4096ull * 4096ull * 4ull);
}

