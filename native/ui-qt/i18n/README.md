# Qt language catalogs

Keep English source text inside `FscText::tr("...")`. Translate the format
first, then insert names, paths and verbatim server replies with `.arg()`.
Use `FscText::tr("Login (%n)", nullptr, count)` for plural messages. Use
stable action references, indexes or IDs for behavior and settings. Keep
protocol names and values, script commands and user input out of catalogs.

## Maintenance

From native/ui-qt, put Qt Linguist tools on PATH or set LUPDATE and LRELEASE.
The small test fixture was compiled with Qt 6.12.1.

```sh
python3 i18n/catalog.py --check --report
python3 i18n/catalog.py
```

The first command extracts marked source messages into a temporary file,
reports missing translations, checks finished entries for empty forms,
placeholder counts and locale-specific plurals, then compares the compiled
catalog with the tracked QM. The second regenerates the QM. Commit matching
TS and QM files together. This keeps Linguist optional for package builds.

For a new locale, start with a TS document containing its language tag, e.g.
`<TS version="2.1" language="de_DE" sourcelanguage="en"/>`. Run the following
commands, editing translations in Qt Linguist between them.

```sh
python3 i18n/catalog.py i18n/freescp_de_DE.ts --update
python3 i18n/catalog.py i18n/freescp_de_DE.ts --report
```

Register the QM in resources.qrc under i18n/. The executable embeds the
catalog in both platforms. Preferences → Environment stores an optional de or en in
prefs/language. Otherwise the first system UI language applies at startup.
Regional formatting stays with the system locale. Missing messages and missing catalogs fall back to English.
FREESCP_LANGUAGE overrides this for testing. The partial German fixture is
available only under the explicit value test.

## Package smoke test

Run the packaged executable in a temporary profile with WINSCP_UITEST set
to language-test and FREESCP_KEYCHAIN set to off. Run separately with
FREESCP_LANGUAGE set to test, en_US and zz_ZZ. Check for PASS catalog in
each log. This exercises the menu, tooltip, status bar, actual login dialog,
plural counts, untouched user data and an error format with a raw value.
The Linux package workflow runs this against both built AppImages.

## German catalog

Run `python3 i18n/catalog.py i18n/freescp_de.ts --update` after marking new
strings. Translate the new entries, compile without --update and run
`python3 i18n/catalog.py i18n/freescp_de.ts --check`. The German release
catalog must report zero English fallbacks. The separate test fixture remains
intentionally incomplete. German retains product names (FreeSCP, Quick Look,
BBEdit), protocol names, paths, command examples, key identifiers, units
and established terms such as Server, Proxy, Tunnel, Terminal, System, Editor,
Tab, Filter, Format, Name, Status, Symbol, Details, Minimum, Maximum, Start,
Normal, Suffix, Cloud and Update. Native system services and original server
messages can use their own language.

Run CTest german for rendered dialogs and the AppImage language-test with
de_DE as well as the partial fixture and English fallback cases.

The macOS notification strings live in a separate catalog. Refresh them with
`python3 i18n/catalog.py i18n/notifications_de.ts --update` and verify with
`python3 i18n/catalog.py i18n/notifications_de.ts --check`.
