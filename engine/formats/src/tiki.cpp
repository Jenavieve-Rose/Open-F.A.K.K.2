// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - TIKI model definitions (.tik text and .cik cache).

#include "fakk/tiki.h"

#include "fakk/script.h"
#include "util.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <map>

namespace fakk {

using detail::SetError;

namespace {

bool Fail(std::string *error, const std::string &message)
{
    SetError(error, message);
    return false;
}

std::string JoinPath(const std::string &dir, const std::string &file)
{
    std::string f = file;
    for (char &c : f) {
        c = c == '\\' ? '/' : c;
    }
    if (dir.empty()) {
        return f;
    }
    std::string d = dir;
    for (char &c : d) {
        c = c == '\\' ? '/' : c;
    }
    while (!d.empty() && d.back() == '/') {
        d.pop_back();
    }
    return d + "/" + f;
}

bool ParseFloat(const std::string &text, float &out)
{
    if (text.empty()) {
        return false;
    }
    char *end = nullptr;
    errno     = 0;
    out       = std::strtof(text.c_str(), &end);
    return end && *end == '\0' && errno == 0 && std::isfinite(out);
}

bool ParseInt(const std::string &text, int32_t &out)
{
    if (text.empty()) {
        return false;
    }
    char *end = nullptr;
    errno     = 0;
    const long long v = std::strtoll(text.c_str(), &end, 10);
    if (!end || *end != '\0' || errno != 0 || v < INT32_MIN || v > INT32_MAX) {
        return false;
    }
    out = static_cast<int32_t>(v);
    return true;
}

// Expands $include and $define into one token stream.
class Flattener {
public:
    Flattener(const TikiFileReader &reader, TikiModel &model, std::string *error)
        : reader_(reader), model_(model), error_(error)
    {
    }

    bool add(const std::string &path, size_t depth)
    {
        if (depth > kTikiMaxIncludeDepth) {
            return Fail(error_, "tiki: includes nest deeper than " + std::to_string(kTikiMaxIncludeDepth) + " at " + path);
        }
        std::string text;
        if (!reader_(path, text)) {
            return Fail(error_, "tiki: cannot read " + path);
        }
        std::vector<ScriptToken> tokens;
        std::string              tokenError;
        if (!Tokenize(text, tokens, &tokenError)) {
            return Fail(error_, path + ": " + tokenError);
        }
        const auto fileIndex = static_cast<int32_t>(files.size());
        files.push_back(path);
        for (size_t i = 0; i < tokens.size(); ++i) {
            ScriptToken t = tokens[i];
            t.file        = fileIndex;
            if (!t.quoted && EqualsNoCase(t.text, "$include")) {
                if (i + 1 >= tokens.size() || tokens[i + 1].line != t.line) {
                    return Fail(error_, path + ":" + std::to_string(t.line) + ": $include without a file");
                }
                const std::string target = substitute(tokens[++i].text);
                model_.includes.push_back(target);
                if (!add(target, depth + 1)) {
                    return false;
                }
                continue;
            }
            if (!t.quoted && EqualsNoCase(t.text, "$define")) {
                if (i + 2 >= tokens.size() || tokens[i + 1].line != t.line || tokens[i + 2].line != t.line) {
                    return Fail(error_, path + ":" + std::to_string(t.line) + ": $define needs a name and a value");
                }
                const std::string name = tokens[i + 1].text;
                std::string       value = substitute(tokens[i + 2].text);
                i += 2;
                while (i + 1 < tokens.size() && tokens[i + 1].line == t.line) { // multi-word value
                    value += " " + substitute(tokens[++i].text);
                }
                defines_[name] = value;
                continue;
            }
            t.text = substitute(t.text);
            out.push_back(std::move(t));
        }
        return true;
    }

    std::vector<ScriptToken> out;
    std::vector<std::string> files;

private:
    std::string substitute(const std::string &text) const
    {
        if (text.find('$') == std::string::npos) {
            return text;
        }
        std::string result = text;
        for (const auto &d : defines_) {
            const std::string key = "$" + d.first + "$";
            size_t            at  = 0;
            while ((at = result.find(key, at)) != std::string::npos) {
                result.replace(at, key.size(), d.second);
                at += d.second.size();
            }
        }
        return result;
    }

    const TikiFileReader              &reader_;
    TikiModel                         &model_;
    std::string                       *error_;
    std::map<std::string, std::string> defines_;
};

class Parser {
public:
    Parser(const std::vector<ScriptToken> &tokens, const std::vector<std::string> &files, TikiModel &model,
           std::string *error)
        : c_(tokens), files_(files), model_(model), error_(error)
    {
    }

    bool run()
    {
        while (!c_.atEnd()) {
            const ScriptToken &t = c_.next();
            if (EqualsNoCase(t.text, "tiki")) {
                continue;
            }
            if (EqualsNoCase(t.text, "setup")) {
                if (!open() || !setup()) {
                    return false;
                }
            } else if (EqualsNoCase(t.text, "init")) {
                if (!open() || !init()) {
                    return false;
                }
            } else if (EqualsNoCase(t.text, "animations")) {
                if (!open() || !animations()) {
                    return false;
                }
            } else if (isClose(t)) {
                model_.warnings.push_back({files_[static_cast<size_t>(t.file)], t.line, "stray } at the top level"});
            } else {
                unknown(t, "unknown section '" + t.text + "'");
                skipLineOrBlock();
            }
        }
        return true;
    }

private:
    bool err(const std::string &message)
    {
        return Fail(error_, "tiki: " + where() + ": " + message);
    }

    // FAKK2 keeps one path across includes: resolving per file, as openmohaa
    // does, leaves 19 more retail references missing.
    std::string &pathOf(const ScriptToken &)
    {
        return model_.path;
    }

    void warn(const ScriptToken &t, const std::string &message)
    {
        model_.warnings.push_back({files_[static_cast<size_t>(t.file)], t.line, message});
    }

    // The end of the file closes an open block, as the retail parser allowed.
    bool closedByEnd(const char *what)
    {
        const int32_t last = files_.empty() ? 0 : static_cast<int32_t>(files_.size() - 1);
        model_.warnings.push_back({files_[static_cast<size_t>(last)], c_.line(), std::string(what) + " closed by the end of the file"});
        return true;
    }

    std::string where() const
    {
        const size_t f = c_.atEnd() ? 0 : static_cast<size_t>(c_.peek().file);
        return (f < files_.size() ? files_[f] : model_.name) + ":" + std::to_string(c_.line());
    }

    void unknown(const ScriptToken &t, const std::string &message)
    {
        model_.unknown.push_back({files_[static_cast<size_t>(t.file)], t.line, message});
    }

    bool open()
    {
        if (c_.atEnd() || c_.next().text != "{") {
            return err("expected {");
        }
        return true;
    }

    bool isOpen() const { return !c_.atEnd() && !c_.peek().quoted && c_.peek().text == "{"; }
    bool isClose(const ScriptToken &t) const { return !t.quoted && t.text == "}"; }

    void skipLineOrBlock()
    {
        c_.restOfLine();
        if (isOpen()) {
            c_.next();
            c_.skipBlock();
        }
    }

    bool number(const std::string &text, float &out)
    {
        return ParseFloat(text, out) || err("'" + text + "' is not a number");
    }

    bool setup()
    {
        while (true) {
            if (c_.atEnd()) {
                return closedByEnd("setup");
            }
            const ScriptToken       &t    = c_.next();
            if (isClose(t)) {
                return true;
            }
            const std::string       &k    = t.text;
            std::vector<std::string> args = c_.restOfLine();
            auto                     need = [&](size_t n) {
                return args.size() >= n || err("'" + k + "' needs " + std::to_string(n) + " values");
            };
            if (EqualsNoCase(k, "scale")) {
                if (!need(1) || !number(args[0], model_.scale)) return false;
            } else if (EqualsNoCase(k, "lod_scale")) {
                if (!need(1) || !number(args[0], model_.lodScale)) return false;
            } else if (EqualsNoCase(k, "lod_bias")) {
                if (!need(1) || !number(args[0], model_.lodBias)) return false;
            } else if (EqualsNoCase(k, "radius")) {
                if (!need(1) || !number(args[0], model_.radius)) return false;
            } else if (EqualsNoCase(k, "origin") || EqualsNoCase(k, "lightoffset")) {
                float *v = EqualsNoCase(k, "origin") ? model_.origin : model_.lightOffset;
                if (!need(3) || !number(args[0], v[0]) || !number(args[1], v[1]) || !number(args[2], v[2])) return false;
            } else if (EqualsNoCase(k, "path")) {
                if (!need(1)) return false;
                pathOf(t) = args[0];
            } else if (EqualsNoCase(k, "skelmodel")) {
                if (!need(1)) return false;
                model_.skelModel = JoinPath(pathOf(t), args[0]);
            } else if (EqualsNoCase(k, "surface")) {
                if (!need(1) || !surface(t, args)) return false;
            } else {
                unknown(t, "unknown setup keyword '" + k + "'");
            }
            if (isOpen()) {
                return err("unexpected { in setup");
            }
        }
    }

    TikiSurface &surfaceNamed(const std::string &name)
    {
        for (TikiSurface &s : model_.surfaces) {
            if (EqualsNoCase(s.name, name)) {
                return s;
            }
        }
        model_.surfaces.push_back(TikiSurface());
        model_.surfaces.back().name = name;
        return model_.surfaces.back();
    }

    bool surface(const ScriptToken &t, const std::vector<std::string> &args)
    {
        TikiSurface &s = surfaceNamed(args[0]);
        if (model_.surfaces.size() > kTikiMaxSurfaces + 1) { // + "all"
            return err("more than " + std::to_string(kTikiMaxSurfaces) + " surfaces");
        }
        for (size_t i = 1; i < args.size(); ++i) {
            const std::string &a = args[i];
            if (EqualsNoCase(a, "shader") && i + 1 < args.size()) {
                const std::string &shader = args[++i];
                if (s.shaders.size() >= kTikiMaxSkins) {
                    return err("surface " + s.name + " has more than " + std::to_string(kTikiMaxSkins) + " skins");
                }
                s.shaders.push_back(shader.find('.') != std::string::npos ? JoinPath(pathOf(t), shader) : shader);
            } else if (EqualsNoCase(a, "flags") && i + 1 < args.size()) {
                const int32_t flag = surfaceFlag(args[++i]);
                if (flag == 0) {
                    unknown(t, "unknown surface flag '" + args[i] + "'");
                }
                s.setFlags |= flag;
            } else if (EqualsNoCase(a, "damage") && i + 1 < args.size()) {
                if (!number(args[++i], s.damage)) return false;
            } else if (EqualsNoCase(a, "+nodraw")) {
                s.setFlags |= kTikiSurfNoDraw;
                s.clearFlags &= ~kTikiSurfNoDraw;
            } else if (EqualsNoCase(a, "-nodraw")) {
                s.clearFlags |= kTikiSurfNoDraw;
                s.setFlags &= ~kTikiSurfNoDraw;
            } else {
                unknown(t, "unknown surface keyword '" + a + "'");
            }
        }
        return true;
    }

    static int32_t surfaceFlag(const std::string &f)
    {
        struct Flag {
            const char *name;
            int32_t     bit;
        };
        static const Flag flags[] = {{"skin1", kTikiSurfSkin1},         {"skin2", kTikiSurfSkin2},
                                     {"skin3", kTikiSurfSkin1 | kTikiSurfSkin2}, {"nodraw", kTikiSurfNoDraw},
                                     {"crossfade", kTikiSurfCrossfade}, {"nodamage", kTikiSurfNoDamage},
                                     {"nomipmaps", kTikiSurfNoMipmaps}, {"nopicmip", kTikiSurfNoPicmip}};
        for (const Flag &flag : flags) {
            if (EqualsNoCase(f, flag.name)) {
                return flag.bit;
            }
        }
        return 0;
    }

    bool init()
    {
        while (true) {
            if (c_.atEnd()) {
                return closedByEnd("init");
            }
            const ScriptToken &t = c_.next();
            if (isClose(t)) {
                return true;
            }
            if (EqualsNoCase(t.text, "server") || EqualsNoCase(t.text, "client")) {
                auto &list = EqualsNoCase(t.text, "server") ? model_.initServer : model_.initClient;
                if (!open() || !commands(list, false)) {
                    return false;
                }
            } else {
                warn(t, "'" + t.text + "' skipped inside init");
                skipLineOrBlock();
            }
        }
    }

    bool frameSpec(const ScriptToken &t, int32_t &frame)
    {
        static const struct {
            const char *name;
            int32_t     frame;
        } named[] = {{"start", kTikiFrameFirst}, {"first", kTikiFrameFirst}, {"end", kTikiFrameEnd},
                     {"last", kTikiFrameLast},   {"every", kTikiFrameEvery}, {"exit", kTikiFrameExit},
                     {"entry", kTikiFrameEntry}, {"enter", kTikiFrameEntry}};
        for (const auto &n : named) {
            if (EqualsNoCase(t.text, n.name)) {
                frame = n.frame;
                return true;
            }
        }
        return ParseInt(t.text, frame) && frame >= 0;
    }

    bool commands(std::vector<TikiCommand> &list, bool withFrames)
    {
        bool    inGroup = false;
        int32_t frame   = kTikiFrameFirst;
        while (true) {
            if (c_.atEnd()) {
                return closedByEnd("command block");
            }
            const ScriptToken &t = c_.next();
            if (isClose(t)) {
                return true;
            }
            TikiCommand cmd;
            cmd.line  = t.line;
            cmd.frame = frame;
            if (!t.quoted && (t.text == "(" || t.text == ")")) {
                // openmohaa passes these through without pairing them.
                if ((t.text == "(") == inGroup) {
                    warn(t, inGroup ? "( inside an open group" : ") with no open group");
                }
                inGroup = t.text == "(";
                cmd.args.push_back(t.text);
            } else if (withFrames && !inGroup && !frameSpec(t, cmd.frame)) {
                // No frame number: openmohaa's atoi() makes it frame 0.
                warn(t, "command '" + t.text + "' has no frame number; it runs at frame 0");
                cmd.frame = kTikiFrameFirst;
                cmd.args.push_back(t.text);
                for (std::string &a : c_.restOfLine()) {
                    cmd.args.push_back(std::move(a));
                }
            } else if (withFrames && !inGroup) {
                frame    = cmd.frame;
                cmd.args = c_.restOfLine();
                if (cmd.args.empty()) {
                    return err("frame " + t.text + " has no command");
                }
            } else {
                cmd.args.push_back(t.text);
                for (std::string &a : c_.restOfLine()) {
                    cmd.args.push_back(std::move(a));
                }
            }
            if (cmd.args.size() > kTikiMaxArgs) {
                return err("command '" + cmd.args[0] + "' has more than " + std::to_string(kTikiMaxArgs) + " arguments");
            }
            if (list.size() >= kTikiMaxEmitterCommands) {
                return err("more than " + std::to_string(kTikiMaxEmitterCommands) + " commands in one block");
            }
            list.push_back(std::move(cmd));
            if (isOpen()) {
                return err("unexpected { after a command");
            }
        }
    }

    bool animations()
    {
        while (true) {
            if (c_.atEnd()) {
                return closedByEnd("animations");
            }
            const ScriptToken &t = c_.next();
            if (isClose(t)) {
                return true;
            }
            if (!c_.onSameLine()) {
                return err("animation '" + t.text + "' has no file");
            }
            TikiAnim anim;
            anim.alias = t.text;
            anim.file  = JoinPath(pathOf(t), c_.next().text);
            if (anim.alias.size() >= kTikiMaxAliasLength || anim.file.size() >= kTikiMaxPathLength) {
                return err("animation name or file exceeds its field: " + anim.alias);
            }
            std::vector<std::string> flags = c_.restOfLine();
            for (size_t i = 0; i < flags.size(); ++i) {
                const std::string &f = flags[i];
                if (EqualsNoCase(f, "default_angles")) {
                    anim.flags |= kTikiAnimDefaultAngles;
                } else if (EqualsNoCase(f, "deltadriven")) {
                    anim.flags |= kTikiAnimDeltaDriven;
                } else if (EqualsNoCase(f, "notimecheck")) {
                    anim.flags |= kTikiAnimNoTimeCheck;
                } else if (EqualsNoCase(f, "dontrepeate")) {
                    anim.flags |= kTikiAnimDontRepeat;
                } else if (EqualsNoCase(f, "random")) {
                    anim.flags |= kTikiAnimRandom;
                } else if (EqualsNoCase(f, "crossblend") && i + 1 < flags.size()) {
                    if (!ParseInt(flags[++i], anim.crossblend) || anim.crossblend < 0) {
                        return err("bad crossblend '" + flags[i] + "'");
                    }
                } else if (EqualsNoCase(f, "weight") && i + 1 < flags.size()) {
                    if (!number(flags[++i], anim.weight)) return false;
                } else {
                    unknown(t, "unknown animation flag '" + f + "'");
                }
            }
            if (isOpen()) {
                c_.next();
                if (!animBlocks(anim)) {
                    return false;
                }
            }
            if (model_.anims.size() >= kTikiMaxAnims) {
                return err("more than " + std::to_string(kTikiMaxAnims) + " animations");
            }
            model_.anims.push_back(std::move(anim));
        }
    }

    bool animBlocks(TikiAnim &anim)
    {
        while (true) {
            if (c_.atEnd()) {
                return closedByEnd("animation block");
            }
            const ScriptToken &t = c_.next();
            if (isClose(t)) {
                return true;
            }
            if (EqualsNoCase(t.text, "server") || EqualsNoCase(t.text, "client")) {
                auto &list = EqualsNoCase(t.text, "server") ? anim.server : anim.client;
                if (!open() || !commands(list, true)) {
                    return false;
                }
            } else {
                // Only server and client belong here; anything else is a
                // structural slip in the data (a { typed for a }).
                warn(t, "'" + t.text + "' skipped inside an animation block");
                skipLineOrBlock();
            }
        }
    }

    ScriptCursor                    c_;
    const std::vector<std::string> &files_;
    TikiModel                      &model_;
    std::string                    *error_;
};

} // namespace

bool TikiSurfaceMatches(const std::string &pattern, const std::string &surface)
{
    auto same = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };
    auto equal = [&](const std::string &a, const std::string &b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), same);
    };
    if (equal(pattern, "all")) {
        return true;
    }
    const size_t star = pattern.find('*');
    if (star != std::string::npos && star > 0) {
        return surface.size() >= star && std::equal(pattern.begin(), pattern.begin() + std::ptrdiff_t(star), surface.begin(), same);
    }
    return equal(pattern, surface);
}

bool ParseTiki(const std::string &name, const TikiFileReader &reader, TikiModel &out, std::string *error)
{
    out      = TikiModel();
    out.name = name;
    Flattener flat(reader, out, error);
    if (!flat.add(name, 0)) {
        return false;
    }
    Parser parser(flat.out, flat.files, out, error);
    return parser.run();
}

// ---------------------------------------------------------------------------
// .cik

namespace {

constexpr int32_t kCikVersion      = 1;
constexpr size_t  kCikHeaderSize   = 4 + 128 + 9 * 4 + 3 * 4 + 12 * 4 + 4 + 4 + 128; // 364, before ofs_animdefs
constexpr size_t  kCikSurfaceSize  = 64 + 4 * 64 + 4 * 4 + 4 + 4 + 4;               // 348
constexpr size_t  kCikAnimDefSize  = 48 + 128 + 8 * 4;                              // 208
constexpr size_t  kCikCommandSize  = 4 + 4 + 32 * 4;                                // 136

// Reads count commands at `ofs` (relative to `base`), each argument a
// NUL-terminated string at an offset relative to its own command record.
bool ReadCikCommands(const uint8_t *data, size_t size, size_t base, int32_t count, int32_t ofs,
                     std::vector<CikCommand> &out, std::string *error)
{
    if (count == 0) {
        return true;
    }
    if (count < 0 || static_cast<size_t>(count) > kTikiMaxCommands * 64
        || !detail::RangeOk(static_cast<int64_t>(base) + ofs, static_cast<int64_t>(count) * kCikCommandSize,
                            static_cast<int64_t>(size))
        || ofs < 0) {
        return Fail(error, "cik: commands out of range");
    }
    ByteReader r(data + base + static_cast<size_t>(ofs), static_cast<size_t>(count) * kCikCommandSize);
    out.resize(static_cast<size_t>(count));
    int64_t record = static_cast<int64_t>(base) + ofs;
    for (CikCommand &cmd : out) {
        const int64_t argBase = record;
        record += static_cast<int64_t>(kCikCommandSize);
        cmd.frame            = r.i32();
        const int32_t nargs  = r.i32();
        if (nargs < 0 || static_cast<size_t>(nargs) > kTikiMaxArgs) {
            return Fail(error, "cik: argument count out of range");
        }
        int32_t argOfs[kTikiMaxArgs];
        for (int32_t &o : argOfs) {
            o = r.i32();
        }
        for (int32_t a = 0; a < nargs; ++a) {
            const int64_t at = argBase + argOfs[a];
            if (argOfs[a] < 0 || at >= static_cast<int64_t>(size)) {
                return Fail(error, "cik: argument out of range");
            }
            const auto *start = reinterpret_cast<const char *>(data + at);
            const size_t limit = size - static_cast<size_t>(at);
            size_t       len   = 0;
            while (len < limit && start[len] != '\0') {
                ++len;
            }
            if (len == limit) {
                return Fail(error, "cik: argument is not terminated");
            }
            cmd.args.emplace_back(start, len);
        }
    }
    return true;
}

} // namespace

bool LoadCik(const uint8_t *data, size_t size, CikModel &out, std::string *error)
{
    out = CikModel();
    if (data == nullptr || size < kCikHeaderSize) {
        return Fail(error, "cik: file is shorter than the header");
    }
    ByteReader r(data, size);
    const int32_t version = r.i32();
    if (version != kCikVersion) {
        return Fail(error, "cik: wrong version " + std::to_string(version));
    }
    const size_t base = 4; // dtiki_t offsets count from here
    if (!detail::ReadFixedString(r, 128, out.name)) {
        return Fail(error, "cik: name is not terminated");
    }
    const int32_t numSurfaces = r.i32();
    out.numTags               = r.i32();
    const int32_t numAnims    = r.i32();
    r.i32(); // alias_list: a pointer in the writer's memory
    const int32_t numClientInit = r.i32();
    const int32_t ofsClientInit = r.i32();
    const int32_t numServerInit = r.i32();
    const int32_t ofsServerInit = r.i32();
    const int32_t ofsSurfaces   = r.i32();
    out.loadScale = r.f32();
    out.lodScale  = r.f32();
    out.lodBias   = r.f32();
    for (float *v : {out.lightOffset, out.loadOrigin, out.mins, out.maxs}) {
        v[0] = r.f32();
        v[1] = r.f32();
        v[2] = r.f32();
    }
    out.radius = r.f32();
    r.i32(); // skelIndex: a handle in the writer's memory
    if (!detail::ReadFixedString(r, 128, out.skelName)) {
        // Unused names hold 0xFF fill in some retail files.
        out.skelName.clear();
    }
    if (numSurfaces < 0 || static_cast<size_t>(numSurfaces) > kTikiMaxSurfaces || numAnims < 0
        || static_cast<size_t>(numAnims) > kTikiMaxAnims) {
        return Fail(error, "cik: surface or animation count exceeds the limit");
    }
    if (static_cast<size_t>(numAnims) * 4 > r.remaining()) {
        return Fail(error, "cik: animation table is truncated");
    }
    std::vector<int32_t> animOfs(static_cast<size_t>(numAnims));
    for (int32_t &o : animOfs) {
        o = r.i32();
    }

    if (!detail::RangeOk(static_cast<int64_t>(base) + ofsSurfaces, static_cast<int64_t>(numSurfaces) * kCikSurfaceSize,
                         static_cast<int64_t>(size))
        || ofsSurfaces < 0) {
        return Fail(error, "cik: surfaces out of range");
    }
    ByteReader sr(data + base + static_cast<size_t>(ofsSurfaces), static_cast<size_t>(numSurfaces) * kCikSurfaceSize);
    out.surfaces.resize(static_cast<size_t>(numSurfaces));
    for (CikSurface &s : out.surfaces) {
        if (!detail::ReadFixedString(sr, 64, s.name)) {
            return Fail(error, "cik: surface name is not terminated");
        }
        std::string shaders[kTikiMaxSkins];
        for (std::string &sh : shaders) {
            detail::ReadFixedString(sr, 64, sh);
        }
        sr.skip(4 * 4); // hShader: handles in the writer's memory
        const int32_t numSkins = sr.i32();
        s.flags                = sr.i32();
        s.damage               = sr.f32();
        if (numSkins < 0 || static_cast<size_t>(numSkins) > kTikiMaxSkins) {
            return Fail(error, "cik: skin count out of range");
        }
        s.shaders.assign(shaders, shaders + numSkins);
    }

    out.anims.resize(static_cast<size_t>(numAnims));
    for (size_t a = 0; a < out.anims.size(); ++a) {
        const int64_t at = static_cast<int64_t>(base) + animOfs[a];
        if (animOfs[a] < 0 || !detail::RangeOk(at, kCikAnimDefSize, static_cast<int64_t>(size))) {
            return Fail(error, "cik: animation " + std::to_string(a) + " out of range");
        }
        ByteReader ar(data + at, kCikAnimDefSize);
        CikAnim   &anim = out.anims[a];
        if (!detail::ReadFixedString(ar, 48, anim.alias) || !detail::ReadFixedString(ar, 128, anim.file)) {
            return Fail(error, "cik: animation name is not terminated");
        }
        anim.weight    = ar.f32();
        anim.blendTime = ar.i32();
        ar.i32(); // handle
        anim.flags                = ar.i32();
        const int32_t numClient   = ar.i32();
        const int32_t ofsClient   = ar.i32();
        const int32_t numServer   = ar.i32();
        const int32_t ofsServer   = ar.i32();
        if (!ReadCikCommands(data, size, static_cast<size_t>(at), numClient, ofsClient, anim.client, error)
            || !ReadCikCommands(data, size, static_cast<size_t>(at), numServer, ofsServer, anim.server, error)) {
            return false;
        }
    }
    return ReadCikCommands(data, size, base, numClientInit, ofsClientInit, out.initClient, error)
        && ReadCikCommands(data, size, base, numServerInit, ofsServerInit, out.initServer, error);
}

} // namespace fakk
