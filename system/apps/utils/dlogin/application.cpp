#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <pwd.h>
#include <crypt.h>
#include "application.h"
#include "commonfuncs.h"
#include "messages.h"
#include <gui/requesters.h>
#include <atheos/msgport.h>
#include <util/messenger.h>
#include <servers/libserver/protocol.h>

#include "resources/dlogin.h"

using namespace os;


App::App( int nArgc, char* apzArgv[] ) :os::Application( "application/x-vnd.syllable-login_application" )
{
	SetCatalog("dlogin.catalog");

	mkdir("/system/icons/users",S_IRWXU | S_IRWXG | S_IRWXO);
//	SetPublic(true);
	
	m_pcSettings = new AppSettings();
	
	/* Under init, loginserver runs this window and does the autologin
	   itself (before it starts the window at all).  Only the old boot
	   (bootmode=legacy: start.sh starts dlogin) logs in here. */
	if( find_port( LOGIN_SERVER_PORT ) < 0 && m_pcSettings->IsAutoLoginEnabled() )
	{
		AutoLogin( m_pcSettings->GetAutoLoginUser() );
		/* If the login is successful, we will waitpid() on the user's desktop. */
		/* Once the desktop has quit, we will resume from here and create the login window as usual. */
		
		/* Should this be done in App::Started() instead? So that the Application is fully initialised */
	}

	IPoint cPoint = GetResolution();
	m_pcMainWindow = new MainWindow( Rect(0,0,cPoint.x,cPoint.y), m_pcSettings );
	m_pcMainWindow->Init();
	m_pcMainWindow->Show();
	m_pcMainWindow->MakeFocus();
}

AppSettings* App::GetSettings()
{
	return( m_pcSettings );
}

void App::HandleMessage(Message* pcMessage)
{
	switch (pcMessage->GetCode())
	{
		case M_LOGIN:
		{
			os::String cLogin;
			os::String cPassword;
			os::String cKeymap = "";
			pcMessage->FindString( "login", &cLogin );
			pcMessage->FindString( "password", &cPassword );
			pcMessage->FindString( "keymap", &cKeymap );
			Authorize( cLogin, cPassword, cKeymap );
			break;
		}
		default:
			Application::HandleMessage(pcMessage);
	}
}

/* The login window's half of logging in: loginserver checks the password
   and runs the session (LOGIN_AUTHENTICATE).  Once it has accepted, this
   window's work is done: it goes, and loginserver starts it again after the
   logout.  Without loginserver (the old boot) the window still does it all
   itself: LegacyAuthorize(). */
void App::Authorize( const String& zUserName, const String& zPassword, const String& zKeymap )
{
	port_id hLogin = find_port( LOGIN_SERVER_PORT );
	if( hLogin < 0 )
	{
		LegacyAuthorize( zUserName, zPassword, zKeymap );
		return;
	}

	Message cRequest( LOGIN_AUTHENTICATE ), cReply;
	cRequest.AddString( "user", std::string( zUserName.c_str() ) );
	cRequest.AddString( "password", std::string( zPassword.c_str() ) );
	int32 nError = -EIO;
	std::string cReason = "loginserver didn't answer";
	if( Messenger( hLogin ).SendMessage( &cRequest, &cReply ) >= 0 )
	{
		cReply.FindInt32( "error", &nError );
		cReply.FindString( "reason", &cReason );
	}

	if( nError == 0 )
	{
		/* Accepted: the session is starting.  Save the user & keymap
		   setting, then go (the appserver removes the window) */
		m_pcSettings->SetKeymapForUser( zUserName, zKeymap );
		m_pcSettings->SetActiveUser( zUserName );
		m_pcSettings->Save();
		m_pcMainWindow->Hide();
		fflush( stdout );
		_exit( 0 );
	}
	if( nError == -EACCES )
	{
		Alert* pcAlert = new Alert( MSG_ALERT_WRONGPASS_TITLE, MSG_ALERT_WRONGPASS_TEXT+"\n",Alert::ALERT_WARNING,0, MSG_ALERT_WRONGPASS_OK.c_str(), NULL );
		pcAlert->Go(new Invoker(new Message (M_BAD_PASS), m_pcMainWindow));
	}
	else if( nError == -ENOENT )
	{
		Alert* pcAlert = new Alert( MSG_ALERT_NOUSER_TITLE, MSG_ALERT_NOUSER_TEXT+"\n",Alert::ALERT_WARNING, 0, MSG_ALERT_NOUSER_OK.c_str(), NULL );
		pcAlert->Go(new Invoker());
	}
	else
	{
		Alert* pcAlert = new Alert( "Login", String( "Can't log in: " ) + cReason.c_str() + "\n", Alert::ALERT_WARNING, 0, "OK", NULL );
		pcAlert->Go(new Invoker());
	}
}

/* The old boot only (no loginserver): the password check and the session
   (BecomeUser()) in this process, as dlogin always did */
void App::LegacyAuthorize( const String& zUserName, const String& zPassword, const String& zKeymap )
{
	String zLoginName = zUserName;
    for (;;)	/* AWM: What is this loop for? */
    {

        if (zLoginName != "")
        {
            struct passwd* psPass;

            psPass = getpwnam( zLoginName.c_str() );


            if ( psPass != NULL )
            {
				/* Hash with the stored hash as the salt, so salted entries
				 * ($1$salt$...) match; "$1$" alone only matches unsalted ones */
				const char* pzSalt = strncmp( psPass->pw_passwd, "$1$", 3 ) == 0 ? psPass->pw_passwd : "$1$";
				const char* pzPassWd = crypt(  zPassword.c_str(), pzSalt );

                if ( zLoginName != "" && pzPassWd == NULL )
                {
                    perror( "crypt()" );
                    zLoginName = "";
                    continue;
                }

                if (strcmp( pzPassWd, psPass->pw_passwd ) == 0 )
                {
                	/* Password is correct */
                	
                	/* Save the user & keymap setting */
                	m_pcSettings->SetKeymapForUser( zLoginName, zKeymap );
                	m_pcSettings->SetActiveUser( zLoginName );
                	m_pcSettings->Save();
                	
					/* Let's become this user */
					Unlock();
					m_pcMainWindow->Hide();
					m_pcMainWindow->Terminate();
					Lock();
					BecomeUser(psPass);
					IPoint cPoint = GetResolution();
					m_pcMainWindow = new MainWindow( Rect(0,0,cPoint.x,cPoint.y), m_pcSettings );
					m_pcMainWindow->Init();
					m_pcMainWindow->Show();
					m_pcMainWindow->MakeFocus();
					break;
                }
                else
                {
					/*passwords don't match... flag error*/
                    Alert* pcAlert = new Alert( MSG_ALERT_WRONGPASS_TITLE, MSG_ALERT_WRONGPASS_TEXT+"\n",Alert::ALERT_WARNING,0, MSG_ALERT_WRONGPASS_OK.c_str(), NULL );
                    pcAlert->Go(new Invoker(new Message (M_BAD_PASS), m_pcMainWindow));
                }
                break;
            }
            else
            {
				/*no such user available*/
                Alert* pcAlert = new Alert( MSG_ALERT_NOUSER_TITLE, MSG_ALERT_NOUSER_TEXT+"\n",Alert::ALERT_WARNING, 0, MSG_ALERT_NOUSER_OK.c_str(), NULL );
                pcAlert->Go(new Invoker());
            }
            break;
        }
        zLoginName = "";
    }
}


void App::AutoLogin( const String& zUserName )
{
	struct passwd* psPass;
	psPass = getpwnam( zUserName.c_str() );

	if( psPass != NULL ) {
		BecomeUser(psPass);
	}
}



