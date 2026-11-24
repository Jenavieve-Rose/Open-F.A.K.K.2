// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - engine core: cvars, tokeniser, info strings, message bits
// and Huffman coding. (Suite T1.2)

#include "EngineSupport.h"

#include <cstring>
#include <vector>


FAKK_SETUP(EngineCoreTests)
{
    enginetest::CoreInit();
}

// cvars

FAKK_TEST(EngineCoreTests, testCvarGetParsesValueAndKeepsFirstDefault)
{
    cvar_t *var = Cvar_Get("t12_number", "42", 0);
    XCTAssertTrue(var != NULL);
    XCTAssertEqual(var->integer, 42);
    XCTAssertEqualWithAccuracy(var->value, 42.0f, 0.0f);
    XCTAssertEqual(std::strcmp(var->string, "42"), 0);

    // A second registration returns the same variable and keeps its value.
    cvar_t *again = Cvar_Get("t12_number", "7", 0);
    XCTAssertEqual(again, var);
    XCTAssertEqual(again->integer, 42);
}

FAKK_TEST(EngineCoreTests, testCvarSetAndLookup)
{
    Cvar_Get("t12_set", "1", 0);
    Cvar_Set("t12_set", "3.5");
    XCTAssertEqualWithAccuracy(Cvar_VariableValue("t12_set"), 3.5f, 0.0f);
    XCTAssertEqual(Cvar_VariableIntegerValue("t12_set"), 3);
    XCTAssertEqual(std::strcmp(Cvar_VariableString("t12_set"), "3.5"), 0);
    XCTAssertEqual(std::strcmp(Cvar_VariableString("t12_does_not_exist"), ""), 0);
}

FAKK_TEST(EngineCoreTests, testReadOnlyCvarRefusesUnforcedSet)
{
    cvar_t *var = Cvar_Get("t12_rom", "fixed", CVAR_ROM);
    Cvar_Set2("t12_rom", "changed", qfalse);
    XCTAssertEqual(std::strcmp(var->string, "fixed"), 0);

    Cvar_Set2("t12_rom", "forced", qtrue);
    XCTAssertEqual(std::strcmp(var->string, "forced"), 0);
}

FAKK_TEST(EngineCoreTests, testLatchedCvarWaitsForRegistration)
{
    // Console and config sets are unforced; Cvar_Set (engine code) forces.
    cvar_t *var = Cvar_Get("t12_latch", "1", CVAR_LATCH);
    Cvar_Set2("t12_latch", "2", qfalse);
    XCTAssertEqual(var->integer, 1, "a latched change must not apply at once");
    XCTAssertTrue(var->latchedString != NULL);
    XCTAssertEqual(std::strcmp(var->latchedString, "2"), 0);

    // Re-registering applies the latched value.
    var = Cvar_Get("t12_latch", "1", CVAR_LATCH);
    XCTAssertEqual(var->integer, 2);
}

// tokeniser

// COM_Parse is Ritual's COM_GetToken dialect (TIKI and script files): a block
// comment also swallows the rest of the line it closes on.
FAKK_TEST(EngineCoreTests, testComParseSkipsCommentsAndKeepsQuotedStrings)
{
    char  text[] = "  first \"two words\" // line comment\n 42 /* block\n comment */ hidden\n last {x}";
    char *cursor = text;

    XCTAssertEqual(std::strcmp(COM_Parse(&cursor), "first"), 0);
    XCTAssertEqual(std::strcmp(COM_Parse(&cursor), "two words"), 0);
    XCTAssertEqual(std::strcmp(COM_Parse(&cursor), "42"), 0);
    XCTAssertEqual(std::strcmp(COM_Parse(&cursor), "last"), 0);
    XCTAssertEqual(std::strcmp(COM_Parse(&cursor), "{x}"), 0);
    XCTAssertEqual(std::strcmp(COM_Parse(&cursor), ""), 0);
    XCTAssertTrue(cursor == NULL, "end of data clears the cursor");
}

FAKK_TEST(EngineCoreTests, testComParseExtSplitsBracesAndSkipsBlockComments)
{
    char  text[] = "a /* x\n y */ b{c}";
    char *cursor = text;

    XCTAssertEqual(std::strcmp(COM_ParseExt(&cursor, qtrue), "a"), 0);
    XCTAssertEqual(std::strcmp(COM_ParseExt(&cursor, qtrue), "b"), 0);
    XCTAssertEqual(std::strcmp(COM_ParseExt(&cursor, qtrue), "{"), 0);
    XCTAssertEqual(std::strcmp(COM_ParseExt(&cursor, qtrue), "c"), 0);
    XCTAssertEqual(std::strcmp(COM_ParseExt(&cursor, qtrue), "}"), 0);
}

FAKK_TEST(EngineCoreTests, testComParseExtStopsAtLineBreakWhenAsked)
{
    char  text[] = "alpha beta\ngamma";
    char *cursor = text;

    XCTAssertEqual(std::strcmp(COM_ParseExt(&cursor, qfalse), "alpha"), 0);
    XCTAssertEqual(std::strcmp(COM_ParseExt(&cursor, qfalse), "beta"), 0);
    XCTAssertEqual(std::strcmp(COM_ParseExt(&cursor, qfalse), ""), 0, "no token across the line break");
    XCTAssertEqual(std::strcmp(COM_ParseExt(&cursor, qtrue), "gamma"), 0);
}

FAKK_TEST(EngineCoreTests, testCommandTokeniser)
{
    Cmd_TokenizeString("map  \"Hub 1\" second\tthird");
    XCTAssertEqual(Cmd_Argc(), 4);
    XCTAssertEqual(std::strcmp(Cmd_Argv(0), "map"), 0);
    XCTAssertEqual(std::strcmp(Cmd_Argv(1), "Hub 1"), 0);
    XCTAssertEqual(std::strcmp(Cmd_Argv(2), "second"), 0);
    XCTAssertEqual(std::strcmp(Cmd_Argv(3), "third"), 0);
    XCTAssertEqual(std::strcmp(Cmd_Argv(4), ""), 0);
}

// filters and geometry

FAKK_TEST(EngineCoreTests, testComFilterMatchesWildcardsAndStopsAtTheEnd)
{
    XCTAssertTrue(Com_Filter("maps/*.bsp", "maps/hub1.bsp", qfalse));
    XCTAssertTrue(Com_Filter("MAPS/*.BSP", "maps/hub1.bsp", qfalse));
    XCTAssertFalse(Com_Filter("MAPS/*.BSP", "maps/hub1.bsp", qtrue));
    XCTAssertTrue(Com_Filter("pak?.pk3", "pak5.pk3", qfalse));
    XCTAssertTrue(Com_Filter("pak[0-4].pk3", "pak4.pk3", qfalse));
    XCTAssertFalse(Com_Filter("pak[0-4].pk3", "pak5.pk3", qfalse));

    // '?' and '[...]' need a character; the name must not be read past its end.
    XCTAssertFalse(Com_Filter("pak??", "pak", qfalse));
    XCTAssertFalse(Com_Filter("pak[0-9]", "pak", qfalse));

    // A pattern segment longer than the internal buffer is refused, not copied.
    std::string longPattern = "*" + std::string(MAX_TOKEN_CHARS + 100, 'x');
    XCTAssertFalse(Com_Filter(longPattern.c_str(), "xxxx", qfalse));
}

FAKK_TEST(EngineCoreTests, testPointToSegmentDistance)
{
    const vec3_t a = {0, 0, 0};
    const vec3_t b = {10, 0, 0};
    const vec3_t beside = {5, 3, 0};    // closest point is inside the segment
    const vec3_t before = {-4, 3, 0};   // closest point is a
    const vec3_t after = {13, 4, 0};    // closest point is b
    XCTAssertEqualWithAccuracy(PointToSegmentDistanceSquared(beside, a, b), 9.0f, 1e-4f);
    XCTAssertEqualWithAccuracy(PointToSegmentDistanceSquared(before, a, b), 25.0f, 1e-4f);
    XCTAssertEqualWithAccuracy(PointToSegmentDistanceSquared(after, a, b), 25.0f, 1e-4f);
}

// info strings

FAKK_TEST(EngineCoreTests, testInfoStringSetGetReplaceRemove)
{
    char info[MAX_INFO_STRING] = "";

    Info_SetValueForKey(info, "name", "Julie");
    Info_SetValueForKey(info, "skill", "2");
    XCTAssertEqual(std::strcmp(Info_ValueForKey(info, "name"), "Julie"), 0);
    XCTAssertEqual(std::strcmp(Info_ValueForKey(info, "skill"), "2"), 0);
    XCTAssertEqual(std::strcmp(Info_ValueForKey(info, "missing"), ""), 0);

    Info_SetValueForKey(info, "skill", "3");
    XCTAssertEqual(std::strcmp(Info_ValueForKey(info, "skill"), "3"), 0);

    Info_RemoveKey(info, "name");
    XCTAssertEqual(std::strcmp(Info_ValueForKey(info, "name"), ""), 0);
    XCTAssertEqual(std::strcmp(Info_ValueForKey(info, "skill"), "3"), 0);
    XCTAssertTrue(Info_Validate(info));
}

FAKK_TEST(EngineCoreTests, testInfoStringRejectsSeparatorsInKeysAndValues)
{
    char info[MAX_INFO_STRING] = "";

    Info_SetValueForKey(info, "bad\\key", "x");
    Info_SetValueForKey(info, "key", "bad;value");
    Info_SetValueForKey(info, "quote", "a\"b");
    XCTAssertEqual(std::strcmp(info, ""), 0);

    XCTAssertFalse(Info_Validate("\\key\\va\"lue"));
    XCTAssertFalse(Info_Validate("\\key\\va;lue"));
}

// message bits

static void CheckBitsRoundTrip(bool oob)
{
    std::vector<byte> buffer(MAX_MSGLEN);
    msg_t             msg;
    if (oob) {
        MSG_InitOOB(&msg, buffer.data(), buffer.size());
    } else {
        MSG_Init(&msg, buffer.data(), buffer.size());
    }

    struct Item {
        int value;
        int bits;
    };
    std::vector<Item> items;
    uint32_t          state = oob ? 0x51AB1E5u : 0xC0FFEEu;
    // Out-of-band messages are byte-aligned: only 8, 16 and 32-bit fields.
    for (int round = 0; round < 8; ++round) {
        for (int bits = 1; bits <= 32; ++bits) {
            if (oob && bits != 8 && bits != 16 && bits != 32) {
                continue;
            }
            state         = state * 1664525u + 1013904223u;
            uint32_t mask = bits == 32 ? 0xFFFFFFFFu : ((1u << bits) - 1u);
            items.push_back({static_cast<int>(state & mask), bits});
        }
        // Signed fields: negative widths sign-extend on read.
        for (int bits = 2; bits <= 31; bits += 7) {
            if (oob) {
                break;
            }
            state      = state * 1664525u + 1013904223u;
            int  range = 1 << (bits - 1);
            items.push_back({static_cast<int>(state % static_cast<uint32_t>(2 * range)) - range, -bits});
        }
        if (oob) {
            state = state * 1664525u + 1013904223u;
            items.push_back({static_cast<int>(state % 256u) - 128, -8});
            items.push_back({static_cast<int>(state % 65536u) - 32768, -16});
        }
    }

    for (const Item &item : items) {
        MSG_WriteBits(&msg, item.value, item.bits);
    }
    MSG_WriteByte(&msg, 0xAB);
    MSG_WriteShort(&msg, -12345);
    MSG_WriteLong(&msg, -123456789);
    MSG_WriteFloat(&msg, -3.25f);
    MSG_WriteString(&msg, "maps/hub1.bsp");
    XCTAssertFalse(msg.overflowed);

    if (oob) {
        MSG_BeginReadingOOB(&msg);
    } else {
        MSG_BeginReading(&msg);
    }
    for (const Item &item : items) {
        int read = MSG_ReadBits(&msg, item.bits);
        // As in ioquake3, an out-of-band 16-bit read is a signed short.
        int expected = oob && item.bits == 16 ? static_cast<int16_t>(item.value) : item.value;
        if (read != expected) {
            XCTFail("%s: %d bits wrote %d, read %d", oob ? "oob" : "huffman", item.bits, item.value, read);
            return;
        }
    }
    XCTAssertEqual(MSG_ReadByte(&msg), 0xAB);
    XCTAssertEqual(MSG_ReadShort(&msg), -12345);
    XCTAssertEqual(MSG_ReadLong(&msg), -123456789);
    XCTAssertEqualWithAccuracy(MSG_ReadFloat(&msg), -3.25f, 0.0f);
    XCTAssertEqual(std::strcmp(MSG_ReadString(&msg), "maps/hub1.bsp"), 0);
}

FAKK_TEST(EngineCoreTests, testMessageBitsRoundTripOutOfBand)
{
    CheckBitsRoundTrip(true);
}

FAKK_TEST(EngineCoreTests, testMessageBitsRoundTripHuffman)
{
    CheckBitsRoundTrip(false);
}

FAKK_TEST(EngineCoreTests, testMessageOverflowIsFlagged)
{
    byte  buffer[8];
    msg_t msg;
    MSG_InitOOB(&msg, buffer, sizeof(buffer));
    msg.allowoverflow = qtrue;
    for (int i = 0; i < 16; ++i) {
        MSG_WriteLong(&msg, i);
    }
    XCTAssertTrue(msg.overflowed);
}

// Huffman

FAKK_TEST(EngineCoreTests, testHuffmanCompressDecompressRoundTrip)
{
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<byte> buffer(MAX_MSGLEN);
        msg_t             msg;
        MSG_InitOOB(&msg, buffer.data(), buffer.size());

        // Text-like, uniform and constant payloads.
        const size_t length = 1200;
        uint32_t     state  = 0x5EEDu + static_cast<uint32_t>(pass);
        for (size_t i = 0; i < length; ++i) {
            state = state * 1664525u + 1013904223u;
            byte value;
            switch (pass) {
            case 0: value = static_cast<byte>("the quick brown fox "[i % 20]); break;
            case 1: value = static_cast<byte>(state >> 24); break;
            default: value = 0x7F; break;
            }
            buffer[i] = value;
        }
        msg.cursize = length;
        const std::vector<byte> original(buffer.begin(), buffer.begin() + static_cast<long>(length));

        const int offset = 4;   // as for a sequenced packet header
        Huff_Compress(&msg, offset);
        XCTAssertFalse(msg.overflowed);
        if (pass != 1) {
            XCTAssertLessThan(msg.cursize, length, "pass %d should compress", pass);
        } else {
            XCTAssertGreaterThan(msg.cursize, length, "random bytes expand, and must not be truncated");
        }
        Huff_Decompress(&msg, offset);

        XCTAssertEqual(msg.cursize, length);
        XCTAssertTrue(std::memcmp(buffer.data(), original.data(), length) == 0, "pass %d differs", pass);
    }
}

FAKK_TEST(EngineCoreTests, testHuffmanCompressThatDoesNotFitIsRefused)
{
    // Random bytes in a buffer with no room to expand.
    std::vector<byte> buffer(256);
    uint32_t          state = 0xBADu;
    for (byte &b : buffer) {
        state = state * 1664525u + 1013904223u;
        b     = static_cast<byte>(state >> 24);
    }
    const std::vector<byte> original = buffer;
    msg_t                   msg;
    MSG_InitOOB(&msg, buffer.data(), buffer.size());
    msg.cursize = buffer.size();

    Huff_Compress(&msg, 0);
    XCTAssertTrue(msg.overflowed);
    XCTAssertEqual(msg.cursize, buffer.size());
    XCTAssertTrue(buffer == original, "a refused compression leaves the message untouched");
}


// file names

// The old backward scan read before the string for "" and one-character
// names (UBSan, found by suite T5 under --sanitize).
FAKK_TEST(EngineCoreTests, testGetExtensionStaysInsideTheName)
{
    const char *cases[][2] = {
        {"", ""},           {"a", ""},          {".", ""},           {".b", ""},
        {"map.bsp", "bsp"}, {"a/b.c/d", ""},    {"a/.b", "b"},       {"maps/x.y.bsp", "bsp"},
        {"name.", ""},      {"dir/file", ""},
    };
    for (const auto &c : cases) {
        XCTAssertEqual(std::strcmp(COM_GetExtension(c[0]), c[1]), 0, "COM_GetExtension(\"%s\")", c[0]);
    }
}
