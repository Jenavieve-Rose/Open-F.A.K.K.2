// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - read-only access to .pk3 (zip) archives.

#include "fakk/pak.h"

#include "fakk/bytes.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

namespace fakk {

namespace {

constexpr uint32_t kSigEndOfCentralDir = 0x06054b50;
constexpr uint32_t kSigCentralEntry    = 0x02014b50;
constexpr uint32_t kSigLocalHeader     = 0x04034b50;
constexpr size_t   kEndOfCentralDirMin = 22;
constexpr size_t   kMaxComment         = 0xFFFF;
constexpr size_t   kCentralEntryFixed  = 46;
constexpr size_t   kLocalHeaderFixed   = 30;

void SetError(std::string *error, const std::string &message)
{
    if (error) {
        *error = message;
    }
}

bool ReadAt(int fd, uint64_t offset, void *dst, size_t count)
{
    auto  *p    = static_cast<uint8_t *>(dst);
    size_t done = 0;
    while (done < count) {
        const ssize_t n = pread(fd, p + done, count - done, static_cast<off_t>(offset + done));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (n == 0) {
            return false; // unexpected end of file
        }
        done += static_cast<size_t>(n);
    }
    return true;
}

} // namespace

std::string NormalizePakPath(std::string_view path)
{
    std::string out(path);
    for (char &c : out) {
        if (c == '\\') {
            c = '/';
        } else if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return out;
}

std::string PakEntry::extension() const
{
    const size_t slash = key.find_last_of('/');
    const size_t dot   = key.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash) || dot + 1 >= key.size()) {
        return std::string();
    }
    return key.substr(dot + 1);
}

PakFile::~PakFile()
{
    if (fd_ >= 0) {
        close(fd_);
    }
}

std::unique_ptr<PakFile> PakFile::Open(const std::string &path, std::string *error)
{
    std::unique_ptr<PakFile> pak(new PakFile());
    pak->path_ = path;
    pak->fd_   = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (pak->fd_ < 0) {
        SetError(error, path + ": " + std::strerror(errno));
        return nullptr;
    }

    struct stat st;
    if (fstat(pak->fd_, &st) != 0 || !S_ISREG(st.st_mode)) {
        SetError(error, path + ": not a regular file");
        return nullptr;
    }
    pak->fileSize_ = static_cast<uint64_t>(st.st_size);

    if (!pak->load(error)) {
        return nullptr;
    }
    return pak;
}

bool PakFile::load(std::string *error)
{
    if (fileSize_ < kEndOfCentralDirMin) {
        SetError(error, path_ + ": too small to be a zip archive");
        return false;
    }

    // The end-of-central-directory record sits at the end of the file, before
    // an optional comment of up to 64 KiB. Scan backwards for its signature.
    const size_t         tailSize = static_cast<size_t>(std::min<uint64_t>(fileSize_, kEndOfCentralDirMin + kMaxComment));
    const uint64_t       tailBase = fileSize_ - tailSize;
    std::vector<uint8_t> tail(tailSize);
    if (!ReadAt(fd_, tailBase, tail.data(), tailSize)) {
        SetError(error, path_ + ": read error");
        return false;
    }

    size_t eocd = tailSize;
    for (size_t i = tailSize - kEndOfCentralDirMin + 1; i-- > 0;) {
        ByteReader probe(tail.data() + i, tailSize - i);
        if (probe.u32() != kSigEndOfCentralDir) {
            continue;
        }
        // The comment length must account for exactly the bytes that follow.
        probe.seek(20);
        if (static_cast<size_t>(probe.u16()) == tailSize - i - kEndOfCentralDirMin) {
            eocd = i;
            break;
        }
    }
    if (eocd == tailSize) {
        SetError(error, path_ + ": end of central directory not found");
        return false;
    }

    ByteReader r(tail.data() + eocd, tailSize - eocd);
    r.skip(4);
    const uint16_t diskNumber   = r.u16();
    const uint16_t centralDisk  = r.u16();
    const uint16_t entriesHere  = r.u16();
    const uint16_t entriesTotal = r.u16();
    const uint32_t centralSize  = r.u32();
    const uint32_t centralOfs   = r.u32();

    if (diskNumber != 0 || centralDisk != 0 || entriesHere != entriesTotal) {
        SetError(error, path_ + ": multi-disk archives are not supported");
        return false;
    }
    if (entriesTotal == 0xFFFF || centralSize == 0xFFFFFFFFu || centralOfs == 0xFFFFFFFFu) {
        SetError(error, path_ + ": zip64 archives are not supported");
        return false;
    }
    if (static_cast<uint64_t>(centralOfs) + centralSize > tailBase + eocd) {
        SetError(error, path_ + ": central directory out of range");
        return false;
    }

    std::vector<uint8_t> central(centralSize);
    if (centralSize > 0 && !ReadAt(fd_, centralOfs, central.data(), centralSize)) {
        SetError(error, path_ + ": read error in central directory");
        return false;
    }

    ByteReader c(central.data(), central.size());
    entries_.reserve(entriesTotal);
    for (uint16_t i = 0; i < entriesTotal; ++i) {
        if (c.remaining() < kCentralEntryFixed || c.u32() != kSigCentralEntry) {
            SetError(error, path_ + ": corrupt central directory entry " + std::to_string(i));
            return false;
        }
        PakEntry e;
        c.skip(4);                           // version made by, version needed
        const uint16_t flags = c.u16();
        e.method             = c.u16();
        c.skip(4);                           // modification time and date
        e.crc32              = c.u32();
        e.compressedSize     = c.u32();
        e.uncompressedSize   = c.u32();
        const uint16_t nameLen    = c.u16();
        const uint16_t extraLen   = c.u16();
        const uint16_t commentLen = c.u16();
        c.skip(8);                           // disk start, internal and external attributes
        e.localHeaderOffset  = c.u32();

        if (static_cast<size_t>(nameLen) + extraLen + commentLen > c.remaining()) {
            SetError(error, path_ + ": truncated central directory entry " + std::to_string(i));
            return false;
        }
        e.name.resize(nameLen);
        c.bytes(e.name.data(), nameLen);
        c.skip(static_cast<size_t>(extraLen) + commentLen);

        if (flags & 0x0001) {
            SetError(error, path_ + ": encrypted entry '" + e.name + "' is not supported");
            return false;
        }
        if (e.method != 0 && e.method != 8) {
            SetError(error, path_ + ": entry '" + e.name + "' uses unsupported compression method "
                                + std::to_string(e.method));
            return false;
        }
        if (e.localHeaderOffset + kLocalHeaderFixed > fileSize_) {
            SetError(error, path_ + ": entry '" + e.name + "' points outside the archive");
            return false;
        }
        e.key = NormalizePakPath(e.name);
        entries_.push_back(std::move(e));
    }

    sorted_.resize(entries_.size());
    for (uint32_t i = 0; i < sorted_.size(); ++i) {
        sorted_[i] = i;
    }
    // Stable, so that when an archive holds duplicate names the later entry
    // sorts last among equals and wins lookups, as it does in the original.
    std::stable_sort(sorted_.begin(), sorted_.end(), [this](uint32_t a, uint32_t b) {
        return entries_[a].key < entries_[b].key;
    });
    return true;
}

const PakEntry *PakFile::find(std::string_view name) const
{
    const std::string key = NormalizePakPath(name);
    auto it = std::upper_bound(sorted_.begin(), sorted_.end(), key, [this](const std::string &k, uint32_t idx) {
        return k < entries_[idx].key;
    });
    if (it == sorted_.begin()) {
        return nullptr;
    }
    const PakEntry &candidate = entries_[*(it - 1)];
    return candidate.key == key ? &candidate : nullptr;
}

bool PakFile::locateData(const PakEntry &entry, uint64_t &dataOffset, std::string *error) const
{
    uint8_t header[kLocalHeaderFixed];
    if (!ReadAt(fd_, entry.localHeaderOffset, header, sizeof(header))) {
        SetError(error, path_ + ": cannot read local header of '" + entry.name + "'");
        return false;
    }
    ByteReader r(header, sizeof(header));
    if (r.u32() != kSigLocalHeader) {
        SetError(error, path_ + ": bad local header signature for '" + entry.name + "'");
        return false;
    }
    r.seek(26);
    const uint16_t nameLen  = r.u16();
    const uint16_t extraLen = r.u16();
    dataOffset              = entry.localHeaderOffset + kLocalHeaderFixed + nameLen + extraLen;
    if (dataOffset + entry.compressedSize > fileSize_) {
        SetError(error, path_ + ": data of '" + entry.name + "' runs past the end of the archive");
        return false;
    }
    return true;
}

bool PakFile::inflateEntry(const PakEntry &entry, size_t wanted, std::vector<uint8_t> &out, std::string *error) const
{
    out.clear();
    wanted = std::min<size_t>(wanted, entry.uncompressedSize);
    if (wanted == 0) {
        return true;
    }

    uint64_t dataOffset = 0;
    if (!locateData(entry, dataOffset, error)) {
        return false;
    }

    out.resize(wanted);

    if (entry.method == 0) {
        if (entry.compressedSize != entry.uncompressedSize) {
            SetError(error, path_ + ": stored entry '" + entry.name + "' has mismatched sizes");
            return false;
        }
        if (!ReadAt(fd_, dataOffset, out.data(), wanted)) {
            SetError(error, path_ + ": read error in '" + entry.name + "'");
            return false;
        }
        return true;
    }

    z_stream zs;
    std::memset(&zs, 0, sizeof(zs));
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
        SetError(error, "zlib: inflateInit2 failed");
        return false;
    }

    std::vector<uint8_t> in(64 * 1024);
    uint64_t             consumed = 0;
    bool                 ok       = true;
    zs.next_out                   = out.data();
    zs.avail_out                  = static_cast<uInt>(wanted);

    while (zs.avail_out > 0) {
        if (zs.avail_in == 0) {
            const size_t chunk = static_cast<size_t>(std::min<uint64_t>(in.size(), entry.compressedSize - consumed));
            if (chunk == 0) {
                ok = false; // compressed stream ended before producing enough output
                break;
            }
            if (!ReadAt(fd_, dataOffset + consumed, in.data(), chunk)) {
                ok = false;
                break;
            }
            consumed    += chunk;
            zs.next_in   = in.data();
            zs.avail_in  = static_cast<uInt>(chunk);
        }
        const int rc = inflate(&zs, Z_NO_FLUSH);
        if (rc == Z_STREAM_END) {
            break;
        }
        if (rc != Z_OK) {
            ok = false;
            break;
        }
    }
    inflateEnd(&zs);

    if (!ok || zs.avail_out != 0) {
        SetError(error, path_ + ": corrupt deflate stream in '" + entry.name + "'");
        out.clear();
        return false;
    }
    return true;
}

bool PakFile::read(const PakEntry &entry, std::vector<uint8_t> &out, std::string *error) const
{
    if (!inflateEntry(entry, entry.uncompressedSize, out, error)) {
        return false;
    }
    const uLong crc = crc32(crc32(0L, Z_NULL, 0), out.data(), static_cast<uInt>(out.size()));
    if (static_cast<uint32_t>(crc) != entry.crc32) {
        SetError(error, path_ + ": CRC mismatch in '" + entry.name + "'");
        out.clear();
        return false;
    }
    return true;
}

bool PakFile::readPrefix(const PakEntry &entry, size_t maxBytes, std::vector<uint8_t> &out, std::string *error) const
{
    return inflateEntry(entry, maxBytes, out, error);
}

} // namespace fakk
