/*
 *  The system log's shared logic (libserver/log.cpp) and syslogserver's
 *  files (syslog/logfiles.cpp): levels, the line format both ways, tags to
 *  file names, --since, sizes, rotation, the replay's duplicate check and
 *  which kernel log lines are init's.
 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#include <servers/libserver/log.h>
#include "../../../syslog/logfiles.h"
#include "test.h"

using namespace os;

/* The tests' times are UTC */
static void utc()
{
	setenv( "TZ", "UTC", 1 );
	tzset();
}

/* 2026-11-08 15:41:53.120 UTC */
static const bigtime_t T1 = 1794152513LL * 1000000 + 120000;
/* 2026-11-30 14:30:00.000 UTC */
static const bigtime_t NOW = 1796049000LL * 1000000;

static LogRecord record( const char *pzTag, int nPid, int nLevel, const char *pzText )
{
	LogRecord r;
	r.m_nTime = T1;
	r.m_cTag = pzTag;
	r.m_nPid = nPid;
	r.m_nLevel = nLevel;
	r.m_cText = pzText;
	return r;
}

static bool exists( const std::string &cPath )
{
	struct stat s;
	return stat( cPath.c_str(), &s ) == 0;
}

static long long size_of( const std::string &cPath )
{
	struct stat s;
	return stat( cPath.c_str(), &s ) == 0 ? (long long)s.st_size : -1;
}

TEST( log_levels )
{
	CHECK_EQ( std::string( log_level_name( SYSLOG_EMERG ) ), "emerg" );
	CHECK_EQ( std::string( log_level_name( SYSLOG_WARNING ) ), "warning" );
	CHECK_EQ( std::string( log_level_name( SYSLOG_DEBUG ) ), "debug" );
	CHECK_EQ( std::string( log_level_name( 8 ) ), "level?" );
	CHECK_EQ( log_parse_level( "err" ), SYSLOG_ERR );
	CHECK_EQ( log_parse_level( "ERROR" ), SYSLOG_ERR );
	CHECK_EQ( log_parse_level( "warn" ), SYSLOG_WARNING );
	CHECK_EQ( log_parse_level( "Warning" ), SYSLOG_WARNING );
	CHECK_EQ( log_parse_level( "critical" ), SYSLOG_CRIT );
	CHECK_EQ( log_parse_level( "panic" ), SYSLOG_EMERG );
	CHECK_EQ( log_parse_level( "notice" ), SYSLOG_NOTICE );
	CHECK_EQ( log_parse_level( "0" ), 0 );
	CHECK_EQ( log_parse_level( "7" ), 7 );
	CHECK_EQ( log_parse_level( "8" ), -1 );
	CHECK_EQ( log_parse_level( "" ), -1 );
	CHECK_EQ( log_parse_level( "loud" ), -1 );
}

TEST( log_pipe_line_level )
{
	int n;
	CHECK_EQ( log_line_level( "hello", SYSLOG_INFO, &n ), "hello" );
	CHECK_EQ( n, SYSLOG_INFO );
	CHECK_EQ( log_line_level( "<3>can't open x", SYSLOG_INFO, &n ), "can't open x" );
	CHECK_EQ( n, SYSLOG_ERR );
	CHECK_EQ( log_line_level( "<7>", SYSLOG_WARNING, &n ), "" );
	CHECK_EQ( n, SYSLOG_DEBUG );
	CHECK_EQ( log_line_level( "<8>not a level", SYSLOG_WARNING, &n ), "<8>not a level" );
	CHECK_EQ( n, SYSLOG_WARNING );
	CHECK_EQ( log_line_level( "<3", SYSLOG_WARNING, &n ), "<3" );
	CHECK_EQ( log_line_level( "dos line\r", SYSLOG_INFO, &n ), "dos line" );
}

TEST( log_format_line )
{
	utc();
	CHECK_EQ( log_format_time( T1 ), "2026-11-08 15:41:53.120" );
	LogRecord r = record( "mediaserver", 23, SYSLOG_WARNING, "no audio device found" );
	CHECK_EQ( log_format_line( r ), "2026-11-08 15:41:53.120 mediaserver[23] warning: no audio device found\n" );
	r.m_bUnconfirmed = true;
	CHECK_EQ( log_format_line( r ), "2026-11-08 15:41:53.120 mediaserver[23]? warning: no audio device found\n" );
	/* no pid; uid and fields after the text */
	LogRecord r2 = record( "unix/sshd", -1, SYSLOG_INFO, "accepted" );
	r2.m_nUid = 100;
	r2.m_cFields.push_back( std::make_pair( std::string( "user" ), std::string( "rick" ) ) );
	CHECK_EQ( log_format_line( r2 ), "2026-11-08 15:41:53.120 unix/sshd[-] info: accepted [uid=100 user=rick]\n" );
	LogRecord r3 = record( "a", 1, SYSLOG_INFO, "x" );
	r3.m_cFields.push_back( std::make_pair( std::string( "k" ), std::string( "v" ) ) );
	CHECK_EQ( log_format_line( r3 ), "2026-11-08 15:41:53.120 a[1] info: x [k=v]\n" );
	/* a text with lines: a line each, empty ones left out; control characters are spaces */
	LogRecord r4 = record( "t", 5, SYSLOG_ERR, "one\n\ntwo\tthree\x01\n" );
	CHECK_EQ( log_format_line( r4 ), "2026-11-08 15:41:53.120 t[5] err: one\n2026-11-08 15:41:53.120 t[5] err: two\tthree \n" );
	LogRecord r5 = record( "", 5, SYSLOG_INFO, "" );
	CHECK_EQ( log_format_line( r5 ), "2026-11-08 15:41:53.120 unknown[5] info: \n" );
	/* tags with spaces or brackets can't break the line */
	LogRecord r6 = record( "my tag[x]", 5, SYSLOG_INFO, "hi" );
	CHECK_EQ( log_format_line( r6 ), "2026-11-08 15:41:53.120 my_tag_x_[5] info: hi\n" );
	CHECK_EQ( log_clean_tag( std::string( 100, 'a' ) ).size(), (size_t)SYSLOG_MAX_TAG );
}

TEST( log_parse_line )
{
	utc();
	LogLine s;
	CHECK( log_parse_line( "2026-11-08 15:41:53.120 mediaserver[23] warning: no audio device found", &s ) );
	CHECK_EQ( s.m_cTime, "2026-11-08 15:41:53.120" );
	CHECK_EQ( s.m_cTag, "mediaserver" );
	CHECK_EQ( s.m_nPid, 23 );
	CHECK( !s.m_bUnconfirmed );
	CHECK_EQ( s.m_nLevel, SYSLOG_WARNING );
	CHECK_EQ( s.m_cText, "no audio device found" );
	CHECK( log_parse_line( "2026-11-08 15:41:53.120 inetd[77]? info: a: b: c\n", &s ) );
	CHECK( s.m_bUnconfirmed );
	CHECK_EQ( s.m_cText, "a: b: c" );
	CHECK( log_parse_line( "2026-11-08 15:41:53.120 unix/sshd[-] err: x", &s ) );
	CHECK_EQ( s.m_nPid, -1 );
	CHECK_EQ( s.m_cTag, "unix/sshd" );
	/* every line log_format_line() writes reads back */
	LogRecord r = record( "kernel", 0, SYSLOG_ERR, "0:appserver::appserver : Error: device x failed" );
	std::string cLine = log_format_line( r );
	CHECK( log_parse_line( cLine, &s ) );
	CHECK_EQ( s.m_cText, r.m_cText );
	CHECK_EQ( s.m_nLevel, SYSLOG_ERR );
	CHECK( !log_parse_line( "", &s ) );
	CHECK( !log_parse_line( "0:init::init(-1) : Start init host", &s ) );
	CHECK( !log_parse_line( "2026-11-08 15:41:53.120 nobrackets info: x", &s ) );
	CHECK( !log_parse_line( "2026-11-08 15:41:53.120 t[1] loud: x", &s ) );
	CHECK( !log_parse_line( "2026-11-08 15:41:53.120 t[1]info: x", &s ) );
}

TEST( log_tag_path )
{
	CHECK_EQ( log_tag_path( "kernel" ), "kernel.log" );
	CHECK_EQ( log_tag_path( "mediaserver" ), "services/mediaserver.log" );
	CHECK_EQ( log_tag_path( "init" ), "services/init.log" );
	CHECK_EQ( log_tag_path( "unix/sshd" ), "services/unix/sshd.log" );
	CHECK_EQ( log_tag_path( "session/dock" ), "services/session/dock.log" );
	/* nothing escapes services/ */
	CHECK_EQ( log_tag_path( "../../etc/passwd" ), "services/_/_/etc/passwd.log" );
	CHECK_EQ( log_tag_path( "/abs" ), "services/abs.log" );
	CHECK_EQ( log_tag_path( "a//b/" ), "services/a/b.log" );
	CHECK_EQ( log_tag_path( "..." ), "services/_.log" );
	CHECK_EQ( log_tag_path( "" ), "services/_.log" );
	CHECK_EQ( log_tag_path( "my daemon:1" ), "services/my_daemon_1.log" );
	CHECK_EQ( log_tag_path( "user@host" ), "services/user@host.log" );
	CHECK_EQ( log_tag_path( "a/b/c/d/e/f" ), "services/a/b/c/d_e_f.log" );
	CHECK_EQ( log_tag_path( std::string( 100, 'x' ) ), "services/" + std::string( 64, 'x' ) + ".log" );
}

TEST( log_parse_size )
{
	CHECK_EQ( log_parse_size( "1048576" ), 1048576LL );
	CHECK_EQ( log_parse_size( "64K" ), 65536LL );
	CHECK_EQ( log_parse_size( "64k" ), 65536LL );
	CHECK_EQ( log_parse_size( "1M" ), 1048576LL );
	CHECK_EQ( log_parse_size( "1MB" ), 1048576LL );
	CHECK_EQ( log_parse_size( "2G" ), 2147483648LL );
	CHECK_EQ( log_parse_size( "4 K" ), 4096LL );
	CHECK_EQ( log_parse_size( "" ), -1LL );
	CHECK_EQ( log_parse_size( "big" ), -1LL );
	CHECK_EQ( log_parse_size( "10X" ), -1LL );
	CHECK_EQ( log_parse_size( "-5" ), -1LL );
}

TEST( log_parse_since )
{
	utc();
	std::string c;
	CHECK( log_parse_since( "10m", NOW, &c ) );
	CHECK_EQ( c, "2026-11-30 14:20:00.000" );
	CHECK( log_parse_since( "1h", NOW, &c ) );
	CHECK_EQ( c, "2026-11-30 13:30:00.000" );
	CHECK( log_parse_since( "2d", NOW, &c ) );
	CHECK_EQ( c, "2026-11-28 14:30:00.000" );
	CHECK( log_parse_since( "30s", NOW, &c ) );
	CHECK_EQ( c, "2026-11-30 14:29:30.000" );
	CHECK( log_parse_since( "90m", NOW, &c ) );
	CHECK_EQ( c, "2026-11-30 13:00:00.000" );
	CHECK( log_parse_since( "09:15", NOW, &c ) );
	CHECK_EQ( c, "2026-11-30 09:15:00.000" );
	CHECK( log_parse_since( "09:15:07", NOW, &c ) );
	CHECK_EQ( c, "2026-11-30 09:15:07.000" );
	CHECK( log_parse_since( "2026-11-08", NOW, &c ) );
	CHECK_EQ( c, "2026-11-08 00:00:00.000" );
	CHECK( log_parse_since( "2026-11-08 15:41", NOW, &c ) );
	CHECK_EQ( c, "2026-11-08 15:41:00.000" );
	CHECK( log_parse_since( "2026-11-08T15:41:53", NOW, &c ) );
	CHECK_EQ( c, "2026-11-08 15:41:53.000" );
	CHECK( !log_parse_since( "", NOW, &c ) );
	CHECK( !log_parse_since( "10", NOW, &c ) );
	CHECK( !log_parse_since( "10x", NOW, &c ) );
	CHECK( !log_parse_since( "m", NOW, &c ) );
	CHECK( !log_parse_since( "yesterday", NOW, &c ) );
	CHECK( !log_parse_since( "9:15", NOW, &c ) );
	CHECK( !log_parse_since( "2026-11-08 15", NOW, &c ) );
	/* lines compare as strings: a line at 14:25 is after "10m", one at 14:19 isn't */
	CHECK( log_parse_since( "10m", NOW, &c ) );
	CHECK( std::string( "2026-11-30 14:25:00.001" ) >= c );
	CHECK( std::string( "2026-11-30 14:19:59.999" ) < c );
}

TEST( log_tag_matches )
{
	CHECK( log_tag_matches( "mediaserver", "mediaserver" ) );
	CHECK( !log_tag_matches( "mediaserver2", "mediaserver" ) );
	CHECK( log_tag_matches( "unix/sshd", "unix/" ) );
	CHECK( log_tag_matches( "unix/sshd", "unix/*" ) );
	CHECK( !log_tag_matches( "unix", "unix/" ) );
	CHECK( !log_tag_matches( "unixy/sshd", "unix/" ) );
	CHECK( !log_tag_matches( "unix/sshd", "unix" ) );
}

TEST( log_rotation_plan )
{
	std::vector<std::pair<std::string, std::string> > p = log_rotation_plan( "/v/system.log", 3 );
	CHECK_EQ( p.size(), (size_t)4 );
	CHECK_EQ( p[0].first, "/v/system.log.3" );
	CHECK_EQ( p[0].second, "" );
	CHECK_EQ( p[1].first, "/v/system.log.2" );
	CHECK_EQ( p[1].second, "/v/system.log.3" );
	CHECK_EQ( p[2].first, "/v/system.log.1" );
	CHECK_EQ( p[2].second, "/v/system.log.2" );
	CHECK_EQ( p[3].first, "/v/system.log" );
	CHECK_EQ( p[3].second, "/v/system.log.1" );
	p = log_rotation_plan( "/v/x", 0 );
	CHECK_EQ( p.size(), (size_t)1 );
	CHECK_EQ( p[0].second, "" );
}

TEST( log_rotate_files )
{
	std::string d = test::scratch_dir( "rotate" );
	std::string f = d + "/a.log";
	/* only a.log and a.log.1: a.log.2 appears, nothing else */
	test::write_file( f, "new\n" );
	test::write_file( f + ".1", "old\n" );
	CHECK_EQ( log_rotate( f, 5 ), 0 );
	CHECK( !exists( f ) );
	CHECK_EQ( test::read_file( f + ".1" ), "new\n" );
	CHECK_EQ( test::read_file( f + ".2" ), "old\n" );
	CHECK( !exists( f + ".3" ) );
	/* keep 2: the oldest goes */
	test::write_file( f, "newest\n" );
	CHECK_EQ( log_rotate( f, 2 ), 0 );
	CHECK_EQ( test::read_file( f + ".1" ), "newest\n" );
	CHECK_EQ( test::read_file( f + ".2" ), "new\n" );
	CHECK( !exists( f + ".3" ) );
	/* keep 0: just gone */
	test::write_file( f, "x\n" );
	CHECK_EQ( log_rotate( f, 0 ), 0 );
	CHECK( !exists( f ) );
}

TEST( log_files_write_and_rotate )
{
	utc();
	std::string d = test::scratch_dir( "logfiles" );
	LogFiles cFiles( d );
	cFiles.SetLimits( 300, 2 );
	/* each line is 66 bytes: 4 fit in 300 */
	for( int i = 0; i < 20; i++ )
	{
		char zText[32];
		snprintf( zText, sizeof( zText ), "line %02d of the test", i );
		CHECK_EQ( cFiles.Write( record( "svc", 7, SYSLOG_INFO, zText ) ), 0 );
	}
	CHECK_EQ( cFiles.Write( record( "kernel", 0, SYSLOG_ERR, "0:x::x : Error: y" ) ), 0 );
	cFiles.CloseAll();
	CHECK( exists( d + "/system.log" ) );
	CHECK( exists( d + "/system.log.1" ) );
	CHECK( exists( d + "/system.log.2" ) );
	CHECK( !exists( d + "/system.log.3" ) );
	CHECK( exists( d + "/services/svc.log" ) );
	CHECK( exists( d + "/services/svc.log.2" ) );
	CHECK( !exists( d + "/services/svc.log.3" ) );
	CHECK( exists( d + "/kernel.log" ) );
	CHECK( !exists( d + "/services/kernel.log" ) );
	CHECK( size_of( d + "/system.log" ) <= 300 );
	CHECK( size_of( d + "/system.log.1" ) <= 300 );
	CHECK( size_of( d + "/services/svc.log.1" ) <= 300 );
	CHECK( cFiles.GetRotations() >= 6 );
	/* the newest lines are in the file itself, in order */
	std::vector<std::string> cTail = cFiles.Tail( "services/svc.log", 4096 );
	CHECK( !cTail.empty() );
	if( !cTail.empty() )
		CHECK_EQ( cTail.back(), "2026-11-08 15:41:53.120 svc[7] info: line 19 of the test" );
	std::vector<std::string> cK = cFiles.Tail( "kernel.log", 4096 );
	CHECK_EQ( cK.size(), (size_t)1 );
	/* a file whose last line was cut off (killed mid-write) gets its end
	   before the next record, and Tail() leaves a cut-off line out */
	test::write_file( d + "/services/cut.log", "2026-11-08 15:41:53.120 cut[1] info: whole\n2026-11-08 15:41" );
	CHECK_EQ( cFiles.Tail( "services/cut.log", 4096 ).size(), (size_t)1 );
	CHECK_EQ( cFiles.Append( "services/cut.log", "next\n" ), 0 );
	cFiles.CloseAll();
	CHECK_EQ( test::read_file( d + "/services/cut.log" ),
			  "2026-11-08 15:41:53.120 cut[1] info: whole\n2026-11-08 15:41\nnext\n" );
	/* a tag with folders */
	CHECK_EQ( cFiles.Write( record( "unix/sshd", 9, SYSLOG_INFO, "up" ) ), 0 );
	CHECK( exists( d + "/services/unix/sshd.log" ) );
}

TEST( log_already_written )
{
	std::vector<std::string> w, r;
	w.push_back( "k1" );
	w.push_back( "a" );
	w.push_back( "k2" );
	w.push_back( "b" );
	w.push_back( "own" );
	w.push_back( "c" );
	r.push_back( "a" );
	r.push_back( "b" );
	r.push_back( "c" );
	r.push_back( "d" );
	r.push_back( "e" );
	size_t nFrom = 0;
	/* a, b and c were written (with other lines between): d and e weren't */
	CHECK_EQ( log_already_written( w, r, &nFrom ), (size_t)3 );
	CHECK_EQ( nFrom, (size_t)6 );
	/* the next batch: nothing more is in the tail */
	std::vector<std::string> r2;
	r2.push_back( "d" );
	CHECK_EQ( log_already_written( w, r2, &nFrom ), (size_t)0 );
	/* nothing written */
	nFrom = 0;
	std::vector<std::string> r3;
	r3.push_back( "x" );
	r3.push_back( "a" );
	CHECK_EQ( log_already_written( w, r3, &nFrom ), (size_t)0 );
	CHECK_EQ( nFrom, (size_t)0 );
	/* a batch split in two: the second part goes on from the first */
	nFrom = 0;
	std::vector<std::string> p1, p2;
	p1.push_back( "a" );
	p2.push_back( "b" );
	p2.push_back( "c" );
	CHECK_EQ( log_already_written( w, p1, &nFrom ), (size_t)1 );
	CHECK_EQ( log_already_written( w, p2, &nFrom ), (size_t)2 );
	/* the same text twice: each matches once, in order */
	std::vector<std::string> w2, r4;
	w2.push_back( "same" );
	r4.push_back( "same" );
	r4.push_back( "same" );
	nFrom = 0;
	CHECK_EQ( log_already_written( w2, r4, &nFrom ), (size_t)1 );
}

TEST( log_strip_uptime )
{
	CHECK_EQ( log_strip_uptime( "2026-12-05 17:58:07.123 0:appserver::appserver : hi" ), "0:appserver::appserver : hi" );
	CHECK_EQ( log_strip_uptime( "1970-01-01 00:00:00.000 PYRO-INIT: appserver ready" ), "PYRO-INIT: appserver ready" );
	CHECK( log_is_init_echo( log_strip_uptime( "2026-12-05 17:58:07.123 init_server: started x (pid 3): /x" ) ) );
	/* not a stamp: left as it is */
	CHECK_EQ( log_strip_uptime( "[12]: y" ), "[12]: y" );
	CHECK_EQ( log_strip_uptime( "2026-12-05 17:58:07 x" ), "2026-12-05 17:58:07 x" );
	CHECK_EQ( log_strip_uptime( "2026-12-05 17:58:07.123x" ), "2026-12-05 17:58:07.123x" );
	CHECK_EQ( log_strip_uptime( "" ), "" );
}

TEST( log_init_echo )
{
	CHECK_EQ( log_init_echo( "mediaserver", 23, "hello" ), "mediaserver[23]: hello" );
	CHECK( log_is_init_echo( log_init_echo( "mediaserver", 23, "hello" ) ) );
	CHECK( log_is_init_echo( log_init_echo( "unix/sshd", 1, "" ) ) );
	CHECK( log_is_init_echo( "PYRO-INIT: appserver ready" ) );
	CHECK( log_is_init_echo( "init_server: started appserver (pid 32): /system/appserver" ) );
	/* the kernel's own */
	CHECK( !log_is_init_echo( "0:appserver::appserver : Appserver Alive 32" ) );
	CHECK( !log_is_init_echo( "0 : CPU: QEMU Virtual CPU version 2.5+" ) );
	CHECK( !log_is_init_echo( "Info:  http://www.scyld.com/network/rtl8139.html" ) );
	CHECK( !log_is_init_echo( "PYRO-M1: shell ok" ) );
	CHECK( !log_is_init_echo( "foo[x]: y" ) );
	CHECK( !log_is_init_echo( "[12]: y" ) );
	CHECK( !log_is_init_echo( "a b[12]: y" ) );
	CHECK( !log_is_init_echo( "foo[12] y" ) );
}

TEST( log_kernel_level )
{
	CHECK_EQ( log_kernel_level( "0:appserver::appserver : Error: device x failed" ), SYSLOG_ERR );
	CHECK_EQ( log_kernel_level( "0:appserver::appserver : Warning: DisplayDriver" ), SYSLOG_WARNING );
	CHECK_EQ( log_kernel_level( "0:init::init(-1) : Debug: tulip init" ), SYSLOG_DEBUG );
	CHECK_EQ( log_kernel_level( "0:init::init(-1) : Start init host" ), SYSLOG_INFO );
	CHECK_EQ( log_kernel_level( "12:dlogin::login_window : Invalid pagefault at 0x0" ), SYSLOG_CRIT );
	CHECK_EQ( log_kernel_level( "Error: early" ), SYSLOG_ERR );
	CHECK_EQ( log_kernel_level( "" ), SYSLOG_INFO );
}

TEST( log_text_level )
{
	/* dbprintf()'s lines (libserver/dbprintf.cpp): a line's own text */
	CHECK_EQ( log_text_level( "Error: no such mode" ), SYSLOG_ERR );
	CHECK_EQ( log_text_level( "Warning: slow" ), SYSLOG_WARNING );
	CHECK_EQ( log_text_level( "Debug: x" ), SYSLOG_DEBUG );
	CHECK_EQ( log_text_level( "Panic: y" ), SYSLOG_CRIT );
	CHECK_EQ( log_text_level( "PANIC: z" ), SYSLOG_CRIT );
	CHECK_EQ( log_text_level( "Load configuration" ), SYSLOG_INFO );
	CHECK_EQ( log_text_level( " Error: not at the start" ), SYSLOG_INFO );
	CHECK_EQ( log_text_level( "" ), SYSLOG_INFO );
	/* the kernel's lines still the same */
	CHECK_EQ( log_kernel_level( "0:appserver::appserver : Error: device x failed" ), SYSLOG_ERR );
	CHECK_EQ( log_kernel_level( "0:appserver::appserver : Load configuration" ), SYSLOG_INFO );
}
