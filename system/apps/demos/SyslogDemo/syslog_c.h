/*
 *  SyslogDemo: the plain C half (syslog_c.c), callable from C++.
 */
#ifndef __F_SYSLOGDEMO_SYSLOG_C_H__
#define __F_SYSLOGDEMO_SYSLOG_C_H__

#ifdef __cplusplus
extern "C" {
#endif

/* The tag syslog() lines go out with: openlog()'s ident */
#define SYSLOGDEMO_C_TAG	"app/syslogdemo-c"

/* openlog() once, when the program starts; closelog() when it ends */
void syslogdemo_c_open( void );
void syslogdemo_c_close( void );

/* One line at nLevel (LOG_EMERG 0 ... LOG_DEBUG 7).  Returns 1 if
   syslogserver is there to take it, 0 if it isn't (the line then goes to
   stderr or nowhere, see syslog_c.c). */
int syslogdemo_c_send( int nLevel, const char *pzText );

/* --selftest: one syslog() line per level, a %m line, a line setlogmask()
   keeps out, each with pzToken in it.  Returns how many lines it sent. */
int syslogdemo_c_selftest( const char *pzToken );

#ifdef __cplusplus
}
#endif

#endif /* __F_SYSLOGDEMO_SYSLOG_C_H__ */
