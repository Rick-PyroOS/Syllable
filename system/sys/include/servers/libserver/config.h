/** \file servers/libserver/config.h
 *  \brief os::ServerConfig: the "key = value" files.
 *  \ingroup libserver
 *
 *  libserver: ServerConfig reads and writes the plain "key = value" files
 *  that init's service files and the servers' own settings use.
 *
 *  \verbatim
    # a comment
    exec     = /system/mediaserver
    requires = appserver registrar
    \endverbatim
 *
 *  Keys are case sensitive, values run to the end of the line with the
 *  spaces around them removed.  A later line for the same key replaces the
 *  earlier one.  Lists are separated by spaces or commas.
 *
 *  \sa \ref service_files
 */
#ifndef __F_SERVERS_LIBSERVER_CONFIG_H__
#define __F_SERVERS_LIBSERVER_CONFIG_H__

#include <string>
#include <vector>
#include <map>

namespace os
{

/** A "key = value" file: service files, and each server's own config.
 *  \ingroup libserver
 *  \par Description:
 *	Keys are case sensitive; a later line for a key replaces an earlier
 *	one.  os::ServerCore keeps one for the server's config file
 *	(GetConfig()), and init reads each service file with one.
 *  \sa os::ServerCore::GetConfig(), \ref service_files
 */
class ServerConfig
{
public:
	ServerConfig();

	/** Reads the file, adding to (and overriding) what is already loaded.
	 *  \return 0, or -1 with the first error in GetError()/GetErrorLine(). */
	int Load( const std::string &cPath );
	/** Parses text, as Load() does with a file's contents */
	int Parse( const std::string &cText );
	/** Writes every key, one "key = value" line each.  \return 0 or -1. */
	int Save( const std::string &cPath ) const;

	/** True when the key has a line */
	bool Has( const std::string &cKey ) const;
	/** The value, or cDefault when there is no such key */
	std::string GetString( const std::string &cKey, const std::string &cDefault = "" ) const;
	/** The value as a number, or nDefault when there is none */
	int GetInt( const std::string &cKey, int nDefault = 0 ) const;
	/** true/yes/on/1 or false/no/off/0 (case ignored); bDefault for anything else */
	bool GetBool( const std::string &cKey, bool bDefault = false ) const;
	/** The value split on spaces and commas (SplitList()) */
	std::vector<std::string> GetList( const std::string &cKey ) const;

	/** Sets (or replaces) a key */
	void Set( const std::string &cKey, const std::string &cValue );
	/** Removes a key */
	void Remove( const std::string &cKey );
	/** Every key and value */
	const std::map<std::string, std::string> &GetAll() const { return m_cValues; }

	/** The first error of the last Load() or Parse() */
	const std::string &GetError() const { return m_cError; }
	/** The line it was on */
	int GetErrorLine() const { return m_nErrorLine; }

	/** Splits a string on spaces and commas */
	static std::vector<std::string> SplitList( const std::string &cValue );

private:
	std::map<std::string, std::string> m_cValues;
	std::string m_cError;
	int m_nErrorLine;
};

}

#endif /* __F_SERVERS_LIBSERVER_CONFIG_H__ */
