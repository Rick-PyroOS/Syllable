/*
 *  loginwindow: the users the login screen offers, and what it remembers
 *  between logins: the last user and each user's keymap.  The file is
 *  dlogin's (/system/config/login, an os::Settings file with "active_user"
 *  and a "keymaps" message of user name -> keymap), so switching from dlogin
 *  keeps both.
 */
#ifndef __F_LOGINWINDOW_USERSETTINGS_H__
#define __F_LOGINWINDOW_USERSETTINGS_H__

#include <string>
#include <vector>

namespace os { class File; class Settings; }

/* A user who can log in here */
struct LoginUser_s
{
	std::string cName;			/* login name */
	std::string cFullName;		/* GECOS, or the login name */
	std::string cPicture;		/* /system/icons/users/NAME.png if there is one, else "" */
};

/* root and the real users (uid 0, or 100 and up), in /etc/passwd order */
std::vector<LoginUser_s> load_login_users();

class LoginSettings
{
public:
	LoginSettings();
	~LoginSettings();

	std::string GetLastUser() const;
	std::string GetKeymapFor( const std::string &cUser ) const;

	/* After a login loginserver accepted: remember the user and their keymap */
	void Remember( const std::string &cUser, const std::string &cKeymap );

private:
	os::File *m_pcFile;
	os::Settings *m_pcSettings;		/* NULL if the file can't be opened */
};

#endif
