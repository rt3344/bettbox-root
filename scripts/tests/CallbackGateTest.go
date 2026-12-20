package main

import (
	"sync"
	"testing"
	"time"
)

func TestCallbackGateCloseWithoutActive(t *testing.T) {
	g := newCallbackGate()
	done := g.close()
	select {
	case <-done:
	default:
		t.Fatal("close did not complete with no active callbacks")
	}
	if !g.isClosed() {
		t.Fatal("gate should be closed")
	}
	if g.enter() {
		t.Fatal("enter succeeded after close")
	}
}

func TestCallbackGateCloseDoesNotWaitForActive(t *testing.T) {
	g := newCallbackGate()
	if !g.enter() || !g.enter() {
		t.Fatal("enter failed before close")
	}
	start := time.Now()
	done := g.close()
	if elapsed := time.Since(start); elapsed > time.Second {
		t.Fatalf("close blocked for %v with active callbacks", elapsed)
	}
	select {
	case <-done:
		t.Fatal("done closed while callbacks active")
	default:
	}
	if g.enter() {
		t.Fatal("enter succeeded after close")
	}
	g.leave()
	select {
	case <-done:
		t.Fatal("done closed with one callback still active")
	default:
	}
	g.leave()
	select {
	case <-done:
	case <-time.After(time.Second):
		t.Fatal("done not closed after callbacks drained")
	}
}

func TestCallbackGateCloseIsIdempotentAndConcurrent(t *testing.T) {
	for i := 0; i < 20; i++ {
		g := newCallbackGate()
		var active sync.WaitGroup
		active.Add(8)
		start := make(chan struct{})
		for j := 0; j < 8; j++ {
			go func() {
				defer active.Done()
				<-start
				if g.enter() {
					time.Sleep(time.Millisecond)
					g.leave()
				}
			}()
		}
		close(start)
		done1 := g.close()
		done2 := g.close()
		if done1 != done2 {
			t.Fatal("close returned different done channels")
		}
		active.Wait()
		select {
		case <-done1:
		case <-time.After(time.Second):
			t.Fatal("done not closed after all callers drained")
		}
	}
}
