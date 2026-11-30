/*
 *  syslogserver: the log files (see logfiles.h)
 */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include "logfiles.h"

using namespace os;

/* More open files than this: close them all but system.log (tags come and
   go; each opens again when it next writes) */
static const size_t MAX_OPEN = 32;

LogFiles::LogFiles( const std::string &cDir )
	: m_cDir( cDir ), m_nMaxSize( 1024 * 1024 ), m_nKeep( 5 ), m_nRotations( 0 )
{
}

LogFiles::~LogFiles()
{
	CloseAll();
}

void LogFiles::SetLimits( long long nMaxSize, int nKeep )
{
	m_nMaxSize = nMaxSize > 0 ? nMaxSize : 1024 * 1024;
	m_nKeep = nKeep >= 0 ? nKeep : 5;
}

/* mkdir -p of the folders above cPath */
static void make_parents( const std::string &cPath )
{
	for( size_t i = 1; i < cPath.size(); i++ )
		if( cPath[i] == '/' )
			mkdir( cPath.substr( 0, i ).c_str(), 0755 );
}

LogFiles::File *LogFiles::Open( const std::string &cRelPath )
{
	std::map<std::string, File>::iterator i = m_cOpen.find( cRelPath );
	if( i != m_cOpen.end() )
		return &i->second;
	if( m_cOpen.size() >= MAX_OPEN )
	{
		std::map<std::string, File>::iterator j = m_cOpen.begin();
		while( j != m_cOpen.end() )
		{
			if( j->first == "system.log" )
			{
				++j;
				continue;
			}
			close( j->second.m_hFd );
			m_cOpen.erase( j++ );
		}
	}
	std::string cPath = m_cDir + "/" + cRelPath;
	make_parents( cPath );
	int hFd = open( cPath.c_str(), O_RDWR | O_CREAT | O_APPEND, 0644 );
	if( hFd < 0 )
	{
		m_cError = "can't open " + cPath + ": " + strerror( errno );
		return NULL;
	}
	struct stat sStat;
	File sFile;
	sFile.m_hFd = hFd;
	sFile.m_nSize = fstat( hFd, &sStat ) == 0 ? (long long)sStat.st_size : 0;
	/* A last line cut off (killed while writing): end it, so the next
	   record starts a line of its own */
	char nLast = '\n';
	if( sFile.m_nSize > 0 && lseek( hFd, sFile.m_nSize - 1, SEEK_SET ) >= 0 &&
		read( hFd, &nLast, 1 ) == 1 && nLast != '\n' &&
		write( hFd, "\n", 1 ) == 1 )
		sFile.m_nSize++;
	m_cOpen[cRelPath] = sFile;
	return &m_cOpen[cRelPath];
}

void LogFiles::Close( const std::string &cRelPath )
{
	std::map<std::string, File>::iterator i = m_cOpen.find( cRelPath );
	if( i == m_cOpen.end() )
		return;
	close( i->second.m_hFd );
	m_cOpen.erase( i );
}

void LogFiles::CloseAll()
{
	for( std::map<std::string, File>::iterator i = m_cOpen.begin(); i != m_cOpen.end(); ++i )
		close( i->second.m_hFd );
	m_cOpen.clear();
}

int LogFiles::Append( const std::string &cRelPath, const std::string &cText )
{
	File *psFile = Open( cRelPath );
	if( psFile == NULL )
		return -EIO;
	/* Others may append too (echo >> /var/log/kernel): the file's real size */
	struct stat sStat;
	if( fstat( psFile->m_hFd, &sStat ) == 0 )
		psFile->m_nSize = sStat.st_size;
	if( psFile->m_nSize > 0 && psFile->m_nSize + (long long)cText.size() > m_nMaxSize )
	{
		Close( cRelPath );
		int nError = log_rotate( m_cDir + "/" + cRelPath, m_nKeep );
		if( nError < 0 )
			m_cError = "can't rotate " + m_cDir + "/" + cRelPath + ": " + strerror( -nError );
		else
			m_nRotations++;
		psFile = Open( cRelPath );
		if( psFile == NULL )
			return -EIO;
	}
	const char *p = cText.data();
	size_t nLeft = cText.size();
	while( nLeft > 0 )
	{
		ssize_t n = write( psFile->m_hFd, p, nLeft );
		if( n < 0 )
		{
			if( errno == EINTR )
				continue;
			int nError = errno;
			m_cError = "can't write " + m_cDir + "/" + cRelPath + ": " + strerror( nError );
			Close( cRelPath );
			return -nError;
		}
		p += n;
		nLeft -= n;
		psFile->m_nSize += n;
	}
	return 0;
}

int LogFiles::Write( const LogRecord &cRecord )
{
	std::string cLine = log_format_line( cRecord );
	int nError = Append( "system.log", cLine );
	int nError2 = Append( log_tag_path( cRecord.m_cTag ), cLine );
	return nError < 0 ? nError : nError2;
}

std::vector<std::string> LogFiles::Tail( const std::string &cRelPath, size_t nBytes ) const
{
	std::vector<std::string> cLines;
	std::string cPath = m_cDir + "/" + cRelPath;
	int hFd = open( cPath.c_str(), O_RDONLY );
	if( hFd < 0 )
		return cLines;
	struct stat sStat;
	off_t nStart = 0;
	if( fstat( hFd, &sStat ) == 0 && (size_t)sStat.st_size > nBytes )
		nStart = sStat.st_size - nBytes;
	lseek( hFd, nStart, SEEK_SET );
	std::string cText;
	char zBuffer[4096];
	ssize_t n;
	while( ( n = read( hFd, zBuffer, sizeof( zBuffer ) ) ) > 0 )
		cText.append( zBuffer, n );
	close( hFd );
	size_t nPos = 0;
	if( nStart > 0 )
	{
		nPos = cText.find( '\n' );
		nPos = nPos == std::string::npos ? cText.size() : nPos + 1;
	}
	while( nPos < cText.size() )
	{
		size_t nEnd = cText.find( '\n', nPos );
		if( nEnd == std::string::npos )
			break;			/* a line not finished (killed mid-write): not a whole record */
		cLines.push_back( cText.substr( nPos, nEnd - nPos ) );
		nPos = nEnd + 1;
	}
	return cLines;
}
