/*
 *  os::LogRing (<servers/libserver/logring.h>): the queue between a
 *  server's dbprintf() calls and the thread that sends them on
 *  (libserver/dbprintf.cpp)
 */
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <servers/libserver/logring.h>
#include "test.h"

using namespace os;

TEST( logring_order_and_levels )
{
	static LogRing r;			/* 32 KB: not on the stack */
	r.Reset();
	char zText[LogRing::TEXT_SIZE];
	int nLevel = -1;
	CHECK( !r.Get( &nLevel, zText ) );
	CHECK( r.Put( 3, "one" ) );
	CHECK( r.Put( 6, "two" ) );
	CHECK( r.Get( &nLevel, zText ) );
	CHECK_EQ( std::string( zText ), "one" );
	CHECK_EQ( nLevel, 3 );
	CHECK( r.Get( &nLevel, zText ) );
	CHECK_EQ( std::string( zText ), "two" );
	CHECK_EQ( nLevel, 6 );
	CHECK( !r.Get( &nLevel, zText ) );
}

TEST( logring_full_then_room_again )
{
	static LogRing r;
	r.Reset();
	char zText[LogRing::TEXT_SIZE];
	int nLevel;
	for( int i = 0; i < LogRing::SLOTS; i++ )
	{
		char z[16];
		sprintf( z, "line %d", i );
		CHECK( r.Put( 6, z ) );
	}
	CHECK( !r.Put( 6, "no room" ) );		/* full: turned away, nothing overwritten */
	CHECK_EQ( r.GetDropped(), 1u );
	CHECK( r.Get( &nLevel, zText ) );
	CHECK_EQ( std::string( zText ), "line 0" );
	CHECK( r.Put( 6, "after" ) );			/* one slot free again */
	for( int i = 1; i < LogRing::SLOTS; i++ )
		CHECK( r.Get( &nLevel, zText ) );
	CHECK_EQ( std::string( zText ), std::string( "line " ) + "63" );
	CHECK( r.Get( &nLevel, zText ) );
	CHECK_EQ( std::string( zText ), "after" );
	CHECK( !r.Get( &nLevel, zText ) );
	/* round and round: the slots' numbers keep going */
	for( int i = 0; i < 1000; i++ )
	{
		CHECK( r.Put( 6, "x" ) );
		CHECK( r.Get( &nLevel, zText ) );
	}
	CHECK( !r.Get( &nLevel, zText ) );
}

TEST( logring_zeroes_are_empty )
{
	/* a static ring before its constructors run (there are none): all
	   zeroes must be an empty ring, as in dbprintf.cpp */
	static char aBytes[sizeof( LogRing )];
	memset( aBytes, 0, sizeof( aBytes ) );
	LogRing *pcRing = reinterpret_cast<LogRing *>( aBytes );
	char zText[LogRing::TEXT_SIZE];
	int nLevel;
	CHECK( !pcRing->Get( &nLevel, zText ) );
	for( int i = 0; i < LogRing::SLOTS; i++ )
		CHECK( pcRing->Put( 6, "z" ) );
	CHECK( !pcRing->Put( 6, "full" ) );
	for( int i = 0; i < LogRing::SLOTS; i++ )
		CHECK( pcRing->Get( &nLevel, zText ) );
	CHECK( !pcRing->Get( &nLevel, zText ) );
}

TEST( logring_cuts_long_lines )
{
	static LogRing r;
	r.Reset();
	std::string cLong( 2000, 'a' );
	char zText[LogRing::TEXT_SIZE];
	int nLevel;
	CHECK( r.Put( 6, cLong.c_str() ) );
	CHECK( r.Get( &nLevel, zText ) );
	CHECK_EQ( strlen( zText ), (size_t)LogRing::TEXT_SIZE - 1 );
}

/* Four writers at once, one reader: every line taken out once, each
   writer's in its order */
static LogRing g_cShared;
static volatile int g_nWritersDone = 0;
enum { WRITERS = 4, PER_WRITER = 20000 };

static void *writer( void *pData )
{
	int nId = (int)(long)pData;
	for( int i = 0; i < PER_WRITER; i++ )
	{
		char z[32];
		sprintf( z, "%d %d", nId, i );
		while( !g_cShared.Put( 6, z ) )
			;		/* full: wait for the reader (dbprintf() would print to the kernel instead) */
	}
	__sync_fetch_and_add( &g_nWritersDone, 1 );
	return NULL;
}

TEST( logring_many_writers_one_reader )
{
	g_cShared.Reset();
	g_nWritersDone = 0;
	pthread_t ahThreads[WRITERS];
	for( long i = 0; i < WRITERS; i++ )
		pthread_create( &ahThreads[i], NULL, writer, (void *)i );
	int anNext[WRITERS] = { 0, 0, 0, 0 };
	int nTaken = 0, nBad = 0;
	char zText[LogRing::TEXT_SIZE];
	int nLevel;
	while( nTaken < WRITERS * PER_WRITER )
	{
		if( !g_cShared.Get( &nLevel, zText ) )
			continue;
		int nId = -1, n = -1;
		if( sscanf( zText, "%d %d", &nId, &n ) != 2 || nId < 0 || nId >= WRITERS || n != anNext[nId] )
			nBad++;
		else
			anNext[nId]++;
		nTaken++;
	}
	for( int i = 0; i < WRITERS; i++ )
		pthread_join( ahThreads[i], NULL );
	CHECK_EQ( nBad, 0 );
	CHECK_EQ( nTaken, WRITERS * PER_WRITER );
	CHECK( !g_cShared.Get( &nLevel, zText ) );
	CHECK_EQ( g_nWritersDone, (int)WRITERS );
}
