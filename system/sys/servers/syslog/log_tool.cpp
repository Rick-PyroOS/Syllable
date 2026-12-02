/*
 *  log: read the system log (/var/log/system.log, syslogserver's).
 *
 *      log [--tag TAG] [--level LEVEL] [--since WHEN] [-n N] [-f] [--all]
 *          [--file PATH]
 *
 *  --tag TAG      only that tag's lines ("unix/" or "unix/*": every tag under it)
 *  --level LEVEL  only LEVEL and worse (emerg alert crit err warning notice
 *                 info debug, or 0-7)
 *  --since WHEN   only lines from then on: 30s, 10m, 1h, 2d ago, HH:MM[:SS]
 *                 today, YYYY-MM-DD [HH:MM[:SS]]
 *  -n N           only the last N lines that match
 *  -f             then follow the file: print lines as they come
 *  --all          the rotated copies too (system.log.5 ... system.log.1 first)
 *  --file PATH    another log file (kernel.log, services/TAG.log: under
 *                 /var/log unless it starts with "/")
 *
 *  Anyone can read the log for now; once users are separate (design doc
 *  Section 2.18), a user will read only their own uid's lines and everyone's
 *  will need root.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string>
#include <vector>
#include <deque>
#include <atheos/time.h>
#include <servers/libserver/log.h>

using namespace os;

struct Filter
{
	Filter() : m_nLevel( -1 ) {}
	std::string m_cTag;
	int m_nLevel;
	std::string m_cFrom;
	bool Active() const { return !m_cTag.empty() || m_nLevel >= 0 || !m_cFrom.empty(); }
	bool Matches( const std::string &cLine ) const
	{
		if( !Active() )
			return true;
		LogLine sLine;
		if( !log_parse_line( cLine, &sLine ) )
			return false;
		if( !m_cTag.empty() && !log_tag_matches( sLine.m_cTag, m_cTag ) )
			return false;
		if( m_nLevel >= 0 && sLine.m_nLevel > m_nLevel )
			return false;
		if( !m_cFrom.empty() && sLine.m_cTime < m_cFrom )
			return false;
		return true;
	}
};

static void usage()
{
	fprintf( stderr, "usage: log [--tag TAG] [--level LEVEL] [--since WHEN] [-n N] [-f] [--all] [--file PATH]\n"
			 "  LEVEL: emerg alert crit err warning notice info debug (that level and worse)\n"
			 "  WHEN:  30s 10m 1h 2d (ago), HH:MM[:SS] (today), YYYY-MM-DD [HH:MM[:SS]]\n" );
}

/* Lines of a file from nFrom on (whole lines only: *pnEnd is after the last) */
static void read_lines( const std::string &cPath, off_t nFrom, std::vector<std::string> *pcLines, off_t *pnEnd )
{
	*pnEnd = nFrom;
	int hFd = open( cPath.c_str(), O_RDONLY );
	if( hFd < 0 )
		return;
	lseek( hFd, nFrom, SEEK_SET );
	std::string cText;
	char zBuffer[8192];
	ssize_t n;
	while( ( n = read( hFd, zBuffer, sizeof( zBuffer ) ) ) > 0 )
		cText.append( zBuffer, n );
	close( hFd );
	size_t nPos = 0, nEnd;
	while( ( nEnd = cText.find( '\n', nPos ) ) != std::string::npos )
	{
		pcLines->push_back( cText.substr( nPos, nEnd - nPos ) );
		nPos = nEnd + 1;
	}
	*pnEnd = nFrom + nPos;
}

int main( int argc, char **argv )
{
	Filter sFilter;
	int nLast = -1;
	bool bFollow = false, bAll = false;
	std::string cPath = std::string( SYSLOG_DIR ) + "/system.log";
	for( int i = 1; i < argc; i++ )
	{
		std::string a = argv[i];
		bool bValue = i + 1 < argc;
		if( a == "--tag" && bValue )
			sFilter.m_cTag = argv[++i];
		else if( a == "--level" && bValue )
		{
			sFilter.m_nLevel = log_parse_level( argv[++i] );
			if( sFilter.m_nLevel < 0 )
			{
				fprintf( stderr, "log: \"%s\" isn't a level\n", argv[i] );
				usage();
				return 2;
			}
		}
		else if( a == "--since" && bValue )
		{
			if( !log_parse_since( argv[++i], get_real_time(), &sFilter.m_cFrom ) )
			{
				fprintf( stderr, "log: --since \"%s\": not a time\n", argv[i] );
				usage();
				return 2;
			}
		}
		else if( a == "-n" && bValue )
			nLast = atoi( argv[++i] );
		else if( a == "-f" || a == "--follow" )
			bFollow = true;
		else if( a == "--all" )
			bAll = true;
		else if( a == "--file" && bValue )
		{
			cPath = argv[++i];
			if( cPath[0] != '/' )
				cPath = std::string( SYSLOG_DIR ) + "/" + cPath;
		}
		else
		{
			usage();
			return 2;
		}
	}

	std::vector<std::string> cFiles;
	if( bAll )
	{
		for( int n = 99; n >= 1; n-- )
		{
			char zSuffix[8];
			snprintf( zSuffix, sizeof( zSuffix ), ".%d", n );
			if( access( ( cPath + zSuffix ).c_str(), R_OK ) == 0 )
				cFiles.push_back( cPath + zSuffix );
		}
	}
	cFiles.push_back( cPath );
	if( access( cPath.c_str(), R_OK ) < 0 && !bFollow )
	{
		fprintf( stderr, "log: can't read %s: %s\n", cPath.c_str(), strerror( errno ) );
		return 1;
	}

	std::deque<std::string> cKept;
	off_t nEnd = 0;
	for( size_t f = 0; f < cFiles.size(); f++ )
	{
		std::vector<std::string> cLines;
		read_lines( cFiles[f], 0, &cLines, &nEnd );
		for( size_t i = 0; i < cLines.size(); i++ )
		{
			if( !sFilter.Matches( cLines[i] ) )
				continue;
			if( nLast >= 0 )
			{
				cKept.push_back( cLines[i] );
				if( (int)cKept.size() > nLast )
					cKept.pop_front();
			}
			else
				printf( "%s\n", cLines[i].c_str() );
		}
	}
	for( size_t i = 0; i < cKept.size(); i++ )
		printf( "%s\n", cKept[i].c_str() );
	fflush( stdout );
	if( !bFollow )
		return 0;

	/* -f: the file grows; when it is rotated it starts again from nothing */
	struct stat sLast;
	if( stat( cPath.c_str(), &sLast ) < 0 )
		memset( &sLast, 0, sizeof( sLast ) );
	for( ;; )
	{
		snooze( 250000 );
		struct stat sNow;
		if( stat( cPath.c_str(), &sNow ) < 0 )
			continue;
		if( sNow.st_ino != sLast.st_ino || sNow.st_size < nEnd )
			nEnd = 0;			/* rotated: the new file from its start */
		sLast = sNow;
		if( sNow.st_size == nEnd )
			continue;
		std::vector<std::string> cLines;
		read_lines( cPath, nEnd, &cLines, &nEnd );
		for( size_t i = 0; i < cLines.size(); i++ )
			if( sFilter.Matches( cLines[i] ) )
				printf( "%s\n", cLines[i].c_str() );
		fflush( stdout );
	}
	return 0;
}
