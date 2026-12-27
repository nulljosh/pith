// stdin to stdout through the Swift binding: c packs, s packs smallest, d unpacks.
import Foundation

let how = CommandLine.arguments[1]
let data = FileHandle.standardInput.readDataToEndOfFile()
do {
    let out = how == "d" ? try Pith.unpack(data) : try Pith.pack(data, smallest: how == "s")
    FileHandle.standardOutput.write(out)
} catch {
    FileHandle.standardError.write(Data("\(error)\n".utf8))
    exit(1)
}
