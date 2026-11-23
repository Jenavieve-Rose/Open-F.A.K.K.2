// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - tests for the .pk3 reader and the byte reader. (Suite T0)

#include "TestSupport.h"

#include <cstdio>

#include "fakk/bytes.h"
#include "fakk/pak.h"

using fakktest::BuildZip;
using fakktest::Bytes;
using fakktest::WriteTempFile;
using fakktest::ZipItem;

static std::unique_ptr<fakk::PakFile> OpenItems(const std::vector<ZipItem> &items)
{
    std::string error;
    auto        pak = fakk::PakFile::Open(WriteTempFile(BuildZip(items), "pk3"), &error);
    if (!pak) {
        std::fprintf(stderr, "OpenItems failed: %s\n", error.c_str());
    }
    return pak;
}

static std::string Text(const std::vector<uint8_t> &bytes)
{
    return std::string(bytes.begin(), bytes.end());
}

// Bytes that deflate poorly, so the compressed payload is long enough to damage.
static std::string NoisyText(size_t length)
{
    std::string text;
    uint32_t    state = 0x2000FACEu;
    for (size_t i = 0; i < length; ++i) {
        state = state * 1664525u + 1013904223u;
        text += static_cast<char>('!' + (state >> 24) % 90);
    }
    return text;
}

#define REQUIRE_PAK(pak)          \
    XCTAssertTrue(pak != nullptr); \
    if (!pak) {                   \
        return;                   \
    }


FAKK_TEST(PakTests, testReadsStoredAndDeflatedEntries)
{
    const std::string longText(5000, 'x');
    auto pak = OpenItems({{"scripts/a.scr", Bytes("hello"), false}, {"maps/b.txt", Bytes(longText), true}});
    REQUIRE_PAK(pak);
    XCTAssertEqual(pak->entries().size(), 2u);

    std::vector<uint8_t> out;
    std::string          error;
    XCTAssertTrue(pak->read(*pak->find("scripts/a.scr"), out, &error), "%s", error.c_str());
    XCTAssertTrue(Text(out) == "hello");

    const fakk::PakEntry *deflated = pak->find("maps/b.txt");
    XCTAssertEqual(deflated->method, 8);
    XCTAssertLessThan(deflated->compressedSize, deflated->uncompressedSize);
    XCTAssertTrue(pak->read(*deflated, out, &error), "%s", error.c_str());
    XCTAssertTrue(Text(out) == longText);
}

FAKK_TEST(PakTests, testLookupIgnoresCaseAndSeparators)
{
    auto pak = OpenItems({{"Models/Julie/Julie.TIK", Bytes("tiki"), false}});
    REQUIRE_PAK(pak);
    XCTAssertTrue(pak->find("models/julie/julie.tik") != nullptr);
    XCTAssertTrue(pak->find("MODELS\\JULIE\\JULIE.TIK") != nullptr);
    XCTAssertTrue(pak->find("models/julie/julie.ti") == nullptr);
    XCTAssertTrue(pak->find("models/julie/julie.tikk") == nullptr);
    XCTAssertTrue(pak->find("") == nullptr);
}

FAKK_TEST(PakTests, testLaterDuplicateWins)
{
    auto pak = OpenItems({{"a.cfg", Bytes("first"), false}, {"A.CFG", Bytes("second"), false}});
    REQUIRE_PAK(pak);
    std::vector<uint8_t> out;
    XCTAssertTrue(pak->read(*pak->find("a.cfg"), out, nullptr));
    XCTAssertTrue(Text(out) == "second");
}

FAKK_TEST(PakTests, testExtensionAndDirectoryDetection)
{
    auto pak = OpenItems({{"maps/", {}, false}, {"maps/Intro.BSP", Bytes("x"), false}, {"dir.v2/readme", Bytes("x"), false}});
    REQUIRE_PAK(pak);
    XCTAssertTrue(pak->entries()[0].isDirectory());
    XCTAssertTrue(pak->entries()[1].extension() == "bsp");
    XCTAssertTrue(pak->entries()[2].extension().empty());
}

FAKK_TEST(PakTests, testCrcMismatchIsRejected)
{
    auto pak = OpenItems({{"bad.txt", Bytes("payload"), true, true}});
    REQUIRE_PAK(pak);
    std::vector<uint8_t> out;
    std::string          error;
    XCTAssertFalse(pak->read(*pak->find("bad.txt"), out, &error));
    XCTAssertTrue(out.empty());
    XCTAssertTrue(error.find("CRC") != std::string::npos, "%s", error.c_str());
}

FAKK_TEST(PakTests, testReadPrefixReturnsOnlyWhatWasAsked)
{
    const std::string text = NoisyText(4000);
    auto pak = OpenItems({{"big.bin", Bytes(text), true}, {"small.bin", Bytes("abc"), false}});
    REQUIRE_PAK(pak);

    std::vector<uint8_t> out;
    XCTAssertTrue(pak->readPrefix(*pak->find("big.bin"), 16, out, nullptr));
    XCTAssertTrue(Text(out) == text.substr(0, 16));

    // Asking for more than the entry holds returns the whole entry.
    XCTAssertTrue(pak->readPrefix(*pak->find("small.bin"), 100, out, nullptr));
    XCTAssertEqual(out.size(), 3u);
}

FAKK_TEST(PakTests, testArchiveCommentIsTolerated)
{
    std::string error;
    auto        bytes = BuildZip({{"a.txt", Bytes("a"), false}}, "packed by a tool that leaves a comment");
    auto        pak   = fakk::PakFile::Open(WriteTempFile(bytes, "pk3"), &error);
    REQUIRE_PAK(pak);
    XCTAssertEqual(pak->entries().size(), 1u);
}

FAKK_TEST(PakTests, testTruncatedArchiveIsRejected)
{
    auto bytes = BuildZip({{"a.txt", Bytes("some content here"), false}});
    for (size_t keep : {size_t(0), size_t(10), bytes.size() / 2, bytes.size() - 1}) {
        std::vector<uint8_t> cut(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(keep));
        std::string          error;
        XCTAssertTrue(fakk::PakFile::Open(WriteTempFile(cut, "pk3"), &error) == nullptr, "kept %zu bytes", keep);
        XCTAssertFalse(error.empty());
    }
}

FAKK_TEST(PakTests, testGarbageIsRejected)
{
    std::vector<uint8_t> junk(4096, 0x5A);
    std::string          error;
    XCTAssertTrue(fakk::PakFile::Open(WriteTempFile(junk, "pk3"), &error) == nullptr);
    XCTAssertTrue(fakk::PakFile::Open("/nonexistent/path/pak0.pk3", &error) == nullptr);
}

FAKK_TEST(PakTests, testEntryPointingOutsideArchiveIsRejected)
{
    auto bytes = BuildZip({{"a.txt", Bytes("abcdef"), false}});
    // The local-header offset is the last 4 bytes of the 46-byte central
    // entry, which starts right after the 30 + 5 + 6 byte local record.
    const size_t central = 30 + 5 + 6;
    const size_t field   = central + 42;
    bytes[field + 0] = 0xF0;
    bytes[field + 1] = 0xFF;
    bytes[field + 2] = 0xFF;
    bytes[field + 3] = 0x7F;
    std::string error;
    XCTAssertTrue(fakk::PakFile::Open(WriteTempFile(bytes, "pk3"), &error) == nullptr);
    XCTAssertTrue(error.find("outside") != std::string::npos, "%s", error.c_str());
}

FAKK_TEST(PakTests, testCorruptDeflateStreamIsRejected)
{
    const std::string text = NoisyText(3000);
    auto              bytes = BuildZip({{"z.bin", Bytes(text), true}});
    // Flip bytes in the middle of the compressed payload (after the 30 + 5 byte header).
    for (size_t i = 36; i < 44; ++i) {
        bytes[i] ^= 0xFF;
    }
    std::string error;
    auto        pak = fakk::PakFile::Open(WriteTempFile(bytes, "pk3"), &error);
    REQUIRE_PAK(pak);
    std::vector<uint8_t> out;
    XCTAssertFalse(pak->read(*pak->find("z.bin"), out, &error));
    XCTAssertTrue(out.empty());
}

FAKK_TEST(PakTests, testEntryOverTheSizeLimitIsRefused)
{
    auto bytes = BuildZip({{"big.bin", Bytes("abcdef"), true}});
    // A crafted central entry claims 2 GiB uncompressed (offset 24 of the
    // central entry); the reader must refuse before allocating.
    const size_t central = bytes.size() - 22 - 46 - 7;
    XCTAssertEqual(bytes[central], 0x50);
    XCTAssertEqual(bytes[central + 1], 0x4B);
    bytes[central + 24 + 3] = 0x80;
    std::string error;
    auto        pak = fakk::PakFile::Open(WriteTempFile(bytes, "pk3"), &error);
    REQUIRE_PAK(pak);
    std::vector<uint8_t> out;
    XCTAssertFalse(pak->read(*pak->find("big.bin"), out, &error));
    XCTAssertTrue(error.find("size limit") != std::string::npos, "%s", error.c_str());
    XCTAssertTrue(out.empty());
}

FAKK_TEST(PakTests, testByteReaderLatchesUnderrun)
{
    const uint8_t    data[] = {0x01, 0x02, 0x03, 0x04, 0x00, 0x00, 0x80, 0x3F};
    fakk::ByteReader r(data, sizeof(data));
    XCTAssertEqual(r.u32(), 0x04030201u);
    XCTAssertEqual(r.f32(), 1.0f);
    XCTAssertTrue(r.ok());
    XCTAssertEqual(r.u32(), 0u); // past the end: zero, and the reader is marked failed
    XCTAssertFalse(r.ok());
    XCTAssertFalse(r.seek(9));
    XCTAssertTrue(r.seek(8));
}

