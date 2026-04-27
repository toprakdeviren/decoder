#!/usr/bin/env swift

// pdf_ocr — Extract text from image-based PDFs using Apple Vision OCR
// Usage: swift pdf_ocr.swift <input.pdf> [-o output.txt] [--lang tr,en]
//
// Requires macOS 13+ (Ventura) for best results.
// Uses the same OCR engine as Preview.app's "Live Text".

import Foundation
import PDFKit
import Vision

// MARK: - CLI Options

struct Options {
    var inputPath: String = ""
    var outputPath: String? = nil
    var languages: [String] = ["tr", "en"]  // Turkish + English by default
    var pageStart: Int = 0   // 0 = all
    var pageEnd: Int = 0     // 0 = all
    var verbose: Bool = false
    var dpi: CGFloat = 300   // render resolution
}

func printUsage(_ progName: String, to stream: UnsafeMutablePointer<FILE>) {
    fputs("""
    pdf_ocr — Vision OCR for image-based PDFs

    Usage: \(progName) <input.pdf> [options]

    Options:
      -o, --output <path>    Output file (default: stdout)
      -l, --lang <langs>     Recognition languages, comma-separated (default: tr,en)
      -p, --pages <range>    Page range, e.g. '1-5' or '3' (default: all)
      -d, --dpi <N>          Render DPI (default: 300)
      -v, --verbose          Verbose output to stderr
      -h, --help             Show this help

    Examples:
      \(progName) book.pdf
      \(progName) book.pdf -o book.txt --lang tr
      \(progName) book.pdf --pages 1-5 -v

    """, stream)
}

func parseOptions() -> Options {
    var opts = Options()
    let args = CommandLine.arguments
    let progName = (args.first as NSString?)?.lastPathComponent ?? "pdf_ocr"

    if args.count < 2 {
        printUsage(progName, to: stderr)
        exit(1)
    }

    var i = 1
    while i < args.count {
        switch args[i] {
        case "-h", "--help":
            printUsage(progName, to: stdout)
            exit(0)
        case "-o", "--output":
            i += 1; opts.outputPath = args[i]
        case "-l", "--lang":
            i += 1; opts.languages = args[i].split(separator: ",").map(String.init)
        case "-p", "--pages":
            i += 1
            let parts = args[i].split(separator: "-")
            if parts.count == 2 {
                opts.pageStart = Int(parts[0]) ?? 0
                opts.pageEnd = Int(parts[1]) ?? 0
            } else {
                opts.pageStart = Int(args[i]) ?? 0
                opts.pageEnd = opts.pageStart
            }
        case "-d", "--dpi":
            i += 1; opts.dpi = CGFloat(Double(args[i]) ?? 300)
        case "-v", "--verbose":
            opts.verbose = true
        default:
            if args[i].hasPrefix("-") {
                fputs("Error: unknown option '\(args[i])'\n", stderr)
                exit(1)
            }
            opts.inputPath = args[i]
        }
        i += 1
    }

    if opts.inputPath.isEmpty {
        fputs("Error: no input PDF specified\n", stderr)
        exit(1)
    }

    return opts
}

// MARK: - PDF Page → CGImage

func renderPage(_ page: PDFPage, dpi: CGFloat) -> CGImage? {
    let mediaBox = page.bounds(for: .mediaBox)
    let scale = dpi / 72.0
    let width = Int(mediaBox.width * scale)
    let height = Int(mediaBox.height * scale)

    let colorSpace = CGColorSpaceCreateDeviceRGB()
    guard let ctx = CGContext(
        data: nil,
        width: width,
        height: height,
        bitsPerComponent: 8,
        bytesPerRow: width * 4,
        space: colorSpace,
        bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
    ) else { return nil }

    // White background
    ctx.setFillColor(CGColor(red: 1, green: 1, blue: 1, alpha: 1))
    ctx.fill(CGRect(x: 0, y: 0, width: width, height: height))

    ctx.scaleBy(x: scale, y: scale)
    page.draw(with: .mediaBox, to: ctx)

    return ctx.makeImage()
}

// MARK: - Vision OCR

func recognizeText(in image: CGImage, languages: [String]) -> String {
    let semaphore = DispatchSemaphore(value: 0)
    var result = ""

    let request = VNRecognizeTextRequest { req, error in
        defer { semaphore.signal() }
        if let error = error {
            fputs("  OCR error: \(error.localizedDescription)\n", stderr)
            return
        }
        guard let observations = req.results as? [VNRecognizedTextObservation] else { return }

        // Sort by position: top to bottom, left to right
        let sorted = observations.sorted { a, b in
            let ay = 1.0 - a.boundingBox.origin.y
            let by = 1.0 - b.boundingBox.origin.y
            if abs(ay - by) > 0.01 { return ay < by }
            return a.boundingBox.origin.x < b.boundingBox.origin.x
        }

        let lines = sorted.compactMap { $0.topCandidates(1).first?.string }
        result = lines.joined(separator: "\n")
    }

    request.recognitionLevel = .accurate
    request.recognitionLanguages = languages
    request.usesLanguageCorrection = true

    let handler = VNImageRequestHandler(cgImage: image, options: [:])
    do {
        try handler.perform([request])
    } catch {
        fputs("  Vision error: \(error.localizedDescription)\n", stderr)
        semaphore.signal()
    }

    semaphore.wait()
    return result
}

// MARK: - Supported Languages

func printSupportedLanguages() {
    let request = VNRecognizeTextRequest()
    request.recognitionLevel = .accurate
    if let langs = try? request.supportedRecognitionLanguages() {
        fputs("Supported languages: \(langs.joined(separator: ", "))\n", stderr)
    }
}

// MARK: - Main

let opts = parseOptions()
let startTime = CFAbsoluteTimeGetCurrent()

// Open PDF
let url = URL(fileURLWithPath: opts.inputPath)
guard let document = PDFDocument(url: url) else {
    fputs("Error: cannot open '\(opts.inputPath)'\n", stderr)
    exit(1)
}

let pageCount = document.pageCount

if opts.verbose {
    fputs("Input:    \(opts.inputPath)\n", stderr)
    fputs("Pages:    \(pageCount)\n", stderr)
    fputs("DPI:      \(Int(opts.dpi))\n", stderr)
    fputs("Languages: \(opts.languages.joined(separator: ", "))\n", stderr)
    printSupportedLanguages()
    fputs("\n", stderr)
}

// Resolve page range
let pStart = opts.pageStart > 0 ? opts.pageStart - 1 : 0
let pEnd = opts.pageEnd > 0 ? min(opts.pageEnd, pageCount) : pageCount

// Process pages
var allText = ""
var totalChars = 0

for i in pStart..<pEnd {
    guard let page = document.page(at: i) else {
        fputs("  Warning: cannot load page \(i + 1)\n", stderr)
        continue
    }

    let t0 = CFAbsoluteTimeGetCurrent()

    guard let image = renderPage(page, dpi: opts.dpi) else {
        fputs("  Warning: cannot render page \(i + 1)\n", stderr)
        continue
    }

    let text = recognizeText(in: image, languages: opts.languages)
    let elapsed = (CFAbsoluteTimeGetCurrent() - t0) * 1000

    if opts.verbose {
        fputs(String(format: "  Page %d/%d: %d chars (%.0f ms)\n",
                     i + 1, pEnd, text.count, elapsed), stderr)
    } else {
        fputs(String(format: "  Page %d/%d\r", i + 1, pEnd), stderr)
    }

    totalChars += text.count

    if !allText.isEmpty && !text.isEmpty {
        allText += "\n\n"
    }
    allText += text
}

allText += "\n"

// Write output
if let outputPath = opts.outputPath {
    do {
        try allText.write(toFile: outputPath, atomically: true, encoding: .utf8)
    } catch {
        fputs("Error: cannot write to '\(outputPath)': \(error.localizedDescription)\n", stderr)
        exit(1)
    }
} else {
    print(allText, terminator: "")
}

// Stats
let totalTime = (CFAbsoluteTimeGetCurrent() - startTime) * 1000
let pagesProcessed = pEnd - pStart

if pagesProcessed > 0 {
    fputs(String(format: "\n✅ %d pages, %d chars, %.1f ms (%.0f ms/page)\n",
                 pagesProcessed, totalChars, totalTime, totalTime / Double(pagesProcessed)), stderr)
} else {
    fputs("\n⚠️  No pages processed (empty range or invalid PDF)\n", stderr)
}
