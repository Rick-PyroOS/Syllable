/* Linked into the programs built for gprof (SYLLABLE_PROFILE in
 * cmake/Syllable.cmake).  glibc writes the profile when the program exits,
 * as GMON_OUT_PREFIX.<pid> when that is set, else gmon.out in whatever the
 * working directory is then.  Set it before main() so every profiled program
 * writes /tmp/gmon.<target>.<pid>, where sb profile report looks.  Set
 * unconditionally: a profiled program started by another one (Terminal by
 * the appserver) inherits the parent's prefix otherwise. */
#include <stdlib.h>

static void __attribute__(( constructor )) syllable_gmon_prefix( void )
{
	setenv( "GMON_OUT_PREFIX", "/tmp/gmon." SYLLABLE_PROFILE_NAME, 1 );
}
