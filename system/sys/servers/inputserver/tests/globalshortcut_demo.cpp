/*
 * GlobalShortcutDemo: try out global shortcuts (os::GlobalShortcuts).
 *
 *   GlobalShortcutDemo                 register SUPER+T, print each time it fires
 *   GlobalShortcutDemo CHORD...        register these instead ("CTRL+ALT+F1" ...)
 *   GlobalShortcutDemo --list          print every registered shortcut and exit
 *   GlobalShortcutDemo --count N CHORD...
 *                                      exit after N presses, unregistering first
 *
 * Run two at once with the same chord to see the second one refused (EBUSY);
 * kill the first and the second can then take it.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include <util/application.h>
#include <util/message.h>
#include <servers/inputserver/globalshortcuts.h>

using namespace os;

enum { MSG_SHORTCUT = 1000 };

class DemoApp : public Application
{
public:
	DemoApp( const std::vector<String>& cChords, int nCount )
		: Application( "application/x-vnd.syllable-GlobalShortcutDemo" ), m_cChords( cChords ), m_nLeft( nCount ) {}

	bool Setup()
	{
		int nOk = 0;
		for( uint i = 0; i < m_cChords.size(); i++ ) {
			String cAs;
			status_t nError = GlobalShortcuts::Register( m_cChords[i], this, MSG_SHORTCUT,
														 String( "GlobalShortcutDemo: " ) + m_cChords[i], &cAs );
			printf( "Register %s: %s%s%s\n", m_cChords[i].c_str(), nError < 0 ? strerror( -nError ) : "ok",
					cAs != "" ? " as " : "", cAs.c_str() );
			if( nError >= 0 )
				nOk++;
		}
		PrintList();
		return nOk > 0;
	}

	void HandleMessage( Message* pcMsg )
	{
		if( pcMsg->GetCode() != MSG_SHORTCUT ) {
			Application::HandleMessage( pcMsg );
			return;
		}
		String cChord;
		int32 nQual = 0;
		pcMsg->FindString( INPUTSERVER_SHORTCUT, &cChord );
		pcMsg->FindInt32( "_qualifiers", &nQual );
		printf( "Fired: %s (qualifiers 0x%x)\n", cChord.c_str(), (unsigned)nQual );
		fflush( stdout );

		if( m_nLeft > 0 && --m_nLeft == 0 ) {
			for( uint i = 0; i < m_cChords.size(); i++ )
				printf( "Unregister %s: %s\n", m_cChords[i].c_str(),
						strerror( -GlobalShortcuts::Unregister( m_cChords[i], this ) ) );
			PrintList();
			PostMessage( M_QUIT );
		}
	}

	static void PrintList()
	{
		std::vector<GlobalShortcutInfo> cList;
		status_t nError = GlobalShortcuts::List( &cList );
		if( nError < 0 ) {
			printf( "List: %s\n", strerror( -nError ) );
			return;
		}
		printf( "%d global shortcut(s):\n", (int)cList.size() );
		for( uint i = 0; i < cList.size(); i++ )
			printf( "  %-20s process %d port %d code %d  %s\n", cList[i].cChord.c_str(), (int)cList[i].hOwner,
					(int)cList[i].hPort, (int)cList[i].nCode, cList[i].cLabel.c_str() );
		fflush( stdout );
	}

private:
	std::vector<String> m_cChords;
	int m_nLeft;
};

int main( int argc, char** argv )
{
	std::vector<String> cChords;
	int nCount = 0;

	for( int i = 1; i < argc; i++ ) {
		if( strcmp( argv[i], "--list" ) == 0 ) {
			DemoApp::PrintList();
			return 0;
		} else if( strcmp( argv[i], "--count" ) == 0 && i + 1 < argc )
			nCount = atoi( argv[++i] );
		else
			cChords.push_back( argv[i] );
	}
	if( cChords.empty() )
		cChords.push_back( "SUPER+T" );

	DemoApp* pcApp = new DemoApp( cChords, nCount );
	if( !pcApp->Setup() )
		return 1;
	printf( "Waiting for the shortcut(s)...\n" );
	fflush( stdout );
	pcApp->Run();
	return 0;
}
