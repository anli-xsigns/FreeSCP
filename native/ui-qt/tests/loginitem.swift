// Run exclusively in the disposable graphical test account.
import Cocoa
typealias E=AXUIElement
let phase=CommandLine.arguments[1]
guard FileManager.default.fileExists(atPath:NSHomeDirectory()+"/.freescp-disposable-login-test") else {exit(99)}
func check(_ ok:Bool,_ message:String) {
 print(ok ? "PASS":"FAIL",message)
 fflush(stdout)
 if !ok {exit(1)}
}
func clients()->[NSRunningApplication] {
 NSRunningApplication.runningApplications(withBundleIdentifier:"org.freescp.app")
}
if phase=="off" {
 sleep(15)
 check(clients().isEmpty,"no automatic start after removal")
 exit(0)
}
for _ in 0..<40 {
 if !clients().isEmpty {break}
 sleep(1)
}
sleep(4)
check(clients().count==1,"single app "+phase)
let client=clients()[0]
let app=AXUIElementCreateApplication(client.processIdentifier)
func attr(_ e:E,_ name:String)->AnyObject? {
 var value:CFTypeRef?
 AXUIElementCopyAttributeValue(e,name as CFString,&value)
 return value
}
func title(_ e:E)->String {
 (attr(e,"AXTitle") as? String) ?? (attr(e,"AXValue") as? String) ?? ""
}
func children(_ e:E)->[E] { attr(e,"AXChildren") as? [E] ?? [] }
func windows()->[E] {attr(app,"AXWindows") as? [E] ?? []}
func press(_ e:E) {
 AXUIElementSetMessagingTimeout(e,0.8)
 _=AXUIElementPerformAction(e,"AXPress" as CFString)
 usleep(650000)
}
func key(_ k:CGKeyCode) {
 for down in [true,false] {
  CGEvent(keyboardEventSource:nil,virtualKey:k,keyDown:down)!.postToPid(client.processIdentifier)
 }
 sleep(1)
}
func fields()->[E] {
 guard let first=windows().first else {return []}
 return children(first)+children(first).flatMap{children($0)}
}
func field(_ prefix:String)->E {
 guard let found=fields().first(where:{title($0).hasPrefix(prefix)}) else {
  print("windows",windows().map(title),"dialog",fields().prefix(12).map(title))
  exit(3)
 }
 return found
}
print("windows",windows().map(title),client.bundleURL as Any)
if phase=="on" {
 check(windows().contains{attr($0,"AXMinimized") as? Bool==true},"minimized window on actual login")
 client.activate(options:.activateAllWindows)
 sleep(1)
 for w in windows() {
  print("restore",AXUIElementSetAttributeValue(w,"AXMinimized" as CFString,kCFBooleanFalse).rawValue)
  AXUIElementPerformAction(w,"AXRaise" as CFString)
 }
 sleep(2)
 print("minimized",windows().map{attr($0,"AXMinimized") as? Bool})
} else {
 key(53)
 key(53)
}
client.activate(options:.activateAllWindows)
sleep(1)
guard let bar=attr(app,"AXMenuBar") else {exit(4)}
let menus=children(bar as! E)
print("menus",menus.map(title))
guard let options=menus.first(where:{title($0)=="Options"}) else {exit(5)}
press(options)
let choices=children(options).flatMap{children($0)}
guard let entry=choices.first(where:{title($0).hasPrefix("Start at login")}) else {
 print("options",choices.map(title))
 exit(6)
}
press(entry)
print("login controls",fields().map{(title($0),attr($0,"AXEnabled") as? Bool)})
if phase=="init" {
 check(attr(field("Enable login item"),"AXEnabled") as? Bool==true,"no entry before consent")
 press(field("Start minimized"))
 check(attr(field("Start minimized"),"AXValue") as? Int==1,"selected minimized launch")
 press(field("Enable login item"))
 sleep(2)
 check(attr(field("Enable login item"),"AXEnabled") as? Bool==false,"no duplicate registration")
 _=field("FreeSCP starts at login")
} else {
 _=field("FreeSCP starts at login")
 press(field("Disable login item"))
 sleep(2)
 _=field("FreeSCP does not start at login")
 check(attr(field("Disable login item"),"AXEnabled") as? Bool==false,"disabled")
}
key(53)
client.terminate()
for _ in 0..<50 {
 if clients().isEmpty {break}
 usleep(100000)
}
check(clients().isEmpty,"clean app exit before logout")
