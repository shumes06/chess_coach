// chess_coach_llm - a tiny bridge between Chess_coach (C) and Apple's on-device
// Foundation Model (the ~3B parameter model behind Apple Intelligence).
//
// Apple only exposes the model through the Swift FoundationModels framework,
// so this helper runs as a child process of `chess_coach` and speaks a simple
// line protocol over stdin/stdout:
//
//   -> "READY"  or  "UNAVAILABLE <reason>"
//   <- instructions block, terminated by a line "<<<END>>>"
//   then repeatedly:
//   <- prompt block, terminated by "<<<END>>>"
//   -> reply (one line), then "<<<END>>>"
//
// Build: swiftc -O -parse-as-library llm/chess_coach_llm.swift -o chess_coach_llm
// Needs macOS 26 (Tahoe) or later with Apple Intelligence turned on.

import Foundation
#if canImport(FoundationModels)
import FoundationModels
#endif

@main
struct ChessCoachLLM {
    static func readBlock() -> String? {
        var lines: [String] = []
        while let line = readLine(strippingNewline: true) {
            if line == "<<<END>>>" { return lines.joined(separator: "\n") }
            lines.append(line)
        }
        return nil
    }

    static func emit(_ s: String) {
        let one = s.replacingOccurrences(of: "\r", with: " ")
                   .replacingOccurrences(of: "\n", with: " ")
                   .replacingOccurrences(of: "<<<END>>>", with: "")
        print(one)
        print("<<<END>>>")
        fflush(stdout)
    }

    static func main() async {
        setvbuf(stdout, nil, _IOLBF, 0)
        #if canImport(FoundationModels)
        if #available(macOS 26.0, *) {
            await run()
        } else {
            print("UNAVAILABLE Apple Intelligence needs macOS 26 (Tahoe) or later")
            fflush(stdout)
        }
        #else
        print("UNAVAILABLE chess_coach_llm was built without the FoundationModels SDK")
        fflush(stdout)
        #endif
    }

    #if canImport(FoundationModels)
    @available(macOS 26.0, *)
    static func run() async {
        let model = SystemLanguageModel.default
        switch model.availability {
        case .available:
            break
        case .unavailable(let reason):
            let why: String
            switch reason {
            case .deviceNotEligible: why = "this Mac isn't eligible for Apple Intelligence"
            case .appleIntelligenceNotEnabled: why = "Apple Intelligence is turned off in System Settings"
            case .modelNotReady: why = "the on-device model is still downloading; try again later"
            @unknown default: why = "the on-device model is unavailable"
            }
            print("UNAVAILABLE \(why)")
            fflush(stdout)
            return
        }
        print("READY")
        fflush(stdout)

        guard let instructions = readBlock() else { return }
        let options = GenerationOptions(temperature: 0.9, maximumResponseTokens: 160)

        while let prompt = readBlock() {
            // A fresh session per request keeps us far away from the model's
            // small context window; every prompt carries all the facts it needs.
            let session = LanguageModelSession(instructions: instructions)
            do {
                let response = try await session.respond(to: prompt, options: options)
                emit(response.content)
            } catch {
                emit("ERROR \(error.localizedDescription)")
            }
        }
    }
    #endif
}
