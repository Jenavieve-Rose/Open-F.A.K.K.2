// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shared helpers for the unit tests.

#include "TestSupport.h"

#include "fakk/gamedata.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <zlib.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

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

namespace {

// A name no other test process will pick.
std::string UniqueName(const char *label)
{
    static std::atomic<unsigned> counter{0};
    std::random_device           random;
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::string("openfakk2-") + label + "-" + std::to_string(now) + "-" + std::to_string(random()) + "-"
         + std::to_string(counter++);
}

// The project root: FAKK2_SOURCE_DIR from the build, else three levels above this file.
fs::path ProjectRoot()
{
#ifdef FAKK2_SOURCE_DIR
    return fs::path(FAKK2_SOURCE_DIR);
#else
    return fs::path(__FILE__).parent_path().parent_path().parent_path();
#endif
}

std::string Generic(const fs::path &path) { return path.lexically_normal().generic_string(); }

} // namespace

std::string WriteTempFile(const std::vector<uint8_t> &bytes, const char *extension)
{
    const fs::path path = fs::temp_directory_path() / (UniqueName("test") + "." + extension);
    std::ofstream  out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return Generic(path);
}

std::string MakeTempDirectory(const char *label)
{
    const fs::path path = fs::temp_directory_path() / UniqueName(label);
    std::error_code ignored;
    fs::create_directories(path, ignored);
    return Generic(path);
}

bool MakeDirectories(const std::string &path)
{
    std::error_code error;
    fs::create_directories(fs::path(path), error);
    return fs::is_directory(fs::path(path));
}

void RemoveTree(const std::string &path)
{
    std::error_code ignored;
    fs::remove_all(fs::path(path), ignored);
}

bool CopyDiskFile(const std::string &from, const std::string &to)
{
    std::error_code error;
    return fs::copy_file(fs::path(from), fs::path(to), fs::copy_options::overwrite_existing, error);
}

bool LinkFile(const std::string &target, const std::string &link)
{
    std::error_code error;
    fs::create_symlink(fs::path(target), fs::path(link), error);
    if (!error) {
        return true;
    }
    error.clear();
    fs::create_hard_link(fs::path(target), fs::path(link), error);
    return !error || CopyDiskFile(target, link);
}

bool WriteBytes(const std::string &path, const std::vector<uint8_t> &bytes)
{
    std::ofstream out(fs::path(path), std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

std::vector<std::string> ListDirectory(const std::string &path)
{
    std::vector<std::string> names;
    std::error_code          error;
    for (const auto &entry : fs::directory_iterator(fs::path(path), error)) {
        names.push_back(entry.path().filename().generic_string());
    }
    std::sort(names.begin(), names.end());
    return names;
}

bool HasExtension(const std::string &name, const char *extension)
{
    const std::string suffix = std::string(".") + extension;
    if (name.size() < suffix.size()) {
        return false;
    }
    for (size_t i = 0; i < suffix.size(); ++i) {
        const char c = name[name.size() - suffix.size() + i];
        if (static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c) != suffix[i]) {
            return false;
        }
    }
    return true;
}

bool IsDirectory(const std::string &path)
{
    std::error_code error;
    return fs::is_directory(fs::path(path), error);
}

std::string ParentDirectory(const std::string &path) { return Generic(fs::path(path).parent_path()); }

std::string ExecutableDirectory()
{
#if defined(_WIN32)
    wchar_t buffer[MAX_PATH * 4];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])));
    return Generic(fs::path(std::wstring(buffer, length)).parent_path());
#else
    // The image holding this function: the fakktests program, or the test bundle's binary.
    Dl_info info{};
    if (dladdr(reinterpret_cast<const void *>(&ExecutableDirectory), &info) && info.dli_fname) {
        return Generic(fs::absolute(fs::path(info.dli_fname)).parent_path());
    }
    return Generic(fs::current_path());
#endif
}

std::string FindTool(const char *name)
{
    std::string file = name;
#if defined(_WIN32)
    file += ".exe";
#endif
    // Beside the tests (CMake), or beside the .xctest bundle (Xcode: Bundle/Contents/MacOS/binary).
    fs::path dir = fs::path(ExecutableDirectory());
    for (int up = 0; up < 4 && !dir.empty(); ++up, dir = dir.parent_path()) {
        std::error_code error;
        if (fs::exists(dir / file, error)) {
            return Generic(dir / file);
        }
    }
    return std::string();
}

int RunProcess(const std::string &program, const std::vector<std::string> &arguments,
               const std::vector<std::pair<std::string, std::string>> &environment, std::string *output)
{
    // Through the shell, with the output captured in a file: portable and enough for tests.
    const std::string capture = WriteTempFile({}, "log");
    auto quote = [](const std::string &s) {
#if defined(_WIN32)
        return "\"" + s + "\"";
#else
        std::string q = "'";
        for (char c : s) {
            q += c == '\'' ? std::string("'\\''") : std::string(1, c);
        }
        return q + "'";
#endif
    };
    std::string command;
    for (const auto &kv : environment) {
#if defined(_WIN32)
        _putenv_s(kv.first.c_str(), kv.second.c_str());
#else
        command += kv.first + "=" + quote(kv.second) + " ";
#endif
    }
    command += quote(program);
    for (const std::string &a : arguments) {
        command += " " + quote(a);
    }
    command += " > " + quote(capture) + " 2>&1";
#if defined(_WIN32)
    command = "\"" + command + "\""; // cmd /c strips one pair of outer quotes
#endif
    const int status = std::system(command.c_str());
    if (output) {
        std::ifstream in(fs::path(capture), std::ios::binary);
        output->assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    std::error_code ignored;
    fs::remove(fs::path(capture), ignored);
#if defined(_WIN32)
    return status;
#else
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

std::string RetailDataDirectory()
{
    if (const char *fromEnv = std::getenv("FAKK2_DATA_DIR")) {
        if (fakk::LooksLikeGameDirectory(fromEnv)) {
            return fromEnv;
        }
    }
    // The retail folder beside the project.
    const fs::path fallback = ProjectRoot().parent_path() / "Heavy Metal - FAKK 2" / "fakk";
    if (fakk::LooksLikeGameDirectory(Generic(fallback))) {
        return Generic(fallback);
    }
    return std::string();
}

std::string ProjectPath(const char *relative) { return Generic(ProjectRoot() / relative); }

std::string ExampleMapsDirectory()
{
    fs::path path;
    if (const char *fromEnv = std::getenv("FAKK2_EXAMPLES_DIR")) {
        path = fromEnv;
    } else {
        path = ProjectRoot().parent_path() / "fakk2-master" / "fakk" / "maps" / "example";
    }
    std::error_code error;
    return fs::is_directory(path, error) ? Generic(fs::absolute(path)) : std::string();
}

} // namespace fakktest
