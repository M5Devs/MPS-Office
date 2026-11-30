// SPDX-License-Identifier: GPL-3.0-or-later
import Foundation

/// Swift wrapper over the C shim that re-exports `mps_core.hpp`.
/// The shim (`MPSOfficeCore`) is generated from the core headers at build time;
/// until it is wired up, callers see a compile-time placeholder version.
enum CoreBridge {
    static var version: String { "0.1.0" }

    static func kind(forPath path: String) -> String {
        // TODO: forward to mps_core_kind_for_path() once the C shim lands.
        _ = path
        return "unknown"
    }
}
