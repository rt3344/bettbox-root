import com.appshub.bettbox.plugins.RootAccessRanges

/**
 * Host regression for root-mode access control range arithmetic.
 *
 * Run by scripts/test-root-access.sh together with the real
 * RootAccessRanges.kt; no Android classes are involved.
 */
private var failures = 0

private fun check(name: String, condition: Boolean, detail: String = "") {
    if (!condition) {
        failures++
        System.err.println("FAIL [$name] $detail")
    }
}

private fun ranges(value: List<LongRange>): List<Pair<Long, Long>> =
    value.map { it.first to it.last }

private fun expect(name: String, actual: List<LongRange>, expected: List<Pair<Long, Long>>) {
    check(name, ranges(actual) == expected, "got ${ranges(actual)} want $expected")
}

fun main() {
    val appUid = 10_123L
    val max = RootAccessRanges.MAX_UID

    expect(
        "all-excludes-app",
        RootAccessRanges.capture(RootAccessRanges.Mode.ALL, emptyList(), appUid),
        listOf(1L to appUid - 1, appUid + 1 to max),
    )

    expect(
        "allow-merges",
        RootAccessRanges.capture(
            RootAccessRanges.Mode.ALLOW,
            listOf(10_101, 10_102, 10_103, 10_105, 10_103),
            appUid,
        ),
        listOf(10_101L to 10_103L, 10_105L to 10_105L),
    )

    expect(
        "allow-empty",
        RootAccessRanges.capture(RootAccessRanges.Mode.ALLOW, emptyList(), appUid),
        emptyList(),
    )

    expect(
        "allow-removes-app",
        RootAccessRanges.capture(
            RootAccessRanges.Mode.ALLOW,
            listOf(10_101, appUid, 10_103),
            appUid,
        ),
        listOf(10_101L to 10_101L, 10_103L to 10_103L),
    )

    expect(
        "deny-complements",
        RootAccessRanges.capture(
            RootAccessRanges.Mode.DENY,
            listOf(10_101, 10_102, appUid, max),
            appUid,
        ),
        listOf(
            1L to 10_100L,
            10_103L to appUid - 1,
            appUid + 1 to max - 1,
        ),
    )

    expect(
        "deny-empty-only-excludes-app",
        RootAccessRanges.capture(RootAccessRanges.Mode.DENY, emptyList(), appUid),
        listOf(1L to appUid - 1, appUid + 1 to max),
    )

    expect(
        "filters-invalid-uids",
        RootAccessRanges.capture(
            RootAccessRanges.Mode.ALLOW,
            listOf(0, -5, 10_101, max + 1, 10_102),
            appUid,
        ),
        listOf(10_101L to 10_102L),
    )

    expect(
        "merge-adjacent-and-singletons",
        RootAccessRanges.merge(listOf(5, 6, 7, 9, 11, 12)),
        listOf(5L to 7L, 9L to 9L, 11L to 12L),
    )

    expect(
        "complement-of-empty",
        RootAccessRanges.complement(emptyList()),
        listOf(1L to max),
    )

    expect(
        "complement-of-edges",
        RootAccessRanges.complement(listOf(1, max)),
        listOf(2L to max - 1),
    )

    check(
        "format",
        RootAccessRanges.format(10_101L..10_103L) == "10101-10103",
        RootAccessRanges.format(10_101L..10_103L),
    )

    check(
        "bpf-policy-modes",
        RootAccessRanges.Mode.DENY.policyMode == 0 &&
            RootAccessRanges.Mode.ALLOW.policyMode == 1 &&
            RootAccessRanges.Mode.ALL.policyMode == 2,
        "mode values must match bpf2socks",
    )

    if (failures > 0) {
        System.err.println("RootAccessRangesTest: $failures failure(s)")
        kotlin.system.exitProcess(1)
    }
    println("RootAccessRangesTest: all checks passed")
}
