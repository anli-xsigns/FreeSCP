// Invoke the Finder Services menu only inside the disposable guest.
import Cocoa
let app=NSApplication.shared
app.setActivationPolicy(.accessory)
let urls=CommandLine.arguments.dropFirst().map { URL(fileURLWithPath:$0) }
guard urls.allSatisfy({$0.path.hasPrefix("/private/tmp/fixture/profile/")}) else {exit(1)}
func attr(_ el: AXUIElement, _ key: String) -> AnyObject? {
    var value: CFTypeRef?
    AXUIElementCopyAttributeValue(el, key as CFString, &value)
    return value
}
func children(_ el: AXUIElement) -> [AXUIElement] {
    attr(el,"AXChildren") as? [AXUIElement] ?? []
}
func title(_ el: AXUIElement) -> String {attr(el,"AXTitle") as? String ?? ""}
func enter(_ menu: AXUIElement,_ name:String) -> AXUIElement {
    let items=children(menu)
    guard let item=items.first(where:{title($0)==name}) else {print("missing",name,items.map(title));exit(2)}
    AXUIElementSetMessagingTimeout(item,0.7)
    let result=AXUIElementPerformAction(item,"AXPress" as CFString)
    print("pressed",name,result.rawValue)
    fflush(stdout)
    usleep(600000)
    return item
}
let upload=urls.contains{ $0.lastPathComponent=="one.txt" }
if upload || (urls.count==1 && urls[0].lastPathComponent != "Denied") {
    NSWorkspace.shared.activateFileViewerSelecting(urls)
    sleep(2)
    let finder=NSRunningApplication.runningApplications(withBundleIdentifier:"com.apple.finder").first!
    let fax=AXUIElementCreateApplication(finder.processIdentifier)
    AXUIElementSetAttributeValue(fax,"AXFrontmost" as CFString,kCFBooleanTrue)
    usleep(400000)
    let bar=attr(fax,"AXMenuBar") as! AXUIElement
    let top=enter(bar,"Finder")
    let services=enter(children(top)[0],"Services")
    let menu=children(services)[0]
    print(children(menu).map(title))
    _=enter(menu,upload ? "Upload with FreeSCP" : "Open Folder in FreeSCP")
    print("PASS Finder menu")
} else {
    let board=NSPasteboard.withUniqueName()
    guard board.writeObjects(urls as [NSURL]) && NSPerformService("Open Folder in FreeSCP",board) else {exit(3)}
    sleep(2)
    board.releaseGlobally()
}
