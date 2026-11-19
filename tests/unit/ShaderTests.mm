// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - shader scripts (chunk 2.7, test T2.8).

#import "TestSupport.h"

#include "fakk/bsp.h"
#include "fakk/gamedata.h"
#include "fakk/shader.h"
#include "fakk/tiki.h"

#include <fstream>
#include <set>
#include <sstream>

@interface ShaderTests : XCTestCase
@end

@implementation ShaderTests

- (void)testEveryRetailScriptParsesAndEveryMapShaderResolves
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(directory, data, &error), @"%s", error.c_str());
    auto reader = [&](const std::string &path, std::string &text) {
        const fakk::PakFile  *pak   = nullptr;
        const fakk::PakEntry *entry = data.find(path, &pak);
        std::vector<uint8_t>  bytes;
        if (!entry || !pak->read(*entry, bytes, nullptr)) {
            return false;
        }
        text.assign(bytes.begin(), bytes.end());
        return true;
    };
    auto exists = [&](const std::string &path) { return data.find(path) != nullptr; };

    // Every .shader entry in every pak parses on its own.
    size_t entries = 0;
    std::set<std::string> scripts;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.extension() != "shader") {
                continue;
            }
            std::vector<uint8_t> bytes;
            XCTAssertTrue(pak->read(entry, bytes, &error));
            fakk::ShaderFile file;
            XCTAssertTrue(fakk::ParseShaderFile(entry.name, std::string(bytes.begin(), bytes.end()), file, &error),
                          @"%s", error.c_str());
            scripts.insert(entry.key);
            ++entries;
        }
    }
    XCTAssertEqual(entries, 63u);

    fakk::ShaderLibrary library;
    XCTAssertTrue(fakk::LoadShaderLibrary({scripts.begin(), scripts.end()}, reader, library, &error), @"%s", error.c_str());
    XCTAssertEqual(library.byName.size(), 1590u);

    std::set<std::string> report;
    for (const fakk::ShaderProblem &u : library.unknown) {
        report.insert("unknown " + u.file + ":" + std::to_string(u.line) + " " + u.message);
    }

    // Shaders named by the 49 retail maps (surfaces, brush sides and fogs).
    size_t maps = 0, named = 0;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.extension() != "bsp") {
                continue;
            }
            std::vector<uint8_t> bytes;
            fakk::BspMap         map;
            pak->read(entry, bytes, nullptr);
            XCTAssertTrue(fakk::LoadBsp(bytes.data(), bytes.size(), map, &error), @"%s", error.c_str());
            for (const fakk::BspShader &s : map.shaders) {
                ++named;
                if (!fakk::ShaderResolves(library, s.name, exists)) {
                    report.insert("unresolved '" + s.name + "' <- " + entry.name);
                }
            }
            for (const fakk::BspFog &f : map.fogs) {
                if (!fakk::ShaderResolves(library, f.shader, exists)) {
                    report.insert("unresolved fog '" + f.shader + "' <- " + entry.name);
                }
            }
            ++maps;
        }
    }
    XCTAssertEqual(maps, 49u);
    XCTAssertGreaterThan(named, 5000u);

    // Shaders named by TIKI surfaces.
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.extension() != "tik") {
                continue;
            }
            fakk::TikiModel model;
            if (!fakk::ParseTiki(entry.name, reader, model, nullptr)) {
                continue;
            }
            for (const fakk::TikiSurface &surface : model.surfaces) {
                for (const std::string &shader : surface.shaders) {
                    if (!fakk::ShaderResolves(library, shader, exists)) {
                        report.insert("unresolved model shader '" + shader + "' <- " + entry.name);
                    }
                }
            }
        }
    }

    // Images the scripts' stages name.
    for (const auto &item : library.byName) {
        for (const fakk::ShaderStage &stage : item.second.stages) {
            for (const std::string &texture : stage.textures) {
                if (fakk::ResolveTexture(texture, exists).empty()) {
                    report.insert("missing image " + texture + " <- " + item.second.file + " " + item.second.name);
                }
            }
        }
    }
    report.insert("duplicate definitions: " + std::to_string(library.duplicates.size()));

    std::ostringstream fresh;
    fresh << "# Open-F.A.K.K.2 shader report (test T2.8, ShaderTests.mm).\n"
             "# Lines the retail renderer would not recognise (it printed 'unknown ... parameter' for\n"
             "# each), shader names no script or image answers (drawn with the default shader), and\n"
             "# images the scripts name that the data lacks. Reviewed; all are faults in Ritual's data.\n";
    for (const std::string &line : report) {
        fresh << line << "\n";
    }
    const std::string path = fakktest::ProjectPath("tests/golden/shader-report.txt");
    if (std::getenv("FAKK2_UPDATE_GOLDEN")) {
        std::ofstream(path, std::ios::trunc) << fresh.str();
    } else {
        std::ifstream      in(path);
        std::ostringstream stored;
        stored << in.rdbuf();
        XCTAssertEqual(stored.str(), fresh.str(), @"tests/golden/shader-report.txt is out of date");
    }
}

- (void)testGrammar
{
    const std::string text = "// comment\n"
                             "textures/test/a\n{\n  qer_editorimage textures/test/a.tga\n  surfaceparm nolightmap\n"
                             "  surfaceparm trans\n  cull twosided\n  deformVertexes wave 100 sin 0 2 0 1\n"
                             "  if mtex\n  {\n    map textures/test/a.tga\n    nextbundle\n    map $lightmap\n  }\n"
                             "  endif\n  if no_mtex\n  {\n    clampmap textures/test/b.tga\n    blendFunc filter\n"
                             "    rgbGen colorwave 1 0.5 0 sin 0 1 0 1\n    tcMod scroll 1 0\n  }\n  endif\n"
                             "  {\n    animMap 10 t/1.tga t/2.tga t/3.tga\n    blendFunc GL_ONE GL_ONE\n"
                             "    alphaGen fromentity\n  }\n}\n"
                             "b\n{\n}\n";
    fakk::ShaderFile file;
    std::string      error;
    XCTAssertTrue(fakk::ParseShaderFile("t.shader", text, file, &error), @"%s", error.c_str());
    XCTAssertTrue(file.unknown.empty());
    XCTAssertEqual(file.shaders.size(), 2u);
    const fakk::ShaderDef &a = file.shaders[0];
    XCTAssertEqual(a.editorImage, "textures/test/a.tga");
    XCTAssertEqual(a.surfaceParms, (std::vector<std::string>{"nolightmap", "trans"}));
    XCTAssertEqual(a.stages.size(), 3u);
    XCTAssertEqual(a.stages[0].condition, "mtex");
    XCTAssertEqual(a.stages[0].textures, (std::vector<std::string>{"textures/test/a.tga", "$lightmap"}));
    XCTAssertEqual(a.stages[1].condition, "no_mtex");
    XCTAssertTrue(a.stages[1].clamp);
    XCTAssertEqual(a.stages[2].condition, "");
    XCTAssertEqual(a.stages[2].animFrequency, 10.0f);
    XCTAssertEqual(a.stages[2].textures.size(), 3u);
}

- (void)testUnknownKeywordsAndSyntaxErrors
{
    fakk::ShaderFile file;
    std::string      error;
    XCTAssertTrue(fakk::ParseShaderFile("t.shader",
                                        "a\n{\n  sparkle\n  surfaceparm velvet\n  cull sideways\n  {\n    shimmer\n"
                                        "    blendFunc GL_ONE GL_TWO\n    rgbGen wave zigzag 0 1 0 1\n    tcMod wobble\n  }\n}\n",
                                        file, &error),
                  @"%s", error.c_str());
    XCTAssertEqual(file.unknown.size(), 7u);

    const char *bad[] = {
        "a\n{\n  {\n    {\n    }\n  }\n}\n",           // stage in a stage
        "a\n{\n  {\n    map x\n  }\n",                  // not closed
        "a\n",                                           // no body
        "a\n{\n  endif\n}\n",                            // endif without if
        "a\n{\n{\n}\n{\n}\n{\n}\n{\n}\n{\n}\n{\n}\n{\n}\n{\n}\n{\n}\n}\n", // nine stages
    };
    for (const char *text : bad) {
        XCTAssertFalse(fakk::ParseShaderFile("t.shader", text, file, &error), @"accepted: %s", text);
    }
}

- (void)testTextureResolutionTriesTheNameThenFtxThenTga
{
    const std::set<std::string> present = {"textures/a.ftx", "textures/b.tga", "textures/c.ftx", "textures/c.tga"};
    auto exists = [&](const std::string &p) { return present.count(p) > 0; };
    XCTAssertEqual(fakk::ResolveTexture("textures/a.tga", exists), "textures/a.ftx");
    XCTAssertEqual(fakk::ResolveTexture("textures/b.tga", exists), "textures/b.tga");
    XCTAssertEqual(fakk::ResolveTexture("textures/c", exists), "textures/c.ftx");
    XCTAssertEqual(fakk::ResolveTexture("textures\\c.tga", exists), "textures/c.tga");
    XCTAssertEqual(fakk::ResolveTexture("textures/d.tga", exists), "");
    XCTAssertEqual(fakk::ResolveTexture("$lightmap", exists), "$lightmap");
}

@end
