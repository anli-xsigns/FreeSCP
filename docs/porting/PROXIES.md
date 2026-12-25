# Native proxy routes

| Route | SFTP and SCP | FTP and FTPS | WebDAV and S3 |
| --- | --- | --- | --- |
| SOCKS4, SOCKS5, HTTP CONNECT | macOS and Linux | macOS and Linux | macOS and Linux |
| Telnet proxy | macOS and Linux, without SSH tunnel | unavailable | unavailable |
| Local executable | macOS and Linux with glibc 2.34 or later, without SSH tunnel | unavailable | unavailable |

The direct list uses exact case-insensitive host names or addresses separated
by commas, semicolons or whitespace. For an SSH tunnel, match the jump host.
Local SSH destinations localhost, 127.0.0.1 and ::1 bypass the proxy by
default. The checkbox sends these through the proxy unless explicitly listed.
Other protocols retain their original localhost handling. An unavailable
proxy produces an error. Reconnection reuses the profile route.

The Telnet proxy receives one line consisting of \`connect HOST PORT\` and LF.
Use it only on trusted networks. It does not take proxy credentials.
The local program must be an absolute path to a trusted executable.
It receives host and decimal port as separate arguments, with the connection
on stdin and stdout. It runs as the current user with a minimal PATH.
Its stderr goes to /dev/null. No shell evaluates the target. The executable
is responsible for treating its arguments as data. Use a path other users
cannot replace. Approval is for the path and profile, not a binary signature.
Changing the path clears approval. Imported profile data cannot grant it.
The program terminates when its socket closes.

Run \`tests/proxyroutes.py\` from native/ui-qt with the absolute UI build
directory as its argument and asyncssh installed. It runs local SSH, SOCKS,
HTTP and Telnet fixtures plus a temporary executable and isolated Qt profiles.
