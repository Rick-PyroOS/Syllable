/** \file user_example_protocol.h
 *  \brief user_example_server's protocol (\ref user_example_server).
 *
 *  user_example_server is the template for a user server: one per
 *  logged-in user, run as that user, on the port "l:user_example:<uid>"
 *  (os::Server( name, Server::PER_USER )).  Clients reach their own user's
 *  with os::ServerLink( USER_EXAMPLE_SERVER_NAME, "", ServerLink::PER_USER ),
 *  and root can reach anyone's with ServerLink::SetUid().
 *
 *  Every reply has "error" (int32, 0 or a negative errno).
 */
#ifndef __F_USER_EXAMPLE_PROTOCOL_H__
#define __F_USER_EXAMPLE_PROTOCOL_H__

/** The server's name: its port is "l:user_example:<uid>", its config
   $HOME/Settings/user_example */
#define USER_EXAMPLE_SERVER_NAME	"user_example"
/** Its session service name (/system/config/session/user_example) */
#define USER_EXAMPLE_SERVICE		"user_example"

enum
{
	/** -> who the server is: "uid", "gid", "pid" (int32), "user", "home",
	   "port_name", "config_path" (strings), "under_init" (bool), "greets"
	   (int32, GREETs so far) */
	USER_EXAMPLE_WHOAMI = 2100000100,
	/** "name" (string) -> "text": "<greeting>, <name>" with the user's own
	   greeting from their config */
	USER_EXAMPLE_GREET,
	/** "greeting" (string): sets the greeting and saves it in the user's
	   config, $HOME/Settings/user_example.  -> "config_path" */
	USER_EXAMPLE_SET_GREETING
};

#endif /* __F_USER_EXAMPLE_PROTOCOL_H__ */
