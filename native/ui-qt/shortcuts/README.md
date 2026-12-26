# FreeSCP actions for Shortcuts

On macOS 13 or later, launch the installed app once and search for FreeSCP
in Shortcuts. Save one of the following actions.

* **Open FreeSCP Connection** takes a saved connection name or site ID.
* **Prepare FreeSCP Upload** takes the same reference and an absolute file
  path. Check the destination in the preview before confirming.
* **Preview FreeSCP Synchronization** takes a named sync profile or profile
  ID. For local-to-server sync, activate the matching session first. For
  server-to-server sync, open one session for each endpoint.

Names are resolved each time the shortcut runs. Use IDs to keep a reference
across renames. Never put passwords or connection URLs in these parameters.
FreeSCP resolves credentials locally. Unlock the app before running actions.
The text result distinguishes a handoff from cancellation. A handoff does
not report a successful transfer. macOS may ask to allow the output text.

## Building and testing

After changing Actions.swift, run `bash shortcuts/metadata.sh` from native/ui-qt
with full Xcode. Review and commit the generated metadata with the source.
The offline universal build uses Command Line Tools to compile the Swift
object for both architectures. App Intents is weak-linked for macOS 12.

Run tests/shortcuts.py and its Swift editor driver only in the disposable
macOS guest. They use the guest clipboard, an isolated test profile and an
SFTP fixture on loopback. They create three saved workflows, restart FreeSCP,
check the returned text and reject both file previews.
