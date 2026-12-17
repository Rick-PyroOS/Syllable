/*
 *  loginserver: checking a user's password (see auth.h).  This is what
 *  dlogin's App::Authorize() did: MD5 crypt() with the stored hash as the
 *  salt, so salted entries ($1$salt$...) match, and "$1$" alone for the
 *  old unsalted ones.
 */
#include <string.h>
#include <errno.h>
#include <pwd.h>
#include <crypt.h>
#include "auth.h"

int login_find_user( const std::string &cUser, LoginUser *psUser )
{
	if( cUser.empty() )
		return -ENOENT;
	struct passwd *psPwd = getpwnam( cUser.c_str() );
	if( psPwd == NULL )
		return -ENOENT;
	psUser->m_cUser = psPwd->pw_name;
	psUser->m_nUid = psPwd->pw_uid;
	psUser->m_nGid = psPwd->pw_gid;
	psUser->m_cHome = psPwd->pw_dir != NULL ? psPwd->pw_dir : "/";
	psUser->m_cShell = psPwd->pw_shell != NULL ? psPwd->pw_shell : "/bin/sh";
	psUser->m_cGecos = psPwd->pw_gecos != NULL ? psPwd->pw_gecos : "";
	return 0;
}

int login_authenticate( const std::string &cUser, const std::string &cPassword, LoginUser *psUser,
						std::string *pcReason )
{
	struct passwd *psPwd = cUser.empty() ? NULL : getpwnam( cUser.c_str() );
	if( psPwd == NULL )
	{
		*pcReason = "no user called \"" + cUser + "\"";
		return -ENOENT;
	}
	/* (getpwnam()'s buffer is static: take the hash before anything else
	   reads the password file) */
	std::string cStored = psPwd->pw_passwd != NULL ? psPwd->pw_passwd : "";
	const char *pzSalt = strncmp( cStored.c_str(), "$1$", 3 ) == 0 ? cStored.c_str() : "$1$";
	const char *pzHash = crypt( cPassword.c_str(), pzSalt );
	if( pzHash == NULL )
	{
		*pcReason = std::string( "crypt() failed: " ) + strerror( errno );
		return -EIO;
	}
	if( cStored != pzHash )
	{
		*pcReason = "wrong password";
		return -EACCES;
	}
	return login_find_user( cUser, psUser );
}
