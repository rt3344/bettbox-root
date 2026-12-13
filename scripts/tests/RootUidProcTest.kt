import com.appshub.bettbox.plugins.RootUidProc
import java.net.InetAddress
import kotlin.system.exitProcess

private var failures = 0

private fun ip(text: String): InetAddress = InetAddress.getByName(text)

private fun row(
    local: String,
    remote: String,
    uid: Int,
    inode: Long,
    state: String = "01",
): String =
    "  0: $local $remote $state 00000000:00000000 02:00000000 " +
        "00000000 $uid        0 $inode 1 ffff000000000000 100 0 0 10 0"

private fun expect(name: String, want: Int, got: Int) {
    if (want != got) {
        failures++
        System.err.println("FAIL $name: want $want, got $got")
    } else {
        println("ok $name")
    }
}

fun main() {
    val header =
        "  sl  local_address rem_address   st tx_queue rx_queue tr " +
            "tm->when retrnsmt   uid  timeout inode"

    // 192.168.1.5:40000, 1.1.1.1:443, 8.8.8.8:443, 9.9.9.9:443.
    val tcp = RootUidProc.parse(
        listOf(
            header,
            row("0501A8C0:9C40", "01010101:01BB", 10123, 111),
            row("0501A8C0:9C40", "08080808:01BB", 10124, 112),
            // TIME_WAIT row for the same tuple: inode 0 and uid 0.
            row("0501A8C0:9C40", "01010101:01BB", 0, 0, state = "06"),
            // Live root row on the same source, different destination.
            row("0501A8C0:9C40", "09090909:01BB", 0, 113),
            // TCP wildcard listener; must never satisfy a UDP fallback.
            row("00000000:9C45", "00000000:0000", 10130, 114, state = "0A"),
            // ::1:40003 -> ::1:443.
            row(
                "00000000000000000000000001000000:9C43",
                "00000000000000000000000001000000:01BB",
                10126,
                115,
            ),
            // ::ffff:192.168.1.5:40004 -> ::ffff:1.1.1.1:443.
            row(
                "0000000000000000FFFF00000501A8C0:9C44",
                "0000000000000000FFFF000001010101:01BB",
                10127,
                116,
            ),
            // A dead row must not replace a live UID for the same source.
            row("0501A8C0:9C47", "01010101:01BB", 0, 301),
            row("0501A8C0:9C47", "01010101:01BB", 10129, 302),
            row("0501A8C0:9C48", "01010101:01BB", 0, 0, state = "06"),
        ),
    )

    expect(
        "tcp full tuple",
        10123,
        tcp.lookup(ip("192.168.1.5"), 40000, ip("1.1.1.1"), 443, false),
    )
    expect(
        "tcp other tuple",
        10124,
        tcp.lookup(ip("192.168.1.5"), 40000, ip("8.8.8.8"), 443, false),
    )
    expect(
        "tcp TIME_WAIT row ignored",
        10123,
        tcp.lookup(ip("192.168.1.5"), 40000, ip("1.1.1.1"), 443, false),
    )
    expect(
        "tcp source fallback",
        10123,
        tcp.lookup(ip("192.168.1.5"), 40000, ip("7.7.7.7"), 443, false),
    )
    expect(
        "tcp wildcard not used",
        -1,
        tcp.lookup(ip("192.168.1.5"), 40005, ip("1.1.1.1"), 443, false),
    )
    expect(
        "tcp ipv6 tuple",
        10126,
        tcp.lookup(ip("::1"), 40003, ip("::1"), 443, false),
    )
    expect(
        "tcp v4-mapped tuple",
        10127,
        tcp.lookup(ip("192.168.1.5"), 40004, ip("1.1.1.1"), 443, false),
    )
    expect(
        "nonzero duplicate wins",
        10129,
        tcp.lookup(ip("192.168.1.5"), 40007, ip("1.1.1.1"), 443, false),
    )
    expect(
        "dead-only row ignored",
        -1,
        tcp.lookup(ip("192.168.1.5"), 40008, ip("1.1.1.1"), 443, false),
    )

    val udp = RootUidProc.parse(
        listOf(
            header,
            // 0.0.0.0:40001, the shape used by unconnected QUIC sockets.
            row("00000000:9C41", "00000000:0000", 10124, 221, state = "07"),
            // ::40002
            row(
                "00000000000000000000000000000000:9C42",
                "00000000000000000000000000000000:0000",
                10125,
                222,
                state = "07",
            ),
            // A dead row on the same wildcard port must be ignored.
            row("00000000:9C41", "00000000:0000", 0, 0, state = "07"),
            // Connected UDP keeps a concrete source tuple.
            row("0501A8C0:9C46", "01010101:01BB", 10128, 223),
            // IPv4-mapped wildcard.
            row(
                "0000000000000000FFFF000000000000:9C49",
                "0000000000000000FFFF000000000000:0000",
                10131,
                303,
                state = "07",
            ),
        ),
    )

    expect(
        "udp wildcard v4",
        10124,
        udp.lookup(ip("192.168.1.5"), 40001, ip("1.1.1.1"), 443, true),
    )
    expect(
        "udp wildcard v6",
        10125,
        udp.lookup(ip("2001:db8::5"), 40002, ip("1.1.1.1"), 443, true),
    )
    expect(
        "udp wildcard is udp-only",
        -1,
        udp.lookup(ip("192.168.1.5"), 40001, ip("1.1.1.1"), 443, false),
    )
    expect(
        "udp concrete tuple",
        10128,
        udp.lookup(ip("192.168.1.5"), 40006, ip("1.1.1.1"), 443, true),
    )
    expect(
        "udp v4-mapped wildcard",
        10131,
        udp.lookup(ip("192.168.1.5"), 40009, ip("1.1.1.1"), 443, true),
    )

    if (failures > 0) {
        System.err.println("RootUidProc: $failures check(s) failed")
        exitProcess(1)
    }
    println("RootUidProc: all checks passed")
}
