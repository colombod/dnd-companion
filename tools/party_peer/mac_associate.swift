// The caller supplies the private ticket via stdin. Never print credentials.
import Foundation
import CoreWLAN

struct Network: Decodable { let ssid: String; let password: String }
do {
    let ticket = try JSONDecoder().decode(Network.self, from: FileHandle.standardInput.readDataToEndOfFile())
    guard let wifi = CWWiFiClient.shared().interface(), let name = wifi.interfaceName else {
        throw NSError(domain: "No Wi-Fi interface", code: 1)
    }
    do {
        let matches = try wifi.scanForNetworks(withSSID: Data(ticket.ssid.utf8))
        guard let target = matches.max(by: { $0.rssiValue < $1.rssiValue }) else {
            throw NSError(domain: "Party network not found", code: 2)
        }
        try wifi.associate(to: target, password: ticket.password)
    } catch {
        // Some macOS configurations allow discovery but decline CoreWLAN association.
        // networksetup can select the same private SSID under the user's Wi-Fi settings.
        let command = Process()
        command.executableURL = URL(fileURLWithPath: "/usr/sbin/networksetup")
        command.arguments = ["-setairportnetwork", name, ticket.ssid, ticket.password]
        command.standardOutput = FileHandle.nullDevice
        command.standardError = FileHandle.nullDevice
        try command.run()
        command.waitUntilExit()
        if command.terminationStatus != 0 { throw error }
    }
} catch {
    FileHandle.standardError.write(Data("Wi-Fi association failed (code \(error._code)).\n".utf8))
    exit(1)
}
