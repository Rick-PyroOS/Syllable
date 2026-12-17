/*
 *  loginserver: checking a user's password (auth.cpp).  Moved from dlogin,
 *  which only shows the login window now.
 */
#ifndef __F_LOGINSERVER_AUTH_H__
#define __F_LOGINSERVER_AUTH_H__

#include <string>

/* Who logs in: from /etc/passwd */
struct LoginUser
{
	LoginUser() : m_nUid( -1 ), m_nGid( -1 ) {}
	std::string m_cUser;
	int m_nUid;
	int m_nGid;
	std::string m_cHome;
	std::string m_cShell;
	std::string m_cGecos;
};

/* Looks the user up (getpwnam()): 0, or -ENOENT */
int login_find_user( const std::string &cUser, LoginUser *psUser );

/* The user and the password: 0 (and *psUser filled in), -ENOENT (no such
   user), -EACCES (wrong password) or -EIO (crypt() failed), with *pcReason */
int login_authenticate( const std::string &cUser, const std::string &cPassword, LoginUser *psUser,
						std::string *pcReason );

#endif
