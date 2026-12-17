#include "usersettings.h"

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <pwd.h>

#include <storage/file.h>
#include <util/settings.h>
#include <util/message.h>

/* dlogin's file, so the last user and the keymaps carry over */
static const char *SETTINGS_FILE = "/system/config/login";
static const char *USER_PICTURES = "/system/icons/users/";

std::vector<LoginUser_s> load_login_users()
{
	std::vector<LoginUser_s> cUsers;
	FILE *psFile = fopen( "/etc/passwd", "r" );
	if( psFile == NULL )
		return cUsers;

	struct passwd *psPwd;
	while( ( psPwd = fgetpwent( psFile ) ) != NULL )
	{
		/* System users (www, mail...) have uids 1 to 99 */
		if( psPwd->pw_uid != 0 && psPwd->pw_uid < 100 )
			continue;
		LoginUser_s sUser;
		sUser.cName = psPwd->pw_name;
		sUser.cFullName = psPwd->pw_gecos != NULL && psPwd->pw_gecos[0] != '\0' ? psPwd->pw_gecos : psPwd->pw_name;
		std::string cPicture = std::string( USER_PICTURES ) + psPwd->pw_name + ".png";
		if( access( cPicture.c_str(), R_OK ) == 0 )
			sUser.cPicture = cPicture;
		cUsers.push_back( sUser );
	}
	fclose( psFile );
	return cUsers;
}

LoginSettings::LoginSettings()
{
	m_pcFile = NULL;
	m_pcSettings = NULL;
	try
	{
		m_pcFile = new os::File( SETTINGS_FILE, O_RDWR | O_CREAT );
		m_pcSettings = new os::Settings( m_pcFile );
		m_pcSettings->Load();
	}
	catch( ... )
	{
		fprintf( stderr, "loginwindow: can't open %s\n", SETTINGS_FILE );
		/* os::Settings deletes its file */
		if( m_pcSettings != NULL )
			delete m_pcSettings;
		else
			delete m_pcFile;
		m_pcSettings = NULL;
		m_pcFile = NULL;
	}
}

LoginSettings::~LoginSettings()
{
	delete m_pcSettings;
}

std::string LoginSettings::GetLastUser() const
{
	if( m_pcSettings == NULL )
		return "";
	return m_pcSettings->GetString( "active_user", "" ).c_str();
}

std::string LoginSettings::GetKeymapFor( const std::string &cUser ) const
{
	if( m_pcSettings == NULL )
		return "";
	os::Message cKeymaps;
	std::string cKeymap;
	if( m_pcSettings->FindMessage( "keymaps", &cKeymaps ) != 0 || cKeymaps.FindString( cUser.c_str(), &cKeymap ) != 0 )
		return "";
	return cKeymap;
}

void LoginSettings::Remember( const std::string &cUser, const std::string &cKeymap )
{
	if( m_pcSettings == NULL )
		return;
	m_pcSettings->SetString( "active_user", cUser );
	if( !cKeymap.empty() )
	{
		os::Message cKeymaps;
		m_pcSettings->FindMessage( "keymaps", &cKeymaps );
		cKeymaps.RemoveName( cUser.c_str() );
		cKeymaps.AddString( cUser.c_str(), cKeymap );
		m_pcSettings->RemoveName( "keymaps" );
		m_pcSettings->AddMessage( "keymaps", &cKeymaps );
	}
	m_pcSettings->Save();
	m_pcFile->Flush();
}
