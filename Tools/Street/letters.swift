import AppKit
// Sets the letters of print.py on its picture.
let path = CommandLine.arguments[1]
let from = NSBitmapImageRep(data: try! Data(contentsOf: URL(fileURLWithPath: path)))!
let w = from.pixelsWide, h = from.pixelsHigh
let to = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: w, pixelsHigh: h, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: to)
from.draw(in: NSRect(x: 0, y: 0, width: w, height: h))
let all = try! JSONSerialization.jsonObject(with: Data(contentsOf: URL(fileURLWithPath: path + ".json"))) as! [[Any]]
func d(_ a: Any) -> CGFloat { CGFloat((a as! NSNumber).doubleValue) }
for t in all {
    let c = t[4] as! [Any], colour = NSColor(deviceRed: d(c[0]), green: d(c[1]), blue: d(c[2]), alpha: 1)
    func make(_ s: CGFloat) -> NSAttributedString { NSAttributedString(string: t[2] as! String, attributes: [.font: NSFont(name: t[5] as! String, size: s) ?? NSFont.boldSystemFont(ofSize: s), .foregroundColor: colour]) }
    var one = make(d(t[3])); let wide = d(t[6])
    if wide > 0 && one.size().width > wide { one = make(d(t[3]) * wide / one.size().width) }
    let s = one.size()
    one.draw(at: NSPoint(x: d(t[7]) > 0 ? d(t[0]) : d(t[0]) - s.width / 2, y: CGFloat(h) - d(t[1]) - s.height / 2))
}
try! to.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: path))
