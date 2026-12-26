import AppIntents
import Foundation

// The app owns all profile lookup, unlocking, previews and transfer state.
public typealias Handler = @convention(c) (Int32, UnsafePointer<CChar>, UnsafePointer<CChar>) -> Int32
@MainActor private var handler: Handler?
@_cdecl("freeScpSetShortcutHandler")
@MainActor public func register(_ callback: Handler?) { handler = callback }

@available(macOS 13.0, *)
private enum Failure: LocalizedError, CustomLocalizedStringResourceConvertible {
    var localizedStringResource: LocalizedStringResource { "\(errorDescription ?? "FreeSCP")" }
    case missing, locked, busy, invalid, inactive
    var errorDescription: String? {
        let de = Locale.preferredLanguages.first?.hasPrefix("de") == true
        switch self {
        case .missing: return de ? "Verbindung oder Profil fehlt oder ist nicht eindeutig." : "Connection or profile is missing or ambiguous."
        case .locked: return de ? "Bitte zuerst FreeSCP entsperren." : "Unlock FreeSCP first."
        case .busy: return de ? "FreeSCP ist beschäftigt." : "FreeSCP is busy."
        case .invalid: return de ? "Die Datei ist nicht lesbar." : "Cannot read the file."
        case .inactive: return de ? "Benötigte Verbindung öffnen und erneut versuchen." : "Open the required connection and try again."
        }
    }
}

@available(macOS 13.0, *)
@MainActor private func deliver(_ kind: Int32, _ reference: String, _ path: String = "") async throws -> String {
    guard !reference.isEmpty, !reference.utf8.contains(0), !path.utf8.contains(0) else { throw Failure.missing }
    for _ in 0..<100 {
        try Task.checkCancellation()
        if let send = handler {
            let de = Locale.preferredLanguages.first?.hasPrefix("de") == true
            switch send(kind, reference, path) {
            case 1: return de ? "An FreeSCP übergeben" : "Handed off to FreeSCP"
            case 0: return de ? "Abgebrochen" : "Cancelled"
            case -1: throw Failure.missing
            case -2: throw Failure.locked
            case -4: throw Failure.invalid
            case -5: throw Failure.inactive
            default: throw Failure.busy
            }
        }
        try await Task.sleep(nanoseconds: 100_000_000)
    }
    throw Failure.busy
}

@available(macOS 13.0, *)
struct FreeSCPOpenIntent: AppIntent {
    static var title: LocalizedStringResource = "Open FreeSCP Connection"
    static var openAppWhenRun: Bool { true }
    @Parameter(title: "Saved connection") var reference: String

    func perform() async throws -> some IntentResult & ReturnsValue<String> {
        .result(value: try await deliver(0, reference))
    }
}

@available(macOS 13.0, *)
struct FreeSCPUploadIntent: AppIntent {
    static var title: LocalizedStringResource = "Prepare FreeSCP Upload"
    static var openAppWhenRun: Bool { true }
    @Parameter(title: "Saved connection") var reference: String
    @Parameter(title: "Absolute file path") var path: String

    func perform() async throws -> some IntentResult & ReturnsValue<String> {
        .result(value: try await deliver(1, reference, path))
    }
}

@available(macOS 13.0, *)
struct FreeSCPSyncIntent: AppIntent {
    static var title: LocalizedStringResource = "Preview FreeSCP Synchronization"
    static var openAppWhenRun: Bool { true }
    @Parameter(title: "Sync profile") var reference: String

    func perform() async throws -> some IntentResult & ReturnsValue<String> {
        .result(value: try await deliver(2, reference))
    }
}
