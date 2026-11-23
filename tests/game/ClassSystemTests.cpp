// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - T3.2 (class system) and T3.3 (containers, strings,
// SafePtr and Listener events) on Ritual's game code, through the mock engine.
#include <algorithm>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "GameFixture.h"

#include "g_local.h"
#include "level.h"

namespace {

std::vector<std::string> CompiledSources()
{
    std::vector<std::string> out;
    std::ifstream            list( FAKK2_FGAME_SOURCES );
    std::string              line;
    while ( std::getline( list, line ) ) {
        if ( !line.empty() ) {
            out.push_back( line );
        }
    }
    return out;
}

// Class names given to CLASS_DECLARATION in the compiled sources.
std::multiset<std::string> DeclaredClasses()
{
    std::multiset<std::string> names;
    const std::regex           declaration( R"(^\s*CLASS_DECLARATION\s*\(\s*\w+\s*,\s*(\w+)\s*,)" );
    for ( const std::string &source : CompiledSources() ) {
        std::ifstream in( fakktest::ProjectPath( source.c_str() ) );
        std::string   line;
        while ( std::getline( in, line ) ) {
            std::smatch m;
            if ( std::regex_search( line, m, declaration ) ) {
                names.insert( m[ 1 ] );
            }
        }
    }
    return names;
}

std::vector<ClassDef *> RegisteredClasses()
{
    std::vector<ClassDef *> out;
    ClassDef               *list = getClassList();
    for ( ClassDef *c = list->next; c != list; c = c->next ) {
        out.push_back( c );
    }
    return out;
}

// A listener that logs the events it receives, for T3.3.
std::vector<std::string> g_received;

} // namespace

Event EV_Probe_Mark( "openfakk2_probe_mark", EV_DEFAULT, "s", "label", "test: log the label" );

class ProbeListener : public Listener
{
  public:
    CLASS_PROTOTYPE( ProbeListener );
    void Mark( Event *ev ) { g_received.push_back( ev->GetString( 1 ) ); }
};

CLASS_DECLARATION( Listener, ProbeListener, NULL ){ { &EV_Probe_Mark, &ProbeListener::Mark }, { NULL, NULL } };

// --- T3.2 -------------------------------------------------------------------

FAKK_TEST( GameClassSystem, testEveryDeclarationRegistersOnce )
{
    gametest::Game();
    const std::multiset<std::string> declared   = DeclaredClasses();
    const std::vector<ClassDef *>    registered = RegisteredClasses();
    XCTAssertGreaterThan( declared.size(), size_t( 150 ) );

    std::map<std::string, int> seen;
    for ( ClassDef *c : registered ) {
        ++seen[ c->classname ];
    }
    for ( const auto &[ name, count ] : seen ) {
        XCTAssertEqual( count, 1, "%s registered %d times", name.c_str(), count );
    }
    for ( const std::string &name : std::set<std::string>( declared.begin(), declared.end() ) ) {
        XCTAssertEqual( declared.count( name ), size_t( 1 ), "%s declared more than once", name.c_str() );
        XCTAssertEqual( seen.count( name ), size_t( 1 ), "%s is declared but not registered", name.c_str() );
        ClassDef *c = getClass( name.c_str() );
        XCTAssertTrue( c != nullptr && std::string( c->classname ) == name, "getClass(%s)", name.c_str() );
    }
    // Every registered class is a declared one, plus this file's ProbeListener.
    for ( const auto &[ name, count ] : seen ) {
        XCTAssertTrue( declared.count( name ) == 1 || name == "ProbeListener", "%s registered, not declared",
                       name.c_str() );
    }
    XCTAssertEqual( registered.size(), declared.size() + 1 );
}

FAKK_TEST( GameClassSystem, testSuperclassChainsReachClass )
{
    gametest::Game();
    for ( ClassDef *c : RegisteredClasses() ) {
        if ( std::string( c->classname ) == "Class" ) {
            continue;
        }
        XCTAssertTrue( c->super != nullptr, "%s has no superclass", c->classname );
        int        depth = 0;
        ClassDef *s     = c;
        while ( s->super && depth < 64 ) {
            s = s->super;
            ++depth;
        }
        XCTAssertEqual( std::string( s->classname ), std::string( "Class" ), "%s", c->classname );
        XCTAssertTrue( checkInheritance( "Class", c->classname ) );
    }
}

FAKK_TEST( GameClassSystem, testResponseLookupForSampledClasses )
{
    gametest::Game();
    // 20 classes from across the module: every event a class (or a
    // superclass) answers resolves to the most-derived response.
    const char *sample[] = { "Entity",   "Animate",   "Sentient",    "Player",     "Actor",
                             "Weapon",   "Item",      "AmmoEntity",         "Door",       "ScriptSlave",
                             "Trigger",  "Camera",    "Projectile",  "Explosion",  "Mover",
                             "PathNode", "World",     "ScriptThread", "Listener",  "Rope" };
    int checkedClasses = 0;
    for ( const char *name : sample ) {
        ClassDef *c = getClass( name );
        XCTAssertTrue( c != nullptr, "class %s missing", name );
        if ( !c ) {
            continue;
        }
        ++checkedClasses;
        XCTAssertEqual( c->numEvents, Event::NumEventCommands() );
        std::set<int> set;
        for ( ClassDef *k = c; k; k = k->super ) {
            for ( int i = 0; k->responses && k->responses[ i ].event; ++i ) {
                const int ev = int( *k->responses[ i ].event );
                XCTAssertTrue( ev > 0 && ev < c->numEvents );
                if ( set.insert( ev ).second ) {
                    // The nearest class's entry wins.
                    if ( k->responses[ i ].response ) {
                        XCTAssertTrue( c->responseLookup[ ev ] == &k->responses[ i ].response, "%s event %d", name,
                                       ev );
                    } else {
                        XCTAssertTrue( c->responseLookup[ ev ] == nullptr );
                    }
                }
            }
        }
        XCTAssertGreaterThan( set.size(), size_t( 0 ), "%s answers no events", name );
    }
    XCTAssertEqual( checkedClasses, 20 );
}

// --- T3.3 -------------------------------------------------------------------

FAKK_TEST( GameContainers, testStr )
{
    str a = "Heavy";
    str b( " Metal" );
    str c = a + b;
    XCTAssertEqual( std::string( c.c_str() ), std::string( "Heavy Metal" ) );
    XCTAssertEqual( c.length(), 11 );
    XCTAssertTrue( c == "Heavy Metal" );
    XCTAssertTrue( c.icmp( "HEAVY METAL" ) == 0 );
    c += 2;
    XCTAssertEqual( std::string( c.c_str() ), std::string( "Heavy Metal2" ) );
    str copy = c;
    copy[ 0 ] = 'h';
    XCTAssertEqual( std::string( c.c_str() ), std::string( "Heavy Metal2" ) ); // copies do not share
    str empty;
    XCTAssertEqual( empty.length(), 0 );
    XCTAssertEqual( std::string( empty.c_str() ), std::string() );
    str big;
    for ( int i = 0; i < 1000; i++ ) {
        big += "x";
    }
    XCTAssertEqual( big.length(), 1000 );
}

FAKK_TEST( GameContainers, testContainer )
{
    Container<int> list;
    XCTAssertEqual( list.NumObjects(), 0 );
    for ( int i = 1; i <= 100; i++ ) {
        XCTAssertEqual( list.AddObject( i * 3 ), i ); // 1-based indices
    }
    XCTAssertEqual( list.NumObjects(), 100 );
    XCTAssertEqual( list.ObjectAt( 1 ), 3 );
    XCTAssertEqual( list.ObjectAt( 100 ), 300 );
    XCTAssertEqual( list.IndexOfObject( 30 ), 10 );
    XCTAssertEqual( list.AddUniqueObject( 30 ), 10 );
    list.RemoveObjectAt( 1 );
    XCTAssertEqual( list.NumObjects(), 99 );
    XCTAssertEqual( list.ObjectAt( 1 ), 6 );
    list.AddObjectAt( 1, 3 );
    XCTAssertEqual( list.ObjectAt( 1 ), 3 );
    list.RemoveObject( 300 );
    XCTAssertFalse( list.ObjectInList( 300 ) );
    list.Sort( []( const void *a, const void *b ) { return *( const int * )b - *( const int * )a; } );
    XCTAssertEqual( list.ObjectAt( 1 ), 297 );
    list.FreeObjectList();
    XCTAssertEqual( list.NumObjects(), 0 );
}

FAKK_TEST( GameContainers, testVector )
{
    Vector a( 1, 2, 3 );
    Vector b( 4, 5, 6 );
    XCTAssertEqualWithAccuracy( a * b, 32.0f, 1e-5f );
    Vector c;
    c.CrossProduct( a, b );
    XCTAssertEqualWithAccuracy( c.x, -3.0f, 1e-5f );
    XCTAssertEqualWithAccuracy( c.y, 6.0f, 1e-5f );
    XCTAssertEqualWithAccuracy( c.z, -3.0f, 1e-5f );
    Vector d( 3, 4, 0 );
    XCTAssertEqualWithAccuracy( d.length(), 5.0f, 1e-5f );
    d.normalize();
    XCTAssertEqualWithAccuracy( d.length(), 1.0f, 1e-5f );
    Vector angles( 0, 90, 0 );
    Vector fwd;
    angles.AngleVectors( &fwd );
    XCTAssertEqualWithAccuracy( fwd.y, 1.0f, 1e-5f );
    XCTAssertEqualWithAccuracy( fwd.x, 0.0f, 1e-5f );
}

FAKK_TEST( GameContainers, testSafePtrClearsOnDelete )
{
    gametest::Game();
    ProbeListener          *probe = new ProbeListener;
    SafePtr<ProbeListener>  a     = probe;
    SafePtr<ProbeListener>  b( a );
    SafePtr<ProbeListener>  c;
    c = b;
    XCTAssertTrue( a == probe );
    XCTAssertTrue( ( ProbeListener * )c == probe );
    delete probe;
    XCTAssertTrue( ( ProbeListener * )a == nullptr );
    XCTAssertTrue( ( ProbeListener * )b == nullptr );
    XCTAssertTrue( ( ProbeListener * )c == nullptr );
}

FAKK_TEST( GameContainers, testListenerEventsPostCancelOrder )
{
    gametest::Game();
    g_received.clear();
    const float start = level.time;
    ProbeListener *probe = new ProbeListener;

    auto mark = []( const char *label ) {
        Event *ev = new Event( EV_Probe_Mark );
        ev->AddString( label );
        return ev;
    };
    // Immediate processing.
    probe->ProcessEvent( mark( "now" ) );
    XCTAssertEqual( g_received.size(), size_t( 1 ) );

    // Posted events run in time order, and in post order at equal times.
    probe->PostEvent( mark( "c" ), 0.3f );
    probe->PostEvent( mark( "a" ), 0.1f );
    probe->PostEvent( mark( "b1" ), 0.2f );
    probe->PostEvent( mark( "b2" ), 0.2f );
    probe->PostEvent( mark( "late" ), 5.0f );
    XCTAssertTrue( probe->EventPending( EV_Probe_Mark ) );

    level.time = start + 0.25f;
    L_ProcessPendingEvents();
    level.time = start + 0.35f;
    L_ProcessPendingEvents();

    // Cancelling removes what is still queued.
    probe->CancelEventsOfType( EV_Probe_Mark );
    XCTAssertFalse( probe->EventPending( EV_Probe_Mark ) );
    level.time = start + 10.0f;
    L_ProcessPendingEvents();

    const std::vector<std::string> expected = { "now", "a", "b1", "b2", "c" };
    XCTAssertEqual( g_received, expected );

    // Deleting a listener drops its pending events.
    probe->PostEvent( mark( "orphan" ), 0.1f );
    delete probe;
    level.time = start + 20.0f;
    L_ProcessPendingEvents();
    XCTAssertEqual( g_received.size(), expected.size() );
    level.time = start;
}
