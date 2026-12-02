/*
 *  Runs the unit tests (test.h): every TEST, or with an argument, the ones
 *  whose name contains it.  Prints one line per test and a summary; exits 1
 *  if any failed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <vector>
#include <fstream>
#include "test.h"

namespace test
{

int g_nFailures = 0;

struct Entry
{
	const char *m_pzName;
	TestFunc m_pfFunc;
};

static std::vector<Entry> &tests()
{
	static std::vector<Entry> s_cTests;
	return s_cTests;
}

Registrar::Registrar( const char *pzName, TestFunc pfFunc )
{
	Entry sEntry;
	sEntry.m_pzName = pzName;
	sEntry.m_pfFunc = pfFunc;
	tests().push_back( sEntry );
}

static std::string s_cScratch;

std::string scratch_dir( const char *pzName )
{
	std::string cDir = s_cScratch + "/" + pzName;
	std::string cCommand = "rm -rf '" + cDir + "' && mkdir -p '" + cDir + "'";
	if( system( cCommand.c_str() ) != 0 )
		printf( "  can't make %s\n", cDir.c_str() );
	return cDir;
}

void make_dir( const std::string &cPath )
{
	std::string cCommand = "mkdir -p '" + cPath + "'";
	if( system( cCommand.c_str() ) != 0 )
		printf( "  can't make %s\n", cPath.c_str() );
}

void write_file( const std::string &cPath, const std::string &cText )
{
	std::ofstream cFile( cPath.c_str() );
	cFile << cText;
}

std::string read_file( const std::string &cPath )
{
	std::ifstream cFile( cPath.c_str() );
	std::string cText, cLine;
	while( std::getline( cFile, cLine ) )
		cText += cLine + "\n";
	return cText;
}

}

int main( int argc, char **argv )
{
	const char *pzFilter = argc > 1 ? argv[1] : NULL;
	const char *pzTmp = getenv( "TMPDIR" );
	char zScratch[256];
	snprintf( zScratch, sizeof( zScratch ), "%s/init_unit_tests.%d", pzTmp != NULL && pzTmp[0] ? pzTmp : "/tmp", (int)getpid() );
	mkdir( zScratch, 0755 );
	test::s_cScratch = zScratch;

	int nPassed = 0, nFailed = 0;
	std::vector<test::Entry> &cTests = test::tests();
	for( size_t i = 0; i < cTests.size(); i++ )
	{
		if( pzFilter != NULL && strstr( cTests[i].m_pzName, pzFilter ) == NULL )
			continue;
		test::g_nFailures = 0;
		cTests[i].m_pfFunc();
		if( test::g_nFailures == 0 )
			nPassed++;
		else
			nFailed++;
		printf( "%s %s\n", test::g_nFailures == 0 ? "pass" : "FAIL", cTests[i].m_pzName );
	}
	std::string cCommand = std::string( "rm -rf '" ) + zScratch + "'";
	if( system( cCommand.c_str() ) != 0 )
		printf( "can't remove %s\n", zScratch );
	printf( "%d passed, %d failed\n", nPassed, nFailed );
	return nFailed == 0 ? 0 : 1;
}
