// Drive only the freshly created Finder fixture and signed test window.
import Cocoa

let application = NSApplication.shared
application.setActivationPolicy(.accessory)
let root = URL(fileURLWithPath: CommandLine.arguments[1])
let finder = NSRunningApplication.runningApplications(withBundleIdentifier: "com.apple.finder").first!
let fax = AXUIElementCreateApplication(finder.processIdentifier)
func attr(_ el: AXUIElement, _ key: String) -> AnyObject? {
    var value: CFTypeRef?
    AXUIElementCopyAttributeValue(el, key as CFString, &value)
    return value
}
func rectangle(_ el: AXUIElement) -> CGRect {
    var p = CGPoint.zero, s = CGSize.zero
    if let pos = attr(el, "AXPosition"), let size = attr(el, "AXSize") {
        AXValueGetValue(pos as! AXValue, .cgPoint, &p)
        AXValueGetValue(size as! AXValue, .cgSize, &s)
    }
    return CGRect(origin: p, size: s)
}
func find(_ el: AXUIElement, _ depth: Int, _ token: String = "Probe") -> CGRect? {
    if depth > 12 { return nil }
    for key in ["AXTitle", "AXValue", "AXDescription"] {
        if let str = attr(el, key) as? String, str.contains(token) { return rectangle(el) }
    }
    for child in attr(el, "AXChildren") as? [AXUIElement] ?? [] {
        if let r = find(child, depth+1, token) { return r }
    }
    return nil
}
func point(_ file: String) -> CGPoint {
    for _ in 0..<300 {
        if let s = try? String(contentsOf: root.appendingPathComponent(file), encoding: .utf8) {
            let a = s.split(separator: " ").compactMap { Double($0) }
            if a.count == 2 { usleep(350000); return CGPoint(x:a[0], y:a[1]) }
        }
        usleep(100000)
    }
    fatalError("timeout " + file)
}
func window(_ title: String) -> AXUIElement {
    let dir = root.appendingPathComponent(title)
    precondition(FileManager.default.fileExists(atPath: root.appendingPathComponent(".sync-test").path))
    precondition(AXIsProcessTrusted())
    let open = Process()
    open.executableURL = URL(fileURLWithPath:"/usr/bin/open")
    open.arguments = ["-a","Finder",dir.path]
    try! open.run()
    open.waitUntilExit()

    RunLoop.current.run(until:Date(timeIntervalSinceNow:0.7))
    for _ in 0..<50 {
        usleep(100000)
        for w in attr(fax,"AXWindows") as? [AXUIElement] ?? [] {
            if attr(w,"AXTitle") as? String != title { continue }
            if let doc = attr(w,"AXDocument") as? String,
               let url = URL(string:doc), url.isFileURL,
               url.resolvingSymlinksInPath().path != dir.resolvingSymlinksInPath().path { continue }
            var size = CGSize(width: 680, height: 620)
            var p = CGPoint(x:0, y:80)
            AXUIElementSetAttributeValue(w,"AXSize" as CFString, AXValueCreate(.cgSize,&size)!)
            AXUIElementSetAttributeValue(w,"AXPosition" as CFString, AXValueCreate(.cgPoint,&p)!)
            if #available(macOS 14, *) { application.yieldActivation(to:finder) }
            finder.activate(options:[])
            AXUIElementSetAttributeValue(fax,"AXFrontmost" as CFString,kCFBooleanTrue)
            AXUIElementSetAttributeValue(w,"AXMain" as CFString,kCFBooleanTrue)
            AXUIElementPerformAction(w,"AXRaise" as CFString)
            usleep(600000)
            return w
        }
    }
    fatalError("no verified fixture window")
}
func verify(_ p: CGPoint, _ target: NSRunningApplication) {
    for _ in 0..<20 {
    var element: AXUIElement?
    AXUIElementCopyElementAtPosition(AXUIElementCreateSystemWide(),Float(p.x),Float(p.y),&element)
    var pid: pid_t = 0
    let hit = element.map { AXUIElementGetPid($0,&pid) == .success && pid == target.processIdentifier } ?? false
    if hit { return }
    RunLoop.current.run(until:Date(timeIntervalSinceNow:0.1))
    }
    let screen = NSScreen.main?.frame ?? .zero
    var el: AXUIElement?
    AXUIElementCopyElementAtPosition(AXUIElementCreateSystemWide(),Float(p.x),Float(p.y),&el)
    var pid: pid_t = 0
    if let e = el { AXUIElementGetPid(e,&pid) }
    fatalError("unexpected window at \(p), screen \(screen), target \(target.bundleIdentifier ?? "-"), hit \(NSRunningApplication(processIdentifier:pid)?.bundleIdentifier ?? "-")")
}
func drag(_ from: CGPoint, _ to: CGPoint, _ src: NSRunningApplication, _ dst: NSRunningApplication) {
    verify(from, src)
    verify(to, dst)
    func post(_ kind: CGEventType, _ p: CGPoint) {
        let event = CGEvent(mouseEventSource:nil, mouseType:kind, mouseCursorPosition:p, mouseButton:.left)!
        event.flags = []
        event.post(tap:.cghidEventTap)
    }
    post(.mouseMoved,from)
    usleep(120000)
    if src == app && dst == app {
        for down in [true,false] {
            let e = CGEvent(keyboardEventSource:nil, virtualKey:0,keyDown:down)!
            e.flags = .maskCommand
            e.postToPid(app.processIdentifier)
        }
        usleep(200000)
    }
    post(.leftMouseDown,from)
    usleep(180000)
    for i in 1...55 {
        let f = CGFloat(i)/55
        post(.leftMouseDragged, CGPoint(x:from.x+(to.x-from.x)*f,y:from.y+(to.y-from.y)*f))
        usleep(24000)
    }
    usleep(350000)
    post(.leftMouseUp,to)
    usleep(500000)
}
func close(_ w: AXUIElement) {
    if let b = attr(w, "AXCloseButton") { AXUIElementPerformAction(b as! AXUIElement,"AXPress" as CFString) }
}
let incoming = point("in")
let app = NSRunningApplication(processIdentifier: pid_t(CommandLine.arguments[2])!)!
func raiseTest() {
    if #available(macOS 14, *) { application.yieldActivation(to:app) }
    app.activate(options:[])
    let ax = AXUIElementCreateApplication(app.processIdentifier)
    AXUIElementSetAttributeValue(ax,"AXFrontmost" as CFString,kCFBooleanTrue)
    if let w = attr(ax,"AXMainWindow") { AXUIElementPerformAction(w as! AXUIElement,"AXRaise" as CFString) }
    RunLoop.current.run(until: Date(timeIntervalSinceNow:0.55))
}
raiseTest()
verify(incoming,app)
let source = window("FreeSCP-Input-" + root.lastPathComponent)
func checkFixture() {
    RunLoop.current.run(until:Date(timeIntervalSinceNow:0.3))
    let focused = (attr(fax,"AXFocusedWindow") as! AXUIElement?).map { CFEqual($0, source) } ?? false
    let front = (attr(fax,"AXFrontmost") as? Bool) == true
    if focused && !front {
        let p = CGPoint(x:rectangle(source).minX+190,y:rectangle(source).minY+9)
        verify(p, finder)
        for kind in [CGEventType.leftMouseDown,.leftMouseUp] {
            CGEvent(mouseEventSource:nil,mouseType:kind,mouseCursorPosition:p,mouseButton:.left)!.post(tap:.cghidEventTap)
        }
        RunLoop.current.run(until:Date(timeIntervalSinceNow:0.4))
    }
    guard focused && (attr(fax,"AXFrontmost") as? Bool) == true else { close(source); fatalError("Finder fixture focus \(focused) front \(front)") }
}
checkFixture()
for down in [true,false] {
    let e = CGEvent(keyboardEventSource:nil, virtualKey:19, keyDown:down)!
    e.flags = .maskCommand
    e.post(tap:.cghidEventTap)
}
usleep(1200000)
checkFixture()
guard let item = find(source,0), rectangle(source).contains(item) else { fatalError("fixture item missing") }
for down in [true,false] {
    let e = CGEvent(keyboardEventSource:nil,virtualKey:0,keyDown:down)!
    e.flags = .maskCommand
    e.post(tap:.cghidEventTap)
}
usleep(300000)
func selectBoth(_ el: AXUIElement, _ depth: Int) -> Bool {
    if depth > 12 { return false }
    if let all = attr(el,"AXRows") as? [AXUIElement], find(el,0) != nil {
        let rows = all.filter { find($0,0) != nil || find($0,0,"Grüner Ordner") != nil }
        FileHandle.standardError.write(Data("fixture rows \(rows.count) of \(all.count)\n".utf8))
        guard rows.count == 2 else { return false }
        AXUIElementSetAttributeValue(el,"AXSelectedRows" as CFString,rows as CFArray)
        usleep(200000)
        return (attr(el,"AXSelectedRows") as? [AXUIElement])?.count == 2
    }
    for child in attr(el,"AXChildren") as? [AXUIElement] ?? [] {
        if selectBoth(child,depth+1) { return true }
    }
    return false
}
guard selectBoth(source,0) else { close(source); fatalError("mixed selection missing") }
drag(CGPoint(x:item.midX,y:item.midY),incoming,finder,app)
close(source)
let outgoing = point("out")
let target = window("FreeSCP-Output-" + root.lastPathComponent)
let r = rectangle(target)
drag(outgoing,CGPoint(x:r.maxX-100,y:r.midY),app,finder)
close(target)
raiseTest()
try! Data().write(to:root.appendingPathComponent("closed"))
drag(point("again"),point("left"),app,app)
