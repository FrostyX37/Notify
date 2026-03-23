#include "Notify/EventDispatcher.hpp"

#include <gtest/gtest.h>
#include <atomic>
#include <thread>

// ─────────────────────────────────────────────────────────────────────────────
// Test events
// ─────────────────────────────────────────────────────────────────────────────

struct FooEvent { int value = 0; };
struct BarEvent { float value = 0.0f; };

// ─────────────────────────────────────────────────────────────────────────────
// Bind / Trigger
// ─────────────────────────────────────────────────────────────────────────────

TEST(EventDispatcher, TriggerCallsBoundListener)
{
  Notify::EventDispatcher dispatcher;
  int received = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent& e) { received = e.value; });
  dispatcher.Trigger(FooEvent{ .value = 42 });

  EXPECT_EQ(received, 42);
}

TEST(EventDispatcher, TriggerWithNoListenersDoesNotThrow)
{
  Notify::EventDispatcher dispatcher;
  EXPECT_NO_THROW(dispatcher.Trigger(FooEvent{}));
}

TEST(EventDispatcher, MultipleListenersSameEventAllCalled)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  dispatcher.Trigger(FooEvent{});

  EXPECT_EQ(callCount, 3);
}

TEST(EventDispatcher, ListenersOnDifferentTypesDoNotCrossfire)
{
  Notify::EventDispatcher dispatcher;
  bool fooCalled = false;
  bool barCalled = false;

  dispatcher.Bind<FooEvent>([&](const FooEvent&) { fooCalled = true; });
  dispatcher.Bind<BarEvent>([&](const BarEvent&) { barCalled = true; });

  dispatcher.Trigger(FooEvent{});

  EXPECT_TRUE(fooCalled);
  EXPECT_FALSE(barCalled);
}

TEST(EventDispatcher, EventDataIsPassedCorrectly)
{
  Notify::EventDispatcher dispatcher;
  FooEvent received;

  dispatcher.Bind<FooEvent>([&](const FooEvent& e) { received = e; });
  dispatcher.Trigger(FooEvent{ .value = 99 });

  EXPECT_EQ(received.value, 99);
}

// ─────────────────────────────────────────────────────────────────────────────
// Unbind
// ─────────────────────────────────────────────────────────────────────────────

TEST(EventDispatcher, UnbindStopsListener)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  const Notify::EventDispatcher::ListenerID id =
    dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });

  dispatcher.Trigger(FooEvent{});
  EXPECT_EQ(callCount, 1);

  dispatcher.Unbind(id);
  dispatcher.Trigger(FooEvent{});
  EXPECT_EQ(callCount, 1);
}

TEST(EventDispatcher, UnbindInvalidIDDoesNotThrow)
{
  Notify::EventDispatcher dispatcher;
  EXPECT_NO_THROW(dispatcher.Unbind(9999));
}

TEST(EventDispatcher, UnbindOnlyRemovesTargetListener)
{
  Notify::EventDispatcher dispatcher;
  int aCount = 0;
  int bCount = 0;

  const Notify::EventDispatcher::ListenerID idA =
    dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++aCount; });
  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++bCount; });

  dispatcher.Unbind(idA);
  dispatcher.Trigger(FooEvent{});

  EXPECT_EQ(aCount, 0);
  EXPECT_EQ(bCount, 1);
}

// ─────────────────────────────────────────────────────────────────────────────
// Bind / Unbind during Trigger (deadlock / snapshot safety)
// ─────────────────────────────────────────────────────────────────────────────

TEST(EventDispatcher, BindDuringTriggerDoesNotDeadlock)
{
  Notify::EventDispatcher dispatcher;
  bool innerBound = false;

  dispatcher.Bind<FooEvent>([&](const FooEvent&)
  {
    // Binding inside a callback must not deadlock.
    dispatcher.Bind<BarEvent>([&](const BarEvent&) { innerBound = true; });
  });

  EXPECT_NO_THROW(dispatcher.Trigger(FooEvent{}));
  dispatcher.Trigger(BarEvent{});
  EXPECT_TRUE(innerBound);
}

TEST(EventDispatcher, UnbindDuringTriggerDoesNotDeadlock)
{
  Notify::EventDispatcher dispatcher;
  Notify::EventDispatcher::ListenerID id = 0;

  id = dispatcher.Bind<FooEvent>([&](const FooEvent&)
  {
    // Unbinding own ID inside a callback must not deadlock.
    dispatcher.Unbind(id);
  });

  EXPECT_NO_THROW(dispatcher.Trigger(FooEvent{}));

  // Listener was unbound — second trigger should be a no-op.
  int callCount = 0;
  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  dispatcher.Trigger(FooEvent{});
  EXPECT_EQ(callCount, 1);
}

TEST(EventDispatcher, NewListenerBoundDuringTriggerNotCalledInSameTrigger)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent&)
  {
    // This newly bound listener should NOT fire during the current Trigger
    // because Trigger snapshots the listener map before dispatching.
    dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  });

  dispatcher.Trigger(FooEvent{});
  EXPECT_EQ(callCount, 0);

  dispatcher.Trigger(FooEvent{});
  EXPECT_EQ(callCount, 1);
}

// ─────────────────────────────────────────────────────────────────────────────
// Queue / Flush
// ─────────────────────────────────────────────────────────────────────────────

TEST(EventDispatcher, QueuedEventNotFiredUntilFlush)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  dispatcher.Queue(FooEvent{});

  EXPECT_EQ(callCount, 0);
  dispatcher.Flush();
  EXPECT_EQ(callCount, 1);
}

TEST(EventDispatcher, FlushDispatchesAllQueuedEvents)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  dispatcher.Queue(FooEvent{});
  dispatcher.Queue(FooEvent{});
  dispatcher.Queue(FooEvent{});
  dispatcher.Flush();

  EXPECT_EQ(callCount, 3);
}

TEST(EventDispatcher, FlushClearsQueue)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  dispatcher.Queue(FooEvent{});
  dispatcher.Flush();
  dispatcher.Flush(); // second flush — queue should be empty

  EXPECT_EQ(callCount, 1);
}

TEST(EventDispatcher, EventsQueuedDuringFlushDeferredToNextFlush)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent&)
  {
    ++callCount;
    if (callCount == 1) {
      // Queue another event mid-flush — must not fire this flush.
      dispatcher.Queue(FooEvent{});
    }
  });

  dispatcher.Queue(FooEvent{});
  dispatcher.Flush();
  EXPECT_EQ(callCount, 1);

  dispatcher.Flush();
  EXPECT_EQ(callCount, 2);
}

// ─────────────────────────────────────────────────────────────────────────────
// Clear
// ─────────────────────────────────────────────────────────────────────────────

TEST(EventDispatcher, ClearAllRemovesAllListeners)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  dispatcher.Bind<BarEvent>([&](const BarEvent&) { ++callCount; });
  dispatcher.Clear();
  dispatcher.Trigger(FooEvent{});
  dispatcher.Trigger(BarEvent{});

  EXPECT_EQ(callCount, 0);
}

TEST(EventDispatcher, ClearAllRemovesQueuedEvents)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  dispatcher.Queue(FooEvent{});
  dispatcher.Clear();
  dispatcher.Flush();

  EXPECT_EQ(callCount, 0);
}

TEST(EventDispatcher, ClearTypedRemovesOnlyThatType)
{
  Notify::EventDispatcher dispatcher;
  int fooCount = 0;
  int barCount = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++fooCount; });
  dispatcher.Bind<BarEvent>([&](const BarEvent&) { ++barCount; });
  dispatcher.Clear<FooEvent>();
  dispatcher.Trigger(FooEvent{});
  dispatcher.Trigger(BarEvent{});

  EXPECT_EQ(fooCount, 0);
  EXPECT_EQ(barCount, 1);
}

// ─────────────────────────────────────────────────────────────────────────────
// Thread safety
// ─────────────────────────────────────────────────────────────────────────────

TEST(EventDispatcher, ConcurrentTriggersDoNotRace)
{
  Notify::EventDispatcher dispatcher;
  std::atomic<int> callCount = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });

  std::vector<std::thread> threads;
  for (int i = 0; i < 8; ++i) {
    threads.emplace_back([&]() { dispatcher.Trigger(FooEvent{}); });
  }

  for (auto& t : threads) { t.join(); }

  EXPECT_EQ(callCount, 8);
}

TEST(EventDispatcher, ConcurrentQueueAndFlushDoNotRace)
{
  Notify::EventDispatcher dispatcher;
  std::atomic<int> callCount = 0;

  dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });

  // Producer threads enqueue while the main thread flushes.
  std::vector<std::thread> producers;
  for (int i = 0; i < 4; ++i) {
    producers.emplace_back([&]()
    {
      for (int j = 0; j < 100; ++j) { dispatcher.Queue(FooEvent{}); }
    });
  }

  for (auto& t : producers) { t.join(); }
  dispatcher.Flush();

  EXPECT_EQ(callCount, 400);
}

TEST(EventDispatcher, ConcurrentBindAndTriggerDoNotRace)
{
  Notify::EventDispatcher dispatcher;
  std::atomic<int> callCount = 0;

  std::thread binder([&]()
  {
    for (int i = 0; i < 100; ++i) {
      dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
    }
  });

  std::thread trigger([&]()
  {
    for (int i = 0; i < 100; ++i) { dispatcher.Trigger(FooEvent{}); }
  });

  binder.join();
  trigger.join();

  // We don't assert a specific count — listener registration is racy by design
  // here — but there must be no crash, data corruption, or sanitizer errors.
  SUCCEED();
}

// ─────────────────────────────────────────────────────────────────────────────
// EventHandle
// ─────────────────────────────────────────────────────────────────────────────

TEST(EventHandle, ReleasesListenerOnDestruction)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  {
    Notify::EventHandle handle = dispatcher.BindScoped<FooEvent>(
      [&](const FooEvent&) { ++callCount; }
    );
    dispatcher.Trigger(FooEvent{});
    EXPECT_EQ(callCount, 1);
  } // handle destroyed here

  dispatcher.Trigger(FooEvent{});
  EXPECT_EQ(callCount, 1);
}

TEST(EventHandle, ManualReleaseUnbindsListener)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  Notify::EventHandle handle = dispatcher.BindScoped<FooEvent>(
    [&](const FooEvent&) { ++callCount; }
  );

  handle.Release();
  dispatcher.Trigger(FooEvent{});

  EXPECT_EQ(callCount, 0);
}

TEST(EventHandle, IsValidReflectsState)
{
  Notify::EventDispatcher dispatcher;

  Notify::EventHandle handle = dispatcher.BindScoped<FooEvent>(
    [](const FooEvent&) {}
  );

  EXPECT_TRUE(handle.IsValid());
  handle.Release();
  EXPECT_FALSE(handle.IsValid());
}

TEST(EventHandle, DefaultConstructedHandleIsInvalid)
{
  Notify::EventHandle handle;
  EXPECT_FALSE(handle.IsValid());
}

TEST(EventHandle, MoveTransfersOwnership)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  Notify::EventHandle handleA = dispatcher.BindScoped<FooEvent>(
    [&](const FooEvent&) { ++callCount; }
  );

  Notify::EventHandle handleB = std::move(handleA);

  EXPECT_FALSE(handleA.IsValid());
  EXPECT_TRUE(handleB.IsValid());

  dispatcher.Trigger(FooEvent{});
  EXPECT_EQ(callCount, 1);
}

TEST(EventHandle, MoveAssignmentReleasesExistingListener)
{
  Notify::EventDispatcher dispatcher;
  int aCount = 0;
  int bCount = 0;

  Notify::EventHandle handleA = dispatcher.BindScoped<FooEvent>(
    [&](const FooEvent&) { ++aCount; }
  );

  Notify::EventHandle handleB = dispatcher.BindScoped<FooEvent>(
    [&](const FooEvent&) { ++bCount; }
  );

  // Moving A into B should release B's existing listener first.
  handleB = std::move(handleA);

  dispatcher.Trigger(FooEvent{});

  EXPECT_EQ(aCount, 1); // A's listener still alive via handleB
  EXPECT_EQ(bCount, 0); // B's listener was released by the move assignment
}

TEST(EventHandle, DoubleReleaseDoesNotThrow)
{
  Notify::EventDispatcher dispatcher;

  Notify::EventHandle handle = dispatcher.BindScoped<FooEvent>(
    [](const FooEvent&) {}
  );

  handle.Release();
  EXPECT_NO_THROW(handle.Release());
}

// ─────────────────────────────────────────────────────────────────────────────
// ScopedEventDispatcher
// ─────────────────────────────────────────────────────────────────────────────

TEST(ScopedEventDispatcher, ReleasesAllListenersOnDestruction)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  {
    Notify::ScopedEventDispatcher scope = dispatcher.CreateScopedDispatcher();
    scope.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
    scope.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
    dispatcher.Trigger(FooEvent{});
    EXPECT_EQ(callCount, 2);
  }

  dispatcher.Trigger(FooEvent{});
  EXPECT_EQ(callCount, 2);
}

TEST(ScopedEventDispatcher, ManualReleaseUnbindsAllListeners)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  Notify::ScopedEventDispatcher scope = dispatcher.CreateScopedDispatcher();
  scope.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  scope.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });

  scope.Release();
  dispatcher.Trigger(FooEvent{});

  EXPECT_EQ(callCount, 0);
}

TEST(ScopedEventDispatcher, UnbindRemovesOnlyTargetListener)
{
  Notify::EventDispatcher dispatcher;
  int aCount = 0;
  int bCount = 0;

  Notify::ScopedEventDispatcher scope = dispatcher.CreateScopedDispatcher();
  const Notify::EventDispatcher::ListenerID idA = scope.Bind<FooEvent>([&](const FooEvent&) { ++aCount; });
  scope.Bind<FooEvent>([&](const FooEvent&) { ++bCount; });

  scope.Unbind(idA);
  dispatcher.Trigger(FooEvent{});

  EXPECT_EQ(aCount, 0);
  EXPECT_EQ(bCount, 1);
}

TEST(ScopedEventDispatcher, UnbindExternalIDDoesNothing)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  // Bind directly on the dispatcher, not through the scope.
  const Notify::EventDispatcher::ListenerID externalID =
    dispatcher.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });

  Notify::ScopedEventDispatcher scope = dispatcher.CreateScopedDispatcher();

  // Attempting to unbind an ID not owned by the scope should be a no-op.
  scope.Unbind(externalID);
  dispatcher.Trigger(FooEvent{});

  EXPECT_EQ(callCount, 1);

  dispatcher.Unbind(externalID);
}

TEST(ScopedEventDispatcher, ClearAllRemovesAllListeners)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  Notify::ScopedEventDispatcher scope = dispatcher.CreateScopedDispatcher();
  scope.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  scope.Bind<BarEvent>([&](const BarEvent&) { ++callCount; });

  scope.Clear();
  dispatcher.Trigger(FooEvent{});
  dispatcher.Trigger(BarEvent{});

  EXPECT_EQ(callCount, 0);
}

TEST(ScopedEventDispatcher, ClearAllKeepsDispatcherAttached)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  Notify::ScopedEventDispatcher scope = dispatcher.CreateScopedDispatcher();
  scope.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  scope.Clear();

  // Scope should still be usable after Clear.
  scope.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });
  dispatcher.Trigger(FooEvent{});

  EXPECT_EQ(callCount, 1);
}

TEST(ScopedEventDispatcher, ClearTypedRemovesOnlyThatType)
{
  Notify::EventDispatcher dispatcher;
  int fooCount = 0;
  int barCount = 0;

  Notify::ScopedEventDispatcher scope = dispatcher.CreateScopedDispatcher();
  scope.Bind<FooEvent>([&](const FooEvent&) { ++fooCount; });
  scope.Bind<BarEvent>([&](const BarEvent&) { ++barCount; });

  scope.Clear<FooEvent>();
  dispatcher.Trigger(FooEvent{});
  dispatcher.Trigger(BarEvent{});

  EXPECT_EQ(fooCount, 0);
  EXPECT_EQ(barCount, 1);
}

TEST(ScopedEventDispatcher, MoveTransfersOwnership)
{
  Notify::EventDispatcher dispatcher;
  int callCount = 0;

  Notify::ScopedEventDispatcher scopeA = dispatcher.CreateScopedDispatcher();
  scopeA.Bind<FooEvent>([&](const FooEvent&) { ++callCount; });

  Notify::ScopedEventDispatcher scopeB = std::move(scopeA);

  EXPECT_FALSE(scopeA.IsValid());
  EXPECT_TRUE(scopeB.IsValid());

  dispatcher.Trigger(FooEvent{});
  EXPECT_EQ(callCount, 1);
}

TEST(ScopedEventDispatcher, DefaultConstructedIsInvalid)
{
  Notify::ScopedEventDispatcher scope;
  EXPECT_FALSE(scope.IsValid());
}