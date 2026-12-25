# Kerberos SSH login

For a direct SFTP or SCP site, enable **Use only a Kerberos ticket (GSSAPI)**
under Advanced → Authentication. Keep the SSH host key check. Use the host
name registered for the server's host service principal. Obtain or renew
the ticket outside FreeSCP before connecting. A missing or expired ticket
ends the attempt. Turn the option off to use the previous settings again.

The profile stores a boolean. The client uses the system credential cache
and requests Kerberos for SSH user authentication only. It does not request
delegation, change the Kerberos configuration or offer a fallback password,
agent identity or key file. SSH tunnels are excluded. External terminal
programs have their own authentication settings.

The native build probes Apple's GSS framework or the system MIT Kerberos
library on Linux (libgssapi_krb5.so.2). An unavailable provider disables
new selections. A saved selection fails closed until explicitly turned off.
Configure with `-DFREESCP_GSSAPI=OFF` to build without the provider.

## Isolated verification

Use a disposable offline guest with a private FREESCP.TEST realm and a
loopback OpenSSH server on port 10222. Enable GSSAPI authentication and
verbose server logging to ssh.log. Provision a fixture account and the
host/localhost principal. In the fixture directory provide krb5.conf and
two FILE caches for the account, each with a host/localhost service ticket.
Use cc2h for a valid ticket and cc2s for an expired ticket. Leave missing
absent. Never use a personal cache. Run the following inside the guest.

```sh
python3 /src/native/ui-qt/tests/kerberos.py /build/ui-qt/freescp-bridge-cli fixture
```

The test checks host key cancellation, missing and expired caches and
successful SFTP and SCP sessions against the server log. The separate
offscreen test_sync_ui command kerberos-test covers profile isolation.
The packaged application command kerberos-info checks provider loading
without acquiring credentials. Discard the test guest after verification.
