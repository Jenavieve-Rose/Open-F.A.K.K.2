// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shared helpers for the unit tests.

#import "TestSupport.h"

#include "fakk/gamedata.h"

#include <cstdlib>
#include <zlib.h>

namespace fakktest {

void PutU16(std::vector<uint8_t> &out, uint16_t value)
{
    out.push_back(static_cast<uint8_t>(value & 0xFF));
    out.push_back(static_cast<uint8_t>(value >> 8));
}

void PutU32(std::vector<uint8_t> &out, uint32_t value)
{
    PutU16(out, static_cast<uint16_t>(value & 0xFFFF));
    PutU16(out, static_cast<uint16_t>(value >> 16));
}

std::vector<uint8_t> Bytes(const std::string &text)
{
    return std::vector<uint8_t>(text.begin(), text.end());
}

static std::vector<uint8_t> RawDeflate(const std::vector<uint8_t> &input)
{
    z_stream zs = {};
    deflateInit2(&zs, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    std::vector<uint8_t> out(deflateBound(&zs, static_cast<uLong>(input.size())));
    zs.next_in   = const_cast<Bytef *>(input.data());
    zs.avail_in  = static_cast<uInt>(input.size());
    zs.next_out  = out.data();
    zs.avail_out = static_cast<uInt>(out.size());
    deflate(&zs, Z_FINISH);
    out.resize(zs.total_out);
    deflateEnd(&zs);
    return out;
}

std::vector<uint8_t> BuildZip(const std::vector<ZipItem> &items, const std::string &comment)
{
    struct Record {
        uint32_t offset, crc, packed, unpacked;
        uint16_t method;
    };

    std::vector<uint8_t> zip;
    std::vector<Record>  records;

    for (const ZipItem &item : items) {
        const std::vector<uint8_t> payload = item.deflate ? RawDeflate(item.data) : item.data;
        Record                     rec;
        rec.offset   = static_cast<uint32_t>(zip.size());
        rec.crc      = static_cast<uint32_t>(crc32(crc32(0L, Z_NULL, 0), item.data.data(),
                                                   static_cast<uInt>(item.data.size())));
        if (item.corruptCrc) {
            rec.crc ^= 0xDEADBEEFu;
        }
        rec.packed   = static_cast<uint32_t>(payload.size());
        rec.unpacked = static_cast<uint32_t>(item.data.size());
        rec.method   = item.deflate ? 8 : 0;
        records.push_back(rec);

        PutU32(zip, 0x04034b50);
        PutU16(zip, 20);          // version needed
        PutU16(zip, 0);           // flags
        PutU16(zip, rec.method);
        PutU32(zip, 0);           // time and date
        PutU32(zip, rec.crc);
        PutU32(zip, rec.packed);
        PutU32(zip, rec.unpacked);
        PutU16(zip, static_cast<uint16_t>(item.name.size()));
        PutU16(zip, 0);           // extra length
        zip.insert(zip.end(), item.name.begin(), item.name.end());
        zip.insert(zip.end(), payload.begin(), payload.end());
    }

    const uint32_t centralOffset = static_cast<uint32_t>(zip.size());
    for (size_t i = 0; i < items.size(); ++i) {
        const Record &rec = records[i];
        PutU32(zip, 0x02014b50);
        PutU16(zip, 20);          // version made by
        PutU16(zip, 20);          // version needed
        PutU16(zip, 0);           // flags
        PutU16(zip, rec.method);
        PutU32(zip, 0);           // time and date
        PutU32(zip, rec.crc);
        PutU32(zip, rec.packed);
        PutU32(zip, rec.unpacked);
        PutU16(zip, static_cast<uint16_t>(items[i].name.size()));
        PutU16(zip, 0);           // extra length
        PutU16(zip, 0);           // comment length
        PutU16(zip, 0);           // disk number
        PutU16(zip, 0);           // internal attributes
        PutU32(zip, 0);           // external attributes
        PutU32(zip, rec.offset);
        zip.insert(zip.end(), items[i].name.begin(), items[i].name.end());
    }
    const uint32_t centralSize = static_cast<uint32_t>(zip.size()) - centralOffset;

    PutU32(zip, 0x06054b50);
    PutU16(zip, 0);
    PutU16(zip, 0);
    PutU16(zip, static_cast<uint16_t>(items.size()));
    PutU16(zip, static_cast<uint16_t>(items.size()));
    PutU32(zip, centralSize);
    PutU32(zip, centralOffset);
    PutU16(zip, static_cast<uint16_t>(comment.size()));
    zip.insert(zip.end(), comment.begin(), comment.end());
    return zip;
}

std::string WriteTempFile(const std::vector<uint8_t> &bytes, const char *extension)
{
    NSString *name = [NSString stringWithFormat:@"openfakk2-test-%@.%s", NSUUID.UUID.UUIDString, extension];
    NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:name];
    NSData   *data = [NSData dataWithBytes:bytes.data() length:bytes.size()];
    [data writeToFile:path atomically:YES];
    return path.fileSystemRepresentation;
}

std::string RetailDataDirectory()
{
    if (const char *fromEnv = std::getenv("FAKK2_DATA_DIR")) {
        if (fakk::LooksLikeGameDirectory(fromEnv)) {
            return fromEnv;
        }
    }

    // tests/unit/TestSupport.mm -> project root -> sibling retail folder.
    NSString *source   = @__FILE__;
    NSString *root     = source.stringByDeletingLastPathComponent.stringByDeletingLastPathComponent
                             .stringByDeletingLastPathComponent;
    NSString *fallback = [root.stringByDeletingLastPathComponent stringByAppendingPathComponent:@"Heavy Metal - FAKK 2/fakk"];
    if (fakk::LooksLikeGameDirectory(fallback.fileSystemRepresentation)) {
        return fallback.fileSystemRepresentation;
    }
    return std::string();
}

std::string ProjectPath(const char *relative)
{
    NSString *source = @__FILE__;
    NSString *root   = source.stringByDeletingLastPathComponent.stringByDeletingLastPathComponent
                         .stringByDeletingLastPathComponent;
    return [root stringByAppendingPathComponent:@(relative)].fileSystemRepresentation;
}

std::string ExampleMapsDirectory()
{
    BOOL      isDir = NO;
    NSString *path  = nil;
    if (const char *fromEnv = std::getenv("FAKK2_EXAMPLES_DIR")) {
        path = @(fromEnv);
    } else {
        path = [@(ProjectPath("..").c_str()) stringByAppendingPathComponent:@"fakk2-master/fakk/maps/example"];
    }
    if ([NSFileManager.defaultManager fileExistsAtPath:path isDirectory:&isDir] && isDir) {
        return path.stringByStandardizingPath.fileSystemRepresentation;
    }
    return std::string();
}

} // namespace fakktest
