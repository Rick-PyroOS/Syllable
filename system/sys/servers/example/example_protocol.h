/** \file example_protocol.h
 *  \brief example_server's protocol (\ref example_server).
 *
 *  example_server's protocol: what its clients send to l:example_server.
 *  A real server puts this header where its clients can include it
 *  (`system/sys/include/servers/<name>/protocol.h`).
 *
 *  Every reply has "error" (int32, 0 or a negative errno), as the
 *  M_SERVER_* replies of os::ServerCore do.
 */
#ifndef __F_EXAMPLE_SERVER_PROTOCOL_H__
#define __F_EXAMPLE_SERVER_PROTOCOL_H__

#define EXAMPLE_SERVER_NAME		"example_server"
#define EXAMPLE_SERVER_PORT		"l:example_server"
#define EXAMPLE_SERVICE			"example"

enum
{
	/** "text" (string) -> "text" back, "greeting" (the config's greeting) */
	EXAMPLE_ECHO = 2100000000,
	/** -> "count" (int32): the ECHOs so far, with those before the last
	   restart (SaveState() keeps the count in the state file) */
	EXAMPLE_COUNT,
	/** -> what the server knows: "greeting", "count", "config_path",
	   "state_file", "config_loads" (int32), "standalone", "under_init"
	   (bool), and the last user config hook: "last_hook" ("load", "save" or
	   ""), "user", "home", "uid", "gid" */
	EXAMPLE_STATUS,
	/** "key", "value" (strings): sets them in the config (in memory; save
	   it with M_SERVER_SAVE_DEFAULT_CONFIG) */
	EXAMPLE_SET,
	/** "level" (int32, syslog's 0-7), "text", optional "field" (strings): a
	   line in the system log through os::ServerLog (with "field" as an
	   extra field).  Reply: "tag", the tag it went out with. */
	EXAMPLE_LOG
};

#endif /* __F_EXAMPLE_SERVER_PROTOCOL_H__ */
