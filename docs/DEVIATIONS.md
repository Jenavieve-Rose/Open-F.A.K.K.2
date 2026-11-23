# Deviations from Ritual's game code

Every behaviour change the port forces on Ritual's `fgame` and `cgame` code (audit A3.5). The rule is to keep what the retail 32-bit Windows build did wherever its behaviour was defined, even when it looks wrong, and to take the evident intent only where the original was undefined behaviour that a 64-bit system or another compiler would turn into something else (a crash, garbage, a different value). Changes that keep retail behaviour exactly, such as the C++ dialect fixes, are not listed here; `git log -- game/` has them.

## Printed text

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| `str` objects passed to `%s` (11 calls, including the "You need the %s" centre prints in `doors.cpp`, `misc.cpp`, `scriptslave.cpp`, `trigger.cpp`) | Printed the bytes of the string's internal block, starting with a pointer: a few garbage characters | Prints the string | Passing a non-POD object through `...` is undefined; clang aborts at run time |
| Boss health cvar (`actor.cpp`) | `sprintf( "%.5f", 0 )`: an `int` read as a `double`, whatever the stack held | `"0.00000"` | Undefined; on arm64 the value comes from a floating-point register |
| `Fov = %d` (`player.cpp`) | The low half of a `double` | The field of view as an integer | Undefined (`float` passed for `%d`) |
| `Illegal syntax '%s'` (`characterstate.cpp`) | The bytes of a `str *` | The offending token | Undefined (`&token` passed for `%s`) |
| `no free spots for lightstyle %s` (`cg_lightstyles.cpp`) | Whatever followed on the stack | The light style's name | Undefined (missing argument) |
| `Processing Ent Commands` debug line (`cg_commands.cpp`) | Three conversions, two arguments | The entity number, animation and frame | Undefined (missing argument) |
| `Archive is from version %.2f` (`archive.cpp`) | An `unsigned` read as a `double` | The version number | Undefined |
| Event documentation dump (`listener.cpp`, twice) | The format held `% =`, an invalid conversion, so the line depended on the C runtime | The line reads `% = cache command.` (written `%%`) | Undefined |
| Text handed straight to a printf-style function as its format (19 calls: centre prints of level messages, debug output) | Any `%` in the text was read as a conversion | Printed through `"%s"` | Identical unless the text holds a `%`, which was undefined |
| Formatted text longer than its buffer (`sprintf`, `vsprintf` into fixed arrays, `va`, `Com_sprintf`) | Overran the buffer | Truncated at the buffer's size | Buffer overflow |

## Saves

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| `ps.groundTrace.ent` after loading a save (`G_ArchiveClient`) | The pointer value from the session that wrote the save, dangling until the next move recomputed it | `NULL` until the next move | The value is meaningless in a new process and 8 bytes wide on 64-bit systems. The 4 bytes the save holds are kept and written back unchanged, so retail saves still round-trip byte for byte |

| Script positions in saves (`GameScriptMarker`, written for every script and thread) | The 256-byte token buffer was written whole: the token, then whatever the stack held, often pointer values | The token, then zeros | A save must not hold pointer values (A3.3), and stack contents differ on every run. Reading ignores those bytes, so retail saves load the same |

| `Entity::groundplane` and `orientation`, written raw in every entity | Left as whatever the allocation held until the entity first touched the ground or turned | Zero until then | Uninitialised bytes in a save differ from run to run; an archive written twice must match (T3.6) |

The on-disk format is otherwise Ritual's, byte for byte: 32-bit size records, 4-byte safe-pointer indexes and the 2,112-byte 32-bit layout of `gclient_t`, whatever the host's type sizes (chunk 3.6).

## Arithmetic

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| `Q_rsqrt` (`q_math.c`) | x87 assembly: the bit trick, then one Newton step in 80-bit precision | The C version: the same bit trick, one Newton step in single precision | No assembly in the port (design doc, section 5). Results differ in the last bits; replay tests pin the effect (T3.9) |
| `BoxOnPlaneSide` (`q_math.c`) | x87 assembly | Ritual's own C version | As above; the comparisons are the same, intermediate precision is not |
| Script `%` by zero (`ScriptVariable::Var_Mod`) | The x86 division trapped and the game crashed | A script error; the variable keeps its value | Integer division by zero is undefined, and arm64 returns 0 without trapping |
| Script `/` into an integer (`Var_Div`) when the quotient is outside `int`'s range, a division by zero among them | x86's conversion gave INT_MIN | INT_MIN, written out | The conversion is undefined in C; arm64 saturates instead |
| Actor flags 32 to 63 (`Actor::SetActorFlag`, `GetActorFlag`) | `1 << flag` with `flag` up to 63; the x86 shift instruction used the count modulo 32, which picked the right bit of `actor_flags2` | `1u << ( flag & 31 )`: the same bit, written out | Shifting a 32-bit value by 32 or more is undefined; arm64 does not mask the same way for every width |

## Build

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| Debug configuration of `fgame` and `cgame` | Ritual's Debug build stopped at `assert` calls that retail maps reach (for example `Entity::SetTargetName` on a map that names the world); the shipped Release build had none | The game code is built with `NDEBUG` in every configuration, as retail was. The CMake option `FAKK2_GAME_ASSERTS` puts the asserts back | Retail behaviour in every build; sanitizers still check Debug builds |


## Memory

| Where | Retail | Now | Why |
| --- | --- | --- | --- |
| `Sentient` constructor | `memset` over its `SafePtr<Weapon>` array, zeroing their vtable pointers and safe-pointer links | Each element set to `NULL` | Overwriting a vtable pointer is undefined; the elements were already empty |
| `G_Error` (`g_main.cpp`) | Threw the address of a local array, read by every `catch` after the frame was gone; a Debug build also stopped at `assert( 0 )` | Throws a pointer to a static buffer; no assert, so Debug and Release report the error the same way | Reading a dead stack frame is undefined |
| `Emitter`'s response table (`nature.cpp`) | Had no `{ NULL, NULL }` terminator, so building its event lookup read on into whatever the compiler placed next | Terminated after its one entry | Reading past an array is undefined; the class answers the same event either way |
| `Class::operator new` in Release builds (`class.cpp`) | Kept the size in a 4-byte header, so objects were 4-byte aligned (fine on 32-bit x86) | The header is one `max_align_t` wide | Misaligned 8-byte members are undefined on 64-bit systems |
| `Entity::SurfaceCommand` with an empty surface name (`entity.cpp`) | Tested the byte before the string for `*` | An empty name is never a wildcard | Reading before an array is undefined; the byte was almost never `*` |
| `Entity::setModel` called with the entity's own model name, as loading a save does (`entity.cpp`) | Read the name again after assigning `model`, which had freed it | Reads the new copy, which ends with the same name | Use after free; the freed block usually still held the old text |
| Event deallocation (`listener.cpp`) | `delete[]` through `void *` | `delete[]` through `char *`, matching the `new char[]` | Undefined |
