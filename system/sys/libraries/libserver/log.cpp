/*
 *  libserver: the system log's shared logic (see <servers/libserver/log.h>).
 *  Only libc here (time, file renames): init's unit tests build it on the
 *  host.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/stat.h>
#include <servers/libserver/log.h>

using namespace os;

static const char *g_apzLevels[] = { "emerg", "alert", "crit", "err", "warning", "notice", "info", "debug" };

const char *os::log_level_name( int nLevel )
{
	if( nLevel >= 0 && nLevel <= 7 )
		return g_apzLevels[nLevel];
	return "level?";
}

int os::log_parse_level( const std::string &cName )
{
	std::string c;
	for( size_t i = 0; i < cName.size(); i++ )
		c += (char)tolower( (unsigned char)cName[i] );
	for( int i = 0; i < 8; i++ )
		if( c == g_apzLevels[i] )
			return i;
	if( c == "panic" || c == "emergency" )
		return SYSLOG_EMERG;
	if( c == "critical" )
		return SYSLOG_CRIT;
	if( c == "error" )
		return SYSLOG_ERR;
	if( c == "warn" )
		return SYSLOG_WARNING;
	if( c.size() == 1 && c[0] >= '0' && c[0] <= '7' )
		return c[0] - '0';
	return -1;
}

std::string os::log_clean_tag( const std::string &cTag )
{
	std::string c;
	for( size_t i = 0; i < cTag.size() && c.size() < SYSLOG_MAX_TAG; i++ )
	{
		unsigned char n = cTag[i];
		c += ( n <= ' ' || n == '[' || n == ']' || n == 127 ) ? '_' : (char)n;
	}
	return c.empty() ? std::string( "unknown" ) : c;
}

std::string os::log_line_level( const std::string &cLine, int nDefault, int *pnLevel )
{
	std::string cText = cLine;
	if( !cText.empty() && cText[cText.size() - 1] == '\r' )
		cText.erase( cText.size() - 1 );
	*pnLevel = nDefault;
	if( cText.size() >= 3 && cText[0] == '<' && cText[1] >= '0' && cText[1] <= '7' && cText[2] == '>' )
	{
		*pnLevel = cText[1] - '0';
		cText.erase( 0, 3 );
	}
	return cText;
}

std::string os::log_format_time( bigtime_t nRealTime )
{
	time_t nSeconds = (time_t)( nRealTime / 1000000 );
	int nMs = (int)( ( nRealTime % 1000000 ) / 1000 );
	if( nMs < 0 )
		nMs = 0;
	struct tm sTm;
	localtime_r( &nSeconds, &sTm );
	char zTime[48];
	snprintf( zTime, sizeof( zTime ), "%04d-%02d-%02d %02d:%02d:%02d.%03d", sTm.tm_year + 1900, sTm.tm_mon + 1,
			  sTm.tm_mday, sTm.tm_hour, sTm.tm_min, sTm.tm_sec, nMs );
	return zTime;
}

std::string os::log_format_line( const LogRecord &cRecord )
{
	char zPid[32];
	if( cRecord.m_nPid >= 0 )
		snprintf( zPid, sizeof( zPid ), "[%d]", cRecord.m_nPid );
	else
		strcpy( zPid, "[-]" );
	std::string cHead = log_format_time( cRecord.m_nTime ) + " " + log_clean_tag( cRecord.m_cTag ) + zPid +
		( cRecord.m_bUnconfirmed ? "?" : "" ) + " " + log_level_name( cRecord.m_nLevel ) + ": ";

	std::string cTail;
	if( cRecord.m_nUid != 0 || !cRecord.m_cFields.empty() )
	{
		char zUid[32] = "";
		if( cRecord.m_nUid != 0 )
			snprintf( zUid, sizeof( zUid ), "uid=%d", cRecord.m_nUid );
		cTail = std::string( " [" ) + zUid;
		for( size_t i = 0; i < cRecord.m_cFields.size(); i++ )
		{
			if( cTail.size() > 2 )
				cTail += " ";
			cTail += cRecord.m_cFields[i].first + "=" + cRecord.m_cFields[i].second;
		}
		cTail += "]";
	}

	/* One line per line of the text (empty ones left out); other control
	   characters become spaces; the uid and fields go on the last */
	std::vector<std::string> cParts;
	std::string cPart;
	const std::string &cText = cRecord.m_cText;
	for( size_t i = 0; i <= cText.size(); i++ )
	{
		if( i == cText.size() || cText[i] == '\n' )
		{
			if( !cPart.empty() )
				cParts.push_back( cPart );
			cPart = "";
			continue;
		}
		unsigned char n = cText[i];
		cPart += ( n < ' ' && n != '\t' ) || n == 127 ? ' ' : (char)n;
	}
	if( cParts.empty() )
		cParts.push_back( "" );
	std::string cOut;
	for( size_t i = 0; i < cParts.size(); i++ )
		cOut += cHead + cParts[i] + ( i + 1 == cParts.size() ? cTail : "" ) + "\n";
	return cOut;
}

bool os::log_parse_line( const std::string &cLine, LogLine *psLine )
{
	/* "YYYY-MM-DD HH:MM:SS.mmm tag[pid][?] level: text" */
	if( cLine.size() < 24 || cLine[4] != '-' || cLine[7] != '-' || cLine[10] != ' ' || cLine[13] != ':' ||
		cLine[19] != '.' || cLine[23] != ' ' )
		return false;
	psLine->m_cTime = cLine.substr( 0, 23 );
	size_t nOpen = cLine.find( '[', 24 );
	size_t nSpace = cLine.find( ' ', 24 );
	if( nOpen == std::string::npos || nOpen == 24 || ( nSpace != std::string::npos && nSpace < nOpen ) )
		return false;
	size_t nClose = cLine.find( ']', nOpen );
	if( nClose == std::string::npos )
		return false;
	psLine->m_cTag = cLine.substr( 24, nOpen - 24 );
	std::string cPid = cLine.substr( nOpen + 1, nClose - nOpen - 1 );
	psLine->m_nPid = cPid == "-" ? -1 : atoi( cPid.c_str() );
	size_t nPos = nClose + 1;
	psLine->m_bUnconfirmed = nPos < cLine.size() && cLine[nPos] == '?';
	if( psLine->m_bUnconfirmed )
		nPos++;
	if( nPos >= cLine.size() || cLine[nPos] != ' ' )
		return false;
	size_t nColon = cLine.find( ": ", nPos + 1 );
	if( nColon == std::string::npos )
		return false;
	psLine->m_nLevel = log_parse_level( cLine.substr( nPos + 1, nColon - nPos - 1 ) );
	if( psLine->m_nLevel < 0 )
		return false;
	psLine->m_cText = cLine.substr( nColon + 2 );
	if( !psLine->m_cText.empty() && psLine->m_cText[psLine->m_cText.size() - 1] == '\n' )
		psLine->m_cText.erase( psLine->m_cText.size() - 1 );
	return true;
}

std::string os::log_tag_path( const std::string &cTag )
{
	if( cTag == "kernel" )
		return "kernel.log";
	std::string cPath = "services";
	std::string cPart;
	int nParts = 0;
	for( size_t i = 0; i <= cTag.size(); i++ )
	{
		if( i < cTag.size() && cTag[i] != '/' )
		{
			unsigned char n = cTag[i];
			if( cPart.size() < 64 )
				cPart += ( isalnum( n ) || n == '.' || n == '-' || n == '_' || n == '@' ) ? (char)n : '_';
			continue;
		}
		/* A part ends; one of dots only: "_".  Empty parts ("a//b", a
		   trailing "/") are skipped, but a tag of nothing at all is "_" */
		if( cPart.empty() && ( i < cTag.size() || nParts > 0 ) )
			continue;
		if( cPart.find_first_not_of( '.' ) == std::string::npos )
			cPart = "_";
		if( nParts >= 4 )			/* deep enough: the rest in the last name */
			cPath += "_" + cPart;
		else
			cPath += "/" + cPart;
		nParts++;
		cPart = "";
	}
	return cPath + ".log";
}

long long os::log_parse_size( const std::string &cSize )
{
	if( cSize.empty() )
		return -1;
	char *pzEnd = NULL;
	long long nValue = strtoll( cSize.c_str(), &pzEnd, 10 );
	if( pzEnd == cSize.c_str() || nValue < 0 )
		return -1;
	std::string cUnit;
	for( ; *pzEnd != '\0'; pzEnd++ )
		if( *pzEnd != ' ' )
			cUnit += (char)toupper( (unsigned char)*pzEnd );
	if( cUnit == "" || cUnit == "B" )
		return nValue;
	if( cUnit == "K" || cUnit == "KB" )
		return nValue * 1024;
	if( cUnit == "M" || cUnit == "MB" )
		return nValue * 1024 * 1024;
	if( cUnit == "G" || cUnit == "GB" )
		return nValue * 1024 * 1024 * 1024;
	return -1;
}

static bool all_digits( const std::string &c, size_t nFrom, size_t nLen )
{
	if( nFrom + nLen > c.size() )
		return false;
	for( size_t i = nFrom; i < nFrom + nLen; i++ )
		if( !isdigit( (unsigned char)c[i] ) )
			return false;
	return true;
}

/* "HH:MM" or "HH:MM:SS" -> "HH:MM:SS" */
static bool parse_clock( const std::string &c, std::string *pcOut )
{
	if( c.size() == 5 && all_digits( c, 0, 2 ) && c[2] == ':' && all_digits( c, 3, 2 ) )
	{
		*pcOut = c + ":00";
		return true;
	}
	if( c.size() == 8 && all_digits( c, 0, 2 ) && c[2] == ':' && all_digits( c, 3, 2 ) && c[5] == ':' &&
		all_digits( c, 6, 2 ) )
	{
		*pcOut = c;
		return true;
	}
	return false;
}

bool os::log_parse_since( const std::string &cSince, bigtime_t nNow, std::string *pcFrom )
{
	if( cSince.empty() )
		return false;
	/* 30s, 10m, 1h, 2d */
	char cUnit = cSince[cSince.size() - 1];
	if( cSince.size() >= 2 && all_digits( cSince, 0, cSince.size() - 1 ) &&
		( cUnit == 's' || cUnit == 'm' || cUnit == 'h' || cUnit == 'd' ) )
	{
		long long n = atoll( cSince.c_str() );
		long long nUnit = cUnit == 's' ? 1 : cUnit == 'm' ? 60 : cUnit == 'h' ? 3600 : 86400;
		*pcFrom = log_format_time( nNow - (bigtime_t)n * nUnit * 1000000 );
		return true;
	}
	std::string cClock;
	/* HH:MM[:SS] today */
	if( parse_clock( cSince, &cClock ) )
	{
		*pcFrom = log_format_time( nNow ).substr( 0, 10 ) + " " + cClock + ".000";
		return true;
	}
	/* YYYY-MM-DD [HH:MM[:SS]] */
	if( cSince.size() >= 10 && all_digits( cSince, 0, 4 ) && cSince[4] == '-' && all_digits( cSince, 5, 2 ) &&
		cSince[7] == '-' && all_digits( cSince, 8, 2 ) )
	{
		if( cSince.size() == 10 )
		{
			*pcFrom = cSince + " 00:00:00.000";
			return true;
		}
		if( ( cSince[10] == ' ' || cSince[10] == 'T' ) && parse_clock( cSince.substr( 11 ), &cClock ) )
		{
			*pcFrom = cSince.substr( 0, 10 ) + " " + cClock + ".000";
			return true;
		}
	}
	return false;
}

bool os::log_tag_matches( const std::string &cTag, const std::string &cPattern )
{
	if( cTag == cPattern )
		return true;
	std::string cPrefix = cPattern;
	if( cPrefix.size() >= 2 && cPrefix.compare( cPrefix.size() - 2, 2, "/*" ) == 0 )
		cPrefix.erase( cPrefix.size() - 1 );
	if( !cPrefix.empty() && cPrefix[cPrefix.size() - 1] == '/' )
		return cTag.compare( 0, cPrefix.size(), cPrefix ) == 0 && cTag.size() > cPrefix.size();
	return false;
}

std::vector<std::pair<std::string, std::string> > os::log_rotation_plan( const std::string &cPath, int nKeep )
{
	std::vector<std::pair<std::string, std::string> > cPlan;
	if( nKeep <= 0 )
	{
		cPlan.push_back( std::make_pair( cPath, std::string() ) );
		return cPlan;
	}
	char zFrom[16], zTo[16];
	snprintf( zTo, sizeof( zTo ), ".%d", nKeep );
	cPlan.push_back( std::make_pair( cPath + zTo, std::string() ) );
	for( int i = nKeep - 1; i >= 1; i-- )
	{
		snprintf( zFrom, sizeof( zFrom ), ".%d", i );
		snprintf( zTo, sizeof( zTo ), ".%d", i + 1 );
		cPlan.push_back( std::make_pair( cPath + zFrom, cPath + zTo ) );
	}
	cPlan.push_back( std::make_pair( cPath, cPath + ".1" ) );
	return cPlan;
}

int os::log_rotate( const std::string &cPath, int nKeep )
{
	std::vector<std::pair<std::string, std::string> > cPlan = log_rotation_plan( cPath, nKeep );
	for( size_t i = 0; i < cPlan.size(); i++ )
	{
		struct stat sStat;
		if( lstat( cPlan[i].first.c_str(), &sStat ) < 0 )
			continue;
		int nError = cPlan[i].second.empty() ? unlink( cPlan[i].first.c_str() )
			: rename( cPlan[i].first.c_str(), cPlan[i].second.c_str() );
		if( nError < 0 )
			return -errno;
	}
	return 0;
}

size_t os::log_already_written( const std::vector<std::string> &cWritten, const std::vector<std::string> &cReplay,
								size_t *pnFrom )
{
	size_t nFound = 0;
	size_t nPos = *pnFrom;
	for( size_t i = 0; i < cReplay.size(); i++ )
	{
		size_t j = nPos;
		while( j < cWritten.size() && cWritten[j] != cReplay[i] )
			j++;
		if( j >= cWritten.size() )
			break;
		nFound++;
		nPos = j + 1;
	}
	*pnFrom = nPos;
	return nFound;
}

std::string os::log_strip_uptime( const std::string &cLine )
{
	/* "YYYY-MM-DD HH:MM:SS.mmm " (kernel/debug.c's format_stamp()) */
	static const char zShape[] = "dddd-dd-dd dd:dd:dd.ddd ";
	const size_t nLen = sizeof( zShape ) - 1;
	if( cLine.size() < nLen )
		return cLine;
	for( size_t i = 0; i < nLen; i++ )
	{
		if( zShape[i] == 'd' ? !isdigit( (unsigned char)cLine[i] ) : cLine[i] != zShape[i] )
			return cLine;
	}
	return cLine.substr( nLen );
}

bool os::log_is_init_echo( const std::string &cLine )
{
	if( cLine.compare( 0, 11, "PYRO-INIT: " ) == 0 || cLine.compare( 0, 13, "init_server: " ) == 0 )
		return true;
	/* tag[pid]: text */
	size_t nOpen = cLine.find( '[' );
	if( nOpen == std::string::npos || nOpen == 0 || nOpen > SYSLOG_MAX_TAG )
		return false;
	for( size_t i = 0; i < nOpen; i++ )
		if( (unsigned char)cLine[i] <= ' ' || cLine[i] == ']' )
			return false;
	size_t i = nOpen + 1;
	if( i >= cLine.size() || !isdigit( (unsigned char)cLine[i] ) )
		return false;
	while( i < cLine.size() && isdigit( (unsigned char)cLine[i] ) )
		i++;
	return cLine.compare( i, 3, "]: " ) == 0 || cLine.compare( i, 2, "]:" ) == 0;
}

std::string os::log_init_echo( const std::string &cTag, int nPid, const std::string &cText )
{
	char zPid[32];
	snprintf( zPid, sizeof( zPid ), "[%d]: ", nPid < 0 ? 0 : nPid );
	return log_clean_tag( cTag ) + zPid + cText;
}

int os::log_kernel_level( const std::string &cLine )
{
	/* "0:appserver::appserver : Error: ..." : the text after the " : " */
	size_t nAt = cLine.find( " : " );
	if( cLine.find( "Invalid pagefault" ) != std::string::npos || cLine.find( "Killed by signal" ) != std::string::npos )
		return SYSLOG_CRIT;
	return log_text_level( cLine.c_str() + ( nAt == std::string::npos ? 0 : nAt + 3 ) );
}

int os::log_text_level( const char *pzText )
{
	if( strstr( pzText, "Invalid pagefault" ) != NULL || strstr( pzText, "Killed by signal" ) != NULL ||
		strncmp( pzText, "Panic", 5 ) == 0 || strncmp( pzText, "PANIC:", 6 ) == 0 )
		return SYSLOG_CRIT;
	if( strncmp( pzText, "Error:", 6 ) == 0 )
		return SYSLOG_ERR;
	if( strncmp( pzText, "Warning:", 8 ) == 0 )
		return SYSLOG_WARNING;
	if( strncmp( pzText, "Debug:", 6 ) == 0 )
		return SYSLOG_DEBUG;
	return SYSLOG_INFO;
}
