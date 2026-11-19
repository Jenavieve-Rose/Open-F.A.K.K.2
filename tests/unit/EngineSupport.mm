// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - harness for the engine-core tests (suite T1).

#import "EngineSupport.h"

#include <fstream>
#include <sstream>

namespace enginetest {

void CoreInit()
{
    static bool done = false;
    if (done) {
        return;
    }
    done = true;

    // The order Com_Init uses.
    Z_InitMemory();
    Cmd_Init();
    Cvar_Init();
    Com_InitHunkMemory();
    com_basegame = Cvar_Get("com_basegame", BASEGAME, CVAR_INIT);
    com_protocol = Cvar_Get("com_protocol", va("%i", PROTOCOL_VERSION), CVAR_INIT);
    // Read unguarded by the clip model (cm_patch.c) and other engine code.
    developer    = Cvar_Get("developer", "0", CVAR_TEMP);
}

bool FilesystemUp(const std::string &fakkDir, const std::string &writePath, const std::string &language)
{
    CoreInit();
    if (FS_Initialized()) {
        FS_Shutdown(qtrue);
    }

    // fs_basepath is the folder that holds "fakk".
    NSString *base = [@(fakkDir.c_str()) stringByDeletingLastPathComponent];
    Cvar_Set2("fs_basepath", base.fileSystemRepresentation, qtrue);
    Cvar_Set2("fs_homepath", writePath.c_str(), qtrue);
    Cvar_Set2("fs_homeconfigpath", writePath.c_str(), qtrue);
    Cvar_Set2("fs_homedatapath", writePath.c_str(), qtrue);
    Cvar_Set2("fs_homestatepath", writePath.c_str(), qtrue);
    Cvar_Set2("fs_language", language.c_str(), qtrue);
    Cvar_Set2("fs_game", "", qtrue);

    FS_InitFilesystem();
    return FS_Initialized() && FS_ReadFile("default.cfg", NULL) > 0;
}

std::string MakeTempDirectory(const char *label)
{
    NSString *name = [NSString stringWithFormat:@"openfakk2-%s-%@", label, NSUUID.UUID.UUIDString];
    NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:name];
    [NSFileManager.defaultManager createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil];
    return path.fileSystemRepresentation;
}

bool ReadEngineFile(const std::string &qpath, std::string *out)
{
    void *buffer = NULL;
    long  length = FS_ReadFile(qpath.c_str(), &buffer);
    if (length < 0 || !buffer) {
        return false;
    }
    out->assign(static_cast<const char *>(buffer), static_cast<size_t>(length));
    FS_FreeFile(buffer);
    return true;
}

bool ReadDiskFile(const std::string &path, std::string *out)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    std::ostringstream bytes;
    bytes << in.rdbuf();
    *out = bytes.str();
    return true;
}

bool WriteDiskFile(const std::string &path, const std::string &bytes)
{
    NSString *directory = [@(path.c_str()) stringByDeletingLastPathComponent];
    [NSFileManager.defaultManager createDirectoryAtPath:directory withIntermediateDirectories:YES attributes:nil error:nil];
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

} // namespace enginetest
