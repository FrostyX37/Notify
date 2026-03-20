# Notify
Lightweight, thread-safe, DLL-safe C++ event dispatcher.

```cpp
Notify::EventDispatcher dispatcher;

dispatcher.Bind<PlayerDeathEvent>([](const PlayerDeathEvent& e)
{
  std::cout << e.PlayerName << " has died.\n";
});

dispatcher.Trigger(PlayerDeathEvent{ .PlayerName = "Arthur" });
```

## Features
- **Thread-safe** — concurrent `Bind`, `Unbind`, and `Trigger` calls are safe across threads
- **DLL-safe** — uses compile-time FNV-1a hashed type names instead of RTTI, stable across dynamically loaded modules
- **Deferred dispatch** — queue events from any thread and flush them on the main thread
- **O(1) unbind** — reverse index map makes listener removal constant time regardless of listener count
- **RAII listeners** — `EventHandle` automatically unbinds when it goes out of scope
- **No dependencies** — single header, standard C++23

## Integration

### Manual
Copy the `include` directory into your project and include it directly.

### Clone
Clone the repository and point your include path at its `include` directory:
```bash
git clone https://github.com/FrostyX37/Notify.git vendor/Notify
```

Then in CMake:
```cmake
target_include_directories(MyTarget PRIVATE vendor/Notify/include)
target_link_libraries(MyTarget PRIVATE Notify)
```

Or if adding as a subdirectory:
```cmake
add_subdirectory(vendor/Notify)
target_link_libraries(MyTarget PRIVATE Notify)
```

### Namespace
By default the library lives in the `Notify` namespace. To use a custom namespace, define `NOTIFY_NAMESPACE` before including the header or via your build system:

```cmake
target_compile_definitions(MyTarget PRIVATE NOTIFY_NAMESPACE=MyEngine)
```

## Usage

### Defining events
Any struct or class can be used as an event — no base class or macro required:

```cpp
struct WindowResizedEvent
{
  int Width, Height;
};

struct PlayerDeathEvent
{
  std::string PlayerName;
  int Score;
};
```

### Bind and Unbind
`Bind` returns a `ListenerID` that can be passed to `Unbind` for manual removal:

```cpp
Notify::EventDispatcher dispatcher;

Notify::EventDispatcher::ListenerID id =
  dispatcher.Bind<WindowResizedEvent>([](const WindowResizedEvent& e)
  {
    std::cout << "Resized to " << e.Width << "x" << e.Height << "\n";
  });

dispatcher.Unbind(id);
```

### Trigger
Immediately dispatches an event to all registered listeners:

```cpp
dispatcher.Trigger(WindowResizedEvent{ .Width = 1920, .Height = 1080 });
```

Listeners added during `Trigger` are not called until the next `Trigger` call — dispatch operates on a snapshot of the listener list taken at the point of the call.

### EventHandle
Utilize `BindScoped` for RAII-managed listeners. `BindScoped` returns an
`EventHandle` that automatically calls `Unbind` when it goes out of scope — no manual
cleanup required:

```cpp
#include "Notify/EventHandle.hpp"

Notify::EventDispatcher dispatcher;

{
  Notify::EventHandle handle = dispatcher.BindScoped<WindowResizedEvent>(
    [](const WindowResizedEvent& e)
    {
      std::cout << "Resized to " << e.Width << "x" << e.Height << "\n";
    }
  );

  dispatcher.Trigger(WindowResizedEvent{ .Width = 1920, .Height = 1080 }); // fires

} // handle destroyed — listener automatically unbound

dispatcher.Trigger(WindowResizedEvent{ .Width = 800, .Height = 600 }); // no-op
```

Handles can also be released manually before destruction:

```cpp
handle.Release();    // unbinds immediately
handle.IsValid();    // returns false after release
```

`EventHandle` is move-only. Storing it as a member variable ties the listener lifetime
to the owning object:

```cpp
struct MySystem
{
  MySystem(Notify::EventDispatcher& dispatcher)
  {
    m_Handle = dispatcher.BindScoped<WindowResizedEvent>(
      [](const WindowResizedEvent& e) { ... }
    );
  }

  Notify::EventHandle m_Handle;
};
// Listener is unbound when MySystem is destroyed.
```

### Queue and Flush
Enqueue events from any thread and dispatch them safely on the main thread:

```cpp
// Worker thread
dispatcher.Queue(AssetLoadedEvent{ .Path = "textures/hero.png" });

// Main thread — once per frame
dispatcher.Flush();
```

Events queued during `Flush` are deferred to the next `Flush` call.

### Clear
Remove all listeners, or all listeners for a specific event type:

```cpp
dispatcher.Clear();               // removes everything
dispatcher.Clear<FooEvent>();     // removes only FooEvent listeners
```

## Building tests
```bash
cmake -B build -DNOTIFY_BUILD_TESTS=ON
cmake --build build
cd build && ctest
```

## Requirements
- C++23 or later
- MSVC, Clang, or GCC

## License
MIT — see [LICENSE](LICENSE)