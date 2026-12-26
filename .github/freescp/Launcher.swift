import Cocoa
import Darwin

struct Release: Equatable {
    let parts: [Int]
    let build: Int?
    let label: String
    init?(_ version: String, _ number: String) {
        let fields = version.components(separatedBy: ".")
        let values = fields.compactMap(Int.init)
        guard fields.count == 3, values.count == 3, values.allSatisfy({ $0 >= 0 }),
              values.map(String.init) == fields else { return nil }
        parts = values
        if number == version || number.isEmpty {
            build = nil
            label = version
        } else {
            guard let n = Int(number), n > 0, String(n) == number else { return nil }
            build = n
            label = "\(version) (Build \(number))"
        }
    }
    func older(than current: Release) -> Bool {
        if parts != current.parts { return parts.lexicographicallyPrecedes(current.parts) }
        guard let a = build, let b = current.build else { return false }
        return a < b
    }
}

let fm = FileManager.default
let home = fm.homeDirectoryForCurrentUser
let state = home.appendingPathComponent(".config/freescp-checks/local-build")
let link = home.appendingPathComponent("Applications/FreeSCP.app")
let identifier = "org.freescp.app"
let observer = CommandLine.arguments.dropFirst().first == "--observe"

var interactive = !observer
enum Failure: Error { case invalid, launch }

func digest(_ code: SecStaticCode) throws -> Data {
    var dict: CFDictionary?
    guard SecCodeCopySigningInformation(code,SecCSFlags(),&dict)==errSecSuccess,
          let info = dict as? [String:Any], let data = info[kSecCodeInfoUnique as String] as? Data
    else { throw Failure.invalid }
    return data
}

struct Package: Equatable {
    let url: URL
    let release: Release
    let evidence: Data
    let executableDigest: Data
    // Launch Services returns a directory URL. The managed symlink can omit its trailing slash.
    static func == (lhs: Package, rhs: Package) -> Bool {
        lhs.url.path == rhs.url.path && lhs.release == rhs.release &&
            lhs.evidence == rhs.evidence && lhs.executableDigest == rhs.executableDigest
    }
    init(_ input: URL) throws {
        let resolved = input.resolvingSymlinksInPath()
        let parent = resolved.deletingLastPathComponent()
        guard resolved.lastPathComponent == "FreeSCP.app",
              parent.deletingLastPathComponent().path == state.appendingPathComponent("versions").path,
              parent.lastPathComponent.range(of:"^[a-f0-9]{40}$",options:.regularExpression) != nil,
              let cert = Bundle.main.object(forInfoDictionaryKey:"FreeSCPSigner") as? String,
              cert.range(of:"^[0-9A-F]{40}$",options:.regularExpression) != nil else { throw Failure.invalid }
        let task = Process()
        task.executableURL = URL(fileURLWithPath:"/usr/bin/codesign")
        task.arguments = ["--verify","--deep","--strict","-R=identifier \"org.freescp.app\" and certificate leaf = H\"\(cert)\"",resolved.path]
        try task.run()
        task.waitUntilExit()
        guard task.terminationStatus == 0 else { throw Failure.invalid }
        let data = try Data(contentsOf: resolved.appendingPathComponent("Contents/Info.plist"))
        guard let info = try PropertyListSerialization.propertyList(from:data,format:nil) as? [String:Any],
              info["CFBundleIdentifier"] as? String == identifier,
              info["CFBundleExecutable"] as? String == "winscp-qt",
              let version = info["CFBundleShortVersionString"] as? String,
              let build = info["CFBundleVersion"] as? String,
              let value = Release(version,build) else { throw Failure.invalid }
        release = value
        evidence = try Data(contentsOf: resolved.appendingPathComponent("Contents/_CodeSignature/CodeResources"))
        var code: SecStaticCode?
        guard SecStaticCodeCreateWithPath(resolved as CFURL,SecCSFlags(),&code)==errSecSuccess,
              let signed = code else { throw Failure.invalid }
        executableDigest = try digest(signed)
        url = resolved
    }
    static func current() throws -> Self {
        _ = try fm.destinationOfSymbolicLink(atPath:link.path)
        let result = try Package(link)
        guard result.url.path == link.resolvingSymlinksInPath().path else { throw Failure.invalid }
        return result
    }
}

func live() -> [NSRunningApplication] {
    NSRunningApplication.runningApplications(withBundleIdentifier:identifier).filter {
        !$0.isTerminated && $0.activationPolicy == .regular
    }
}

func running(_ app: NSRunningApplication) throws -> Package {
    guard let path = app.bundleURL, let executable = app.executableURL else { throw Failure.invalid }
    let actual = try Package(path)
    guard executable.resolvingSymlinksInPath().path == actual.url.appendingPathComponent("Contents/MacOS/winscp-qt").path
    else { throw Failure.invalid }
    // Match the actual process to the code currently on disk at this URL.
    var process: SecCode?
    var loaded: SecStaticCode?
    let attrs = [kSecGuestAttributePid as String: app.processIdentifier] as CFDictionary
    let flags = SecCSFlags()
    guard SecCodeCopyGuestWithAttributes(nil,attrs,flags,&process)==errSecSuccess,
          let p = process, SecCodeCopyStaticCode(p,flags,&loaded)==errSecSuccess,
          let executableCode = loaded else { throw Failure.invalid }
    guard try digest(executableCode) == actual.executableDigest else { throw Failure.invalid }
    return actual
}

func open(_ target: Package) throws {
    guard live().isEmpty, try Package.current() == target else { throw Failure.invalid }
    let config = NSWorkspace.OpenConfiguration()
    config.createsNewApplicationInstance = false
    config.activates = true
    var completed = false
    var launched: NSRunningApplication?
    NSWorkspace.shared.openApplication(at:target.url,configuration:config) { app, _ in
        launched = app
        completed = true
    }
    let until = Date().addingTimeInterval(30)
    while Date()<until && (!completed || (launched?.isFinishedLaunching == false && launched?.isTerminated == false)) {
        RunLoop.current.run(until:Date().addingTimeInterval(0.1))
    }
    // A failed launch may register briefly before the process exits.
    RunLoop.current.run(until:Date().addingTimeInterval(0.5))
    guard completed, let app = launched, !app.isTerminated, app.isFinishedLaunching,
          try running(app) == target else { throw Failure.launch }
}

func prompt(_ app: NSRunningApplication, _ old: Package, _ target: Package) throws {
    let marker = state.appendingPathComponent("last-offer")
    guard let date = app.launchDate else { return }
    let key = "\(app.processIdentifier) \(date.timeIntervalSince1970) \(target.release.label)"
    if observer && (try? String(contentsOf:marker,encoding:.utf8)) == key { return }
    try key.write(to:marker,atomically:true,encoding:.utf8)
    interactive = true
    let alert = NSAlert()
    alert.messageText = "FreeSCP aktualisieren?"
    alert.informativeText = "Geöffnet: \(old.release.label)\nAktuell: \(target.release.label)"
    alert.addButton(withTitle:"Später")
    alert.addButton(withTitle:"Zur aktuellen Version wechseln")
    alert.buttons[0].keyEquivalent = "\u{1b}"
    alert.window.styleMask.insert(.closable)
    if let close = alert.window.standardWindowButton(.closeButton) {
        close.target = alert.buttons[0]
        close.action = #selector(NSButton.performClick(_:))
    }
    NSApp.activate(ignoringOtherApps:true)
    guard alert.runModal() == .alertSecondButtonReturn else { return }
    guard try Package.current() == target, live().count == 1,
          !app.isTerminated, try running(app) == old else { throw Failure.invalid }
    // Wait for the application's reply. A later independent quit must never
    // be mistaken for acceptance after the user cancelled the original quit.
    let request = NSAppleEventDescriptor(eventClass: AEEventClass(kCoreEventClass),
        eventID: AEEventID(kAEQuitApplication),
        targetDescriptor: NSAppleEventDescriptor(processIdentifier: app.processIdentifier),
        returnID: AEReturnID(kAutoGenerateReturnID), transactionID: AETransactionID(kAnyTransactionID))
    let reply = try request.sendEvent(options:[.waitForReply,.canInteract],timeout:60)
    guard (reply.paramDescriptor(forKeyword: AEKeyword(keyErrorNumber))?.int32Value ?? 0) == 0 else { return }
    let until = Date().addingTimeInterval(60)
    while !app.isTerminated && Date()<until {
        RunLoop.current.run(until:Date().addingTimeInterval(0.2))
    }
    if app.isTerminated { try open(target) }
}

func start() throws {
    let instances = live()
    if observer && instances.isEmpty { return }
    guard instances.count <= 1 else { throw Failure.invalid }
    let current = try Package.current()
    guard let app = instances.first else { return try open(current) }
    guard app.isFinishedLaunching, !app.isTerminated else { return }
    // Only offer a switch for a GUI process that owns a normal window.
    // No inspection of command line arguments, environment or private window titles.
    if observer {
        guard let windows = CGWindowListCopyWindowInfo(.optionOnScreenOnly,kCGNullWindowID) as? [[String:Any]],
              windows.contains(where: { ($0[kCGWindowOwnerPID as String] as? Int32) == app.processIdentifier &&
                  ($0[kCGWindowLayer as String] as? Int) == 0 }) else { return }
    }
    let old = try running(app)
    if old.release.older(than:current.release) { try prompt(app,old,current) }
    else if !observer { app.activate(options:[.activateAllWindows]) }
}

let application = NSApplication.shared
application.setActivationPolicy(.accessory)
application.finishLaunching()
let fd = Darwin.open(state.appendingPathComponent("launch.lock").path, O_CREAT|O_RDWR|O_NOFOLLOW, 0o600)
if fd >= 0 && flock(fd,LOCK_EX|LOCK_NB) != 0 { exit(0) }
do {
    guard fd >= 0 else { throw Failure.invalid }
    try start()
} catch {
    if interactive || error as? Failure == .launch {
        let alert = NSAlert()
        alert.messageText = "FreeSCP konnte nicht gestartet werden."
        alert.informativeText = "Bitte prüfe den lokalen Build und das signierte Ziel in ~/Applications/FreeSCP.app."
        NSApp.activate(ignoringOtherApps:true)
        alert.runModal()
    }
    exit(1)
}
