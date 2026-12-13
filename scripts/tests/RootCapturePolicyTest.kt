package com.appshub.bettbox.plugins

import kotlin.system.exitProcess

private var failures = 0
private var passed = 0

private fun expect(name: String, actual: Any?, expected: Any?) {
    if (actual == expected) {
        passed++
        return
    }
    failures++
    System.err.println("FAIL $name: expected=$expected actual=$actual")
}

fun main() {
    // Startup fallback order.
    expect(
        "default order",
        RootCapturePolicy.attemptOrder(null),
        listOf("tun2socks", "tun", "redir"),
    )
    expect(
        "preferred first",
        RootCapturePolicy.attemptOrder("tun"),
        listOf("tun", "tun2socks", "redir"),
    )
    expect(
        "preferred duplicate",
        RootCapturePolicy.attemptOrder("tun2socks"),
        listOf("tun2socks", "tun", "redir"),
    )
    expect(
        "unknown preference still attempted",
        RootCapturePolicy.attemptOrder("bogus"),
        listOf("bogus", "tun2socks", "tun", "redir"),
    )

    // Effective backend tracking: a successful fallback must replace the
    // failed preference, otherwise UID lookup and later reloads use the
    // wrong capture path.
    expect(
        "fallback remembered",
        RootCapturePolicy.effectiveBackend("tun", "tun2socks"),
        "tun2socks",
    )
    expect(
        "requested kept when nothing started",
        RootCapturePolicy.effectiveBackend("hybrid", null),
        "hybrid",
    )
    expect(
        "unknown values fall back",
        RootCapturePolicy.effectiveBackend("bogus", "bogus"),
        "tun2socks",
    )
    expect(
        "null values fall back",
        RootCapturePolicy.effectiveBackend(null, null),
        "tun2socks",
    )

    // Network-aware backend choice: pure REDIRECT needs IPv4, TUN2SOCKS
    // carries IPv6-only networks.
    expect(
        "redir falls back on IPv6-only",
        RootCapturePolicy.preferredForNetwork("redir", false, true),
        "tun2socks",
    )
    expect(
        "redir kept on dual stack",
        RootCapturePolicy.preferredForNetwork("redir", true, true),
        "redir",
    )
    expect(
        "redir kept on IPv4-only",
        RootCapturePolicy.preferredForNetwork("redir", true, false),
        "redir",
    )
    expect(
        "redir kept when families unknown",
        RootCapturePolicy.preferredForNetwork("redir", false, false),
        "redir",
    )
    expect(
        "hybrid carries IPv6-only",
        RootCapturePolicy.preferredForNetwork("hybrid", false, true),
        "hybrid",
    )
    expect(
        "tun carries IPv6-only",
        RootCapturePolicy.preferredForNetwork("tun", false, true),
        "tun",
    )
    expect(
        "tproxy carries IPv6-only",
        RootCapturePolicy.preferredForNetwork("tproxy", false, true),
        "tproxy",
    )
    expect(
        "default carries IPv6-only",
        RootCapturePolicy.preferredForNetwork(null, false, true),
        "tun2socks",
    )
    expect(
        "unknown falls back on IPv6-only",
        RootCapturePolicy.preferredForNetwork("bogus", false, true),
        "tun2socks",
    )

    // Live reload gating.
    expect(
        "reload when running and changed",
        RootCapturePolicy.reloadPlan(true, true, "tun", true),
        RootCapturePolicy.Reload(true, "tun"),
    )
    expect(
        "no reload when unchanged",
        RootCapturePolicy.reloadPlan(true, true, "tun", false),
        RootCapturePolicy.Reload(false, "tun"),
    )
    expect(
        "no reload when stopped",
        RootCapturePolicy.reloadPlan(false, true, "redir", true),
        RootCapturePolicy.Reload(false, "redir"),
    )
    expect(
        "no reload outside root mode",
        RootCapturePolicy.reloadPlan(true, false, "tun", true),
        RootCapturePolicy.Reload(false, "tun"),
    )
    expect(
        "reload uses effective backend",
        RootCapturePolicy.reloadPlan(true, true, "bogus", true),
        RootCapturePolicy.Reload(true, "tun2socks"),
    )
    expect(
        "reload defaults missing backend",
        RootCapturePolicy.reloadPlan(true, true, null, true),
        RootCapturePolicy.Reload(true, "tun2socks"),
    )

    println("RootCapturePolicyTest: $passed passed, $failures failed")
    if (failures > 0) exitProcess(1)
}
