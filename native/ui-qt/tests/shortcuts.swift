// Runs only in the disposable offline macOS guest.
import Cocoa
let app=NSApplication.shared
func attr(_ el: AXUIElement, _ key: String) -> AnyObject? {
 var value: CFTypeRef?
 AXUIElementCopyAttributeValue(el, key as CFString, &value)
 return value
}
guard FileManager.default.fileExists(atPath:"/private/tmp/fixture/profile/.sync-test") else {exit(1)}
let client=NSRunningApplication.runningApplications(withBundleIdentifier:"com.apple.shortcuts").first!
let ax=AXUIElementCreateApplication(client.processIdentifier)
func key(_ k:CGKeyCode, _ flags:CGEventFlags = []) {
 for down in [true,false] {
  let e=CGEvent(keyboardEventSource:nil,virtualKey:k,keyDown:down)!
  e.flags=flags
  e.postToPid(client.processIdentifier)
 }
 usleep(250000)
}
func descendants(_ e:AXUIElement) -> [AXUIElement] {
 [e]+(attr(e,"AXChildren") as? [AXUIElement] ?? []).flatMap{descendants($0)}
}
func items()->[AXUIElement]{ descendants((attr(ax,"AXWindows") as! [AXUIElement])[0]) }
func role(_ e:AXUIElement)->String { attr(e,"AXRole") as? String ?? "" }
func fill(_ el:AXUIElement,_ value:String){
 AXUIElementSetAttributeValue(el,"AXFocused" as CFString,kCFBooleanTrue)
 usleep(250000)
 let board=NSPasteboard.general
 board.clearContents()
 board.setString(value,forType:.string)
 key(0,.maskCommand)
 key(9,.maskCommand)
}
if CommandLine.arguments.count==3 {
    let name=CommandLine.arguments[1], result=CommandLine.arguments[2]
    guard ["OpenFixture","UploadFixture","SyncFixture"].contains(name) else {exit(1)}
    for _ in 0..<50 {
        for item in NSRunningApplication.runningApplications(withBundleIdentifier:"com.apple.WorkflowKit.ShortcutsViewService") {
            let other=AXUIElementCreateApplication(item.processIdentifier)
            for w in attr(other,"AXWindows") as? [AXUIElement] ?? [] {
                let controls=descendants(w)
                let labels=controls.compactMap{attr($0,"AXTitle") as? String ?? attr($0,"AXValue") as? String}
                guard labels.contains("Allow “\(name)” to output 1 text item?"), labels.contains(result) else {continue}
                let buttons=controls.filter{role($0)=="AXButton"}
                func caption(_ e:AXUIElement)->String { ["AXTitle","AXDescription","AXValue"].compactMap{attr(e,$0) as? String}.joined() }
                print("fixture output",name,result)
                guard let once=buttons.first(where:{caption($0)=="Allow Once"}) else {exit(4)}
                exit(AXUIElementPerformAction(once,"AXPress" as CFString).rawValue)
            }
        }
        usleep(200000)
    }
    exit(2)
}
for (title,reference,name) in [("Open FreeSCP Connection","Fixture","OpenFixture"),
                               ("Prepare FreeSCP Upload","Fixture","UploadFixture"),
                               ("Preview FreeSCP Synchronization","Mirror","SyncFixture")] {
    client.activate(options:.activateAllWindows)
    usleep(250000)
    key(45,.maskCommand)
    sleep(1)
    fill(items().first{role($0)=="AXTextField"}!,title)
    sleep(1)
    guard items().contains(where:{attr($0,"AXValue") as? String==title && role($0)=="AXStaticText"}) else {
        print("missing",title);exit(3)
    }
    key(36)
    sleep(1)
    let fields=items().filter{role($0)=="AXTextField"}
    for field in fields {
        guard let hint=attr(field,"AXPlaceholderValue") as? String else {continue}
        if hint=="Saved connection" || hint=="Sync profile" {fill(field,reference);key(36)}
        if hint=="Absolute file path" {fill(field,"/private/tmp/fixture/profile/file.txt");key(36)}
        print("field",hint)
    }
    fill(items().first{attr($0,"AXDescription") as? String=="Shortcut Name (Editor)"}!,name)
    key(36)
    key(13,.maskCommand)
    sleep(1)
    print("PASS saved",name)
    fflush(stdout)
}
