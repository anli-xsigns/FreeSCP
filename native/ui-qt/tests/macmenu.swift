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
if CommandLine.arguments.last=="background" {
    guard FileManager.default.currentDirectoryPath=="/private/tmp/fixture" else {exit(15)}
    wait("hidden")
    guard items().isEmpty else {exit(11)}
    NSRunningApplication.runningApplications(withBundleIdentifier:"com.apple.finder").first!.activate(options:.activateAllWindows)
    sleep(1)
    let dock=NSRunningApplication.runningApplications(withBundleIdentifier:"com.apple.dock").first!
    let list=children(AXUIElementCreateApplication(dock.processIdentifier)).first!
    let names=children(list).map{attr($0,"AXTitle") as? String ?? ""}
    print("dock",names)
    guard let i=names.firstIndex(where:{["FreeSCP","FinderTest","winscp-qt"].contains($0)}) else {exit(12)}
    press(children(list)[i])
    wait("quitTest")
    usleep(500000)
    guard attr(app,"AXFrontmost") as? Bool == true else {exit(14)}
    for down in [true,false] {
        let event=CGEvent(keyboardEventSource:nil,virtualKey:12,keyDown:down)!
        event.flags = .maskCommand
        event.post(tap:.cghidEventTap)
    }
    sleep(1)
    func findButton(_ item:AXUIElement,_ depth:Int=0)->AXUIElement? {
        if depth>5 {return nil}
        if attr(item,"AXTitle") as? String=="Keep working" {return item}
        if depth>0 && (attr(item,"AXRole") as? String)=="AXTable" {return nil}
        for c in children(item) { if let button=findButton(c,depth+1) {return button} }
        return nil
    }
    guard let dialog=(attr(app,"AXWindows") as? [AXUIElement] ?? []).first,
          let button=findButton(dialog) else {exit(16)}
    press(button)
    print("PASS native Keep working button")
    wait("menuRestore")
    select("Show FreeSCP")
    print("PASS real Dock and menu actions")
    exit(0)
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
