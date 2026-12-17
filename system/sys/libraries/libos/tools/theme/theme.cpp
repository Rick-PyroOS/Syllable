/*  theme - show or switch the colour theme
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  theme                  print the theme and mode
 *  theme light | dark     switch the mode, keeping the theme
 *  theme NAME [MODE]      switch to /system/config/themes/NAME.json
 *  theme --gradients      the theme's gradients, as applications get them
 *  theme --list           list the installed themes
 *  theme --compositing [on|off]
 *                         show or switch blended (antialiased) window edges
 *  theme --motion [full|reduced|off]
 *                         show or switch how much the interface animates
 */

#include <stdio.h>
#include <string.h>
#include <dirent.h>

#include <util/application.h>
#include <util/appserverconfig.h>
#include <gui/view.h>

static const char* const THEMES_DIR = "/system/config/themes";

static void list_themes()
{
	DIR* psDir = opendir( THEMES_DIR );
	if( psDir == NULL )
	{
		fprintf( stderr, "theme: no themes in %s\n", THEMES_DIR );
		return;
	}
	struct dirent* psEntry;
	while( ( psEntry = readdir( psDir ) ) != NULL )
	{
		const char* pzDot = strrchr( psEntry->d_name, '.' );
		if( pzDot != NULL && strcmp( pzDot, ".json" ) == 0 )
			printf( "%.*s\n", int( pzDot - psEntry->d_name ), psEntry->d_name );
	}
	closedir( psDir );
}

static bool is_mode( const char* pzArg )
{
	return strcmp( pzArg, "light" ) == 0 || strcmp( pzArg, "dark" ) == 0;
}

int main( int argc, char** argv )
{
	if( argc > 1 && ( strcmp( argv[1], "--help" ) == 0 || strcmp( argv[1], "-h" ) == 0 ) )
	{
		printf( "Usage: theme [light|dark]\n       theme NAME [light|dark]\n       theme --list\n       theme --gradients\n       theme --compositing [on|off]\n       theme --shadow-screen [on|off]\n       theme --compositor-metrics [on|off]\n       theme --show-repaints [on|off]\n       theme --cursor-overlay [on|off]\n       theme --motion [full|reduced|off]\n" );
		return 0;
	}
	if( argc > 1 && strcmp( argv[1], "--list" ) == 0 )
	{
		list_themes();
		return 0;
	}

	os::Application* pcApp = new os::Application( "application/x-vnd.pyro-theme" );
	int nResult = 0;
	try
	{
		os::AppserverConfig cConfig;
		os::String cName = cConfig.GetTheme();
		os::String cMode = cConfig.GetThemeMode();

		if( argc > 1 && strcmp( argv[1], "--compositing" ) == 0 )
		{
			// Blended window edges, or edges cut a whole pixel at a time
			if( argc == 2 )
				printf( "compositing %s\n", cConfig.GetCompositing() ? "on" : "off" );
			else if( strcmp( argv[2], "on" ) != 0 && strcmp( argv[2], "off" ) != 0 )
			{
				fprintf( stderr, "theme: compositing is on or off, not %s\n", argv[2] );
				nResult = 1;
			}
			else
			{
				cConfig.SetCompositing( strcmp( argv[2], "on" ) == 0 );
				if( cConfig.Commit() != 0 )
				{
					fprintf( stderr, "theme: could not send the setting to the appserver\n" );
					nResult = 1;
				}
			}
		}
		else if( argc > 1 && ( strcmp( argv[1], "--shadow-screen" ) == 0 || strcmp( argv[1], "--compositor-metrics" ) == 0
							|| strcmp( argv[1], "--show-repaints" ) == 0 || strcmp( argv[1], "--cursor-overlay" ) == 0 ) )
		{
			// The compositor's switches (os::AppserverConfig)
			const char* pzName = argv[1] + 2;
			bool bValue;
			if( strcmp( pzName, "shadow-screen" ) == 0 )
				bValue = cConfig.GetShadowScreen();
			else if( strcmp( pzName, "compositor-metrics" ) == 0 )
				bValue = cConfig.GetCompositorMetrics();
			else if( strcmp( pzName, "cursor-overlay" ) == 0 )
				bValue = cConfig.GetCursorOverlay();
			else
				bValue = cConfig.GetShowRepaints();
			if( argc == 2 )
				printf( "%s %s\n", pzName, bValue ? "on" : "off" );
			else if( strcmp( argv[2], "on" ) != 0 && strcmp( argv[2], "off" ) != 0 )
			{
				fprintf( stderr, "theme: %s is on or off, not %s\n", pzName, argv[2] );
				nResult = 1;
			}
			else
			{
				bValue = strcmp( argv[2], "on" ) == 0;
				if( strcmp( pzName, "shadow-screen" ) == 0 )
					cConfig.SetShadowScreen( bValue );
				else if( strcmp( pzName, "compositor-metrics" ) == 0 )
					cConfig.SetCompositorMetrics( bValue );
				else if( strcmp( pzName, "cursor-overlay" ) == 0 )
					cConfig.SetCursorOverlay( bValue );
				else
					cConfig.SetShowRepaints( bValue );
				if( cConfig.Commit() != 0 )
				{
					fprintf( stderr, "theme: could not send the setting to the appserver\n" );
					nResult = 1;
				}
			}
		}
		else if( argc > 1 && strcmp( argv[1], "--motion" ) == 0 )
		{
			// os::animate's motion level (os::motion: full, reduced, off)
			static const char* const apzLevels[] = { "full", "reduced", "off" };
			if( argc == 2 )
			{
				const int nLevel = cConfig.GetMotion();
				printf( "motion %s\n", nLevel >= 0 && nLevel <= 2 ? apzLevels[nLevel] : "full" );
			}
			else
			{
				int nLevel = -1;
				for( int i = 0; i < 3; ++i )
					if( strcmp( argv[2], apzLevels[i] ) == 0 )
						nLevel = i;
				if( nLevel < 0 )
				{
					fprintf( stderr, "theme: motion is full, reduced or off, not %s\n", argv[2] );
					nResult = 1;
				}
				else
				{
					cConfig.SetMotion( nLevel );
					if( cConfig.Commit() != 0 )
					{
						fprintf( stderr, "theme: could not send the setting to the appserver\n" );
						nResult = 1;
					}
				}
			}
		}
		else if( argc > 1 && strcmp( argv[1], "--gradients" ) == 0 )
		{
			// What applications get (os::get_default_gradient()), as the
			// appserver sent it to this one
			static const char* const apzNames[] = { "title_active", "title", "accent", "button_hover",
													"button_pressed", "close_hover", "close_pressed" };
			for( unsigned i = 0; i < sizeof( apzNames ) / sizeof( apzNames[0] ); ++i )
			{
				os::Color32_s sFrom, sTo;
				if( os::get_default_gradient( apzNames[i], &sFrom, &sTo ) )
					printf( "%-15s #%02x%02x%02x -> #%02x%02x%02x\n", apzNames[i], sFrom.red, sFrom.green, sFrom.blue,
							sTo.red, sTo.green, sTo.blue );
				else
					printf( "%-15s (none)\n", apzNames[i] );
			}
		}
		else if( argc == 1 )
		{
			printf( "%s %s\n", cName == "" ? "(your own colours)" : cName.c_str(), cMode.c_str() );
		}
		else
		{
			if( is_mode( argv[1] ) )
				cMode = argv[1];
			else
			{
				cName = argv[1];
				if( argc > 2 )
				{
					if( !is_mode( argv[2] ) )
					{
						fprintf( stderr, "theme: the mode is light or dark, not %s\n", argv[2] );
						return 1;
					}
					cMode = argv[2];
				}
			}
			if( cName == "" )
				cName = "Pyro";
			cConfig.SetTheme( cName, cMode );
			if( cConfig.Commit() != 0 )
			{
				fprintf( stderr, "theme: could not send the theme to the appserver\n" );
				nResult = 1;
			}
			else
			{
				// The appserver ignores a theme it can't load: check
				os::AppserverConfig cCheck;
				if( cCheck.GetTheme() != cName || cCheck.GetThemeMode() != cMode )
				{
					fprintf( stderr, "theme: the appserver could not load %s/%s.json\n", THEMES_DIR, cName.c_str() );
					nResult = 1;
				}
			}
		}
	}
	catch( ... )
	{
		fprintf( stderr, "theme: could not reach the appserver\n" );
		nResult = 1;
	}
	// Never Run(): the process ends here, and the appserver drops the app
	(void) pcApp;
	return nResult;
}
