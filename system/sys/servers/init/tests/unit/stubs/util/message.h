/*
 *  Host stand-in for <util/message.h>: an os::Message with only what
 *  ServerCore (libserver/servercore.cpp) and ServiceInfo
 *  (libsyllable/util/serviceinfo.cpp) use: a code, named lists of strings,
 *  int32s and bools, and replies, which it keeps for the tests to look at
 *  (test_replies()).
 */
#ifndef __F_INIT_TESTS_STUB_UTIL_MESSAGE_H__
#define __F_INIT_TESTS_STUB_UTIL_MESSAGE_H__

#include <errno.h>
#include <string>
#include <vector>
#include <map>
#include <atheos/types.h>

namespace os
{

class Message
{
public:
	Message( int nCode = 0 ) : m_nCode( nCode ), m_bSourceWaiting( false ) {}

	int GetCode() const { return m_nCode; }
	void SetCode( int nCode ) { m_nCode = nCode; }

	status_t AddString( const char *pzName, const std::string &cValue ) { m_cStrings[pzName].push_back( cValue ); return 0; }
	status_t AddString( const char *pzName, const char *pzValue ) { return AddString( pzName, std::string( pzValue ) ); }
	status_t AddInt32( const char *pzName, int32 nValue ) { m_cInts[pzName].push_back( nValue ); return 0; }
	status_t AddBool( const char *pzName, bool bValue ) { m_cBools[pzName].push_back( bValue ); return 0; }

	status_t FindString( const char *pzName, std::string *pcValue, int nIndex = 0 ) const { return Find( m_cStrings, pzName, pcValue, nIndex ); }
	status_t FindInt32( const char *pzName, int32 *pnValue, int nIndex = 0 ) const { return Find( m_cInts, pzName, pnValue, nIndex ); }
	status_t FindBool( const char *pzName, bool *pbValue, int nIndex = 0 ) const { return Find( m_cBools, pzName, pbValue, nIndex ); }

	/* As if it was sent with a reply port (the real one says so when the
	   sender waits for a reply) */
	void SetSourceWaiting( bool bWaiting ) { m_bSourceWaiting = bWaiting; }
	bool IsSourceWaiting() const { return m_bSourceWaiting; }
	status_t SendReply( int nCode ) { Message cReply( nCode ); return SendReply( &cReply ); }
	status_t SendReply( Message *pcReply ) { test_replies().push_back( *pcReply ); return 0; }

	/* Every reply sent so far (clear it in a test) */
	static std::vector<Message> &test_replies()
	{
		static std::vector<Message> s_cReplies;
		return s_cReplies;
	}

private:
	template <class T>
	static status_t Find( const std::map<std::string, std::vector<T> > &cMap, const char *pzName, T *pValue, int nIndex )
	{
		typename std::map<std::string, std::vector<T> >::const_iterator i = cMap.find( pzName );
		if( i == cMap.end() || nIndex < 0 || nIndex >= (int)i->second.size() )
			return -ENOENT;
		*pValue = i->second[nIndex];
		return 0;
	}

	int m_nCode;
	bool m_bSourceWaiting;
	std::map<std::string, std::vector<std::string> > m_cStrings;
	std::map<std::string, std::vector<int32> > m_cInts;
	std::map<std::string, std::vector<bool> > m_cBools;
};

}

#endif
