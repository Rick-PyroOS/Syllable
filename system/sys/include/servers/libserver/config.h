/*
 *  libserver: ServerConfig reads and writes the plain "key = value" files
 *  that init's service files and the servers' own settings use.
 *
 *      # a comment
 *      exec     = /system/mediaserver
 *      requires = appserver registrar
 *
 *  Keys are case sensitive, values run to the end of the line with the
 *  spaces around them removed.  A later line for the same key replaces the
 *  earlier one.  Lists are separated by spaces or commas.
 */
#ifndef __F_SERVERS_LIBSERVER_CONFIG_H__
#define __F_SERVERS_LIBSERVER_CONFIG_H__

#include <string>
#include <vector>
#include <map>

namespace os
{

class ServerConfig
{
public:
	ServerConfig();

	/* Reads the file, adding to (and overriding) what is already loaded.
	   Returns 0, or -1 with the first error in GetError()/GetErrorLine(). */
	int Load( const std::string &cPath );
	/* Parses text, as Load() does with a file's contents */
	int Parse( const std::string &cText );
	int Save( const std::string &cPath ) const;

	bool Has( const std::string &cKey ) const;
	std::string GetString( const std::string &cKey, const std::string &cDefault = "" ) const;
	int GetInt( const std::string &cKey, int nDefault = 0 ) const;
	bool GetBool( const std::string &cKey, bool bDefault = false ) const;
	std::vector<std::string> GetList( const std::string &cKey ) const;

	void Set( const std::string &cKey, const std::string &cValue );
	void Remove( const std::string &cKey );
	const std::map<std::string, std::string> &GetAll() const { return m_cValues; }

	const std::string &GetError() const { return m_cError; }
	int GetErrorLine() const { return m_nErrorLine; }

	/* Splits a string on spaces and commas */
	static std::vector<std::string> SplitList( const std::string &cValue );

private:
	std::map<std::string, std::string> m_cValues;
	std::string m_cError;
	int m_nErrorLine;
};

}

#endif /* __F_SERVERS_LIBSERVER_CONFIG_H__ */
