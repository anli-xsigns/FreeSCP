// Use only the installed FreeSCP extension in the disposable guest.
import Cocoa
let app=NSApplication.shared
app.setActivationPolicy(.regular)
let window=NSWindow(contentRect:NSRect(x:0,y:0,width:440,height:220),styleMask:[.titled,.closable],backing:.buffered,defer:false)
window.center()
window.makeKeyAndOrderFront(nil)
app.activate(ignoringOtherApps:true)
let urls=CommandLine.arguments.dropFirst().map { URL(fileURLWithPath:$0) as NSURL }
guard urls.allSatisfy({$0.path?.hasPrefix("/private/tmp/fixture/profile/")==true}) else {exit(1)}
class Delegate:NSObject, NSSharingServiceDelegate {
    func sharingService(_ service:NSSharingService,didShareItems items:[Any]) {
        print("PASS transferred to app",items.count)
        exit(0)
    }
    func sharingService(_ service:NSSharingService,didFailToShareItems items:[Any],error:Error) {
        print("failed",error)
        exit(2)
    }
}
let listener=Delegate()
var selected:NSSharingService?
DispatchQueue.main.asyncAfter(deadline:.now()+1) {
    let services=NSSharingService.sharingServices(forItems:urls)
    print("services",services.map{$0.title})
    fflush(stdout)
    guard let action=services.first(where:{$0.title.contains("FreeSCP")}) else {exit(3)}
    selected=action
    action.delegate=listener
    action.perform(withItems:urls)
}
DispatchQueue.main.asyncAfter(deadline:.now()+42){exit(5)}
app.run()
