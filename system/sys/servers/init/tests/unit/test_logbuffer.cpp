/*
 *  init's log records (logbuffer.cpp): numbering, the per-tag rings,
 *  INIT_GET_LOG's reads, and the delivery to syslogserver: nothing lost and
 *  nothing twice when syslogserver dies part way through a batch and comes
 *  back (with its duplicate check, log_already_written(), as
 *  syslog_server.cpp does it).
 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <servers/libserver/log.h>
#include "logbuffer.h"
#include "test.h"

using namespace os;

static LogRecord rec( const char *pzTag, const std::string &cText, bigtime_t nTime = 1794152513000000LL )
{
	LogRecord r;
	r.m_cTag = pzTag;
	r.m_cText = cText;
	r.m_nPid = 10;
	r.m_nTime = nTime;
	return r;
}

static std::string seqs( const std::vector<LogRecord> &c )
{
	std::string s;
	for( size_t i = 0; i < c.size(); i++ )
	{
		char z[24];
		snprintf( z, sizeof( z ), "%s%lld", i ? " " : "", (long long)c[i].m_nSeq );
		s += z;
	}
	return s;
}

TEST( logbuffer_numbers_and_rings )
{
	LogBuffer b( 1000 );
	LogRecord r = rec( "a", "one" );
	CHECK_EQ( b.Add( r ), 1LL );
	CHECK_EQ( r.m_nSeq, 1LL );
	LogRecord r2 = rec( "b", "two" );
	CHECK_EQ( b.Add( r2 ), 2LL );
	CHECK( b.HasTag( "a" ) );
	CHECK( !b.HasTag( "c" ) );
	/* ring a: 1000 bytes; each record is 100 text + 1 tag + 48 = 149: six fit */
	for( int i = 0; i < 20; i++ )
	{
		LogRecord x = rec( "a", std::string( 100, 'x' ) );
		b.Add( x );
	}
	bool bMore;
	std::vector<LogRecord> c = b.Get( "a", 0, 0, 100000, &bMore );
	CHECK_EQ( c.size(), (size_t)6 );
	CHECK_EQ( c.back().m_nSeq, 22LL );
	CHECK_EQ( c.front().m_nSeq, 17LL );
	CHECK( !bMore );
	/* b is untouched by a's turnover */
	c = b.Get( "b", 0, 0, 100000, &bMore );
	CHECK_EQ( seqs( c ), "2" );
	/* nothing was acknowledged: what left ring a was lost to syslogserver */
	CHECK_EQ( b.GetLost(), 15LL );
}

TEST( logbuffer_get )
{
	LogBuffer b( 65536 );
	for( int i = 0; i < 10; i++ )
	{
		LogRecord r = rec( i % 2 ? "odd" : "even", "line" );
		b.Add( r );
	}
	bool bMore;
	CHECK_EQ( seqs( b.Get( "odd", 0, 0, 100000, &bMore ) ), "2 4 6 8 10" );
	CHECK_EQ( seqs( b.Get( "odd", 0, 2, 100000, &bMore ) ), "8 10" );
	CHECK_EQ( seqs( b.Get( "odd", 4, 0, 100000, &bMore ) ), "6 8 10" );
	CHECK_EQ( seqs( b.Get( "odd", 10, 0, 100000, &bMore ) ), "" );
	CHECK_EQ( seqs( b.Get( "none", 0, 0, 100000, &bMore ) ), "" );
	/* every tag, merged in order */
	CHECK_EQ( seqs( b.Get( "", 0, 0, 100000, &bMore ) ), "1 2 3 4 5 6 7 8 9 10" );
	CHECK_EQ( seqs( b.Get( "", 0, 3, 100000, &bMore ) ), "8 9 10" );
	CHECK_EQ( seqs( b.Get( "", 7, 0, 100000, &bMore ) ), "8 9 10" );
	/* a reply's size limit: at least one, "more" said */
	CHECK_EQ( seqs( b.Get( "", 0, 0, 120, &bMore ) ), "1 2" );
	CHECK( bMore );
	CHECK_EQ( seqs( b.Get( "", 2, 0, 120, &bMore ) ), "3 4" );
	CHECK_EQ( seqs( b.Get( "odd", 0, 0, 1, &bMore ) ), "2" );
	CHECK( bMore );
}

TEST( logbuffer_delivery )
{
	LogBuffer b( 65536 );
	bool bReplay;
	LogRecord r1 = rec( "a", "1" ), r2 = rec( "b", "2" );
	b.Add( r1 );
	b.Add( r2 );
	/* not up: nothing to send, the records wait */
	CHECK( b.NextBatch( 6000, &bReplay ).empty() );
	b.ServerUp();
	std::vector<LogRecord> c = b.NextBatch( 6000, &bReplay );
	CHECK_EQ( seqs( c ), "1 2" );
	CHECK( !bReplay );
	b.Sent( 2 );
	CHECK( b.NextBatch( 6000, &bReplay ).empty() );
	b.Acked( 2 );
	CHECK_EQ( b.GetAcked(), 2LL );
	/* sent, not acknowledged, then it dies: the next time it's a replay */
	LogRecord r3 = rec( "a", "3" ), r4 = rec( "a", "4" );
	b.Add( r3 );
	b.Add( r4 );
	c = b.NextBatch( 6000, &bReplay );
	CHECK_EQ( seqs( c ), "3 4" );
	b.Sent( 4 );
	b.ServerDown();
	LogRecord r5 = rec( "c", "5" );
	b.Add( r5 );
	CHECK( b.NextBatch( 6000, &bReplay ).empty() );
	b.ServerUp();
	c = b.NextBatch( 6000, &bReplay );
	CHECK_EQ( seqs( c ), "3 4 5" );
	CHECK( bReplay );
	b.Sent( 5 );
	b.Acked( 5 );
	/* up again after a clean stop (everything acknowledged): no replay */
	b.ServerDown();
	LogRecord r6 = rec( "a", "6" );
	b.Add( r6 );
	b.ServerUp();
	c = b.NextBatch( 6000, &bReplay );
	CHECK_EQ( seqs( c ), "6" );
	CHECK( !bReplay );
	/* an ack for something never given is ignored */
	b.Acked( 99 );
	CHECK_EQ( b.GetAcked(), 5LL );
	/* Unacked(): what init writes itself at power off */
	CHECK_EQ( seqs( b.Unacked() ), "6" );
	b.Acked( 6 );
	CHECK( b.Unacked().empty() );
}

TEST( logbuffer_records_gone_before_sent )
{
	LogBuffer b( 200 );
	bool bReplay;
	for( int i = 0; i < 10; i++ )
	{
		LogRecord r = rec( "a", std::string( 50, 'x' ) );
		b.Add( r );
	}
	/* only the last two fit: those are sent, the rest counted as lost */
	b.ServerUp();
	std::vector<LogRecord> c = b.NextBatch( 6000, &bReplay );
	CHECK_EQ( seqs( c ), "9 10" );
	CHECK_EQ( b.GetLost(), 8LL );
}

/* A pretend syslogserver: writes what it gets to a "file" (lines), and
   after a restart skips what is already there as syslog_server.cpp does */
struct FakeSyslogServer
{
	FakeSyslogServer() : m_nFrom( 0 ), m_bCheck( true ), m_nAcked( 0 ) {}
	std::vector<std::string> m_cFile;
	std::vector<std::string> m_cTail;
	size_t m_nFrom;
	bool m_bCheck;
	int64 m_nAcked;
	void Start()
	{
		m_cTail = m_cFile;
		m_nFrom = 0;
		m_bCheck = true;
	}
	/* Writes the first nWrite of the batch (all if -1): fewer means it died
	   part way; returns the ack it would send (0: none, it died) */
	int64 Batch( const std::vector<LogRecord> &c, bool bReplay, int nWrite = -1 )
	{
		std::vector<std::string> cLines;
		for( size_t i = 0; i < c.size(); i++ )
		{
			std::string l = log_format_line( c[i] );
			cLines.push_back( l.substr( 0, l.size() - 1 ) );
		}
		size_t nSkip = 0;
		if( bReplay && m_bCheck )
		{
			nSkip = log_already_written( m_cTail, cLines, &m_nFrom );
			if( nSkip < cLines.size() )
				m_bCheck = false;
		}
		else
			m_bCheck = false;
		for( size_t i = nSkip; i < cLines.size(); i++ )
		{
			if( nWrite >= 0 && (int)i >= nWrite )
				return 0;
			m_cFile.push_back( cLines[i] );
		}
		return c.empty() ? 0 : c.back().m_nSeq;
	}
};

static void send_all( LogBuffer *b, FakeSyslogServer *s, int nDieAfter = -1 )
{
	for( int n = 0; n < 1000; n++ )
	{
		bool bReplay;
		std::vector<LogRecord> c = b->NextBatch( 300, &bReplay );
		if( c.empty() )
			return;
		b->Sent( c.back().m_nSeq );
		int64 nAck = s->Batch( c, bReplay, n == 0 ? nDieAfter : -1 );
		if( nAck == 0 )
		{
			b->ServerDown();		/* it died: no ack */
			return;
		}
		b->Acked( nAck );
	}
}

TEST( logbuffer_replay_no_gap_no_duplicate )
{
	setenv( "TZ", "UTC", 1 );
	tzset();
	/* Records with distinct texts; the check is that the file ends up with
	   every one of them exactly once, in order, through:
	   1. normal delivery; 2. a crash part way through a batch (some
	   written, none acknowledged); 3. records while it is down; 4. a crash
	   on a replay batch; 5. normal again */
	LogBuffer b( 65536 );
	FakeSyslogServer s;
	std::vector<std::string> cAll;
	int nNext = 0;
	bigtime_t t = 1794152513000000LL;
	const char *apzTags[] = { "mediaserver", "init", "dlogin" };
#define ADD( n ) for( int k = 0; k < ( n ); k++ ) { char z[32]; snprintf( z, sizeof( z ), "line %d", nNext ); \
		LogRecord r = rec( apzTags[nNext % 3], z, t += 1000 ); nNext++; b.Add( r ); \
		std::string l = log_format_line( r ); cAll.push_back( l.substr( 0, l.size() - 1 ) ); }

	ADD( 10 );
	s.Start();
	b.ServerUp();
	send_all( &b, &s );
	CHECK_EQ( s.m_cFile.size(), (size_t)10 );

	/* 2: a batch of several, it writes 2 of them and dies */
	ADD( 12 );
	send_all( &b, &s, 2 );
	CHECK( !b.IsServerUp() );
	CHECK_EQ( s.m_cFile.size(), (size_t)12 );
	/* 3: more while it's down */
	ADD( 5 );
	/* back: some of what it gets again is already in the file */
	s.Start();
	b.ServerUp();
	/* 4: it dies again, on the first replay batch, after one record */
	send_all( &b, &s, 1 );
	s.Start();
	b.ServerUp();
	send_all( &b, &s );
	/* 5 */
	ADD( 7 );
	send_all( &b, &s );

	CHECK_EQ( s.m_cFile.size(), cAll.size() );
	bool bSame = s.m_cFile.size() == cAll.size();
	for( size_t i = 0; bSame && i < cAll.size(); i++ )
		bSame = s.m_cFile[i] == cAll[i];
	CHECK( bSame );
	if( !bSame )
		for( size_t i = 0; i < s.m_cFile.size(); i++ )
			printf( "    file %d: %s\n", (int)i, s.m_cFile[i].c_str() );
	CHECK( b.Unacked().empty() );
	CHECK_EQ( b.GetLost(), 0LL );
}
