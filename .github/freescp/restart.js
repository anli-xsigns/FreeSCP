// A normal quit may be refused by the user or the app. Never force it.
ObjC.import('AppKit');
function run(argv) {
    const apps = $.NSRunningApplication.runningApplicationsWithBundleIdentifier('org.freescp.app');
    if (apps.count !== 1) return 'No single running session';
    const current = apps.objectAtIndex(0);
    const ui = Application.currentApplication();
    ui.includeStandardAdditions = true;
    const choice = ui.displayDialog(
        'FreeSCP ' + argv[1] + ' ist bereit. Sind alle Übertragungen beendet und alle Änderungen gespeichert?',
        {withTitle: 'FreeSCP aktualisieren', buttons: ['Später', 'Jetzt neu starten'],
         defaultButton: 'Später', cancelButton: 'Später', givingUpAfter: 60});
    if (choice.gaveUp || choice.buttonReturned !== 'Jetzt neu starten') return 'Deferred';
    if (!current.terminate) return 'Quit declined';
    for (let i = 0; i < 120; ++i) {
        if (current.isTerminated) {
            const url = $.NSURL.fileURLWithPath(argv[0]);
            if (!$.NSWorkspace.sharedWorkspace.openURL(url)) return 'Open failed';
            return 'Started';
        }
        delay(0.25);
    }
    return 'Quit pending';
}
