// Only inspect the test process in the disposable macOS guest.
import Cocoa
let root = URL(fileURLWithPath: CommandLine.arguments[1])
let app = AXUIElementCreateApplication(Int32(CommandLine.arguments[2])!)
func attr(_ el: AXUIElement, _ key: String) -> AnyObject? {
    var value: CFTypeRef?
    AXUIElementCopyAttributeValue(el, key as CFString, &value)
    return value
}
func children(_ el: AXUIElement) -> [AXUIElement] {
    attr(el,"AXChildren") as? [AXUIElement] ?? []
}
func wait(_ name: String) {
    print("waiting",name)
    fflush(stdout)
    for _ in 0..<180 {
        if FileManager.default.fileExists(atPath:root.appendingPathComponent(name).path) { return }
        usleep(100000)
    }
    exit(2)
}
let pid=Int32(CommandLine.arguments[2])!
let dock=AXUIElementCreateApplication(NSRunningApplication.runningApplications(withBundleIdentifier:"com.apple.dock").first!.processIdentifier)
func title(_ el: AXUIElement) -> String {attr(el,"AXTitle") as? String ?? ""}
func perform(_ el: AXUIElement, _ action: String="AXPress") {
    AXUIElementSetMessagingTimeout(el,0.6)
    let result=AXUIElementPerformAction(el,action as CFString)
    print(action,title(el),result.rawValue)
    fflush(stdout)
    usleep(550000)
}
func openMenu() -> [AXUIElement] {
    usleep(400000)
    let own=NSRunningApplication(processIdentifier:pid)!.bundleURL!.resolvingSymlinksInPath()
    let items=children(dock).flatMap {children($0)}
    guard let icon=items.first(where:{(attr($0,"AXURL") as? URL)?.resolvingSymlinksInPath()==own}) else {print("missing",own,items.map(title));exit(3)}
    perform(icon,"AXShowMenu")
    guard let menu=children(icon).first else {print("no menu");exit(4)}
    let actions=children(menu)
    guard !actions.map(title).joined().contains("127.0.0.1") else {exit(11)}
    print(actions.map(title))
    fflush(stdout)
    guard actions.map(title).contains("New connection…") else {exit(5)}
    return actions
}
func item(_ actions:[AXUIElement], _ name:String) -> AXUIElement {
    guard let action=actions.first(where:{title($0)==name}) else {exit(6)}
    return action
}
func submenu(_ actions:[AXUIElement], _ name:String) -> [AXUIElement] {
    let action=item(actions,name)
    perform(action)
    guard let menu=children(action).first else {print("no submenu");exit(7)}
    let entries=children(menu)
    print(entries.map(title))
    return entries
}
func signal(_ name:String) {
    FileManager.default.createFile(atPath:root.appendingPathComponent(name).path,contents:nil)
}
wait("ready")
perform(item(openMenu(),"Transfer queue"))
wait("queue")
perform(item(submenu(openMenu(),"Favorites"),"A / Fixture"))
wait("renamed")
let renamed=openMenu()
guard submenu(renamed,"Favorites").map(title)==["B / Updated"] else {exit(8)}
perform(item(submenu(renamed,"Workspaces"),"LocalFixture"))
for phase in ["locked","deleted"] {
    wait(phase)
    let actions=openMenu()
    guard !actions.map(title).contains("Favorites") && !actions.map(title).contains("Recent connections") else {exit(9)}
    perform(item(actions,"Transfer queue"))
    signal(phase=="locked" ? "checked" : "done")
}
print("PASS Dock AX")
