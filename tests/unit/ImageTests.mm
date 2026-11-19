// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - FTX and TGA decoding (chunk 2.3, test T2.3).

#import "TestSupport.h"

#include "fakk/gamedata.h"
#include "fakk/image.h"

using fakktest::PutU16;

namespace {

std::vector<uint8_t> TgaHeader(uint8_t type, uint16_t w, uint16_t h, uint8_t bpp, uint8_t descriptor)
{
    std::vector<uint8_t> t = {0, 0, type, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    PutU16(t, w);
    PutU16(t, h);
    t.push_back(bpp);
    t.push_back(descriptor);
    return t;
}

} // namespace

@interface ImageTests : XCTestCase
@end

@implementation ImageTests

- (void)testEveryRetailTextureDecodesAndMatchesItsHeader
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(directory, data, &error), @"%s", error.c_str());
    size_t ftx = 0, tga = 0, ftxAlpha = 0;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            const std::string ext = entry.extension();
            if (ext != "ftx" && ext != "tga") {
                continue;
            }
            std::vector<uint8_t> bytes;
            XCTAssertTrue(pak->read(entry, bytes, &error), @"%s", error.c_str());
            fakk::Image image;
            if (ext == "ftx") {
                XCTAssertTrue(fakk::DecodeFtx(bytes.data(), bytes.size(), image, &error), @"%s: %s",
                              entry.name.c_str(), error.c_str());
                const uint32_t w = bytes[0] | bytes[1] << 8 | bytes[2] << 16 | static_cast<uint32_t>(bytes[3]) << 24;
                const uint32_t h = bytes[4] | bytes[5] << 8 | bytes[6] << 16 | static_cast<uint32_t>(bytes[7]) << 24;
                XCTAssertEqual(image.width, w, @"%s", entry.name.c_str());
                XCTAssertEqual(image.height, h, @"%s", entry.name.c_str());
                XCTAssertEqual(image.hasAlpha, bytes[8] != 0, @"%s", entry.name.c_str());
                // A texture flagged opaque is opaque. (53 flagged with alpha are opaque too.)
                if (!image.hasAlpha) {
                    XCTAssertTrue(fakk::ImageIsOpaque(image), @"%s", entry.name.c_str());
                }
                ftxAlpha += image.hasAlpha;
                ++ftx;
            } else {
                XCTAssertTrue(fakk::DecodeTga(bytes.data(), bytes.size(), image, &error), @"%s: %s",
                              entry.name.c_str(), error.c_str());
                XCTAssertEqual(image.width, static_cast<uint32_t>(bytes[12] | bytes[13] << 8), @"%s", entry.name.c_str());
                XCTAssertEqual(image.height, static_cast<uint32_t>(bytes[14] | bytes[15] << 8), @"%s", entry.name.c_str());
                XCTAssertEqual(image.hasAlpha, bytes[16] == 32, @"%s", entry.name.c_str());
                if (bytes[16] == 24) {
                    XCTAssertTrue(fakk::ImageIsOpaque(image), @"%s", entry.name.c_str());
                }
                ++tga;
            }
            XCTAssertEqual(image.rgba.size(), static_cast<size_t>(image.width) * image.height * 4);
        }
    }
    XCTAssertEqual(ftx, 3303u);
    XCTAssertEqual(tga, 22u);
    XCTAssertEqual(ftxAlpha, 964u);
}

- (void)testTgaOrientationRleAndGreyscale
{
    // 2x2, bottom-left origin, 24-bit BGR: file rows are bottom first.
    std::vector<uint8_t> raw = TgaHeader(2, 2, 2, 24, 0);
    const uint8_t pixels[] = {0, 0, 255, 0, 255, 0,   // bottom row: red, green
                              255, 0, 0, 255, 255, 255}; // top row: blue, white
    raw.insert(raw.end(), pixels, pixels + sizeof(pixels));
    fakk::Image image;
    std::string error;
    XCTAssertTrue(fakk::DecodeTga(raw.data(), raw.size(), image, &error), @"%s", error.c_str());
    const uint8_t expected[] = {0, 0, 255, 255, 255, 255, 255, 255, 255, 0, 0, 255, 0, 255, 0, 255};
    XCTAssertEqual(image.rgba, std::vector<uint8_t>(expected, expected + sizeof(expected)));

    // RLE 32-bit, top-left origin: a run of three, then one literal.
    std::vector<uint8_t> rle = TgaHeader(10, 2, 2, 32, 0x28);
    const uint8_t packets[] = {0x82, 1, 2, 3, 4, 0x00, 5, 6, 7, 8};
    rle.insert(rle.end(), packets, packets + sizeof(packets));
    XCTAssertTrue(fakk::DecodeTga(rle.data(), rle.size(), image, &error), @"%s", error.c_str());
    const uint8_t rleExpected[] = {3, 2, 1, 4, 3, 2, 1, 4, 3, 2, 1, 4, 7, 6, 5, 8};
    XCTAssertEqual(image.rgba, std::vector<uint8_t>(rleExpected, rleExpected + sizeof(rleExpected)));
    XCTAssertTrue(image.hasAlpha);

    std::vector<uint8_t> grey = TgaHeader(3, 1, 1, 8, 0);
    grey.push_back(77);
    XCTAssertTrue(fakk::DecodeTga(grey.data(), grey.size(), image, &error), @"%s", error.c_str());
    XCTAssertEqual(image.rgba, (std::vector<uint8_t>{77, 77, 77, 255}));
}

- (void)testMalformedImagesAreRefused
{
    fakk::Image image;
    std::string error;
    // An RLE run longer than the image.
    std::vector<uint8_t> rle = TgaHeader(10, 2, 1, 24, 0);
    const uint8_t packet[] = {0x85, 1, 2, 3};
    rle.insert(rle.end(), packet, packet + sizeof(packet));
    XCTAssertFalse(fakk::DecodeTga(rle.data(), rle.size(), image, &error));
    // Truncated pixel data, colour maps, unsupported depth and type.
    std::vector<uint8_t> shortRaw = TgaHeader(2, 4, 4, 32, 0);
    XCTAssertFalse(fakk::DecodeTga(shortRaw.data(), shortRaw.size(), image, &error));
    std::vector<uint8_t> mapped = TgaHeader(1, 1, 1, 8, 0);
    XCTAssertFalse(fakk::DecodeTga(mapped.data(), mapped.size(), image, &error));
    std::vector<uint8_t> depth = TgaHeader(2, 1, 1, 16, 0);
    XCTAssertFalse(fakk::DecodeTga(depth.data(), depth.size(), image, &error));
    // FTX shorter than its texels.
    std::vector<uint8_t> ftx = {4, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3};
    XCTAssertFalse(fakk::DecodeFtx(ftx.data(), ftx.size(), image, &error));
}

@end
