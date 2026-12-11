/*  os::Directory's static helpers: Exists() and Create(), with and without
 *  parents, on a path that is already there, and on files in the way.
 */

#include <unistd.h>
#include "test_util.h"

#include <storage/directory.h>

#include <errno.h>

using namespace os;

namespace
{

class DirectoryHelpers : public FileTest
{
};

TEST_F( DirectoryHelpers, ExistsTellsDirectoriesFromTheRest )
{
	EXPECT_TRUE( Directory::Exists( m_cDir ) );
	EXPECT_TRUE( Directory::Exists( "/" ) );
	EXPECT_FALSE( Directory::Exists( Path( "missing" ) ) );
	EXPECT_FALSE( Directory::Exists( "" ) );

	Write( "file", "text" );
	EXPECT_FALSE( Directory::Exists( Path( "file" ) ) );

	ASSERT_EQ( 0, symlink( m_cDir.c_str(), Path( "link" ).c_str() ) );
	EXPECT_TRUE( Directory::Exists( Path( "link" ) ) );
}

TEST_F( DirectoryHelpers, CreateMakesOneDirectory )
{
	EXPECT_EQ( 0, Directory::Create( Path( "one" ), S_IRWXU, false ) );
	EXPECT_TRUE( Directory::Exists( Path( "one" ) ) );

	struct stat sStat;
	ASSERT_EQ( 0, stat( Path( "one" ).c_str(), &sStat ) );
	EXPECT_EQ( (mode_t)S_IRWXU, sStat.st_mode & 0777 );
}

TEST_F( DirectoryHelpers, CreateReturnsOneWhenItIsThere )
{
	ASSERT_EQ( 0, Directory::Create( Path( "here" ) ) );
	errno = 0;
	EXPECT_EQ( 1, Directory::Create( Path( "here" ) ) );
	EXPECT_EQ( 1, Directory::Create( Path( "here" ), S_IRWXU, false ) );
	EXPECT_EQ( 1, Directory::Create( Path( "here/" ) ) );
	EXPECT_EQ( 1, Directory::Create( "/" ) );
	EXPECT_EQ( 0, errno );
}

TEST_F( DirectoryHelpers, CreateMakesParents )
{
	EXPECT_EQ( 0, Directory::Create( Path( "a/b//c/" ) ) );
	EXPECT_EQ( 1, Directory::Create( Path( "a/b" ) ) );
	EXPECT_TRUE( Directory::Exists( Path( "a" ) ) );
	EXPECT_TRUE( Directory::Exists( Path( "a/b" ) ) );
	EXPECT_TRUE( Directory::Exists( Path( "a/b/c" ) ) );
}

TEST_F( DirectoryHelpers, CreateWithoutParentsNeedsTheParent )
{
	errno = 0;
	EXPECT_EQ( -1, Directory::Create( Path( "x/y" ), S_IRWXU, false ) );
	EXPECT_EQ( ENOENT, errno );
	EXPECT_FALSE( Directory::Exists( Path( "x" ) ) );
}

TEST_F( DirectoryHelpers, CreateReportsFilesInTheWay )
{
	Write( "file", "text" );

	errno = 0;
	EXPECT_EQ( -1, Directory::Create( Path( "file" ) ) );
	EXPECT_EQ( EEXIST, errno );

	errno = 0;
	EXPECT_EQ( -1, Directory::Create( Path( "file/sub" ) ) );
	EXPECT_EQ( ENOTDIR, errno );
}

TEST_F( DirectoryHelpers, CreateRejectsAnEmptyPath )
{
	errno = 0;
	EXPECT_EQ( -1, Directory::Create( "" ) );
	EXPECT_EQ( ENOENT, errno );
}

TEST_F( DirectoryHelpers, CreatedDirectoryCanBeOpened )
{
	ASSERT_EQ( 0, Directory::Create( Path( "Settings/Input" ) ) );
	Directory cDir( Path( "Settings/Input" ) );
	String cPath;
	ASSERT_EQ( 0, cDir.GetPath( &cPath ) );
	EXPECT_TRUE( Contains( cPath, "Settings/Input" ) );
}

} // namespace
