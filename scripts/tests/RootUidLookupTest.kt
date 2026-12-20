import com.appshub.bettbox.plugins.RootUidLookup
import com.appshub.bettbox.plugins.RootUidProc
import java.net.InetAddress
import java.net.InetSocketAddress
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger
import java.util.concurrent.atomic.AtomicLong
import kotlin.concurrent.thread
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

private fun row(
    local: String,
    remote: String,
    uid: Int,
    inode: Long,
    state: String = "01",
): String =
    "  0: $local $remote $state 00000000:00000000 02:00000000 " +
        "00000000 $uid        0 $inode 1 ffff000000000000 100 0 0 10 0"

private fun source(): InetSocketAddress =
    InetSocketAddress(InetAddress.getByName("10.0.0.1"), 40000)

private fun target(): InetSocketAddress =
    InetSocketAddress(InetAddress.getByName("1.1.1.1"), 443)

private fun snapshot(uid: Int = 10123): RootUidProc.Snapshot {
    val header =
        "  sl  local_address rem_address   st tx_queue rx_queue tr " +
            "tm->when retrnsmt   uid  timeout inode"
    return RootUidProc.parse(
        listOf(
            header,
            row("0100000A:9C40", "01010101:01BB", uid, 111),
        ),
    )
}

fun main() {
    // Concurrent misses share one shell query and all receive its result.
    run {
        val calls = AtomicInteger()
        val entered = CountDownLatch(1)
        val release = CountDownLatch(1)
        val lookup = RootUidLookup(
            queryTimeoutMs = 2_000L,
            lookupWaitMs = 2_000L,
            cacheValidMs = 50L,
            failureBackoffMs = 1_000L,
            clock = { 0L },
            query = { _, _ ->
                calls.incrementAndGet()
                entered.countDown()
                release.await(2, TimeUnit.SECONDS)
                snapshot()
            },
        )
        val results = IntArray(8)
        val threads = (0 until 8).map { index ->
            thread(name = "lookup-$index") {
                results[index] = lookup.lookup(source(), target(), 6)
            }
        }
        val sawEntered = entered.await(2, TimeUnit.SECONDS)
        expect("coalesce starts query", sawEntered, true)
        Thread.sleep(50L)
        expect("coalesce uses one query", calls.get(), 1)
        release.countDown()
        threads.forEach { it.join(3_000L) }
        expect("coalesce all callers return uid", results.toSet(), setOf(10123))
        expect("coalesce query count stays one", calls.get(), 1)
        lookup.stop()
    }

    // A hung query never holds the lookup path: every caller returns within
    // its bounded wait instead of queueing behind the shell I/O.
    run {
        val calls = AtomicInteger()
        val entered = CountDownLatch(1)
        val release = CountDownLatch(1)
        val lookup = RootUidLookup(
            queryTimeoutMs = 2_000L,
            lookupWaitMs = 40L,
            cacheValidMs = 50L,
            failureBackoffMs = 1_000L,
            clock = { 0L },
            query = { _, _ ->
                calls.incrementAndGet()
                entered.countDown()
                release.await(2, TimeUnit.SECONDS)
                snapshot()
            },
        )
        val results = IntArray(8)
        val started = System.nanoTime()
        val threads = (0 until 8).map { index ->
            thread(name = "hung-$index") {
                results[index] = lookup.lookup(source(), target(), 6)
            }
        }
        expect("hung query entered", entered.await(2, TimeUnit.SECONDS), true)
        threads.forEach { it.join(2_000L) }
        val alive = threads.count { it.isAlive }
        val elapsedMs = TimeUnit.NANOSECONDS.toMillis(System.nanoTime() - started)
        expect("hung query leaves no blocked callers", alive, 0)
        expect("hung lookup returns fail-open", results.toSet(), setOf(-1))
        expect("hung lookup fails open promptly", elapsedMs < 1_500L, true)
        expect("hung query still coalesced", calls.get(), 1)
        release.countDown()
        lookup.stop()
    }

    // A failed query starts a cooldown instead of respawning `su` for every
    // connection; after the cooldown expires one retry is attempted.
    run {
        val now = AtomicLong(1_000L)
        val calls = AtomicInteger()
        val lookup = RootUidLookup(
            queryTimeoutMs = 100L,
            lookupWaitMs = 200L,
            cacheValidMs = 50L,
            failureBackoffMs = 500L,
            clock = { now.get() },
            query = { _, _ ->
                calls.incrementAndGet()
                null
            },
        )
        expect("backoff first lookup", lookup.lookup(source(), target(), 6), -1)
        expect("backoff first query", calls.get(), 1)
        expect("backoff second lookup", lookup.lookup(source(), target(), 6), -1)
        expect("backoff suppresses query", calls.get(), 1)
        now.addAndGet(499L)
        expect("backoff still suppressed", lookup.lookup(source(), target(), 6), -1)
        expect("backoff count unchanged", calls.get(), 1)
        now.addAndGet(2L)
        expect("backoff retry lookup", lookup.lookup(source(), target(), 6), -1)
        expect("backoff retried once", calls.get(), 2)
        lookup.stop()
    }

    // stop() wakes pending callers immediately, rejects new lookups and does
    // not wait for the in-flight query.
    run {
        val calls = AtomicInteger()
        val entered = CountDownLatch(1)
        val release = CountDownLatch(1)
        val lookup = RootUidLookup(
            queryTimeoutMs = 2_000L,
            lookupWaitMs = 2_000L,
            cacheValidMs = 50L,
            failureBackoffMs = 1_000L,
            clock = { 0L },
            query = { _, _ ->
                calls.incrementAndGet()
                entered.countDown()
                release.await(2, TimeUnit.SECONDS)
                snapshot()
            },
        )
        val result = AtomicInteger(99)
        val waiter = thread(name = "stop-waiter") {
            result.set(lookup.lookup(source(), target(), 6))
        }
        expect("stop query entered", entered.await(2, TimeUnit.SECONDS), true)
        val stopAt = System.nanoTime()
        lookup.stop()
        val stopMs = TimeUnit.NANOSECONDS.toMillis(System.nanoTime() - stopAt)
        waiter.join(1_000L)
        expect("stop does not block", stopMs < 500L, true)
        expect("stop wakes waiter", waiter.isAlive, false)
        expect("stop waiter fails open", result.get(), -1)
        expect("stop rejects new lookup", lookup.lookup(source(), target(), 6), -1)
        expect("stop starts no new query", calls.get(), 1)
        release.countDown()
    }

    // A fresh snapshot hit is served from cache without another query.
    run {
        val now = AtomicLong(0L)
        val calls = AtomicInteger()
        val lookup = RootUidLookup(
            queryTimeoutMs = 100L,
            lookupWaitMs = 100L,
            cacheValidMs = 50L,
            failureBackoffMs = 500L,
            clock = { now.get() },
            query = { _, _ ->
                calls.incrementAndGet()
                snapshot()
            },
        )
        expect("cache first lookup", lookup.lookup(source(), target(), 6), 10123)
        expect("cache first query", calls.get(), 1)
        expect("cache hit lookup", lookup.lookup(source(), target(), 6), 10123)
        expect("cache hit skips query", calls.get(), 1)
        now.set(100L)
        expect("stale lookup", lookup.lookup(source(), target(), 6), 10123)
        expect("stale triggers query", calls.get(), 2)
        lookup.stop()
    }

    if (failures == 0) {
        println("ok: $passed RootUidLookup checks")
        exitProcess(0)
    }
    System.err.println("FAIL: $failures RootUidLookup checks failed")
    exitProcess(1)
}
