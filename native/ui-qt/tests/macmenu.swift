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
func items() -> [AXUIElement] {
    guard let bar=attr(app,"AXExtrasMenuBar") else {return []}
    return children(bar as! AXUIElement)
}
func press(_ el: AXUIElement) {
    AXUIElementSetMessagingTimeout(el,0.6)
    let result=AXUIElementPerformAction(el,"AXPress" as CFString)
    print("press",result.rawValue)
    fflush(stdout)
    usleep(450000)
}
func select(_ names: String...) {
    usleep(250000)
    let icons=items()
    print("icons",icons.count)
    guard icons.count==1 else {exit(3)}
    var current=icons[0]
    press(current)
    for name in names {
        guard let menu=children(current).first else {print("no menu");exit(4)}
        let list=children(menu)
        let titles=list.map{ attr($0,"AXTitle") as? String ?? "" }
        guard !titles.joined().contains("127.0.0.1") && !titles.joined().contains("test@") else {exit(8)}
        if name=="Transfer queue" && !titles.contains("FreeSCP · 0% · Paused") {exit(9)}
        if name=="Favorites" && !titles.contains("FreeSCP · Failed") {exit(10)}
        print(titles)
        guard let index=titles.firstIndex(of:name) else {exit(5)}
        current=list[index]
        press(current)
    }
}
wait("ready")
select("Pause all")
wait("paused")
select("Transfer queue")
select("Resume all")
wait("copied")
select("Favorites","Fixture")
wait("favorite")
select("Recent connections","Fixture")
wait("recent")
select("Workspaces","LocalFixture")
wait("disabled")
usleep(500000)
guard items().isEmpty else {exit(6)}
FileManager.default.createFile(atPath:root.appendingPathComponent("done").path,contents:nil)
print("PASS AX menu actions")
