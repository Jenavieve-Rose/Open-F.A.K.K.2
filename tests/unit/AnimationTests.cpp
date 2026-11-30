// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the animation fixes after phase 7 (frame wraps, bone
// controllers) and the port's option-menu changes.

#include "TestSupport.h"

#include "fakk/skeletal.h"

#include "../../engine/client/cl_uimenupatch.h"

#include <cmath>
#include <string>

namespace {

fakk::SkaAnim Frames(int n, float frameTime)
{
    fakk::SkaAnim a;
    a.numBones  = 1;
    a.frameTime = frameTime;
    a.frames.resize(size_t(n));
    for (fakk::SkaFrame &f : a.frames) {
        f.bones.resize(1);
    }
    return a;
}

// Two bones in a line along +X: the root at the origin, its child 10 units on.
fakk::SkbModel Chain()
{
    fakk::SkbModel m;
    m.bones.resize(2);
    m.bones[0].name   = "root";
    m.bones[0].parent = -1;
    m.bones[1].name   = "child";
    m.bones[1].parent = 0;
    return m;
}

int Count(const std::string &text, const std::string &needle)
{
    int    n  = 0;
    size_t at = 0;
    while ((at = text.find(needle, at)) != std::string::npos) {
        n++;
        at += needle.size();
    }
    return n;
}

} // namespace

// The cgame steps frames one at a time and wraps from the last to the first;
// a frame pair lerps between the two neighbours, never through the whole
// animation (the wrap used to sweep backwards over every frame, a jitter
// once per loop).
FAKK_TEST(AnimationTests, testFramePairsLerpBetweenNeighbours)
{
    const fakk::SkaAnim a = Frames(20, 0.05f);

    fakk::AnimSample s = fakk::SampleBetweenFrames(&a, 3, 2, 0.25f); // 3/4 of the way from 2 to 3
    XCTAssertEqualWithAccuracy(s.time, 2.75f * 0.05f, 1e-6f);
    XCTAssertFalse(s.loop);

    s = fakk::SampleBetweenFrames(&a, 0, 19, 0.5f); // wrapping forwards
    XCTAssertTrue(s.loop);
    XCTAssertEqualWithAccuracy(s.time, 19.5f * 0.05f, 1e-6f);

    s = fakk::SampleBetweenFrames(&a, 19, 0, 0.75f); // a delta-driven walk stepping backwards over the wrap
    XCTAssertTrue(s.loop);
    XCTAssertEqualWithAccuracy(s.time, 19.75f * 0.05f, 1e-6f);

    s = fakk::SampleBetweenFrames(&a, 6, 7, 0.5f); // stepping backwards
    XCTAssertEqualWithAccuracy(s.time, 6.5f * 0.05f, 1e-6f);

    s = fakk::SampleBetweenFrames(&a, 0, 12, 0.5f); // a restart: no sweep, the new frame
    XCTAssertEqualWithAccuracy(s.time, 0.0f, 1e-6f);
    XCTAssertFalse(s.loop);

    s = fakk::SampleBetweenFrames(&a, 40, -3, 0.0f); // out of range: clamped
    XCTAssertEqualWithAccuracy(s.time, 19.0f * 0.05f, 1e-6f);
}

// A bone controller turns its bone's model-space axes about the bone's
// pivot, and the children follow (Ritual's skeletor, m_controller).
FAKK_TEST(AnimationTests, testControllersTurnInModelSpace)
{
    const fakk::SkbModel        m = Chain();
    std::vector<fakk::BonePose> local(2);
    local[1].offset[0] = 10;
    // the root lies on its side: its own X runs along model +Z
    const float h = std::sqrt(0.5f);
    local[0].quat[0] = 0;
    local[0].quat[1] = h;
    local[0].quat[2] = 0;
    local[0].quat[3] = h;

    std::vector<fakk::BoneTransform> plain, turned;
    fakk::ComposePose(m, local, plain);
    XCTAssertEqualWithAccuracy(plain[1].origin[2], 10.0f, 1e-4f);

    // yaw 90 about model Z: EulerToQuat of (0, 90, 0) is (0, 0, -sqrt 1/2,
    // sqrt 1/2), the game's MatToQuat of AnglesToAxis. Applied in model
    // space it leaves a bone lying along Z where it is; in the bone's own
    // frame (the old way) it swung the child sideways
    fakk::BoneController yaw;
    yaw.bone    = 0;
    yaw.quat[2] = -h;
    yaw.quat[3] = h;
    fakk::ComposePose(m, local, {yaw}, turned);
    XCTAssertEqualWithAccuracy(turned[1].origin[0], 0.0f, 1e-4f);
    XCTAssertEqualWithAccuracy(turned[1].origin[1], 0.0f, 1e-4f);
    XCTAssertEqualWithAccuracy(turned[1].origin[2], 10.0f, 1e-4f);
    // and the root's axes turned about Z: its Y axis (model +Y) now points along -X
    XCTAssertEqualWithAccuracy(turned[0].axis[1][0], -1.0f, 1e-4f);
    XCTAssertEqualWithAccuracy(turned[0].origin[0], 0.0f, 1e-6f); // the pivot stays

    // a bone standing along X swings to +Y under the same yaw
    std::vector<fakk::BonePose> upright(2);
    upright[1].offset[0] = 10;
    fakk::ComposePose(m, upright, {yaw}, turned);
    XCTAssertEqualWithAccuracy(turned[1].origin[0], 0.0f, 1e-4f);
    XCTAssertEqualWithAccuracy(turned[1].origin[1], 10.0f, 1e-4f);

    // no controllers: the same pose as the plain compose
    std::vector<fakk::BoneTransform> none;
    fakk::ComposePose(m, local, {}, none);
    for (int c = 0; c < 3; c++) {
        XCTAssertEqualWithAccuracy(none[1].origin[c], plain[1].origin[c], 1e-6f);
    }
}

// The Video/Audio menu's obsolete rows become the renderer, anti-aliasing and
// sound back end; Advanced Options loses its OpenGL 1.1 and Miles settings
// and gains anisotropic filtering.
FAKK_TEST(AnimationTests, testOptionMenusArePatched)
{
    const std::string pulldown = "resource\nPulldownMenuContainer\n{\ntitle \"list\"\nrect 366 294.75 36 36\n";
    std::string       options =
        "menu \"options\" 1920 1080 NONE 0.5\n"
        "resource\nLabel\n{\ntitle \"Current ColorDepth\"\nrect 402 294.75 414 36\r\nlinkcvar \"r_colorbits\"\n"
        "linkstring 16 \"16 bit\"\n}\n"
        + pulldown + "addpopup \"MENU\" \"16 bit\" command \"set r_colorbits 16\"\n}\n"
        "resource\nLabel\n{\ntitle \"Texture Quality\"\nrect 402 510.75 414 36\nlinkcvar \"r_texturebits\"\n}\n"
        "resource\nPulldownMenuContainer\n{\nrect 366 510.75 36 36\naddpopup \"MENU\" \"16 bit\" command \"set r_texturebits 16\"\n}\n"
        "resource\nLabel\n{\ntitle \"Sound Driver\"\nrect 1124.25 405 414 36\nlinkcvar \"s_milesdriver\"\n}\n"
        "resource\nPulldownMenuContainer\n{\nrect 1088.25 405 36 36\naddpopup \"MENU\" \"EAX\" command \"set s_milesdriver Eax\"\n}\n"
        "resource\nLabel\n{\ntitle \"New Resolution\"\nrect 402 182.25 414 36\nlinkcvar \"ui_newvidmode\"\nlinkstring 0 \"1920 x 1080\"\n}\n"
        "resource\nPulldownMenuContainer\n{\nname \"reslist\"\nrect 366 182.25 36 36\n"
        "addpopup \"MENU\" \"1920 x 1080\" command \"set ui_newvidmode 0; set r_mode -1\"\n}\n"
        "end.\n";
    menuPatchOptions_t mac;
    mac.metal = mac.phase = true;
    mac.resolutions = {{2560, 1440}, {1920, 1080}};
    XCTAssertTrue(CL_PatchMenuSource("ui/OPTIONS.urc", options, mac));
    XCTAssertEqual(Count(options, "r_colorbits"), 0);
    XCTAssertEqual(Count(options, "r_texturebits"), 0);
    XCTAssertEqual(Count(options, "s_milesdriver"), 0);
    XCTAssertEqual(Count(options, "linkcvar \"r_renderer\""), 1);
    XCTAssertEqual(Count(options, "command \"set r_renderer metal\""), 1);
    XCTAssertEqual(Count(options, "command \"set r_renderer vulkan\""), 1);
    XCTAssertEqual(Count(options, "linkcvar \"r_ext_multisample\""), 1);
    XCTAssertEqual(Count(options, "command \"set r_ext_multisample 4\""), 1);
    XCTAssertEqual(Count(options, "linkcvar \"s_backend\""), 1);
    XCTAssertEqual(Count(options, "command \"set s_backend phase\""), 1);
    XCTAssertEqual(Count(options, "rect 402 294.75 414 36\n"), 1); // places kept (the \r dropped)
    XCTAssertEqual(Count(options, "rect 366 294.75 36 36\n"), 1);
    XCTAssertEqual(Count(options, "title \"Renderer\""), 2);        // value and caption
    XCTAssertTrue(options.rfind("end.") > options.rfind("title \"Anti-Aliasing\""));
    // the resolution list: borderless, then the display's modes
    XCTAssertEqual(Count(options, "ui_newvidmode"), 0);
    XCTAssertEqual(Count(options, "linkcvar \"ui_resolution\""), 1);
    XCTAssertEqual(Count(options, "linkstring \"desktop\" \"Desktop (borderless)\""), 1);
    XCTAssertEqual(Count(options, "command \"set r_borderless 1; set ui_resolution desktop\""), 1);
    XCTAssertEqual(
        Count(options, "command \"set r_borderless 0; set r_width 2560; set r_height 1440; set ui_resolution 2560x1440\""), 1);
    XCTAssertEqual(Count(options, "linkstring \"1920x1080\" \"1920 x 1080\""), 1);
    XCTAssertEqual(Count(options, "rect 366 182.25 36 36\n"), 1);
    XCTAssertTrue(options.find("Desktop (borderless)") < options.find("2560 x 1440"));
    XCTAssertEqual(CL_ResolutionName(true, 1, 2), std::string("desktop"));

    // elsewhere: no Metal, no PHASE
    std::string other = "resource\nLabel\n{\nrect 1 2 3 4\nlinkcvar \"s_milesdriver\"\n}\n"
                        "resource\nPulldownMenuContainer\n{\nrect 5 6 7 8\naddpopup \"MENU\" \"A3D\" command \"set s_milesdriver A3d\"\n}\n";
    XCTAssertTrue(CL_PatchMenuSource("ui/options.urc", other, menuPatchOptions_t()));
    XCTAssertEqual(Count(other, "phase"), 0);
    XCTAssertEqual(Count(other, "command \"set s_backend openal\""), 1);

    std::string advanced =
        "resource\nCheckBox\n{\ntitle \"Multitexture On\"\nrect 834 459 360 54\nlinkcvar \"r_ext_multitexture\"\n}\n"
        "resource\nCheckBox\n{\ntitle \"Use GL Fog\"\nrect 1293 171 288 54\nlinkcvar \"r_useglfog\"\n}\n"
        "resource\nLabel\n{\ntitle \"OpenGL Driver\"\nrect 834 783 414 36\nlinkcvar \"r_gldriver\"\n}\n"
        "resource\nLabel\n{\ntitle \"OpenGL Driver\"\nrect 834 747 414 36\nshader \"textures/menu/text_back\"\n}\n"
        "resource\nPulldownMenuContainer\n{\nrect 798 783 36 36\naddpopup \"MENU\" \"3dfx VoodooGL\" command \"set r_gldriver 3dfxvgl\"\n}\n"
        "resource\nLabel\n{\ntitle \"Texture Filter\"\nrect 357 117 414 36\nlinkcvar \"r_texturemode\"\n}\n"
        "resource\nCheckBox\n{\ntitle \"Dynamic Lights\"\nrect 834 405 360 54\nlinkcvar \"r_dynamiclight\"\n}\n"
        "end.\n";
    XCTAssertTrue(CL_PatchMenuSource("ui/advancedoptions.urc", advanced, mac));
    XCTAssertEqual(Count(advanced, "r_gldriver"), 0);
    XCTAssertEqual(Count(advanced, "OpenGL Driver"), 0);
    XCTAssertEqual(Count(advanced, "r_ext_multitexture"), 0);
    XCTAssertEqual(Count(advanced, "r_useglfog"), 0);
    XCTAssertEqual(Count(advanced, "linkcvar \"r_dynamiclight\""), 1); // still useful: kept
    XCTAssertEqual(Count(advanced, "linkcvar \"r_ext_max_anisotropy\""), 1);
    XCTAssertEqual(Count(advanced, "rect 834 783 414 36"), 1); // in the driver row's place
    XCTAssertEqual(Count(advanced, "command \"set r_ext_texture_filter_anisotropic 1; set r_ext_max_anisotropy 16\""), 1);
    XCTAssertEqual(Count(advanced, "linkstring \"GL_LINEAR_MIPMAP_LINEAR\" \"Trilinear\""), 1);

    std::string untouched = "resource\nLabel\n{\nlinkcvar \"r_colorbits\"\n}\n";
    XCTAssertFalse(CL_PatchMenuSource("ui/main.urc", untouched, mac));
}
