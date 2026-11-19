// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shader scripts.

#include "fakk/shader.h"

#include "fakk/script.h"
#include "util.h"

#include <set>

namespace fakk {

using detail::Lower;
using detail::SetError;

namespace {

bool Fail(std::string *error, const std::string &message)
{
    SetError(error, message);
    return false;
}

using Words = std::set<std::string>;

// General (outside a stage) keywords.
const Words kGeneral = {
    "cull", "deformvertexes", "entitymergable", "fogonly", "fogparms", "force32bit", "light", "nomipmaps",
    "nopicmip", "polygonoffset", "portal", "portalsky", "skyparms", "sort", "spritegen", "spritescale",
    "subdivisions", "surfaceangle", "surfacecolor", "surfacedensity", "surfacelight", "surfaceparm", "tesssize",
};

// Stage keywords.
const Words kStage = {
    "alphafunc", "alphagen", "animmap", "blendfunc", "clampmap", "depthfunc", "depthmask", "depthwrite", "detail",
    "map", "nextbundle", "nodepthtest", "nomipmaps", "nopicmip", "rgbgen", "tcgen", "tcmod",
};

// Enumerated first arguments.
const std::map<std::string, Words> kValues = {
    {"cull", {"front", "back", "none", "disable", "twosided", "backside", "backsided"}},
    {"deformvertexes", {"wave", "normal", "bulge", "move", "projectionshadow", "autosprite", "autosprite2", "text0",
                        "text1", "text2", "text3", "text4", "text5", "text6", "text7", "flap"}},
    {"surfaceparm", {"water", "slime", "lava", "playerclip", "monsterclip", "weaponclip", "nodrop", "nonsolid",
                     "origin", "trans", "detail", "structural", "areaportal", "fog", "sky", "lightfilter",
                     "alphashadow", "hint", "slick", "noimpact", "nomarks", "ladder", "nodamage", "nosteps",
                     "nodraw", "nolightmap", "pointlight", "metalsteps", "nodlight", "dust", "cameraclip",
                     "castshadow", "ricochet", "dirt", "glass", "metal", "rock", "stone", "wood", "grill", "flesh",
                     "paper", "grass", "mud", "puddle", "gravel", "sand", "fence", "nonsolidclip"}},
    {"rgbgen", {"identity", "identitylighting", "lightingdiffuse", "wave", "colorwave", "const", "constant",
                "entity", "oneminusentity", "vertex", "exactvertex", "oneminusvertex", "global", "fromclient",
                "fromentity", "lightinggrid", "lightingspherical"}},
    {"alphagen", {"identity", "constant", "const", "entity", "oneminusentity", "vertex", "oneminusvertex", "dot",
                  "oneminusdot", "lightingspecular", "skyalpha", "oneminusskyalpha", "portal", "wave", "global",
                  "fromclient", "fromentity"}},
    {"tcgen", {"base", "texture", "lightmap", "environment", "vector"}},
    {"tcmod", {"scroll", "scale", "rotate", "turb", "stretch", "transform", "offset", "macro", "parallax"}},
    {"alphafunc", {"gt0", "lt128", "ge128"}},
    {"depthfunc", {"lequal", "equal"}},
    {"sort", {"portal", "sky", "opaque", "decal", "seethrough", "banner", "additive", "nearest", "underwater"}},
    {"spritegen", {"parallel", "parallel_oriented", "parallel_upright", "oriented"}},
};

const Words kBlendShort  = {"add", "filter", "blend"};
const Words kBlendFactor = {"gl_one", "gl_zero", "gl_dst_color", "gl_one_minus_dst_color", "gl_src_alpha",
                            "gl_one_minus_src_alpha", "gl_dst_alpha", "gl_one_minus_dst_alpha", "gl_src_color",
                            "gl_one_minus_src_color", "gl_src_alpha_saturate"};
const Words kWaveforms   = {"sin", "square", "triangle", "sawtooth", "inversesawtooth", "noise"};
const Words kConditions  = {"0", "1", "mtex", "no_mtex"};

class Parser {
public:
    Parser(const std::string &file, const std::vector<ScriptToken> &tokens, ShaderFile &out, std::string *error)
        : file_(file), c_(tokens), out_(out), error_(error)
    {
    }

    bool run()
    {
        while (!c_.atEnd()) {
            const ScriptToken &name = c_.next();
            if (!name.quoted && (name.text == "{" || name.text == "}")) {
                return err(name.line, "expected a shader name, found " + name.text);
            }
            if (c_.atEnd() || c_.peek().text != "{") {
                return err(name.line, "shader " + name.text + " has no body");
            }
            c_.next();
            ShaderDef def;
            def.name = name.text;
            def.file = file_;
            def.line = name.line;
            if (!body(def)) {
                return false;
            }
            if (out_.shaders.size() >= kShaderMaxPerFile) {
                return err(name.line, "too many shaders");
            }
            out_.shaders.push_back(std::move(def));
        }
        return true;
    }

private:
    bool err(int32_t line, const std::string &message)
    {
        return Fail(error_, "shader: " + file_ + ":" + std::to_string(line) + ": " + message);
    }

    void unknown(int32_t line, const std::string &shader, const std::string &message)
    {
        out_.unknown.push_back({file_, line, shader + ": " + message});
    }

    // Reads one keyword line (the keyword token already taken).
    ShaderLine readLine(const ScriptToken &keyword)
    {
        ShaderLine l;
        l.line = keyword.line;
        l.args.push_back(keyword.text);
        for (std::string &a : c_.restOfLine()) {
            l.args.push_back(std::move(a));
        }
        l.condition = condition_.empty() ? "" : condition_.back();
        return l;
    }

    // `if` and `endif` may appear at either level. True when consumed.
    bool conditional(const ScriptToken &t, const std::string &shader, bool &failed)
    {
        const std::string k = Lower(t.text);
        if (k == "if") {
            const std::vector<std::string> args = c_.restOfLine();
            const std::string               v    = args.empty() ? "" : Lower(args[0]);
            if (!kConditions.count(v)) {
                unknown(t.line, shader, "unknown if condition '" + v + "'");
            }
            condition_.push_back(v);
            return true;
        }
        if (k == "endif") {
            if (condition_.empty()) {
                failed = !err(t.line, "endif without if");
            } else {
                condition_.pop_back();
            }
            c_.restOfLine();
            return true;
        }
        return false;
    }

    void checkValues(const ShaderLine &l, const std::string &shader)
    {
        const std::string k = Lower(l.args[0]);
        auto              v = kValues.find(k);
        if (k == "blendfunc") {
            const std::string a = l.args.size() > 1 ? Lower(l.args[1]) : "";
            if (kBlendShort.count(a)) {
                return;
            }
            const std::string b = l.args.size() > 2 ? Lower(l.args[2]) : "";
            if (!kBlendFactor.count(a) || !kBlendFactor.count(b)) {
                unknown(l.line, shader, "unknown blend mode '" + a + " " + b + "'");
            }
            return;
        }
        if (v != kValues.end()) {
            const std::string a = l.args.size() > 1 ? Lower(l.args[1]) : "";
            // cull with no value means front.
            if (!(k == "cull" && a.empty()) && !v->second.count(a)) {
                unknown(l.line, shader, "unknown " + k + " value '" + a + "'");
            }
        }
        // Waveforms: rgbGen wave, alphaGen wave, tcMod stretch, deformVertexes wave/move.
        size_t fn = 0;
        if ((k == "rgbgen" || k == "alphagen") && l.args.size() > 2 && Lower(l.args[1]) == "wave") {
            fn = 2;
        } else if (k == "rgbgen" && l.args.size() > 5 && Lower(l.args[1]) == "colorwave") {
            fn = 5; // colorwave r g b func ...
        } else if (k == "tcmod" && l.args.size() > 2 && Lower(l.args[1]) == "stretch") {
            fn = 2;
        } else if (k == "deformvertexes" && l.args.size() > 3 && Lower(l.args[1]) == "wave") {
            fn = 3;
        } else if (k == "deformvertexes" && l.args.size() > 5 && Lower(l.args[1]) == "move") {
            fn = 5;
        }
        if (fn && !kWaveforms.count(Lower(l.args[fn]))) {
            unknown(l.line, shader, "unknown waveform '" + l.args[fn] + "'");
        }
    }

    bool body(ShaderDef &def)
    {
        const size_t depth = condition_.size();
        while (true) {
            if (c_.atEnd()) {
                return err(def.line, "shader " + def.name + " is not closed");
            }
            const ScriptToken &t = c_.next();
            if (!t.quoted && t.text == "}") {
                // An unclosed if ends with its shader.
                condition_.resize(depth);
                return true;
            }
            if (!t.quoted && t.text == "{") {
                if (def.stages.size() >= kShaderMaxStages) {
                    return err(t.line, def.name + " has more than " + std::to_string(kShaderMaxStages) + " stages");
                }
                ShaderStage stage;
                stage.line      = t.line;
                stage.condition = condition_.empty() ? "" : condition_.back();
                if (!stageBody(def, stage)) {
                    return false;
                }
                def.stages.push_back(std::move(stage));
                continue;
            }
            bool failed = false;
            if (conditional(t, def.name, failed)) {
                if (failed) {
                    return false;
                }
                continue;
            }
            const std::string k = Lower(t.text);
            ShaderLine        l = readLine(t);
            if (k.rfind("q3map", 0) == 0 || k.rfind("qer", 0) == 0) {
                if (k == "qer_editorimage" && l.args.size() > 1) {
                    def.editorImage = l.args[1];
                }
                continue;
            }
            if (!kGeneral.count(k)) {
                unknown(t.line, def.name, "unknown general keyword '" + t.text + "'");
            } else {
                checkValues(l, def.name);
                if (k == "surfaceparm" && l.args.size() > 1) {
                    def.surfaceParms.push_back(Lower(l.args[1]));
                }
            }
            def.general.push_back(std::move(l));
        }
    }

    bool stageBody(ShaderDef &def, ShaderStage &stage)
    {
        const size_t depth = condition_.size();
        while (true) {
            if (c_.atEnd()) {
                return err(stage.line, "stage in " + def.name + " is not closed");
            }
            const ScriptToken &t = c_.next();
            if (!t.quoted && t.text == "}") {
                condition_.resize(depth);
                return true;
            }
            if (!t.quoted && t.text == "{") {
                return err(t.line, "stage nested in a stage in " + def.name);
            }
            bool failed = false;
            if (conditional(t, def.name, failed)) {
                if (failed) {
                    return false;
                }
                continue;
            }
            const std::string k = Lower(t.text);
            ShaderLine        l = readLine(t);
            if (!kStage.count(k)) {
                unknown(t.line, def.name, "unknown stage keyword '" + t.text + "'");
            } else {
                checkValues(l, def.name);
            }
            if ((k == "map" || k == "clampmap") && l.args.size() > 1) {
                stage.textures.push_back(l.args[1]);
                stage.clamp = k == "clampmap";
            } else if (k == "animmap" && l.args.size() > 2) {
                float freq = 0;
                stage.animFrequency = std::strtof(l.args[1].c_str(), nullptr);
                (void)freq;
                if (l.args.size() - 2 > kShaderMaxAnimFrames) {
                    return err(t.line, "animMap with more than " + std::to_string(kShaderMaxAnimFrames) + " frames");
                }
                stage.textures.insert(stage.textures.end(), l.args.begin() + 2, l.args.end());
            }
            stage.lines.push_back(std::move(l));
        }
    }

    std::string                     file_;
    ScriptCursor                    c_;
    ShaderFile                     &out_;
    std::string                    *error_;
    std::vector<std::string>        condition_;
};

} // namespace

bool ParseShaderFile(const std::string &name, const std::string &text, ShaderFile &out, std::string *error)
{
    out = ShaderFile();
    std::vector<ScriptToken> tokens;
    std::string              tokenError;
    if (!Tokenize(text, tokens, &tokenError)) {
        return Fail(error, name + ": " + tokenError);
    }
    Parser parser(name, tokens, out, error);
    return parser.run();
}

const ShaderDef *ShaderLibrary::find(const std::string &name) const
{
    std::string key = Lower(name);
    for (char &c : key) {
        c = c == '\\' ? '/' : c;
    }
    auto it = byName.find(key);
    return it == byName.end() ? nullptr : &it->second;
}

bool LoadShaderLibrary(const std::vector<std::string> &scripts, const ShaderFileReader &reader, ShaderLibrary &out,
                       std::string *error)
{
    out = ShaderLibrary();
    for (const std::string &script : scripts) {
        std::string text;
        if (!reader(script, text)) {
            return Fail(error, "shader: cannot read " + script);
        }
        ShaderFile file;
        if (!ParseShaderFile(script, text, file, error)) {
            return false;
        }
        out.unknown.insert(out.unknown.end(), file.unknown.begin(), file.unknown.end());
        for (ShaderDef &def : file.shaders) {
            const std::string key = Lower(def.name);
            auto              it  = out.byName.find(key);
            if (it != out.byName.end()) {
                out.duplicates.push_back({def.file, def.line, def.name + " already defined in " + it->second.file});
                continue;
            }
            out.byName.emplace(key, std::move(def));
        }
    }
    return true;
}

std::string ResolveTexture(const std::string &reference, const std::function<bool(const std::string &)> &exists)
{
    if (reference.empty() || reference[0] == '$' || reference[0] == '*') {
        return reference; // built-in images ($lightmap, $whiteimage, *white)
    }
    std::string base = reference;
    for (char &c : base) {
        c = c == '\\' ? '/' : c;
    }
    if (exists(base)) {
        return base;
    }
    const size_t dot   = base.rfind('.');
    const size_t slash = base.rfind('/');
    const std::string stem = (dot != std::string::npos && (slash == std::string::npos || dot > slash)) ? base.substr(0, dot) : base;
    for (const char *ext : {".ftx", ".tga"}) {
        if (exists(stem + ext)) {
            return stem + ext;
        }
    }
    return std::string();
}

bool ShaderResolves(const ShaderLibrary &library, const std::string &name,
                    const std::function<bool(const std::string &)> &exists)
{
    return library.find(name) != nullptr || !ResolveTexture(name, exists).empty();
}

} // namespace fakk
