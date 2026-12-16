#include "settings.h"
#include <atheos/filesystem.h>
#include <storage/nodemonitor.h>
#include <util/handler.h>
#include <util/message.h>
#include <util/settings.h>
#include "messages.h"
#include "provider_thread.h"
#include "providers/helpers.h"

// Define and initialize the static pointer
SettingsHandler* SettingsHandler::s_mpcInstance = NULL;

class SettingsHandler::Private
{
public:
	bool m_bShowCalendarEvents{ false };
	bool m_bShowSuggestions{ false };
	bool m_bShowFavourites{ false };
	bool m_bShowCommands{ false };
	bool m_bShowFiles{ false };
	bool m_bShowApplications{ false };
	std::vector<os::String> m_cFavourites;
};


SettingsHandler::SettingsHandler() : os::Handler( "SettingsHandler" ), m_pcWatchMonitor( NULL ), m_pcFileMonitor( NULL )
{
	s_mpcInstance = this;
	m = new SettingsHandler::Private;
	_LoadSettings();
}

void SettingsHandler::_LoadSettings()
{
	//FIXME: This should be a service so that the assistant settings are per user
	MakeDirectories( "/tmp/assistant" );
	m_cSettings = new os::Settings( new os::File( "/tmp/assistant/settings", O_CREAT ) );
	m_cSettings->Load();

	m->m_bShowCalendarEvents = m_cSettings->GetBool( "showCalendarEvents", true );
	m->m_bShowSuggestions = m_cSettings->GetBool( "showSuggestions", true );
	m->m_bShowFavourites = m_cSettings->GetBool( "showFavourites", true );
	m->m_bShowCommands = m_cSettings->GetBool( "showCommands", true );
	m->m_bShowFiles = m_cSettings->GetBool( "showFiles", true );
	m->m_bShowApplications = m_cSettings->GetBool( "showApplications", true );

	os::String command;
	while( m_cSettings->FindString( "favourite", &command ) == 0 )
	{
		m->m_cFavourites.push_back( command );
	}
}

void SettingsHandler::_SaveSettings()
{
	m_cSettings->SetBool( "showCalendarEvents", m->m_bShowCalendarEvents );
	m_cSettings->SetBool( "showSuggestions", m->m_bShowSuggestions );
	m_cSettings->SetBool( "showFavourites", m->m_bShowFavourites );
	m_cSettings->SetBool( "showCommands", m->m_bShowCommands );
	m_cSettings->SetBool( "showFiles", m->m_bShowFiles );
	m_cSettings->SetBool( "showApplications", m->m_bShowApplications );

	for( auto command : m->m_cFavourites )
	{
		m_cSettings->AddString( "favourite", command );
	}
	m_cSettings->Save();
}


SettingsHandler::~SettingsHandler()
{
	delete m_pcFileMonitor;
	delete m_pcWatchMonitor;
	s_mpcInstance = NULL;

	_SaveSettings();
}

status_t SettingsHandler::Watch()
{
	os::String cPath = "/tmp/assistant";
	status_t nError = MakeDirectories( cPath );
	if( nError != EOK )
	{
		return nError;
	}
	m_pcWatchMonitor = new os::NodeMonitor( cPath, NWATCH_ALL, this );
	if( !m_pcWatchMonitor->IsValid() )
	{
		delete m_pcWatchMonitor;
		m_pcWatchMonitor = NULL;
		return EINVAL;
	}
	_WatchFile();
	return EOK;
}

/* The directory monitor sees the file being created or replaced, this one sees it being rewritten */
void SettingsHandler::_WatchFile()
{
	if( m_pcFileMonitor != NULL && m_pcFileMonitor->IsValid() )
	{
		return;
	}
	delete m_pcFileMonitor;
	m_pcFileMonitor = NULL;

	os::String cFile = SettingsDirectory() + "/Settings";
	struct stat sStat;
	if( stat( cFile.c_str(), &sStat ) == 0 )
	{
		m_pcFileMonitor = new os::NodeMonitor( cFile, NWATCH_STAT, this );
	}
}

void SettingsHandler::HandleMessage( os::Message* pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case os::M_NODE_MONITOR:
			//reload
			m_cSettings->Load();
			_WatchFile();
			if( ProviderThread::GetInstance() != NULL )
			{
				ProviderThread::GetInstance()->PostMessage( M_SETTINGS_CHANGED, ProviderThread::GetInstance() );
			}
			break;
		default:
			Handler::HandleMessage( pcMessage );
			break;
	}
}


void SettingsHandler::SetShowCalendarEvents( bool bShowCalendarEvents )
{
	m->m_bShowCalendarEvents = bShowCalendarEvents;
}

void SettingsHandler::SetShowSuggestions( bool bShowSuggestions )
{
	m->m_bShowSuggestions = bShowSuggestions;
}

void SettingsHandler::SetShowFavourites( bool bShowFavourites )
{
	m->m_bShowFavourites = bShowFavourites;
}

void SettingsHandler::SetShowCommands( bool bShowCommands )
{
	m->m_bShowCommands = bShowCommands;
}

void SettingsHandler::SetShowFiles( bool bShowFiles )
{
	m->m_bShowFiles = bShowFiles;
}

void SettingsHandler::AddFavourite( const os::String& favourite )
{
	m->m_cFavourites.push_back( favourite );
}



bool SettingsHandler::ShowCalendarEvents() const
{
	return m->m_bShowCalendarEvents;
}

bool SettingsHandler::ShowSuggestions() const
{
	return m->m_bShowSuggestions;
}

bool SettingsHandler::ShowFavourites() const
{
	return m->m_bShowFavourites;
}

bool SettingsHandler::ShowCommands() const
{
	return m->m_bShowCommands;
}

bool SettingsHandler::ShowFiles() const
{
	return m->m_bShowFiles;
}

const std::vector<os::String>& SettingsHandler::Favourites() const
{
	return m->m_cFavourites;
}

bool SettingsHandler::ShowApplications() const
{
	return m->m_bShowApplications;
}

void SettingsHandler::SetShowApplications( bool showApplications )
{
	m->m_bShowApplications = showApplications;
}
