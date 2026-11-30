/*
 *  A tiny test harness (C++98, no dependencies) for the host unit tests.
 *
 *      TEST( name ) { CHECK( a == b ); CHECK_EQ( got, want ); }
 *
 *  A failed check prints file:line and what was expected, and the test
 *  goes on (so one run shows every failure).  main.cpp runs every TEST.
 */
#ifndef __F_INIT_TESTS_TEST_H__
#define __F_INIT_TESTS_TEST_H__

#include <stdio.h>
#include <string>
#include <sstream>

namespace test
{

typedef void ( *TestFunc )();

struct Registrar
{
	Registrar( const char *pzName, TestFunc pfFunc );
};

/* The failures so far in the running test */
extern int g_nFailures;

template <class A, class B>
void check_eq( const A &a, const B &b, const char *pzA, const char *pzB, const char *pzFile, int nLine )
{
	if( a == b )
		return;
	std::ostringstream cGot, cWant;
	cGot << a;
	cWant << b;
	printf( "  %s:%d: CHECK_EQ( %s, %s ): got \"%s\", want \"%s\"\n", pzFile, nLine, pzA, pzB,
			cGot.str().c_str(), cWant.str().c_str() );
	g_nFailures++;
}

/* A path for a scratch directory of this test run (created, empty) */
std::string scratch_dir( const char *pzName );
/* mkdir -p */
void make_dir( const std::string &cPath );
/* Writes a file */
void write_file( const std::string &cPath, const std::string &cText );
std::string read_file( const std::string &cPath );

}

#define TEST( name ) \
	static void test_##name(); \
	static test::Registrar s_cRegister_##name( #name, test_##name ); \
	static void test_##name()

#define CHECK( expr ) \
	do { if( !( expr ) ) { printf( "  %s:%d: CHECK( %s ) failed\n", __FILE__, __LINE__, #expr ); test::g_nFailures++; } } while( 0 )

#define CHECK_EQ( a, b ) test::check_eq( ( a ), ( b ), #a, #b, __FILE__, __LINE__ )

#endif
