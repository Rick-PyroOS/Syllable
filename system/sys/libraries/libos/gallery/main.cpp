#include "application.h"
#include "common.h"
#include <string.h>



int main( int argc, char *argv[] )
{
	// --tab TITLE: open on that tab
	for( int i = 1; i + 1 < argc; ++i )
	{
		if( strcmp( argv[i], "--tab" ) == 0 )
			g_cInitialTab = argv[i + 1];
	}

	App* pcApp = new App();
	pcApp->Run();
	return( 0 );
}
