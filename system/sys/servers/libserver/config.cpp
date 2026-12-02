/*
 *  libserver: "key = value" files (see <servers/libserver/config.h>)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <servers/libserver/config.h>

using namespace os;

static std::string trim( const std::string &cText )
{
	std::string::size_type nStart = cText.find_first_not_of( " \t\r\n" );
	if( nStart == std::string::npos )
		return "";
	std::string::size_type nEnd = cText.find_last_not_of( " \t\r\n" );
	return cText.substr( nStart, nEnd - nStart + 1 );
}

ServerConfig::ServerConfig() : m_nErrorLine( 0 )
{
}

int ServerConfig::Load( const std::string &cPath )
{
	FILE *hFile = fopen( cPath.c_str(), "r" );
	if( hFile == NULL )
	{
		m_cError = "can't open " + cPath;
		m_nErrorLine = 0;
		return -1;
	}
	std::string cText;
	char zBuffer[1024];
	size_t nLen;
	while( ( nLen = fread( zBuffer, 1, sizeof( zBuffer ), hFile ) ) > 0 )
		cText.append( zBuffer, nLen );
	fclose( hFile );
	return Parse( cText );
}

int ServerConfig::Parse( const std::string &cText )
{
	int nLine = 0;
	std::string::size_type nPos = 0;
	m_cError = "";
	m_nErrorLine = 0;

	while( nPos <= cText.size() )
	{
		std::string::size_type nEnd = cText.find( '\n', nPos );
		if( nEnd == std::string::npos )
			nEnd = cText.size();
		std::string cLine = trim( cText.substr( nPos, nEnd - nPos ) );
		nPos = nEnd + 1;
		nLine++;

		if( cLine.empty() || cLine[0] == '#' )
			continue;
		std::string::size_type nEq = cLine.find( '=' );
		if( nEq == std::string::npos )
		{
			if( m_nErrorLine == 0 )
			{
				m_cError = "no '=' in \"" + cLine + "\"";
				m_nErrorLine = nLine;
			}
			continue;
		}
		std::string cKey = trim( cLine.substr( 0, nEq ) );
		std::string cValue = trim( cLine.substr( nEq + 1 ) );
		if( cKey.empty() )
		{
			if( m_nErrorLine == 0 )
			{
				m_cError = "empty key";
				m_nErrorLine = nLine;
			}
			continue;
		}
		m_cValues[cKey] = cValue;
	}
	return m_nErrorLine == 0 ? 0 : -1;
}

int ServerConfig::Save( const std::string &cPath ) const
{
	FILE *hFile = fopen( cPath.c_str(), "w" );
	if( hFile == NULL )
		return -1;
	for( std::map<std::string, std::string>::const_iterator i = m_cValues.begin(); i != m_cValues.end(); ++i )
		fprintf( hFile, "%s = %s\n", i->first.c_str(), i->second.c_str() );
	fclose( hFile );
	return 0;
}

bool ServerConfig::Has( const std::string &cKey ) const
{
	return m_cValues.find( cKey ) != m_cValues.end();
}

std::string ServerConfig::GetString( const std::string &cKey, const std::string &cDefault ) const
{
	std::map<std::string, std::string>::const_iterator i = m_cValues.find( cKey );
	return i == m_cValues.end() ? cDefault : i->second;
}

int ServerConfig::GetInt( const std::string &cKey, int nDefault ) const
{
	std::map<std::string, std::string>::const_iterator i = m_cValues.find( cKey );
	if( i == m_cValues.end() || i->second.empty() )
		return nDefault;
	char *pzEnd;
	long nValue = strtol( i->second.c_str(), &pzEnd, 0 );
	return *pzEnd == '\0' ? (int)nValue : nDefault;
}

bool ServerConfig::GetBool( const std::string &cKey, bool bDefault ) const
{
	std::map<std::string, std::string>::const_iterator i = m_cValues.find( cKey );
	if( i == m_cValues.end() )
		return bDefault;
	const char *p = i->second.c_str();
	if( !strcasecmp( p, "true" ) || !strcasecmp( p, "yes" ) || !strcasecmp( p, "on" ) || !strcmp( p, "1" ) )
		return true;
	if( !strcasecmp( p, "false" ) || !strcasecmp( p, "no" ) || !strcasecmp( p, "off" ) || !strcmp( p, "0" ) )
		return false;
	return bDefault;
}

std::vector<std::string> ServerConfig::GetList( const std::string &cKey ) const
{
	return SplitList( GetString( cKey ) );
}

void ServerConfig::Set( const std::string &cKey, const std::string &cValue )
{
	m_cValues[cKey] = cValue;
}

void ServerConfig::Remove( const std::string &cKey )
{
	m_cValues.erase( cKey );
}

std::vector<std::string> ServerConfig::SplitList( const std::string &cValue )
{
	std::vector<std::string> cList;
	std::string cItem;
	for( std::string::size_type i = 0; i <= cValue.size(); i++ )
	{
		char c = i < cValue.size() ? cValue[i] : ' ';
		if( c == ' ' || c == '\t' || c == ',' )
		{
			if( !cItem.empty() )
				cList.push_back( cItem );
			cItem = "";
		}
		else
			cItem += c;
	}
	return cList;
}
