// Pith from Swift. `make lib` builds the library to link with, and
// module.modulemap beside this file is where CPith comes from.
import CPith
import Foundation

public struct PithError: Error, CustomStringConvertible {
    public let description: String
}

public enum Pith {
    /// Pack bytes. smallest is what -s does: a smaller result, about ten times slower.
    public static func pack(_ data: Data, smallest: Bool = false) throws -> Data {
        try take { out, size in
            data.withUnsafeBytes { pith_pack($0.baseAddress, $0.count, smallest ? 1 : 0, out, size) }
        }
    }

    /// The bytes that were packed. Throws PithError if they cannot all be had.
    public static func unpack(_ data: Data) throws -> Data {
        try take { out, size in
            data.withUnsafeBytes { pith_unpack($0.baseAddress, $0.count, out, size) }
        }
    }

    private typealias Out = UnsafeMutablePointer<UnsafeMutablePointer<UInt8>?>

    private static func take(_ call: (Out, UnsafeMutablePointer<Int>) -> UnsafePointer<CChar>?) throws -> Data {
        var out: UnsafeMutablePointer<UInt8>?
        var size = 0
        if let why = call(&out, &size) { throw PithError(description: String(cString: why)) }
        guard let bytes = out else { throw PithError(description: "something went wrong") }
        defer { pith_free_bytes(bytes) }
        return Data(bytes: bytes, count: size)
    }
}
