# First local network connection on macOS

Starting with macOS 15, a first connection to a server on the local network
can fail before the privacy prompt is answered. FreeSCP keeps the same
Connecting window open. Allow access to continue or cancel the login there.
When local network access remains blocked for 30 seconds, the original
error is shown with a hint to check System Settings → Privacy & Security →
Local Network. Enable FreeSCP there and choose Retry in the login window.

Only direct initial connections with a routing error enter this check.
An Apple Network framework UDP path to the same endpoint observes
local-network policy without sending application data. A positive
local-network denial is required to extend the wait. A transition to ready
retries the original login once. Unrelated route failures retain the ordinary
network error path. Proxy, tunnel, trust and authentication failures do not
enter the permission wait. See [Apple TN3179](https://developer.apple.com/documentation/technotes/tn3179-understanding-local-network-privacy).

## Reproduction

Use two disposable macOS 15 guests with an Ethernet socket pair between
their Tart network descriptors. Disable graphics, audio and clipboard
sharing. Do not modify permissions on the host. Set en0 in the guests to
192.168.76.2 and 192.168.76.3 with prefix length 24. Start a WebDAV fixture
on the latter, port 8088, returning OPTIONS and a PROPFIND root collection.
Verify the signature of FreeSCP.app and launch it in the former via Launch
Services with a disposable account and WINSCP_AUTOCONNECT set to
`192.168.76.3:8088:test:fixture:dav`. Use WINSCP_UITEST=wait|2000
(quote it in the shell) and redirect stderr to a fresh file. The guest
driver must select the FreeSCP local network prompt by name. Guest-agent
prompts are distinct. Recreate the guests for each permission decision.

* Allow after five and fifteen seconds. Check Connecting → waiting →
  authenticated → session started, once each for authentication and start.
* Relaunch with access already granted. Verify one session without waiting.
* Deny and wait for the original error and privacy hint. Verify zero DAV
  requests from FreeSCP. The scripted mode suppresses the interactive Retry dialog.
* Set WINSCP_CONNECT_CANCEL_MS=3500 and wait|10000. Allow after five seconds.
  No session may open after cancellation.
* With permission granted, point at the unused 192.168.76.222. Verify that
  routing failure is reported without a privacy explanation.

The Qt Core lanaccess test exercises the policy independently of OS dialogs.

## Test result on macOS 15.7.7

A locally signed arm64 build with Qt 6.8.3 passed both delayed grants,
cancellation followed by grant, denial through the deadline, warm permission
and a real timeout on a disconnected target. FreeSCP opened one session per
successful login. Both guests were discarded after each scenario.

Separate observation for FSC-195: recursively reading the Qt accessibility
tree of the connecting window from a guest test driver coincided with a
libqcocoa teardown crash. The final driver inspects the system permission
prompt and application process state only. The connection tests passed
without that crash. Screen reader compatibility still needs separate testing.
