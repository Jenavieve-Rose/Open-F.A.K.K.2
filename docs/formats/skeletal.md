# Skeletal models and animations (SKB, SKA)

**Source:** Ritual's `qcommon/qfiles.h`: `skelHeader_t` ("SKL ", version 3), `skelSurface_t`, `skelVertex_t`, `skelWeight_t`, `skelBoneName_t`, `skelAnimHeader_t` ("SKAN", version 3), `skelFrame_t`, `skelBone_t`, with `TIKI_BONE_QUAT_MULTIPLIER` and `TIKI_BONE_OFFSET_MULTIPLIER`; the exporter's behaviour from `fakk2-master/docs/MAX2SKL Reference Guide.doc`.

**SKB.** A 92-byte header (name, surface and bone counts, offsets), bones of 72 bytes (parent, flags, name; 68 in version 1 without flags), then surfaces (96-byte headers) with triangles, a collapse map and variable-length vertices: normal, texture coordinates, a weight count and weights (bone, weight, offset). Versions 1 and 2 share the version 3 layout otherwise.

**SKA.** A 108-byte header (name, type, frame and bone counts, total and frame time, total delta, frame offset). Each frame holds bounds, radius and delta, then per bone a quaternion and an offset: version 3 packs them as shorts (quaternion × 1/32767, offset × 1/63, one padding short); versions 1 and 2 store seven floats and have no type field. A type other than `TIKI_ANIM_NO_OFFSETS` (1) plays as normal; three retail files carry 0xCCCCCCCC there.

**Conventions (measured).** Quaternions are (x, y, z, w). The bone rotation as a column-vector matrix is the conjugate of the usual quaternion matrix; offsets are in the parent's frame. World rotation is parent × local, origin is parent origin + parent rotation × offset. Parents precede children in every skeleton, so a pose composes in one pass. Skinned retail meshes land within 1.5 units of the exporter's stored frame bounds.

**Frame pairs.** A refEntity's `frame`/`oldframe`/`backlerp` lerp between neighbouring frames only, including the wrap from the last frame to the first (and back, for delta-driven animations stepping backwards); any other jump shows `frame` (`fakk::SampleBetweenFrames`). Lerping a wrap as a time swept through the whole animation for one frame each loop.

**Bone controllers.** `bone_tag`/`bone_angles` are sent; `bone_quat` (like `quat` and `mat`) is not, and the client rebuilds it with `EulerToQuat` after each delta read, as Ritual's client did. A controller turns its bone's model-space axes about the bone's pivot once the parent is composed, and the bone's children follow (Ritual's skeletor `m_controller`, `RotateBy`). The actors' lip sync is a pitch controller on `tag_mouth`, driven from the `.lip` amplitudes.

**Pose evaluator.** Legs-flagged bones (`TIKI_BONEFLAG_LEG`) take the legs channel, the rest the torso channel; each channel can cross-blend from a previous animation. `scripts/skeletal-reference.py` is an independent evaluator; `tests/golden/skeletal-tags.txt` holds its tag positions for five characters and three animations each.

**Checks.** Bones 1..100, surfaces ≤ 32, vertices ≤ 1,200, triangles ≤ 4,096, frames 1..2,048, weights per vertex ≤ 100; every parent, weight bone, triangle index and collapse target is in range. **Retail data:** 37 SKB and 1,276 of 1,278 SKA load; the two `marktest.ska` files are truncated and unused.
