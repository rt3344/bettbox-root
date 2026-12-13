import com.appshub.bettbox.plugins.TetherClients

/**
 * Host regression for the `ip neigh show` parser used by the tether client
 * picker. Runs against the real TetherClients.kt with kotlinc; no Android
 * classes are involved.
 */
private var failures = 0

private fun check(name: String, condition: Boolean, detail: String = "") {
    if (!condition) {
        failures++
        System.err.println("FAIL [$name] $detail")
    }
}

private fun expect(name: String, actual: Any?, expected: Any?) {
    check(name, actual == expected, "got $actual want $expected")
}

fun main() {
    val sample = """
        192.168.43.100 dev ap0 lladdr 02:11:22:33:44:55 REACHABLE
        192.168.43.101 dev ap1 lladdr 02:11:22:33:44:66 STALE
        192.168.43.102 dev swlan0 lladdr 02:11:22:33:44:77 DELAY
        192.168.43.110 dev softap0 lladdr 02:11:22:33:44:88 PROBE
        192.168.43.111 dev rndis0 lladdr 02:11:22:33:44:99 REACHABLE
        192.168.43.112 dev usb0 lladdr 02:11:22:33:44:AA REACHABLE
        192.168.43.113 dev ncm0 lladdr 02:11:22:33:44:BB REACHABLE
        10.0.0.2 dev bt-pan lladdr 02:11:22:33:44:CC REACHABLE
        192.168.1.2 dev wlan0 lladdr 02:11:22:33:44:DD REACHABLE
        192.168.1.3 dev eth0 lladdr 02:11:22:33:44:EE REACHABLE
        10.0.0.3 dev bt-pan0 lladdr 02:11:22:33:44:FF REACHABLE
    """.trimIndent()

    val clients = TetherClients.parse(sample)
    expect("tether-iface-count", clients.size, 8)
    expect(
        "first-entry",
        clients.first(),
        com.appshub.bettbox.plugins.TetherClient(
            "192.168.43.100",
            "02:11:22:33:44:55",
            "ap0",
            "REACHABLE",
        ),
    )
    expect(
        "uppercase-mac",
        clients.first { it.ip == "192.168.43.112" }.mac,
        "02:11:22:33:44:aa",
    )
    check(
        "non-tether-excluded",
        clients.none { it.iface == "wlan0" || it.iface == "eth0" || it.iface == "bt-pan0" },
    )

    val v6 = TetherClients.parse(
        """
            fe80::abcd dev ap0 lladdr 02:11:22:33:44:55 router STALE
            2001:db8::1 dev ap0 lladdr 02:11:22:33:44:55 REACHABLE
        """.trimIndent(),
    )
    expect("ipv6-count", v6.size, 2)
    expect("ipv6-state", v6.first().state, "router STALE")
    expect("ipv6-same-mac", v6[1].mac, "02:11:22:33:44:55")

    val incomplete = TetherClients.parse(
        """
            192.168.43.9 dev ap0 FAILED
            192.168.43.10 dev ap0 lladdr 02:11:22:33:44:5 REACHABLE
            192.168.43.11 dev ap0 lladdr zz:11:22:33:44:55 REACHABLE
            garbled
        """.trimIndent(),
    )
    expect("incomplete-empty", incomplete.size, 0)

    val duplicate = TetherClients.parse(
        """
            192.168.43.100 dev ap0 lladdr 02:11:22:33:44:55 REACHABLE
            192.168.43.100 dev ap0 lladdr 02:11:22:33:44:55 REACHABLE
        """.trimIndent(),
    )
    expect("dedup", duplicate.size, 1)

    check("iface-ap", TetherClients.isTetherInterface("ap0"))
    check("iface-ap-short", TetherClients.isTetherInterface("ap"))
    check("iface-softap", TetherClients.isTetherInterface("softap0"))
    check("iface-bt-exact", TetherClients.isTetherInterface("bt-pan"))
    check("iface-bt-suffix", !TetherClients.isTetherInterface("bt-pan0"))
    check("iface-wlan", !TetherClients.isTetherInterface("wlan0"))
    check("iface-case", !TetherClients.isTetherInterface("USB0"))

    val crowded = buildString {
        for (i in 1..70) {
            append("10.0.1.$i dev ap0 lladdr 02:00:00:00:")
            append("%02x:%02x".format(i / 256, i % 256))
            append(" REACHABLE\n")
        }
    }
    expect("max-results", TetherClients.parse(crowded).size, TetherClients.MAX_RESULTS)

    if (failures > 0) {
        System.err.println("TetherClientsTest: $failures failed")
        kotlin.system.exitProcess(1)
    }
    println("TetherClientsTest: all checks passed")
}
