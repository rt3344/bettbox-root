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

    // A cold start must not hide a failure behind a different backend.
    // Fallback is reserved for smart resume and watchdog recovery.
    expect(
        "cold start stays on the selected backend",
        RootCapturePolicy.startupOrder("tun", false),
        listOf("tun"),
    )
    expect(
        "cold start uses the default backend",
        RootCapturePolicy.startupOrder(null, false),
        listOf("tun2socks"),
    )
    expect(
        "cold start normalizes an unknown backend",
        RootCapturePolicy.startupOrder("bogus", false),
        listOf("tun2socks"),
    )
    expect(
        "smart resume keeps the fallback order",
        RootCapturePolicy.startupOrder("tun", true),
        listOf("tun", "tun2socks", "redir"),
    )

    // Recovery after the live helper exited: retry the requested backend
    // once, then fall back, and never loop over a backend already tried.
    expect(
        "recovery retries the requested backend first",
        RootCapturePolicy.recoveryOrder("tproxy", emptySet()),
        listOf("tproxy", "tun2socks", "tun", "redir"),
    )
    expect(
        "recovery skips a backend already tried",
        RootCapturePolicy.recoveryOrder("tproxy", setOf("tproxy")),
        listOf("tun2socks", "tun", "redir"),
    )
    expect(
        "recovery default order",
        RootCapturePolicy.recoveryOrder(null, setOf("tun2socks")),
        listOf("tun", "redir"),
    )
    expect(
        "recovery keeps an unknown preference first",
        RootCapturePolicy.recoveryOrder("bogus", emptySet()),
        listOf("bogus", "tun2socks", "tun", "redir"),
    )
    expect(
        "recovery stops when everything was tried",
        RootCapturePolicy.recoveryOrder(
            "hybrid",
            setOf("hybrid", "tun2socks", "tun", "redir"),
        ),
        emptyList<String>(),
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

    // Network-aware backend choice: REDIRECT, TPROXY and hybrid rely on an
    // IPv4 retry for TCP; TUN2SOCKS carries IPv6-only networks.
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
        "hybrid falls back on IPv6-only",
        RootCapturePolicy.preferredForNetwork("hybrid", false, true),
        "tun2socks",
    )
    expect(
        "hybrid kept on dual stack",
        RootCapturePolicy.preferredForNetwork("hybrid", true, true),
        "hybrid",
    )
    expect(
        "hybrid kept when families unknown",
        RootCapturePolicy.preferredForNetwork("hybrid", false, false),
        "hybrid",
    )
    expect(
        "tun carries IPv6-only",
        RootCapturePolicy.preferredForNetwork("tun", false, true),
        "tun",
    )
    expect(
        "tproxy falls back on IPv6-only",
        RootCapturePolicy.preferredForNetwork("tproxy", false, true),
        "tun2socks",
    )
    expect(
        "tproxy kept on dual stack",
        RootCapturePolicy.preferredForNetwork("tproxy", true, true),
        "tproxy",
    )
    expect(
        "tproxy kept on IPv4-only",
        RootCapturePolicy.preferredForNetwork("tproxy", true, false),
        "tproxy",
    )
    expect(
        "tproxy kept when families unknown",
        RootCapturePolicy.preferredForNetwork("tproxy", false, false),
        "tproxy",
    )
    expect(
        "bpf2socks carries IPv6-only",
        RootCapturePolicy.preferredForNetwork("bpf2socks", false, true),
        "bpf2socks",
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

    // Which backends need IPv4 for TCP. This is the single source of truth
    // shared by the startup choice and the live network-change re-check.
    for (backend in listOf("redir", "tproxy", "hybrid")) {
        expect(
            "$backend requires IPv4 for TCP",
            RootCapturePolicy.requiresIpv4ForTcp(backend),
            true,
        )
    }
    for (backend in listOf("tun2socks", "tun", "bpf2socks", "bogus", null)) {
        expect(
            "${backend ?: "null"} does not require IPv4 for TCP",
            RootCapturePolicy.requiresIpv4ForTcp(backend),
            false,
        )
    }

    // Which backends attribute through the root /proc/net resolver. TUN,
    // REDIRECT, hybrid's TCP half and TPROXY's IPv4 TCP half keep the
    // original client tuple; helper-relayed backends carry the UID in the
    // SOCKS5 username instead.
    for (backend in listOf("tun", "redir", "tproxy", "hybrid")) {
        expect(
            "$backend needs the UID resolver",
            RootCapturePolicy.needsUidResolver(backend),
            true,
        )
    }
    for (backend in listOf("tun2socks", "bpf2socks", "bogus", null)) {
        expect(
            "${backend ?: "null"} does not need the UID resolver",
            RootCapturePolicy.needsUidResolver(backend),
            false,
        )
    }

    // Default-network changes: a live REDIRECT, TPROXY or hybrid capture
    // needs an automatic swap when there is IPv6 but no IPv4.
    expect(
        "network change adapts live redir",
        RootCapturePolicy.networkChangeTarget(true, true, "redir", false, true),
        "tun2socks",
    )
    expect(
        "network change ignored when stopped",
        RootCapturePolicy.networkChangeTarget(false, true, "redir", false, true),
        null,
    )
    expect(
        "network change ignored outside root",
        RootCapturePolicy.networkChangeTarget(true, false, "redir", false, true),
        null,
    )
    expect(
        "network change keeps redir on dual stack",
        RootCapturePolicy.networkChangeTarget(true, true, "redir", true, true),
        null,
    )
    expect(
        "network change keeps redir on IPv4-only",
        RootCapturePolicy.networkChangeTarget(true, true, "redir", true, false),
        null,
    )
    expect(
        "network change keeps redir while families unknown",
        RootCapturePolicy.networkChangeTarget(true, true, "redir", false, false),
        null,
    )
    expect(
        "network change adapts live tproxy",
        RootCapturePolicy.networkChangeTarget(true, true, "tproxy", false, true),
        "tun2socks",
    )
    expect(
        "network change adapts live hybrid",
        RootCapturePolicy.networkChangeTarget(true, true, "hybrid", false, true),
        "tun2socks",
    )
    expect(
        "network change keeps tproxy on dual stack",
        RootCapturePolicy.networkChangeTarget(true, true, "tproxy", true, true),
        null,
    )
    expect(
        "network change keeps hybrid on IPv4-only",
        RootCapturePolicy.networkChangeTarget(true, true, "hybrid", true, false),
        null,
    )
    expect(
        "network change keeps tun2socks",
        RootCapturePolicy.networkChangeTarget(true, true, "tun2socks", false, true),
        null,
    )
    expect(
        "network change defaults missing backend",
        RootCapturePolicy.networkChangeTarget(true, true, null, false, true),
        null,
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

    // Tether-helper watchdog: only a helper the user asked for is restarted,
    // only while the local capture is alive, and never more often than the
    // cooldown. Everything else is the main watchdog's job.
    expect(
        "tether recovery after the helper exited",
        RootCapturePolicy.tetherNeedsRecovery(
            rootMode = true,
            tetherEnabled = true,
            localCaptureAlive = true,
            tetherAlive = false,
            sinceLastAttemptMs = RootCapturePolicy.TETHER_RETRY_COOLDOWN_MS,
        ),
        true,
    )
    expect(
        "tether recovery skips a live helper",
        RootCapturePolicy.tetherNeedsRecovery(true, true, true, true, 600_000L),
        false,
    )
    expect(
        "tether recovery skips a disabled preference",
        RootCapturePolicy.tetherNeedsRecovery(true, false, true, false, 600_000L),
        false,
    )
    expect(
        "tether recovery skips non-root mode",
        RootCapturePolicy.tetherNeedsRecovery(false, true, true, false, 600_000L),
        false,
    )
    expect(
        "tether recovery leaves a dead local capture to the main watchdog",
        RootCapturePolicy.tetherNeedsRecovery(true, true, false, false, 600_000L),
        false,
    )
    expect(
        "tether recovery honours the restart cooldown",
        RootCapturePolicy.tetherNeedsRecovery(
            true,
            true,
            true,
            false,
            RootCapturePolicy.TETHER_RETRY_COOLDOWN_MS - 1,
        ),
        false,
    )
    expect(
        "tether recovery accepts a shorter cooldown",
        RootCapturePolicy.tetherNeedsRecovery(
            true,
            true,
            true,
            false,
            sinceLastAttemptMs = 15,
            retryCooldownMs = 10,
        ),
        true,
    )

    // Effective access-control model: mirrors what RootAccess.build installs
    // into the helper, so presentation-only edits and inactive-list edits do
    // not tear down a live capture.
    expect(
        "disabled access captures everything",
        RootCapturePolicy.effectiveAccess(
            enable = false,
            acceptSelected = true,
            acceptList = listOf("com.example.a"),
            rejectList = listOf("com.example.b"),
        ),
        RootCapturePolicy.EffectiveAccess(
            RootCapturePolicy.AccessMode.ALL,
            emptyList(),
        ),
    )
    expect(
        "allow selection uses only the accept list",
        RootCapturePolicy.effectiveAccess(
            enable = true,
            acceptSelected = true,
            acceptList = listOf("com.example.a", "com.example.b"),
            rejectList = listOf("com.example.c"),
        ),
        RootCapturePolicy.EffectiveAccess(
            RootCapturePolicy.AccessMode.ALLOW,
            listOf("com.example.a", "com.example.b"),
        ),
    )
    expect(
        "deny selection uses only the reject list",
        RootCapturePolicy.effectiveAccess(
            enable = true,
            acceptSelected = false,
            acceptList = listOf("com.example.a"),
            rejectList = listOf("com.example.c", "com.example.d"),
        ),
        RootCapturePolicy.EffectiveAccess(
            RootCapturePolicy.AccessMode.DENY,
            listOf("com.example.c", "com.example.d"),
        ),
    )
    expect(
        "same effective selection ignores inactive list and mode when disabled",
        RootCapturePolicy.sameEffectiveAccess(
            aEnable = false,
            aAcceptSelected = true,
            aAcceptList = listOf("com.example.a"),
            aRejectList = listOf("com.example.b"),
            bEnable = false,
            bAcceptSelected = false,
            bAcceptList = listOf("com.example.c"),
            bRejectList = emptyList(),
        ),
        true,
    )
    expect(
        "same effective selection ignores the inactive list",
        RootCapturePolicy.sameEffectiveAccess(
            true,
            true,
            listOf("com.example.a"),
            listOf("com.example.b"),
            true,
            true,
            listOf("com.example.a"),
            listOf("com.example.c"),
        ),
        true,
    )
    expect(
        "same effective selection recognizes mode changes",
        RootCapturePolicy.sameEffectiveAccess(
            true,
            true,
            listOf("com.example.a"),
            emptyList(),
            true,
            false,
            emptyList(),
            listOf("com.example.a"),
        ),
        false,
    )
    expect(
        "same effective selection checks list order",
        RootCapturePolicy.sameEffectiveAccess(
            true,
            true,
            listOf("com.example.a", "com.example.b"),
            emptyList(),
            true,
            true,
            listOf("com.example.b", "com.example.a"),
            emptyList(),
        ),
        false,
    )
    expect(
        "same effective selection checks enable",
        RootCapturePolicy.sameEffectiveAccess(
            false,
            true,
            listOf("com.example.a"),
            emptyList(),
            true,
            true,
            listOf("com.example.a"),
            emptyList(),
        ),
        false,
    )

    // Service classes and mode transitions that need a full teardown.
    expect(
        "system proxy binds VpnService",
        RootCapturePolicy.serviceKind(enable = true, rootMode = false),
        RootCapturePolicy.ServiceKind.VPN,
    )
    expect(
        "root capture binds core service",
        RootCapturePolicy.serviceKind(enable = true, rootMode = true),
        RootCapturePolicy.ServiceKind.CORE,
    )
    expect(
        "disabled proxy binds core service",
        RootCapturePolicy.serviceKind(enable = false, rootMode = false),
        RootCapturePolicy.ServiceKind.CORE,
    )
    expect(
        "first start needs no transition teardown",
        RootCapturePolicy.transitionNeedsTeardown(null, null, true, true),
        false,
    )
    expect(
        "same transport mode keeps the live service",
        RootCapturePolicy.transitionNeedsTeardown(true, false, true, false),
        false,
    )
    expect(
        "switching root mode needs a full teardown",
        RootCapturePolicy.transitionNeedsTeardown(true, false, true, true),
        true,
    )
    expect(
        "changing enable needs a full teardown",
        RootCapturePolicy.transitionNeedsTeardown(true, true, false, true),
        true,
    )
    for (backend in listOf("tun2socks", "tun", "redir", "tproxy", "hybrid", "bpf2socks")) {
        expect(
            "$backend is a known backend",
            RootCapturePolicy.isKnownBackend(backend),
            true,
        )
    }
    expect(
        "null backend is not an explicit known backend",
        RootCapturePolicy.isKnownBackend(null),
        false,
    )
    expect(
        "unknown backend is rejected",
        RootCapturePolicy.isKnownBackend("bogus"),
        false,
    )

    println("RootCapturePolicyTest: $passed passed, $failures failed")
    if (failures > 0) exitProcess(1)
}
