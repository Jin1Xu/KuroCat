// Trackpad component render check: draws the pad in several poses without launching the app.
// Compile like scripts/check-skins.sh does (renderer copied with CatSettings → RenderSettings, CatPhysics
// copied without `private(set) `), then run:  check <outputDir> [<cat.kurocat> <keyboard.kurokb>]
import AppKit
import CoreGraphics

final class RenderSettings {
    static let shared = RenderSettings()
    var coatTheme = CatCoatTheme.classicBlack
    var eyeTheme = EyeColorTheme.neonChartreuse
    var keyboardTheme = KeyboardTheme.classicMilk
    var keyboardSkin: KeyboardSkinSpec?
    var activeKeyboardSkin: KeyboardSkinSpec { keyboardSkin ?? KeyboardSkinSpec.builtIn(keyboardTheme) }
    var showKeyLegends = false
    var overrideSkin: SkinSpec?
    var activeSkin: SkinSpec { overrideSkin ?? SkinSpec.builtIn(coatTheme) }
    let showKeyBadges = false
    let keyboardMarquee = false
    var showsKeyboardMarquee: Bool { keyboardMarquee && obsCaptureMode != 2 }
    let obsCaptureMode = 0
    let flipHorizontal = false
    let rotationDeg: CGFloat = 0
    let whiteOutline = true
    let overrideSkinIris = false
    let isEditMode = false
    let isEnglish = false
    let scale: CGFloat = 1.0
}

let arguments = CommandLine.arguments
let output = URL(fileURLWithPath: arguments[1])
try! FileManager.default.createDirectory(at: output, withIntermediateDirectories: true)
if arguments.count > 2, let data = try? Data(contentsOf: URL(fileURLWithPath: arguments[2])) {
    RenderSettings.shared.overrideSkin = try? SkinSpec.parse(data)
}
if arguments.count > 3, let data = try? Data(contentsOf: URL(fileURLWithPath: arguments[3])) {
    RenderSettings.shared.keyboardSkin = try? KeyboardSkinSpec.parse(data)
}

/// Desk pose with the left paw on the pad's touch point and the right paw typing.
func pose(_ trackpad: Bool, touch: CGPoint = CGPoint(x: 55, y: 262)) -> CatPhysics {
    let p = CatPhysics()
    p.isTrackpadActive = trackpad
    p.trackpadNib.x.value = touch.x; p.trackpadNib.y.value = touch.y
    p.leftPaw.x.value = touch.x + 2; p.leftPaw.y.value = touch.y - 3; p.leftPawOnMouse = true
    p.rightPaw.x.value = 240; p.rightPaw.y.value = 268; p.rightPawTyping = true
    return p
}

func render(_ p: CatPhysics) -> CGContext {
    let ctx = CGContext(data: nil, width: 720, height: 640, bitsPerComponent: 8, bytesPerRow: 720 * 4,
                        space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    ctx.translateBy(x: 0, y: 640); ctx.scaleBy(x: 2, y: -2)
    CurrentRenderer.draw(in: ctx, physics: p, showPermissionPill: false)
    return ctx
}

func pixels(_ c: CGContext) -> [UInt8] {
    Array(UnsafeBufferPointer(start: c.data!.assumingMemoryBound(to: UInt8.self), count: 720 * 640 * 4))
}
func save(_ c: CGContext, _ name: String) {
    let rep = NSBitmapImageRep(cgImage: c.makeImage()!)
    try! rep.representation(using: .png, properties: [:])!.write(to: output.appendingPathComponent(name))
}

/// Count of differing pixels inside a canvas rect (logical 360×320 coordinates).
func changedPixels(_ a: [UInt8], _ b: [UInt8], in rect: CGRect) -> Int {
    var count = 0
    for y in Int(rect.minY) * 2..<Int(rect.maxY) * 2 {
        for x in Int(rect.minX) * 2..<Int(rect.maxX) * 2 {
            let i = (y * 720 + x) * 4
            if a[i] != b[i] || a[i + 1] != b[i + 1] || a[i + 2] != b[i + 2] || a[i + 3] != b[i + 3] { count += 1 }
        }
    }
    return count
}

// Geometry: the pad is tilted clockwise and stays clear of the keyboard's left edge (x ≥ 103).
let backLeft = CatPhysics.trackpadQuadPoint(u: 0, v: 0)
let backRight = CatPhysics.trackpadQuadPoint(u: 1, v: 0)
precondition(backRight.y - backLeft.y > 20, "Trackpad is not tilted clockwise")
precondition(backRight.x < 103, "Trackpad overlaps the keyboard")

// The pad is the cat's, seen from across the desk: the pointer moving right moves the touch point left,
// and the pointer moving up moves it toward the viewer (the pad's near edge).
let left = CatPhysics.trackpadTouch(screenX: 0, fromTop: 0.5)
let right = CatPhysics.trackpadTouch(screenX: 1, fromTop: 0.5)
precondition(right.x < left.x - 40, "Pointer right must move the touch point left")
let top = CatPhysics.trackpadTouch(screenX: 0.5, fromTop: 0)
let bottom = CatPhysics.trackpadTouch(screenX: 0.5, fromTop: 1)
precondition(top.y > bottom.y + 30, "Pointer up must move the touch point toward the viewer")

// The tilted pad covers roughly x 9…100, y 227…298 on the canvas.
let padRect = CGRect(x: 8, y: 226, width: 94, height: 74)
let wholeCanvas = CGRect(x: 0, y: 0, width: 360, height: 320)

var p = pose(true)
let idle = pixels(render(p)); save(render(p), "trackpad-idle.png")

// A real trackpad shows nothing when clicked: the whole frame must stay pixel-identical.
p = pose(true); p.mousePressLeft.value = 1
precondition(changedPixels(idle, pixels(render(p)), in: wholeCanvas) == 0, "Left click changes the frame")
p = pose(true); p.mousePressRight.value = 1; p.mousePressMiddle.value = 1
precondition(changedPixels(idle, pixels(render(p)), in: wholeCanvas) == 0, "Right / middle click changes the frame")

// The paw follows the pointer's position on the glass.
let nearLeft = CatPhysics.trackpadQuadPoint(u: 0.2, v: 0.75)
let nearRight = CatPhysics.trackpadQuadPoint(u: 0.8, v: 0.25)
let touchLeft = pixels(render(pose(true, touch: nearLeft))); save(render(pose(true, touch: nearLeft)), "trackpad-touch-left.png")
let touchRight = pixels(render(pose(true, touch: nearRight))); save(render(pose(true, touch: nearRight)), "trackpad-touch-right.png")
precondition(changedPixels(touchLeft, touchRight, in: padRect) > 300, "Paw does not follow the touch point")

// Scruff carry: the lifted left paw brings the pad along with the keyboard instead of the mouse.
p = pose(true); p.scruffDrag.value = 1; p.scruffSwing.value = 0.25
let liftPad = pixels(render(p)); save(render(p), "trackpad-lift.png")
var liftedMouse = pose(false); liftedMouse.scruffDrag.value = 1; liftedMouse.scruffSwing.value = 0.25
precondition(changedPixels(liftPad, pixels(render(liftedMouse)), in: wholeCanvas) > 400, "Lifted cat does not carry the trackpad")

let mouse = pixels(render(pose(false))); save(render(pose(false)), "mouse-reference.png")
precondition(mouse.filter { $0 != 0 }.count > 10000, "Empty render")
precondition(changedPixels(idle, mouse, in: padRect) > 400, "Trackpad did not replace the mouse")
print("PASS: trackpad replaces the mouse, never changes on clicks, follows the pointer and is carried when lifted; wrote 5 frames to \(output.path)")
