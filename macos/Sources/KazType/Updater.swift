import Cocoa

/// Checks GitHub Releases for a newer KazType and installs it: downloads the
/// .pkg to Downloads and opens it in Installer.
final class Updater {
    static let shared = Updater()

    enum State: Equatable {
        case idle, checking, upToDate, failed
        case available(version: String, pkg: URL)
        case downloading(version: String)
    }

    private static let latestURL = URL(string: "https://api.github.com/repos/howardat/kaz-autocomplete/releases/latest")!
    private static let interval: TimeInterval = 24 * 60 * 60

    let current = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "0"
    private(set) var state = State.idle
    private var timer: Timer?

    /// Checks now and then once a day.
    func start() {
        check()
        timer = Timer.scheduledTimer(withTimeInterval: Self.interval, repeats: true) { [weak self] _ in
            self?.check()
        }
    }

    func check() {
        switch state {
        case .checking, .downloading: return
        default: break
        }
        state = .checking
        // Testing: `defaults write com.oljk.inputmethod.KazType mockUpdate /path/KazType-9.9.9.pkg`
        // offers that local .pkg as the latest release.
        if let path = UserDefaults.standard.string(forKey: "mockUpdate") {
            let pkg = URL(fileURLWithPath: path)
            let version = pkg.deletingPathExtension().lastPathComponent.replacingOccurrences(of: "KazType-", with: "")
            return finishCheck(.available(version: version, pkg: pkg))
        }
        var request = URLRequest(url: Self.latestURL)
        request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        URLSession.shared.dataTask(with: request) { data, _, _ in
            let next = data.flatMap(Self.parse) ?? .failed
            DispatchQueue.main.async { self.finishCheck(next) }
        }.resume()
    }

    func install() {
        guard case let .available(version, pkg) = state else { return }
        state = .downloading(version: version)
        URLSession.shared.downloadTask(with: pkg) { tmp, response, _ in
            var saved: URL?
            if let tmp, (response as? HTTPURLResponse).map({ $0.statusCode == 200 }) ?? true {
                let dir = FileManager.default.urls(for: .downloadsDirectory, in: .userDomainMask)[0]
                let dest = dir.appendingPathComponent(pkg.lastPathComponent)
                try? FileManager.default.removeItem(at: dest)
                if (try? FileManager.default.moveItem(at: tmp, to: dest)) != nil { saved = dest }
            }
            DispatchQueue.main.async {
                guard let saved else {
                    self.state = .available(version: version, pkg: pkg)
                    return NSLog("KazType: update download failed")
                }
                // Installer stops this process (pkg/preinstall); the new copy starts on next use.
                self.state = .idle
                NSWorkspace.shared.open(saved)
            }
        }.resume()
    }

    private func finishCheck(_ next: State) {
        if case let .available(version, _) = next, !Self.isNewer(version, than: current) {
            state = .upToDate
        } else {
            state = next
        }
    }

    /// The latest release's version and .pkg download.
    private static func parse(_ data: Data) -> State? {
        struct Release: Decodable {
            struct Asset: Decodable {
                let name: String
                let browser_download_url: URL
            }
            let tag_name: String
            let assets: [Asset]
        }
        guard let release = try? JSONDecoder().decode(Release.self, from: data),
              let pkg = release.assets.first(where: { $0.name.hasPrefix("KazType-") && $0.name.hasSuffix(".pkg") })
        else { return nil }
        let version = release.tag_name.hasPrefix("v") ? String(release.tag_name.dropFirst()) : release.tag_name
        return .available(version: version, pkg: pkg.browser_download_url)
    }

    /// Compares dotted numeric versions: 0.10.0 is newer than 0.9.1.
    static func isNewer(_ a: String, than b: String) -> Bool {
        let x = a.split(separator: ".").map { Int($0) ?? 0 }
        let y = b.split(separator: ".").map { Int($0) ?? 0 }
        for i in 0..<max(x.count, y.count) {
            let p = i < x.count ? x[i] : 0, q = i < y.count ? y[i] : 0
            if p != q { return p > q }
        }
        return false
    }
}
