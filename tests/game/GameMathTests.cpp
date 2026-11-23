// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - A3.4: the C code that replaced Ritual's x87 assembly, and
// the float-to-integer conversion the port spelled out, give the results the
// retail build relied on.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

#include "TestSupport.h"

#include "q_shared.h"

namespace {

uint32_t Bits( float f )
{
    uint32_t u;
    std::memcpy( &u, &f, sizeof( u ) );
    return u;
}

} // namespace

// Q_rsqrt: the bit trick plus one Newton step. The x87 version ran the step
// in 80-bit precision; in single precision the result is the same within the
// method's own error (under 0.18%), and is pinned bit for bit here so a
// compiler or platform change shows up. The pinned values were computed
// independently, rounding each single-precision step (2026-11-23).
FAKK_TEST( GameMath, testRsqrtMatchesTheReciprocalSquareRoot )
{
    for ( float x : { 1e-6f, 0.01f, 0.5f, 1.0f, 2.0f, 3.0f, 10.0f, 1024.0f, 65536.0f, 1e6f, 3.4e38f } ) {
        const float exact = 1.0f / std::sqrt( x );
        XCTAssertEqualWithAccuracy( Q_rsqrt( x ), exact, exact * 0.0018f, "x = %g", double( x ) );
    }
    XCTAssertEqual( Bits( Q_rsqrt( 1.0f ) ), 0x3f7f910fu );
    XCTAssertEqual( Bits( Q_rsqrt( 2.0f ) ), 0x3f34f95eu );
    XCTAssertEqual( Bits( Q_rsqrt( 1024.0f ) ), 0x3cff910fu );
}

// BoxOnPlaneSide: 1 in front, 2 behind, 3 crossing, for every plane type,
// against the eight corners tested one by one.
FAKK_TEST( GameMath, testBoxOnPlaneSideAgreesWithTheCorners )
{
    int checked = 0;
    for ( int a = 0; a < 12; a++ ) {
        cplane_t plane;
        memset( &plane, 0, sizeof( plane ) );
        if ( a < 3 ) {
            plane.normal[ a ] = 1; // axial
        } else {
            const float yaw = float( a ) * 0.7f, pitch = float( a ) * 0.3f;
            plane.normal[ 0 ] = std::cos( yaw ) * std::cos( pitch );
            plane.normal[ 1 ] = std::sin( yaw ) * std::cos( pitch );
            plane.normal[ 2 ] = std::sin( pitch ) * ( a % 2 ? -1.0f : 1.0f );
        }
        plane.type = a < 3 ? a : PLANE_NON_AXIAL;
        SetPlaneSignbits( &plane );
        for ( float dist : { -40.0f, -8.0f, 0.0f, 3.0f, 25.0f, 90.0f } ) {
            plane.dist = dist;
            for ( float c : { -60.0f, -10.0f, 0.0f, 20.0f, 70.0f } ) {
                vec3_t mins = { c - 16, c * 0.5f - 16, -c - 24 }, maxs = { c + 16, c * 0.5f + 16, -c + 24 };
                int    front = 0, back = 0;
                for ( int corner = 0; corner < 8; corner++ ) {
                    vec3_t p = { ( corner & 1 ) ? maxs[ 0 ] : mins[ 0 ], ( corner & 2 ) ? maxs[ 1 ] : mins[ 1 ],
                                 ( corner & 4 ) ? maxs[ 2 ] : mins[ 2 ] };
                    const float d = DotProduct( p, plane.normal ) - plane.dist;
                    front |= d >= 0;
                    back |= d < 0;
                }
                const int expected = ( front ? 1 : 0 ) | ( back ? 2 : 0 );
                XCTAssertEqual( BoxOnPlaneSide( mins, maxs, &plane ), expected, "plane %d dist %g box %g", a,
                                double( dist ), double( c ) );
                ++checked;
            }
        }
    }
    XCTAssertEqual( checked, 12 * 6 * 5 );
}

// AngleMod: x86 converted NaN and out-of-range values to INT_MIN, so the
// angle came out 0; in range, the conversion truncates toward zero.
FAKK_TEST( GameMath, testAngleModKeepsTheX86Conversion )
{
    XCTAssertEqual( AngleMod( std::numeric_limits<float>::quiet_NaN() ), 0.0f );
    XCTAssertEqual( AngleMod( std::numeric_limits<float>::infinity() ), 0.0f );
    XCTAssertEqual( AngleMod( -std::numeric_limits<float>::infinity() ), 0.0f );
    XCTAssertEqual( AngleMod( 1e10f ), 0.0f );
    XCTAssertEqual( AngleMod( -1e10f ), 0.0f );
    XCTAssertEqualWithAccuracy( AngleMod( 90.0f ), 90.0f, 1e-4f );
    XCTAssertEqualWithAccuracy( AngleMod( 450.0f ), 90.0f, 1e-4f );
    XCTAssertEqualWithAccuracy( AngleMod( -90.0f ), 270.0f, 1e-4f );
    // Truncation, not rounding: 0.004 degrees is 0.73 units, so 0.
    XCTAssertEqual( AngleMod( 0.004f ), 0.0f );
    XCTAssertEqualWithAccuracy( AngleMod( -0.004f ), 0.0f, 1e-6f );
}
