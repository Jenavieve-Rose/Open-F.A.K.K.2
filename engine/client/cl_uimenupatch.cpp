// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - cl_uimenupatch.h: the port's changes to the option menus.
#include "cl_uimenupatch.h"

#include <cctype>
#include <cstdio>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace {

// One "resource <Type> { ... }" block of a .urc file: [begin, end) in the text.
struct Block {
    size_t begin = 0, end = 0;
};

std::string Lower(std::string s)
{
    for (char &c : s) {
        c = char(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

bool IsWordStart(const std::string &text, size_t at)
{
    return at == 0 || std::isspace(static_cast<unsigned char>(text[at - 1]));
}

std::vector<Block> SplitBlocks(const std::string &text)
{
    std::vector<Block> blocks;
    const std::string  lower = Lower(text);
    size_t             at    = 0;
    while ((at = lower.find("resource", at)) != std::string::npos) {
        if (!IsWordStart(lower, at)) {
            at += 8;
            continue;
        }
        const size_t open = text.find('{', at);
        if (open == std::string::npos) {
            break;
        }
        const size_t close = text.find('}', open);
        if (close == std::string::npos) {
            break;
        }
        blocks.push_back({at, close + 1});
        at = close + 1;
    }
    return blocks;
}

bool Has(const std::string &text, const Block &b, const std::string &needle)
{
    return Lower(text.substr(b.begin, b.end - b.begin)).find(Lower(needle)) != std::string::npos;
}

// The value of a block's "rect" line, as written ("x y w h"); "" if none.
std::string Rect(const std::string &text, const Block &b)
{
    const std::string body = text.substr(b.begin, b.end - b.begin);
    const size_t      at   = Lower(body).find("\nrect ");
    if (at == std::string::npos) {
        return "";
    }
    const size_t eol  = body.find('\n', at + 1);
    std::string  rect = body.substr(at + 6, (eol == std::string::npos ? body.size() : eol) - (at + 6));
    while (!rect.empty() && std::isspace(static_cast<unsigned char>(rect.back()))) {
        rect.pop_back(); // a CRLF file's \r
    }
    return rect;
}

// Replaces the first block that `match` accepts (deleting it when
// `replacement` is empty); false when none matches.
bool ReplaceBlock(std::string &text, const std::function<bool(const Block &)> &match,
                  const std::function<std::string(const Block &)> &replacement)
{
    for (const Block &b : SplitBlocks(text)) {
        if (match(b)) {
            text.replace(b.begin, b.end - b.begin, replacement(b));
            return true;
        }
    }
    return false;
}

// Deletes every block that mentions `needle`; the count deleted.
int DeleteBlocks(std::string &text, const std::string &needle)
{
    int n = 0;
    while (ReplaceBlock(
        text, [&](const Block &b) { return Has(text, b, needle); }, [](const Block &) { return std::string(); })) {
        n++;
    }
    return n;
}

// Adds blocks before the closing "end." (or at the end).
void Append(std::string &text, const std::string &blocks)
{
    const std::string lower = Lower(text);
    size_t            at    = lower.rfind("end.");
    if (at == std::string::npos || !IsWordStart(lower, at)) {
        at = text.size();
    }
    text.insert(at, blocks);
}

struct Choice {
    const char *value;   // the cvar's value
    const char *label;   // what the menu shows
    const char *command; // what picking it runs
};

// A value label: the cvar's value shown with the menu's value backdrop.
std::string ValueLabel(const std::string &rect, const char *title, const char *cvar, const std::vector<Choice> &choices)
{
    std::string s = "resource\nLabel\n{\ntitle \"" + std::string(title) + "\"\nname \"Default\"\nrect " + rect
                  + "\nfgcolor 1.00 1.00 1.00 1.00\nbgcolor 0.50 0.50 0.50 0.00\nborderstyle \"NONE\"\nlinkcvar \""
                  + cvar + "\"\nshader textures/menu/blank2\n";
    for (const Choice &c : choices) {
        s += "linkstring \"" + std::string(c.value) + "\" \"" + c.label + "\"\n";
    }
    return s + "\n}\n";
}

// The pull-down arrow beside a value label.
std::string Pulldown(const std::string &rect, const std::vector<Choice> &choices)
{
    std::string s = "resource\nPulldownMenuContainer\n{\ntitle \"list\"\nname \"colorlist\"\nrect " + rect
                  + "\nfgcolor 1.00 1.00 1.00 1.00\nbgcolor 0.50 0.50 0.50 0.00\nborderstyle \"NONE\"\n"
                    "menushader \"MENU\" \"textures/menu/pulldownarrow\"\n"
                    "selmenushader \"MENU\" \"textures/menu/pulldownarrow_sel\"\n";
    for (const Choice &c : choices) {
        s += "addpopup \"MENU\" \"" + std::string(c.label) + "\" command \"" + c.command + "\"\n";
    }
    return s + "\n}\n";
}

// A caption in the Advanced Options style: text on the rust bar.
std::string Caption(const std::string &rect, const char *title)
{
    return "resource\nLabel\n{\ntitle \"" + std::string(title) + "\"\nname \"Default\"\nrect " + rect
         + "\nfgcolor 1.00 1.00 1.00 1.00\nbgcolor 0.50 0.50 0.50 0.00\nborderstyle \"NONE\"\n"
           "shader \"textures/menu/text_back\"\n\n}\n";
}

std::vector<Choice> RendererChoices(const menuPatchOptions_t &o)
{
    std::vector<Choice> c;
    if (o.metal) {
        c.push_back({"metal", "Metal", "set r_renderer metal"});
    }
    c.push_back({"vulkan", "Vulkan", "set r_renderer vulkan"});
    return c;
}

const std::vector<Choice> &AntiAliasingChoices()
{
    static const std::vector<Choice> c = {
        {"0", "Off", "set r_ext_multisample 0"},
        {"2", "2x MSAA", "set r_ext_multisample 2"},
        {"4", "4x MSAA", "set r_ext_multisample 4"},
        {"8", "8x MSAA", "set r_ext_multisample 8"},
    };
    return c;
}

const std::vector<Choice> &AnisotropyChoices()
{
    // r_ext_max_anisotropy 1 samples once: no anisotropic filtering
    static const std::vector<Choice> c = {
        {"1", "Off", "set r_ext_texture_filter_anisotropic 0; set r_ext_max_anisotropy 1"},
        {"2", "2x", "set r_ext_texture_filter_anisotropic 1; set r_ext_max_anisotropy 2"},
        {"4", "4x", "set r_ext_texture_filter_anisotropic 1; set r_ext_max_anisotropy 4"},
        {"8", "8x", "set r_ext_texture_filter_anisotropic 1; set r_ext_max_anisotropy 8"},
        {"16", "16x", "set r_ext_texture_filter_anisotropic 1; set r_ext_max_anisotropy 16"},
    };
    return c;
}

std::vector<Choice> SoundChoices(const menuPatchOptions_t &o)
{
    std::vector<Choice> c;
    if (o.phase) {
        c.push_back({"phase", "PHASE", "set s_backend phase"});
    }
    c.push_back({"openal", "OpenAL Soft", "set s_backend openal"});
    return c;
}

// The resolution list: borderless full screen at the desktop's size, then
// each of the display's modes. A mode sets the window's size and, in full
// screen, switches the display to it (cl_renderer.c, r_borderless).
std::vector<std::string> ResolutionStorage(const menuPatchOptions_t &o)
{
    std::vector<std::string> s;
    s.push_back("desktop");
    s.push_back("Desktop (borderless)");
    s.push_back("set r_borderless 1; set ui_resolution desktop");
    for (const auto &r : o.resolutions) {
        const std::string name = CL_ResolutionName(false, r.first, r.second);
        s.push_back(name);
        s.push_back(std::to_string(r.first) + " x " + std::to_string(r.second));
        s.push_back("set r_borderless 0; set r_width " + std::to_string(r.first) + "; set r_height "
                    + std::to_string(r.second) + "; set ui_resolution " + name);
    }
    return s;
}

std::vector<Choice> Triples(const std::vector<std::string> &s)
{
    std::vector<Choice> c;
    for (size_t i = 0; i + 2 < s.size(); i += 3) {
        c.push_back({s[i].c_str(), s[i + 1].c_str(), s[i + 2].c_str()});
    }
    return c;
}

// A value label for `cvar` replaced by one for `newCvar`, keeping its place;
// false when the menu has no such label.
bool ReplaceValueLabel(std::string &text, const char *cvar, const char *title, const char *newCvar,
                       const std::vector<Choice> &choices)
{
    const std::string link = std::string("linkcvar \"") + cvar + "\"";
    return ReplaceBlock(
        text, [&](const Block &b) { return Has(text, b, link); },
        [&](const Block &b) { return ValueLabel(Rect(text, b), title, newCvar, choices); });
}

// A pull-down whose entries set `cvar` replaced by one with `choices`.
bool ReplacePulldown(std::string &text, const char *cvar, const std::vector<Choice> &choices)
{
    const std::string set = std::string("command \"set ") + cvar + " ";
    return ReplaceBlock(
        text, [&](const Block &b) { return Has(text, b, "PulldownMenuContainer") && Has(text, b, set); },
        [&](const Block &b) { return Pulldown(Rect(text, b), choices); });
}

// ui/options.urc, the Video/Audio menu. Its captions are painted into the
// background art, so the two repurposed rows get text captions over the
// painted ones ("COLOR DEPTH", "TEXTURE QUALITY"); "DRIVER" under Audio
// fits the sound back end as it is.
bool PatchOptions(std::string &text, const menuPatchOptions_t &o)
{
    bool changed = false;
    if (ReplaceValueLabel(text, "r_colorbits", "Renderer", "r_renderer", RendererChoices(o))) {
        ReplacePulldown(text, "r_colorbits", RendererChoices(o));
        Append(text, Caption("402 242 414 40", "Renderer"));
        changed = true;
    }
    if (ReplaceValueLabel(text, "r_texturebits", "Anti-Aliasing", "r_ext_multisample", AntiAliasingChoices())) {
        ReplacePulldown(text, "r_texturebits", AntiAliasingChoices());
        Append(text, Caption("402 458 414 40", "Anti-Aliasing"));
        changed = true;
    }
    {
        // the patch's list held one entry (1920 x 1080, r_mode -1)
        const std::vector<std::string> storage = ResolutionStorage(o);
        const std::vector<Choice>      choices = Triples(storage);
        if (ReplaceValueLabel(text, "ui_newvidmode", "New Resolution", "ui_resolution", choices)) {
            ReplacePulldown(text, "ui_newvidmode", choices);
            changed = true;
        }
    }
    if (ReplaceValueLabel(text, "s_milesdriver", "Sound Driver", "s_backend", SoundChoices(o))) {
        ReplacePulldown(text, "s_milesdriver", SoundChoices(o));
        changed = true;
    }
    return changed;
}

// ui/advancedoptions.urc: settings of the OpenGL 1.1 renderer and Miles
// go (none of them does anything here); the 3dfx/OpenGL driver row becomes
// anisotropic filtering and the GL extensions check box vertical sync.
bool PatchAdvancedOptions(std::string &text)
{
    bool changed = false;
    // the driver row: its caption, value label and pull-down
    std::string valueRect, pulldownRect, captionRect;
    for (const Block &b : SplitBlocks(text)) {
        if (Has(text, b, "linkcvar \"r_gldriver\"")) {
            valueRect = Rect(text, b);
        } else if (Has(text, b, "PulldownMenuContainer") && Has(text, b, "set r_gldriver")) {
            pulldownRect = Rect(text, b);
        } else if (Has(text, b, "title \"OpenGL Driver\"")) {
            captionRect = Rect(text, b);
        }
    }
    if (!valueRect.empty() && !pulldownRect.empty() && !captionRect.empty()) {
        DeleteBlocks(text, "linkcvar \"r_gldriver\"");
        DeleteBlocks(text, "set r_gldriver");
        DeleteBlocks(text, "title \"OpenGL Driver\"");
        Append(text, Caption(captionRect, "Anisotropic Filter")
                         + ValueLabel(valueRect, "Anisotropic Filter", "r_ext_max_anisotropy", AnisotropyChoices())
                         + Pulldown(pulldownRect, AnisotropyChoices()));
        changed = true;
    }
    // the texture filter showed the raw GL mode name
    {
        static const std::vector<Choice> filters = {
            {"GL_LINEAR_MIPMAP_NEAREST", "Bilinear", "set r_texturemode GL_LINEAR_MIPMAP_NEAREST"},
            {"gl_linear_mipmap_nearest", "Bilinear", "set r_texturemode GL_LINEAR_MIPMAP_NEAREST"},
            {"GL_LINEAR_MIPMAP_LINEAR", "Trilinear", "set r_texturemode GL_LINEAR_MIPMAP_LINEAR"},
            {"gl_linear_mipmap_linear", "Trilinear", "set r_texturemode GL_LINEAR_MIPMAP_LINEAR"},
        };
        changed |= ReplaceValueLabel(text, "r_texturemode", "Texture Filter", "r_texturemode", filters);
    }
    // the GL extensions check box becomes vertical sync
    changed |= ReplaceBlock(
        text, [&](const Block &b) { return Has(text, b, "linkcvar \"r_allowextensions\""); },
        [&](const Block &b) {
            return "resource\nCheckBox\n{\ntitle \"Vertical Sync\"\nname \"Default\"\nrect " + Rect(text, b)
                 + "\nfgcolor 1.00 1.00 1.00 1.00\nbgcolor 0.00 0.00 0.00 0.00\nborderstyle \"NONE\"\n"
                   "linkcvar \"r_swapInterval\"\nshader \"textures/menu/text_back\"\n"
                   "checked_shader \"textures/menu/checkbox_checked\"\n"
                   "unchecked_shader \"textures/menu/checkbox_unchecked\"\n\n}";
        });
    for (const char *cvar : {"s_loadas8bit", "r_ext_multitexture", "r_ext_compiled_vertex_array",
                             "r_useglfog"}) {
        changed |= DeleteBlocks(text, std::string("linkcvar \"") + cvar + "\"") > 0;
    }
    return changed;
}

// The retail version label ("1.4", top right of the main and quit menus)
// shows the port's version, right-aligned in a wider box with the same right
// edge.
bool PatchVersionLabel(std::string &text, const std::string &version)
{
    if (version.empty()) {
        return false;
    }
    return ReplaceBlock(
        text, [&](const Block &b) { return Has(text, b, "title \"1.4\""); },
        [&](const Block &b) {
            std::string body = text.substr(b.begin, b.end - b.begin);
            float       x = 0, y = 0, w = 0, h = 0;
            const std::string rect = Rect(text, b);
            if (std::sscanf(rect.c_str(), "%f %f %f %f", &x, &y, &w, &h) == 4) {
                const float width = 480;
                char        line[96];
                std::snprintf(line, sizeof(line), "%g %g %g %g", x + w - width, y, width, h);
                body.replace(body.find(rect), rect.size(), line);
            }
            const std::string old = "title \"1.4\"";
            body.replace(Lower(body).find(old), old.size(), "title \"" + version + "\"\ntextalign right");
            return body;
        });
}

bool SameName(const char *a, const char *b)
{
    return Lower(a) == Lower(b);
}

} // namespace

std::string CL_ResolutionName(bool borderless, int width, int height)
{
    return borderless ? std::string("desktop") : std::to_string(width) + "x" + std::to_string(height);
}

bool CL_PatchMenuSource(const char *filename, std::string &text, const menuPatchOptions_t &options)
{
    if (!filename) {
        return false;
    }
    if (SameName(filename, "ui/options.urc")) {
        return PatchOptions(text, options);
    }
    if (SameName(filename, "ui/advancedoptions.urc")) {
        return PatchAdvancedOptions(text);
    }
    if (SameName(filename, "ui/main.urc") || SameName(filename, "ui/quit.urc")) {
        return PatchVersionLabel(text, options.version);
    }
    return false;
}
