import Cocoa
let app=NSApplication.shared
app.setActivationPolicy(.accessory)
let board=NSPasteboard.withUniqueName()
let urls=CommandLine.arguments.dropFirst().map { URL(fileURLWithPath:$0) as NSURL }
guard board.writeObjects(urls) else {exit(2)}
guard NSPerformService("Upload with FreeSCP",board) else {print("Service not available");exit(3)}
Thread.sleep(forTimeInterval:1.5)
board.releaseGlobally()
print("PASS macOS service", urls.count)
